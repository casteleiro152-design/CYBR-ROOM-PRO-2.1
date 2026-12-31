#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <algorithm>

namespace CyberRoom
{
    static constexpr int kNumCalibrationBands = 12;

    struct EQBand
    {
        float frequencyHz = 1000.0f;
        float gainDb      = 0.0f;
        float qFactor     = 1.4f;
    };

    struct CalibrationProfile
    {
        juce::String name = "Flat / Bypass";
        juce::String sourceType = "Default";
        float recommendedHeadroomDb = 0.0f;
        std::array<EQBand, kNumCalibrationBands> bands {};

        CalibrationProfile()
        {
            static constexpr std::array<float, kNumCalibrationBands> defaultFreqs = {
                32.0f, 63.0f, 125.0f, 250.0f, 500.0f, 1000.0f,
                2000.0f, 3500.0f, 5000.0f, 8000.0f, 12000.0f, 16000.0f
            };
            for (int i = 0; i < kNumCalibrationBands; ++i)
            {
                bands[(size_t) i].frequencyHz = defaultFreqs[(size_t) i];
                bands[(size_t) i].gainDb = 0.0f;
                bands[(size_t) i].qFactor = 1.4f;
            }
        }

        void sanitize()
        {
            float maxBoost = 0.0f;
            for (auto& b : bands)
            {
                if (! std::isfinite (b.frequencyHz)) b.frequencyHz = 1000.0f;
                if (! std::isfinite (b.gainDb))      b.gainDb = 0.0f;
                if (! std::isfinite (b.qFactor))     b.qFactor = 1.4f;

                b.frequencyHz = juce::jlimit (20.0f, 20000.0f, b.frequencyHz);
                b.gainDb      = juce::jlimit (-18.0f, 18.0f, b.gainDb);
                b.qFactor     = juce::jlimit (0.3f, 12.0f, b.qFactor);

                if (b.gainDb > maxBoost)
                    maxBoost = b.gainDb;
            }
            recommendedHeadroomDb = -juce::jlimit (0.0f, 12.0f, maxBoost);
        }

        static CalibrationProfile makeFlat()
        {
            CalibrationProfile p;
            p.name = "Flat (Sin Correccion)";
            p.sourceType = "Preset";
            p.sanitize();
            return p;
        }

        static CalibrationProfile makeATHM40x()
        {
            CalibrationProfile p;
            p.name = "Audio-Technica ATH-M40x";
            p.sourceType = "Headphones";
            const std::array<EQBand, kNumCalibrationBands> m40x = {{
                { 35.0f,   1.8f, 0.9f },
                { 65.0f,  -1.4f, 1.1f },
                { 125.0f, -2.2f, 1.2f },
                { 250.0f, -0.8f, 1.3f },
                { 500.0f,  0.6f, 1.4f },
                { 1000.0f, 0.4f, 1.5f },
                { 2200.0f, 1.5f, 1.8f },
                { 3800.0f,-1.8f, 2.2f },
                { 5500.0f,-2.4f, 2.6f },
                { 8200.0f,-2.9f, 2.8f },
                { 11500.0f,1.2f, 1.8f },
                { 15500.0f,0.8f, 1.2f }
            }};
            p.bands = m40x;
            p.sanitize();
            return p;
        }

        static CalibrationProfile makeNearfieldStudioDefault()
        {
            CalibrationProfile p;
            p.name = "Monitores Nearfield (Control Sala)";
            p.sourceType = "Monitors";
            const std::array<EQBand, kNumCalibrationBands> nearfield = {{
                { 38.0f,  -1.5f, 1.2f },
                { 68.0f,  -3.2f, 2.2f },
                { 130.0f, -2.4f, 2.0f },
                { 240.0f,  1.2f, 1.6f },
                { 480.0f, -0.8f, 1.5f },
                { 1000.0f, 0.0f, 1.4f },
                { 2000.0f, 0.5f, 1.4f },
                { 3500.0f,-0.6f, 1.6f },
                { 5500.0f,-0.4f, 1.5f },
                { 8500.0f, 0.6f, 1.4f },
                { 12000.0f,0.8f, 1.2f },
                { 16000.0f,0.5f, 1.0f }
            }};
            p.bands = nearfield;
            p.sanitize();
            return p;
        }

