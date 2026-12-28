// src/VoxPaintProcessor.cpp
#include "VoxPaintProcessor.h"
#include "VoxPaintEditor.h"
#include <algorithm>
#include <cstring>

namespace voxpaint {

VoxPaintProcessor::VoxPaintProcessor()
    : juce::AudioProcessor(BusesProperties()
          .withInput("Input",     juce::AudioChannelSet::stereo(), true)
          .withOutput("Output",   juce::AudioChannelSet::stereo(), true)
          .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)) {
    paramBypass = new juce::AudioParameterBool(
        juce::ParameterID{ "bypass", 1 }, "Bypass", false);
    paramWet = new juce::AudioParameterFloat(
        juce::ParameterID{ "wetMix", 1 }, "Wet Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%"));
    paramDry = new juce::AudioParameterFloat(
        juce::ParameterID{ "dryGain", 1 }, "Dry Gain",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%"));
    paramTrim = new juce::AudioParameterFloat(
        juce::ParameterID{ "outTrim", 1 }, "Output Trim",
        juce::NormalisableRange<float>(-12.0f, 6.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB"));
    paramPumpDepth = new juce::AudioParameterFloat(
        juce::ParameterID{ "pumpDepth", 1 }, "Sidechain Pump",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 55.0f,
        juce::AudioParameterFloatAttributes().withLabel("%"));
    paramMacroTone = new juce::AudioParameterFloat(
        juce::ParameterID{ "macroTone", 1 }, "Master Tone",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%"));
    paramWetWidth = new juce::AudioParameterFloat(
        juce::ParameterID{ "wetWidth", 1 }, "Wet Width",
        juce::NormalisableRange<float>(0.0f, 200.0f, 0.5f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%"));

    addParameter(paramBypass);
    addParameter(paramWet);
    addParameter(paramDry);
    addParameter(paramTrim);
    addParameter(paramPumpDepth);
    addParameter(paramMacroTone);
    addParameter(paramWetWidth);

    paramBypass->addListener(this);
    paramWet->addListener(this);
    paramDry->addListener(this);
    paramTrim->addListener(this);
    paramPumpDepth->addListener(this);
    paramMacroTone->addListener(this);
    paramWetWidth->addListener(this);

    engine.prepare(44100.0);
    engine.loadUserDefaults();
    engine.loadFavorites();
    syncParamsFromEngine();
}

VoxPaintProcessor::~VoxPaintProcessor() {
    paramBypass->removeListener(this);
    paramWet->removeListener(this);
    paramDry->removeListener(this);
    paramTrim->removeListener(this);
    paramPumpDepth->removeListener(this);
    paramMacroTone->removeListener(this);
    paramWetWidth->removeListener(this);
}

bool VoxPaintProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();
    if (mainOut != juce::AudioChannelSet::stereo() && mainOut != juce::AudioChannelSet::mono())
        return false;
    if (mainIn != juce::AudioChannelSet::stereo() && mainIn != juce::AudioChannelSet::mono())
        return false;
    if (mainIn == juce::AudioChannelSet::stereo() && mainOut == juce::AudioChannelSet::mono())
        return false;
    if (layouts.inputBuses.size() > 1) {
        const auto& scIn = layouts.getChannelSet(true, 1);
        if (!scIn.isDisabled() && scIn != juce::AudioChannelSet::stereo() && scIn != juce::AudioChannelSet::mono())
            return false;
    }
    return true;
}

void VoxPaintProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine.prepare(sampleRate);
    size_t sz = static_cast<size_t>(std::max(4096, samplesPerBlock));
    scratchInL.assign(sz, 0.0f);
    scratchInR.assign(sz, 0.0f);
    scratchOutL.assign(sz, 0.0f);
    scratchOutR.assign(sz, 0.0f);
    scratchScL.assign(sz, 0.0f);
    scratchScR.assign(sz, 0.0f);
}

void VoxPaintProcessor::releaseResources() {}

void VoxPaintProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n <= 0 || buffer.getNumChannels() <= 0) return;

    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            const auto optBpm = pos->getBpm();
            const auto optPpq = pos->getPpqPosition();
            engine.updateHostContext(
                optBpm.orFallback(140.0), optBpm.hasValue(),
                optPpq.orFallback(0.0),   optPpq.hasValue(),
                pos->getIsPlaying());
        }
    }

    if (static_cast<size_t>(n) > scratchInL.size()) {
        size_t sz = static_cast<size_t>(n);
        scratchInL.resize(sz);
        scratchInR.resize(sz);
        scratchOutL.resize(sz);
        scratchOutR.resize(sz);
        scratchScL.resize(sz);
        scratchScR.resize(sz);
    }

    auto inBus  = getBusBuffer(buffer, true, 0);
    auto outBus = getBusBuffer(buffer, false, 0);
    const int numIn  = inBus.getNumChannels();
    const int numOut = outBus.getNumChannels();
    if (numIn <= 0 || numOut <= 0) return;
    const float* in0 = inBus.getReadPointer(0);
    const float* in1 = (numIn >= 2) ? inBus.getReadPointer(1) : in0;

    std::memcpy(scratchInL.data(), in0, static_cast<size_t>(n) * sizeof(float));
    std::memcpy(scratchInR.data(), in1, static_cast<size_t>(n) * sizeof(float));

    const float* scL = nullptr;
    const float* scR = nullptr;
    if (auto* scBus = getBus(true, 1); scBus != nullptr && scBus->isEnabled()) {
        auto scBuf = getBusBuffer(buffer, true, 1);
        if (scBuf.getNumChannels() > 0 && scBuf.getNumSamples() >= n) {
            const float* s0 = scBuf.getReadPointer(0);
            const float* s1 = (scBuf.getNumChannels() >= 2) ? scBuf.getReadPointer(1) : s0;
            std::memcpy(scratchScL.data(), s0, static_cast<size_t>(n) * sizeof(float));
            std::memcpy(scratchScR.data(), s1, static_cast<size_t>(n) * sizeof(float));
            scL = scratchScL.data();
            scR = scratchScR.data();
        }
    }

    engine.processAudio(scratchInL.data(), scratchInR.data(), scratchOutL.data(), scratchOutR.data(), n, scL, scR);

    if (numOut >= 2) {
        std::memcpy(outBus.getWritePointer(0), scratchOutL.data(), static_cast<size_t>(n) * sizeof(float));
        std::memcpy(outBus.getWritePointer(1), scratchOutR.data(), static_cast<size_t>(n) * sizeof(float));
        for (int ch = 2; ch < outBus.getNumChannels(); ++ch)
            outBus.clear(ch, 0, n);
    } else if (numOut == 1) {
        float* dst = outBus.getWritePointer(0);
        for (int i = 0; i < n; ++i) {
            size_t si = static_cast<size_t>(i);
            dst[i] = 0.5f * (scratchOutL[si] + scratchOutR[si]);
        }
    }
}

