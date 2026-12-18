#include "PluginEditor.h"
#include "MusicTheory.h"

using namespace mn::colours;

namespace
{
    const juce::Colour warn (0xffe0704f);

    juce::String u8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }

    juce::String semis (int d) // "+2 st" / "-1 st"
    {
        return (d > 0 ? "+" : u8 ("\xe2\x88\x92")) + juce::String (std::abs (d)) + " st";
    }

    void pill (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, juce::Colour c, bool filled)
    {
        if (filled)
        {
            g.setColour (c.withAlpha (0.16f));
            g.fillRoundedRectangle (r.expanded (2.f), r.getHeight() * 0.5f + 2.f);
            g.setColour (c);
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (dark);
        }
        else
        {
            g.setColour (c.withAlpha (0.10f));
            g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
            g.setColour (c);
            g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.5f, 1.4f);
        }
        g.setFont (mn::title (r.getHeight() * 0.62f).withExtraKerningFactor (0.08f));
        g.drawText (text, r, juce::Justification::centred);
    }
}

GraveCertoEditor::GraveCertoEditor (GraveCertoProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);

    for (int i = 0; i < 12; ++i)
    {
        const bool black = juce::String (mt::nameLetter (i)).containsChar ('#');
        keyBox.addItem (black ? u8 (mt::namePt (i)) + " / " + u8 (mt::namePtFlat (i))
                              : u8 (mt::namePt (i)) + "  (" + mt::nameLetter (i) + ")", i + 1);
    }
    scaleBox.addItemList ({ "Maior", "Menor" }, 1);
    for (auto* c : { &keyBox, &scaleBox })
    {
        c->setJustificationType (juce::Justification::centred);
        addAndMakeVisible (*c);
    }
    keyAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "key", keyBox);
    scaleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "scale", scaleBox);

    mn::setupKnob (cutKnob);
    cutKnob.setDoubleClickReturnValue (true, 120.0);
    addAndMakeVisible (cutKnob);
    cutAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "cutoff", cutKnob);

    setSize (940, 600);
    startTimerHz (30);
}

GraveCertoEditor::~GraveCertoEditor()
{
    setLookAndFeel (nullptr);
}

void GraveCertoEditor::timerCallback()
{
    auto& a = proc.analyzer;
    liveMidi = a.liveMidi.load();
    dominantMidi = a.dominantMidi.load();
    liveHz = a.liveHz.load();

    const float shown = liveMidi >= 0 ? liveMidi : dominantMidi;
    if (shown >= 0)
    {
        // a afinacao vem da nota predominante (media ponderada, ignora o glide) quando e a mesma nota
        const bool same = dominantMidi >= 0 && std::lround (dominantMidi) == std::lround (shown);
        const float ref = same ? dominantMidi : shown;
        const float c = (ref - std::round (ref)) * 100.f;
        shownCents += 0.35f * (c - shownCents);
    }

    const float k = 0.25f;
    corr     += k * (a.correlation.load() - corr);
    side     += k * (a.sideRatio.load() - side);
    level    += k * (a.lowLevelDb.load() - level);
    monoLoss += k * (a.monoLossDb.load() - monoLoss);
    repaint();
}

void GraveCertoEditor::paint (juce::Graphics& g)
{
    mn::drawBackground (g, getLocalBounds());
    mn::drawHeader (g, getLocalBounds().removeFromTop (78), "MEIA NOITE GRAVE CERTO", "v1.0");
    paintNotePanel (g, notePanel);
    paintKeyPanel (g, keyPanel);
    paintLowPanel (g, lowPanel);
}

