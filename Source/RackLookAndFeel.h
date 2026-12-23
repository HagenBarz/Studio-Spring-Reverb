/*
  ==============================================================================

    RackLookAndFeel.h
    Custom dark brushed-metal 19" Studio Rack LookAndFeel & hardware painters.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <cmath>

namespace rackui
{

// Studio-rack palette
namespace Colors
{
    static const juce::Colour chassisDark   { 0xff14171c };
    static const juce::Colour chassisMid    { 0xff1e232b };
    static const juce::Colour chassisLight  { 0xff2a303a };
    static const juce::Colour rackEarBg     { 0xff101317 };
    static const juce::Colour panelRecess   { 0xff0d1014 };
    static const juce::Colour borderSubtle  { 0xff323945 };
    static const juce::Colour borderDark    { 0xff080a0d };

    static const juce::Colour textPrimary   { 0xffe6ebf2 };
    static const juce::Colour textSecondary { 0xff8d97a6 };
    static const juce::Colour textEngraved  { 0xffb8c2d0 };

    static const juce::Colour accentAmber   { 0xfff59e0b };
    static const juce::Colour accentOrange  { 0xfff97316 };
    static const juce::Colour accentCyan    { 0xff38bdf8 };
    static const juce::Colour accentEmerald { 0xff34d399 };
    static const juce::Colour accentRed     { 0xffef4444 };
}

//==============================================================================
class RackLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RackLookAndFeel()
    {
        setColour (juce::Slider::rotarySliderFillColourId,    Colors::accentAmber);
        setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff2c333f));
        setColour (juce::Slider::thumbColourId,               Colors::textPrimary);

        setColour (juce::ComboBox::backgroundColourId,        Colors::panelRecess);
        setColour (juce::ComboBox::outlineColourId,           Colors::borderSubtle);
        setColour (juce::ComboBox::textColourId,              Colors::accentAmber);
        setColour (juce::ComboBox::arrowColourId,             Colors::textSecondary);

        setColour (juce::PopupMenu::backgroundColourId,       juce::Colour (0xff171b22));
        setColour (juce::PopupMenu::textColourId,             Colors::textPrimary);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff2b3340));
        setColour (juce::PopupMenu::highlightedTextColourId,  Colors::accentAmber);

        setColour (juce::TextButton::buttonColourId,          Colors::panelRecess);
        setColour (juce::TextButton::buttonOnColourId,        Colors::accentAmber.withAlpha (0.24f));
        setColour (juce::TextButton::textColourOffId,         Colors::textEngraved);
        setColour (juce::TextButton::textColourOnId,          Colors::accentAmber);
    }

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override
    {
        const auto bounds  = juce::Rectangle<float> (static_cast<float> (x),
                                                     static_cast<float> (y),
                                                     static_cast<float> (width),
                                                     static_cast<float> (height)).reduced (4.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const float cx     = bounds.getCentreX();
        const float cy     = bounds.getCentreY();
        const float angle  = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        const auto accentColour = slider.findColour (juce::Slider::rotarySliderFillColourId);
        const bool isHovered    = slider.isMouseOverOrDragging();

        // 1. Subtle outer scale tick marks
        const float tickOuterR = radius;
        const float tickInnerR = radius - 3.0f;
        constexpr int numTicks = 11;
        for (int i = 0; i < numTicks; ++i)
        {
            const float norm = static_cast<float> (i) / static_cast<float> (numTicks - 1);
            const float a    = rotaryStartAngle + norm * (rotaryEndAngle - rotaryStartAngle) - juce::MathConstants<float>::halfPi;
            const bool  lit  = (norm <= sliderPosProportional + 0.01f);
            g.setColour (lit ? accentColour.withAlpha (0.72f) : juce::Colour (0xff3c4452));
            g.drawLine (cx + std::cos (a) * tickInnerR,
                        cy + std::sin (a) * tickInnerR,
                        cx + std::cos (a) * tickOuterR,
                        cy + std::sin (a) * tickOuterR,
                        (i == 0 || i == numTicks - 1 || i == numTicks / 2) ? 1.4f : 1.0f);
        }

        // 2. Track arc + illuminated value arc
        const float arcR = radius - 5.5f;
        juce::Path bgArc;
        bgArc.addCentredArc (cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour (juce::Colour (0xff0b0e12));
        g.strokePath (bgArc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (sliderPosProportional > 0.002f)
        {
            juce::Path valArc;
            valArc.addCentredArc (cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, angle, true);

            // Soft glow halo
            g.setColour (accentColour.withAlpha (isHovered ? 0.35f : 0.22f));
            g.strokePath (valArc, juce::PathStrokeType (5.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour (accentColour);
            g.strokePath (valArc, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 3. Machined dark aluminum knob body
        const float knobR = radius - 9.5f;
        const auto knobRect = juce::Rectangle<float> (cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

        // Drop shadow under knob
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (knobRect.translated (0.0f, 2.2f).expanded (1.0f));

        // Outer beveled skirt ring
        juce::ColourGradient skirtGrad (juce::Colour (0xff3e4654), cx, cy - knobR,
                                        juce::Colour (0xff12151a), cx, cy + knobR, false);
        g.setGradientFill (skirtGrad);
        g.fillEllipse (knobRect);

        // Inner machined cap
        const auto capRect = knobRect.reduced (2.6f);
        juce::ColourGradient capGrad (juce::Colour (0xff2b313c), cx - knobR * 0.35f, cy - knobR * 0.45f,
                                      juce::Colour (0xff14181e), cx + knobR * 0.4f,  cy + knobR * 0.55f, true);
        g.setGradientFill (capGrad);
        g.fillEllipse (capRect);

        // Crisp subtle rim highlight
        g.setColour (isHovered ? accentColour.withAlpha (0.55f) : juce::Colour (0xff495364).withAlpha (0.55f));
        g.drawEllipse (capRect, 0.9f);

        // 4. Machined indicator notch
        const float ptrAngle = angle - juce::MathConstants<float>::halfPi;
        const float pInner   = knobR * 0.28f;
        const float pOuter   = knobR - 3.2f;

        g.setColour (accentColour.brighter (0.25f));
        g.drawLine (cx + std::cos (ptrAngle) * pInner,
                    cy + std::sin (ptrAngle) * pInner,
                    cx + std::cos (ptrAngle) * pOuter,
                    cy + std::sin (ptrAngle) * pOuter,
                    2.2f);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                       int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                       juce::ComboBox& box) override
    {
        const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (0.5f);
        g.setColour (Colors::panelRecess);
        g.fillRoundedRectangle (bounds, 4.0f);

        g.setColour (box.isMouseOver() ? Colors::accentAmber.withAlpha (0.6f) : Colors::borderSubtle);
        g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

        // Small crisp down-arrow
        const float ax = static_cast<float> (width) - 14.0f;
        const float ay = static_cast<float> (height) * 0.5f - 2.0f;
        juce::Path arrow;
        arrow.startNewSubPath (ax - 3.5f, ay);
        arrow.lineTo (ax, ay + 4.0f);
        arrow.lineTo (ax + 3.5f, ay);
        g.setColour (Colors::textSecondary);
        g.strokePath (arrow, juce::PathStrokeType (1.5f));
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override
    {
        return juce::Font (juce::FontOptions (11.5f, juce::Font::bold));
    }

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override
    {
        const auto area = button.getLocalBounds().toFloat().reduced (0.5f);
        auto fill = backgroundColour;
        if (shouldDrawButtonAsDown)
            fill = fill.brighter (0.14f);
        else if (shouldDrawButtonAsHighlighted)
            fill = fill.brighter (0.06f);

        g.setColour (fill);
        g.fillRoundedRectangle (area, 4.0f);

        g.setColour (shouldDrawButtonAsHighlighted ? Colors::accentAmber.withAlpha (0.65f) : Colors::borderSubtle);
        g.drawRoundedRectangle (area, 4.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int /*buttonHeight*/) override
    {
        return juce::Font (juce::FontOptions (10.5f, juce::Font::bold));
    }

    // Helper: draw 19-inch Studio Rack Ear with slotted mounts & realistic screws
    static void drawRackEar (juce::Graphics& g, juce::Rectangle<float> area, bool isLeft)
    {
        juce::ColourGradient earGrad (juce::Colour (0xff232831), area.getX(), area.getY(),
                                      juce::Colour (0xff12151a), area.getRight(), area.getY(), false);
        g.setGradientFill (earGrad);
        g.fillRect (area);

        // Vertical separation seam between rack ear and faceplate
        const float seamX = isLeft ? area.getRight() - 1.0f : area.getX();
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.drawVerticalLine (static_cast<int> (seamX), area.getY(), area.getBottom());
        g.setColour (juce::Colour (0xff3a4250).withAlpha (0.45f));
        g.drawVerticalLine (static_cast<int> (isLeft ? seamX + 1.0f : seamX - 1.0f), area.getY(), area.getBottom());

        // Top & bottom mounting slots + hex rack screws
        const float cx = area.getCentreX();
        const float screwYs[2] = { area.getY() + 34.0f, area.getBottom() - 34.0f };
        for (float sy : screwYs)
        {
            // Recessed mounting slot
            auto slotRect = juce::Rectangle<float> (cx - 8.0f, sy - 5.0f, 16.0f, 10.0f);
            g.setColour (juce::Colour (0xff07080a));
            g.fillRoundedRectangle (slotRect, 5.0f);
            g.setColour (juce::Colour (0xff3a414e).withAlpha (0.5f));
            g.drawRoundedRectangle (slotRect, 5.0f, 0.8f);

            // Machined washer & screw head
            const float sr = 5.5f;
            auto screwRect = juce::Rectangle<float> (cx - sr, sy - sr, sr * 2.0f, sr * 2.0f);
            juce::ColourGradient sGrad (juce::Colour (0xff6c7687), cx - 2.0f, sy - 3.0f,
                                        juce::Colour (0xff252b34), cx + 2.0f, sy + 3.0f, true);
            g.setGradientFill (sGrad);
            g.fillEllipse (screwRect);
            g.setColour (juce::Colour (0xff111419));
            g.drawEllipse (screwRect, 0.8f);

            // Cross slot on screw head
            g.setColour (juce::Colour (0xff151920));
            g.drawLine (cx - 2.8f, sy - 1.2f, cx + 2.8f, sy + 1.2f, 1.2f);
            g.drawLine (cx - 1.2f, sy + 2.8f, cx + 1.2f, sy - 2.8f, 1.2f);
        }
    }

    // Helper: draw brushed dark aluminum faceplate background
    static void drawBrushedFaceplate (juce::Graphics& g, juce::Rectangle<float> area)
    {
        juce::ColourGradient bgGrad (juce::Colour (0xff232831), area.getX(), area.getY(),
                                     juce::Colour (0xff15191f), area.getX(), area.getBottom(), false);
        g.setGradientFill (bgGrad);
        g.fillRect (area);

        // Subtle horizontal brushed-aluminum micro-grain lines
        for (int y = static_cast<int> (area.getY()); y < static_cast<int> (area.getBottom()); y += 2)
        {
            const float alpha = ((y * 37) % 11 == 0) ? 0.032f : 0.014f;
            g.setColour (juce::Colours::white.withAlpha (alpha));
            g.drawHorizontalLine (y, area.getX(), area.getRight());
        }

        // Top & bottom subtle machined bevel
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        g.drawHorizontalLine (static_cast<int> (area.getY()), area.getX(), area.getRight());
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawHorizontalLine (static_cast<int> (area.getBottom()) - 1, area.getX(), area.getRight());
    }

    // Helper: draw a framed engraved rack control module box
    static void drawModuleFrame (juce::Graphics& g,
                                 juce::Rectangle<float> bounds,
                                 const juce::String& title,
                                 juce::Colour accent)
    {
        g.setColour (juce::Colour (0xff12151a).withAlpha (0.78f));
        g.fillRoundedRectangle (bounds, 5.0f);

        g.setColour (Colors::borderSubtle.withAlpha (0.65f));
        g.drawRoundedRectangle (bounds, 5.0f, 1.0f);

        // Small colored accent bar + engraved section title
        const auto headerArea = bounds.withHeight (18.0f).reduced (8.0f, 3.0f);
        g.setColour (accent.withAlpha (0.85f));
        g.fillRoundedRectangle (headerArea.getX(), headerArea.getCentreY() - 2.0f, 10.0f, 4.0f, 1.5f);

        g.setColour (Colors::textEngraved.withAlpha (0.82f));
        g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
        g.drawText (title,
                    headerArea.withTrimmedLeft (15.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);

        // Hairline divider under section header
        g.setColour (Colors::borderSubtle.withAlpha (0.4f));
        g.drawHorizontalLine (static_cast<int> (bounds.getY() + 19.0f), bounds.getX() + 6.0f, bounds.getRight() - 6.0f);
    }
};