void VoxPaintProcessor::parameterValueChanged(int parameterIndex, float) {
    if (syncingFromState.load()) return;
    switch (parameterIndex) {
        case 0: engine.setBypass(paramBypass->get()); break;
        case 1: engine.setMasterWetMix(paramWet->get() / 100.0f); break;
        case 2: engine.setMasterDryGain(paramDry->get() / 100.0f); break;
        case 3: engine.setMasterOutTrimNorm((paramTrim->get() + 12.0f) / 18.0f); break;
        case 4: engine.setPumpDepth(paramPumpDepth->get() / 100.0f); break;
        case 5: engine.setMacroTone(paramMacroTone->get() / 100.0f); break;
        case 6: engine.setWetWidth(paramWetWidth->get() / 100.0f); break;
        default: break;
    }
}

void VoxPaintProcessor::setBypassFromUi(bool bypassed) {
    engine.setBypass(bypassed);
    if (paramBypass && paramBypass->get() != bypassed) {
        paramBypass->beginChangeGesture();
        paramBypass->setValueNotifyingHost(bypassed ? 1.0f : 0.0f);
        paramBypass->endChangeGesture();
    }
}

void VoxPaintProcessor::setWetMixFromUi(float norm01) {
    float v = std::clamp(norm01, 0.0f, 1.0f);
    engine.setMasterWetMix(v);
    if (paramWet) {
        paramWet->beginChangeGesture();
        paramWet->setValueNotifyingHost(v);
        paramWet->endChangeGesture();
    }
}

