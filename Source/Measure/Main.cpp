#include <JuceHeader.h>
#include "../Shared/CalibrationProfile.h"
#include "../Shared/CyberLookAndFeel.h"
#include <atomic>
#include <cmath>
#include <vector>

class CyberRoomMeasureComponent : public juce::Component,
                                  public juce::AudioIODeviceCallback,
                                  private juce::Timer
{
public:
    CyberRoomMeasureComponent()
    {
        setLookAndFeel (&lookAndFeel);

        // Initialize audio device manager (ASIO, WASAPI, DirectSound)
        auto err = deviceManager.initialise (2, 2, nullptr, true);
        if (err.isNotEmpty())
            statusMessage = "Aviso audio: " + err;

        deviceManager.addAudioCallback (this);

        audioSetupBtn.onClick = [this] { showAudioSettings(); };
        addAndMakeVisible (audioSetupBtn);

        startSweepBtn.onClick = [this] { startCountdownAndSweep(); };
        addAndMakeVisible (startSweepBtn);

        exportBtn.onClick = [this] { exportCybercalProfile(); };
        addAndMakeVisible (exportBtn);

        positionBox.addItem ("1. Punto Dulce (Centro)", 1);
        positionBox.addItem ("2. Izquierda (+30 cm)", 2);
        positionBox.addItem ("3. Derecha (+30 cm)", 3);
        positionBox.addItem ("4. Atras (+30 cm)", 4);
        positionBox.setSelectedId (1, juce::dontSendNotification);
        addAndMakeVisible (positionBox);

        profileNameEditor.setText ("Mis Monitores");
        profileNameEditor.setColour (juce::TextEditor::backgroundColourId, CyberRoom::Palette::panelBg);
        profileNameEditor.setColour (juce::TextEditor::outlineColourId, CyberRoom::Palette::neonPurple);
        profileNameEditor.setColour (juce::TextEditor::textColourId, CyberRoom::Palette::textPrimary);
        addAndMakeVisible (profileNameEditor);

        measuredProfile = CyberRoom::CalibrationProfile::makeNearfieldStudioDefault();
        measuredProfile.name = "Mis Monitores";

        startTimerHz (30);
        setSize (860, 560);
    }

    ~CyberRoomMeasureComponent() override
    {
        stopTimer();
        deviceManager.removeAudioCallback (this);
        setLookAndFeel (nullptr);
    }

    // AudioIODeviceCallback
    void audioDeviceAboutToStart (juce::AudioIODevice* device) override
    {
        const juce::ScopedLock sl (audioLock);
        currentSampleRate = (device != nullptr && device->getCurrentSampleRate() > 0.0)
                          ? device->getCurrentSampleRate() : 48000.0;
        sweepPhase = 0.0;
        sweepSampleIndex = 0;
        sweepTotalSamples = (int) (currentSampleRate * 4.0); // 4-second log sweep
        bandEnergies.fill (0.0);
        bandCounts.fill (0);
    }

    void audioDeviceStopped() override {}

    void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                           int numInputChannels,
                                           float* const* outputChannelData,
                                           int numOutputChannels,
                                           int numSamples,
                                           const juce::AudioIODeviceCallbackContext&) override
    {
        // Measure mic input peak (Behringer UMC ch 0)
        float peak = 0.0f;
        if (numInputChannels > 0 && inputChannelData[0] != nullptr)
        {
            for (int i = 0; i < numSamples; ++i)
                peak = juce::jmax (peak, std::abs (inputChannelData[0][i]));
        }
        micPeakLevel.store (peak, std::memory_order_relaxed);

        // Clear outputs first
        for (int ch = 0; ch < numOutputChannels; ++ch)
            if (outputChannelData[ch] != nullptr)
                juce::FloatVectorOperations::clear (outputChannelData[ch], numSamples);

        if (! isSweeping.load (std::memory_order_acquire))
            return;

        const juce::ScopedTryLock tryLock (audioLock);
        if (! tryLock.isLocked())
            return;

        const double fStart = 20.0;
        const double fEnd   = 20000.0;
        const double kRatio = std::log (fEnd / fStart);

        for (int i = 0; i < numSamples; ++i)
        {
            if (sweepSampleIndex >= sweepTotalSamples)
            {
                isSweeping.store (false, std::memory_order_release);
                sweepJustFinished.store (true, std::memory_order_release);
                break;
            }

            double tNorm = (double) sweepSampleIndex / (double) juce::jmax (1, sweepTotalSamples);
            double instFreq = fStart * std::exp (kRatio * tNorm);
            sweepPhase += (juce::MathConstants<double>::twoPi * instFreq) / currentSampleRate;

            float env = 1.0f;
            if (tNorm < 0.02) env = (float) (tNorm / 0.02);
            else if (tNorm > 0.98) env = (float) ((1.0 - tNorm) / 0.02);

            float outSample = 0.25f * env * (float) std::sin (sweepPhase);

            for (int ch = 0; ch < numOutputChannels; ++ch)
                if (outputChannelData[ch] != nullptr)
                    outputChannelData[ch][i] = outSample;

            // Accumulate mic response into the nearest calibration band
            if (numInputChannels > 0 && inputChannelData[0] != nullptr)
            {
                float inSample = inputChannelData[0][i];
                int bandIdx = (int) juce::jlimit (0.0, (double) (CyberRoom::kNumCalibrationBands - 1),
                                                  tNorm * (double) CyberRoom::kNumCalibrationBands);
                bandEnergies[(size_t) bandIdx] += (double) (inSample * inSample);
                bandCounts[(size_t) bandIdx]   += 1;
            }

            ++sweepSampleIndex;
        }

        sweepProgress.store ((float) sweepSampleIndex / (float) juce::jmax (1, sweepTotalSamples),
                             std::memory_order_relaxed);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (CyberRoom::Palette::bgDark);

        // Header
        g.setColour (juce::Colour (0xff19133d));
        g.fillRect (0, 0, getWidth(), 62);
        g.setColour (CyberRoom::Palette::neonPurple);
        g.drawHorizontalLine (61, 0.0f, (float) getWidth());

        g.setColour (CyberRoom::Palette::neonCyan);
        g.setFont (juce::Font (juce::FontOptions (23.0f, juce::Font::bold)));
        g.drawText ("CYBER ROOM PRO MEASURE  v2.1  (ASIO / WASAPI)", 20, 14, 620, 34, juce::Justification::centredLeft);

        // Microphone-Icon Audio Tracker Panel
        juce::Rectangle<float> micPanel (20.0f, 126.0f, 250.0f, 290.0f);
        drawMicTracker (g, micPanel);

        // Room Frequency Response / Correction Preview
        juce::Rectangle<float> graphPanel (286.0f, 126.0f, (float) getWidth() - 306.0f, 290.0f);
        drawResponseGraph (g, graphPanel);

        // Status & Countdown Footer
        juce::Rectangle<float> statusArea (20.0f, 430.0f, (float) getWidth() - 40.0f, 52.0f);
        g.setColour (CyberRoom::Palette::panelBg);
        g.fillRoundedRectangle (statusArea, 8.0f);
        g.setColour (CyberRoom::Palette::panelBorder);
        g.drawRoundedRectangle (statusArea, 8.0f, 1.2f);

        g.setColour (CyberRoom::Palette::neonCyan);
        g.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
        g.drawText (statusMessage, statusArea.reduced (14.0f, 0.0f), juce::Justification::centredLeft);
    }

    void resized() override
    {
        audioSetupBtn.setBounds (20, 76, 210, 34);
        positionBox.setBounds   (244, 76, 220, 34);
        profileNameEditor.setBounds (478, 76, 180, 34);
        startSweepBtn.setBounds (672, 76, 168, 34);

        exportBtn.setBounds (getWidth() - 240, 498, 220, 40);
    }

