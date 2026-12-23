/*
  ==============================================================================

    PluginEditor.h
    Studio Spring Reverb — Multi-Tank Physical-Modeling AudioProcessor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "RackLookAndFeel.h"
#include "SpringVisualizer.h"
#include "LevelMeter.h"
#include <array>
#include <functional>
#include <memory>

//==============================================================================
class StudioSpringReverbAudioProcessorEditor  : public juce::AudioProcessorEditor,
                                                private juce::Timer
{
public:
    static constexpr int kBaseWidth  = 930;
    static constexpr int kBaseHeight = 410;

    explicit StudioSpringReverbAudioProcessorEditor (StudioSpringReverbAudioProcessor&);
    ~StudioSpringReverbAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct KnobControl
    {
        juce::Slider slider;
        juce::Label  titleLabel;
        juce::Label  valueLabel;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        std::function<juce::String (double)> formatter;

        void updateValueText()
        {
            if (formatter)
                valueLabel.setText (formatter (slider.getValue()), juce::dontSendNotification);
        }
    };

    /**
     * Studio-rack styled preset selector button that rescans the external XML
     * preset directory on click and opens a recursive folder/submenu PopupMenu.
     */
    struct PresetSelectorButton : public juce::Button
    {
        PresetSelectorButton();
        void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    };

    /**
     * Fixed-coordinate logical 19" studio rack canvas (930x410) scaled proportionally
     * via AffineTransform so hardware graphics, knobs, and meters scale cleanly together.
     */
    struct ScaledContentView : public juce::Component
    {
        explicit ScaledContentView (StudioSpringReverbAudioProcessorEditor& owner);
        void paint (juce::Graphics& g) override;
        void resized() override;

        StudioSpringReverbAudioProcessorEditor& owner;
    };

    void timerCallback() override;
    void setupKnob (KnobControl& knob,
                    const char* paramID,
                    const juce::String& title,
                    juce::Colour accentColour,
                    std::function<juce::String (double)> valueFormatter);
    void setTankFromButton (int tankIndex);
    void syncTankButtons();

    void updatePresetLabel();
    void selectPreset (int index);
    void showPresetMenu();
    void showSavePresetDialog();
    void openPresetFolder();

    StudioSpringReverbAudioProcessor& audioProcessor;
    rackui::RackLookAndFeel     rackLnf;
    ScaledContentView           content;

    // Top bar external XML preset controls (< [Preset Menu] > [SAVE])
    juce::TextButton      prevPresetBtn { "<" };
    PresetSelectorButton  presetMenuBtn;
    juce::TextButton      nextPresetBtn { ">" };
    juce::TextButton      savePresetBtn { "SAVE" };
    std::unique_ptr<juce::FileChooser> fileChooser;

    rackui::RackLedButton tankBtnSurf  { "6G15 SURF",    rackui::Colors::accentAmber,   false };
    rackui::RackLedButton tankBtnAccu  { "ACCUTRONICS",  rackui::Colors::accentEmerald, false };
    rackui::RackLedButton tankBtnBX20  { "BX20 STUDIO",  rackui::Colors::accentCyan,    false };
    rackui::RackLedButton killDryBtn   { "KILL DRY",     rackui::Colors::accentRed,     false };
    rackui::RackLedButton kickBtn      { "KICK",         rackui::Colors::accentOrange,  true  };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> killDryAttachment;

    // Centerpiece spring viewport + stereo LED output meter
    rackui::SpringTankVisualizer springVisualizer;
    rackui::StereoLedMeter       outputMeter;

    // 10 Studio-Rack rotary knobs
    KnobControl knobDrive;
    KnobControl knobPreDelay;
    KnobControl knobDecay;
    KnobControl knobDrip;
    KnobControl knobTone;
    KnobControl knobLoCut;
    KnobControl knobHiCut;
    KnobControl knobWidth;
    KnobControl knobMix;
    KnobControl knobOutput;

    // Cached module frame bounds for painting
    juce::Rectangle<float> modInputTankBounds;
    juce::Rectangle<float> modToneEqBounds;
    juce::Rectangle<float> modOutputBounds;
    juce::Rectangle<float> brandArea;

    int lastSyncedTankIndex = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioSpringReverbAudioProcessorEditor)
};
