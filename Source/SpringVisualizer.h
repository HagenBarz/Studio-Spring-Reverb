/*
  ==============================================================================

    SpringVisualizer.h
    Illuminated Studio-Rack Spring Tank Viewport with physically authentic
    1D dispersive longitudinal/torsional wave propagation and 3D cubic-Bezier
    helical steel-wire coil rendering.
    Clicking directly on a spring injects a localized longitudinal pluck wave!

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "RackLookAndFeel.h"
#include "SpringTankDSP.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

namespace rackui
{

class SpringTankVisualizer : public juce::Component
{
public:
    std::function<void (float intensity)> onPluckSpring;

    SpringTankVisualizer()
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        backPath.preallocateSpace (1600);
        frontPath.preallocateSpace (1600);
        glintPath.preallocateSpace (1200);
        waveGlowPath.preallocateSpace (1200);
    }

    // Updates 1D dispersive longitudinal/torsional wave simulation (30 Hz UI timer, 8x 240 Hz sub-steps).
    // Returns true only when visual state changed and a repaint is needed.
    bool updateState (springdsp::TankType tank,
                      float driveNorm,
                      float decaySec,
                      float inputLevel,
                      const std::array<float, 4>& energies,
                      uint32_t kickCounter,
                      float kickIntensity) noexcept
    {
        const bool tankChanged  = (tank != currentTank);
        const bool driveChanged = (std::abs (driveNorm - driveLevel) > 0.005f);

        currentTank = tank;
        driveLevel  = driveNorm;
        decayTime   = decaySec;

        if (tankChanged)
        {
            backdropDirty = true;
            resetWaves();
        }

        bool kicked = false;
        if (kickCounter != lastKickCounter)
        {
            lastKickCounter = kickCounter;
            injectChassisKick (kickIntensity);
            kicked = true;
        }

        // Detect sharp input transients at the DRV transducer -> launch crisp longitudinal wave packets!
        const float clampedIn  = juce::jlimit (0.0f, 1.5f, inputLevel);
        const float inputDelta = std::max (0.0f, clampedIn - prevInputLevel * 0.72f);
        prevInputLevel = prevInputLevel * 0.60f + clampedIn * 0.40f;
        if (prevInputLevel < 0.0005f) prevInputLevel = 0.0f;

        // Per-spring wave speed squared (c^2 + 4*beta < 1.0 -> unconditionally CFL-stable!)
        // Mirrors prime-ratio spring lengths: shorter springs propagate slightly faster.
        static constexpr float kWaveC2[4]   = { 0.52f, 0.46f, 0.41f, 0.37f };
        static constexpr float kDispBeta    = 0.032f; // 4th-order helical dispersion (HF leads LF!)
        static constexpr int   kSubSteps    = 8;      // 240 Hz physics for crisp 30 Hz tracking

        const float damp = juce::jmap (juce::jlimit (0.2f, 8.0f, decaySec), 0.2f, 8.0f, 0.976f, 0.9958f);
        const int numSprings = getNumSpringsForTank();

        // Inject longitudinal excitation at the left DRV transducer into each spring
        const float drvGain = 0.75f + driveNorm * 0.75f;
        if (inputDelta > 0.004f)
        {
            const float pulse = juce::jlimit (0.0f, 1.35f, inputDelta * 2.4f * drvGain);
            for (int s = 0; s < numSprings; ++s)
            {
                // Alternate polarity slightly per spring (matches tank transducer polarity)
                const float sign = (s % 2 == 0) ? 1.0f : -0.92f;
                injectEndImpulse (s, sign * pulse);
            }
        }

        bool anyMotion = false;

        for (int s = 0; s < 4; ++s)
        {
            const float audioExc = juce::jlimit (0.0f, 1.3f, energies[static_cast<size_t> (s)] * 3.4f);
            smoothEnergy[s] = smoothEnergy[s] * 0.70f + audioExc * 0.30f;
            if (smoothEnergy[s] < 0.001f) smoothEnergy[s] = 0.0f;

            // Gentle ongoing torsional/longitudinal excitation while sustained reverb tail is active
            if (s < numSprings && smoothEnergy[s] > 0.015f)
            {
                sustainPhase[s] += 0.55f + 0.13f * static_cast<float> (s);
                if (sustainPhase[s] > springdsp::kTwoPi) sustainPhase[s] -= springdsp::kTwoPi;
                const float ripple = std::sin (sustainPhase[s]) * smoothEnergy[s] * 0.065f;
                waveV[s][1] += ripple * 0.55f;
                waveV[s][2] += ripple;
                waveV[s][3] += ripple * 0.55f;
            }

            // Advance 1D dispersive longitudinal wave PDE:
            //   u_tt = c^2 * d2u/dx2 - beta * d4u/dx4
            // Fixed boundaries u[0] = u[N-1] = 0 at DRV/RCV transducer armatures -> clean reflections!
            auto& u = waveU[s];
            auto& v = waveV[s];
            const float c2 = kWaveC2[s];

            float maxAbsU = 0.0f;
            float maxAbsV = 0.0f;

            if (s < numSprings)
            {
                for (int step = 0; step < kSubSteps; ++step)
                {
                    float acc[kNodes];
                    acc[0]          = 0.0f;
                    acc[kNodes - 1] = 0.0f;

                    for (int j = 1; j < kNodes - 1; ++j)
                    {
                        const float lap2 = u[j - 1] - 2.0f * u[j] + u[j + 1];
                        const float uM2  = (j >= 2) ? u[j - 2] : -u[1];
                        const float uP2  = (j <= kNodes - 3) ? u[j + 2] : -u[kNodes - 2];
                        const float lap4 = uM2 - 4.0f * u[j - 1] + 6.0f * u[j] - 4.0f * u[j + 1] + uP2;

                        acc[j] = c2 * lap2 - kDispBeta * lap4;
                    }

                    // Slight extra boundary absorption at RCV (right transducer) & DRV (left transducer)
                    for (int j = 1; j < kNodes - 1; ++j)
                    {
                        const float localDamp = (j <= 2 || j >= kNodes - 3) ? (damp * 0.985f) : damp;
                        v[j] = (v[j] + acc[j]) * localDamp;
                        u[j] = juce::jlimit (-1.8f, 1.8f, u[j] + v[j]);
                    }
                    u[0] = 0.0f;
                    u[kNodes - 1] = 0.0f;
                }

                for (int j = 1; j < kNodes - 1; ++j)
                {
                    maxAbsU = std::max (maxAbsU, std::abs (u[j]));
                    maxAbsV = std::max (maxAbsV, std::abs (v[j]));
                }

                if (maxAbsU < 0.0012f && maxAbsV < 0.0005f && smoothEnergy[s] == 0.0f)
                {
                    u.fill (0.0f);
                    v.fill (0.0f);
                }
                else
                {
                    anyMotion = true;
                }
            }

            // Subtle, fast-damped mechanical chassis rattle ONLY during physical Kick/Pluck
            // (Zero transverse flopping during normal electromechanical audio playback!)
            if (kickJoltDisp[s] != 0.0f || kickJoltVel[s] != 0.0f)
            {
                constexpr float dtK = 1.0f / 60.0f;
                const float omega   = 32.0f + static_cast<float> (s) * 6.5f;
                for (int ks = 0; ks < 2; ++ks)
                {
                    const float a = -omega * omega * kickJoltDisp[s];
                    kickJoltVel[s]  = (kickJoltVel[s] + a * dtK) * 0.84f;
                    kickJoltDisp[s] = juce::jlimit (-1.0f, 1.0f, kickJoltDisp[s] + kickJoltVel[s] * dtK);
                }
                if (std::abs (kickJoltDisp[s]) < 0.003f && std::abs (kickJoltVel[s]) < 0.01f)
                {
                    kickJoltDisp[s] = 0.0f;
                    kickJoltVel[s]  = 0.0f;
                }
                else
                {
                    anyMotion = true;
                }
            }

            if (smoothEnergy[s] > 0.0f)
                anyMotion = true;
        }

        if (kickFlash > 0.0f)
        {
            kickFlash *= 0.74f;
            if (kickFlash < 0.005f) kickFlash = 0.0f;
            anyMotion = true;
        }

        const bool needsRepaint = tankChanged || driveChanged || kicked || anyMotion || wasActiveLastFrame;
        wasActiveLastFrame = anyMotion || kicked;
        return needsRepaint;
    }

    void resized() override
    {
        backdropDirty = true;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto inner   = getLocalBounds().toFloat().reduced (3.0f);
        const float coilW  = 34.0f;
        const float startX = inner.getX() + coilW + 2.0f;
        const float endX   = inner.getRight() - coilW - 2.0f;
        const float clickU = juce::jlimit (0.06f, 0.94f, (e.position.x - startX) / juce::jmax (1.0f, endX - startX));

        const float distFromCenter = std::abs (e.position.y - getHeight() * 0.5f) / juce::jmax (1.0f, getHeight() * 0.5f);
        const float intensity = juce::jlimit (0.55f, 1.2f, 1.1f - distFromCenter * 0.35f);

        // Inject a localized longitudinal pluck wave right at the clicked point along the spring!
        injectLocalizedPluck (clickU, e.position.y, intensity);

        if (onPluckSpring)
            onPluckSpring (intensity);
    }

    void paint (juce::Graphics& g) override
    {
        if (backdropDirty || ! cachedBackdrop.isValid())
            rebuildBackdropCache();

        if (cachedBackdrop.isValid())
            g.drawImageAt (cachedBackdrop, 0, 0);

        const auto bounds     = getLocalBounds().toFloat();
        const auto inner      = bounds.reduced (3.0f);
        const auto tankAccent = getTankAccent();
        const float totalEnergy = 0.25f * (smoothEnergy[0] + smoothEnergy[1] + smoothEnergy[2] + smoothEnergy[3]);
        const float glowAlpha   = juce::jlimit (0.06f, 0.38f, 0.08f + driveLevel * 0.13f + totalEnergy * 0.18f + kickFlash * 0.22f);

        {
            juce::Graphics::ScopedSaveState clipState (g);
            g.reduceClipRegion (inner.toNearestInt());

            // 1. Dynamic warm internal tank lamp / tube illumination
            juce::ColourGradient glowGrad (tankAccent.withAlpha (glowAlpha),
                                           inner.getCentreX(), inner.getCentreY(),
                                           juce::Colours::transparentBlack,
                                           inner.getX(), inner.getY(), true);
            g.setGradientFill (glowGrad);
            g.fillRect (inner);

            // 2. Dynamic Transducer Activity LEDs (DRV left, RCV right)
            const float coilW = 34.0f;
            const auto leftCoil  = inner.withWidth (coilW).reduced (4.0f, 10.0f);
            const auto rightCoil = inner.withLeft (inner.getRight() - coilW).reduced (4.0f, 10.0f);

            const float drvActivity = juce::jlimit (0.0f, 1.0f, driveLevel * 0.45f + prevInputLevel * 1.4f + totalEnergy * 0.6f + kickFlash);
            const float rcvActivity = juce::jlimit (0.0f, 1.0f, totalEnergy * 1.25f + kickFlash * 0.7f);
            drawTransducerLed (g, leftCoil,  tankAccent, drvActivity);
            drawTransducerLed (g, rightCoil, tankAccent, rcvActivity);

            // 3. Draw Realistic 3D Metallic Helical Reverb Springs
            const int numSprings = getNumSpringsForTank();
            const float startX   = leftCoil.getRight() + 1.0f;
            const float endX     = rightCoil.getX() - 1.0f;
            const float topPad   = 19.0f;
            const float botPad   = 17.0f;
            const float usableH  = inner.getHeight() - topPad - botPad;

            for (int s = 0; s < numSprings; ++s)
            {
                const float centerY = getSpringCenterY (inner, s, numSprings, topPad, usableH);
                drawRealisticSpring (g, s, numSprings, startX, endX, centerY, tankAccent);
            }
        }
    }

private:
    static constexpr int kNodes = 64;

    static float getSpringCenterY (juce::Rectangle<float> inner, int idx, int numSprings, float topPad, float usableH) noexcept
    {
        const float frac = (numSprings == 1)
                               ? 0.5f
                               : static_cast<float> (idx) / static_cast<float> (numSprings - 1);
        return inner.getY() + topPad + (numSprings == 2 ? (0.25f + frac * 0.50f) : (0.10f + frac * 0.80f)) * usableH;
    }

    int getNumSpringsForTank() const noexcept
    {
        switch (currentTank)
        {
            case springdsp::TankType::Surf6G15:     return 2;
            case springdsp::TankType::Accutronics3: return 3;
            case springdsp::TankType::StudioBX20:   return 4;
        }
        return 2;
    }

    int getCoilCountForSpring (int idx) const noexcept
    {
        switch (currentTank)
        {
            case springdsp::TankType::Surf6G15:
            {
                static constexpr int k6G15[4] = { 80, 90, 96, 104 };
                return k6G15[idx & 3];
            }
            case springdsp::TankType::Accutronics3:
            {
                static constexpr int kAccu[4] = { 90, 100, 110, 118 };
                return kAccu[idx & 3];
            }
            case springdsp::TankType::StudioBX20:
            {
                static constexpr int kBX20[4] = { 96, 106, 116, 124 };
                return kBX20[idx & 3];
            }
        }
        return 90;
    }

    bool hasCenterCouplingBead() const noexcept
    {
        // Classic Accutronics 3 & BX20 Studio tanks feature counter-wound halves joined by a center coupling bead
        return currentTank != springdsp::TankType::Surf6G15;
    }

    juce::Colour getTankAccent() const noexcept
    {
        switch (currentTank)
        {
            case springdsp::TankType::Surf6G15:     return Colors::accentAmber;
            case springdsp::TankType::Accutronics3: return Colors::accentEmerald;
            case springdsp::TankType::StudioBX20:   return Colors::accentCyan;
        }
        return Colors::accentAmber;
    }

    juce::String getTankSpecText() const
    {
        switch (currentTank)
        {
            case springdsp::TankType::Surf6G15:     return "6G15 SURF  //  2-SPRING HIGH-DISPERSION TANK";
            case springdsp::TankType::Accutronics3: return "ACCUTRONICS 3  //  3-SPRING CLASSIC AMP TANK";
            case springdsp::TankType::StudioBX20:   return "BX20 STUDIO  //  4-SPRING LONG TORSIONAL TANK";
        }
        return {};
    }

    void resetWaves() noexcept
    {
        for (int s = 0; s < 4; ++s)
        {
            waveU[s].fill (0.0f);
            waveV[s].fill (0.0f);
            kickJoltDisp[s] = 0.0f;
            kickJoltVel[s]  = 0.0f;
        }
    }

    void injectEndImpulse (int s, float amp) noexcept
    {
        auto& v = waveV[s];
        v[1] += amp * 0.45f;
        v[2] += amp * 0.90f;
        v[3] += amp * 1.00f;
        v[4] += amp * 0.60f;
        v[5] += amp * 0.25f;
    }

    void injectChassisKick (float intensity) noexcept
    {
        kickFlash = juce::jlimit (0.4f, 1.2f, intensity);
        const int numSprings = getNumSpringsForTank();
        for (int s = 0; s < numSprings; ++s)
        {
            const float sign = (s % 2 == 0) ? 1.0f : -1.0f;
            // Strong longitudinal slinky shock from both mounting ends inward
            injectEndImpulse (s, sign * 1.35f * intensity);
            waveV[s][kNodes - 2] -= sign * 0.55f * intensity;
            waveV[s][kNodes - 3] -= sign * 0.95f * intensity;
            waveV[s][kNodes - 4] -= sign * 0.65f * intensity;

            // Modest, fast-damped mechanical chassis rattle (realistic, never cartoonish)
            kickJoltVel[s] += sign * (14.0f + static_cast<float> (s) * 3.0f) * intensity;
        }
    }

    void injectLocalizedPluck (float clickU, float clickY, float intensity) noexcept
    {
        kickFlash = juce::jlimit (0.35f, 1.0f, intensity * 0.85f);
        const auto inner     = getLocalBounds().toFloat().reduced (3.0f);
        const int numSprings = getNumSpringsForTank();
        const float topPad   = 19.0f;
        const float botPad   = 17.0f;
        const float usableH  = inner.getHeight() - topPad - botPad;

        const int centerNode = juce::jlimit (3, kNodes - 4, static_cast<int> (std::round (clickU * static_cast<float> (kNodes - 1))));

        for (int s = 0; s < numSprings; ++s)
        {
            const float sy   = getSpringCenterY (inner, s, numSprings, topPad, usableH);
            const float dist = std::abs (clickY - sy);
            const float prox = juce::jlimit (0.30f, 1.0f, 1.0f - dist / 90.0f);
            const float amp  = 1.25f * intensity * prox;

            // Bipolar longitudinal compression wave radiating left & right from the pluck point!
            auto& v = waveV[s];
            v[centerNode - 2] -= amp * 0.45f;
            v[centerNode - 1] -= amp * 0.95f;
            v[centerNode + 1] += amp * 0.95f;
            v[centerNode + 2] += amp * 0.45f;

            const float sign = (s % 2 == 0) ? 1.0f : -1.0f;
            kickJoltVel[s] += sign * 11.0f * intensity * prox;
        }
        wasActiveLastFrame = true;
    }

    float sampleWaveU (int springIdx, float normPos) const noexcept
    {
        const float fIdx = juce::jlimit (0.0f, static_cast<float> (kNodes - 1), normPos * static_cast<float> (kNodes - 1));
        const int i0     = static_cast<int> (fIdx);
        const int i1     = std::min (kNodes - 1, i0 + 1);
        const float frac = fIdx - static_cast<float> (i0);
        const auto& u    = waveU[springIdx];
        return u[static_cast<size_t> (i0)] + frac * (u[static_cast<size_t> (i1)] - u[static_cast<size_t> (i0)]);
    }

    void rebuildBackdropCache()
    {
        const int w = getWidth();
        const int h = getHeight();
        if (w <= 0 || h <= 0)
            return;

        backdropDirty  = false;
        cachedBackdrop = juce::Image (juce::Image::ARGB, w, h, true);
        juce::Graphics g (cachedBackdrop);

        const auto bounds     = getLocalBounds().toFloat();
        const auto inner      = bounds.reduced (3.0f);
        const auto tankAccent = getTankAccent();

        // 1. Deep recessed smoked-glass tank chamber
        g.setColour (juce::Colour (0xff07090c));
        g.fillRoundedRectangle (bounds, 6.0f);

        {
            juce::Graphics::ScopedSaveState clipState (g);
            juce::Path clipPath;
            clipPath.addRoundedRectangle (inner, 4.0f);
            g.reduceClipRegion (clipPath);

            // Internal brushed steel pan gradient (stamped reverb chassis floor)
            juce::ColourGradient panGrad (juce::Colour (0xff11151b), inner.getX(), inner.getY(),
                                          juce::Colour (0xff080a0e), inner.getX(), inner.getBottom(), false);
            g.setGradientFill (panGrad);
            g.fillRect (inner);

            // Subtle stamped chassis pan ribs & side channel ledges
            g.setColour (juce::Colours::white.withAlpha (0.024f));
            for (int r = 1; r <= 5; ++r)
            {
                const float rx = inner.getX() + inner.getWidth() * (static_cast<float> (r) / 6.0f);
                g.drawLine (rx, inner.getY() + 8.0f, rx, inner.getBottom() - 8.0f, 1.0f);
            }
            g.setColour (juce::Colours::black.withAlpha (0.30f));
            g.drawHorizontalLine (static_cast<int> (inner.getY() + 18.0f), inner.getX() + 36.0f, inner.getRight() - 36.0f);
            g.drawHorizontalLine (static_cast<int> (inner.getBottom() - 17.0f), inner.getX() + 36.0f, inner.getRight() - 36.0f);

            // Static Left (DRV) & Right (RCV) Electromagnetic Transducer Coils
            const float coilW    = 34.0f;
            const auto leftCoil  = inner.withWidth (coilW).reduced (4.0f, 10.0f);
            const auto rightCoil = inner.withLeft (inner.getRight() - coilW).reduced (4.0f, 10.0f);
            drawTransducerBody (g, leftCoil,  true);
            drawTransducerBody (g, rightCoil, false);

            // Subtle HUD engraved tank spec & hint
            g.setFont (juce::Font (juce::FontOptions (9.5f, juce::Font::bold)));
            g.setColour (tankAccent.withAlpha (0.80f));
            g.drawText (getTankSpecText(),
                        inner.reduced (42.0f, 4.0f).withHeight (13.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);

            g.setFont (juce::Font (juce::FontOptions (8.5f, juce::Font::plain)));
            g.setColour (Colors::textSecondary.withAlpha (0.65f));
            g.drawText ("CLICK SPRINGS TO PLUCK",
                        inner.reduced (42.0f, 3.0f).withTop (inner.getBottom() - 15.0f).toNearestInt(),
                        juce::Justification::centredRight, false);

            // Smoked glass diagonal highlight reflection
            juce::ColourGradient glassRefl (juce::Colours::white.withAlpha (0.05f),
                                            inner.getX(), inner.getY(),
                                            juce::Colours::transparentWhite,
                                            inner.getX() + inner.getWidth() * 0.35f,
                                            inner.getY() + inner.getHeight() * 0.72f, false);
            g.setGradientFill (glassRefl);
            g.fillRect (inner);
        }

        // Outer metallic bezel frame around viewing window
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawRoundedRectangle (bounds.reduced (1.5f), 5.0f, 2.0f);
        g.setColour (Colors::borderSubtle.withAlpha (0.75f));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 6.0f, 1.0f);
    }

    static void drawTransducerBody (juce::Graphics& g,
                                    juce::Rectangle<float> rect,
                                    bool isInput)
    {
        // Laminated steel E-core housing bracket
        juce::ColourGradient housing (juce::Colour (0xff2c333f), rect.getX(), rect.getY(),
                                      juce::Colour (0xff14181f), rect.getRight(), rect.getY(), false);
        g.setGradientFill (housing);
        g.fillRoundedRectangle (rect, 3.0f);
        g.setColour (juce::Colour (0xff465060).withAlpha (0.65f));
        g.drawRoundedRectangle (rect, 3.0f, 0.9f);

        // Copper electromagnetic bobbin core
        const auto bobbin = rect.reduced (5.0f, 12.0f);
        juce::ColourGradient copper (juce::Colour (0xff9a5828), bobbin.getX(), bobbin.getY(),
                                     juce::Colour (0xff4c2912), bobbin.getX(), bobbin.getBottom(), false);
        g.setGradientFill (copper);
        g.fillRoundedRectangle (bobbin, 2.0f);

        // Fine enameled wire coil windings
        g.setColour (juce::Colour (0xffd68e4d).withAlpha (0.35f));
        for (float y = bobbin.getY() + 3.0f; y < bobbin.getBottom() - 2.0f; y += 3.0f)
            g.drawHorizontalLine (static_cast<int> (y), bobbin.getX() + 1.0f, bobbin.getRight() - 1.0f);

        g.setColour (Colors::textSecondary.withAlpha (0.8f));
        g.setFont (juce::Font (juce::FontOptions (7.5f, juce::Font::bold)));
        g.drawText (isInput ? "DRV" : "RCV",
                    rect.withTop (rect.getBottom() - 11.0f).toNearestInt(),
                    juce::Justification::centred, false);
    }

    static void drawTransducerLed (juce::Graphics& g,
                                   juce::Rectangle<float> rect,
                                   juce::Colour accent,
                                   float activity)
    {
        const float lx = rect.getCentreX();
        const float ly = rect.getY() + 6.5f;
        if (activity > 0.05f)
        {
            g.setColour (accent.withAlpha (activity * 0.45f));
            g.fillEllipse (lx - 5.0f, ly - 5.0f, 10.0f, 10.0f);
        }
        g.setColour (accent.withAlpha (0.25f + 0.75f * activity));
        g.fillEllipse (lx - 2.2f, ly - 2.2f, 4.4f, 4.4f);
    }

    void drawRealisticSpring (juce::Graphics& g,
                              int idx,
                              int numSprings,
                              float startX,
                              float endX,
                              float baseY,
                              juce::Colour accent) const
    {
        const int   numCoils = getCoilCountForSpring (idx);
        const float baseR    = (numSprings == 2) ? 5.3f : (numSprings == 3 ? 4.35f : 3.65f);
        const float wireW    = (numSprings == 2) ? 1.30f : (numSprings == 3 ? 1.15f : 1.02f);

        // Straight mounting lead wires & ferrite coupling beads at both transducer armatures
        const float leadLen   = 11.0f;
        const float coilStart = startX + leadLen;
        const float coilEnd   = endX - leadLen;
        const float coilSpan  = juce::jmax (20.0f, coilEnd - coilStart);
        const float restPitch = coilSpan / static_cast<float> (numCoils);

        // Very modest damped chassis rattle ONLY during physical Kick/Pluck (0 during normal audio!)
        const float kickAmpY  = kickJoltDisp[idx] * 2.4f;
        const float energy    = smoothEnergy[idx];
        const bool  counterWound = hasCenterCouplingBead();
        const int   midCoil   = numCoils / 2;

        // Cast shadow on brushed steel tank pan underneath the spring
        g.setColour (juce::Colours::black.withAlpha (0.36f));
        g.fillRoundedRectangle (coilStart - 2.0f, baseY + baseR * 0.55f + 2.5f, coilSpan + 4.0f, baseR * 0.85f, baseR * 0.4f);

        // End ferrite armature beads (coupled to DRV & RCV magnetic pole gaps) + end hook leads
        const float firstYTop = baseY - baseR;
        g.setColour (juce::Colour (0xff2d333d));
        g.fillRoundedRectangle (startX - 2.0f, baseY - 2.8f, 6.0f, 5.6f, 1.5f);
        g.fillRoundedRectangle (endX - 4.0f,   baseY - 2.8f, 6.0f, 5.6f, 1.5f);
        g.setColour (juce::Colour (0xff8a94a6));
        g.drawLine (startX + 4.0f, baseY, coilStart - 2.0f, baseY, wireW * 0.95f);
        g.drawLine (coilStart - 2.0f, baseY, coilStart, firstYTop, wireW * 0.95f);
        g.drawLine (coilEnd, firstYTop, coilEnd + 2.0f, baseY, wireW * 0.95f);
        g.drawLine (coilEnd + 2.0f, baseY, endX - 4.0f, baseY, wireW * 0.95f);

        backPath.clear();
        frontPath.clear();
        glintPath.clear();
        waveGlowPath.clear();

        // Compute longitudinally displaced coil boundary positions (monotonically clamped so coils never invert!)
        // Longitudinal displacement is scaled in pixels proportional to coil pitch.
        const float dispScalePx = restPitch * 2.15f;
        float coilX[132];
        const int safeCoils = std::min (numCoils, 130);

        coilX[0] = coilStart;
        for (int c = 1; c < safeCoils; ++c)
        {
            const float normPos = static_cast<float> (c) / static_cast<float> (safeCoils);
            const float uVal    = sampleWaveU (idx, normPos);
            const float targetX = coilStart + normPos * coilSpan + uVal * dispScalePx;
            const float minX    = coilX[c - 1] + restPitch * 0.42f;
            const float maxX    = coilEnd - static_cast<float> (safeCoils - c) * (restPitch * 0.42f);
            coilX[c] = juce::jlimit (minX, maxX, targetX);
        }
        coilX[safeCoils] = coilEnd;

        bool hasWaveGlow = false;
        float centerBeadX = 0.5f * (coilStart + coilEnd);
        float centerBeadY = baseY;

        // Build exact C1-continuous 3D helical cubic-Bezier arcs for every turn!
        for (int c = 0; c < safeCoils; ++c)
        {
            const float x0 = coilX[c];
            const float x1 = coilX[c + 1];
            const float p  = x1 - x0;
            const float xm = 0.5f * (x0 + x1);

            // Local longitudinal compression strain (-du/dx): > 0 = compressed coils, < 0 = stretched coils
            const float strain = juce::jlimit (-0.45f, 0.58f, (restPitch - p) / restPitch);

            // Helical Poisson/torsional coupling: compressed coils subtly swell in radius, stretched neck down
            const float R = baseR * (1.0f + strain * 0.14f);

            // Subtle chassis kick offset (pinned at ends, 0 during normal audio!)
            const float normMid = (static_cast<float> (c) + 0.5f) / static_cast<float> (safeCoils);
            const float pinEnv  = 4.0f * normMid * (1.0f - normMid); // Fast parabolic pin envelope (zero trig!)
            const float cy      = baseY + kickAmpY * pinEnv;

            if (counterWound && c == midCoil)
            {
                centerBeadX = x0;
                centerBeadY = cy;
            }

            const float yTop = cy - R;
            const float yBot = cy + R;

            // Perspective 3D ring skew (flips handedness after center bead on counter-wound tanks!)
            const float handedness = (counterWound && c >= midCoil) ? -1.0f : 1.0f;
            const float skewC = R * 0.42f * 1.3333f * handedness;
            const float pOff  = p * 0.18f;

            // Back half-turn (curving behind centerline: bottom -> next top)
            backPath.startNewSubPath (xm, yBot);
            backPath.cubicTo (xm + pOff - skewC, yBot,
                              x1 - pOff - skewC, yTop,
                              x1, yTop);

            // Front half-turn (curving in front of centerline: top -> bottom)
            frontPath.startNewSubPath (x0, yTop);
            frontPath.cubicTo (x0 + pOff + skewC, yTop,
                               xm - pOff + skewC, yBot,
                               xm, yBot);

            // Upper-front specular steel glint lying directly on the front cubic-Bezier arc
            const float gx0 = x0 + p * 0.14f + skewC * 0.44f;
            const float gy0 = yTop + R * 0.17f;
            const float gx1 = x0 + p * 0.24f + skewC * 0.75f;
            const float gy1 = cy - R * 0.06f;
            glintPath.startNewSubPath (gx0, gy0);
            glintPath.lineTo (gx1, gy1);

            // Highlight coils currently carrying a longitudinal compression / torsional wave packet!
            const float localWave = std::abs (strain);
            if (localWave > 0.045f)
            {
                hasWaveGlow = true;
                waveGlowPath.startNewSubPath (x0, yTop);
                waveGlowPath.cubicTo (x0 + pOff + skewC, yTop,
                                      xm - pOff + skewC, yBot,
                                      xm, yBot);
            }
        }

        // Layer 1: Dark shadowed rear wire turns (behind front turns)
        g.setColour (juce::Colour (0xff343c48));
        g.strokePath (backPath, juce::PathStrokeType (wireW * 0.92f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

        // Layer 2: Bright brushed spring-steel front wire turns (crossing cleanly in front!)
        const float sheenMix = juce::jlimit (0.0f, 0.45f, energy * 0.35f + kickFlash * 0.3f);
        g.setColour (juce::Colour (0xffadb7c6).interpolatedWith (accent.brighter (0.35f), sheenMix));
        g.strokePath (frontPath, juce::PathStrokeType (wireW, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

        // Layer 3: Fine chrome specular glint along the upper-front ridge of every coil
        g.setColour (juce::Colour (0xffeef4ff).withAlpha (0.42f + sheenMix * 0.35f));
        g.strokePath (glintPath, juce::PathStrokeType (0.58f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));

        // Layer 4: Traveling longitudinal wave-front highlight (accent light gliding over compressed/stretched coils!)
        if (hasWaveGlow)
        {
            const float waveAlpha = juce::jlimit (0.18f, 0.78f, 0.25f + energy * 0.45f + kickFlash * 0.40f);
            g.setColour (accent.withAlpha (waveAlpha * 0.32f));
            g.strokePath (waveGlowPath, juce::PathStrokeType (wireW * 2.8f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
            g.setColour (accent.brighter (0.45f).withAlpha (waveAlpha));
            g.strokePath (waveGlowPath, juce::PathStrokeType (wireW * 1.05f, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
        }

        // Authentic center counter-wound coupling/damping bead (slides longitudinally with the center node!)
        if (counterWound)
        {
            const float bw = 5.5f;
            const float bh = baseR * 1.45f;
            const auto beadRect = juce::Rectangle<float> (centerBeadX - bw * 0.5f, centerBeadY - bh * 0.5f, bw, bh);
            g.setColour (juce::Colour (0xff1c2028));
            g.fillRoundedRectangle (beadRect.expanded (0.6f), 1.6f);
            g.setColour (juce::Colour (0xff9b7d4e)); // Warm brass coupling ferrule
            g.fillRoundedRectangle (beadRect, 1.4f);
            g.setColour (juce::Colour (0xffdec492).withAlpha (0.75f));
            g.drawHorizontalLine (static_cast<int> (beadRect.getY() + 1.5f), beadRect.getX() + 1.0f, beadRect.getRight() - 1.0f);
        }
    }

    juce::Image cachedBackdrop;
    bool backdropDirty      = true;
    bool wasActiveLastFrame = true;

    mutable juce::Path backPath;
    mutable juce::Path frontPath;
    mutable juce::Path glintPath;
    mutable juce::Path waveGlowPath;

    springdsp::TankType currentTank = springdsp::TankType::Surf6G15;
    float driveLevel     = 0.25f;
    float decayTime      = 2.6f;
    float prevInputLevel = 0.0f;
    float kickFlash      = 0.0f;
    uint32_t lastKickCounter = 0;

    std::array<std::array<float, kNodes>, 4> waveU {};
    std::array<std::array<float, kNodes>, 4> waveV {};
    std::array<float, 4> smoothEnergy  { 0.0f, 0.0f, 0.0f, 0.0f };
    std::array<float, 4> sustainPhase  { 0.0f, 1.5f, 3.1f, 4.7f };
    std::array<float, 4> kickJoltDisp  { 0.0f, 0.0f, 0.0f, 0.0f };
    std::array<float, 4> kickJoltVel   { 0.0f, 0.0f, 0.0f, 0.0f };
};

} // namespace rackui
