/*
  ==============================================================================

    PluginProcessor.cpp
    Studio Spring Reverb — Multi-Tank Physical-Modeling AudioProcessor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
StudioSpringReverbAudioProcessor::StudioSpringReverbAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       ),
#else
     :
#endif
       apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    pTankType = apvts.getRawParameterValue (ParamIDs::tankType);
    pDrive    = apvts.getRawParameterValue (ParamIDs::drive);
    pPreDelay = apvts.getRawParameterValue (ParamIDs::preDelay);
    pDecay    = apvts.getRawParameterValue (ParamIDs::decay);
    pDrip     = apvts.getRawParameterValue (ParamIDs::drip);
    pTone     = apvts.getRawParameterValue (ParamIDs::tone);
    pLoCut    = apvts.getRawParameterValue (ParamIDs::loCut);
    pHiCut    = apvts.getRawParameterValue (ParamIDs::hiCut);
    pWidth    = apvts.getRawParameterValue (ParamIDs::width);
    pMix      = apvts.getRawParameterValue (ParamIDs::mix);
    pOutput   = apvts.getRawParameterValue (ParamIDs::output);
    pKillDry  = apvts.getRawParameterValue (ParamIDs::killDry);
    pKick     = apvts.getRawParameterValue (ParamIDs::kick);

    // Initialize external XML preset store (~/.config/Haba the Jut/Studio Spring Reverb/Presets)
    presetManager.initialize();
    currentProgramIndex.store (std::max (0, presetManager.getCurrentPresetIndex()), std::memory_order_relaxed);
}

StudioSpringReverbAudioProcessor::~StudioSpringReverbAudioProcessor()
{
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout StudioSpringReverbAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamIDs::tankType, 1 },
        "Tank Model",
        juce::StringArray { "6G15 Surf", "Accutronics 3", "BX20 Studio" },
        0));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::drive, 1 },
        "Tube Drive",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        28.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::preDelay, 1 },
        "Pre-Delay",
        juce::NormalisableRange<float> (0.0f, 120.0f, 0.1f, 0.55f),
        4.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::decay, 1 },
        "Decay",
        juce::NormalisableRange<float> (0.2f, 8.0f, 0.01f, 0.55f),
        2.6f,
        juce::AudioParameterFloatAttributes().withLabel ("s")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::drip, 1 },
        "Drip",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f),
        76.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::tone, 1 },
        "Tone",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 0.5f),
        5.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::loCut, 1 },
        "Lo-Cut",
        juce::NormalisableRange<float> (20.0f, 400.0f, 1.0f, 0.45f),
        90.0f,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::hiCut, 1 },
        "Hi-Cut",
        juce::NormalisableRange<float> (1500.0f, 16000.0f, 10.0f, 0.45f),
        6800.0f,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::width, 1 },
        "Stereo Width",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f),
        75.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamIDs::mix, 1 },
        "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f),
        35.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));

    {
        juce::NormalisableRange<float> outRange (-60.0f, 6.0f, 0.1f);
        outRange.setSkewForCentre (-6.0f);
        params.push_back (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { ParamIDs::output, 1 },
            "Output",
            outRange,
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
    }

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::killDry, 1 },
        "Kill Dry",
        false));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamIDs::kick, 1 },
        "Kick Trigger",
        false));

    return { params.begin(), params.end() };
}

//==============================================================================
bool StudioSpringReverbAudioProcessor::loadPresetByIndex (int index)
{
    const bool ok = presetManager.loadPresetByIndex (apvts, index);
    const int idx = presetManager.getCurrentPresetIndex();
    if (idx >= 0)
        currentProgramIndex.store (idx, std::memory_order_relaxed);
    return ok;
}

bool StudioSpringReverbAudioProcessor::saveCurrentPresetToFile (const juce::File& targetFile)
{
    const bool ok = presetManager.savePresetToFile (apvts, targetFile);
    const int idx = presetManager.getCurrentPresetIndex();
    if (idx >= 0)
        currentProgramIndex.store (idx, std::memory_order_relaxed);
    return ok;
}

//==============================================================================
const juce::String StudioSpringReverbAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool StudioSpringReverbAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool StudioSpringReverbAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool StudioSpringReverbAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double StudioSpringReverbAudioProcessor::getTailLengthSeconds() const
{
    return 8.5;
}

int StudioSpringReverbAudioProcessor::getNumPrograms()
{
    return std::max (1, presetManager.getNumPresets());
}

int StudioSpringReverbAudioProcessor::getCurrentProgram()
{
    return currentProgramIndex.load (std::memory_order_relaxed);
}

void StudioSpringReverbAudioProcessor::setCurrentProgram (int index)
{
    loadPresetByIndex (index);
}

const juce::String StudioSpringReverbAudioProcessor::getProgramName (int index)
{
    return presetManager.getPresetDisplayPath (index);
}

void StudioSpringReverbAudioProcessor::changeProgramName (int /*index*/, const juce::String& /*newName*/)
{
}