// ------------------------------------------------------------------ nota
void GraveCertoEditor::paintNotePanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    mn::drawPanel (g, area.toFloat());
    auto r = area.reduced (24, 16);

    const int tonic = (int) proc.apvts.getRawParameterValue ("key")->load();
    const bool minor = proc.apvts.getRawParameterValue ("scale")->load() > 0.5f;
    const auto& scale = minor ? mt::minorScale() : mt::majorScale();
    const bool flats = mt::keyUsesFlats (tonic, minor);

    const bool live = liveMidi >= 0;
    const float shown = live ? liveMidi : dominantMidi;
    const bool has = shown >= 0;
    const int rounded = has ? (int) std::lround (shown) : 0;
    const int pc = mt::wrap12 (rounded);

    auto top = r.removeFromTop (18);
    mn::drawCaption (g, top, "NOTA DO GRAVE", juce::Justification::centredLeft);
    if (has)
    {
        g.setColour (live ? gold : cream.withAlpha (0.5f));
        g.setFont (mn::bodySemi (10.5f).withExtraKerningFactor (0.2f));
        g.drawText (live ? "AO VIVO" : u8 ("\xc3\x9aLTIMA NOTA"), top, juce::Justification::centredRight);
    }

    // nota grande
    auto big = r.removeFromTop (150);
    if (has)
    {
        const auto name = u8 (mt::namePtK (pc, flats)).toUpperCase();
        const auto nameFont = mn::title (128.f);
        const auto octStr = juce::String (rounded / 12 - 1);
        const float nameW = juce::GlyphArrangement::getStringWidth (nameFont, name);
        const float octW = 34.f;
        const float x0 = (float) big.getCentreX() - (nameW + octW) * 0.5f;

        const auto ctr = big.toFloat().getCentre().translated (0, -4);
        juce::ColourGradient glow (gold.withAlpha (0.13f), ctr.x, ctr.y, gold.withAlpha (0.0f), ctr.x + 170.f, ctr.y, true);
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (340.f, 170.f).withCentre (ctr));
        g.setColour (gold);
        g.setFont (nameFont);
        g.drawText (name, juce::Rectangle<float> (x0, (float) big.getY() + 6, nameW + 4, 124.f), juce::Justification::centredLeft);
        g.setFont (mn::title (40.f));
        g.drawText (octStr, juce::Rectangle<float> (x0 + nameW + 4, (float) big.getY() + 74, octW, 40.f), juce::Justification::centredLeft);

        g.setColour (cream.withAlpha (0.75f));
        g.setFont (mn::bodySemi (14.f));
        const double hz = live ? (double) liveHz : mt::hzFromMidi (shown);
        g.drawText (juce::String (mt::nameLetterK (pc, flats)) + octStr + u8 ("   \xc2\xb7   ") + juce::String (hz, 1).replace (".", ",") + " Hz",
                    big.removeFromBottom (18), juce::Justification::centred);
    }
    else
    {
        g.setColour (cream.withAlpha (0.18f));
        g.setFont (mn::title (128.f));
        g.drawText (u8 ("\xe2\x80\x94"), big.withTrimmedBottom (18), juce::Justification::centred);
        g.setColour (cream.withAlpha (0.55f));
        g.setFont (mn::body (14.f));
        g.drawText ("Toque o kick ou o 808", big.removeFromBottom (18), juce::Justification::centred);
    }

    // medidor de afinacao (cents)
    r.removeFromTop (16);
    auto meter = r.removeFromTop (40).withSizeKeepingCentre (440, 40).toFloat();
    {
        const float y = meter.getY() + 14.f;
        g.setColour (track);
        g.fillRoundedRectangle (meter.getX(), y - 2.f, meter.getWidth(), 4.f, 2.f);
        const float zoneW = meter.getWidth() * 0.10f; // +-10 cents
        g.setColour (gold.withAlpha (0.35f));
        g.fillRoundedRectangle (meter.getCentreX() - zoneW, y - 2.f, zoneW * 2.f, 4.f, 2.f);
        for (int c = -50; c <= 50; c += 10)
        {
            const float x = meter.getX() + meter.getWidth() * (c + 50) / 100.f;
            const float h = c == 0 ? 14.f : (c % 50 == 0 ? 10.f : 6.f);
            g.setColour (cream.withAlpha (c == 0 ? 0.6f : 0.22f));
            g.fillRect (x - 0.5f, y - h * 0.5f, 1.f, h);
        }
        g.setFont (mn::body (10.f));
        g.setColour (cream.withAlpha (0.4f));
        g.drawText (u8 ("\xe2\x88\x92" "50"), juce::Rectangle<float> (meter.getX() - 4, y + 8, 40, 14), juce::Justification::left);
        g.drawText ("+50", juce::Rectangle<float> (meter.getRight() - 36, y + 8, 40, 14), juce::Justification::right);

        if (has)
        {
            const bool off = std::abs (shownCents) > 15.f;
            const float x = meter.getX() + meter.getWidth() * juce::jlimit (0.f, 1.f, (shownCents + 50.f) / 100.f);
            g.setColour ((off ? warn : gold).withAlpha (0.25f));
            g.fillEllipse (x - 10.f, y - 10.f, 20.f, 20.f);
            g.setColour (off ? warn : gold);
            g.fillEllipse (x - 6.f, y - 6.f, 12.f, 12.f);
            g.setColour (cream.withAlpha (0.85f));
            g.setFont (mn::bodySemi (12.f));
            const int ci = juce::roundToInt (shownCents);
            g.drawText ((ci > 0 ? "+" : (ci < 0 ? u8 ("\xe2\x88\x92") : juce::String())) + juce::String (std::abs (ci)) + " cents",
                        juce::Rectangle<float> (meter.getCentreX() - 60, y + 8, 120, 16), juce::Justification::centred);
        }
    }

    // veredito
    r.removeFromTop (14);
    auto verdict = r.removeFromTop (40).withSizeKeepingCentre (330, 40).toFloat();
    r.removeFromTop (10);
    auto lines = r.removeFromTop (44);

    if (has)
    {
        const int interval = mt::wrap12 (pc - tonic);
        const bool ok = mt::inScale (scale, tonic, pc);
        const juce::String keyName = u8 (mt::namePtK (tonic, flats)) + (minor ? " menor" : " maior");

        if (ok)
            pill (g, verdict, (interval == 0 ? u8 ("PERFEITO \xc2\xb7 ") : u8 ("NO TOM \xc2\xb7 ")) + u8 (mt::degreeName (interval)), gold, true);
        else
            pill (g, verdict, u8 ("FORA DO TOM DE ") + keyName.toUpperCase(), warn, false);

        // sugestoes
        juce::StringArray tips;
        if (! ok)
        {
            int bestD = 0;
            for (int d : { 1, -1, 2, -2 })
                if (mt::inScale (scale, tonic, pc + d)) { bestD = d; break; }
            if (bestD != 0 && mt::wrap12 (pc + bestD) != tonic)
                tips.add (u8 ("Mais perto no tom: ") + semis (bestD) + u8 (" \xe2\x86\x92 ") + u8 (mt::namePtK (pc + bestD, flats)));
        }
        if (interval != 0)
        {
            int toT = mt::wrap12 (tonic - pc);
            if (toT > 6) toT -= 12;
            tips.add (u8 ("Para a t\xc3\xb4nica: ") + semis (toT) + u8 (" \xe2\x86\x92 ") + u8 (mt::namePtK (tonic, flats)));
        }
        if (std::abs (shownCents) > 15.f)
            tips.add (u8 ("Desafinado: ajuste o fine tune em ") + (shownCents > 0 ? u8 ("\xe2\x88\x92") : juce::String ("+"))
                      + juce::String (std::abs (juce::roundToInt (shownCents))) + " cents");
        if (tips.isEmpty())
            tips.add (u8 ("O grave est\xc3\xa1 na t\xc3\xb4nica de ") + keyName + u8 (". Pode seguir."));

        g.setFont (mn::body (13.f));
        g.setColour (cream.withAlpha (0.8f));
        g.drawFittedText (tips.joinIntoString (u8 ("   \xc2\xb7   ")), lines, juce::Justification::centred, 2);
    }
    else
    {
        pill (g, verdict, "AGUARDANDO GRAVE", cream.withAlpha (0.35f), false);
    }

    // teclado com as notas do tom
    r.removeFromTop (6);
    const int kbH = juce::jmin (r.getHeight(), 92);
    auto kb = r.removeFromBottom (kbH).withSizeKeepingCentre (420, kbH);
    paintKeyboard (g, kb.toFloat(), tonic, minor, has ? pc : -1);
}

