/*
  ==============================================================================

    LevelMeter.h
    Studio-Rack Dual Stereo Segmented LED Peak/RMS Meter with Peak Hold.
    Caches static bezel/scale/unlit segments into an offscreen image and only
    requests repaints when visible LED segments actually change.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "RackLookAndFeel.h"
#include <cmath>

namespace rackui
{

class StereoLedMeter : public juce::Component
{
public:
    StereoLedMeter() = default;

    // Updates meter ballistics (calibrated for 30 Hz UI timer).
    // Returns true only when visible LED segments changed and a repaint is needed.
    bool setLevels (float leftLinear, float rightLinear) noexcept
    {
        // Smooth rise & natural studio ballistic release (equivalent to 0.84^2 at 60 Hz)
        levelL = (leftLinear > levelL)  ? leftLinear  : (levelL * 0.706f + leftLinear * 0.294f);
        levelR = (rightLinear > levelR) ? rightLinear : (levelR * 0.706f + rightLinear * 0.294f);
        if (levelL < 1e-4f) levelL = 0.0f;
        if (levelR < 1e-4f) levelR = 0.0f;

        if (leftLinear >= peakL)
        {
            peakL = leftLinear;
            peakHoldFramesL = 21;
        }
        else if (peakHoldFramesL > 0)
        {
            --peakHoldFramesL;
        }
        else
        {
            peakL *= 0.846f;
            if (peakL < 1e-4f) peakL = 0.0f;
        }

        if (rightLinear >= peakR)
        {
            peakR = rightLinear;
            peakHoldFramesR = 21;
        }
        else if (peakHoldFramesR > 0)
        {
            --peakHoldFramesR;
        }
        else
        {
            peakR *= 0.846f;
            if (peakR < 1e-4f) peakR = 0.0f;
        }

        const int litL  = computeLitCount (levelL);
        const int litR  = computeLitCount (levelR);
        const int pkSegL = computePeakSeg (peakL);
        const int pkSegR = computePeakSeg (peakR);

        const bool changed = (litL != cachedLitL) || (litR != cachedLitR)
                             || (pkSegL != cachedPeakSegL) || (pkSegR != cachedPeakSegR);
        cachedLitL     = litL;
        cachedLitR     = litR;
        cachedPeakSegL = pkSegL;
        cachedPeakSegR = pkSegR;
        return changed;
    }

    void resized() override
    {
        rebuildStaticCache();
    }

    void paint (juce::Graphics& g) override
    {
        if (cachedBg.isValid())
            g.drawImageAt (cachedBg, 0, 0);

        drawLitSegments (g, leftBarBounds,  cachedLitL, cachedPeakSegL);
        drawLitSegments (g, rightBarBounds, cachedLitR, cachedPeakSegR);
    }

private:
    static constexpr int   kNumSegments = 20;
    static constexpr float kMinDb       = -45.0f;
    static constexpr float kMaxDb       = 3.0f;

    static float linearToNorm (float lin) noexcept
    {
        if (lin <= 1e-5f) return 0.0f;
        const float db = juce::Decibels::gainToDecibels (lin, kMinDb);
        return dbToNorm (db);
    }

    static float dbToNorm (float db) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, (db - kMinDb) / (kMaxDb - kMinDb));
    }

    static int computeLitCount (float levelLin) noexcept
    {
        const float norm = linearToNorm (levelLin);
        int count = 0;
        for (int i = 0; i < kNumSegments; ++i)
        {
            const float segNorm = static_cast<float> (i + 1) / static_cast<float> (kNumSegments);
            if (norm >= segNorm - (0.5f / static_cast<float> (kNumSegments)))
                count = i + 1;
        }
        return count;
    }

    static int computePeakSeg (float peakLin) noexcept
    {
        if (peakLin <= 0.01f)
            return -1;
        const float peakNorm = linearToNorm (peakLin);
        return juce::jlimit (-1, kNumSegments - 1, static_cast<int> (std::floor (peakNorm * static_cast<float> (kNumSegments))) - 1);
    }

    static juce::Colour segmentColour (float segNorm) noexcept
    {
        if (segNorm >= 0.88f) return Colors::accentRed;
        if (segNorm >= 0.70f) return Colors::accentAmber;
        return Colors::accentEmerald;
    }

    void rebuildStaticCache()
    {
        const int w = getWidth();
        const int h = getHeight();
        if (w <= 0 || h <= 0)
            return;

        cachedBg = juce::Image (juce::Image::ARGB, w, h, true);
        juce::Graphics g (cachedBg);

        const auto bounds = getLocalBounds().toFloat();

        // Recessed dark smoked-glass meter bezel
        g.setColour (Colors::panelRecess);
        g.fillRoundedRectangle (bounds, 5.0f);
        g.setColour (Colors::borderSubtle.withAlpha (0.75f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 5.0f, 1.0f);

        // Header "OUT"
        g.setColour (Colors::textSecondary);
        g.setFont (juce::Font (juce::FontOptions (9.0f, juce::Font::bold)));
        g.drawText ("OUT", bounds.withHeight (16.0f).toNearestInt(), juce::Justification::centred, false);

        // Layout bars & dB scale
        const auto footer    = bounds.withTop (bounds.getBottom() - 14.0f);
        const auto meterArea = bounds.reduced (7.0f, 0.0f).withTop (16.0f).withBottom (bounds.getBottom() - 15.0f);

        const float scaleWidth = 22.0f;
        const float barGap     = 4.0f;
        const float barWidth   = (meterArea.getWidth() - scaleWidth - barGap) * 0.5f;

        leftBarBounds  = juce::Rectangle<float> (meterArea.getX(), meterArea.getY(), barWidth, meterArea.getHeight());
        rightBarBounds = juce::Rectangle<float> (leftBarBounds.getRight() + barGap, meterArea.getY(), barWidth, meterArea.getHeight());
        const auto scaleCol = juce::Rectangle<float> (rightBarBounds.getRight() + 3.0f, meterArea.getY(), scaleWidth - 3.0f, meterArea.getHeight());

        g.setColour (Colors::textSecondary.withAlpha (0.85f));
        g.setFont (juce::Font (juce::FontOptions (8.5f, juce::Font::bold)));
        g.drawText ("L", leftBarBounds.withY (footer.getY()).withHeight (footer.getHeight()).toNearestInt(), juce::Justification::centred, false);
        g.drawText ("R", rightBarBounds.withY (footer.getY()).withHeight (footer.getHeight()).toNearestInt(), juce::Justification::centred, false);

        // Pre-render unlit segments into the static cache
        auto drawUnlitBar = [] (juce::Graphics& gfx, juce::Rectangle<float> bar)
        {
            const float segGap = 1.6f;
            const float segH   = (bar.getHeight() - segGap * static_cast<float> (kNumSegments - 1)) / static_cast<float> (kNumSegments);
            for (int i = 0; i < kNumSegments; ++i)
            {
                const float segNorm = static_cast<float> (i + 1) / static_cast<float> (kNumSegments);
                const float y       = bar.getBottom() - static_cast<float> (i + 1) * segH - static_cast<float> (i) * segGap;
                gfx.setColour (segmentColour (segNorm).withAlpha (0.11f));
                gfx.fillRoundedRectangle (bar.getX(), y, bar.getWidth(), segH, 1.0f);
            }
        };
        drawUnlitBar (g, leftBarBounds);
        drawUnlitBar (g, rightBarBounds);

        // dB scale ticks
        g.setFont (juce::Font (juce::FontOptions (7.5f, juce::Font::plain)));
        g.setColour (Colors::textSecondary.withAlpha (0.75f));
        const float marksDb[] = { 0.0f, -6.0f, -12.0f, -24.0f, -42.0f };
        for (float db : marksDb)
        {
            const float norm = dbToNorm (db);
            const float y    = scaleCol.getBottom() - norm * scaleCol.getHeight();
            const juce::String label = (db == 0.0f) ? "0" : juce::String (static_cast<int> (-db));
            g.drawText (label,
                        juce::Rectangle<int> (static_cast<int> (scaleCol.getX()),
                                              static_cast<int> (y - 5.0f),
                                              static_cast<int> (scaleCol.getWidth()),
                                              10),
                        juce::Justification::centredLeft, false);
        }
    }

    static void drawLitSegments (juce::Graphics& g, juce::Rectangle<float> bar, int litCount, int peakSeg)
    {
        if (litCount <= 0 && peakSeg < 0)
            return;

        const float segGap = 1.6f;
        const float segH   = (bar.getHeight() - segGap * static_cast<float> (kNumSegments - 1)) / static_cast<float> (kNumSegments);

        for (int i = 0; i < litCount; ++i)
        {
            const float segNorm = static_cast<float> (i + 1) / static_cast<float> (kNumSegments);
            const float y       = bar.getBottom() - static_cast<float> (i + 1) * segH - static_cast<float> (i) * segGap;
            g.setColour (segmentColour (segNorm).withAlpha (i == peakSeg ? 1.0f : 0.92f));
            g.fillRoundedRectangle (bar.getX(), y, bar.getWidth(), segH, 1.0f);
        }

        if (peakSeg >= litCount && peakSeg < kNumSegments)
        {
            const float segNorm = static_cast<float> (peakSeg + 1) / static_cast<float> (kNumSegments);
            const float y       = bar.getBottom() - static_cast<float> (peakSeg + 1) * segH - static_cast<float> (peakSeg) * segGap;
            g.setColour (segmentColour (segNorm));
            g.fillRoundedRectangle (bar.getX(), y, bar.getWidth(), segH, 1.0f);
        }
    }

    juce::Image cachedBg;
    juce::Rectangle<float> leftBarBounds;
    juce::Rectangle<float> rightBarBounds;

    float levelL = 0.0f, levelR = 0.0f;
    float peakL  = 0.0f, peakR  = 0.0f;
    int   peakHoldFramesL = 0, peakHoldFramesR = 0;

    int cachedLitL     = -1;
    int cachedLitR     = -1;
    int cachedPeakSegL = -1;
    int cachedPeakSegR = -1;
};

} // namespace rackui
