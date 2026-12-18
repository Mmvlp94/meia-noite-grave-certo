#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "MusicTheory.h"

juce::AudioProcessorValueTreeState::ParameterLayout GraveCertoProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    StringArray keys;
    for (int i = 0; i < 12; ++i)
    {
        const bool black = String (mt::nameLetter (i)).containsChar ('#');
        keys.add (black ? String (CharPointer_UTF8 (mt::namePt (i))) + " / " + String (CharPointer_UTF8 (mt::namePtFlat (i)))
                        : String (CharPointer_UTF8 (mt::namePt (i))));
    }

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Tom", keys, 9));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Escala", StringArray { "Maior", "Menor" }, 1));

    NormalisableRange<float> cutR (60.f, 200.f, 1.f);
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "cutoff", 1 }, "Corte Mono", cutR, 120.f,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (
            [] (float v, int) { return String (roundToInt (v)) + " Hz"; })));
    return { p.begin(), p.end() };
}

GraveCertoProcessor::GraveCertoProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MeiaNoiteGraveCerto", createLayout())
{
    cutoff = apvts.getRawParameterValue ("cutoff");
}

bool GraveCertoProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void GraveCertoProcessor::prepareToPlay (double sampleRate, int)
{
    analyzer.setCrossover (cutoff->load());
    analyzer.prepare (sampleRate);
}

template <typename T>
void GraveCertoProcessor::processInternal (juce::AudioBuffer<T>& buffer)
{
    // So mede: o audio passa intacto (bit a bit)
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int ch = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels());
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, n);
    if (ch <= 0 || n <= 0) return;

    analyzer.setCrossover (cutoff->load());
    const T* l = buffer.getReadPointer (0);
    const T* r = ch > 1 ? buffer.getReadPointer (1) : l;
    analyzer.process (l, r, n);
}

void GraveCertoProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)  { processInternal (b); }
void GraveCertoProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) { processInternal (b); }

void GraveCertoProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void GraveCertoProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* GraveCertoProcessor::createEditor() { return new GraveCertoEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GraveCertoProcessor(); }
