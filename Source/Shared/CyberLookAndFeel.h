#pragma once
#include <JuceHeader.h>

namespace CyberRoom
{
    namespace Palette
    {
        static const juce::Colour bgDark      (0xff0b0a16);
        static const juce::Colour panelBg     (0xff141229);
        static const juce::Colour panelBorder (0xff3c2e78);
        static const juce::Colour neonPurple  (0xffa855f7);
        static const juce::Colour electricBlue(0xff2563eb);
        static const juce::Colour neonCyan    (0xff00f0ff);
        static const juce::Colour textPrimary (0xfff1f5f9);
        static const juce::Colour textMuted   (0xff94a3b8);
        static const juce::Colour meterGreen  (0xff10b981);
        static const juce::Colour meterAmber  (0xfff59e0b);
        static const juce::Colour meterRed    (0xffef4444);
    }

    class CyberLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        CyberLookAndFeel()
        {
            setColour (juce::ResizableWindow::backgroundColourId, Palette::bgDark);
            setColour (juce::Label::textColourId, Palette::textPrimary);
            setColour (juce::ComboBox::backgroundColourId, Palette::panelBg);
            setColour (juce::ComboBox::outlineColourId, Palette::neonPurple);
            setColour (juce::ComboBox::textColourId, Palette::textPrimary);
            setColour (juce::ComboBox::arrowColourId, Palette::neonCyan);
            setColour (juce::PopupMenu::backgroundColourId, Palette::panelBg);
            setColour (juce::PopupMenu::textColourId, Palette::textPrimary);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, Palette::electricBlue);
            setColour (juce::TextButton::buttonColourId, Palette::panelBg);
            setColour (juce::TextButton::buttonOnColourId, Palette::electricBlue);
            setColour (juce::TextButton::textColourOffId, Palette::textPrimary);
            setColour (juce::TextButton::textColourOnId, Palette::neonCyan);
        }

        void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                               float sliderPos, const float rotaryStartAngle,
                               const float rotaryEndAngle, juce::Slider&) override
        {
            auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (6.0f);
            auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
            auto centre = bounds.getCentre();
            auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

            // Outer glow track
            juce::Path bgArc;
            bgArc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
            g.setColour (Palette::panelBorder.withAlpha (0.65f));
            g.strokePath (bgArc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Active neon arc
            juce::Path valArc;
            valArc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, rotaryStartAngle, angle, true);
            g.setColour (Palette::neonCyan);
            g.strokePath (valArc, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Metallic knob cap
            auto innerR = radius * 0.76f;
            juce::ColourGradient grad (juce::Colour (0xff231f42), centre.x, centre.y - innerR,
                                       juce::Colour (0xff0e0c1f), centre.x, centre.y + innerR, false);
            g.setGradientFill (grad);
            g.fillEllipse (centre.x - innerR, centre.y - innerR, innerR * 2.0f, innerR * 2.0f);

            g.setColour (Palette::neonPurple.withAlpha (0.8f));
            g.drawEllipse (centre.x - innerR, centre.y - innerR, innerR * 2.0f, innerR * 2.0f, 1.5f);

            // Pointer
            juce::Path p;
            auto pointerLength = innerR * 0.65f;
            p.addRoundedRectangle (-2.0f, -innerR + 4.0f, 4.0f, pointerLength, 2.0f);
            p.applyTransform (juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
            g.setColour (Palette::neonCyan);
            g.fillPath (p);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                   const juce::Colour&, bool isHighlighted, bool isDown) override
        {
            auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
            bool toggled = button.getToggleState();

            juce::Colour fill = toggled ? Palette::electricBlue.withAlpha (0.85f) : Palette::panelBg;
            if (isDown) fill = Palette::neonPurple.withAlpha (0.75f);
            else if (isHighlighted) fill = fill.brighter (0.15f);

            g.setColour (fill);
            g.fillRoundedRectangle (bounds, 6.0f);

            g.setColour (toggled ? Palette::neonCyan : Palette::neonPurple.withAlpha (0.75f));
            g.drawRoundedRectangle (bounds, 6.0f, 1.4f);
        }
    };
}
