#pragma once
#include <JuceHeader.h>
#include "../Shared/CalibrationProfile.h"
#include <array>
#include <atomic>

class CyberRoomProAudioProcessor : public juce::AudioProcessor
{
public:
    CyberRoomProAudioProcessor();
    ~CyberRoomProAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Thread-safe profile management
    void applyProfile (const CyberRoom::CalibrationProfile& newProfile);
    bool loadProfileFromFile (const juce::File& file, juce::String& errorOut);
    CyberRoom::CalibrationProfile getCurrentProfile() const;

    // Lock-free meters
    float getInputPeakL() const  { return inPeakL.load (std::memory_order_relaxed); }
    float getInputPeakR() const  { return inPeakR.load (std::memory_order_relaxed); }
    float getOutputPeakL() const { return outPeakL.load (std::memory_order_relaxed); }
    float getOutputPeakR() const { return outPeakR.load (std::memory_order_relaxed); }

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    void rebuildCoefficientsIfNeeded();

    using IIRFilter = juce::dsp::IIR::Filter<float>;
    using IIRCoeffs = juce::dsp::IIR::Coefficients<float>;

    std::array<IIRFilter, CyberRoom::kNumCalibrationBands> filtersL;
    std::array<IIRFilter, CyberRoom::kNumCalibrationBands> filtersR;

    mutable juce::CriticalSection profileLock;
    CyberRoom::CalibrationProfile activeProfile;
    std::atomic<bool> coefficientsDirty { true };

    double currentSampleRate = 48000.0;
    juce::SmoothedValue<float> mixSmooth;
    juce::SmoothedValue<float> outGainSmooth;

    std::atomic<float> inPeakL  { 0.0f };
    std::atomic<float> inPeakR  { 0.0f };
    std::atomic<float> outPeakL { 0.0f };
    std::atomic<float> outPeakR { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CyberRoomProAudioProcessor)
};
