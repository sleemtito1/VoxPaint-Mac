// tests/VoxPaintTest.cpp
#include "../src/VoxPaintProcessor.h"
#include "../src/VoxPaintEditor.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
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

    float snapScale = 1.0f;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--scale") == 0)
            snapScale = std::clamp(static_cast<float>(std::atof(argv[i + 1])), 1.0f, 4.0f);
    }

    using namespace voxpaint;
    auto proc = std::make_unique<VoxPaintProcessor>();

    // 1. Verify multi-DAW bus support (Stereo->Stereo, Mono->Stereo for Logic Pro, Mono->Mono, Sidechain Bus)
    juce::AudioProcessor::BusesLayout stSt{ { juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::stereo() } };
    juce::AudioProcessor::BusesLayout stSc{ { juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo() }, { juce::AudioChannelSet::stereo() } };
    juce::AudioProcessor::BusesLayout moSt{ { juce::AudioChannelSet::mono() },   { juce::AudioChannelSet::stereo() } };
    juce::AudioProcessor::BusesLayout moMo{ { juce::AudioChannelSet::mono() },   { juce::AudioChannelSet::mono() } };
    if (!proc->isBusesLayoutSupported(stSt) || !proc->isBusesLayoutSupported(stSc) ||
        !proc->isBusesLayoutSupported(moSt) || !proc->isBusesLayoutSupported(moMo)) {
        std::printf("Bus layout check FAILED\n");
        return 1;
    }

    // 2. Verify 7 automatable DAW parameters
    if (proc->getParameters().size() != 7) {
        std::printf("Param count check FAILED: %d\n", proc->getParameters().size());
        return 2;
    }

    proc->prepareToPlay(44100.0, 512);
    auto& eng = proc->getEngine();
    eng.setAutoPersistFavorites(false);
    eng.setLoopPlayback(false);

    // 3. Test Capture + Mono->Stereo audio routing + all 24 effects (~12.7s capture)
    eng.toggleCapture();
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    for (int b = 0; b < 1100; ++b) { // ~12.77s at 44.1kHz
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
    for (int b = 0; b < 1120; ++b) {
        buf.clear();
        proc->processBlock(buf, midi);
        for (int i = 0; i < 512; ++i) {
            float l = buf.getSample(0, i), r = buf.getSample(1, i);
            if (!std::isfinite(l) || !std::isfinite(r)) return 3;
            peak = std::max(peak, std::max(std::abs(l), std::abs(r)));
        }
    }
    eng.setPlaying(false);
    std::printf("All%dEffects peak=%.4f regs=%zu\n", kNumEffects, peak, eng.getRegionsSnapshot().size());
    if (peak < 0.01f || eng.getRegionsSnapshot().size() != static_cast<size_t>(kNumEffects)) return 4;

    // 3b. Test v3.0 Ops (Move, Gain, Mute, Lock, Swap, Split, Copy/Paste, Batch, Scale, Pump, Limiter, Genre, Gate, Duck, MasterUI)
    {
        auto snapRegs = eng.getRegionsSnapshot();
        int orbitId = snapRegs[17].id;
        int airId   = snapRegs[20].id;
        int shmId   = snapRegs[21].id;
        int subId   = snapRegs[23].id;
        double oldStart = snapRegs[17].startSec;
        if (!eng.moveRegion(orbitId, oldStart + 0.30, true)) return 40;
        PaintRegion movedPr;
        if (!eng.getRegionById(orbitId, movedPr) || std::abs(movedPr.startSec - (oldStart + 0.30)) > 0.01) return 41;
        eng.setRegionGain(orbitId, 1.35f, true);
        if (!eng.getRegionById(orbitId, movedPr) || std::abs(movedPr.regionGain - 1.35f) > 0.01f) return 42;
        if (!eng.setRegionEffect(airId, kSlapback)) return 47;
        PaintRegion swappedPr;
        if (!eng.getRegionById(airId, swappedPr) || swappedPr.effectId != kSlapback) return 48;

        // Split Shimmer region at midpoint & Copy/Paste SubDrop settings onto right half
        PaintRegion shmPr;
        if (!eng.getRegionById(shmId, shmPr)) return 60;
        int splitRightId = eng.splitRegionAt(shmId, 0.5 * (shmPr.startSec + shmPr.endSec));
        if (splitRightId < 0) return 61;
        PaintRegion subPr;
        if (!eng.getRegionById(subId, subPr)) return 62;
        if (!eng.applyCopiedSettings(splitRightId, kShimmer, subPr.params, 1.15f, 18.0f, 28.0f)) return 63;
        PaintRegion pastedPr;
        if (!eng.getRegionById(splitRightId, pastedPr) || pastedPr.effectId != kShimmer) return 64;

        // Scale/Key + Pump + Limiter
        eng.setMusicalKey(7);   // G
        eng.setMusicalScale(3); // Hijaz
        eng.setPumpMode(2);     // 1/8
        eng.setLimiterEnabled(true);

        // Lock protection & Presets keep locked
        if (!eng.toggleRegionMute(orbitId)) return 43;
        if (!eng.toggleRegionLock(orbitId)) return 44;
        if (eng.setRegionEffect(orbitId, kDrive)) return 49;
        if (eng.splitRegionAt(orbitId, movedPr.startSec + 0.15) >= 0) return 65; // locked must refuse split
        eng.removeRegionById(orbitId);
        if (!eng.getRegionById(orbitId, movedPr)) return 45;

        // Batch ops + v3.1 Mix / Parallel on unlocked splitRightId + airId BEFORE applyRandomSongPreset
        eng.batchMuteRegions({ splitRightId, airId }, true);
        if (!eng.getRegionById(splitRightId, pastedPr) || !pastedPr.muted) return 66;
        eng.batchMuteRegions({ splitRightId, airId }, false);
        eng.setRegionMix(splitRightId, 0.50f, true);
        if (!eng.getRegionById(splitRightId, pastedPr) || std::abs(pastedPr.regionMix - 0.50f) > 0.01f) return 68;
        if (!eng.toggleRegionParallelBypass(splitRightId)) return 68;

        eng.setPresetGenre(2); // Pop / R&B
        eng.applyRandomSongPreset(); // preserves locked orbitId
        if (!eng.getRegionById(orbitId, movedPr) || !movedPr.locked || !movedPr.muted) return 46;
        eng.toggleRegionMute(orbitId); // unmute for recall check
        eng.setAutoDuckAmount(0.90f);
        eng.setSmartGateAmount(0.55f);
        eng.setAutoCaptureOnPlay(true);
        eng.toggleEffectFavorite(kBackverb);
        eng.toggleEffectFavorite(kPrism);
        proc->setWetMixFromUi(0.75f);
        proc->setOutTrimNormFromUi(0.50f);
        proc->setPumpDepthFromUi(0.42f);
        proc->setMacroToneFromUi(0.35f);
        eng.renderAllLanes();
        std::printf("V31Ops(Mix/Parallel/Fav/Norm/Factory/Tone/Pump/Live)=OK\n");

        // Test Clip Normalize to -1.0 dBFS (~0.891f)
        if (!eng.normalizeCapture(0.89125f)) return 69;

        // Test Factory Chain bank (e.g. Cyber Talk Warp + Trap Lead Vox)
        if (!eng.applyFactoryChain(3) || eng.getRegionsSnapshot().empty()) return 70;
        if (!eng.applyFactoryChain(0) || eng.getRegionsSnapshot().empty()) return 71;

        // 3c. Verify Smart Overlap FX Chaining (Phone -> ThrowVox changes delay tail vs Parallel mode!)
        auto prevRegs = eng.getRegionsSnapshot();
        for (const auto& r : prevRegs) if (r.locked) eng.toggleRegionLock(r.id);
        eng.clearAll(true);
        eng.addRegion(kPhone, 1.0, 2.2);
        eng.addRegion(kThrowVox, 1.4, 2.2);
        eng.setWithSongMode(false);
        eng.setChainOverlapFx(true);
        eng.renderAllLanes();
        eng.setPlayheadSec(2.45); // sample inside ThrowVox echo tail
        eng.setPlaying(true);
        juce::AudioBuffer<float> cBuf(2, 512);
        cBuf.clear();
        proc->processBlock(cBuf, midi);
        float chainRms = cBuf.getRMSLevel(0, 0, 512);

        eng.setChainOverlapFx(false);
        eng.renderAllLanes();
        eng.setPlayheadSec(2.45);
        eng.setPlaying(true);
        cBuf.clear();
        proc->processBlock(cBuf, midi);
        float parlRms = cBuf.getRMSLevel(0, 0, 512);
        eng.setPlaying(false);
        eng.setChainOverlapFx(true);
        std::printf("ChainOverlapFX(Phone->ThrowVox) chainTailRms=%.5f parlTailRms=%.5f diff=%.5f OK\n",
                    chainRms, parlRms, std::abs(chainRms - parlRms));
        if (chainRms < 0.0005f || std::abs(chainRms - parlRms) < 0.0001f) return 67;
    }

    // Re-apply specific v3.1 state values before VP06 round-trip check
    eng.setAutoDuckAmount(0.90f);
    eng.setSmartGateAmount(0.55f);
    eng.setDeBreathAmount(0.65f);
    eng.setPresetGenre(2);
    eng.setMusicalKey(7);
    eng.setMusicalScale(3);
    eng.setPumpMode(2);
    eng.setLimiterEnabled(true);
    eng.setAutoCaptureOnPlay(true);
    eng.setFavMask((1u << kBackverb) | (1u << kPrism) | (1u << kShimmer));
    proc->setWetMixFromUi(0.75f);
    proc->setOutTrimNormFromUi(0.50f);
    proc->setPumpDepthFromUi(0.42f);
    proc->setMacroToneFromUi(0.35f);
    auto testRegList = eng.getRegionsSnapshot();
    if (!testRegList.empty()) {
        int lastId = testRegList.back().id;
        eng.setRegionMix(lastId, 0.45f, true);
        eng.setRegionParallelBypass(lastId, true, true);
        eng.setRegionKillDry(lastId, true, true);

        // Verify Kill Dry mutes dry vocal inside region while outside remains audible
        proc->setWetMixFromUi(0.0f);
        PaintRegion kPr;
        if (!eng.getRegionById(lastId, kPr) || !kPr.killDry) return 69;
        double midT = 0.5 * (kPr.startSec + kPr.endSec);
        eng.setPlayheadSec(midT);
        eng.setPlaying(true);
        buf.clear();
        proc->processBlock(buf, midi);
        eng.setPlaying(false);
        float killDryMag = buf.getMagnitude(0, 0, 512);
        std::printf("KillDryZeroWetMag=%.5f\n", killDryMag);
        if (killDryMag > 0.02f) return 70;
        proc->setWetMixFromUi(0.75f);
    }

    // Verify WordBounds, Stereo Wet Peaks, and Loop Phrase Audition Span APIs
    {
        auto words = eng.getWordBoundsSnapshot();
        std::printf("WordBounds=%zu\n", words.size());
        if (words.empty()) return 71;

        int panId = eng.addRegion(kPanning, 1.0, 2.2);
        if (panId >= 0) {
            PaintRegion panPr;
            if (eng.getRegionById(panId, panPr)) {
                panPr.params.knob1 = 0.95f;
                panPr.params.level = 0.95f;
                eng.updateRegionParams(panId, kPanning, panPr.params);
            }
            std::vector<float> panL, panR;
            eng.getStereoWetLanePeaks(kPanning, 0.8, 2.4, 64, panL, panR);
            float maxLrDiff = 0.0f;
            for (size_t i = 0; i < panL.size() && i < panR.size(); ++i)
                maxLrDiff = std::max(maxLrDiff, std::abs(panL[i] - panR[i]));
            std::printf("StereoPanLRDiff=%.4f\n", maxLrDiff);
            if (maxLrDiff < 0.02f) return 72;

            eng.auditionRegion(panId, true);
            double a0 = 0.0, a1 = 0.0;
            bool aLoop = false;
            if (!eng.getAuditionSpanSec(a0, a1, aLoop) || !aLoop || std::abs(a0 - 0.65) > 0.02 || std::abs(a1 - 3.10) > 0.02)
                return 73;
            eng.stopAudition();
            if (eng.getAuditionSpanSec(a0, a1, aLoop)) return 74;
            eng.removeRegionById(panId);
        }

        // Verify Compare Slot A/B + Arrow Nudge + WetLowCut + ExportMode=2 (WET SUM)
        size_t regsA = eng.getRegionsSnapshot().size();
        if (eng.getCompareSlot() != 0) return 75;
        proc->toggleCompareSlotFromUi();
        if (eng.getCompareSlot() != 1) return 76;
        proc->setWetMixFromUi(0.25f);
        int extraB = eng.addRegion(kBackverb, 0.2, 0.7);
        if (extraB < 0 || eng.getRegionsSnapshot().size() != regsA + 1) return 77;
        if (!eng.nudgeSelectedRegions({ extraB }, 0.10)) return 78;
        PaintRegion nudgedPr;
        if (!eng.getRegionById(extraB, nudgedPr) || std::abs(nudgedPr.startSec - 0.30) > 0.01) return 79;
        proc->toggleCompareSlotFromUi();
        if (eng.getCompareSlot() != 0 || eng.getRegionsSnapshot().size() != regsA || std::abs(eng.getMasterWetMix() - 0.75f) > 0.02f)
            return 80;
        std::printf("CompareAB_Nudge=OK(slotA=%zu vs slotB=%zu)\n", regsA, regsA + 1);

        eng.setExportMode(2);
        eng.setWetLowCut(true);
        eng.setAutoGainMatch(true);
        eng.setWetWidth(1.45f);
        eng.setSavedUiSize(1120, 772, false);
        eng.renderAllLanes();
    }

    // 4. Test VP07 State Recall + Legacy VP02 Backward-Compat + .vxpreset Round-Trip
    juce::MemoryBlock stateBlock;
    proc->getStateInformation(stateBlock);
    auto proc2 = std::make_unique<VoxPaintProcessor>();
    proc2->getEngine().setAutoPersistFavorites(false);
    proc2->prepareToPlay(44100.0, 512);
    proc2->setStateInformation(stateBlock.getData(), static_cast<int>(stateBlock.getSize()));
    auto recalledRegs = proc2->getEngine().getRegionsSnapshot();
    if (recalledRegs.size() != eng.getRegionsSnapshot().size()) {
        std::printf("StateRecallVP07 FAILED (size mismatch %zu vs %zu)\n", recalledRegs.size(), eng.getRegionsSnapshot().size());
        return 5;
    }
    if (std::abs(proc2->getEngine().getAutoDuckAmount() - 0.90f) > 0.02f ||
        std::abs(proc2->getEngine().getSmartGateAmount() - 0.55f) > 0.02f ||
        std::abs(proc2->getEngine().getDeBreathAmount() - 0.65f) > 0.02f ||
        proc2->getEngine().getPresetGenre() != 2 ||
        proc2->getEngine().getMusicalKey() != 7 ||
        proc2->getEngine().getMusicalScale() != 3 ||
        proc2->getEngine().getPumpMode() != 2 ||
        std::abs(proc2->getEngine().getPumpDepth() - 0.42f) > 0.02f ||
        std::abs(proc2->getEngine().getMacroTone() - 0.35f) > 0.02f ||
        std::abs(proc2->getEngine().getWetWidth() - 1.45f) > 0.02f ||
        !proc2->getEngine().isAutoGainMatch() ||
        proc2->getEngine().getSavedUiWidth() != 1120 ||
        proc2->getEngine().getSavedUiHeight() != 772 ||
        !proc2->getEngine().isEffectFavorite(kBackverb) ||
        !proc2->getEngine().isEffectFavorite(kPrism) ||
        recalledRegs.empty() ||
        std::abs(recalledRegs.back().regionMix - 0.45f) > 0.02f ||
        !recalledRegs.back().parallelBypassChain ||
        !recalledRegs.back().killDry ||
        !proc2->getEngine().isLimiterEnabled() ||
        !proc2->getEngine().isAutoCaptureOnPlay() ||
        proc2->getEngine().getExportMode() != 2 ||
        !proc2->getEngine().isWetLowCut() ||
        std::abs(proc2->getEngine().getMasterWetMix() - 0.75f) > 0.02f) {
        std::printf("StateRecallVP07 FAILED (v3.2 flags/width/match/uiSize mismatch)\n");
        return 50;
    }
    eng.setAutoGainMatch(false);
    eng.setWetWidth(1.0f);
    eng.setSavedUiSize(900, 620, false);
    proc->setWetMixFromUi(1.0f);
    proc->setOutTrimNormFromUi(12.0f / 18.0f);
    proc->setPumpDepthFromUi(0.55f);
    proc->setMacroToneFromUi(0.0f);
    eng.setPresetGenre(0);
    eng.setSmartGateAmount(0.0f);
    eng.setDeBreathAmount(0.0f);
    eng.setPumpMode(0);
    eng.setMusicalKey(0);
    eng.setMusicalScale(0);
    eng.setExportMode(0);
    eng.setWetLowCut(false);
    eng.renderAllLanes();
    {
        // Verify legacy VP02 binary payload without audio frames loads cleanly
        std::vector<uint8_t> vp02;
        auto pushB = [&](const void* p, size_t n) {
            const uint8_t* b = static_cast<const uint8_t*>(p);
            vp02.insert(vp02.end(), b, b + n);
        };
        uint32_t m2 = 0x56503032u, fl = 0u, nEffOld = 14u, nRegOld = 1u, aEnc = 0u;
        int32_t i0 = 0, i1 = 1, iNeg = -1;
        double d140 = 140.0, d441 = 44100.0;
        float f1 = 1.0f, fTrim = 12.0f / 18.0f;
        uint64_t u0 = 0;
        pushB(&m2, 4); pushB(&fl, 4); pushB(&i0, 4); pushB(&i1, 4); pushB(&iNeg, 4);
        pushB(&d140, 8); pushB(&d441, 8); pushB(&f1, 4); pushB(&f1, 4); pushB(&fTrim, 4);
        pushB(&nEffOld, 4);
        for (int e = 0; e < 14; ++e) { EffectParams ep = makeDefaultParams(e); pushB(&ep, sizeof(ep)); }
        pushB(&nRegOld, 4);
        DspEngine::DiskRegionV2 rOld{ 77, kHighVox, 0.5, 1.5, makeDefaultParams(kHighVox), 24.0f, 32.0f };
        pushB(&rOld, sizeof(rOld));
        pushB(&aEnc, 4); pushB(&u0, 8);
        auto procLegacy = std::make_unique<VoxPaintProcessor>();
        procLegacy->prepareToPlay(44100.0, 512);
        if (!procLegacy->getEngine().deserializeState(vp02.data(), vp02.size()) ||
            procLegacy->getEngine().getRegionsSnapshot().size() != 1) {
            std::printf("LegacyVP02Compat FAILED\n");
            return 51;
        }
        auto prFile = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("test_v2_chain.vxpreset");
        if (!eng.exportChainPresetToFile(prFile.getFullPathName().toStdString(), kOrbit8D)) return 52;
        if (!procLegacy->getEngine().importUserPresetFile(prFile.getFullPathName().toStdString())) return 53;
        prFile.deleteFile();
        std::printf("StateRecallVP06 bytes=%zu + LegacyVP02 + VxPresetImport OK\n", stateBlock.getSize());
    }

    // 5. Render Editor Snapshot (10s Showcase w/ Shimmer/JetSweep/SubDrop + locked + muted) to PNG
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc->createEditor());
    ed->setBounds(0, 0, kUiWidth, kUiHeight);
    ed->resized();

    {
        auto regsNow = eng.getRegionsSnapshot();
        for (const auto& r : regsNow) {
            if (r.locked) eng.toggleRegionLock(r.id);
        }
        eng.clearAll(true);
        eng.applyRandomSongPreset();
        int fId = eng.addRegion(kJetSweep, 0.9, 1.9);
        int bvId = eng.addRegion(kBackverb, 2.0, 3.1);
        if (bvId >= 0) {
            PaintRegion bPr;
            if (eng.getRegionById(bvId, bPr)) { bPr.params.dropB = 5; bPr.params.level = 0.90f; eng.updateRegionParams(bvId, kBackverb, bPr.params); }
        }
        int hId = eng.addRegion(kPanning, 3.2, 4.1);
        if (hId >= 0) {
            PaintRegion hPr;
            if (eng.getRegionById(hId, hPr)) { hPr.params.knob1 = 0.95f; hPr.params.level = 0.95f; eng.updateRegionParams(hId, kPanning, hPr.params); }
        }
        int phId = eng.addRegion(kPhone, 4.2, 5.4);
        int thId = eng.addRegion(kThrowVox, 4.7, 5.4);
        int oId = eng.addRegion(kShimmer, 5.9, 7.3);
        if (fId >= 0) eng.toggleRegionMute(fId);
        if (oId >= 0) { eng.toggleRegionLock(oId); eng.setRegionParallelBypass(oId, true, true); }
        if (thId >= 0) {
            eng.setRegionMix(thId, 0.75f, true);
            eng.setRegionKillDry(thId, true, true);
            eng.setSelectedRegionId(thId);
            eng.auditionRegion(thId, true);
        }
        eng.setPumpMode(1);
        (void)phId;
        if (auto* tm = dynamic_cast<juce::Timer*>(ed.get())) tm->timerCallback();
        juce::Image snap1 = ed->createComponentSnapshot(ed->getLocalBounds(), true, snapScale);
        eng.stopAudition();
        eng.setPumpMode(0);
        juce::File out1 = juce::File::getCurrentWorkingDirectory().getChildFile("juce_preview_presets.png");
        out1.deleteFile();
        if (auto os = std::unique_ptr<juce::FileOutputStream>(out1.createOutputStream())) {
            juce::PNGImageFormat png; png.writeImageToStream(snap1, *os);
        }
    }

    // 6. Test 60s multi-verse vocal -> organized preset layout check + snapshot
    eng.clearAll(true);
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

    // Select a TapeStop region + zoom stage partway so snap2 previews the 3-dot Curve Editor and zoomed Top Minimap thumb
    int tsPreviewId = eng.addRegion(kTapeStop, 4.2, 6.2);
    if (tsPreviewId >= 0) {
        EffectParams tsp = makeDefaultParams(kTapeStop);
        tsp.dropB = 12; tsp.knob1 = 0.62f; tsp.knob4 = 0.16f;
        eng.updateRegionParams(tsPreviewId, kTapeStop, tsp);
        eng.setSelectedRegionId(tsPreviewId);
    }
    if (auto* tm = dynamic_cast<juce::Timer*>(ed.get())) tm->timerCallback();
    {
        auto dummyDev = juce::Desktop::getInstance().getMainMouseSource();
        juce::MouseEvent ev(dummyDev, juce::Point<float>(320.0f, 300.0f), juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                            ed.get(), ed.get(), juce::Time::getCurrentTime(), juce::Point<float>(320.0f, 300.0f), juce::Time::getCurrentTime(), 1, false);
        juce::MouseWheelDetails wd{}; wd.deltaY = 2.5f;
        ed->mouseWheelMove(ev, wd);
    }
    juce::Image snap2 = ed->createComponentSnapshot(ed->getLocalBounds(), true, snapScale);
    juce::File out2 = juce::File::getCurrentWorkingDirectory().getChildFile("juce_preview_long.png");
    out2.deleteFile();
    if (auto os = std::unique_ptr<juce::FileOutputStream>(out2.createOutputStream())) {
        juce::PNGImageFormat png; png.writeImageToStream(snap2, *os);
    }

    // 7. Test WAV export cross-platform (Stems + WET SUM exportMode=2 + TrimSilence)
    auto tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("VoxPaint_JUCE_TestOut");
    auto wavs = eng.exportStemsToDir(tempDir.getFullPathName().toStdString());
    if (wavs.empty()) return 7;
    eng.setExportMode(2);
    auto wetSumWavs = eng.exportStemsToDir(tempDir.getFullPathName().toStdString());
    if (wetSumWavs.size() != 1 || wetSumWavs[0].find("VOXPAINT_WET") == std::string::npos) return 81;
    eng.setExportMode(0);
    std::printf("ExportedWavs=%zu WetSum=%s first=%s\n", wavs.size(), wetSumWavs[0].c_str(), wavs[0].c_str());

    // Trim Intro Silence check on 0.5s leading silence + 1.0s vocal tone
    {
        eng.clearAll(true);
        eng.toggleCapture();
        for (int b = 0; b < (44100 * 3) / 1024; ++b) {
            for (int i = 0; i < 512; ++i) {
                float s = (b * 512 + i < 44100 / 2) ? 0.0f : static_cast<float>(0.35 * std::sin(2.0 * kPi * 220.0 * (b * 512 + i) / 44100.0));
                buf.setSample(0, i, s);
                buf.setSample(1, i, s);
            }
            proc->processBlock(buf, midi);
        }
        eng.toggleCapture();
        int rTrimId = eng.addRegion(kThrowVox, 0.70, 1.20);
        double cutSec = eng.trimLeadingSilence();
        PaintRegion trimmedR;
        if (cutSec < 0.35 || !eng.getRegionById(rTrimId, trimmedR) || trimmedR.startSec >= 0.35) return 82;
        std::printf("TrimIntroSilence=%.3fs shiftedStart=%.3fs OK\n", cutSec, trimmedR.startSec);

        // 7b. Dynamic Tail Length + Async Worker Render + Clickless 10ms Live Bypass Ramp + User Defaults
        double tailActive = eng.getTailLengthSeconds();
        if (tailActive < 2.5 || std::abs(proc->getTailLengthSeconds() - tailActive) > 1e-6) return 83;
        eng.toggleRegionMute(rTrimId);
        double tailMuted = eng.getTailLengthSeconds();
        if (tailMuted > 0.001) return 84;
        eng.toggleRegionMute(rTrimId);

        uint64_t genBefore = eng.getCompletedRenderGen();
        EffectParams ap = eng.getActiveParams(rTrimId, kThrowVox);
        ap.knob1 = 0.85f;
        eng.updateRegionParams(rTrimId, kThrowVox, ap, true);
        if (!eng.waitForAsyncRender(4000) || eng.getCompletedRenderGen() <= genBefore) return 85;

        // Live 10ms crossfade bypass ramp check while playing
        eng.addRegion(kPhone, trimmedR.startSec, trimmedR.endSec);
        eng.setWithSongMode(true);
        eng.setPlaying(true);
        eng.setPlayheadSec(trimmedR.startSec + 0.12);
        buf.clear();
        proc->processBlock(buf, midi);
        float preBypassPeak = buf.getMagnitude(0, 0, 512);
        proc->setBypassFromUi(true);
        juce::AudioBuffer<float> rampHead(2, 128);
        rampHead.clear();
        proc->processBlock(rampHead, midi);
        float midRampPeak = rampHead.getMagnitude(0, 0, 64);
        for (int s = 0; s < 6; ++s) { buf.clear(); proc->processBlock(buf, midi); }
        float postRampPeak = buf.getMagnitude(0, 0, 512);
        eng.setPlaying(false);
        buf.clear();
        proc->processBlock(buf, midi);
        proc->setBypassFromUi(false);
        if (preBypassPeak < 0.01f || midRampPeak < 0.0005f || postRampPeak > 1e-4f) {
            std::printf("BypassRampFAIL pre=%.5f mid=%.5f post=%.5f\n", preBypassPeak, midRampPeak, postRampPeak);
            return 86;
        }

        // User Defaults (.vpd) round-trip check
        if (eng.getUserDefaultsPath().empty()) return 87;
        auto& eng2 = proc2->getEngine();
        auto defFile = tempDir.getChildFile("test_defaults.vpd");
        defFile.deleteFile();
        std::filesystem::path defPath(defFile.getFullPathName().toStdString());
        eng2.setExportMode(2);
        eng2.setWetLowCut(true);
        eng2.setAutoDuckAmount(0.65f);
        eng2.setDeBreathAmount(0.75f);
        eng2.setPumpMode(3);
        bool origFav0 = eng2.isEffectFavorite(kBackverb);
        if (!origFav0) eng2.toggleEffectFavorite(kBackverb);
        eng2.setMasterWetMix(0.72f);
        if (!eng2.saveUserDefaultsToPath(defPath)) return 88;
        eng2.setExportMode(0);
        eng2.setWetLowCut(false);
        eng2.setAutoDuckAmount(0.0f);
        eng2.setDeBreathAmount(0.0f);
        eng2.setPumpMode(0);
        eng2.toggleEffectFavorite(kBackverb);
        eng2.setMasterWetMix(0.33f);
        if (!eng2.loadUserDefaultsFromPath(defPath)) return 89;
        if (eng2.getExportMode() != 2 || !eng2.isWetLowCut() ||
            std::abs(eng2.getAutoDuckAmount() - 0.65f) > 0.01f ||
            std::abs(eng2.getDeBreathAmount() - 0.75f) > 0.01f ||
            eng2.getPumpMode() != 3 || !eng2.isEffectFavorite(kBackverb) ||
            std::abs(eng2.getMasterWetMix() - 0.72f) > 0.01f) return 90;
        defFile.deleteFile();

        // Favorites & Window Size VPF2 round-trip check
        auto favFile = tempDir.getChildFile("test_prefs.vpf");
        favFile.deleteFile();
        std::filesystem::path favPath(favFile.getFullPathName().toStdString());
        eng2.setFavMask((1u << kBackverb) | (1u << kShimmer));
        eng2.setSavedUiSize(1240, 854, false);
        if (!eng2.saveFavoritesToPath(favPath)) return 91;
        eng2.setFavMask(0u);
        eng2.setSavedUiSize(900, 620, false);
        if (!eng2.loadFavoritesFromPath(favPath) ||
            !eng2.isEffectFavorite(kBackverb) || !eng2.isEffectFavorite(kShimmer) ||
            eng2.isEffectFavorite(kThrowVox) ||
            eng2.getSavedUiWidth() != 1240 || eng2.getSavedUiHeight() != 854) return 92;
        favFile.deleteFile();

        // Single-Phrase WAV Export + Wet Width Mono M/S + Auto-Gain Match check
        auto phraseFile = tempDir.getChildFile("test_phrase.wav");
        phraseFile.deleteFile();
        if (!eng.exportRegionWavToFile(rTrimId, phraseFile.getFullPathName().toStdString()) ||
            !phraseFile.existsAsFile() || phraseFile.getSize() < 4096) return 93;
        phraseFile.deleteFile();

        // Wet Stereo Width Mono check (kPanning stereo wet collapses to L==R when width=0)
        int rPanId = eng.addRegion(kPanning, trimmedR.startSec, trimmedR.endSec);
        eng.setWetWidth(0.0f);
        eng.setWithSongMode(true);
        eng.setPlaying(true);
        eng.setPlayheadSec(trimmedR.startSec + 0.10);
        buf.clear();
        proc->processBlock(buf, midi);
        float maxStereoDiff = 0.0f;
        for (int i = 0; i < 512; ++i) {
            maxStereoDiff = std::max(maxStereoDiff, std::abs(buf.getSample(0, i) - buf.getSample(1, i)));
        }
        eng.setWetWidth(1.0f);
        if (maxStereoDiff > 1e-4f) return 94;
        if (rPanId >= 0) eng.removeRegionById(rPanId);

        // Auto-Gain Match check on high-drive vocal
        eng.setAutoGainMatch(false);
        EffectParams dp = makeDefaultParams(kDrive);
        dp.knob1 = 0.95f;
        dp.level = 0.95f;
        int rDrv = eng.addRegion(kDrive, trimmedR.startSec, trimmedR.endSec);
        if (rDrv >= 0) eng.updateRegionParams(rDrv, kDrive, dp);
        eng.setWithSongMode(false);
        eng.setPlayheadSec(trimmedR.startSec + 0.10);
        buf.clear();
        proc->processBlock(buf, midi);
        float rawDrivePk = buf.getMagnitude(0, 0, 512);
        eng.setAutoGainMatch(true);
        eng.renderAllLanes();
        eng.setPlayheadSec(trimmedR.startSec + 0.10);
        buf.clear();
        proc->processBlock(buf, midi);
        float matchedDrivePk = buf.getMagnitude(0, 0, 512);
        eng.setAutoGainMatch(false);
        eng.setPlaying(false);
        buf.clear();
        proc->processBlock(buf, midi);
        if (rDrv >= 0) eng.removeRegionById(rDrv);
        if (matchedDrivePk >= rawDrivePk * 0.98f || matchedDrivePk < 0.05f) return 95;

        // Phrase directory export with BPM tag + Multi-Region moveRegionGroup check
        std::string phraseOut = eng.exportRegionWavToDir(rTrimId, tempDir.getFullPathName().toStdString());
        if (phraseOut.empty() || phraseOut.find("_PHRASE") == std::string::npos || phraseOut.find("BPM") == std::string::npos) return 96;
        juce::File(juce::String::fromUTF8(phraseOut.c_str())).deleteFile();
        int rGrp1 = eng.addRegion(kBackverb, 0.20, 0.45);
        int rGrp2 = eng.addRegion(kShimmer, 0.60, 0.85);
        if (rGrp1 < 0 || rGrp2 < 0) return 97;
        eng.moveRegionGroup({ { rGrp1, 0.35 }, { rGrp2, 0.75 } });
        PaintRegion prG1{}, prG2{};
        if (!eng.getRegionById(rGrp1, prG1) || !eng.getRegionById(rGrp2, prG2) ||
            std::abs(prG1.startSec - 0.35) > 0.01 || std::abs(prG2.startSec - 0.75) > 0.01) return 98;
        eng.removeRegionById(rGrp1);
        eng.removeRegionById(rGrp2);

        // splitRegionIntoWords check on 2 separated vocal bursts
        std::vector<float> wordsBufL(44100 * 3, 0.0f), wordsBufR(44100 * 3, 0.0f);
        for (int i = 8820; i < 22050; ++i) {
            float s = static_cast<float>(0.35 * std::sin(2.0 * kPi * 240.0 * i / 44100.0));
            wordsBufL[static_cast<size_t>(i)] = wordsBufR[static_cast<size_t>(i)] = s;
        }
        for (int i = 44100; i < 66150; ++i) {
            float s = static_cast<float>(0.35 * std::sin(2.0 * kPi * 300.0 * i / 44100.0));
            wordsBufL[static_cast<size_t>(i)] = wordsBufR[static_cast<size_t>(i)] = s;
        }
        eng2.loadStereoBuffer(wordsBufL.data(), wordsBufR.data(), wordsBufL.size(), 44100.0);
        int wideId = eng2.addRegion(kPhone, 0.10, 1.70);
        auto splitWordIds = eng2.splitRegionIntoWords(wideId);
        if (splitWordIds.size() < 2) return 99;

        // Quantize Regions to Beat Grid + Tempo-Reactive BPM Re-render + Keep-FX Vocal Reload
        eng2.setSnapMode(2); // 1/8 beat @ 140 BPM (~0.2143s)
        double preQStart = 0.0;
        {
            PaintRegion qr{};
            if (eng2.getRegionById(splitWordIds.front(), qr)) preQStart = qr.startSec;
        }
        int qCnt = eng2.quantizeAllRegions();
        if (qCnt <= 0) return 100;
        uint64_t bpmGen0 = eng2.getCompletedRenderGen();
        eng2.setBpm(105.0);
        if (!eng2.waitForAsyncRender(2000) || eng2.getCompletedRenderGen() <= bpmGen0) return 101;
        size_t keepCountBefore = eng2.getRegionsSnapshot().size();
        if (!eng2.loadStereoBuffer(wordsBufL.data(), wordsBufR.data(), wordsBufL.size(), 44100.0, true) ||
            eng2.getRegionsSnapshot().size() != keepCountBefore) return 102;
        eng2.setBpm(140.0);
        eng2.waitForAsyncRender(2000);

        // External Sidechain Bus pumping + Stereo Phase Correlation meter check
        auto scProc = std::make_unique<VoxPaintProcessor>();
        scProc->getEngine().setAutoPersistFavorites(false);
        if (!scProc->setBusesLayout(stSc)) return 103;
        scProc->prepareToPlay(44100.0, 512);
        auto& scEng = scProc->getEngine();
        scEng.loadStereoBuffer(wordsBufL.data(), wordsBufR.data(), wordsBufL.size(), 44100.0);
        scEng.addRegion(kBackverb, 0.15, 0.85);
        scEng.setWithSongMode(true);
        scEng.setPlaying(true);
        scEng.setPlayheadSec(0.30);
        juce::AudioBuffer<float> scBuf(4, 512);
        scBuf.clear();
        for (int i = 0; i < 512; ++i) {
            scBuf.setSample(2, i, 0.85f);
            scBuf.setSample(3, i, 0.85f);
        }
        scProc->processBlock(scBuf, midi);
        float scLvlNow = scEng.getExtSidechainLevel();
        float posCorr = scEng.getLivePhaseCorr();
        if (scLvlNow < 0.05f || posCorr < 0.5f) return 104;
        // Verify anti-phase audio drives negative correlation (< -0.5)
        scEng.setPlaying(false);
        for (int b = 0; b < 8; ++b) {
            scBuf.clear();
            for (int i = 0; i < 512; ++i) {
                float s = static_cast<float>(0.4 * std::sin(2.0 * kPi * 300.0 * (b * 512 + i) / 44100.0));
                scBuf.setSample(0, i, s);
                scBuf.setSample(1, i, -s);
            }
            scProc->processBlock(scBuf, midi);
        }
        float negCorr = scEng.getLivePhaseCorr();
        scProc.reset();
        if (negCorr > -0.4f) return 105;

        // Interactive 3-point TapeStop Curve verification (math + audible DSP output change)
        EffectParams tpA = makeDefaultParams(kTapeStop);
        tpA.dropB = 20; tpA.knob1 = 0.85f; tpA.knob4 = 0.0f;
        EffectParams tpB = makeDefaultParams(kTapeStop);
        tpB.dropB = 0; tpB.knob1 = 0.22f; tpB.knob4 = 0.55f;
        double holdSpd = evalTapeStopCurve(tpA, 0.15);
        double midSpdA = evalTapeStopCurve(tpA, 0.60);
        double midSpdB = evalTapeStopCurve(tpB, 0.50);
        double endSpdB = evalTapeStopCurve(tpB, 1.00);
        if (std::abs(holdSpd - 1.0) > 1e-6 || midSpdA <= midSpdB + 0.15 || endSpdB < 0.20) return 106;

        eng2.clearAll();
        int tsDspId = eng2.addRegion(kTapeStop, 0.20, 1.20);
        eng2.updateRegionParams(tsDspId, kTapeStop, tpA);
        eng2.renderAllLanes();
        std::vector<float> pkLA, pkRA, pkLB, pkRB;
        eng2.getStereoWetLanePeaks(kTapeStop, 0.20, 1.20, 32, pkLA, pkRA);
        eng2.updateRegionParams(tsDspId, kTapeStop, tpB);
        eng2.renderAllLanes();
        eng2.getStereoWetLanePeaks(kTapeStop, 0.20, 1.20, 32, pkLB, pkRB);
        float tsDiffSum = 0.0f;
        for (size_t i = 0; i < pkLA.size() && i < pkLB.size(); ++i) tsDiffSum += std::abs(pkLA[i] - pkLB[i]);
        if (tsDiffSum < 0.05f) return 107;

        // DeepVox (-12st Octave Sub-Chest + Formant Throat) DSP check
        eng2.clearAll();
        std::vector<float> dvInL(44100 * 2, 0.0f), dvInR(44100 * 2, 0.0f);
        for (size_t i = 0; i < dvInL.size(); ++i) {
            double t = static_cast<double>(i) / 44100.0;
            float s = static_cast<float>(0.32 * (std::sin(2.0 * kPi * 220.0 * t) + 0.55 * std::sin(2.0 * kPi * 440.0 * t) + 0.30 * std::sin(2.0 * kPi * 880.0 * t)));
            dvInL[i] = dvInR[i] = s;
        }
        eng2.loadStereoBuffer(dvInL.data(), dvInR.data(), dvInL.size(), 44100.0);
        int dvId = eng2.addRegion(kDeepVox, 0.20, 1.40);
        eng2.setRegionKillDry(dvId, true, true);
        eng2.setExportMode(2); // WET SUM
        std::vector<float> dvBrightPksL, dvBrightPksR, dvDarkPksL, dvDarkPksR;
        EffectParams dpB = makeDefaultParams(kDeepVox); dpB.knob2 = 0.0f;
        eng2.updateRegionParams(dvId, kDeepVox, dpB);
        eng2.renderAllLanes();
        eng2.getStereoWetLanePeaks(kDeepVox, 0.35, 1.25, 32, dvBrightPksL, dvBrightPksR);
        EffectParams dpD = makeDefaultParams(kDeepVox); dpD.knob2 = 0.90f;
        eng2.updateRegionParams(dvId, kDeepVox, dpD);
        eng2.renderAllLanes();
        eng2.getStereoWetLanePeaks(kDeepVox, 0.35, 1.25, 32, dvDarkPksL, dvDarkPksR);
        float dvMean = 0.0f, dvDiff = 0.0f;
        for (size_t i = 0; i < dvDarkPksL.size(); ++i) {
            dvMean += dvDarkPksL[i];
            dvDiff += std::abs(dvBrightPksL[i] - dvDarkPksL[i]);
        }
        dvMean /= static_cast<float>(std::max<size_t>(1, dvDarkPksL.size()));
        if (dvMean < 0.15f || dvDiff < 0.05f) return 108;

        // HighVox (+12st @75% + Angel Air Exciter) + ThrowVox Progressive Dark/Duck + Curated Preset Names
        if (std::abs(evalHighVoxSemitones(0.75f) - 12.0) > 1e-6) return 109;
        int hvId = eng2.addRegion(kHighVox, 0.25, 1.35);
        eng2.setRegionKillDry(hvId, true, true);
        eng2.renderAllLanes();
        std::vector<float> hvL, hvR;
        eng2.getStereoWetLanePeaks(kHighVox, 0.35, 1.25, 32, hvL, hvR);
        float hvMean = 0.0f;
        for (float v : hvL) hvMean += v;
        hvMean /= static_cast<float>(std::max<size_t>(1, hvL.size()));
        if (hvMean < 0.12f) return 110;

        // ThrowVox tail vocal ducking: tail in silence vs tail overlapped by second loud vocal phrase
        std::vector<float> thQuietTail(44100 * 3, 0.0f), thLoudTail(44100 * 3, 0.0f);
        for (size_t i = 4410; i < 17640; ++i) {
            float s = static_cast<float>(0.35 * std::sin(2.0 * kPi * 260.0 * i / 44100.0));
            thQuietTail[i] = thLoudTail[i] = s;
        }
        for (size_t i = 26460; i < 66150; ++i) { // next vocal phrase overlapping delay repeat region!
            thLoudTail[i] = static_cast<float>(0.40 * std::sin(2.0 * kPi * 310.0 * i / 44100.0));
        }
        eng2.clearAll();
        eng2.loadStereoBuffer(thQuietTail.data(), thQuietTail.data(), thQuietTail.size(), 44100.0);
        eng2.addRegion(kThrowVox, 0.10, 0.42);
        eng2.renderAllLanes();
        std::vector<float> tqL, tqR, tlL, tlR;
        eng2.getStereoWetLanePeaks(kThrowVox, 0.65, 1.45, 24, tqL, tqR);
        eng2.loadStereoBuffer(thLoudTail.data(), thLoudTail.data(), thLoudTail.size(), 44100.0, true);
        eng2.renderAllLanes();
        eng2.getStereoWetLanePeaks(kThrowVox, 0.65, 1.45, 24, tlL, tlR);
        float sumQ = 0.0f, sumL = 0.0f;
        for (size_t i = 0; i < tqL.size() && i < tlL.size(); ++i) { sumQ += tqL[i]; sumL += tlL[i]; }
        if (sumL >= sumQ * 0.90f) return 111;

        for (int e = 0; e < kNumEffects; ++e) {
            for (int pIdx = 0; pIdx < 4; ++pIdx) {
                const char* pn = getEffectPresetName(e, pIdx);
                if (!pn || !pn[0]) return 112;
                (void)makePresetFlavor(e, pIdx);
            }
        }

        // 7c. Smart Listen (Auto-Arm + Silence Guard + Pre-Roll + Auto-Disarm Loop Protect + Re-Listen)
        {
            auto procSL = std::make_unique<VoxPaintProcessor>();
            procSL->prepareToPlay(44100.0, 512);
            auto& slEng = procSL->getEngine();
            slEng.setAutoPersistFavorites(false);
            if (!slEng.isAutoCaptureOnPlay() || !slEng.isListenArmed()) return 113;

            juce::AudioBuffer<float> slBuf(2, 512);
            juce::MidiBuffer slMidi;
            slEng.updateHostContext(130.0, true, 0.0, true, true);
            slBuf.clear();
            for (int b = 0; b < 8; ++b) procSL->processBlock(slBuf, slMidi);
            if (slEng.isCapturing() || slEng.getCapturedFrames() != 0) return 114;

            for (int b = 0; b < 6; ++b) {
                double musicPos = static_cast<double>(b * 512) / 44100.0 * (130.0 / 60.0);
                slEng.updateHostContext(130.0, true, musicPos, true, true);
                for (int i = 0; i < 512; ++i) {
                    float v = static_cast<float>(0.30 * std::sin(2.0 * kPi * 240.0 * (b * 512 + i) / 44100.0));
                    slBuf.setSample(0, i, v); slBuf.setSample(1, i, v);
                }
                procSL->processBlock(slBuf, slMidi);
            }
            if (!slEng.isCapturing()) return 115;
            slEng.updateHostContext(130.0, true, 0.5, true, false);
            if (slEng.isCapturing() || !slEng.consumePendingFinalizeCapture() || slEng.isListenArmed() || slEng.getCapturedFrames() == 0)
                return 116;

            int regProt = slEng.addRegion(kThrowVox, 0.01, std::min(0.08, slEng.getCaptureSeconds()));
            if (regProt < 0) return 117;
            // Re-play DAW while disarmed -> must NOT wipe existing painted region!
            slEng.updateHostContext(130.0, true, 0.0, true, true);
            for (int i = 0; i < 512; ++i) { slBuf.setSample(0, i, 0.30f); slBuf.setSample(1, i, 0.30f); }
            procSL->processBlock(slBuf, slMidi);
            slEng.updateHostContext(130.0, true, 0.1, true, false);
            if (slEng.isCapturing() || slEng.getRegionsSnapshot().size() != 1u) return 118;

            // User clicks Listen to re-arm & record new take
            slEng.toggleListen(false);
            if (!slEng.isListenArmed()) return 119;
            slEng.updateHostContext(130.0, true, 0.0, true, true);
            for (int b = 0; b < 4; ++b) procSL->processBlock(slBuf, slMidi);
            if (!slEng.isCapturing()) return 120;
            slEng.updateHostContext(130.0, true, 0.2, true, false);
            (void)slEng.consumePendingFinalizeCapture();
        }

        // 7d. Apply to Phrase Ends Only + Spectral De-Breath + On-Wave Clip Peaks + Alt Scrub Preview
        int phraseEndsAdded = 0;
        float vowelBeforeBr = 0.0f, vowelAfterBr = 0.0f, breathBeforeBr = 0.0f, breathAfterBr = 0.0f;
        float clipMaxHot = 0.0f, clipQuietTail = 0.0f;
        {
            std::vector<float> phAudio(44100 * 7, 0.0f);
            auto fillPhrase = [&](double t0, double t1) {
                size_t a = static_cast<size_t>(t0 * 44100.0);
                size_t b = static_cast<size_t>(t1 * 44100.0);
                for (size_t i = a; i < b && i < phAudio.size(); ++i) {
                    phAudio[i] = static_cast<float>(0.32 * std::sin(2.0 * kPi * 210.0 * i / 44100.0));
                }
            };
            fillPhrase(0.20, 1.95);
            fillPhrase(2.40, 4.15);
            fillPhrase(4.65, 6.50);
            eng2.clearAll(true);
            eng2.setDeBreathAmount(0.0f);
            eng2.loadStereoBuffer(phAudio.data(), phAudio.data(), phAudio.size(), 44100.0);
            phraseEndsAdded = eng2.applyEffectToPhraseEnds(kThrowVox);
            auto peRegs = eng2.getRegionsSnapshot();
            if (phraseEndsAdded != 3 || peRegs.size() != 3u) return 121;
            for (const auto& pr : peRegs) {
                if ((pr.endSec - pr.startSec) > 1.25 || pr.startSec < 0.70) return 122;
            }

            // De-Breath test: 220+440Hz voiced phrase (0.1..0.7s) + 2.5..5.5kHz breath sound in gap (0.9..1.25s)
            std::vector<float> brAudio(44100 * 2, 0.0f);
            for (size_t i = 4410; i < 30870; ++i) {
                double t = static_cast<double>(i) / 44100.0;
                brAudio[i] = static_cast<float>(0.35 * (0.7 * std::sin(2.0 * kPi * 220.0 * t) + 0.3 * std::sin(2.0 * kPi * 440.0 * t)));
            }
            uint32_t lcg = 0x13572468u;
            Biquad brBpHp, brBpLp;
            brBpHp.setHighPass(44100.0, 2600.0);
            brBpLp.setLowPass(44100.0, 5200.0);
            for (size_t i = 39690; i < 55125; ++i) {
                lcg = lcg * 1664525u + 1013904223u;
                float white = (static_cast<float>(lcg & 0xFFFFu) / 32768.0f) - 1.0f;
                brAudio[i] = brBpLp.process(brBpHp.process(white)) * 0.22f;
            }
            eng2.clearAll(true);
            eng2.setDeBreathAmount(0.0f);
            eng2.loadStereoBuffer(brAudio.data(), brAudio.data(), brAudio.size(), 44100.0);
            int brReg = eng2.addRegion(kHighVox, 0.05, 1.40);
            if (brReg < 0) return 123;
            auto measureSpanRms = [&](double s0, double s1) -> float {
                size_t f0 = static_cast<size_t>(s0 * 44100.0);
                size_t f1 = static_cast<size_t>(s1 * 44100.0);
                eng2.setPlayheadSec(s0);
                eng2.setWithSongMode(false);
                eng2.setPlaying(true);
                double sq = 0.0; size_t cnt = 0;
                juce::AudioBuffer<float> mBuf(2, 512);
                juce::MidiBuffer mMidi;
                size_t nBlocks = (f1 > f0) ? ((f1 - f0) / 512) : 1;
                for (size_t bk = 0; bk < nBlocks; ++bk) {
                    mBuf.clear();
                    proc2->processBlock(mBuf, mMidi);
                    for (int k = 0; k < 512; ++k) {
                        float sm = mBuf.getSample(0, k);
                        sq += static_cast<double>(sm) * static_cast<double>(sm);
                        ++cnt;
                    }
                }
                eng2.setPlaying(false);
                return static_cast<float>(std::sqrt(sq / std::max<size_t>(1, cnt)));
            };
            vowelBeforeBr  = measureSpanRms(0.20, 0.55);
            breathBeforeBr = measureSpanRms(1.02, 1.22);
            eng2.setDeBreathAmount(0.90f);
            eng2.renderAllLanes();
            vowelAfterBr   = measureSpanRms(0.20, 0.55);
            breathAfterBr  = measureSpanRms(1.02, 1.22);
            if (breathAfterBr >= breathBeforeBr * 0.45f || vowelAfterBr < vowelBeforeBr * 0.85f) return 124;

            // Clip peaks + Alt scrub test
            eng2.setDeBreathAmount(0.0f);
            eng2.setRegionGain(brReg, 1.50f, false);
            std::vector<float> clPk;
            eng2.getClipPeaks(0.0, 2.0, 64, 1.0f, 1.0f, 2.0f, clPk);
            for (size_t bi = 0; bi < clPk.size(); ++bi) {
                if (bi >= 8 && bi <= 20) clipMaxHot = std::max(clipMaxHot, clPk[bi]);
                if (bi >= 52) clipQuietTail = std::max(clipQuietTail, clPk[bi]);
            }
            if (clipMaxHot < 0.985f || clipQuietTail > 0.35f) return 125;

            if (!eng2.scrubAtSec(0.25, 0.16)) return 126;
            juce::AudioBuffer<float> scrubBuf(2, 512);
            juce::MidiBuffer scrubMidi;
            scrubBuf.clear();
            proc2->processBlock(scrubBuf, scrubMidi);
            if (scrubBuf.getMagnitude(0, 0, 512) < 0.02f) return 127;
            eng2.stopAudition();
        }

        // 7e. Multi-Select Batch Knob Edit + Humanized Doubler / Freeze / Slapback DSP checks
        float dblLrDiff = 0.0f, frzRms = 0.0f, slapRms = 0.0f;
        {
            eng2.clearAll(true);
            std::vector<float> hBuf(44100 * 3, 0.0f);
            for (size_t i = 4410; i < 66150; ++i) {
                double t = static_cast<double>(i) / 44100.0;
                hBuf[i] = static_cast<float>(0.32 * (0.68 * std::sin(2.0 * kPi * 220.0 * t) + 0.30 * std::sin(2.0 * kPi * 440.0 * t)));
            }
            eng2.loadStereoBuffer(hBuf.data(), hBuf.data(), hBuf.size(), 44100.0);

            int b1 = eng2.addRegion(kThrowVox, 0.20, 0.55);
            int b2 = eng2.addRegion(kThrowVox, 0.85, 1.25);
            int b3 = eng2.addRegion(kBackverb, 1.60, 2.20);
            if (b1 < 0 || b2 < 0 || b3 < 0) return 128;
            std::vector<int> selIds{ b1, b2, b3 };
            eng2.batchSetRegionGain(selIds, 1.22f, false);
            eng2.batchSetRegionMix(selIds, 0.62f, false);
            PaintRegion r1, r2, r3;
            if (!eng2.getRegionById(b1, r1) || !eng2.getRegionById(b2, r2) || !eng2.getRegionById(b3, r3)) return 129;
            if (std::abs(r1.regionGain - 1.22f) > 1e-4f || std::abs(r2.regionGain - 1.22f) > 1e-4f || std::abs(r3.regionGain - 1.22f) > 1e-4f ||
                std::abs(r1.regionMix - 0.62f) > 1e-4f  || std::abs(r2.regionMix - 0.62f) > 1e-4f  || std::abs(r3.regionMix - 0.62f) > 1e-4f)
                return 130;

            EffectParams lvlOnly = makeDefaultParams(kThrowVox);
            lvlOnly.level = 0.55f;
            eng2.batchUpdateMatchingRegionsParams(selIds, kThrowVox, lvlOnly, true);
            if (!eng2.getRegionById(b1, r1) || !eng2.getRegionById(b3, r3) ||
                std::abs(r1.params.level - 0.55f) > 1e-4f || std::abs(r3.params.level - 0.55f) > 1e-4f)
                return 131;

            EffectParams tvP = makeDefaultParams(kThrowVox);
            float origBvK1 = r3.params.knob1;
            tvP.knob1 = 0.91f;
            eng2.batchUpdateMatchingRegionsParams(selIds, kThrowVox, tvP, false);
            if (!eng2.getRegionById(b1, r1) || !eng2.getRegionById(b2, r2) || !eng2.getRegionById(b3, r3) ||
                std::abs(r1.params.knob1 - 0.91f) > 1e-4f || std::abs(r2.params.knob1 - 0.91f) > 1e-4f ||
                std::abs(r3.params.knob1 - origBvK1) > 1e-4f)
                return 132;

            eng2.clearAll(true);
            int dblR = eng2.addRegion(kDoubler, 0.25, 1.35);
            if (dblR < 0) return 133;
            std::vector<float> dl, dr;
            eng2.getStereoWetLanePeaks(kDoubler, 0.25, 1.35, 32, dl, dr);
            for (size_t i = 0; i < dl.size() && i < dr.size(); ++i) dblLrDiff = std::max(dblLrDiff, std::abs(dl[i] - dr[i]));
            if (dblLrDiff < 0.02f) return 134;

            eng2.clearAll(true);
            int frzR = eng2.addRegion(kFreeze, 0.25, 1.25);
            if (frzR < 0) return 135;
            eng2.getWetLanePeaks(kFreeze, 1.30, 2.25, 24, dl);
            for (float v : dl) frzRms += v * v;
            frzRms = std::sqrt(frzRms / std::max<size_t>(1, dl.size()));
            if (frzRms < 0.08f) return 136;

            eng2.clearAll(true);
            int slpR = eng2.addRegion(kSlapback, 0.30, 1.15);
            if (slpR < 0) return 137;
            eng2.getWetLanePeaks(kSlapback, 0.40, 1.45, 24, dr);
            for (float v : dr) slapRms += v * v;
            slapRms = std::sqrt(slapRms / std::max<size_t>(1, dr.size()));
            if (slapRms < 0.08f) return 138;
        }

        std::printf("AsyncRender=gen%llu TailSec=%.2f/%.2f BypassRamp=%.4f->%.5f FavWin=OK PhraseExport=OK MonoWidthDiff=%.5f GainMatch=%.3f->%.3f SplitWords=%zu Quant=%d(%.2fs) ScDuck=%.2f Phi=+%.2f/%.2f TapeCurveDiff=%.3f DeepVox=%.3f/%.3f HighVox=%.3f ThrowDuck=%.3f->%.3f PhraseEnds=%d DeBreath=%.4f->%.4f/v%.3f->%.3f ClipPk=%.2f/%.2f BatchHuman=OK(dbl%.2f/frz%.2f/slp%.2f)\n",
                    static_cast<unsigned long long>(eng.getCompletedRenderGen()),
                    tailActive, tailMuted, midRampPeak, postRampPeak,
                    maxStereoDiff, rawDrivePk, matchedDrivePk, splitWordIds.size(),
                    qCnt, preQStart, scLvlNow, posCorr, negCorr, tsDiffSum, dvMean, dvDiff, hvMean, sumQ, sumL,
                    phraseEndsAdded, breathBeforeBr, breathAfterBr, vowelBeforeBr, vowelAfterBr, clipMaxHot, clipQuietTail,
                    dblLrDiff, frzRms, slapRms);
    }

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

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--verify-bundles") == 0) {
            for (int j = i + 1; j < argc; ++j) {
                if (argv[j][0] == '-') break;
                if (!verifyHostedBundle(juce::File(argv[j])))
                    return 10 + j;
            }
            break;
        }
    }

    std::printf("ALL JUCE CROSS-PLATFORM CHECKS PASSED\n");
    return 0;
}