void VoxPaintProcessor::setOutTrimNormFromUi(float norm01) {
    float v = std::clamp(norm01, 0.0f, 1.0f);
    engine.setMasterOutTrimNorm(v);
    if (paramTrim) {
        paramTrim->beginChangeGesture();
        paramTrim->setValueNotifyingHost(v);
        paramTrim->endChangeGesture();
    }
}

void VoxPaintProcessor::setPumpDepthFromUi(float norm01) {
    float v = std::clamp(norm01, 0.0f, 1.0f);
    engine.setPumpDepth(v);
    if (paramPumpDepth) {
        paramPumpDepth->beginChangeGesture();
        paramPumpDepth->setValueNotifyingHost(v);
        paramPumpDepth->endChangeGesture();
    }
}

void VoxPaintProcessor::setMacroToneFromUi(float toneNeg1To1) {
    float v = std::clamp(toneNeg1To1, -1.0f, 1.0f);
    engine.setMacroTone(v);
    if (paramMacroTone) {
        paramMacroTone->beginChangeGesture();
        paramMacroTone->setValueNotifyingHost(0.5f + 0.5f * v);
        paramMacroTone->endChangeGesture();
    }
}

void VoxPaintProcessor::setWetWidthNormFromUi(float norm01) {
    float v = std::clamp(norm01, 0.0f, 1.0f);
    engine.setWetWidth(v * 2.0f);
    if (paramWetWidth) {
        paramWetWidth->beginChangeGesture();
        paramWetWidth->setValueNotifyingHost(v);
        paramWetWidth->endChangeGesture();
    }
}

void VoxPaintProcessor::toggleCompareSlotFromUi() {
    engine.toggleCompareSlotAB();
    syncParamsFromEngine();
}

void VoxPaintProcessor::syncParamsFromEngine() {
    syncingFromState.store(true);
    if (paramBypass)    *paramBypass    = engine.isBypassed();
    if (paramWet)       *paramWet       = engine.getMasterWetMix() * 100.0f;
    if (paramDry)       *paramDry       = engine.getMasterDryGain() * 100.0f;
    if (paramTrim)      *paramTrim      = engine.getMasterOutTrimDb();
    if (paramPumpDepth) *paramPumpDepth = engine.getPumpDepth() * 100.0f;
    if (paramMacroTone) *paramMacroTone = engine.getMacroTone() * 100.0f;
    if (paramWetWidth)  *paramWetWidth  = engine.getWetWidth() * 100.0f;
    syncingFromState.store(false);
}

void VoxPaintProcessor::getStateInformation(juce::MemoryBlock& destData) {
    std::vector<uint8_t> buf;
    engine.serializeState(buf);
    destData.replaceAll(buf.data(), buf.size());
}

void VoxPaintProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (data && sizeInBytes > 0) {
        engine.deserializeState(static_cast<const uint8_t*>(data), static_cast<size_t>(sizeInBytes));
        engine.setLiveFxEnabled(false);
        syncParamsFromEngine();
    }
}

const juce::String VoxPaintProcessor::getProgramName(int index) {
    static const char* kNames[12] = {
        "Auto / Randomize", "Studio Intro + End Throw", "Radio Start -> Wide Drop",
        "Stereo Pan & Throw Hook", "Angel Prism Choir Stack", "Trap Stutter & End Brake",
        "Whisper Phone & Icy End", "Cyber Warp & Chop Flow", "Dream Pop Backverb Swells",
        "Club Chop & Octaves", "Lo-Fi Nostalgia & Brake", "Rich Choir & Motion"
    };
    return kNames[std::clamp(index, 0, 11)];
}

void VoxPaintProcessor::setCurrentProgram(int index) {
    currentProgram = std::clamp(index, 0, 11);
    if (engine.getCapturedFrames() > 0) {
        engine.applySongPreset(currentProgram);
    }
}

juce::AudioProcessorEditor* VoxPaintProcessor::createEditor() {
    return new VoxPaintEditor(*this);
}

} // namespace voxpaint

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new voxpaint::VoxPaintProcessor();
}
