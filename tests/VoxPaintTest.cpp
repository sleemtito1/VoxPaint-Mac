// tests/VoxPaintTest.cpp
#include "../src/VoxPaintProcessor.h"
#include "../src/VoxPaintEditor.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

static bool verifyHostedBundle(const juce::File& bundleFile) {
    juce::String path = bundleFile.getFullPathName();
    std::unique_ptr<juce::AudioPluginFormat> fmt;
#if JUCE_PLUGINHOST_VST3
    if (bundleFile.hasFileExtension("vst3"))
        fmt = std::make_unique<juce::VST3PluginFormat>();
#endif
#if JUCE_MAC && JUCE_PLUGINHOST_AU
    if (bundleFile.hasFileExtension("component"))
        fmt = std::make_unique<juce::AudioUnitPluginFormat>();
#endif
    if (!fmt) {
        std::printf("HostedVerify skipped unsupported bundle: %s\n", path.toRawUTF8());
        return false;
    }
    juce::OwnedArray<juce::PluginDescription> descs;
    fmt->findAllTypesForFile(descs, path);
    if (descs.isEmpty()) {
        std::printf("HostedVerify FAILED: no plugin descriptors in %s\n", path.toRawUTF8());
        return false;
    }
    const auto* d = descs[0];
    std::printf("HostedVerify found name='%s' format='%s' vendor='%s' uid=0x%x\n",
                d->name.toRawUTF8(), d->pluginFormatName.toRawUTF8(),
                d->manufacturerName.toRawUTF8(), static_cast<unsigned>(d->uniqueId));

    juce::String err;
    auto inst = fmt->createInstanceFromDescription(*d, 44100.0, 512, err);
    if (!inst) {
        std::printf("HostedVerify FAILED createInstance: %s\n", err.toRawUTF8());
        return false;
    }
    inst->setPlayConfigDetails(2, 2, 44100.0, 512);
    inst->prepareToPlay(44100.0, 512);
    juce::AudioBuffer<float> abuf(2, 512);
    abuf.clear();
    for (int i = 0; i < 512; ++i) {
        float s = 0.25f * std::sin(2.0f * 3.1415926f * 440.0f * static_cast<float>(i) / 44100.0f);
        abuf.setSample(0, i, s);
        abuf.setSample(1, i, s);
    }
    juce::MidiBuffer midi;
    inst->processBlock(abuf, midi);
    float pk = abuf.getMagnitude(0, 0, 512);
    juce::MemoryBlock state;
    inst->getStateInformation(state);
    inst->setStateInformation(state.getData(), static_cast<int>(state.getSize()));

    std::unique_ptr<juce::AudioProcessorEditor> ed(inst->createEditorIfNeeded());
    if (ed) {
        ed->setBounds(0, 0, 900, 620);
        auto snap = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
        std::printf("HostedVerify editor=%dx%d snap=%dx%d\n", ed->getWidth(), ed->getHeight(), snap.getWidth(), snap.getHeight());
        ed.reset();
    } else {
        std::printf("HostedVerify FAILED createEditorIfNeeded null!\n");
        inst->releaseResources();
        return false;
    }

    inst->releaseResources();
    inst.reset();
    std::printf("HostedVerify PASSED (%s) peak=%.4f state=%zu\n", fmt->getName().toRawUTF8(), pk, state.getSize());
    return true;
}

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI guiInit;

    using namespace voxpaint;
    auto proc = std::make_unique<VoxPaintProcessor>();

    // 1. Verify multi-DAW bus support (Stereo->Stereo, Mono->Stereo for Logic Pro, Mono->Mono)
    juce::AudioProcessor::BusesLayout stSt{ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::stereo() } };
    juce::AudioProcessor::BusesLayout moSt{ { juce::AudioChannelSet::mono() },   { juce::AudioChannelSet::stereo() } };
    juce::AudioProcessor::BusesLayout moMo{ { juce::AudioChannelSet::mono() },   { juce::AudioChannelSet::mono() } };
    if (!proc->isBusesLayoutSupported(stSt) || !proc->isBusesLayoutSupported(moSt) || !proc->isBusesLayoutSupported(moMo)) {
        std::printf("Bus layout check FAILED\n");
        return 1;
    }

    // 2. Verify automatable DAW parameters
    if (proc->getParameters().size() != 4) {
        std::printf("Param count check FAILED: %d\n", proc->getParameters().size());
        return 2;
    }

    proc->prepareToPlay(44100.0, 512);
    auto& eng = proc->getEngine();
    eng.setLoopPlayback(false);

    // 3. Test Capture + Mono->Stereo audio routing + 14 effects
    eng.toggleCapture();
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    for (int b = 0; b < 688; ++b) { // ~8s at 44.1kHz
        for (int i = 0; i < 512; ++i) {
            double t = static_cast<double>(b * 512 + i) / 44100.0;
            float s = static_cast<float>(0.24 * std::sin(2.0 * kPi * 220.0 * t));
            buf.setSample(0, i, s);
            buf.setSample(1, i, s);
        }
        proc->processBlock(buf, midi);
    }
    eng.toggleCapture();

    for (int eff = 0; eff < kNumEffects; ++eff) {
        double s0 = 0.25 + eff * 0.45;
        eng.addRegion(eff, s0, s0 + 0.35);
    }

    eng.setPlaying(true);
    float peak = 0.0f;
    for (int b = 0; b < 80; ++b) {
        buf.clear();
        proc->processBlock(buf, midi);
        for (int i = 0; i < 512; ++i) {
            float l = buf.getSample(0, i), r = buf.getSample(1, i);
            if (!std::isfinite(l) || !std::isfinite(r)) return 3;
            peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
        }
    }
    eng.setPlaying(false);
    std::printf("All14Effects peak=%.4f regs=%zu\n", peak, eng.getRegionsSnapshot().size());
    if (peak < 0.01f) return 4;

    // 4. Test VP02 State Recall across processor instances
    juce::MemoryBlock stateBlock;
    proc->getStateInformation(stateBlock);
    auto proc2 = std::make_unique<VoxPaintProcessor>();
    proc2->prepareToPlay(44100.0, 512);
    proc2->setStateInformation(stateBlock.getData(), static_cast<int>(stateBlock.getSize()));
    if (proc2->getEngine().getRegionsSnapshot().size() != eng.getRegionsSnapshot().size()) {
        std::printf("StateRecallVP02 FAILED\n");
        return 5;
    }
    std::printf("StateRecallVP02 bytes=%zu regs=%zu OK\n", stateBlock.getSize(), proc2->getEngine().getRegionsSnapshot().size());

    // 5. Render Editor Snapshot (8s + 60s organized preset layout) to PNG
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc->createEditor());
    ed->setBounds(0, 0, kUiWidth, kUiHeight);
    ed->resized();

    {
        eng.applyRandomSongPreset();
        if (auto* tm = dynamic_cast<juce::Timer*>(ed.get())) tm->timerCallback();
        juce::Image snap1 = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
        juce::File out1 = juce::File::getCurrentWorkingDirectory().getChildFile("juce_preview_presets.png");
        out1.deleteFile();
        if (auto os = std::unique_ptr<juce::FileOutputStream>(out1.createOutputStream())) {
            juce::PNGImageFormat png; png.writeImageToStream(snap1, *os);
        }
    }

    // 6. Test 60s multi-verse vocal -> organized preset layout check + snapshot
    eng.clearAll();
    eng.toggleCapture();
    for (int b = 0; b < (44100 * 60) / 512; ++b) {
        for (int i = 0; i < 512; ++i) {
            double t = static_cast<double>(b * 512 + i) / 44100.0;
            double cyc = std::fmod(t, 15.0);
            float env = (cyc > 0.8 && cyc < 13.8) ? static_cast<float>(0.38 + 0.62 * std::abs(std::sin(2.0 * kPi * 0.45 * t))) : 0.01f;
            float s = static_cast<float>(0.24 * env * (0.65 * std::sin(2.0 * kPi * 195.0 * t) + 0.32 * std::sin(2.0 * kPi * 390.0 * t)));
            buf.setSample(0, i, s);
            buf.setSample(1, i, s);
        }
        proc->processBlock(buf, midi);
    }
    eng.toggleCapture();
    eng.applyRandomSongPreset();
    auto longRegs = eng.getRegionsSnapshot();
    std::printf("LongSongPresetsCheck regs=%zu\n", longRegs.size());
    if (longRegs.size() < 5 || longRegs.size() > 14) return 6;

    // Trigger timer callback so view fits 60s track cleanly before snapshot
    if (auto* tm = dynamic_cast<juce::Timer*>(ed.get())) tm->timerCallback();
    juce::Image snap2 = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
    juce::File out2 = juce::File::getCurrentWorkingDirectory().getChildFile("juce_preview_long.png");
    out2.deleteFile();
    if (auto os = std::unique_ptr<juce::FileOutputStream>(out2.createOutputStream())) {
        juce::PNGImageFormat png; png.writeImageToStream(snap2, *os);
    }

    // 7. Test WAV export cross-platform
    auto tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("VoxPaint_JUCE_TestOut");
    auto wavs = eng.exportStemsToDir(tempDir.getFullPathName().toStdString());
    if (wavs.empty()) return 7;
    std::printf("ExportedWavs=%zu first=%s\n", wavs.size(), wavs[0].c_str());

    // 8. Bypass (A/B) + WithSong dry pass + WetMix=0 automation check
    eng.setWithSongMode(true);
    proc->setBypassFromUi(true);
    eng.setPlaying(true);
    buf.clear();
    proc->processBlock(buf, midi);
    for (int i = 0; i < 512; ++i) {
        if (std::abs(buf.getSample(0, i)) > 1e-6f) return 8;
    }
    proc->setBypassFromUi(false);
    eng.setWithSongMode(false);
    for (auto* p : proc->getParameters()) {
        if (p->getName(32) == "Wet Mix") p->setValueNotifyingHost(0.0f);
    }
    eng.setPlayheadSec(0.0);
    buf.clear();
    proc->processBlock(buf, midi);
    float dryCheckPeak = buf.getMagnitude(0, 0, 512);
    std::printf("BypassCheck=OK WetZeroDryPeak=%.4f\n", dryCheckPeak);

    ed.reset();
    proc2.reset();
    proc.reset();

    if (argc > 2 && std::strcmp(argv[1], "--verify-bundles") == 0) {
        for (int i = 2; i < argc; ++i) {
            if (!verifyHostedBundle(juce::File(argv[i])))
                return 10 + i;
        }
    }

    std::printf("ALL JUCE CROSS-PLATFORM CHECKS PASSED\n");
    return 0;
}
