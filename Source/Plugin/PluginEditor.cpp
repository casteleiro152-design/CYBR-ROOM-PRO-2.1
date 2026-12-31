#include "PluginEditor.h"

CyberRoomProAudioProcessorEditor::CyberRoomProAudioProcessorEditor (CyberRoomProAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lookAndFeel);
    setSize (780, 480);

    presetBox.addItem ("Audio-Technica ATH-M40x", 1);
    presetBox.addItem ("Monitores Nearfield (Control Sala)", 2);
    presetBox.addItem ("Flat (Sin Correccion)", 3);
    presetBox.setSelectedId (1, juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        int id = presetBox.getSelectedId();
        if (id == 1)      processor.applyProfile (CyberRoom::CalibrationProfile::makeATHM40x());
        else if (id == 2) processor.applyProfile (CyberRoom::CalibrationProfile::makeNearfieldStudioDefault());
        else if (id == 3) processor.applyProfile (CyberRoom::CalibrationProfile::makeFlat());
        statusLabel.setText ("Perfil activo: " + processor.getCurrentProfile().name, juce::dontSendNotification);
        repaint();
    };
    addAndMakeVisible (presetBox);

    loadProfileBtn.onClick = [this] { openCybercalDialog(); };
    addAndMakeVisible (loadProfileBtn);

    statusLabel.setFont (juce::Font (juce::FontOptions (13.0f)));
    statusLabel.setColour (juce::Label::textColourId, CyberRoom::Palette::neonCyan);
    statusLabel.setText ("Perfil activo: " + processor.getCurrentProfile().name, juce::dontSendNotification);
    addAndMakeVisible (statusLabel);

    auto setupKnob = [this] (juce::Slider& s, juce::Label& l, const juce::String& suffix)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 20);
        s.setTextValueSuffix (suffix);
        addAndMakeVisible (s);

        l.setJustificationType (juce::Justification::centred);
        l.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
        l.setColour (juce::Label::textColourId, CyberRoom::Palette::textMuted);
        addAndMakeVisible (l);
    };

    setupKnob (mixSlider, mixLabel, " %");
    setupKnob (trimSlider, trimLabel, " dB");

    targetCurveBox.addItem ("Flat Reference", 1);
    targetCurveBox.addItem ("Warm Studio", 2);
    targetCurveBox.addItem ("Bright Detail", 3);
    addAndMakeVisible (targetCurveBox);

    targetLabel.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
    targetLabel.setColour (juce::Label::textColourId, CyberRoom::Palette::textMuted);
    addAndMakeVisible (targetLabel);

    headroomBtn.setClickingTogglesState (true);
    monoBtn.setClickingTogglesState (true);
    bypassBtn.setClickingTogglesState (true);
    addAndMakeVisible (headroomBtn);
    addAndMakeVisible (monoBtn);
    addAndMakeVisible (bypassBtn);

    mixAtt      = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "mix", mixSlider);
    trimAtt     = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "out_trim", trimSlider);
    targetAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "target_curve", targetCurveBox);
    headroomAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "safe_headroom", headroomBtn);
    monoAtt     = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "mono_check", monoBtn);
    bypassAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "bypass", bypassBtn);

    startTimerHz (30);
}

CyberRoomProAudioProcessorEditor::~CyberRoomProAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void CyberRoomProAudioProcessorEditor::openCybercalDialog()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Seleccionar perfil Cyber Room (.cybercal / .txt)",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
        "*.cybercal;*.txt;*.json");

    auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
    {
        auto file = fc.getResult();
        if (! file.existsAsFile())
            return;

        juce::String err;
        if (processor.loadProfileFromFile (file, err))
        {
            statusLabel.setText ("Cargado: " + processor.getCurrentProfile().name, juce::dontSendNotification);
            repaint();
        }
        else
        {
            statusLabel.setText ("Error: " + err, juce::dontSendNotification);
        }
    });
}

void CyberRoomProAudioProcessorEditor::timerCallback()
{
    auto smooth = [] (float current, float target) { return target > current ? target : current * 0.86f; };
    displayInL  = smooth (displayInL,  processor.getInputPeakL());
    displayInR  = smooth (displayInR,  processor.getInputPeakR());
    displayOutL = smooth (displayOutL, processor.getOutputPeakL());
    displayOutR = smooth (displayOutR, processor.getOutputPeakR());
    repaint();
}