void GraveCertoEditor::paintKeyboard (juce::Graphics& g, juce::Rectangle<float> r, int tonic, bool minor, int currentPc)
{
    const auto& scale = minor ? mt::minorScale() : mt::majorScale();
    const int whitePcs[7] = { 0, 2, 4, 5, 7, 9, 11 };
    const int blackPcs[5] = { 1, 3, 6, 8, 10 };
    const float blackAfter[5] = { 1, 2, 4, 5, 6 }; // posicao (em teclas brancas) do centro da preta

    auto labels = r.removeFromBottom (16);
    const float ww = r.getWidth() / 7.f;

    auto mark = [&] (juce::Rectangle<float> key, int pc, bool black)
    {
        const bool inS = mt::inScale (scale, tonic, pc);
        const bool cur = pc == currentPc;
        if (cur)
        {
            g.setColour (gold);
            g.fillRoundedRectangle (key, 4.f);
        }
        if (inS)
        {
            const float d = pc == tonic ? 11.f : 7.f;
            const auto c = juce::Point<float> (key.getCentreX(), key.getBottom() - (black ? 10.f : 12.f));
            g.setColour (cur ? dark : gold);
            if (pc == tonic) g.drawEllipse (c.x - d * 0.5f, c.y - d * 0.5f, d, d, 2.f);
            else             g.fillEllipse (c.x - d * 0.5f, c.y - d * 0.5f, d, d);
        }
        if (cur && ! inS)
        {
            g.setColour (warn);
            g.drawRoundedRectangle (key.reduced (1.f), 4.f, 2.f);
        }
    };

    for (int i = 0; i < 7; ++i)
    {
        auto key = juce::Rectangle<float> (r.getX() + i * ww, r.getY(), ww, r.getHeight()).reduced (1.5f, 0);
        g.setColour (cream.withAlpha (0.9f));
        g.fillRoundedRectangle (key, 4.f);
        mark (key, whitePcs[i], false);
        g.setColour (cream.withAlpha (mt::inScale (scale, tonic, whitePcs[i]) ? 0.85f : 0.35f));
        g.setFont (mn::bodySemi (10.5f));
        g.drawText (u8 (mt::namePt (whitePcs[i])), juce::Rectangle<float> (r.getX() + i * ww, labels.getY() + 2, ww, 14), juce::Justification::centred);
    }
    for (int i = 0; i < 5; ++i)
    {
        const float bw = ww * 0.62f;
        auto key = juce::Rectangle<float> (r.getX() + blackAfter[i] * ww - bw * 0.5f, r.getY(), bw, r.getHeight() * 0.6f);
        g.setColour (dark);
        g.fillRoundedRectangle (key.expanded (1.5f, 0), 4.f);
        g.setColour (panel.brighter (0.15f));
        g.fillRoundedRectangle (key, 3.f);
        mark (key, blackPcs[i], true);
    }
}

