/*
  ==============================================================================

    PluginProcessor.h
    Studio Spring Reverb — Multi-Tank Physical-Modeling AudioProcessor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "SpringTankDSP.h"
#include "PresetManager.h"
#include <array>
#include <atomic>
#include <vector>

//==============================================================================
class StudioSpringReverbAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
    StudioSpringReverbAudioProcessor();
    ~StudioSpringReverbAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    springpresets::PresetManager& getPresetManager() noexcept { return presetManager; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    bool loadPresetByIndex (int index);
    bool saveCurrentPresetToFile (const juce::File& targetFile);

    // Mechanical Kick / Pluck trigger (safe from UI thread)
    void triggerKick (float intensity = 1.0f) noexcept;

    // Lock-free telemetry for UI
    float getInputLevel() const noexcept   { return 0.5f * (engine.getInputLevelL() + engine.getInputLevelR()); }
    float getOutputLevelL() const noexcept { return engine.getOutputLevelL(); }
    float getOutputLevelR() const noexcept { return engine.getOutputLevelR(); }
    std::array<float, 4> getSpringEnergies() const noexcept;
    uint32_t getKickVisualCounter() const noexcept   { return engine.getKickVisualCounter(); }
    float    getKickVisualIntensity() const noexcept { return engine.getKickVisualIntensity(); }

private:
    juce::AudioProcessorValueTreeState apvts;
    springpresets::PresetManager presetManager;
    springdsp::StudioSpringReverbEngine engine;

    // Cached atomic parameter pointers for zero-overhead audio-thread reads
    std::atomic<float>* pTankType = nullptr;
    std::atomic<float>* pDrive    = nullptr;
    std::atomic<float>* pPreDelay = nullptr;
    std::atomic<float>* pDecay    = nullptr;
    std::atomic<float>* pDrip     = nullptr;
    std::atomic<float>* pTone     = nullptr;
    std::atomic<float>* pLoCut    = nullptr;
    std::atomic<float>* pHiCut    = nullptr;
    std::atomic<float>* pWidth    = nullptr;
    std::atomic<float>* pMix      = nullptr;
    std::atomic<float>* pOutput   = nullptr;
    std::atomic<float>* pKillDry  = nullptr;
    std::atomic<float>* pKick     = nullptr;

    bool lastKickParamState = false;
    std::atomic<int> currentProgramIndex { 0 };

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioSpringReverbAudioProcessor)
};
