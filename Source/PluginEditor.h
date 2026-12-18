#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "../MNKit/MNKit.h"

class GraveCertoEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit GraveCertoEditor (GraveCertoProcessor&);
    ~GraveCertoEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void paintNotePanel (juce::Graphics&, juce::Rectangle<int>);
    void paintKeyPanel (juce::Graphics&, juce::Rectangle<int>);
    void paintLowPanel (juce::Graphics&, juce::Rectangle<int>);
    void paintKeyboard (juce::Graphics&, juce::Rectangle<float>, int tonic, bool minor, int currentPc);
    void paintMeter (juce::Graphics&, juce::Rectangle<float>, const juce::String& label, const juce::String& valueText,
                     float pos01, float originPos01, bool warn, const juce::String& leftTag, const juce::String& rightTag);

    mn::LookAndFeel lnf;
    GraveCertoProcessor& proc;

    juce::ComboBox keyBox, scaleBox;
    juce::Slider cutKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> cutAtt;

    juce::Rectangle<int> notePanel, keyPanel, lowPanel, cutCaption;

    // valores mostrados (suavizados)
    float liveMidi = -1, dominantMidi = -1, shownCents = 0, liveHz = 0;
    float corr = 1, side = 0, level = -120, monoLoss = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GraveCertoEditor)
};