// ------------------------------------------------------------------ tom
void GraveCertoEditor::paintKeyPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    mn::drawPanel (g, area.toFloat());
    auto r = area.reduced (20, 14);
    mn::drawCaption (g, r.removeFromTop (18), u8 ("TOM DA M\xc3\x9aSICA"), juce::Justification::centredLeft);

    const int tonic = (int) proc.apvts.getRawParameterValue ("key")->load();
    const bool minor = proc.apvts.getRawParameterValue ("scale")->load() > 0.5f;
    const auto& scale = minor ? mt::minorScale() : mt::majorScale();
    juce::StringArray notes;
    for (int i = 0; i < 12; ++i)
        if (scale.on[(size_t) i]) notes.add (u8 (mt::namePtK (tonic + i, mt::keyUsesFlats (tonic, minor))));

    auto bottom = area.reduced (20, 12).removeFromBottom (18);
    g.setColour (cream.withAlpha (0.55f));
    g.setFont (mn::body (11.5f));
    g.drawText (notes.joinIntoString ("  "), bottom, juce::Justification::centredLeft);
}

// ------------------------------------------------------------------ fase / estereo
void GraveCertoEditor::paintMeter (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label,
                                   const juce::String& valueText, float pos, float origin, bool isWarn,
                                   const juce::String& leftTag, const juce::String& rightTag)
{
    auto head = r.removeFromTop (16);
    g.setColour (cream.withAlpha (0.6f));
    g.setFont (mn::bodySemi (10.5f).withExtraKerningFactor (0.2f));
    g.drawText (label, head, juce::Justification::centredLeft);
    g.setColour (isWarn ? warn : cream.withAlpha (0.9f));
    g.setFont (mn::bodySemi (12.f));
    g.drawText (valueText, head, juce::Justification::centredRight);

    auto bar = r.removeFromTop (14).withSizeKeepingCentre (r.getWidth(), 6.f);
    g.setColour (track);
    g.fillRoundedRectangle (bar, 3.f);
    const float x0 = bar.getX() + bar.getWidth() * origin;
    const float x1 = bar.getX() + bar.getWidth() * juce::jlimit (0.f, 1.f, pos);
    g.setColour (isWarn ? warn : gold);
    g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (x0, x1), bar.getY(), std::abs (x1 - x0) + 0.01f, bar.getHeight()), 3.f);
    g.fillEllipse (x1 - 5.f, bar.getCentreY() - 5.f, 10.f, 10.f);
    if (origin > 0.001f)
    {
        g.setColour (cream.withAlpha (0.4f));
        g.fillRect (x0 - 0.5f, bar.getY() - 4.f, 1.f, bar.getHeight() + 8.f);
    }

    g.setColour (cream.withAlpha (0.35f));
    g.setFont (mn::body (9.5f));
    auto tags = r.removeFromTop (14);
    g.drawText (leftTag, tags, juce::Justification::centredLeft);
    g.drawText (rightTag, tags, juce::Justification::centredRight);
}