//==============================================================================
// Custom Studio-Rack Hardware Illuminated Push-Button (for Tank Selector / Kill Dry / Kick)
class RackLedButton : public juce::Button
{
public:
    RackLedButton (const juce::String& name, juce::Colour ledColour, bool momentaryStyle = false)
        : juce::Button (name), accent (ledColour), isMomentary (momentaryStyle)
    {
    }

    void triggerFlash()
    {
        flashIntensity = 1.0f;
        repaint();
    }

    void decayFlash()
    {
        if (flashIntensity > 0.01f)
        {
            flashIntensity *= 0.74f; // Calibrated for 30 Hz UI timer
            if (flashIntensity < 0.01f) flashIntensity = 0.0f;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
        const bool lit = isMomentary ? (shouldDrawButtonAsDown || flashIntensity > 0.05f) : getToggleState();

        // Recessed bezel
        g.setColour (juce::Colour (0xff0a0c10));
        g.fillRoundedRectangle (bounds, 4.0f);

        const auto cap = bounds.reduced (1.2f);
        if (lit)
        {
            const float glow = isMomentary ? juce::jmax (shouldDrawButtonAsDown ? 1.0f : 0.0f, flashIntensity) : 1.0f;
            juce::ColourGradient litGrad (accent.withAlpha (0.30f + 0.25f * glow), cap.getX(), cap.getY(),
                                          accent.darker (0.65f).withAlpha (0.45f), cap.getX(), cap.getBottom(), false);
            g.setGradientFill (litGrad);
            g.fillRoundedRectangle (cap, 3.2f);

            g.setColour (accent.withAlpha (0.75f + 0.25f * glow));
            g.drawRoundedRectangle (cap, 3.2f, 1.1f);
        }
        else
        {
            juce::ColourGradient offGrad (juce::Colour (shouldDrawButtonAsHighlighted ? 0xff2b323e : 0xff222832),
                                          cap.getX(), cap.getY(),
                                          juce::Colour (0xff151920),
                                          cap.getX(), cap.getBottom(), false);
            g.setGradientFill (offGrad);
            g.fillRoundedRectangle (cap, 3.2f);

            g.setColour (shouldDrawButtonAsHighlighted ? Colors::borderSubtle.brighter (0.2f) : Colors::borderSubtle);
            g.drawRoundedRectangle (cap, 3.2f, 0.9f);
        }

        // Small glowing LED dot on left of button cap
        const float ledR = 2.8f;
        const float ledX = cap.getX() + 9.0f;
        const float ledY = cap.getCentreY();
        if (lit)
        {
            g.setColour (accent.withAlpha (0.35f));
            g.fillEllipse (ledX - 5.5f, ledY - 5.5f, 11.0f, 11.0f);
            g.setColour (accent.brighter (0.35f));
            g.fillEllipse (ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);
        }
        else
        {
            g.setColour (accent.withAlpha (0.22f));
            g.fillEllipse (ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);
        }

        // Label
        g.setColour (lit ? juce::Colours::white : Colors::textEngraved);
        g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
        g.drawText (getButtonText(),
                    cap.withTrimmedLeft (15.0f).toNearestInt(),
                    juce::Justification::centred, false);
    }

private:
    juce::Colour accent;
    bool  isMomentary    = false;
    float flashIntensity = 0.0f;
};

} // namespace rackui
