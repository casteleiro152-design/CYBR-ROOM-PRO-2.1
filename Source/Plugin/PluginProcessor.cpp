#include "PluginProcessor.h"
#include "PluginEditor.h"

CyberRoomProAudioProcessor::CyberRoomProAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    activeProfile = CyberRoom::CalibrationProfile::makeATHM40x();
    coefficientsDirty.store (true, std::memory_order_release);
}

CyberRoomProAudioProcessor::~CyberRoomProAudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout CyberRoomProAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("mix", 1), "Calibration Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID ("out_trim", 1), "Output Trim",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID ("safe_headroom", 1), "Safe Headroom", true));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID ("mono_check", 1), "Mono Check", false));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID ("bypass", 1), "Bypass", false));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID ("target_curve", 1), "Target Curve",
        juce::StringArray { "Flat Reference", "Warm Studio", "Bright Detail" }, 0));

    return { params.begin(), params.end() };
}

void CyberRoomProAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = (sampleRate > 0.0) ? sampleRate : 48000.0;

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = currentSampleRate;
    spec.maximumBlockSize = (juce::uint32) juce::jmax (1, samplesPerBlock);
    spec.numChannels = 1;

    for (int i = 0; i < CyberRoom::kNumCalibrationBands; ++i)
    {
        filtersL[(size_t) i].prepare (spec);
        filtersR[(size_t) i].prepare (spec);
        filtersL[(size_t) i].reset();
        filtersR[(size_t) i].reset();
    }

    mixSmooth.reset (currentSampleRate, 0.02);
    outGainSmooth.reset (currentSampleRate, 0.02);
    coefficientsDirty.store (true, std::memory_order_release);
    rebuildCoefficientsIfNeeded();
}

void CyberRoomProAudioProcessor::releaseResources() {}

bool CyberRoomProAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;

    return true;
}

void CyberRoomProAudioProcessor::applyProfile (const CyberRoom::CalibrationProfile& newProfile)
{
    CyberRoom::CalibrationProfile clean = newProfile;
    clean.sanitize();

    {
        const juce::ScopedLock sl (profileLock);
        activeProfile = clean;
    }
    coefficientsDirty.store (true, std::memory_order_release);
}

bool CyberRoomProAudioProcessor::loadProfileFromFile (const juce::File& file, juce::String& errorOut)
{
    if (! file.existsAsFile())
    {
        errorOut = "El archivo no existe.";
        return false;
    }

    auto text = file.loadFileAsString();
    CyberRoom::CalibrationProfile parsed;
    if (! CyberRoom::CalibrationProfile::fromCybercalText (text, parsed, file.getFileNameWithoutExtension()))
    {
        errorOut = "Formato .cybercal invalido o vacio.";
        return false;
    }

    applyProfile (parsed);
    return true;
}

CyberRoom::CalibrationProfile CyberRoomProAudioProcessor::getCurrentProfile() const
{
    const juce::ScopedLock sl (profileLock);
    return activeProfile;
}

void CyberRoomProAudioProcessor::rebuildCoefficientsIfNeeded()
{
    if (! coefficientsDirty.load (std::memory_order_acquire))
        return;

    CyberRoom::CalibrationProfile localCopy;
    {
        const juce::ScopedTryLock tryLock (profileLock);
        if (! tryLock.isLocked())
            return;
        localCopy = activeProfile;
    }

    const int targetChoice = (int) apvts.getRawParameterValue ("target_curve")->load();

    for (int i = 0; i < CyberRoom::kNumCalibrationBands; ++i)
    {
        const auto& band = localCopy.bands[(size_t) i];
        float freq = juce::jlimit (20.0f, (float) (currentSampleRate * 0.45), band.frequencyHz);
        float gainDb = band.gainDb;

        // Subtle target tilt
        if (targetChoice == 1) // Warm
        {
            if (freq < 180.0f) gainDb += 1.2f;
            if (freq > 6000.0f) gainDb -= 0.8f;
        }
        else if (targetChoice == 2) // Bright
        {
            if (freq > 4500.0f) gainDb += 1.0f;
        }

        gainDb = juce::jlimit (-18.0f, 18.0f, gainDb);
        float q = juce::jlimit (0.3f, 12.0f, band.qFactor);
        float linearGain = juce::Decibels::decibelsToGain (gainDb);

        auto coeffs = IIRCoeffs::makePeakFilter (currentSampleRate, freq, q, linearGain);
        *filtersL[(size_t) i].coefficients = *coeffs;
        *filtersR[(size_t) i].coefficients = *coeffs;
    }

    coefficientsDirty.store (false, std::memory_order_release);
}

void CyberRoomProAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, numSamples);

    if (numSamples <= 0 || totalNumInputChannels <= 0)
        return;

    // Input metering
    float peakInL = buffer.getMagnitude (0, 0, numSamples);
    float peakInR = (totalNumInputChannels > 1) ? buffer.getMagnitude (1, 0, numSamples) : peakInL;
    inPeakL.store (peakInL, std::memory_order_relaxed);
    inPeakR.store (peakInR, std::memory_order_relaxed);

    const bool isBypassed    = apvts.getRawParameterValue ("bypass")->load() > 0.5f;
    const bool isMonoCheck   = apvts.getRawParameterValue ("mono_check")->load() > 0.5f;
    const bool safeHeadroom  = apvts.getRawParameterValue ("safe_headroom")->load() > 0.5f;
    const float mixNorm      = apvts.getRawParameterValue ("mix")->load() * 0.01f;
    const float trimDb       = apvts.getRawParameterValue ("out_trim")->load();

    // Check target curve changes cleanly
    static int lastTarget = 0;
    int currentTarget = (int) apvts.getRawParameterValue ("target_curve")->load();
    if (currentTarget != lastTarget)
    {
        lastTarget = currentTarget;
        coefficientsDirty.store (true, std::memory_order_release);
    }

    rebuildCoefficientsIfNeeded();

    float headroomDb = 0.0f;
    if (safeHeadroom)
    {
        const juce::ScopedTryLock tryLock (profileLock);
        if (tryLock.isLocked())
            headroomDb = activeProfile.recommendedHeadroomDb;
    }

    mixSmooth.setTargetValue (isBypassed ? 0.0f : mixNorm);
    outGainSmooth.setTargetValue (isBypassed ? 1.0f : juce::Decibels::decibelsToGain (trimDb + headroomDb));

    float* chL = buffer.getWritePointer (0);
    float* chR = (totalNumOutputChannels > 1) ? buffer.getWritePointer (1) : nullptr;

    for (int n = 0; n < numSamples; ++n)
    {
        const float mix = mixSmooth.getNextValue();
        const float gain = outGainSmooth.getNextValue();

        const float dryL = chL[n];
        const float dryR = (chR != nullptr) ? chR[n] : dryL;

        float wetL = dryL;
        float wetR = dryR;

        if (mix > 0.0001f)
        {
            for (int b = 0; b < CyberRoom::kNumCalibrationBands; ++b)
            {
                wetL = filtersL[(size_t) b].processSample (wetL);
                if (chR != nullptr)
                    wetR = filtersR[(size_t) b].processSample (wetR);
            }
        }

        float outL = (dryL * (1.0f - mix) + wetL * mix) * gain;
        float outR = (dryR * (1.0f - mix) + wetR * mix) * gain;

        if (isMonoCheck && chR != nullptr)
        {
            float mono = 0.5f * (outL + outR);
            outL = mono;
            outR = mono;
        }

        chL[n] = outL;
        if (chR != nullptr)
            chR[n] = outR;
    }

    float peakOutL = buffer.getMagnitude (0, 0, numSamples);
    float peakOutR = (totalNumOutputChannels > 1) ? buffer.getMagnitude (1, 0, numSamples) : peakOutL;
    outPeakL.store (peakOutL, std::memory_order_relaxed);
    outPeakR.store (peakOutR, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* CyberRoomProAudioProcessor::createEditor()
{
    return new CyberRoomProAudioProcessorEditor (*this);
}

void CyberRoomProAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    auto profile = getCurrentProfile();
    state.setProperty ("cybercal_text", profile.toCybercalText(), nullptr);
    state.setProperty ("cybercal_name", profile.name, nullptr);

    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void CyberRoomProAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml (*xmlState);
        apvts.replaceState (tree);

        if (tree.hasProperty ("cybercal_text"))
        {
            CyberRoom::CalibrationProfile restored;
            auto txt = tree.getProperty ("cybercal_text").toString();
            auto nm  = tree.getProperty ("cybercal_name").toString();
            if (CyberRoom::CalibrationProfile::fromCybercalText (txt, restored, nm))
                applyProfile (restored);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CyberRoomProAudioProcessor();
}