void CyberRoomProAudioProcessorEditor::drawEQCurve (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (CyberRoom::Palette::panelBg);
    g.fillRoundedRectangle (area, 8.0f);
    g.setColour (CyberRoom::Palette::panelBorder);
    g.drawRoundedRectangle (area, 8.0f, 1.5f);

    // 0 dB center line
    float midY = area.getCentreY();
    g.setColour (CyberRoom::Palette::textMuted.withAlpha (0.25f));
    g.drawHorizontalLine ((int) midY, area.getX() + 8.0f, area.getRight() - 8.0f);

    auto profile = processor.getCurrentProfile();
    juce::Path curve;
    bool first = true;

    for (int i = 0; i < CyberRoom::kNumCalibrationBands; ++i)
    {
        const auto& b = profile.bands[(size_t) i];
        float logPos = (std::log10 (juce::jlimit (20.0f, 20000.0f, b.frequencyHz)) - std::log10 (20.0f))
                     / (std::log10 (20000.0f) - std::log10 (20.0f));
        float x = area.getX() + 14.0f + logPos * (area.getWidth() - 28.0f);
        float y = midY - (b.gainDb / 18.0f) * (area.getHeight() * 0.42f);

        if (first) { curve.startNewSubPath (x, y); first = false; }
        else       { curve.lineTo (x, y); }

        g.setColour (CyberRoom::Palette::neonPurple);
        g.fillEllipse (x - 3.5f, y - 3.5f, 7.0f, 7.0f);
    }

    g.setColour (CyberRoom::Palette::neonCyan);
    g.strokePath (curve, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void CyberRoomProAudioProcessorEditor::drawStereoMeter (juce::Graphics& g, juce::Rectangle<float> area,
                                                        float lVal, float rVal, const juce::String& label)
{
    g.setColour (CyberRoom::Palette::panelBg);
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (CyberRoom::Palette::panelBorder);
    g.drawRoundedRectangle (area, 6.0f, 1.0f);

    auto barArea = area.reduced (6.0f, 20.0f);
    float w = barArea.getWidth() * 0.42f;

    auto drawBar = [&] (float x, float val)
    {
        float clamped = juce::jlimit (0.0f, 1.0f, val);
        float h = barArea.getHeight() * clamped;
        g.setColour (juce::Colour (0xff1e1b3a));
        g.fillRect (x, barArea.getY(), w, barArea.getHeight());

        juce::Colour c = (clamped > 0.92f) ? CyberRoom::Palette::meterRed
                       : (clamped > 0.72f) ? CyberRoom::Palette::meterAmber
                                           : CyberRoom::Palette::neonCyan;
        g.setColour (c);
        g.fillRect (x, barArea.getBottom() - h, w, h);
    };

    drawBar (barArea.getX(), lVal);
    drawBar (barArea.getRight() - w, rVal);

    g.setColour (CyberRoom::Palette::textMuted);
    g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
    g.drawText (label, area.removeFromBottom (18.0f), juce::Justification::centred);
}

void CyberRoomProAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (CyberRoom::Palette::bgDark);

    // Header
    auto header = getLocalBounds().removeFromTop (56);
    juce::ColourGradient hdrGrad (juce::Colour (0xff1b1440), 0.0f, 0.0f,
                                  CyberRoom::Palette::bgDark, (float) getWidth(), 56.0f, false);
    g.setGradientFill (hdrGrad);
    g.fillRect (header);

    g.setColour (CyberRoom::Palette::neonPurple);
    g.drawHorizontalLine (55, 0.0f, (float) getWidth());

    g.setColour (CyberRoom::Palette::neonCyan);
    g.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
    g.drawText ("CYBER ROOM PRO  v2.1", 20, 12, 320, 32, juce::Justification::centredLeft);

    // EQ Curve Area
    drawEQCurve (g, { 76.0f, 114.0f, (float) getWidth() - 152.0f, 185.0f });

    // IN / OUT Meters
    drawStereoMeter (g, { 16.0f, 114.0f, 48.0f, 344.0f }, displayInL, displayInR, "IN");
    drawStereoMeter (g, { (float) getWidth() - 64.0f, 114.0f, 48.0f, 344.0f }, displayOutL, displayOutR, "OUT");
}

void CyberRoomProAudioProcessorEditor::resized()
{
    presetBox.setBounds (20, 68, 280, 32);
    loadProfileBtn.setBounds (312, 68, 150, 32);
    statusLabel.setBounds (474, 68, getWidth() - 494, 32);

    mixLabel.setBounds  (90, 314, 120, 20);
    mixSlider.setBounds (90, 336, 120, 120);

    trimLabel.setBounds  (230, 314, 120, 20);
    trimSlider.setBounds (230, 336, 120, 120);

    targetLabel.setBounds    (380, 324, 180, 20);
    targetCurveBox.setBounds (380, 348, 180, 32);

    headroomBtn.setBounds (380, 396, 150, 34);
    monoBtn.setBounds     (544, 348, 146, 34);
    bypassBtn.setBounds   (544, 396, 146, 34);
}
