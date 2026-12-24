/*
  ==============================================================================

    PluginEditor.cpp
    Studio Spring Reverb — Multi-Tank Physical-Modeling AudioProcessor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
StudioSpringReverbAudioProcessorEditor::PresetSelectorButton::PresetSelectorButton()
    : juce::Button ("PresetSelector")
{
}

void StudioSpringReverbAudioProcessorEditor::PresetSelectorButton::paintButton (
    juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    auto fill = rackui::Colors::panelRecess;
    if (shouldDrawButtonAsDown)
        fill = fill.brighter (0.12f);
    else if (shouldDrawButtonAsHighlighted)
        fill = fill.brighter (0.05f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (shouldDrawButtonAsHighlighted ? rackui::Colors::accentAmber.withAlpha (0.65f)
                                               : rackui::Colors::borderSubtle);
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

    auto textArea = bounds.withTrimmedLeft (8.0f).withTrimmedRight (20.0f);
    g.setColour (rackui::Colors::accentAmber);
    g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    g.drawFittedText (getButtonText(), textArea.toNearestInt(), juce::Justification::centredLeft, 1);

    // Small crisp down-arrow matching RackLookAndFeel
    const float ax = bounds.getRight() - 10.5f;
    const float ay = bounds.getCentreY() - 2.0f;
    juce::Path arrow;
    arrow.startNewSubPath (ax - 3.5f, ay);
    arrow.lineTo (ax, ay + 4.0f);
    arrow.lineTo (ax + 3.5f, ay);
    g.setColour (rackui::Colors::textSecondary);
    g.strokePath (arrow, juce::PathStrokeType (1.5f));
}

//==============================================================================
StudioSpringReverbAudioProcessorEditor::ScaledContentView::ScaledContentView (
    StudioSpringReverbAudioProcessorEditor& ownerRef)
    : owner (ownerRef)
{
}

void StudioSpringReverbAudioProcessorEditor::ScaledContentView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    constexpr float earW = 28.0f;

    // 1. Brushed dark aluminum faceplate
    const auto faceplate = bounds.reduced (earW, 0.0f);
    rackui::RackLookAndFeel::drawBrushedFaceplate (g, faceplate);

    // 2. Left & Right 19-inch Studio Rack Ears
    rackui::RackLookAndFeel::drawRackEar (g, bounds.withWidth (earW), true);
    rackui::RackLookAndFeel::drawRackEar (g, bounds.withLeft (bounds.getRight() - earW), false);

    // 3. Top Header Engraving: "STUDIO" (white) + "SPRING REVERB" (orange/amber)
    {
        const auto titleFont = juce::Font (juce::FontOptions (13.5f, juce::Font::bold));
        g.setFont (titleFont);

        const juce::String studioStr ("STUDIO ");
        const float studioW = juce::GlyphArrangement::getStringWidth (titleFont, studioStr);
        const auto titleRow = owner.brandArea.withHeight (19.0f);

        g.setColour (juce::Colours::white);
        g.drawText (studioStr, titleRow.withWidth (studioW + 2.0f).toNearestInt(), juce::Justification::centredLeft, false);

        g.setColour (rackui::Colors::accentAmber);
        g.drawText ("SPRING REVERB", titleRow.withTrimmedLeft (studioW).toNearestInt(), juce::Justification::centredLeft, false);

        g.setColour (rackui::Colors::textSecondary.withAlpha (0.85f));
        g.setFont (juce::Font (juce::FontOptions (8.5f, juce::Font::bold)));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("HABA THE JUT  \xe2\x80\xa2  MULTI-TANK")),
                    owner.brandArea.withTop (owner.brandArea.getY() + 18.0f).toNearestInt(),
                    juce::Justification::centredLeft, false);
    }

    // Subtle hairline separator under top rack bar
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawHorizontalLine (51, faceplate.getX() + 10.0f, faceplate.getRight() - 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine (52, faceplate.getX() + 10.0f, faceplate.getRight() - 10.0f);

    // 4. Three Engraved Rack Control Modules
    rackui::RackLookAndFeel::drawModuleFrame (g, owner.modInputTankBounds, "INPUT & TANK", rackui::Colors::accentAmber);
    rackui::RackLookAndFeel::drawModuleFrame (g, owner.modToneEqBounds,    "TONE & EQ",    rackui::Colors::accentCyan);
    rackui::RackLookAndFeel::drawModuleFrame (g, owner.modOutputBounds,    "OUTPUT",       rackui::Colors::accentEmerald);
}

void StudioSpringReverbAudioProcessorEditor::ScaledContentView::resized()
{
    constexpr int earW = 28;
    constexpr int padX = 14;
    const int contentX = earW + padX;                  // 42
    const int contentW = getWidth() - 2 * contentX;    // 846

    // Row 1: Top Header Bar (y = 11 .. 45)
    owner.brandArea = juce::Rectangle<float> (static_cast<float> (contentX), 11.0f, 176.0f, 34.0f);

    const int topY = 16;
    const int btnH = 26;

    // External XML preset strip: < [Preset Menu] > [SAVE]
    owner.prevPresetBtn.setBounds (contentX + 180, topY, 20,  btnH);
    owner.presetMenuBtn.setBounds (contentX + 202, topY, 128, btnH);
    owner.nextPresetBtn.setBounds (contentX + 332, topY, 20,  btnH);
    owner.savePresetBtn.setBounds (contentX + 355, topY, 40,  btnH);

    // Tank selector buttons
    const int tankX = contentX + 403;
    owner.tankBtnSurf.setBounds (tankX,       topY, 88,  btnH);
    owner.tankBtnAccu.setBounds (tankX + 92,  topY, 102, btnH);
    owner.tankBtnBX20.setBounds (tankX + 198, topY, 96,  btnH);

    // Kill Dry & Kick on far right
    owner.killDryBtn.setBounds (contentX + contentW - 140, topY, 72, btnH);
    owner.kickBtn.setBounds    (contentX + contentW - 64,  topY, 64, btnH);

    // Row 2: Spring Tank Viewport + Stereo LED Meter (y = 60 .. 228)
    const int midY   = 60;
    const int midH   = 168;
    const int meterW = 78;
    const int midGap = 10;

    owner.springVisualizer.setBounds (contentX, midY, contentW - meterW - midGap, midH);
    owner.outputMeter.setBounds      (contentX + contentW - meterW, midY, meterW, midH);

    // Row 3: 3 Hardware Control Modules (y = 238 .. 396)
    const int modY   = 238;
    const int modH   = 158;
    const int modGap = 10;

    const int mod1W = 332; // 4 knobs
    const int mod2W = 247; // 3 knobs
    const int mod3W = contentW - mod1W - mod2W - 2 * modGap; // 247 (3 knobs)

    owner.modInputTankBounds = juce::Rectangle<float> (static_cast<float> (contentX),                           static_cast<float> (modY), static_cast<float> (mod1W), static_cast<float> (modH));
    owner.modToneEqBounds    = juce::Rectangle<float> (static_cast<float> (contentX + mod1W + modGap),          static_cast<float> (modY), static_cast<float> (mod2W), static_cast<float> (modH));
    owner.modOutputBounds    = juce::Rectangle<float> (static_cast<float> (contentX + mod1W + mod2W + 2*modGap),static_cast<float> (modY), static_cast<float> (mod3W), static_cast<float> (modH));

    auto layoutKnobRow = [] (juce::Rectangle<float> modBounds, std::initializer_list<KnobControl*> knobs)
    {
        const int count = static_cast<int> (knobs.size());
        const auto inner = modBounds.toNearestInt().withTrimmedTop (22).reduced (6, 4);
        const int slotW = inner.getWidth() / count;
        int idx = 0;

        for (auto* k : knobs)
        {
            const auto slot = juce::Rectangle<int> (inner.getX() + idx * slotW, inner.getY(), slotW, inner.getHeight());
            k->titleLabel.setBounds (slot.getX(), slot.getY(), slot.getWidth(), 16);

            const int knobSize = 68;
            const int kx = slot.getCentreX() - knobSize / 2;
            const int ky = slot.getY() + 18;
            k->slider.setBounds (kx, ky, knobSize, knobSize);

            k->valueLabel.setBounds (slot.getX(), ky + knobSize + 4, slot.getWidth(), 16);
            ++idx;
        }
    };

    layoutKnobRow (owner.modInputTankBounds, { &owner.knobDrive, &owner.knobPreDelay, &owner.knobDecay, &owner.knobDrip });
    layoutKnobRow (owner.modToneEqBounds,    { &owner.knobTone, &owner.knobLoCut, &owner.knobHiCut });
    layoutKnobRow (owner.modOutputBounds,    { &owner.knobWidth, &owner.knobMix, &owner.knobOutput });
}

//==============================================================================
void StudioSpringReverbAudioProcessorEditor::updatePresetLabel()
{
    presetMenuBtn.setButtonText (audioProcessor.getPresetManager().getCurrentPresetName());
}

void StudioSpringReverbAudioProcessorEditor::selectPreset (int index)
{
    audioProcessor.loadPresetByIndex (index);
    updatePresetLabel();
    syncTankButtons();
}

void StudioSpringReverbAudioProcessorEditor::openPresetFolder()
{
    const auto dir = springpresets::PresetManager::getPresetsRootDirectory();
    dir.createDirectory();
   #if JUCE_LINUX
    dir.startAsProcess();
   #else
    dir.revealToUser();
   #endif
}

void StudioSpringReverbAudioProcessorEditor::showSavePresetDialog()
{
    auto& pm = audioProcessor.getPresetManager();
    const auto defaultDir = pm.getSuggestedSaveDirectory();
    const auto currentName = pm.getCurrentPresetName();
    const auto suggestedFile = defaultDir.getChildFile (
        (currentName.isNotEmpty() ? currentName : juce::String ("New Preset")) + ".xml");

    fileChooser = std::make_unique<juce::FileChooser> (
        "Save Studio Spring Reverb Preset",
        suggestedFile,
        "*.xml");

    constexpr int chooserFlags = juce::FileBrowserComponent::saveMode
                               | juce::FileBrowserComponent::canSelectFiles
                               | juce::FileBrowserComponent::warnAboutOverwriting;

    juce::Component::SafePointer<StudioSpringReverbAudioProcessorEditor> safeThis (this);
    fileChooser->launchAsync (chooserFlags, [safeThis] (const juce::FileChooser& fc)
    {
        if (safeThis == nullptr)
            return;

        const auto chosen = fc.getResult();
        if (chosen != juce::File())
        {
            safeThis->audioProcessor.saveCurrentPresetToFile (chosen);
            safeThis->updatePresetLabel();
        }
    });
}

void StudioSpringReverbAudioProcessorEditor::showPresetMenu()
{
    auto& pm = audioProcessor.getPresetManager();
    pm.rescan();

    static constexpr int kActionSaveAs         = 1;
    static constexpr int kActionOpenFolder     = 2;
    static constexpr int kActionRescan         = 3;
    static constexpr int kActionRestoreFactory = 4;
    static constexpr int kPresetIdBase         = 100;

    juce::PopupMenu menu;
    pm.populatePopupMenu (menu, kPresetIdBase);

    if (pm.getNumPresets() == 0)
        menu.addItem (-1, "(No XML presets found)", false, false);

    menu.addSeparator();
    menu.addItem (kActionSaveAs,         "Save Preset As...");
    menu.addItem (kActionOpenFolder,     "Open Preset Folder");
    menu.addItem (kActionRescan,         "Rescan Presets");
    menu.addItem (kActionRestoreFactory, "Restore Factory Presets");

    juce::Component::SafePointer<StudioSpringReverbAudioProcessorEditor> safeThis (this);
    auto options = juce::PopupMenu::Options()
        .withTargetComponent (&presetMenuBtn)
        .withMinimumWidth (std::max (180, presetMenuBtn.getWidth()));

    menu.showMenuAsync (options, [safeThis] (int result)
    {
        if (safeThis == nullptr || result <= 0)
            return;

        if (result >= kPresetIdBase)
        {
            safeThis->selectPreset (result - kPresetIdBase);
        }
        else if (result == kActionSaveAs)
        {
            safeThis->showSavePresetDialog();
        }
        else if (result == kActionOpenFolder)
        {
            safeThis->openPresetFolder();
        }
        else if (result == kActionRescan)
        {
            safeThis->audioProcessor.getPresetManager().rescan();
            safeThis->updatePresetLabel();
        }
        else if (result == kActionRestoreFactory)
        {
            safeThis->audioProcessor.getPresetManager().restoreFactoryPresets();
            safeThis->updatePresetLabel();
        }
    });
}

//==============================================================================
StudioSpringReverbAudioProcessorEditor::StudioSpringReverbAudioProcessorEditor (StudioSpringReverbAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p), content (*this)
{
    setLookAndFeel (&rackLnf);

    // 1. External XML Preset Selector (< [Preset Menu] > [SAVE])
    updatePresetLabel();
    presetMenuBtn.setTooltip ("Browse XML presets (" + springpresets::PresetManager::getPresetsRootDirectory().getFullPathName() + ")");
    presetMenuBtn.onClick = [this] { showPresetMenu(); };

    prevPresetBtn.setTooltip ("Previous preset");
    prevPresetBtn.onClick = [this]
    {
        auto& pm = audioProcessor.getPresetManager();
        const int count = pm.getNumPresets();
        if (count <= 0)
            return;
        const int cur = std::max (0, pm.getCurrentPresetIndex());
        selectPreset ((cur - 1 + count) % count);
    };

    nextPresetBtn.setTooltip ("Next preset");
    nextPresetBtn.onClick = [this]
    {
        auto& pm = audioProcessor.getPresetManager();
        const int count = pm.getNumPresets();
        if (count <= 0)
            return;
        const int cur = pm.getCurrentPresetIndex();
        selectPreset ((cur + 1) % count);
    };

    savePresetBtn.setTooltip ("Save current settings as XML preset");
    savePresetBtn.onClick = [this] { showSavePresetDialog(); };

    content.addAndMakeVisible (prevPresetBtn);
    content.addAndMakeVisible (presetMenuBtn);
    content.addAndMakeVisible (nextPresetBtn);
    content.addAndMakeVisible (savePresetBtn);

    // 2. Tank Model Selector Buttons
    tankBtnSurf.setClickingTogglesState (false);
    tankBtnAccu.setClickingTogglesState (false);
    tankBtnBX20.setClickingTogglesState (false);

    tankBtnSurf.onClick = [this] { setTankFromButton (0); };
    tankBtnAccu.onClick = [this] { setTankFromButton (1); };
    tankBtnBX20.onClick = [this] { setTankFromButton (2); };

    content.addAndMakeVisible (tankBtnSurf);
    content.addAndMakeVisible (tankBtnAccu);
    content.addAndMakeVisible (tankBtnBX20);

    // 3. Kill Dry Toggle
    killDryBtn.setClickingTogglesState (true);
    content.addAndMakeVisible (killDryBtn);
    killDryAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        audioProcessor.getAPVTS(), ParamIDs::killDry, killDryBtn);

    // 4. Tactile Mechanical KICK Button
    kickBtn.setTooltip ("Strike the spring tank mechanically");
    kickBtn.onClick = [this]
    {
        audioProcessor.triggerKick (1.0f);
        kickBtn.triggerFlash();
    };
    content.addAndMakeVisible (kickBtn);

    // 5. Centerpiece Live Spring Tank Visualizer & Stereo LED Output Meter
    springVisualizer.onPluckSpring = [this] (float intensity)
    {
        audioProcessor.triggerKick (intensity);
        kickBtn.triggerFlash();
    };
    content.addAndMakeVisible (springVisualizer);
    content.addAndMakeVisible (outputMeter);

    // 6. Configure the 10 Studio-Rack Rotary Knobs
    auto fmtPercent = [] (double v) { return juce::String (juce::roundToInt (v)) + " %"; };
    auto fmtSignedPercent = [] (double v)
    {
        const int iv = juce::roundToInt (v);
        return (iv > 0 ? "+" : "") + juce::String (iv) + " %";
    };
    auto fmtMs = [] (double v)
    {
        return (v < 10.0) ? (juce::String (v, 1) + " ms")
                          : (juce::String (juce::roundToInt (v)) + " ms");
    };
    auto fmtSec = [] (double v) { return juce::String (v, 2) + " s"; };
    auto fmtFreq = [] (double v)
    {
        if (v >= 1000.0)
            return juce::String (v * 0.001, 1) + " kHz";
        return juce::String (juce::roundToInt (v)) + " Hz";
    };
    auto fmtDb = [] (double v) -> juce::String
    {
        if (v <= -59.5)
            return juce::String (juce::CharPointer_UTF8 ("-\xe2\x88\x9e dB"));
        return (v >= 0.05 ? "+" : "") + juce::String (v, 1) + " dB";
    };

    // Module 1: INPUT & TANK (Amber)
    setupKnob (knobDrive,    ParamIDs::drive,    "DRIVE",   rackui::Colors::accentAmber, fmtPercent);
    setupKnob (knobPreDelay, ParamIDs::preDelay, "PRE-DLY", rackui::Colors::accentAmber, fmtMs);
    setupKnob (knobDecay,    ParamIDs::decay,    "DECAY",   rackui::Colors::accentAmber, fmtSec);
    setupKnob (knobDrip,     ParamIDs::drip,     "DRIP",    rackui::Colors::accentAmber, fmtPercent);

    // Module 2: TONE & EQ (Cyan)
    setupKnob (knobTone,     ParamIDs::tone,     "TONE",    rackui::Colors::accentCyan, fmtSignedPercent);
    setupKnob (knobLoCut,    ParamIDs::loCut,    "LO-CUT",  rackui::Colors::accentCyan, fmtFreq);
    setupKnob (knobHiCut,    ParamIDs::hiCut,    "HI-CUT",  rackui::Colors::accentCyan, fmtFreq);

    // Module 3: OUTPUT (Emerald)
    setupKnob (knobWidth,    ParamIDs::width,    "WIDTH",   rackui::Colors::accentEmerald, fmtPercent);
    setupKnob (knobMix,      ParamIDs::mix,      "MIX",     rackui::Colors::accentEmerald, fmtPercent);
    setupKnob (knobOutput,   ParamIDs::output,   "OUTPUT",  rackui::Colors::accentEmerald, fmtDb);

    syncTankButtons();

    content.setBounds (0, 0, kBaseWidth, kBaseHeight);
    addAndMakeVisible (content);

    // Proportional resizing (75% .. 200%, locked to native aspect ratio)
    setSize (kBaseWidth, kBaseHeight);
    setResizable (true, true);
    setResizeLimits (698, 308, 1860, 820);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (static_cast<double> (kBaseWidth) / static_cast<double> (kBaseHeight));

    startTimerHz (30);
}

StudioSpringReverbAudioProcessorEditor::~StudioSpringReverbAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void StudioSpringReverbAudioProcessorEditor::setupKnob (KnobControl& knob,
                                                        const char* paramID,
                                                        const juce::String& title,
                                                        juce::Colour accentColour,
                                                        std::function<juce::String (double)> valueFormatter)
{
    knob.formatter = std::move (valueFormatter);

    knob.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knob.slider.setColour (juce::Slider::rotarySliderFillColourId, accentColour);
    knob.slider.setMouseDragSensitivity (135);

    if (auto* param = audioProcessor.getAPVTS().getParameter (paramID))
        knob.slider.setDoubleClickReturnValue (true, static_cast<double> (param->convertFrom0to1 (param->getDefaultValue())));

    knob.slider.onValueChange = [&knob] { knob.updateValueText(); };
    content.addAndMakeVisible (knob.slider);

    knob.titleLabel.setText (title, juce::dontSendNotification);
    knob.titleLabel.setJustificationType (juce::Justification::centred);
    knob.titleLabel.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
    knob.titleLabel.setColour (juce::Label::textColourId, rackui::Colors::textEngraved);
    content.addAndMakeVisible (knob.titleLabel);

    knob.valueLabel.setJustificationType (juce::Justification::centred);
    knob.valueLabel.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::plain)));
    knob.valueLabel.setColour (juce::Label::textColourId, accentColour.withAlpha (0.92f));
    content.addAndMakeVisible (knob.valueLabel);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.getAPVTS(), paramID, knob.slider);

    knob.updateValueText();
}

void StudioSpringReverbAudioProcessorEditor::setTankFromButton (int tankIndex)
{
    if (auto* param = audioProcessor.getAPVTS().getParameter (ParamIDs::tankType))
        param->setValueNotifyingHost (param->convertTo0to1 (static_cast<float> (tankIndex)));
    syncTankButtons();
}

void StudioSpringReverbAudioProcessorEditor::syncTankButtons()
{
    if (auto* raw = audioProcessor.getAPVTS().getRawParameterValue (ParamIDs::tankType))
    {
        const int idx = juce::jlimit (0, 2, static_cast<int> (std::round (raw->load (std::memory_order_relaxed))));
        if (idx != lastSyncedTankIndex)
        {
            lastSyncedTankIndex = idx;
            tankBtnSurf.setToggleState (idx == 0, juce::dontSendNotification);
            tankBtnAccu.setToggleState (idx == 1, juce::dontSendNotification);
            tankBtnBX20.setToggleState (idx == 2, juce::dontSendNotification);
        }
    }
}

//==============================================================================
void StudioSpringReverbAudioProcessorEditor::timerCallback()
{
    syncTankButtons();
    kickBtn.decayFlash();

    auto& apvts = audioProcessor.getAPVTS();
    const int tankIdx = juce::jlimit (0, 2, static_cast<int> (std::round (apvts.getRawParameterValue (ParamIDs::tankType)->load())));
    const float drive = apvts.getRawParameterValue (ParamIDs::drive)->load() * 0.01f;
    const float decay = apvts.getRawParameterValue (ParamIDs::decay)->load();

    if (springVisualizer.updateState (static_cast<springdsp::TankType> (tankIdx),
                                      drive,
                                      decay,
                                      audioProcessor.getInputLevel(),
                                      audioProcessor.getSpringEnergies(),
                                      audioProcessor.getKickVisualCounter(),
                                      audioProcessor.getKickVisualIntensity()))
    {
        springVisualizer.repaint();
    }

    if (outputMeter.setLevels (audioProcessor.getOutputLevelL(), audioProcessor.getOutputLevelR()))
        outputMeter.repaint();
}

//==============================================================================
void StudioSpringReverbAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (rackui::Colors::chassisDark);
}

void StudioSpringReverbAudioProcessorEditor::resized()
{
    const float sx = static_cast<float> (getWidth())  / static_cast<float> (kBaseWidth);
    const float sy = static_cast<float> (getHeight()) / static_cast<float> (kBaseHeight);
    content.setTransform (juce::AffineTransform::scale (sx, sy));
}
