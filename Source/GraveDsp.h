#pragma once
// =============================================================================
//  Analise do grave (sem dependencia do JUCE, testavel isolado)
//   - Nota fundamental do kick / 808: soma mono -> passa-baixas 320 Hz ->
//     decimacao para ~3 kHz -> YIN (de Cheveigne & Kawahara) a cada ~16 ms.
//     So entram quadros "estaveis" (pitch parado), assim a varredura do
//     ataque do kick nao conta: vale o corpo/cauda, que e o que soa como nota.
//   - Fase e estereo abaixo do corte (Linkwitz-Riley 24 dB/oct em L e R):
//     correlacao L/R, razao Side/Mid e quanto o grave perde somado em mono.
//  O audio NAO e alterado: o plugin so mede.
// =============================================================================
#include <atomic>
#include <cmath>
#include <vector>
#include <array>
#include <algorithm>

namespace gc
{
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

        void setLowpass (double sr, double f, double q)
        {
            const double w0 = 2.0 * 3.14159265358979323846 * f / sr;
            const double c = std::cos (w0), al = std::sin (w0) / (2.0 * q);
            const double a0 = 1.0 + al;
            b0 = (1.0 - c) * 0.5 / a0; b1 = (1.0 - c) / a0; b2 = b0;
            a1 = -2.0 * c / a0;        a2 = (1.0 - al) / a0;
        }
        void reset() { z1 = z2 = 0; }
        inline double process (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    // Linkwitz-Riley 4a ordem (duas Butterworth de 2a ordem em serie)
    struct LR4Lowpass
    {
        Biquad a, b;
        void set (double sr, double f) { a.setLowpass (sr, f, 0.70710678); b.setLowpass (sr, f, 0.70710678); }
        void reset() { a.reset(); b.reset(); }
        inline double process (double x) { return b.process (a.process (x)); }
    };

    class BassAnalyzer
    {
    public:
        // ----- resultados (lidos pela tela em outra thread) -----
        std::atomic<float> liveMidi     { -1.0f };  // nota atual (MIDI fracionario), -1 = nada
        std::atomic<float> liveHz       { 0.0f };
        std::atomic<float> dominantMidi { -1.0f };  // nota que mais soou nos ultimos segundos
        std::atomic<float> correlation  { 1.0f };   // -1..+1 abaixo do corte
        std::atomic<float> sideRatio    { 0.0f };   // amplitude Side / Mid abaixo do corte
        std::atomic<float> lowLevelDb   { -120.0f };// nivel RMS abaixo do corte
        std::atomic<float> monoLossDb   { 0.0f };   // quanto o grave perde somado em mono

        void prepare (double sampleRate)
        {
            sr = sampleRate;
            decim = std::max (1, (int) std::lround (sr / 3000.0));
            dsr = sr / decim;
            aa1.setLowpass (sr, 320.0, 0.54119610);
            aa2.setLowpass (sr, 320.0, 1.30656296);
            tauMin = std::max (2, (int) std::floor (dsr / 260.0));
            tauMax = (int) std::ceil (dsr / 27.0);
            win    = (int) std::lround (dsr * 0.085);
            hop    = std::max (1, (int) std::lround (dsr * 0.016));
            frame.assign ((size_t) (win + tauMax + 2), 0.0f);
            diff.assign ((size_t) (tauMax + 2), 0.0f);
            ring.assign (kRing, 0.0f);
            smoothK = 1.0 - std::exp (-1.0 / (0.30 * sr));       // medias de 300 ms
            histDecay = std::exp (-(hop / dsr) / 2.5);           // memoria de ~2,5 s
            liveHoldFrames = (int) std::lround (1.5 * dsr / hop); // segura a nota 1,5 s
            if (crossover <= 0) crossover = 120.0;
            xoL.set (sr, crossover); xoR.set (sr, crossover);
            reset();
        }

        void setCrossover (double hz)
        {
            if (std::abs (hz - crossover) < 0.25) return;
            crossover = hz;
            if (sr > 0) { xoL.set (sr, hz); xoR.set (sr, hz); }
        }

        void reset()
        {
            aa1.reset(); aa2.reset(); xoL.reset(); xoR.reset();
            std::fill (ring.begin(), ring.end(), 0.0f);
            writePos = 0; decimPhase = 0; hopCount = 0; filled = 0;
            sLL = sRR = sLR = sMM = sSS = 0;
            hist.fill (0); histCents.fill (0);
            prevMidi = -1; stableCount = 0; liveIdx = 0; framesSinceLive = 1 << 20;
            liveMidi = -1; liveHz = 0; dominantMidi = -1;
            correlation = 1; sideRatio = 0; lowLevelDb = -120; monoLossDb = 0;
        }

        // R pode ser igual a L (trilha mono)
        template <typename T>
        void process (const T* L, const T* R, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const double l = (double) L[i], r = (double) R[i];

                // ---- caminho do pitch ----
                // usa o Mid; se o grave estiver invertido (Mid cancelado), usa o Side
                const double src = sSS > 4.0 * sMM ? 0.5 * (l - r) : 0.5 * (l + r);
                const double m = aa2.process (aa1.process (src));
                if (++decimPhase >= decim)
                {
                    decimPhase = 0;
                    ring[(size_t) writePos] = (float) m;
                    writePos = (writePos + 1) & (kRing - 1);
                    if (filled < kRing) ++filled;
                    if (++hopCount >= hop) { hopCount = 0; analyzePitch(); }
                }

                // ---- caminho de fase / estereo ----
                const double lL = xoL.process (l), lR = xoR.process (r);
                const double mid = 0.5 * (lL + lR), side = 0.5 * (lL - lR);
                sLL += smoothK * (lL * lL - sLL);
                sRR += smoothK * (lR * lR - sRR);
                sLR += smoothK * (lL * lR - sLR);
                sMM += smoothK * (mid * mid - sMM);
                sSS += smoothK * (side * side - sSS);
            }

            const double pow = 0.5 * (sLL + sRR);
            lowLevelDb = (float) (10.0 * std::log10 (pow + 1e-14));
            correlation = (float) std::clamp (sLR / std::sqrt (sLL * sRR + 1e-24), -1.0, 1.0);
            sideRatio = (float) std::min (10.0, std::sqrt (sSS / (sMM + 1e-24)));
            monoLossDb = (float) std::max (-60.0, 10.0 * std::log10 ((2.0 * sMM + 1e-24) / (sLL + sRR + 1e-24)));
        }

        double getDecimatedRate() const { return dsr; }

    private:
        static constexpr int kRing = 4096;
        static constexpr int kLowBin = 12, kHighBin = 84; // faixa de notas MIDI do histograma

        void analyzePitch()
        {
            const int need = win + tauMax;
            if (filled < need) return;

            // copia o trecho mais recente
            int p = (writePos - need + kRing) & (kRing - 1);
            double energy = 0;
            for (int j = 0; j < need; ++j)
            {
                frame[(size_t) j] = ring[(size_t) p];
                p = (p + 1) & (kRing - 1);
            }
            for (int j = tauMax; j < need; ++j) energy += (double) frame[(size_t) j] * frame[(size_t) j];
            const double rms = std::sqrt (energy / win);

            for (auto& h : hist) h *= histDecay;
            for (auto& h : histCents) h *= histDecay;
            ++framesSinceLive;

            bool valid = false;
            double midi = -1, conf = 0;

            if (rms > 0.0025) // ~ -52 dBFS no grave
            {
                // YIN: funcao diferenca + media cumulativa normalizada
                diff[0] = 1.0f;
                double running = 0;
                int best = -1;
                for (int tau = 1; tau <= tauMax; ++tau)
                {
                    double d = 0;
                    for (int j = 0; j < win; ++j)
                    {
                        const double e = (double) frame[(size_t) j] - frame[(size_t) (j + tau)];
                        d += e * e;
                    }
                    running += d;
                    diff[(size_t) tau] = (float) (running > 0 ? d * tau / running : 1.0);
                }
                for (int tau = tauMin; tau <= tauMax; ++tau)
                {
                    if (diff[(size_t) tau] < 0.15f)
                    {
                        while (tau + 1 <= tauMax && diff[(size_t) (tau + 1)] < diff[(size_t) tau]) ++tau;
                        best = tau;
                        break;
                    }
                }
                if (best < 0)
                {
                    int gmin = tauMin;
                    for (int tau = tauMin; tau <= tauMax; ++tau)
                        if (diff[(size_t) tau] < diff[(size_t) gmin]) gmin = tau;
                    if (diff[(size_t) gmin] < 0.25f) best = gmin;
                }
                if (best > tauMin && best < tauMax)
                {
                    const double a = diff[(size_t) (best - 1)], b = diff[(size_t) best], c = diff[(size_t) (best + 1)];
                    const double den = a - 2 * b + c;
                    const double shift = std::abs (den) > 1e-12 ? 0.5 * (a - c) / den : 0.0;
                    const double tau = best + std::clamp (shift, -1.0, 1.0);
                    const double hz = dsr / tau;
                    if (hz >= 27.0 && hz <= 260.0)
                    {
                        midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
                        conf = 1.0 - b;
                        valid = true;
                    }
                }
            }

            if (! valid) { prevMidi = -1; stableCount = 0; publish(); return; }

            // quadro estavel = pitch quase igual ao anterior (descarta a varredura do ataque)
            if (prevMidi > 0 && std::abs (midi - prevMidi) < 0.12) ++stableCount; else stableCount = 0;
            prevMidi = midi;

            if (stableCount >= 1)
            {
                const int bin = (int) std::lround (midi);
                if (bin >= kLowBin && bin <= kHighBin)
                {
                    const double w = rms * conf;
                    hist[(size_t) (bin - kLowBin)] += w;
                    histCents[(size_t) (bin - kLowBin)] += w * (midi - bin);
                }
                liveBuf[(size_t) (liveIdx++ % 3)] = midi;
                if (stableCount >= 2)
                {
                    std::array<double, 3> s = liveBuf;
                    std::sort (s.begin(), s.end());
                    const double med = s[1];
                    liveMidi = (float) med;
                    liveHz = (float) (440.0 * std::pow (2.0, (med - 69.0) / 12.0));
                    framesSinceLive = 0;
                }
            }
            publish();
        }

        void publish()
        {
            if (framesSinceLive > liveHoldFrames) { liveMidi = -1; liveHz = 0; }

            size_t arg = 0;
            for (size_t i = 1; i < hist.size(); ++i) if (hist[i] > hist[arg]) arg = i;
            if (hist[arg] > 0.04)
                dominantMidi = (float) (arg + kLowBin + histCents[arg] / hist[arg]);
            else
                dominantMidi = -1;
        }

        double sr = 0, dsr = 0, crossover = 0, smoothK = 0, histDecay = 1;
        int decim = 1, tauMin = 2, tauMax = 100, win = 256, hop = 48, liveHoldFrames = 90;
        Biquad aa1, aa2;
        LR4Lowpass xoL, xoR;
        std::vector<float> ring, frame, diff;
        int writePos = 0, decimPhase = 0, hopCount = 0, filled = 0;
        double sLL = 0, sRR = 0, sLR = 0, sMM = 0, sSS = 0;
        std::array<double, kHighBin - kLowBin + 1> hist {}, histCents {};
        std::array<double, 3> liveBuf {};
        double prevMidi = -1;
        int stableCount = 0, liveIdx = 0, framesSinceLive = 0;
    };
}