void GraveCertoEditor::paintLowPanel (juce::Graphics& g, juce::Rectangle<int> area)
{
    mn::drawPanel (g, area.toFloat());
    auto r = area.reduced (20, 14);
    const int cut = juce::roundToInt (proc.apvts.getRawParameterValue ("cutoff")->load());
    mn::drawCaption (g, r.removeFromTop (18), "GRAVE ABAIXO DE " + juce::String (cut) + " HZ", juce::Justification::centredLeft);
    r.removeFromTop (8);

    const bool hasLow = level > -50.f;
    const bool outOfPhase = hasLow && corr < 0.0f;
    const bool wide = hasLow && ! outOfPhase && (side > 0.25f || corr < 0.8f);

    const float widthPct = juce::jlimit (0.f, 1.f, side);
    paintMeter (g, r.removeFromTop (44).toFloat(), "FASE",
                hasLow ? (corr >= 0 ? "+" : u8 ("\xe2\x88\x92")) + juce::String (std::abs (corr), 2) : u8 ("\xe2\x80\x94"),
                hasLow ? (corr + 1.f) * 0.5f : 0.5f, 0.5f, outOfPhase, u8 ("\xe2\x88\x92" "1  invertido"), "+1  em fase");
    r.removeFromTop (4);
    paintMeter (g, r.removeFromTop (44).toFloat(), u8 ("EST\xc3\x89REO"),
                hasLow ? juce::String (juce::roundToInt (widthPct * 100.f)) + "%" : u8 ("\xe2\x80\x94"),
                hasLow ? widthPct : 0.f, 0.f, wide || outOfPhase, "0%  mono", "100%  largo");
    r.removeFromTop (6);

    auto monoRow = r.removeFromTop (18);
    g.setColour (cream.withAlpha (0.6f));
    g.setFont (mn::bodySemi (10.5f).withExtraKerningFactor (0.2f));
    g.drawText (u8 ("SOMADO EM MONO (PARED\xc3\x83O)"), monoRow, juce::Justification::centredLeft);
    const bool loss = hasLow && monoLoss < -1.0f;
    g.setColour (loss ? warn : cream.withAlpha (0.9f));
    g.setFont (mn::bodySemi (12.f));
    g.drawText (hasLow ? (monoLoss > -0.05f ? juce::String ("0,0 dB")
                                            : u8 ("\xe2\x88\x92") + juce::String (-monoLoss, 1).replace (".", ",") + " dB")
                       : u8 ("\xe2\x80\x94"),
                monoRow, juce::Justification::centredRight);
    r.removeFromTop (10);

    auto status = r.removeFromTop (34).toFloat();
    if (! hasLow)            pill (g, status, "SEM GRAVE", cream.withAlpha (0.35f), false);
    else if (outOfPhase)     pill (g, status, "GRAVE FORA DE FASE", warn, false);
    else if (wide)           pill (g, status, u8 ("EST\xc3\x89REO NO GRAVE"), warn, false);
    else                     pill (g, status, "MONO E EM FASE", gold, true);

    r.removeFromTop (4);
    g.setColour (cream.withAlpha (0.6f));
    g.setFont (mn::body (11.5f));
    juce::String hint;
    if (outOfPhase)  hint = u8 ("L e R se cancelam: no mono o grave some. Inverta a fase de um lado.");
    else if (wide)   hint = u8 ("Deixe mono abaixo de ") + juce::String (cut) + u8 (" Hz (mono maker / utility).");
    else if (hasLow) hint = u8 ("Grave firme no centro: soa igual no fone e no pared\xc3\xa3o.");
    g.drawFittedText (hint, r.removeFromTop (30), juce::Justification::centredLeft, 2);

    mn::drawCaption (g, cutCaption, "CORTE MONO");
}

void GraveCertoEditor::resized()
{
    auto r = getLocalBounds().reduced (28, 0);
    r.removeFromTop (102);
    r.removeFromBottom (24);

    notePanel = r.removeFromLeft (568);
    r.removeFromLeft (14);
    keyPanel = r.removeFromTop (124);
    r.removeFromTop (14);
    lowPanel = r;

    auto k = keyPanel.reduced (20, 14);
    k.removeFromTop (28);
    auto row = k.removeFromTop (34);
    keyBox.setBounds (row.removeFromLeft (row.getWidth() * 3 / 5 - 4));
    row.removeFromLeft (8);
    scaleBox.setBounds (row);

    auto knobArea = lowPanel.reduced (20, 10).removeFromBottom (96);
    cutCaption = knobArea.removeFromTop (14);
    cutKnob.setBounds (knobArea.withSizeKeepingCentre (82, 82));
}