//==============================================================================
void StudioSpringReverbAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    lastKickParamState = (pKick->load (std::memory_order_relaxed) >= 0.5f);
}

void StudioSpringReverbAudioProcessor::releaseResources()
{
    engine.reset();
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool StudioSpringReverbAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
   #endif

    return true;
  #endif
}
#endif

void StudioSpringReverbAudioProcessor::triggerKick (float intensity) noexcept
{
    engine.triggerKick (intensity);
}

std::array<float, 4> StudioSpringReverbAudioProcessor::getSpringEnergies() const noexcept
{
    return {
        engine.getSpringEnergy (0),
        engine.getSpringEnergy (1),
        engine.getSpringEnergy (2),
        engine.getSpringEnergy (3)
    };
}

void StudioSpringReverbAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const auto totalNumInputChannels  = getTotalNumInputChannels();
    const auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    // Rising-edge detection on automatable Kick Trigger parameter
    const bool kickNow = (pKick->load (std::memory_order_relaxed) >= 0.5f);
    if (kickNow && ! lastKickParamState)
        engine.triggerKick (1.0f);
    lastKickParamState = kickNow;

    springdsp::StudioSpringReverbEngine::Parameters params;
    const int tankIdx = juce::jlimit (0, 2, static_cast<int> (std::round (pTankType->load (std::memory_order_relaxed))));
    params.tankType   = static_cast<springdsp::TankType> (tankIdx);
    params.drive      = pDrive->load (std::memory_order_relaxed) * 0.01f;
    params.preDelayMs = pPreDelay->load (std::memory_order_relaxed);
    params.decaySec   = pDecay->load (std::memory_order_relaxed);
    params.drip       = pDrip->load (std::memory_order_relaxed) * 0.01f;
    params.tone       = pTone->load (std::memory_order_relaxed) * 0.01f;
    params.loCutHz    = pLoCut->load (std::memory_order_relaxed);
    params.hiCutHz    = pHiCut->load (std::memory_order_relaxed);
    params.width      = pWidth->load (std::memory_order_relaxed) * 0.01f;
    params.mix        = pMix->load (std::memory_order_relaxed) * 0.01f;
    params.outputDb   = pOutput->load (std::memory_order_relaxed);
    params.killDry    = (pKillDry->load (std::memory_order_relaxed) >= 0.5f);

    engine.processBlock (buffer, params);
}

//==============================================================================
bool StudioSpringReverbAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* StudioSpringReverbAudioProcessor::createEditor()
{
    return new StudioSpringReverbAudioProcessorEditor (*this);
}

//==============================================================================
void StudioSpringReverbAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("currentProgram", currentProgramIndex.load (std::memory_order_relaxed), nullptr);
    state.setProperty ("currentPresetPath", presetManager.getCurrentPresetRelativePath(), nullptr);
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void StudioSpringReverbAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml (*xmlState);
        const int prog = static_cast<int> (tree.getProperty ("currentProgram", 0));
        const juce::String presetPath = tree.getProperty ("currentPresetPath", juce::String()).toString();
        presetManager.setCurrentPresetByRelativePath (presetPath, prog);
        currentProgramIndex.store (std::max (0, presetManager.getCurrentPresetIndex()), std::memory_order_relaxed);
        apvts.replaceState (tree);
    }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new StudioSpringReverbAudioProcessor();
}