        juce::String toCybercalText() const
        {
            juce::String out;
            out << "# CYBER ROOM PRO CALIBRATION PROFILE v2.0\n";
            out << "NAME=" << name << "\n";
            out << "TYPE=" << sourceType << "\n";
            out << "HEADROOM_DB=" << juce::String (recommendedHeadroomDb, 2) << "\n";
            for (int i = 0; i < kNumCalibrationBands; ++i)
            {
                const auto& b = bands[(size_t) i];
                out << "BAND_" << i << "="
                    << juce::String (b.frequencyHz, 2) << ","
                    << juce::String (b.gainDb, 2) << ","
                    << juce::String (b.qFactor, 2) << "\n";
            }
            return out;
        }

        static bool fromCybercalText (const juce::String& text, CalibrationProfile& outProfile, const juce::String& fallbackName)
        {
            if (text.trim().isEmpty())
                return false;

            CalibrationProfile parsed;
            parsed.name = fallbackName.isNotEmpty() ? fallbackName : "Perfil Personalizado";
            parsed.sourceType = "Room Measurement";

            // Try JSON first if user loads an older JSON-based .cybercal file
            auto trimmed = text.trim();
            if (trimmed.startsWithChar ('{'))
            {
                auto var = juce::JSON::parse (trimmed);
                if (auto* obj = var.getDynamicObject())
                {
                    if (obj->hasProperty ("name"))
                        parsed.name = obj->getProperty ("name").toString();
                    if (obj->hasProperty ("bands"))
                    {
                        if (auto* arr = obj->getProperty ("bands").getArray())
                        {
                            int count = juce::jmin (kNumCalibrationBands, arr->size());
                            for (int i = 0; i < count; ++i)
                            {
                                if (auto* bObj = (*arr)[i].getDynamicObject())
                                {
                                    parsed.bands[(size_t) i].frequencyHz = (float) bObj->getProperty ("freq");
                                    parsed.bands[(size_t) i].gainDb      = (float) bObj->getProperty ("gain");
                                    parsed.bands[(size_t) i].qFactor     = bObj->hasProperty ("q") ? (float) bObj->getProperty ("q") : 1.4f;
                                }
                            }
                            parsed.sanitize();
                            outProfile = parsed;
                            return true;
                        }
                    }
                }
            }

            // Key=Value parser (.cybercal or .cybercal.txt)
            juce::StringArray lines;
            lines.addLines (text);
            int bandsFound = 0;

            for (const auto& rawLine : lines)
            {
                auto line = rawLine.trim();
                if (line.isEmpty() || line.startsWithChar ('#'))
                    continue;

                auto eqIdx = line.indexOfChar ('=');
                if (eqIdx > 0)
                {
                    auto key = line.substring (0, eqIdx).trim().toUpperCase();
                    auto val = line.substring (eqIdx + 1).trim();

                    if (key == "NAME" && val.isNotEmpty())
                        parsed.name = val;
                    else if (key == "TYPE" && val.isNotEmpty())
                        parsed.sourceType = val;
                    else if (key.startsWith ("BAND_"))
                    {
                        int idx = key.substring (5).getIntValue();
                        if (idx >= 0 && idx < kNumCalibrationBands)
                        {
                            auto tokens = juce::StringArray::fromTokens (val, ",; ", "");
                            tokens.removeEmptyStrings();
                            if (tokens.size() >= 2)
                            {
                                parsed.bands[(size_t) idx].frequencyHz = tokens[0].getFloatValue();
                                parsed.bands[(size_t) idx].gainDb      = tokens[1].getFloatValue();
                                parsed.bands[(size_t) idx].qFactor     = (tokens.size() >= 3) ? tokens[2].getFloatValue() : 1.4f;
                                ++bandsFound;
                            }
                        }
                    }
                }
                else
                {
                    // Fallback: raw "freq gain [q]" lines (e.g. REW / plain text exports)
                    auto tokens = juce::StringArray::fromTokens (line, ",;\t ", "");
                    tokens.removeEmptyStrings();
                    if (tokens.size() >= 2 && bandsFound < kNumCalibrationBands)
                    {
                        float f = tokens[0].getFloatValue();
                        float g = tokens[1].getFloatValue();
                        if (f >= 20.0f && f <= 20000.0f)
                        {
                            parsed.bands[(size_t) bandsFound].frequencyHz = f;
                            parsed.bands[(size_t) bandsFound].gainDb      = g;
                            parsed.bands[(size_t) bandsFound].qFactor     = (tokens.size() >= 3) ? tokens[2].getFloatValue() : 1.5f;
                            ++bandsFound;
                        }
                    }
                }
            }

            if (bandsFound == 0)
                return false;

            parsed.sanitize();
            outProfile = parsed;
            return true;
        }
    };
}
