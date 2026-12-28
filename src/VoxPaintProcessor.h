// src/VoxPaintProcessor.h
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "VoxPaintEngine.h"

namespace voxpaint {

class VoxPaintProcessor : public juce::AudioProcessor,
                          public juce::AudioProcessorParameter::Listener {
public:
    VoxPaintProcessor();
    ~VoxPaintProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "VoxPaint"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return engine.getTailLengthSeconds(); }

    int getNumPrograms() override { return 12; }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return paramBypass; }

    void parameterValueChanged(int parameterIndex, float newValue) override;
    void parameterGestureChanged(int, bool) override {}

    void setBypassFromUi(bool bypassed);
    void setWetMixFromUi(float norm01);
    void setOutTrimNormFromUi(float norm01);
    void setPumpDepthFromUi(float norm01);
    void setMacroToneFromUi(float toneNeg1To1);
    void setWetWidthNormFromUi(float norm01);
    void toggleCompareSlotFromUi();

    DspEngine& getEngine() { return engine; }
    const DspEngine& getEngine() const { return engine; }

private:
    DspEngine engine;
    juce::AudioParameterBool*  paramBypass    = nullptr;
    juce::AudioParameterFloat* paramWet       = nullptr;
    juce::AudioParameterFloat* paramDry       = nullptr;
    juce::AudioParameterFloat* paramTrim      = nullptr;
    juce::AudioParameterFloat* paramPumpDepth = nullptr;
    juce::AudioParameterFloat* paramMacroTone = nullptr;
    juce::AudioParameterFloat* paramWetWidth  = nullptr;

    std::vector<float> scratchInL, scratchInR, scratchOutL, scratchOutR, scratchScL, scratchScR;
    std::atomic<bool> syncingFromState{false};
    int currentProgram = 0;

    void syncParamsFromEngine();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxPaintProcessor)
};

} // namespace voxpaint
