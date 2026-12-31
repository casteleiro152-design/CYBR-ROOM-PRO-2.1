#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "../Shared/CyberLookAndFeel.h"

class CyberRoomProAudioProcessorEditor : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit CyberRoomProAudioProcessorEditor (CyberRoomProAudioProcessor&);
    ~CyberRoomProAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void openCybercalDialog();
    void drawEQCurve (juce::Graphics& g, juce::Rectangle<float> area);
    void drawStereoMeter (juce::Graphics& g, juce::Rectangle<float> area, float lVal, float rVal, const juce::String& label);

    CyberRoomProAudioProcessor& processor;
    CyberRoom::CyberLookAndFeel lookAndFeel;

    juce::ComboBox presetBox;
    juce::TextButton loadProfileBtn { "LOAD .CYBERCAL" };
    juce::Label statusLabel;

    juce::Slider mixSlider;
    juce::Slider trimSlider;
    juce::Label mixLabel { {}, "CORRECTION MIX" };
    juce::Label trimLabel { {}, "OUTPUT TRIM" };

    juce::ComboBox targetCurveBox;
    juce::Label targetLabel { {}, "TARGET CURVE" };

    juce::TextButton headroomBtn { "SAFE HEADROOM" };
    juce::TextButton monoBtn     { "MONO CHECK" };
    juce::TextButton bypassBtn   { "BYPASS" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> mixAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> trimAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> targetAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> headroomAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> monoAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;

    std::unique_ptr<juce::FileChooser> fileChooser;

    float displayInL = 0.0f, displayInR = 0.0f;
    float displayOutL = 0.0f, displayOutR = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CyberRoomProAudioProcessorEditor)
};