private:
    void timerCallback() override
    {
        float raw = micPeakLevel.load (std::memory_order_relaxed);
        displayMicLevel = (raw > displayMicLevel) ? raw : displayMicLevel * 0.85f;

        if (countdownTicksRemaining > 0)
        {
            --countdownTicksRemaining;
            int secsLeft = (countdownTicksRemaining + 29) / 30;
            statusMessage = "Coloca el microfono Behringer... Iniciando barrido en " + juce::String (secsLeft) + " s";

            if (countdownTicksRemaining == 0)
            {
                {
                    const juce::ScopedLock sl (audioLock);
                    sweepSampleIndex = 0;
                    sweepPhase = 0.0;
                    bandEnergies.fill (0.0);
                    bandCounts.fill (0);
                }
                isSweeping.store (true, std::memory_order_release);
                statusMessage = "Midiendo sala (barrido 20 Hz - 20 kHz)...";
            }
        }
        else if (isSweeping.load (std::memory_order_relaxed))
        {
            int pct = (int) (sweepProgress.load (std::memory_order_relaxed) * 100.0f);
            statusMessage = "Midiendo sala... " + juce::String (pct) + "%";
        }

        if (sweepJustFinished.exchange (false, std::memory_order_acq_rel))
        {
            computeCalibrationFromSweep();
            statusMessage = "Medicion completada. Listo para exportar archivo .cybercal";
        }

        repaint();
    }

    void startCountdownAndSweep()
    {
        if (isSweeping.load (std::memory_order_relaxed))
            return;

        // 5-second wait at 30 Hz = 150 ticks
        countdownTicksRemaining = 150;
        statusMessage = "Preparando medicion (espera de 5 segundos)...";
    }

    void computeCalibrationFromSweep()
    {
        const juce::ScopedLock sl (audioLock);
        std::array<float, CyberRoom::kNumCalibrationBands> dbLevels {};
        float avgDb = 0.0f;
        int validBands = 0;

        for (int i = 0; i < CyberRoom::kNumCalibrationBands; ++i)
        {
            if (bandCounts[(size_t) i] > 0)
            {
                double rms = std::sqrt (bandEnergies[(size_t) i] / (double) bandCounts[(size_t) i]);
                float db = juce::Decibels::gainToDecibels ((float) rms, -90.0f);
                dbLevels[(size_t) i] = db;
                avgDb += db;
                ++validBands;
            }
        }

        if (validBands > 0)
        {
            avgDb /= (float) validBands;
            for (int i = 0; i < CyberRoom::kNumCalibrationBands; ++i)
            {
                float diff = avgDb - dbLevels[(size_t) i];
                measuredProfile.bands[(size_t) i].gainDb = juce::jlimit (-10.0f, 10.0f, diff * 0.65f);
            }
            measuredProfile.name = profileNameEditor.getText().trim().isNotEmpty()
                                 ? profileNameEditor.getText().trim()
                                 : "Mis Monitores";
            measuredProfile.sourceType = "Room Measurement (ASIO)";
            measuredProfile.sanitize();
        }
    }

    void showAudioSettings()
    {
        auto* selector = new juce::AudioDeviceSelectorComponent (
            deviceManager, 1, 2, 2, 2, false, false, true, false);
        selector->setSize (520, 420);

        juce::DialogWindow::LaunchOptions opts;
        opts.content.setOwned (selector);
        opts.dialogTitle = "Configuracion de Audio (ASIO / Behringer UMC)";
        opts.dialogBackgroundColour = CyberRoom::Palette::bgDark;
        opts.escapeKeyTriggersCloseButton = true;
        opts.useNativeTitleBar = true;
        opts.resizable = false;
        opts.launchAsync();
    }

    void exportCybercalProfile()
    {
        measuredProfile.name = profileNameEditor.getText().trim().isNotEmpty()
                             ? profileNameEditor.getText().trim()
                             : "Mis Monitores";

        fileChooser = std::make_unique<juce::FileChooser> (
            "Guardar perfil de calibracion (.cybercal)",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                .getChildFile (measuredProfile.name + ".cybercal"),
            "*.cybercal");

        auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles;
        fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
        {
            auto target = fc.getResult();
            if (target == juce::File())
                return;

            if (! target.hasFileExtension (".cybercal"))
                target = target.withFileExtension (".cybercal");

            if (target.replaceWithText (measuredProfile.toCybercalText()))
                statusMessage = "Guardado: " + target.getFullPathName();
            else
                statusMessage = "Error al guardar el archivo .cybercal";
        });
    }

    void drawMicTracker (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setColour (CyberRoom::Palette::panelBg);
        g.fillRoundedRectangle (area, 10.0f);
        g.setColour (CyberRoom::Palette::neonPurple.withAlpha (0.8f));
        g.drawRoundedRectangle (area, 10.0f, 1.5f);

        g.setColour (CyberRoom::Palette::textMuted);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText ("RASTREADOR DE MICROFONO", area.removeFromTop (30.0f), juce::Justification::centred);

        auto centre = area.getCentre().translated (0.0f, -18.0f);
        float level = juce::jlimit (0.0f, 1.0f, displayMicLevel * 2.5f);

        // Pulsing neon halo driven by mic level
        float haloR = 38.0f + level * 26.0f;
        juce::Colour haloColor = (level > 0.88f) ? CyberRoom::Palette::meterRed
                               : (level > 0.15f) ? CyberRoom::Palette::neonCyan
                                                 : CyberRoom::Palette::neonPurple;
        g.setColour (haloColor.withAlpha (0.28f));
        g.fillEllipse (centre.x - haloR, centre.y - haloR, haloR * 2.0f, haloR * 2.0f);
        g.setColour (haloColor);
        g.drawEllipse (centre.x - haloR, centre.y - haloR, haloR * 2.0f, haloR * 2.0f, 2.0f);

        // Vector Microphone Icon
        g.setColour (CyberRoom::Palette::textPrimary);
        g.fillRoundedRectangle (centre.x - 11.0f, centre.y - 26.0f, 22.0f, 34.0f, 11.0f);
        g.setColour (CyberRoom::Palette::neonCyan);
        g.drawRoundedRectangle (centre.x - 11.0f, centre.y - 26.0f, 22.0f, 34.0f, 11.0f, 1.8f);

        // Stand arc & base
        juce::Path stand;
        stand.addCentredArc (centre.x, centre.y - 4.0f, 19.0f, 19.0f, 0.0f,
                             juce::MathConstants<float>::halfPi,
                             juce::MathConstants<float>::pi * 1.5f, true);
        g.setColour (CyberRoom::Palette::textPrimary);
        g.strokePath (stand, juce::PathStrokeType (2.4f));
        g.drawLine (centre.x, centre.y + 15.0f, centre.x, centre.y + 28.0f, 2.4f);
        g.drawLine (centre.x - 14.0f, centre.y + 28.0f, centre.x + 14.0f, centre.y + 28.0f, 2.6f);

        // Horizontal signal bar at bottom
        auto meterBar = area.removeFromBottom (44.0f).reduced (18.0f, 12.0f);
        g.setColour (juce::Colour (0xff1d1a38));
        g.fillRoundedRectangle (meterBar, 4.0f);
        g.setColour (haloColor);
        g.fillRoundedRectangle (meterBar.withWidth (meterBar.getWidth() * level), 4.0f);
    }

    void drawResponseGraph (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setColour (CyberRoom::Palette::panelBg);
        g.fillRoundedRectangle (area, 10.0f);
        g.setColour (CyberRoom::Palette::panelBorder);
        g.drawRoundedRectangle (area, 10.0f, 1.5f);

        g.setColour (CyberRoom::Palette::textMuted);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText ("CURVA DE CORRECCION ACUSTICA (12 BANDAS)", area.removeFromTop (30.0f), juce::Justification::centred);

        float midY = area.getCentreY();
        g.setColour (CyberRoom::Palette::textMuted.withAlpha (0.25f));
        g.drawHorizontalLine ((int) midY, area.getX() + 12.0f, area.getRight() - 12.0f);

        juce::Path curve;
        bool first = true;
        for (int i = 0; i < CyberRoom::kNumCalibrationBands; ++i)
        {
            const auto& b = measuredProfile.bands[(size_t) i];
            float logPos = (std::log10 (juce::jlimit (20.0f, 20000.0f, b.frequencyHz)) - std::log10 (20.0f))
                         / (std::log10 (20000.0f) - std::log10 (20.0f));
            float x = area.getX() + 18.0f + logPos * (area.getWidth() - 36.0f);
            float y = midY - (b.gainDb / 18.0f) * (area.getHeight() * 0.42f);

            if (first) { curve.startNewSubPath (x, y); first = false; }
            else       { curve.lineTo (x, y); }

            g.setColour (CyberRoom::Palette::neonPurple);
            g.fillEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f);
        }

        g.setColour (CyberRoom::Palette::neonCyan);
        g.strokePath (curve, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    CyberRoom::CyberLookAndFeel lookAndFeel;
    juce::AudioDeviceManager deviceManager;
    juce::CriticalSection audioLock;

    juce::TextButton audioSetupBtn { "AUDIO / ASIO SETUP" };
    juce::ComboBox positionBox;
    juce::TextEditor profileNameEditor;
    juce::TextButton startSweepBtn { "MEDIR (ESPERA 5s)" };
    juce::TextButton exportBtn     { "EXPORTAR .CYBERCAL" };

    std::unique_ptr<juce::FileChooser> fileChooser;
    CyberRoom::CalibrationProfile measuredProfile;

    double currentSampleRate = 48000.0;
    double sweepPhase = 0.0;
    int sweepSampleIndex = 0;
    int sweepTotalSamples = 192000;

    std::array<double, CyberRoom::kNumCalibrationBands> bandEnergies {};
    std::array<int, CyberRoom::kNumCalibrationBands> bandCounts {};

    std::atomic<float> micPeakLevel { 0.0f };
    std::atomic<bool> isSweeping { false };
    std::atomic<bool> sweepJustFinished { false };
    std::atomic<float> sweepProgress { 0.0f };

    float displayMicLevel = 0.0f;
    int countdownTicksRemaining = 0;
    juce::String statusMessage = "Conecta tu microfono Behringer UMC en AUDIO / ASIO SETUP y pulsa MEDIR.";

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CyberRoomMeasureComponent)
};

class CyberRoomMeasureWindow : public juce::DocumentWindow
{
public:
    explicit CyberRoomMeasureWindow (juce::String name)
        : DocumentWindow (name, CyberRoom::Palette::bgDark, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new CyberRoomMeasureComponent(), true);
        setResizable (false, false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CyberRoomMeasureWindow)
};

class CyberRoomMeasureApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override       { return "Cyber Room Pro Measure"; }
    const juce::String getApplicationVersion() override    { return "2.1.0"; }
    bool moreThanOneInstanceAllowed() override             { return true; }

    void initialise (const juce::String&) override
    {
        mainWindow = std::make_unique<CyberRoomMeasureWindow> (getApplicationName());
    }

    void shutdown() override { mainWindow = nullptr; }

private:
    std::unique_ptr<CyberRoomMeasureWindow> mainWindow;
};

START_JUCE_APPLICATION (CyberRoomMeasureApplication)
