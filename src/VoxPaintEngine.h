// src/VoxPaintEngine.h - Cross-Platform C++20 Vocal Paint DSP Engine
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

namespace voxpaint {

inline std::filesystem::path pathFromUtf8(const std::string& utf8) {
    if (utf8.empty()) return {};
    const char8_t* p = reinterpret_cast<const char8_t*>(utf8.data());
    return std::filesystem::path(std::u8string(p, p + utf8.size()));
}

inline std::string utf8FromPath(const std::filesystem::path& p) {
    auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

using WinLock = std::recursive_mutex;

class WinLockGuard {
    std::unique_lock<std::recursive_mutex> g;
public:
    explicit WinLockGuard(std::recursive_mutex& mtx) : g(mtx) {}
};

class WinTryLock {
    std::unique_lock<std::recursive_mutex> g;
public:
    explicit WinTryLock(std::recursive_mutex& mtx) : g(mtx, std::try_to_lock) {}
    bool owns_lock() const { return g.owns_lock(); }
};

constexpr int kNumEffects = 14;
constexpr double kMaxCaptureSeconds = 180.0;
constexpr double kPi = 3.14159265358979323846;

enum EffectId : int {
    kBackverb = 0,
    kStutterVox = 1,
    kThrowVox = 2,
    kDeepVox = 3,
    kHighVox = 4,
    kTapeStop = 5,
    kDoubler = 6,
    kPhone = 7,
    kChop = 8,
    kRise = 9,
    kFreeze = 10,
    kWarp = 11,
    kPanning = 12,
    kPrism = 13
};

struct EffectMeta {
    const char* name;
    const char* desc;
    uint32_t colorRGB;
};

inline const EffectMeta kEffectMeta[kNumEffects] = {
    { "Backverb",   "reverse reverb",                 0xA066FF },
    { "StutterVox", "vocal stutters",                 0x12D0F5 },
    { "ThrowVox",   "echoes thrown off the end",      0xFF3D9A },
    { "DeepVox",    "a deeper, darker voice",         0xFF3B3F },
    { "HighVox",    "a layer one octave up",          0x1FDC8A },
    { "Tape stop",  "the word slows to a stop",       0xFFAB1F },
    { "Doubler",    "two more takes, left and right", 0x4A80FF },
    { "Phone",      "lo-fi radio speaker voice",      0xFF7B39 },
    { "Chop",       "rhythmic trance vocal gate",     0xFFE135 },
    { "Rise",       "pitch climbs up into the drop",  0xC44DFF },
    { "Freeze",     "frozen endless vocal sustain",   0x66F7D6 },
    { "Warp",       "modulated alien formant choir",  0xFF5470 },
    { "Panning",    "stereo L-R bounce & glide",      0x22EEFF },
    { "Prism",      "harmonic 3-voice choir stack",   0xE5C158 }
};

struct DropSpec {
    const char* label;
    double beatsOrMult;
};

inline const DropSpec kBackverbLens[4] = {
    { "1/4",   0.25 },
    { "1/2",   0.50 },
    { "1 BAR", 1.00 },
    { "2 BAR", 2.00 }
};

inline const DropSpec kTremoloRates[13] = {
    { "OFF",      0.0 },
    { "1/1",      1.0 },
    { "1/2",      2.0 },
    { "1/4 DOT",  8.0 / 3.0 },
    { "1/4",      4.0 },
    { "1/4 T",    6.0 },
    { "1/8 DOT",  16.0 / 3.0 },
    { "1/8",      8.0 },
    { "1/8 T",    12.0 },
    { "1/16 DOT", 32.0 / 3.0 },
    { "1/16",     16.0 },
    { "1/16 T",   24.0 },
    { "1/32",     32.0 }
};

inline const DropSpec kStutterRepeats[5] = {
    { "1", 1.0 }, { "2", 2.0 }, { "4", 4.0 }, { "6", 6.0 }, { "8", 8.0 }
};

inline const DropSpec kStutterRates[6] = {
    { "1/4",    1.0 },
    { "1/8",    2.0 },
    { "1/8 T",  3.0 },
    { "1/16",   4.0 },
    { "1/16 T", 6.0 },
    { "1/32",   8.0 }
};

inline const DropSpec kThrowTimes[7] = {
    { "1/1",      4.0 },
    { "1/2",      2.0 },
    { "1/4 DOT",  1.5 },
    { "1/4",      1.0 },
    { "1/8 DOT",  0.75 },
    { "1/8",      0.5 },
    { "1/16",     0.25 }
};

inline const DropSpec kTapeLens[4] = {
    { "1/8",   0.125 },
    { "1/4",   0.25 },
    { "1/2",   0.50 },
    { "1 BAR", 1.00 }
};

inline const DropSpec kChopPatterns[4] = {
    { "EVEN", 0.0 },
    { "SYNC", 1.0 },
    { "RAMP", 2.0 },
    { "TRPL", 3.0 }
};

inline const DropSpec kChopRates[5] = {
    { "1/4",   1.0 },
    { "1/8",   2.0 },
    { "1/8 T", 3.0 },
    { "1/16",  4.0 },
    { "1/32",  8.0 }
};

inline const DropSpec kRisePitches[3] = {
    { "+5 ST",   5.0 },
    { "+7 ST",   7.0 },
    { "+12 OCT", 12.0 }
};

inline const DropSpec kWarpModes[3] = {
    { "ALIEN", 0.0 },
    { "ROBOT", 1.0 },
    { "GIANT", 2.0 }
};

inline const DropSpec kPanModes[4] = {
    { "SWEEP", 0.0 },
    { "PING",  1.0 },
    { "STEP",  2.0 },
    { "DRIFT", 3.0 }
};

inline const DropSpec kPanRates[5] = {
    { "1/1",  0.25 },
    { "1/2",  0.50 },
    { "1/4",  1.00 },
    { "1/8",  2.00 },
    { "1/16", 4.00 }
};

inline const DropSpec kPrismChords[4] = {
    { "OCT+5", 0.0 },
    { "MAJOR", 1.0 },
    { "MINOR", 2.0 },
    { "FIFTH", 3.0 }
};

struct EffectParams {
    int   dropA = 2;
    int   dropB = 0;
    float knob1 = 0.55f;
    float knob2 = 0.65f;
    float knob3 = 0.45f;
    float knob4 = 0.35f;
    float level = 0.82f;
};

struct PaintRegion {
    int id = 0;
    int effectId = 0;
    double startSec = 0.0;
    double endSec = 0.0;
    EffectParams params;
    float fadeInMs = 24.0f;
    float fadeOutMs = 32.0f;
};

inline double snapDivisorForMode(int mode) {
    switch (mode) {
        case 1: return 1.0; // 1/4 beat
        case 2: return 2.0; // 1/8 beat
        case 3: return 4.0; // 1/16 beat
        default: return 0.0;
    }
}

inline EffectParams makeDefaultParams(int effectId) {
    EffectParams p;
    switch (effectId) {
        case kBackverb:
            p.dropA = 2; p.dropB = 0;
            p.knob1 = 0.65f; p.knob2 = 0.62f; p.level = 0.82f;
            break;
        case kStutterVox:
            p.dropA = 2; p.dropB = 3;
            p.knob1 = 0.55f; p.knob2 = 0.52f; p.knob3 = 0.30f; p.level = 0.88f;
            break;
        case kThrowVox:
            p.dropA = 3;
            p.knob1 = 0.52f; p.knob2 = 0.64f; p.knob3 = 0.72f; p.knob4 = 0.38f; p.level = 0.82f;
            break;
        case kDeepVox:
            p.knob1 = 0.72f; p.knob2 = 0.58f; p.knob3 = 0.36f; p.knob4 = 0.28f; p.level = 0.86f;
            break;
        case kHighVox:
            p.knob1 = 0.76f; p.knob2 = 0.65f; p.knob3 = 0.62f; p.knob4 = 0.30f; p.level = 0.80f;
            break;
        case kTapeStop:
            p.dropA = 1;
            p.knob1 = 0.58f; p.knob2 = 0.68f; p.knob3 = 0.22f; p.level = 0.88f;
            break;
        case kDoubler:
            p.knob1 = 0.68f; p.knob2 = 0.45f; p.knob3 = 0.72f; p.knob4 = 0.25f; p.level = 0.82f;
            break;
        case kPhone:
            p.knob1 = 0.56f; p.knob2 = 0.45f; p.knob3 = 0.62f; p.knob4 = 0.22f; p.level = 0.92f;
            break;
        case kChop:
            p.dropA = 0; p.dropB = 3; // EVEN 1/16
            p.knob1 = 0.85f; p.knob2 = 0.22f; p.knob3 = 0.25f; p.level = 0.94f;
            break;
        case kRise:
            p.dropA = 2; // +12 OCT
            p.knob1 = 0.55f; p.knob2 = 0.65f; p.knob3 = 0.75f; p.level = 0.90f;
            break;
        case kFreeze:
            p.knob1 = 0.58f; p.knob2 = 0.42f; p.knob3 = 0.68f; p.knob4 = 0.72f; p.level = 0.84f;
            break;
        case kWarp:
            p.dropA = 0; // ALIEN
            p.knob1 = 0.62f; p.knob2 = 0.48f; p.knob3 = 0.35f; p.level = 0.88f;
            break;
        case kPanning:
            p.dropA = 0; p.dropB = 3; // SWEEP 1/8
            p.knob1 = 0.88f; p.knob2 = 0.45f; p.knob3 = 0.38f; p.knob4 = 0.30f; p.level = 0.94f;
            break;
        case kPrism:
            p.dropA = 0; // OCT+5
            p.knob1 = 0.72f; p.knob2 = 0.64f; p.knob3 = 0.60f; p.level = 0.84f;
            break;
    }
    return p;
}

inline EffectParams makePresetFlavor(int effectId, int presetIdx) {
    EffectParams p = makeDefaultParams(effectId);
    if (presetIdx <= 0) return p;
    if (presetIdx == 1) {
        p.knob1 = std::max(0.18f, p.knob1 * 0.68f);
        p.knob2 = std::min(0.85f, p.knob2 + 0.10f);
        p.knob3 = std::max(0.15f, p.knob3 * 0.70f);
        p.knob4 = std::max(0.15f, p.knob4 * 0.60f);
        p.level = 0.68f;
        if (effectId == kBackverb) { p.dropA = 1; p.dropB = 10; }
        if (effectId == kStutterVox) { p.dropA = 1; p.dropB = 3; }
        if (effectId == kThrowVox) { p.dropA = 5; }
    } else if (presetIdx == 2) {
        p.knob1 = std::min(0.92f, p.knob1 + 0.20f);
        p.knob2 = 0.74f;
        p.knob3 = std::min(0.92f, p.knob3 + 0.22f);
        p.knob4 = 0.70f;
        p.level = 0.88f;
        if (effectId == kBackverb) { p.dropA = 3; p.dropB = 7; }
        if (effectId == kStutterVox) { p.dropA = 3; p.dropB = 4; }
        if (effectId == kThrowVox) { p.dropA = 2; }
    } else {
        p.knob1 = 0.88f; p.knob2 = 0.80f; p.knob3 = 0.82f; p.knob4 = 0.78f; p.level = 0.96f;
        if (effectId == kBackverb) { p.dropA = 2; p.dropB = 10; }
        if (effectId == kStutterVox) { p.dropA = 4; p.dropB = 5; }
        if (effectId == kThrowVox) { p.dropA = 3; }
    }
    return p;
}

struct Biquad {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;

    void reset() { z1 = z2 = 0.0; }

    void setLowPass(double sr, double fc, double q = 0.707) {
        fc = std::clamp(fc, 40.0, sr * 0.45);
        double w0 = 2.0 * kPi * fc / sr;
        double cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw / (2.0 * q);
        double a0 = 1.0 + alpha;
        b0 = ((1.0 - cw) * 0.5) / a0;
        b1 = (1.0 - cw) / a0;
        b2 = b0;
        a1 = (-2.0 * cw) / a0;
        a2 = (1.0 - alpha) / a0;
    }

    void setHighPass(double sr, double fc, double q = 0.707) {
        fc = std::clamp(fc, 25.0, sr * 0.45);
        double w0 = 2.0 * kPi * fc / sr;
        double cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw / (2.0 * q);
        double a0 = 1.0 + alpha;
        b0 = ((1.0 + cw) * 0.5) / a0;
        b1 = -(1.0 + cw) / a0;
        b2 = b0;
        a1 = (-2.0 * cw) / a0;
        a2 = (1.0 - alpha) / a0;
    }

    void setPeak(double sr, double fc, double gainDb, double q = 1.0) {
        fc = std::clamp(fc, 40.0, sr * 0.45);
        double A = std::pow(10.0, gainDb / 40.0);
        double w0 = 2.0 * kPi * fc / sr;
        double cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw / (2.0 * q);
        double a0 = 1.0 + alpha / A;
        b0 = (1.0 + alpha * A) / a0;
        b1 = (-2.0 * cw) / a0;
        b2 = (1.0 - alpha * A) / a0;
        a1 = (-2.0 * cw) / a0;
        a2 = (1.0 - alpha / A) / a0;
    }

    void setHighShelf(double sr, double fc, double gainDb) {
        fc = std::clamp(fc, 200.0, sr * 0.45);
        double A = std::pow(10.0, gainDb / 40.0);
        double w0 = 2.0 * kPi * fc / sr;
        double cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw * 0.5 * std::sqrt((A + 1.0 / A) * 0.5 + 2.0);
        double sqA = std::sqrt(A);
        double a0 = (A + 1.0) - (A - 1.0) * cw + 2.0 * sqA * alpha;
        b0 = (A * ((A + 1.0) + (A - 1.0) * cw + 2.0 * sqA * alpha)) / a0;
        b1 = (-2.0 * A * ((A - 1.0) + (A + 1.0) * cw)) / a0;
        b2 = (A * ((A + 1.0) + (A - 1.0) * cw - 2.0 * sqA * alpha)) / a0;
        a1 = (2.0 * ((A - 1.0) - (A + 1.0) * cw)) / a0;
        a2 = ((A + 1.0) - (A - 1.0) * cw - 2.0 * sqA * alpha) / a0;
    }

    float process(float x) {
        double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return static_cast<float>(y);
    }

    void processBlock(std::vector<float>& buf) {
        reset();
        for (float& x : buf) x = process(x);
    }
};

class DspEngine {
public:
    static constexpr double kOverviewBinSec = 0.004;

    DspEngine() {
        for (int i = 0; i < kNumEffects; ++i) {
            defaultParams[i] = makeDefaultParams(i);
        }
    }

    void prepare(double sr) {
        WinLockGuard lock(dataMutex);
        if (sr < 8000.0) sr = 44100.0;
        if (std::abs(sampleRate - sr) > 1.0 || capL.empty()) {
            sampleRate = sr;
            maxFrames = static_cast<size_t>(kMaxCaptureSeconds * sampleRate);
            capL.assign(maxFrames, 0.0f);
            capR.assign(maxFrames, 0.0f);
            for (int i = 0; i < kNumEffects; ++i) {
                laneL[i].clear();
                laneR[i].clear();
                wetOverview[i].clear();
            }
            dryOverview.clear();
            capturedFrames.store(0);
            playhead.store(0);
        }
    }

    void setBpm(double newBpm) { bpm.store(std::clamp(newBpm, 40.0, 240.0)); }
    double getBpm() const { return bpm.load(); }

    void setHostSyncBpm(bool s) { syncHostBpm.store(s); }
    bool isHostSyncBpm() const { return syncHostBpm.load(); }

    void setLoopPlayback(bool l) { loopPlayback.store(l); }
    bool isLoopPlayback() const { return loopPlayback.load(); }

    void setWithSongMode(bool w) { withSongMode.store(w); }
    bool isWithSongMode() const { return withSongMode.load(); }

    void setFollowHostTransport(bool f) { followHostTransport.store(f); }
    bool isFollowHostTransport() const { return followHostTransport.load(); }

    void setExportMixMode(bool m) { exportMixMode.store(m); }
    bool isExportMixMode() const { return exportMixMode.load(); }

    void setExport24Bit(bool b) { export24Bit.store(b); }
    bool isExport24Bit() const { return export24Bit.load(); }

    void setSnapMode(int m) { snapMode.store(std::clamp(m, 0, 3)); }
    int getSnapMode() const { return snapMode.load(); }

    double quantizeSec(double sec) const {
        double dur = getCaptureSeconds();
        double s = std::clamp(sec, 0.0, std::max(0.0, dur));
        int mode = snapMode.load();
        double div = snapDivisorForMode(mode);
        if (div <= 0.0) return s;
        double stepSec = (60.0 / std::max(40.0, bpm.load())) / div;
        if (stepSec <= 0.001) return s;
        double q = std::round(s / stepSec) * stepSec;
        return std::clamp(q, 0.0, std::max(0.0, dur));
    }

    void setMasterWetMix(float v) { masterWetMix.store(std::clamp(v, 0.0f, 1.0f)); }
    float getMasterWetMix() const { return masterWetMix.load(); }

    void setMasterDryGain(float v) { masterDryGain.store(std::clamp(v, 0.0f, 1.0f)); }
    float getMasterDryGain() const { return masterDryGain.load(); }

    void setMasterOutTrimNorm(float n) { masterOutTrimNorm.store(std::clamp(n, 0.0f, 1.0f)); }
    float getMasterOutTrimNorm() const { return masterOutTrimNorm.load(); }
    float getMasterOutTrimDb() const { return -12.0f + masterOutTrimNorm.load() * 18.0f; }
    float getMasterOutTrimLin() const { return std::pow(10.0f, getMasterOutTrimDb() / 20.0f); }

    void setBypass(bool b) { bypassAll.store(b); }
    bool isBypassed() const { return bypassAll.load(); }

    float getLiveRmsL() const { return liveRmsL.load(); }
    float getLiveRmsR() const { return liveRmsR.load(); }
    float getLivePeakL() const { return livePeakL.load(); }
    float getLivePeakR() const { return livePeakR.load(); }
    bool  isClipped() const { return clipHoldCount.load() > 0; }
    void  resetClip() { clipHoldCount.store(0); livePeakL.store(0.0f); livePeakR.store(0.0f); }

    void setCaptureStartBar(int bar) { captureStartBar.store(std::max(1, bar)); }
    int getCaptureStartBar() const { return captureStartBar.load(); }

    void updateHostContext(double hostBpm, bool hasBpm, double projectTimeMusic, bool hasTimeMusic, bool hostPlaying) {
        if (syncHostBpm.load() && hasBpm && hostBpm >= 40.0 && hostBpm <= 240.0) {
            bpm.store(hostBpm);
        }
        if (hasTimeMusic && projectTimeMusic >= 0.0) {
            lastHostMusic.store(projectTimeMusic);
            if (!capturing.load() && capturedFrames.load() == 0) {
                int curBar = static_cast<int>(std::floor(projectTimeMusic / 4.0)) + 1;
                captureStartBar.store(std::max(1, curBar));
            }
            if (followHostTransport.load() && hostPlaying && !capturing.load() && !playing.load() && !auditioning.load()) {
                size_t total = capturedFrames.load();
                if (total > 0) {
                    double curBpm = bpm.load();
                    double captureOriginBeats = static_cast<double>(captureStartBar.load() - 1) * 4.0;
                    double relBeats = projectTimeMusic - captureOriginBeats;
                    double totalSec = static_cast<double>(total) / sampleRate;
                    double totalBeats = totalSec * (curBpm / 60.0);
                    if (totalBeats > 0.1 && relBeats >= 0.0) {
                        double wrappedBeats = std::fmod(relBeats, totalBeats);
                        size_t targetFrame = static_cast<size_t>((wrappedBeats * 60.0 / curBpm) * sampleRate);
                        if (targetFrame < total) playhead.store(targetFrame);
                    }
                }
            }
        }
        lastHostPlaying.store(hostPlaying);
    }

    void startCapture() {
        WinLockGuard lock(dataMutex);
        if (capL.empty()) {
            maxFrames = static_cast<size_t>(kMaxCaptureSeconds * sampleRate);
            capL.assign(maxFrames, 0.0f);
            capR.assign(maxFrames, 0.0f);
        }
        double hm = lastHostMusic.load();
        if (hm >= 0.0) {
            captureStartBar.store(std::max(1, static_cast<int>(std::floor(hm / 4.0)) + 1));
        }
        capturedFrames.store(0);
        playhead.store(0);
        regions.clear();
        undoStack.clear();
        redoStack.clear();
        selectedRegionId.store(-1);
        dryOverview.clear();
        for (int i = 0; i < kNumEffects; ++i) {
            laneL[i].clear();
            laneR[i].clear();
            wetOverview[i].clear();
        }
        auditioning.store(false);
        playing.store(false);
        capturing.store(true);
    }

    void stopCapture() {
        capturing.store(false);
        WinLockGuard lock(dataMutex);
        rebuildDryOverviewLocked();
        renderAllLanesLocked();
    }

    void toggleCapture() {
        if (capturing.load()) stopCapture();
        else startCapture();
    }

    void setPlaying(bool p) {
        auditioning.store(false);
        auditionLoop.store(false);
        if (p && capturedFrames.load() == 0) return;
        if (p && capturing.load()) stopCapture();
        if (p && playhead.load() >= capturedFrames.load()) playhead.store(0);
        playing.store(p);
    }

    void togglePlaying() { setPlaying(!isPlaying()); }

    void auditionRegion(int regionId, bool loopSingle = false) {
        WinLockGuard lock(dataMutex);
        size_t total = capturedFrames.load();
        if (total == 0) return;
        for (const auto& r : regions) {
            if (r.id == regionId) {
                double leadIn = (r.effectId == kBackverb || r.effectId == kStutterVox) ? 1.8 : 0.35;
                double tailOut = (r.effectId == kThrowVox) ? 2.4 : 0.9;
                double s0 = std::max(0.0, r.startSec - leadIn);
                double s1 = std::min(static_cast<double>(total) / sampleRate, r.endSec + tailOut);
                audStart = static_cast<size_t>(s0 * sampleRate);
                audEnd   = static_cast<size_t>(s1 * sampleRate);
                audEffect = r.effectId;
                if (audEnd <= audStart) return;
                playhead.store(audStart);
                playing.store(false);
                capturing.store(false);
                auditionLoop.store(loopSingle);
                auditioning.store(true);
                return;
            }
        }
    }
    bool isAuditionLooping() const { return auditioning.load() && auditionLoop.load(); }

    bool isCapturing() const { return capturing.load(); }
    bool isPlaying() const { return playing.load() || auditioning.load(); }
    double getSampleRate() const { return sampleRate; }
    size_t getCapturedFrames() const { return capturedFrames.load(); }
    size_t getPlayhead() const { return playhead.load(); }
    double getCaptureSeconds() const { return static_cast<double>(capturedFrames.load()) / sampleRate; }

    void setPlayheadSec(double sec) {
        size_t total = capturedFrames.load();
        if (total == 0) return;
        size_t f = static_cast<size_t>(std::clamp(sec, 0.0, static_cast<double>(total - 1) / sampleRate) * sampleRate);
        playhead.store(f);
    }

    bool detectWordBounds(double clickSec, double& outS0, double& outS1) const {
        WinLockGuard lock(dataMutex);
        size_t total = capturedFrames.load();
        if (total == 0) return false;
        double dur = static_cast<double>(total) / sampleRate;
        double t = std::clamp(clickSec, 0.0, dur);

        const size_t binFrames = std::max<size_t>(128, static_cast<size_t>(0.012 * sampleRate));
        size_t numBins = (total + binFrames - 1) / binFrames;
        if (numBins == 0) return false;

        std::vector<float> env(numBins, 0.0f);
        float maxPeak = 0.001f;
        for (size_t b = 0; b < numBins; ++b) {
            size_t s0 = b * binFrames;
            size_t s1 = std::min(total, s0 + binFrames);
            float pk = 0.0f;
            for (size_t s = s0; s < s1; s += 4) {
                float v = std::max(std::abs(capL[s]), std::abs(capR[s]));
                if (v > pk) pk = v;
            }
            env[b] = pk;
            if (pk > maxPeak) maxPeak = pk;
        }

        size_t cBin = std::min(numBins - 1, static_cast<size_t>((t * sampleRate) / binFrames));
        size_t searchRad = std::max<size_t>(2, static_cast<size_t>((0.12 * sampleRate) / binFrames));
        float thresh = std::max(0.015f, maxPeak * 0.14f);
        if (env[cBin] < thresh) {
            float bestV = env[cBin];
            size_t bestB = cBin;
            size_t b0 = (cBin > searchRad) ? (cBin - searchRad) : 0;
            size_t b1 = std::min(numBins - 1, cBin + searchRad);
            for (size_t b = b0; b <= b1; ++b) {
                if (env[b] > bestV) { bestV = env[b]; bestB = b; }
            }
            cBin = bestB;
        }

        if (env[cBin] < thresh * 0.65f) {
            double halfBeat = 0.5 * (60.0 / bpm.load());
            outS0 = std::max(0.0, t - halfBeat * 0.5);
            outS1 = std::min(dur, outS0 + std::max(0.22, halfBeat));
            return (outS1 - outS0) >= 0.06;
        }

        float localPeak = env[cBin];
        float cutThresh = std::max(0.012f, localPeak * 0.16f);
        int quietRunNeeded = 3;

        size_t leftB = cBin;
        int qCount = 0;
        while (leftB > 0) {
            --leftB;
            if (env[leftB] > localPeak) {
                localPeak = env[leftB];
                cutThresh = std::max(0.012f, localPeak * 0.16f);
            }
            if (env[leftB] < cutThresh) {
                if (++qCount >= quietRunNeeded) { leftB += quietRunNeeded - 1; break; }
            } else {
                qCount = 0;
            }
            if ((cBin - leftB) * binFrames > static_cast<size_t>(1.8 * sampleRate)) break;
        }

        size_t rightB = cBin;
        qCount = 0;
        while (rightB + 1 < numBins) {
            ++rightB;
            if (env[rightB] > localPeak) {
                localPeak = env[rightB];
                cutThresh = std::max(0.012f, localPeak * 0.16f);
            }
            if (env[rightB] < cutThresh) {
                if (++qCount >= quietRunNeeded) { rightB -= (quietRunNeeded - 1); break; }
            } else {
                qCount = 0;
            }
            if ((rightB - cBin) * binFrames > static_cast<size_t>(1.8 * sampleRate)) break;
        }

        outS0 = std::max(0.0, static_cast<double>(leftB * binFrames) / sampleRate);
        outS1 = std::min(dur, static_cast<double>((rightB + 1) * binFrames) / sampleRate);
        if (outS1 - outS0 < 0.10) {
            double pad = (0.12 - (outS1 - outS0)) * 0.5;
            outS0 = std::max(0.0, outS0 - pad);
            outS1 = std::min(dur, outS1 + pad);
        }
        return (outS1 - outS0) >= 0.05;
    }

    void processAudio(const float* inL, const float* inR, float* outL, float* outR, int numSamples) {
        if (numSamples <= 0 || !inL || !outL || !outR) return;
        const float* srcR = inR ? inR : inL;
        float wetScale = masterWetMix.load();
        float dryScale = masterDryGain.load();
        float outTrim  = getMasterOutTrimLin();

        auto finishMeters = [&](float preClipMax) {
            double sL = 0.0, sR = 0.0;
            float pL = 0.0f, pR = 0.0f;
            for (int i = 0; i < numSamples; ++i) {
                float al = std::abs(outL[i]), ar = std::abs(outR[i]);
                if (al > pL) pL = al;
                if (ar > pR) pR = ar;
                sL += outL[i] * outL[i];
                sR += outR[i] * outR[i];
            }
            float rL = static_cast<float>(std::sqrt(sL / numSamples));
            float rR = static_cast<float>(std::sqrt(sR / numSamples));
            float oldL = liveRmsL.load(), oldR = liveRmsR.load();
            liveRmsL.store(rL > oldL ? (oldL * 0.35f + rL * 0.65f) : (oldL * 0.86f + rL * 0.14f));
            liveRmsR.store(rR > oldR ? (oldR * 0.35f + rR * 0.65f) : (oldR * 0.86f + rR * 0.14f));
            float opL = livePeakL.load(), opR = livePeakR.load();
            livePeakL.store(pL > opL ? pL : (opL * 0.94f + pL * 0.06f));
            livePeakR.store(pR > opR ? pR : (opR * 0.94f + pR * 0.06f));
            if (preClipMax >= 0.995f) {
                clipHoldCount.store(90);
            } else {
                int c = clipHoldCount.load();
                if (c > 0) clipHoldCount.store(c - 1);
            }
        };

        if (capturing.load()) {
            size_t cur = capturedFrames.load();
            if (cur == 0 && lastHostMusic.load() >= 0.0) {
                captureStartBar.store(std::max(1, static_cast<int>(std::floor(lastHostMusic.load() / 4.0)) + 1));
            }
            size_t avail = (cur < maxFrames) ? (maxFrames - cur) : 0;
            size_t toCopy = std::min(static_cast<size_t>(numSamples), avail);
            if (toCopy > 0 && !capL.empty()) {
                std::memcpy(capL.data() + cur, inL, toCopy * sizeof(float));
                std::memcpy(capR.data() + cur, srcR, toCopy * sizeof(float));
                capturedFrames.store(cur + toCopy);
                playhead.store(cur + toCopy);
            }
            if (cur + toCopy >= maxFrames) capturing.store(false);
            float preClip = 0.0f;
            for (int i = 0; i < numSamples; ++i) {
                outL[i] = inL[i];
                outR[i] = srcR[i];
                preClip = std::max(preClip, std::max(std::abs(outL[i]), std::abs(outR[i])));
            }
            finishMeters(preClip);
            return;
        }

        if (auditioning.load()) {
            size_t total = capturedFrames.load();
            WinTryLock lock(renderMutex);
            size_t pos = playhead.load();
            int eff = audEffect;
            bool byp = bypassAll.load();
            bool audLoop = auditionLoop.load();
            float preClip = 0.0f;
            for (int i = 0; i < numSamples; ++i) {
                if (pos >= audEnd || pos >= total) {
                    if (audLoop && audEnd > audStart && total > audStart) {
                        pos = audStart;
                    } else {
                        auditioning.store(false);
                        auditionLoop.store(false);
                        outL[i] = inL[i];
                        outR[i] = srcR[i];
                        continue;
                    }
                }
                if (byp) {
                    outL[i] = capL[pos];
                    outR[i] = capR[pos];
                    ++pos;
                    continue;
                }
                float muteGain = (lock.owns_lock() && pos < dryMuteGain.size()) ? dryMuteGain[pos] : 1.0f;
                float l = capL[pos] * muteGain * dryScale;
                float r = capR[pos] * muteGain * dryScale;
                if (lock.owns_lock() && eff >= 0 && eff < kNumEffects && pos < laneL[eff].size()) {
                    l += laneL[eff][pos] * wetScale;
                    r += laneR[eff][pos] * wetScale;
                }
                l *= outTrim; r *= outTrim;
                preClip = std::max(preClip, std::max(std::abs(l), std::abs(r)));
                outL[i] = softLimit(l);
                outR[i] = softLimit(r);
                ++pos;
            }
            playhead.store(pos);
            finishMeters(preClip);
            return;
        }

        if (playing.load()) {
            size_t total = capturedFrames.load();
            if (total == 0) {
                playing.store(false);
                for (int i = 0; i < numSamples; ++i) { outL[i] = inL[i]; outR[i] = srcR[i]; }
                finishMeters(0.0f);
                return;
            }
            WinTryLock lock(renderMutex);
            size_t pos = playhead.load();
            bool loop = loopPlayback.load();
            bool withSong = withSongMode.load();
            int solo = soloEffect.load();
            bool byp = bypassAll.load();
            float preClip = 0.0f;
            for (int i = 0; i < numSamples; ++i) {
                if (pos >= total) {
                    if (loop) pos = 0;
                    else {
                        playing.store(false);
                        outL[i] = inL[i];
                        outR[i] = srcR[i];
                        continue;
                    }
                }
                if (byp) {
                    outL[i] = withSong ? inL[i] : capL[pos];
                    outR[i] = withSong ? srcR[i] : capR[pos];
                    ++pos;
                    continue;
                }
                float muteGain = (lock.owns_lock() && solo < 0 && pos < dryMuteGain.size()) ? dryMuteGain[pos] : 1.0f;
                float dryL = withSong ? (inL[i] * muteGain * dryScale) : (capL[pos] * muteGain * dryScale);
                float dryR = withSong ? (srcR[i] * muteGain * dryScale) : (capR[pos] * muteGain * dryScale);
                float wL = 0.0f, wR = 0.0f;
                if (lock.owns_lock()) {
                    for (int e = 0; e < kNumEffects; ++e) {
                        if (solo >= 0 && solo != e) continue;
                        if (pos < laneL[e].size()) {
                            wL += laneL[e][pos];
                            wR += laneR[e][pos];
                        }
                    }
                }
                float l = (dryL + wL * wetScale) * outTrim;
                float r = (dryR + wR * wetScale) * outTrim;
                preClip = std::max(preClip, std::max(std::abs(l), std::abs(r)));
                outL[i] = softLimit(l);
                outR[i] = softLimit(r);
                ++pos;
            }
            playhead.store(pos);
            finishMeters(preClip);
            return;
        }

        // Even when host plays DAW timeline without internal audition button, mix live wet lanes when synced!
        if (lastHostPlaying.load() && followHostTransport.load() && capturedFrames.load() > 0) {
            size_t total = capturedFrames.load();
            size_t pos = playhead.load();
            bool byp = bypassAll.load();
            WinTryLock lock(renderMutex);
            float preClip = 0.0f;
            for (int i = 0; i < numSamples; ++i) {
                float l = inL[i], r = srcR[i];
                if (!byp && lock.owns_lock() && pos < total) {
                    float mg = (pos < dryMuteGain.size()) ? dryMuteGain[pos] : 1.0f;
                    l *= mg * dryScale; r *= mg * dryScale;
                    float wL = 0.0f, wR = 0.0f;
                    for (int e = 0; e < kNumEffects; ++e) {
                        if (pos < laneL[e].size()) { wL += laneL[e][pos]; wR += laneR[e][pos]; }
                    }
                    l = (l + wL * wetScale) * outTrim;
                    r = (r + wR * wetScale) * outTrim;
                }
                preClip = std::max(preClip, std::max(std::abs(l), std::abs(r)));
                outL[i] = softLimit(l);
                outR[i] = softLimit(r);
                if (pos < total) ++pos;
            }
            playhead.store(pos);
            finishMeters(preClip);
            return;
        }

        float preClip = 0.0f;
        for (int i = 0; i < numSamples; ++i) {
            outL[i] = inL[i];
            outR[i] = srcR[i];
            preClip = std::max(preClip, std::max(std::abs(outL[i]), std::abs(outR[i])));
        }
        finishMeters(preClip);
    }

    int addRegion(int effectId, double startSec, double endSec) {
        WinLockGuard lock(dataMutex);
        if (endSec <= startSec + 0.02) return -1;
        undoStack.push_back(regions);
        redoStack.clear();
        PaintRegion r;
        r.id = nextRegionId++;
        r.effectId = std::clamp(effectId, 0, kNumEffects - 1);
        r.startSec = startSec;
        r.endSec = endSec;
        r.params = defaultParams[r.effectId];
        regions.push_back(r);
        selectedRegionId.store(r.id);
        renderAllLanesLocked();
        return r.id;
    }

    void addRegionRaw(const PaintRegion& rIn) {
        WinLockGuard lock(dataMutex);
        PaintRegion r = rIn;
        if (r.id <= 0) r.id = nextRegionId++;
        else nextRegionId = std::max(nextRegionId, r.id + 1);
        r.effectId = std::clamp(r.effectId, 0, kNumEffects - 1);
        regions.push_back(r);
        renderAllLanesLocked();
    }

    void pushUndoSnapshot() {
        WinLockGuard lock(dataMutex);
        undoStack.push_back(regions);
        redoStack.clear();
    }

    void resizeRegionFades(int regionId, float fadeInMs, float fadeOutMs, bool reRender = true) {
        WinLockGuard lock(dataMutex);
        for (auto& r : regions) {
            if (r.id == regionId) {
                float maxHalfMs = static_cast<float>((r.endSec - r.startSec) * 480.0);
                r.fadeInMs  = std::clamp(fadeInMs, 2.0f, std::max(8.0f, std::min(1500.0f, maxHalfMs)));
                r.fadeOutMs = std::clamp(fadeOutMs, 2.0f, std::max(8.0f, std::min(1500.0f, maxHalfMs)));
                if (reRender) renderAllLanesLocked();
                return;
            }
        }
    }

    void resizeRegion(int regionId, double newStartSec, double newEndSec, bool reRender = true) {
        WinLockGuard lock(dataMutex);
        double maxDur = std::max(0.1, static_cast<double>(capturedFrames.load()) / sampleRate);
        for (auto& r : regions) {
            if (r.id == regionId) {
                r.startSec = std::clamp(newStartSec, 0.0, maxDur - 0.04);
                r.endSec   = std::clamp(newEndSec, r.startSec + 0.04, maxDur);
                if (reRender) renderAllLanesLocked();
                return;
            }
        }
    }

    int duplicateRegion(int regionId) {
        WinLockGuard lock(dataMutex);
        double maxDur = static_cast<double>(capturedFrames.load()) / sampleRate;
        for (const auto& r : regions) {
            if (r.id == regionId) {
                double span = r.endSec - r.startSec;
                double ns = r.endSec + 0.02;
                double ne = ns + span;
                if (maxDur > 0.1 && ne > maxDur) {
                    ne = maxDur;
                    ns = std::max(0.0, ne - span);
                }
                undoStack.push_back(regions);
                redoStack.clear();
                PaintRegion copy = r;
                copy.id = nextRegionId++;
                copy.startSec = ns;
                copy.endSec = ne;
                regions.push_back(copy);
                selectedRegionId.store(copy.id);
                renderAllLanesLocked();
                return copy.id;
            }
        }
        return -1;
    }

    void removeRegionById(int regionId) {
        WinLockGuard lock(dataMutex);
        auto it = std::remove_if(regions.begin(), regions.end(), [&](const PaintRegion& r) { return r.id == regionId; });
        if (it != regions.end()) {
            undoStack.push_back(regions);
            redoStack.clear();
            regions.erase(it, regions.end());
            if (selectedRegionId.load() == regionId) {
                selectedRegionId.store(regions.empty() ? -1 : regions.back().id);
            }
            renderAllLanesLocked();
        }
    }

    void clearAll() {
        WinLockGuard lock(dataMutex);
        if (regions.empty()) return;
        undoStack.push_back(regions);
        redoStack.clear();
        regions.clear();
        selectedRegionId.store(-1);
        renderAllLanesLocked();
    }

    void undo() {
        WinLockGuard lock(dataMutex);
        if (undoStack.empty()) return;
        redoStack.push_back(regions);
        regions = std::move(undoStack.back());
        undoStack.pop_back();
        selectedRegionId.store(regions.empty() ? -1 : regions.back().id);
        renderAllLanesLocked();
    }

    void redo() {
        WinLockGuard lock(dataMutex);
        if (redoStack.empty()) return;
        undoStack.push_back(regions);
        regions = std::move(redoStack.back());
        redoStack.pop_back();
        selectedRegionId.store(regions.empty() ? -1 : regions.back().id);
        renderAllLanesLocked();
    }

    bool canUndo() const { WinLockGuard lock(dataMutex); return !undoStack.empty(); }
    bool canRedo() const { WinLockGuard lock(dataMutex); return !redoStack.empty(); }

    void setSelectedRegionId(int id) { selectedRegionId.store(id); }
    int getSelectedRegionId() const { return selectedRegionId.load(); }

    void setSoloEffect(int eff) { soloEffect.store(eff); }
    int getSoloEffect() const { return soloEffect.load(); }

    bool getRegionById(int id, PaintRegion& out) const {
        WinLockGuard lock(dataMutex);
        for (const auto& r : regions) {
            if (r.id == id) { out = r; return true; }
        }
        return false;
    }

    void updateRegionParams(int regionId, int effectId, const EffectParams& p) {
        WinLockGuard lock(dataMutex);
        if (effectId >= 0 && effectId < kNumEffects) defaultParams[effectId] = p;
        bool touched = false;
        for (auto& r : regions) {
            if ((regionId >= 0 && r.id == regionId) || (regionId < 0 && r.effectId == effectId)) {
                r.params = p;
                touched = true;
            }
        }
        if (touched) renderAllLanesLocked();
    }

    EffectParams getActiveParams(int regionId, int effectId) const {
        WinLockGuard lock(dataMutex);
        if (regionId >= 0) {
            for (const auto& r : regions) {
                if (r.id == regionId) return r.params;
            }
        }
        if (effectId >= 0 && effectId < kNumEffects) return defaultParams[effectId];
        return EffectParams{};
    }

    std::vector<PaintRegion> getRegionsSnapshot() const {
        WinLockGuard lock(dataMutex);
        return regions;
    }

    int getRegionCountForEffect(int effectId) const {
        WinLockGuard lock(dataMutex);
        int c = 0;
        for (const auto& r : regions) if (r.effectId == effectId) ++c;
        return c;
    }

    void getWaveformPeaks(double viewStartSec, double viewEndSec, int numBins, std::vector<float>& outPeaks) const {
        outPeaks.assign(numBins, 0.0f);
        size_t total = capturedFrames.load();
        if (total == 0 || numBins <= 0 || viewEndSec <= viewStartSec) return;
        double dur = static_cast<double>(total) / sampleRate;
        float dispScale = dryDisplayScale.load();
        auto shapeAmp = [&](float rawPk) -> float {
            float scaled = std::clamp(rawPk * dispScale, 0.0f, 1.0f);
            return std::pow(scaled, 0.90f);
        };
        if (!capturing.load() && !dryOverview.empty()) {
            double binSec = kOverviewBinSec;
            size_t nOv = dryOverview.size();
            for (int b = 0; b < numBins; ++b) {
                double t0 = viewStartSec + (viewEndSec - viewStartSec) * (double(b) / numBins);
                double t1 = viewStartSec + (viewEndSec - viewStartSec) * (double(b + 1) / numBins);
                if (t1 < 0.0 || t0 > dur) continue;
                size_t i0 = static_cast<size_t>(std::max(0.0, t0) / binSec);
                size_t i1 = static_cast<size_t>(std::min(dur, t1) / binSec);
                if (i1 <= i0) i1 = i0 + 1;
                float pk = 0.0f;
                for (size_t k = i0; k < i1 && k < nOv; ++k) {
                    if (dryOverview[k] > pk) pk = dryOverview[k];
                }
                outPeaks[b] = shapeAmp(pk);
            }
            return;
        }
        for (int b = 0; b < numBins; ++b) {
            double t0 = viewStartSec + (viewEndSec - viewStartSec) * (double(b) / numBins);
            double t1 = viewStartSec + (viewEndSec - viewStartSec) * (double(b + 1) / numBins);
            if (t1 < 0.0 || t0 > dur) continue;
            size_t s0 = static_cast<size_t>(std::max(0.0, t0) * sampleRate);
            size_t s1 = static_cast<size_t>(std::min(dur, t1) * sampleRate);
            if (s1 <= s0) s1 = std::min(total, s0 + 1);
            size_t step = std::max<size_t>(1, (s1 - s0) / 28);
            float pk = 0.0f;
            for (size_t s = s0; s < s1 && s < total; s += step) {
                float v = std::max(std::abs(capL[s]), std::abs(capR[s]));
                if (v > pk) pk = v;
            }
            outPeaks[b] = shapeAmp(pk);
        }
    }

    void getWetLanePeaks(int effectId, double viewStartSec, double viewEndSec, int numBins, std::vector<float>& outPeaks) const {
        outPeaks.assign(numBins, 0.0f);
        if (effectId < 0 || effectId >= kNumEffects || numBins <= 0 || viewEndSec <= viewStartSec) return;
        WinLockGuard lock(dataMutex);
        const auto& ov = wetOverview[effectId];
        if (ov.empty()) return;
        size_t nOv = ov.size();
        double dur = static_cast<double>(capturedFrames.load()) / sampleRate;
        double binSec = kOverviewBinSec;
        float dispScale = dryDisplayScale.load();
        for (int b = 0; b < numBins; ++b) {
            double t0 = viewStartSec + (viewEndSec - viewStartSec) * (double(b) / numBins);
            double t1 = viewStartSec + (viewEndSec - viewStartSec) * (double(b + 1) / numBins);
            if (t1 < 0.0 || t0 > dur) continue;
            size_t i0 = static_cast<size_t>(std::max(0.0, t0) / binSec);
            size_t i1 = static_cast<size_t>(std::min(dur, t1) / binSec);
            if (i1 <= i0) i1 = i0 + 1;
            float pk = 0.0f;
            for (size_t k = i0; k < i1 && k < nOv; ++k) {
                if (ov[k] > pk) pk = ov[k];
            }
            outPeaks[b] = std::pow(std::clamp(pk * dispScale, 0.0f, 1.0f), 0.90f);
        }
    }

    void renderAllLanes() {
        WinLockGuard lock(dataMutex);
        renderAllLanesLocked();
    }

    void applySongPreset(int presetIdx) {
        WinLockGuard lock(dataMutex);
        if (capturedFrames.load() == 0) return;
        applySongPresetLocked(presetIdx);
        renderAllLanesLocked();
    }

    void applyRandomSongPreset() {
        WinLockGuard lock(dataMutex);
        if (capturedFrames.load() == 0) return;
        applyRandomSongPresetLocked();
        renderAllLanesLocked();
    }

    void applyEffectToAllWords(int effectId) {
        WinLockGuard lock(dataMutex);
        size_t total = capturedFrames.load();
        if (total == 0 || effectId < 0 || effectId >= kNumEffects) return;
        std::vector<std::pair<double, double>> words;
        detectAllWordsLocked(words);
        if (words.empty()) return;
        undoStack.push_back(regions);
        redoStack.clear();
        for (const auto& w : words) {
            PaintRegion r;
            r.id = nextRegionId++;
            r.effectId = effectId;
            r.startSec = w.first;
            r.endSec = w.second;
            r.params = defaultParams[effectId];
            regions.push_back(r);
            selectedRegionId.store(r.id);
        }
        renderAllLanesLocked();
    }

    bool loadStereoBuffer(const float* srcL, const float* srcR, size_t srcFrames, double sr) {
        if (!srcL || !srcR || srcFrames == 0 || sr < 8000.0) return false;
        WinLockGuard lock(dataMutex);
        if (capL.empty()) prepare(sampleRate);
        double ratio = sr / sampleRate;
        size_t dstFrames = std::min(maxFrames, static_cast<size_t>(std::floor(static_cast<double>(srcFrames) / ratio)));
        for (size_t i = 0; i < dstFrames; ++i) {
            if (std::abs(ratio - 1.0) < 0.0005 && i < srcFrames) {
                capL[i] = srcL[i];
                capR[i] = srcR[i];
            } else {
                double idx = static_cast<double>(i) * ratio;
                capL[i] = cubicHermite(srcL, srcFrames, idx);
                capR[i] = cubicHermite(srcR, srcFrames, idx);
            }
        }
        capturing.store(false);
        playing.store(false);
        auditioning.store(false);
        regions.clear();
        undoStack.clear();
        redoStack.clear();
        selectedRegionId.store(-1);
        capturedFrames.store(dstFrames);
        playhead.store(0);
        rebuildDryOverviewLocked();
        renderAllLanesLocked();
        return dstFrames > 0;
    }

    bool loadWavFile(const std::string& path) {
        std::ifstream ifs(pathFromUtf8(path), std::ios::binary | std::ios::ate);
        if (!ifs) return false;
        std::streamoff fsz = ifs.tellg();
        if (fsz < 44 || fsz > 256LL * 1024 * 1024) return false;
        ifs.seekg(0, std::ios::beg);
        std::vector<uint8_t> raw(static_cast<size_t>(fsz));
        if (!ifs.read(reinterpret_cast<char*>(raw.data()), fsz)) return false;
        size_t readTotal = raw.size();
        if (readTotal < 44 || std::memcmp(raw.data(), "RIFF", 4) != 0 || std::memcmp(raw.data() + 8, "WAVE", 4) != 0) {
            return false;
        }
        uint16_t audioFmt = 0, channels = 0, bits = 0;
        uint32_t sr = 44100;
        size_t dataOff = 0, dataLen = 0;
        size_t off = 12;
        while (off + 8 <= readTotal) {
            uint32_t csize = 0;
            std::memcpy(&csize, raw.data() + off + 4, 4);
            if (std::memcmp(raw.data() + off, "fmt ", 4) == 0 && csize >= 16 && off + 8 + csize <= readTotal) {
                std::memcpy(&audioFmt, raw.data() + off + 8, 2);
                std::memcpy(&channels, raw.data() + off + 10, 2);
                std::memcpy(&sr,       raw.data() + off + 12, 4);
                std::memcpy(&bits,     raw.data() + off + 22, 2);
            } else if (std::memcmp(raw.data() + off, "data", 4) == 0) {
                dataOff = off + 8;
                dataLen = std::min<size_t>(csize, readTotal - dataOff);
                break;
            }
            off += 8 + csize + (csize & 1);
        }
        if (dataOff == 0 || dataLen == 0 || channels == 0 || sr < 8000) return false;
        size_t bytesPerSample = bits / 8;
        if (bytesPerSample == 0) return false;
        size_t srcFrames = dataLen / (bytesPerSample * channels);
        if (srcFrames == 0) return false;
        std::vector<float> tmpL(srcFrames), tmpR(srcFrames);
        for (size_t i = 0; i < srcFrames; ++i) {
            float l = 0.0f, r = 0.0f;
            for (uint16_t ch = 0; ch < std::min<uint16_t>(channels, 2); ++ch) {
                const uint8_t* ptr = raw.data() + dataOff + (i * channels + ch) * bytesPerSample;
                float v = 0.0f;
                if (audioFmt == 3 && bits == 32) {
                    std::memcpy(&v, ptr, 4);
                } else if (audioFmt == 1 && bits == 16) {
                    int16_t s = 0; std::memcpy(&s, ptr, 2);
                    v = static_cast<float>(s) / 32768.0f;
                } else if (audioFmt == 1 && bits == 24) {
                    int32_t s = (ptr[0]) | (ptr[1] << 8) | (static_cast<int8_t>(ptr[2]) << 16);
                    v = static_cast<float>(s) / 8388608.0f;
                }
                if (ch == 0) l = v; else r = v;
            }
            if (channels == 1) r = l;
            tmpL[i] = l; tmpR[i] = r;
        }
        return loadStereoBuffer(tmpL.data(), tmpR.data(), srcFrames, static_cast<double>(sr));
    }

    std::vector<std::string> exportStemsToDir(const std::string& dir) {
        WinLockGuard lock(dataMutex);
        renderAllLanesLocked();
        std::vector<std::string> outFiles;
        size_t total = capturedFrames.load();
        if (total == 0) return outFiles;

        std::filesystem::path baseDir = pathFromUtf8(dir);
        std::error_code ec;
        std::filesystem::create_directories(baseDir, ec);

        std::time_t now = std::time(nullptr);
        std::tm lt{};
#ifdef _WIN32
        localtime_s(&lt, &now);
#else
        localtime_r(&now, &lt);
#endif
        char tsBuf[32];
        std::snprintf(tsBuf, sizeof(tsBuf), "%02d%02d%02d-%02d%02d%02d",
                      (lt.tm_year + 1900) % 100, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec);

        const char* stemNames[kNumEffects] = {
            "BACKVERB", "STUTTERVOX", "THROWVOX", "DEEPVOX", "HIGHVOX", "TAPE_STOP", "DOUBLER",
            "PHONE", "CHOP", "RISE", "FREEZE", "WARP", "PANNING", "PRISM"
        };
        std::string ts(tsBuf);
        auto writeWav = [&](const std::string& fn, const float* l, const float* r, size_t n) -> bool {
            return export24Bit.load() ? writeStereoWav24(fn, l, r, n, static_cast<uint32_t>(sampleRate))
                                      : writeStereoWav32(fn, l, r, n, static_cast<uint32_t>(sampleRate));
        };
        if (exportMixMode.load()) {
            float drySc = masterDryGain.load();
            float wetSc = masterWetMix.load();
            float trim  = getMasterOutTrimLin();
            std::vector<float> mixL(total, 0.0f), mixR(total, 0.0f);
            for (size_t i = 0; i < total; ++i) {
                float mg = (i < dryMuteGain.size()) ? dryMuteGain[i] : 1.0f;
                float l = capL[i] * mg * drySc, r = capR[i] * mg * drySc;
                float wL = 0.0f, wR = 0.0f;
                for (int e = 0; e < kNumEffects; ++e) {
                    if (i < laneL[e].size()) { wL += laneL[e][i]; wR += laneR[e][i]; }
                }
                mixL[i] = softLimit((l + wL * wetSc) * trim);
                mixR[i] = softLimit((r + wR * wetSc) * trim);
            }
            std::string fn = utf8FromPath(baseDir / ("VOXPAINT_MIX " + ts + ".wav"));
            if (writeWav(fn, mixL.data(), mixR.data(), total)) outFiles.push_back(fn);
            return outFiles;
        }

        for (int e = 0; e < kNumEffects; ++e) {
            bool hasRegion = false;
            for (const auto& r : regions) {
                if (r.effectId == e) { hasRegion = true; break; }
            }
            if (!hasRegion) continue;
            std::string fn = utf8FromPath(baseDir / (std::string(stemNames[e]) + " " + ts + " #2.wav"));
            if (writeWav(fn, laneL[e].data(), laneR[e].data(), laneL[e].size())) outFiles.push_back(fn);
        }
        if (outFiles.empty()) {
            std::string fn = utf8FromPath(baseDir / ("VOXPAINT " + ts + ".wav"));
            if (writeWav(fn, capL.data(), capR.data(), total)) outFiles.push_back(fn);
        }
        return outFiles;
    }

    // Full Project Recall Serialization (VP02: settings + regions + captured stereo audio + defaultParams)
    void serializeState(std::vector<uint8_t>& out) const {
        WinLockGuard lock(dataMutex);
        out.clear();
        auto appendBytes = [&](const void* p, size_t n) {
            const uint8_t* b = static_cast<const uint8_t*>(p);
            out.insert(out.end(), b, b + n);
        };
        uint32_t magic = 0x56503032u; // VP02
        appendBytes(&magic, 4);
        uint32_t flags = 0;
        if (syncHostBpm.load())         flags |= 1u << 0;
        if (loopPlayback.load())        flags |= 1u << 1;
        if (withSongMode.load())        flags |= 1u << 2;
        if (followHostTransport.load()) flags |= 1u << 3;
        if (exportMixMode.load())       flags |= 1u << 4;
        if (bypassAll.load())           flags |= 1u << 5;
        if (export24Bit.load())         flags |= 1u << 6;
        appendBytes(&flags, 4);
        int32_t snMode = snapMode.load();
        int32_t stBar  = captureStartBar.load();
        int32_t selId  = selectedRegionId.load();
        appendBytes(&snMode, 4);
        appendBytes(&stBar, 4);
        appendBytes(&selId, 4);

        double b = bpm.load();
        double recSr = sampleRate;
        float wet = masterWetMix.load(), dry = masterDryGain.load(), trimN = masterOutTrimNorm.load();
        appendBytes(&b, 8);
        appendBytes(&recSr, 8);
        appendBytes(&wet, 4);
        appendBytes(&dry, 4);
        appendBytes(&trimN, 4);

        uint32_t numEff = kNumEffects;
        appendBytes(&numEff, 4);
        appendBytes(defaultParams, sizeof(EffectParams) * kNumEffects);

        uint32_t regCount = static_cast<uint32_t>(std::min<size_t>(regions.size(), 256));
        appendBytes(&regCount, 4);
        for (uint32_t i = 0; i < regCount; ++i) {
            appendBytes(&regions[i], sizeof(PaintRegion));
        }

        uint64_t totalFrames = static_cast<uint64_t>(std::min<size_t>(capturedFrames.load(), capL.size()));
        uint32_t audioEnc = (totalFrames == 0) ? 0u : ((totalFrames <= static_cast<uint64_t>(recSr * 45.0)) ? 1u : 2u);
        appendBytes(&audioEnc, 4);
        appendBytes(&totalFrames, 8);
        if (audioEnc == 1u) {
            for (uint64_t i = 0; i < totalFrames; ++i) {
                appendBytes(&capL[i], 4);
                appendBytes(&capR[i], 4);
            }
        } else if (audioEnc == 2u) {
            float pk = 1e-5f;
            for (uint64_t i = 0; i < totalFrames; ++i) {
                pk = std::max(pk, std::max(std::abs(capL[i]), std::abs(capR[i])));
            }
            appendBytes(&pk, 4);
            float inv = 32767.0f / pk;
            for (uint64_t i = 0; i < totalFrames; ++i) {
                int16_t sL = static_cast<int16_t>(std::clamp(std::round(capL[i] * inv), -32767.0f, 32767.0f));
                int16_t sR = static_cast<int16_t>(std::clamp(std::round(capR[i] * inv), -32767.0f, 32767.0f));
                appendBytes(&sL, 2);
                appendBytes(&sR, 2);
            }
        }
    }

    bool deserializeState(const uint8_t* ptr, size_t len) {
        if (!ptr || len < 16) return false;
        size_t pos = 0;
        auto readBytes = [&](void* dst, size_t n) -> bool {
            if (pos + n > len) return false;
            std::memcpy(dst, ptr + pos, n);
            pos += n;
            return true;
        };
        uint32_t magic = 0;
        if (!readBytes(&magic, 4)) return false;

        if (magic == 0x56503031u) {
            double b = 140.0;
            uint32_t count = 0;
            if (!readBytes(&b, 8) || !readBytes(&count, 4)) return false;
            setBpm(b);
            WinLockGuard lock(dataMutex);
            regions.clear();
            undoStack.clear();
            redoStack.clear();
            count = std::min<uint32_t>(count, 256);
            struct LegacyRegion { int id; int effectId; double startSec; double endSec; EffectParams params; };
            for (uint32_t i = 0; i < count; ++i) {
                LegacyRegion lr{};
                if (!readBytes(&lr, sizeof(LegacyRegion))) break;
                PaintRegion r;
                r.id = (lr.id <= 0) ? nextRegionId++ : lr.id;
                nextRegionId = std::max(nextRegionId, r.id + 1);
                r.effectId = std::clamp(lr.effectId, 0, kNumEffects - 1);
                r.startSec = lr.startSec;
                r.endSec = lr.endSec;
                r.params = lr.params;
                regions.push_back(r);
            }
            renderAllLanesLocked();
            return true;
        }

        if (magic != 0x56503032u) return false;
        uint32_t flags = 0;
        int32_t snMode = 0, stBar = 1, selId = -1;
        double b = 140.0, recSr = 44100.0;
        float wet = 1.0f, dry = 1.0f, trimN = 12.0f / 18.0f;
        if (!readBytes(&flags, 4) || !readBytes(&snMode, 4) || !readBytes(&stBar, 4) || !readBytes(&selId, 4)) return false;
        if (!readBytes(&b, 8) || !readBytes(&recSr, 8) || !readBytes(&wet, 4) || !readBytes(&dry, 4) || !readBytes(&trimN, 4)) return false;

        uint32_t numEff = 0;
        if (!readBytes(&numEff, 4)) return false;
        EffectParams tmpDef[kNumEffects]{};
        for (int i = 0; i < kNumEffects; ++i) tmpDef[i] = makeDefaultParams(i);
        uint32_t loadEff = std::min<uint32_t>(numEff, kNumEffects);
        if (loadEff > 0 && !readBytes(tmpDef, sizeof(EffectParams) * loadEff)) return false;
        for (uint32_t i = loadEff; i < numEff; ++i) { EffectParams skip; readBytes(&skip, sizeof(skip)); }

        uint32_t regCount = 0;
        if (!readBytes(&regCount, 4)) return false;
        regCount = std::min<uint32_t>(regCount, 256);
        std::vector<PaintRegion> newRegs;
        newRegs.reserve(regCount);
        for (uint32_t i = 0; i < regCount; ++i) {
            PaintRegion r{};
            if (!readBytes(&r, sizeof(PaintRegion))) return false;
            r.effectId = std::clamp(r.effectId, 0, kNumEffects - 1);
            r.fadeInMs = std::clamp(r.fadeInMs, 2.0f, 1500.0f);
            r.fadeOutMs = std::clamp(r.fadeOutMs, 2.0f, 1500.0f);
            newRegs.push_back(r);
        }

        uint32_t audioEnc = 0;
        uint64_t totalFrames = 0;
        std::vector<float> decL, decR;
        if (pos + 12 <= len && readBytes(&audioEnc, 4) && readBytes(&totalFrames, 8) && audioEnc != 0 && totalFrames > 0) {
            uint64_t maxSave = static_cast<uint64_t>(kMaxCaptureSeconds * std::max(8000.0, recSr));
            totalFrames = std::min(totalFrames, maxSave);
            decL.resize(static_cast<size_t>(totalFrames), 0.0f);
            decR.resize(static_cast<size_t>(totalFrames), 0.0f);
            if (audioEnc == 1u) {
                for (uint64_t i = 0; i < totalFrames; ++i) {
                    if (!readBytes(&decL[i], 4) || !readBytes(&decR[i], 4)) break;
                }
            } else if (audioEnc == 2u) {
                float pk = 1.0f;
                if (readBytes(&pk, 4)) {
                    float scale = pk / 32767.0f;
                    for (uint64_t i = 0; i < totalFrames; ++i) {
                        int16_t sL = 0, sR = 0;
                        if (!readBytes(&sL, 2) || !readBytes(&sR, 2)) break;
                        decL[i] = sL * scale;
                        decR[i] = sR * scale;
                    }
                }
            }
        }

        setBpm(b);
        syncHostBpm.store((flags & (1u << 0)) != 0);
        loopPlayback.store((flags & (1u << 1)) != 0);
        withSongMode.store((flags & (1u << 2)) != 0);
        followHostTransport.store((flags & (1u << 3)) != 0);
        exportMixMode.store((flags & (1u << 4)) != 0);
        bypassAll.store((flags & (1u << 5)) != 0);
        export24Bit.store((flags & (1u << 6)) != 0);
        snapMode.store(std::clamp<int>(snMode, 0, 3));
        captureStartBar.store(std::max<int>(1, stBar));
        masterWetMix.store(std::clamp(wet, 0.0f, 1.0f));
        masterDryGain.store(std::clamp(dry, 0.0f, 1.0f));
        masterOutTrimNorm.store(std::clamp(trimN, 0.0f, 1.0f));

        WinLockGuard lock(dataMutex);
        if (capL.empty()) prepare(sampleRate);
        for (int i = 0; i < kNumEffects; ++i) defaultParams[i] = tmpDef[i];
        if (!decL.empty()) {
            double ratio = std::max(8000.0, recSr) / sampleRate;
            size_t dstFrames = std::min(maxFrames, static_cast<size_t>(std::floor(static_cast<double>(decL.size()) / ratio)));
            for (size_t i = 0; i < dstFrames; ++i) {
                if (std::abs(ratio - 1.0) < 0.0005 && i < decL.size()) {
                    capL[i] = decL[i]; capR[i] = decR[i];
                } else {
                    double idx = static_cast<double>(i) * ratio;
                    capL[i] = cubicHermite(decL.data(), decL.size(), idx);
                    capR[i] = cubicHermite(decR.data(), decR.size(), idx);
                }
            }
            capturedFrames.store(dstFrames);
            playhead.store(0);
            rebuildDryOverviewLocked();
        }
        regions = std::move(newRegs);
        for (auto& r : regions) {
            if (r.id <= 0) r.id = nextRegionId++;
            else nextRegionId = std::max(nextRegionId, r.id + 1);
        }
        undoStack.clear();
        redoStack.clear();
        selectedRegionId.store(selId);
        renderAllLanesLocked();
        return true;
    }

    // Custom User Preset Persistence (Cross-platform VoxPaint/Presets/*.vxpreset)
    static std::string getUserPresetDir() {
        std::filesystem::path dir;
#ifdef _WIN32
        const char* appData = std::getenv("APPDATA");
        std::filesystem::path base = (appData && appData[0]) ? pathFromUtf8(appData) : std::filesystem::current_path();
        dir = base / "VoxPaint" / "Presets";
#elif defined(__APPLE__)
        const char* home = std::getenv("HOME");
        std::filesystem::path base = (home && home[0]) ? pathFromUtf8(home) : std::filesystem::current_path();
        dir = base / "Library" / "Application Support" / "VoxPaint" / "Presets";
#else
        const char* home = std::getenv("HOME");
        std::filesystem::path base = (home && home[0]) ? pathFromUtf8(home) : std::filesystem::current_path();
        dir = base / ".local" / "share" / "VoxPaint" / "Presets";
#endif
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        return utf8FromPath(dir);
    }

    bool saveUserChainPreset(int activeEff, std::string& outSavedName) const {
        WinLockGuard lock(dataMutex);
        std::filesystem::path dir = pathFromUtf8(getUserPresetDir());
        auto existing = listUserPresets();
        int idx = static_cast<int>(existing.size()) + 1;
        const char* tagNames[kNumEffects] = {
            "Backverb", "StutterVox", "ThrowVox", "DeepVox", "HighVox", "TapeStop", "Doubler",
            "Phone", "Chop", "Rise", "Freeze", "Warp", "Panning", "Prism"
        };
        int tagEff = (!regions.empty()) ? regions.back().effectId : std::clamp(activeEff, 0, kNumEffects - 1);
        char nameBuf[96];
        std::snprintf(nameBuf, sizeof(nameBuf), "User_%02d_%s", idx, tagNames[tagEff]);
        outSavedName = nameBuf;
        std::filesystem::path p = dir / (outSavedName + ".vxpreset");

        double dur = std::max(0.1, static_cast<double>(capturedFrames.load()) / sampleRate);
        struct DiskItem {
            int32_t effectId;
            float normStart;
            float normEnd;
            EffectParams params;
            float fadeInMs;
            float fadeOutMs;
        };
        std::vector<DiskItem> items;
        if (!regions.empty()) {
            for (const auto& r : regions) {
                DiskItem d{};
                d.effectId = r.effectId;
                d.normStart = static_cast<float>(std::clamp(r.startSec / dur, 0.0, 1.0));
                d.normEnd   = static_cast<float>(std::clamp(r.endSec   / dur, 0.0, 1.0));
                d.params    = r.params;
                d.fadeInMs  = r.fadeInMs;
                d.fadeOutMs = r.fadeOutMs;
                items.push_back(d);
            }
        } else {
            int eff = std::clamp(activeEff, 0, kNumEffects - 1);
            DiskItem d{ eff, 0.12f, 0.88f, defaultParams[eff], 24.0f, 32.0f };
            items.push_back(d);
        }

        std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        uint32_t hdr[3] = { 0x56505052u, 1u, static_cast<uint32_t>(items.size()) }; // VPPR
        ofs.write(reinterpret_cast<const char*>(hdr), sizeof(hdr));
        if (!items.empty()) {
            ofs.write(reinterpret_cast<const char*>(items.data()), static_cast<std::streamsize>(items.size() * sizeof(DiskItem)));
        }
        return ofs.good();
    }

    std::vector<std::string> listUserPresets() const {
        std::vector<std::string> out;
        std::error_code ec;
        std::filesystem::path dir = pathFromUtf8(getUserPresetDir());
        for (const auto& ent : std::filesystem::directory_iterator(dir, ec)) {
            if (!ent.is_directory() && ent.path().extension() == ".vxpreset") {
                out.push_back(utf8FromPath(ent.path().stem()));
            }
        }
        std::sort(out.begin(), out.end());
        return out;
    }

    bool loadUserPreset(const std::string& name) {
        std::filesystem::path p = pathFromUtf8(getUserPresetDir()) / (name + ".vxpreset");
        std::ifstream ifs(p, std::ios::binary);
        if (!ifs) return false;
        uint32_t hdr[3]{};
        if (!ifs.read(reinterpret_cast<char*>(hdr), sizeof(hdr)) || hdr[0] != 0x56505052u) return false;
        uint32_t cnt = std::min<uint32_t>(hdr[2], 128);
        struct DiskItem {
            int32_t effectId;
            float normStart;
            float normEnd;
            EffectParams params;
            float fadeInMs;
            float fadeOutMs;
        };
        std::vector<DiskItem> items(cnt);
        if (cnt > 0) {
            if (!ifs.read(reinterpret_cast<char*>(items.data()), static_cast<std::streamsize>(cnt * sizeof(DiskItem)))) return false;
        }

        WinLockGuard lock(dataMutex);
        if (capturedFrames.load() == 0) {
            for (const auto& d : items) {
                int eff = std::clamp<int>(d.effectId, 0, kNumEffects - 1);
                defaultParams[eff] = d.params;
            }
            return true;
        }
        double dur = static_cast<double>(capturedFrames.load()) / sampleRate;
        undoStack.push_back(regions);
        redoStack.clear();
        regions.clear();
        for (const auto& d : items) {
            PaintRegion r;
            r.id = nextRegionId++;
            r.effectId = std::clamp<int>(d.effectId, 0, kNumEffects - 1);
            r.startSec = std::clamp(static_cast<double>(d.normStart) * dur, 0.0, std::max(0.0, dur - 0.06));
            r.endSec   = std::clamp(static_cast<double>(d.normEnd)   * dur, r.startSec + 0.05, dur);
            r.params   = d.params;
            r.fadeInMs = std::clamp(d.fadeInMs, 2.0f, 1500.0f);
            r.fadeOutMs = std::clamp(d.fadeOutMs, 2.0f, 1500.0f);
            regions.push_back(r);
            selectedRegionId.store(r.id);
        }
        renderAllLanesLocked();
        return true;
    }

private:
    mutable WinLock dataMutex;
    WinLock renderMutex;
    double sampleRate = 44100.0;
    size_t maxFrames = 0;
    std::vector<float> capL, capR;
    std::vector<float> dryOverview;
    std::vector<float> laneL[kNumEffects], laneR[kNumEffects];
    std::vector<float> wetOverview[kNumEffects];
    std::vector<float> dryMuteGain;
    std::vector<PaintRegion> regions;
    std::vector<std::vector<PaintRegion>> undoStack, redoStack;
    EffectParams defaultParams[kNumEffects];
    int nextRegionId = 1;
    std::atomic<int> selectedRegionId{-1};
    std::atomic<int> soloEffect{-1};
    std::atomic<size_t> capturedFrames{0};
    std::atomic<size_t> playhead{0};
    std::atomic<double> bpm{140.0};
    std::atomic<bool> syncHostBpm{true};
    std::atomic<bool> loopPlayback{true};
    std::atomic<bool> withSongMode{false};
    std::atomic<bool> followHostTransport{true};
    std::atomic<bool> exportMixMode{false};
    std::atomic<bool> export24Bit{false};
    std::atomic<int>  snapMode{0};
    std::atomic<float> masterWetMix{1.0f};
    std::atomic<float> masterDryGain{1.0f};
    std::atomic<float> masterOutTrimNorm{12.0f / 18.0f};
    std::atomic<bool> bypassAll{false};
    std::atomic<float> liveRmsL{0.0f};
    std::atomic<float> liveRmsR{0.0f};
    std::atomic<float> livePeakL{0.0f};
    std::atomic<float> livePeakR{0.0f};
    std::atomic<int>  clipHoldCount{0};
    std::atomic<float> dryDisplayScale{1.0f};
    std::atomic<int> captureStartBar{1};
    std::atomic<double> lastHostMusic{-1.0};
    std::atomic<bool> lastHostPlaying{false};
    std::atomic<bool> capturing{false};
    std::atomic<bool> playing{false};
    std::atomic<bool> auditioning{false};
    std::atomic<bool> auditionLoop{false};
    std::atomic<uint64_t> presetSalt{0};
    size_t audStart = 0, audEnd = 0;
    int audEffect = -1;

    static float cosineFadeEnv(size_t i, size_t len, size_t edgeIn, size_t edgeOut) {
        float e = 1.0f;
        if (edgeIn > 0 && i < edgeIn) {
            float u = static_cast<float>(i) / static_cast<float>(edgeIn);
            e = std::min(e, 0.5f * (1.0f - static_cast<float>(std::cos(kPi * u))));
        }
        if (edgeOut > 0 && len > edgeOut && i >= len - edgeOut) {
            float u = static_cast<float>(len - i) / static_cast<float>(edgeOut);
            e = std::min(e, 0.5f * (1.0f - static_cast<float>(std::cos(kPi * u))));
        }
        return e;
    }

    static float softLimit(float x) {
        if (x > 0.9f) return 0.9f + 0.1f * std::tanh((x - 0.9f) * 3.0f);
        if (x < -0.9f) return -0.9f + 0.1f * std::tanh((x + 0.9f) * 3.0f);
        return x;
    }

    static void buildPeakOverview(const std::vector<float>& srcL, const std::vector<float>& srcR, size_t total, double sr, std::vector<float>& outOv) {
        outOv.clear();
        if (total == 0 || srcL.empty()) return;
        size_t binFrames = std::max<size_t>(32, static_cast<size_t>(kOverviewBinSec * sr));
        size_t numOv = (total + binFrames - 1) / binFrames;
        outOv.assign(numOv, 0.0f);
        size_t stride = std::max<size_t>(1, binFrames / 16);
        for (size_t b = 0; b < numOv; ++b) {
            size_t s0 = b * binFrames;
            size_t s1 = std::min(total, s0 + binFrames);
            float pk = 0.0f;
            for (size_t s = s0; s < s1; s += stride) {
                float v = std::max(std::abs(srcL[s]), std::abs(srcR[s]));
                if (v > pk) pk = v;
            }
            outOv[b] = std::min(1.0f, pk);
        }
    }

    void rebuildDryOverviewLocked() {
        buildPeakOverview(capL, capR, capturedFrames.load(), sampleRate, dryOverview);
        float maxPk = 0.01f;
        for (float v : dryOverview) if (v > maxPk) maxPk = v;
        dryDisplayScale.store(std::clamp(0.94f / std::max(0.06f, maxPk), 1.0f, 10.0f));
    }

    static float cubicHermite(const float* buf, size_t len, double idx) {
        if (len < 4) return 0.0f;
        int64_t i1 = static_cast<int64_t>(std::floor(idx));
        double t = idx - static_cast<double>(i1);
        auto at = [&](int64_t k) -> float {
            if (k < 0 || k >= static_cast<int64_t>(len)) return 0.0f;
            return buf[k];
        };
        float y0 = at(i1 - 1), y1 = at(i1), y2 = at(i1 + 1), y3 = at(i1 + 2);
        float c0 = y1;
        float c1 = 0.5f * (y2 - y0);
        float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * float(t) + c2) * float(t) + c1) * float(t) + c0;
    }

    // WSOLA (Waveform Similarity Overlap-Add): energy-normalized coarse+fine alignment + optional formant tilt shaping!
    static void wsolaPitchShift(const float* src, size_t total, size_t s0, size_t len, double sr, double pitchRatio,
                                std::vector<float>& dst, double formantBalance = 0.0) {
        dst.assign(len, 0.0f);
        if (len < 64 || total < 64 || pitchRatio <= 0.1) return;

        size_t stretchLen = std::max<size_t>(256, static_cast<size_t>(std::round(static_cast<double>(len) * pitchRatio)));
        size_t win = std::max<size_t>(256, static_cast<size_t>(0.026 * sr));
        win = (win / 4) * 4;
        size_t synHop = win / 4;
        size_t tol = std::max<size_t>(64, static_cast<size_t>(0.010 * sr));
        double anaStep = static_cast<double>(synHop) / pitchRatio;

        std::vector<float> hann(win);
        for (size_t k = 0; k < win; ++k) {
            hann[k] = 0.5f * (1.0f - static_cast<float>(std::cos(2.0 * kPi * k / win)));
        }

        std::vector<float> stretched(stretchLen + win, 0.0f);
        std::vector<float> norm(stretchLen + win, 1e-5f);
        double anaPos = static_cast<double>(s0);
        int64_t bestPrevStart = static_cast<int64_t>(s0);

        for (size_t outPos = 0; outPos < stretchLen; outPos += synHop) {
            int64_t nomStart = static_cast<int64_t>(std::llround(anaPos));
            int64_t chosenStart = nomStart;

            if (outPos > 0) {
                int64_t targetContinue = bestPrevStart + static_cast<int64_t>(synHop);
                size_t cmpLen = std::min<size_t>(win / 2, 256);
                double eA = 1e-7;
                for (size_t j = 0; j < cmpLen; j += 2) {
                    float a = (targetContinue + static_cast<int64_t>(j) < static_cast<int64_t>(total) && targetContinue >= 0)
                                ? src[targetContinue + j] : 0.0f;
                    eA += static_cast<double>(a) * static_cast<double>(a);
                }
                auto scoreCand = [&](int64_t cand, size_t stride) -> double {
                    if (cand < 0 || cand + static_cast<int64_t>(win) >= static_cast<int64_t>(total)) return -1e9;
                    double dot = 0.0, eB = 1e-7;
                    for (size_t j = 0; j < cmpLen; j += stride) {
                        float a = (targetContinue + static_cast<int64_t>(j) < static_cast<int64_t>(total) && targetContinue >= 0)
                                    ? src[targetContinue + j] : 0.0f;
                        float b = src[cand + j];
                        dot += static_cast<double>(a) * static_cast<double>(b);
                        eB  += static_cast<double>(b) * static_cast<double>(b);
                    }
                    return dot / std::sqrt(eA * eB);
                };
                double bestCorr = -1e9;
                int64_t coarseBest = nomStart;
                for (int64_t cand = nomStart - static_cast<int64_t>(tol); cand <= nomStart + static_cast<int64_t>(tol); cand += 4) {
                    double c = scoreCand(cand, 2);
                    if (c > bestCorr) { bestCorr = c; coarseBest = cand; }
                }
                chosenStart = coarseBest;
                for (int64_t cand = coarseBest - 3; cand <= coarseBest + 3; ++cand) {
                    double c = scoreCand(cand, 1);
                    if (c > bestCorr) { bestCorr = c; chosenStart = cand; }
                }
            }

            bestPrevStart = chosenStart;
            for (size_t k = 0; k < win; ++k) {
                int64_t si = chosenStart + static_cast<int64_t>(k);
                if (si >= 0 && si < static_cast<int64_t>(total)) {
                    stretched[outPos + k] += src[si] * hann[k];
                    norm[outPos + k] += hann[k];
                }
            }
            anaPos += anaStep;
        }
        for (size_t i = 0; i < stretchLen; ++i) stretched[i] /= norm[i];

        for (size_t i = 0; i < len; ++i) {
            double idx = static_cast<double>(i) * pitchRatio;
            dst[i] = cubicHermite(stretched.data(), stretchLen, idx);
        }

        // Studio formant balance compensation (keeps deep shift articulate & high octave lush instead of nasal)
        if (formantBalance < -0.05) {
            Biquad pres, mud;
            pres.setPeak(sr, 3400.0, 2.8 * (-formantBalance), 0.9);
            mud.setHighPass(sr, 68.0);
            pres.processBlock(dst);
            mud.processBlock(dst);
        } else if (formantBalance > 0.05) {
            Biquad body, tame;
            body.setPeak(sr, 260.0, 2.2 * formantBalance, 0.8);
            tame.setPeak(sr, 2350.0, -2.0 * formantBalance, 1.15);
            body.processBlock(dst);
            tame.processBlock(dst);
        }
    }

    // Lush Stereo Diffused Hall/Plate Reverb (4-stage Allpass diffuser + 4 damped stereo comb delays)
    static void renderDiffusedReverb(const std::vector<float>& inL, const std::vector<float>& inR,
                                     std::vector<float>& outL, std::vector<float>& outR,
                                     double sr, float rt60Scale, float toneVal, float preDelaySec = 0.0f) {
        size_t len = inL.size();
        outL.assign(len, 0.0f);
        outR.assign(len, 0.0f);
        if (len == 0) return;

        // 2 Allpass diffusion stages (decorrelates transients -> velvety smooth cloud instead of metallic ping)
        auto runAllpass = [&](std::vector<float>& buf, int dSamp, float g) {
            std::vector<float> ap(std::max(8, dSamp), 0.0f);
            size_t p = 0;
            for (size_t i = 0; i < buf.size(); ++i) {
                float xn = buf[i];
                float yd = ap[p];
                float wn = xn + g * yd;
                ap[p] = wn;
                buf[i] = yd - g * wn;
                if (++p >= ap.size()) p = 0;
            }
        };

        std::vector<float> diffL = inL, diffR = inR;
        runAllpass(diffL, static_cast<int>(0.0047 * sr), 0.68f);
        runAllpass(diffL, static_cast<int>(0.0113 * sr), 0.62f);
        runAllpass(diffR, static_cast<int>(0.0053 * sr), 0.68f);
        runAllpass(diffR, static_cast<int>(0.0127 * sr), 0.62f);

        const int combsL[4] = {
            static_cast<int>(0.0297 * sr), static_cast<int>(0.0371 * sr),
            static_cast<int>(0.0411 * sr), static_cast<int>(0.0437 * sr)
        };
        const int combsR[4] = {
            static_cast<int>(0.0313 * sr), static_cast<int>(0.0389 * sr),
            static_cast<int>(0.0427 * sr), static_cast<int>(0.0461 * sr)
        };
        float fb = std::clamp(0.72f + rt60Scale * 0.22f, 0.55f, 0.94f);
        float damp = 0.25f + (1.0f - toneVal) * 0.55f; // damping LPF inside loop!
        size_t pre = static_cast<size_t>(preDelaySec * sr);

        for (int c = 0; c < 4; ++c) {
            std::vector<float> dlL(combsL[c], 0.0f), dlR(combsR[c], 0.0f);
            size_t pL = 0, pR = 0;
            float lpL = 0.0f, lpR = 0.0f;
            for (size_t i = 0; i < len; ++i) {
                float xL = (i >= pre) ? diffL[i - pre] : 0.0f;
                float xR = (i >= pre) ? diffR[i - pre] : 0.0f;
                float yL = dlL[pL];
                float yR = dlR[pR];
                lpL += (1.0f - damp) * (yL - lpL);
                lpR += (1.0f - damp) * (yR - lpR);
                dlL[pL] = xL + lpL * fb;
                dlR[pR] = xR + lpR * fb;
                outL[i] += yL * 0.26f;
                outR[i] += yR * 0.26f;
                if (++pL >= dlL.size()) pL = 0;
                if (++pR >= dlR.size()) pR = 0;
            }
        }
    }

    static void applyTremolo(std::vector<float>& l, std::vector<float>& r, size_t s0, size_t s1, double sr, double bpmVal, int modeIdx) {
        if (modeIdx <= 0) return;
        double cyclesPerBar = kTremoloRates[std::clamp(modeIdx, 0, 12)].beatsOrMult;
        if (cyclesPerBar <= 0.0) return;
        double hz = (bpmVal / 60.0) * (cyclesPerBar / 4.0);
        for (size_t i = s0; i < s1 && i < l.size(); ++i) {
            double t = static_cast<double>(i - s0) / sr;
            float wave = 0.5f + 0.5f * static_cast<float>(std::sin(2.0 * kPi * hz * t));
            float g = 0.14f + 0.86f * wave * wave; // deep rhythmic chop matching video serrated swells
            l[i] *= g;
            r[i] *= g;
        }
    }

    void detectAllWordsLocked(std::vector<std::pair<double, double>>& words, bool splitLongPhrases = true) const {
        words.clear();
        size_t total = capturedFrames.load();
        if (total == 0) return;
        const size_t binFrames = std::max<size_t>(128, static_cast<size_t>(0.025 * sampleRate));
        size_t numBins = (total + binFrames - 1) / binFrames;
        if (numBins == 0) return;

        std::vector<float> env(numBins, 0.0f);
        float maxPk = 0.001f;
        for (size_t b = 0; b < numBins; ++b) {
            size_t s0 = b * binFrames, s1 = std::min(total, s0 + binFrames);
            float pk = 0.0f;
            for (size_t s = s0; s < s1; s += 8) {
                pk = std::max(pk, std::max(std::abs(capL[s]), std::abs(capR[s])));
            }
            env[b] = pk;
            maxPk = std::max(maxPk, pk);
        }
        float thr = std::max(0.014f, maxPk * 0.20f);
        bool inW = false;
        size_t stB = 0;
        int silentGap = 0;
        std::vector<std::pair<double, double>> rawSegs;
        for (size_t b = 0; b < numBins; ++b) {
            if (env[b] >= thr) {
                if (!inW) { inW = true; stB = b; }
                silentGap = 0;
            } else if (inW) {
                if (++silentGap >= 3) { // ~75ms quiet breath gap closes phrase
                    double s0 = static_cast<double>(stB * binFrames) / sampleRate;
                    double s1 = static_cast<double>((b - silentGap + 1) * binFrames) / sampleRate;
                    if (s1 - s0 >= 0.16) rawSegs.emplace_back(s0, s1);
                    inW = false;
                }
            }
        }
        if (inW) {
            double s0 = static_cast<double>(stB * binFrames) / sampleRate;
            double s1 = static_cast<double>(total) / sampleRate;
            if (s1 - s0 >= 0.16) rawSegs.emplace_back(s0, s1);
        }

        if (!splitLongPhrases) {
            words = std::move(rawSegs);
            return;
        }

        // Sub-segment continuous sung phrases adaptively based on total song length & BPM breath valleys
        double totalDur = static_cast<double>(total) / std::max(1.0, sampleRate);
        double curBpm = std::max(40.0, bpm.load());
        double beatSec = 60.0 / curBpm;
        double targetSeg = std::clamp(beatSec * 4.0, 1.35, 2.10);
        if (totalDur > 40.0) {
            targetSeg = std::clamp(std::max(beatSec * 12.0, totalDur / 13.0), 4.2, 7.5);
        } else if (totalDur > 15.0) {
            targetSeg = std::clamp(std::max(beatSec * 8.0, totalDur / 11.0), 2.4, 4.0);
        }
        double splitThr = targetSeg * 1.30;
        double binSec = static_cast<double>(binFrames) / sampleRate;
        for (const auto& seg : rawSegs) {
            double len = seg.second - seg.first;
            if (len <= splitThr) {
                words.push_back(seg);
                continue;
            }
            double cur = seg.first;
            double winSpan = std::clamp(targetSeg * 0.25, 0.35, 1.25);
            double minHalf = std::clamp(targetSeg * 0.35, 0.42, 1.40);
            while (seg.second - cur > splitThr) {
                double ideal = cur + targetSeg;
                double winA = std::max(cur + minHalf, ideal - winSpan);
                double winB = std::min(seg.second - minHalf, ideal + winSpan);
                if (winB <= winA) break;
                size_t bA = std::min(numBins - 1, static_cast<size_t>(winA / binSec));
                size_t bB = std::min(numBins - 1, static_cast<size_t>(winB / binSec));
                size_t bestB = std::clamp(static_cast<size_t>(ideal / binSec), bA, bB);
                float minE = 1e9f;
                for (size_t b = bA; b <= bB; ++b) {
                    if (env[b] < minE) { minE = env[b]; bestB = b; }
                }
                double splitT = static_cast<double>(bestB) * binSec;
                if (splitT - cur >= minHalf && seg.second - splitT >= minHalf) {
                    words.emplace_back(cur, splitT);
                    cur = splitT;
                } else {
                    break;
                }
            }
            if (seg.second - cur >= 0.22) words.emplace_back(cur, seg.second);
        }
    }

    static EffectParams makeRandomizedEffectParams(int eff, uint64_t& rngState) {
        auto nextU = [&]() -> uint64_t {
            rngState += 0x9E3779B97F4A7C15ULL;
            uint64_t z = rngState;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        };
        auto rf = [&](float lo, float hi) -> float {
            double u = static_cast<double>(nextU() & 0xFFFFFFu) / static_cast<double>(0x1000000u);
            return lo + static_cast<float>(u) * (hi - lo);
        };
        EffectParams p = makeDefaultParams(eff);
        p.knob1 = std::clamp(p.knob1 * rf(0.80f, 1.18f), 0.24f, 0.84f);
        p.knob2 = std::clamp(p.knob2 * rf(0.80f, 1.18f), 0.24f, 0.84f);
        p.knob3 = std::clamp(p.knob3 * rf(0.78f, 1.20f), 0.22f, 0.84f);
        p.knob4 = std::clamp(p.knob4 * rf(0.80f, 1.18f), 0.20f, 0.80f);
        p.level = rf(0.48f, 0.74f);
        if (eff == kBackverb)   { p.dropA = static_cast<int>(nextU() % 4); p.dropB = ((nextU() % 3) == 0) ? static_cast<int>(4 + (nextU() % 6)) : 0; }
        if (eff == kStutterVox) { p.dropA = static_cast<int>(1 + (nextU() % 4)); p.dropB = static_cast<int>(1 + (nextU() % 5)); }
        if (eff == kThrowVox)   { p.dropA = static_cast<int>(1 + (nextU() % 5)); }
        if (eff == kTapeStop)   { p.dropA = static_cast<int>(nextU() % 3); }
        if (eff == kChop)       { p.dropA = static_cast<int>(nextU() % 4); p.dropB = static_cast<int>(1 + (nextU() % 4)); }
        if (eff == kRise)       { p.dropA = static_cast<int>(nextU() % 3); }
        if (eff == kWarp)       { p.dropA = static_cast<int>(nextU() % 3); }
        if (eff == kPanning)    { p.dropA = static_cast<int>(nextU() % 4); p.dropB = static_cast<int>(1 + (nextU() % 4)); }
        if (eff == kPrism)      { p.dropA = static_cast<int>(nextU() % 4); }
        return p;
    }

    void arrangeVocalPresetLocked(const int* midPool, int midCount, int introEff, int outroEff,
                                  bool randomizeParams, uint64_t rngState) {
        size_t total = capturedFrames.load();
        if (total == 0 || midCount <= 0) return;

        double totalDur = static_cast<double>(total) / std::max(1.0, sampleRate);
        std::vector<std::pair<double, double>> words;
        detectAllWordsLocked(words, true);
        if (words.empty()) {
            double segLen = (totalDur > 25.0) ? 5.0 : 1.7;
            int chunks = std::clamp(static_cast<int>(std::round(totalDur / segLen)), 5, 11);
            double step = totalDur / chunks;
            for (int k = 0; k < chunks; ++k) words.emplace_back(k * step + 0.05, (k + 1) * step - 0.05);
        }

        // Measure per-phrase RMS & surrounding breath gaps for musical mix decisions
        size_t N = words.size();
        struct PhraseInfo { double leadGap; double trailGap; float rms; };
        std::vector<PhraseInfo> info(N);
        float maxRms = 1e-4f;
        for (size_t i = 0; i < N; ++i) {
            info[i].leadGap  = (i == 0) ? 1.0 : std::max(0.0, words[i].first - words[i - 1].second);
            info[i].trailGap = (i + 1 == N) ? 1.0 : std::max(0.0, words[i + 1].first - words[i].second);
            size_t s0 = std::min(total, static_cast<size_t>(std::max(0.0, words[i].first) * sampleRate));
            size_t s1 = std::min(total, static_cast<size_t>(std::max(words[i].first, words[i].second) * sampleRate));
            double sumSq = 0.0;
            size_t cnt = 0;
            for (size_t s = s0; s < s1; s += 16) {
                float v = 0.5f * (capL[s] + capR[s]);
                sumSq += v * v;
                ++cnt;
            }
            float r = (cnt > 0) ? std::sqrt(static_cast<float>(sumSq / cnt)) : 0.0f;
            info[i].rms = r;
            maxRms = std::max(maxRms, r);
        }
        for (auto& pi : info) pi.rms /= maxRms;

        auto nextU = [&]() -> uint64_t {
            rngState += 0x9E3779B97F4A7C15ULL;
            uint64_t z = rngState;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        };
        auto buildPrm = [&](int eff) -> EffectParams {
            if (randomizeParams) return makeRandomizedEffectParams(eff, rngState);
            EffectParams p = makeDefaultParams(eff);
            p.level = std::clamp(p.level * 0.86f, 0.44f, 0.74f);
            return p;
        };

        undoStack.push_back(regions);
        redoStack.clear();
        regions.clear();

        // Single-lane non-overlapping scheduler: clean breathing room, zero cluttered 3-4 row piles
        double lastPlacedEnd = -1.0;
        double minInterGap = (totalDur > 26.0) ? std::clamp(totalDur / 20.0, 1.4, 4.2) : 0.34;
        int maxRegs = (totalDur > 26.0) ? 12 : 7;

        auto pushClean = [&](int eff, double a, double b, float fin = 28.0f, float fout = 40.0f) -> bool {
            if (static_cast<int>(regions.size()) >= maxRegs) return false;
            double sa = std::max(a, (lastPlacedEnd >= 0.0) ? lastPlacedEnd + 0.08 : 0.0);
            if (b - sa < 0.22) return false;
            PaintRegion r;
            r.id = nextRegionId++;
            r.effectId = std::clamp(eff, 0, kNumEffects - 1);
            r.startSec = sa;
            r.endSec = b;
            r.params = buildPrm(eff);
            r.fadeInMs = fin;
            r.fadeOutMs = fout;
            regions.push_back(r);
            selectedRegionId.store(r.id);
            lastPlacedEnd = b;
            return true;
        };

        auto isStartRole = [](int e) {
            return e == kBackverb || e == kRise || e == kStutterVox;
        };
        auto isEndRole = [](int e) {
            return e == kThrowVox || e == kFreeze || e == kTapeStop;
        };
        auto placeMusicalSpot = [&](int eff, double a, double b, const PhraseInfo& pi) -> bool {
            double len = b - a;
            if (len < 0.26) return false;
            if (isStartRole(eff)) {
                double span = std::clamp(len * 0.42, 0.36, 1.25);
                return pushClean(eff, a, a + span, 22.0f, 48.0f);
            }
            if (isEndRole(eff)) {
                double span = std::clamp(len * 0.44, 0.38, 1.45);
                return pushClean(eff, b - span, b, 34.0f, 42.0f);
            }
            // Body color (Panning/Doubler/HighVox/Prism/Phone/DeepVox/Chop/Warp): focused clean highlight inside phrase
            double maxBody = (totalDur > 26.0) ? 2.40 : 1.10;
            double targetLen = std::clamp(len * 0.56, 0.38, maxBody);
            double offset = (pi.leadGap >= 0.14) ? (len - targetLen) * 0.25 : (len - targetLen) * 0.50;
            double sa = a + std::max(0.0, offset);
            return pushClean(eff, sa, sa + targetLen, 36.0f, 48.0f);
        };

        // 1) Intro phrase opener (clean focused entrance, leaves rest of phrase dry)
        {
            double a = words[0].first, b = words[0].second;
            double span = std::clamp((b - a) * 0.44, 0.38, (totalDur > 26.0) ? 1.45 : 0.85);
            pushClean(introEff, a, a + span, 22.0f, 48.0f);
        }

        // 2) Middle musical highlights: pick spaced slots with natural breath gaps & energy contrast
        if (N > 2) {
            size_t availMid = N - 2;
            int wantMids = (totalDur > 26.0)
                ? std::clamp(static_cast<int>(availMid / 2) + 1, 4, maxRegs - 2)
                : std::clamp(static_cast<int>(availMid), 3, 4);
            double lastChosenEnd = lastPlacedEnd;
            int placedMids = 0;
            int poolCursor = 0;

            for (size_t i = 1; i + 1 < N && placedMids < wantMids; ++i) {
                double a = words[i].first, b = words[i].second;
                if (b - a < 0.24) continue;
                if (totalDur > 18.0 && b > words[N - 1].first - 0.18 && N >= 6) continue;

                // Ensure generous dry vocal gap between consecutive effects on medium/long songs
                double minWait = (totalDur <= 16.0)
                    ? ((placedMids >= 2 && availMid >= 4) ? 0.42 : 0.20)
                    : minInterGap;
                if (a - lastChosenEnd < minWait && !(info[i].trailGap >= 0.22 && (a - lastChosenEnd) >= 0.55)) {
                    continue;
                }

                // Choose effect musically according to boundary role
                int eff = midPool[poolCursor % midCount];
                ++poolCursor;
                if (info[i].trailGap >= 0.18 && (i % 2 == 0)) {
                    for (int k = 0; k < midCount; ++k) {
                        int cand = midPool[(poolCursor + k) % midCount];
                        if (isEndRole(cand)) { eff = cand; break; }
                    }
                    if (!isEndRole(eff)) eff = kThrowVox;
                } else if (info[i].leadGap >= 0.18) {
                    for (int k = 0; k < midCount; ++k) {
                        int cand = midPool[(poolCursor + k) % midCount];
                        if (isStartRole(cand)) { eff = cand; break; }
                    }
                } else if (isStartRole(eff) || isEndRole(eff)) {
                    int cand = midPool[(poolCursor + 1) % midCount];
                    if (!isStartRole(cand) && !isEndRole(cand)) eff = cand;
                }

                if (placeMusicalSpot(eff, a, b, info[i])) {
                    lastChosenEnd = regions.back().endSec;
                    ++placedMids;
                }
            }

            // Safety floor on short hooks: keep well-spaced non-overlapping flow (>= 4 before outro)
            if (static_cast<int>(regions.size()) < 4 && availMid >= 2) {
                for (size_t i = 1; i + 1 < N && static_cast<int>(regions.size()) < 4; ++i) {
                    double a = words[i].first, b = words[i].second;
                    if (a >= lastPlacedEnd + 0.14) {
                        int eff = midPool[(i + static_cast<size_t>(nextU() % midCount)) % midCount];
                        if (placeMusicalSpot(eff, a, b, info[i])) {
                            lastChosenEnd = regions.back().endSec;
                        }
                    }
                }
            }
        }

        // 3) Outro finale phrase (clean ending color + breath tail without overlap)
        if (N >= 2) {
            double a = words[N - 1].first, b = words[N - 1].second;
            double len = b - a;
            if (totalDur <= 16.0 && len >= 0.90 && static_cast<int>(regions.size()) + 2 <= maxRegs) {
                double midSplit = a + len * 0.48;
                int preEff = midPool[(midCount > 1) ? 1 : 0];
                pushClean(preEff, a + 0.06, midSplit - 0.05, 30.0f, 36.0f);
                pushClean(outroEff, midSplit + 0.05, b, 30.0f, 45.0f);
            } else {
                double span = std::clamp(len * 0.50, 0.42, (totalDur > 26.0) ? 1.85 : 1.05);
                pushClean(outroEff, b - span, b, 32.0f, 48.0f);
            }
        }
    }

    void applyRandomSongPresetLocked() {
        uint64_t salt = presetSalt.fetch_add(1) + 1;
        uint64_t rng = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) ^ (salt * 0x9E3779B97F4A7C15ULL);
        auto nextU = [&]() -> uint64_t {
            rng += 0x9E3779B97F4A7C15ULL;
            uint64_t z = rng;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        };

        // 8 distinct clean vocal production palettes (no muddy overlaps, cohesive timbres)
        static const int stylePools[8][6] = {
            { kDoubler,   kPanning,    kHighVox,    kThrowVox,   kPrism,    kBackverb }, // Studio Pop Air
            { kStutterVox, kDeepVox,   kPanning,    kThrowVox,   kChop,     kTapeStop }, // Clean Trap Bounce
            { kPhone,     kDoubler,    kPanning,    kThrowVox,   kHighVox,  kFreeze   }, // Radio Verse -> Wide Chorus
            { kHighVox,   kPrism,      kFreeze,     kPanning,    kThrowVox, kDoubler  }, // Angelic Choir Lift
            { kChop,      kPanning,    kWarp,       kPrism,      kFreeze,   kStutterVox},// Modern Electronic Spark
            { kFreeze,    kBackverb,   kPanning,    kPrism,      kThrowVox, kDoubler  }, // Dreamy Cloud Horizon
            { kDeepVox,   kPhone,      kDoubler,    kTapeStop,   kThrowVox, kPanning  }, // Moody Dark Slate
            { kPanning,   kHighVox,    kPrism,      kDoubler,    kThrowVox, kFreeze   }  // Clean Color Balance
        };
        static const int introChoices[4] = { kBackverb, kRise, kPhone, kStutterVox };
        static const int outroChoices[4] = { kThrowVox, kFreeze, kTapeStop, kBackverb };

        int styleIdx = static_cast<int>((salt + nextU()) % 8);
        int shuffled[6];
        for (int k = 0; k < 6; ++k) shuffled[k] = stylePools[styleIdx][k];
        for (int k = 5; k > 0; --k) {
            int j = static_cast<int>(nextU() % static_cast<uint64_t>(k + 1));
            std::swap(shuffled[k], shuffled[j]);
        }
        int introEff = introChoices[nextU() % 4];
        int outroEff = outroChoices[nextU() % 4];
        arrangeVocalPresetLocked(shuffled, 6, introEff, outroEff, true, rng);
    }

    void applySongPresetLocked(int presetIdx) {
        if (presetIdx == 0) {
            applyRandomSongPresetLocked();
            return;
        }
        struct StylePattern { int introEff; int midSeq[4]; int outroEff; };
        static const StylePattern kPatterns[11] = {
            /* 1 Studio Intro + End Throw  */ { kBackverb,   { kDoubler,   kPanning,    kHighVox,  kThrowVox   }, kThrowVox },
            /* 2 Radio Start -> Wide Drop  */ { kPhone,      { kDoubler,   kRise,       kPanning,  kThrowVox   }, kFreeze   },
            /* 3 Stereo Pan & Throw Hook   */ { kBackverb,   { kPanning,   kThrowVox,   kHighVox,  kPanning    }, kThrowVox },
            /* 4 Angel Prism Choir Stack   */ { kBackverb,   { kHighVox,   kPrism,      kDoubler,  kFreeze     }, kFreeze   },
            /* 5 Trap Stutter & End Brake  */ { kStutterVox, { kDeepVox,   kChop,       kPanning,  kDeepVox    }, kTapeStop },
            /* 6 Whisper Phone & Icy End   */ { kPhone,      { kPanning,   kDoubler,    kPrism,    kFreeze     }, kThrowVox },
            /* 7 Cyber Warp & Chop Flow    */ { kChop,       { kWarp,      kPanning,    kChop,     kPrism      }, kFreeze   },
            /* 8 Dream Pop Backverb Swells */ { kBackverb,   { kHighVox,   kFreeze,     kDoubler,  kBackverb   }, kFreeze   },
            /* 9 Club Chop & Octaves Bounce*/ { kChop,       { kHighVox,   kPanning,    kDeepVox,  kThrowVox   }, kTapeStop },
            /*10 Lo-Fi Nostalgia & Brake   */ { kPhone,      { kDoubler,   kPhone,      kBackverb, kTapeStop   }, kThrowVox },
            /*11 Rich Choir & Motion       */ { kBackverb,   { kPrism,     kPanning,    kHighVox,  kDoubler    }, kThrowVox }
        };
        const StylePattern& pat = kPatterns[std::clamp(presetIdx - 1, 0, 10)];
        arrangeVocalPresetLocked(pat.midSeq, 4, pat.introEff, pat.outroEff, false, static_cast<uint64_t>(presetIdx) * 1337ULL);
    }

    void renderAllLanesLocked() {
        WinLockGuard rlock(renderMutex);
        size_t total = capturedFrames.load();
        for (int e = 0; e < kNumEffects; ++e) {
            laneL[e].assign(total, 0.0f);
            laneR[e].assign(total, 0.0f);
            wetOverview[e].clear();
        }
        dryMuteGain.assign(total, 1.0f);
        if (total == 0) return;

        auto findVocalTransient = [&](size_t a, size_t b) -> size_t {
            float mx = 0.001f;
            for (size_t i = a; i < b; i += 8) {
                float v = std::max(std::abs(capL[i]), std::abs(capR[i]));
                if (v > mx) mx = v;
            }
            float thr = std::max(0.012f, mx * 0.22f);
            for (size_t i = a; i < b; ++i) {
                if (std::max(std::abs(capL[i]), std::abs(capR[i])) >= thr) return i;
            }
            return a;
        };

        auto findLoudVocalCore = [&](size_t a, size_t b, size_t winLen) -> size_t {
            if (b <= a + winLen + 16) return findVocalTransient(a, b);
            size_t step = std::max<size_t>(32, winLen / 8);
            double bestE = -1.0;
            size_t bestPos = findVocalTransient(a, b);
            for (size_t p = a; p + winLen <= b; p += step) {
                double eSum = 0.0;
                for (size_t k = 0; k < winLen; k += 8) {
                    float m = 0.5f * (capL[p + k] + capR[p + k]);
                    eSum += m * m;
                }
                if (eSum > bestE) { bestE = eSum; bestPos = p; }
            }
            // Prefer earliest strong syllable that still carries >= 55% of max RMS energy so Stutter grabs the leading consonant+vowel cleanly!
            double threshold = bestE * 0.45;
            for (size_t p = a; p + winLen <= b; p += step) {
                double eSum = 0.0;
                for (size_t k = 0; k < winLen; k += 8) {
                    float m = 0.5f * (capL[p + k] + capR[p + k]);
                    eSum += m * m;
                }
                if (eSum >= threshold) return p;
            }
            return bestPos;
        };

        double curBpm = bpm.load();
        for (const auto& reg : regions) {
            size_t s0 = static_cast<size_t>(std::max(0.0, reg.startSec) * sampleRate);
            size_t s1 = static_cast<size_t>(std::min(static_cast<double>(total) / sampleRate, reg.endSec) * sampleRate);
            if (s0 >= total || s1 > total || s1 <= s0 + 16) continue;
            size_t len = s1 - s0;
            size_t activeS0 = findVocalTransient(s0, s1);
            size_t edgeIn  = std::min<size_t>(len / 2, std::max<size_t>(16, static_cast<size_t>(std::clamp(reg.fadeInMs,  2.0f, 1500.0f) * 0.001f * sampleRate)));
            size_t edgeOut = std::min<size_t>(len / 2, std::max<size_t>(16, static_cast<size_t>(std::clamp(reg.fadeOutMs, 2.0f, 1500.0f) * 0.001f * sampleRate)));

            switch (reg.effectId) {
                case kBackverb: {
                    // Authentic Reverse Reverb Swell crescendoing INTO the vocal attack (`activeS0`)!
                    double barMult = kBackverbLens[std::clamp(reg.params.dropA, 0, 3)].beatsOrMult;
                    double swellSec = std::clamp((60.0 / curBpm) * 4.0 * barMult, 0.25, 4.5);
                    size_t swellFrames = static_cast<size_t>(sampleRate * swellSec);
                    size_t srcLen = (s1 > activeS0 + 32) ? (s1 - activeS0) : len;
                    size_t srcAnchor = (s1 > activeS0 + 32) ? activeS0 : s0;
                    size_t revInLen = std::min<size_t>(srcLen, static_cast<size_t>(1.0 * sampleRate));
                    size_t edge = std::min<size_t>(revInLen / 4, static_cast<size_t>(0.025 * sampleRate));
                    size_t bufLen = revInLen + swellFrames;
                    std::vector<float> tmpL(bufLen, 0.0f), tmpR(bufLen, 0.0f);
                    float wordPeak = 0.01f;
                    for (size_t i = 0; i < revInLen; ++i) {
                        float w = 1.0f;
                        if (i < edge) w = static_cast<float>(i) / edge;
                        else if (i > revInLen - edge) w = static_cast<float>(revInLen - i) / edge;
                        size_t src = srcAnchor + (revInLen - 1 - i);
                        tmpL[i] = capL[src] * w;
                        tmpR[i] = capR[src] * w;
                        wordPeak = std::max(wordPeak, std::max(std::abs(capL[src]), std::abs(capR[src])));
                    }
                    // Pre-HPF 220Hz removes low muddy chest boom from the reversed tail before reverb diffusion
                    Biquad preHpL, preHpR;
                    preHpL.setHighPass(sampleRate, 220.0); preHpR.setHighPass(sampleRate, 220.0);
                    preHpL.processBlock(tmpL); preHpR.processBlock(tmpR);

                    std::vector<float> wetL, wetR;
                    renderDiffusedReverb(tmpL, tmpR, wetL, wetR, sampleRate, 0.48f + reg.params.knob1 * 0.52f, reg.params.knob2);
                    Biquad lpL, lpR;
                    double fc = 1100.0 + reg.params.knob2 * reg.params.knob2 * 9800.0;
                    lpL.setLowPass(sampleRate, fc); lpR.setLowPass(sampleRate, fc);
                    lpL.processBlock(wetL); lpR.processBlock(wetR);

                    size_t overlap = std::min<size_t>(len / 4, static_cast<size_t>(0.055 * sampleRate));
                    size_t anchorOut = std::min(total, srcAnchor + overlap);
                    size_t startOut = (anchorOut > swellFrames) ? (anchorOut - swellFrames) : 0;
                    size_t tailBase = std::min(wetL.size() - 1, revInLen / 3);
                    size_t maxAvail = (wetL.size() > tailBase + 1) ? (wetL.size() - 1 - tailBase) : 1;
                    size_t writeSpan = std::min(anchorOut - startOut, maxAvail);
                    if (writeSpan < 32) break;
                    float wetPeak = 0.001f;
                    for (size_t i = 0; i < writeSpan; ++i) {
                        wetPeak = std::max(wetPeak, std::max(std::abs(wetL[tailBase + i]), std::abs(wetR[tailBase + i])));
                    }
                    float normGain = std::min(12.0f, (wordPeak * 1.15f) / wetPeak);

                    for (size_t i = 0; i < writeSpan; ++i) {
                        size_t dst = startOut + i;
                        size_t srcRev = tailBase + (writeSpan - 1 - i);
                        double u = static_cast<double>(i) / static_cast<double>(writeSpan);
                        float smoothIn = (u < 0.15) ? static_cast<float>(u / 0.15) : 1.0f;
                        float env = static_cast<float>(std::pow(u, 1.85)) * smoothIn;
                        if (dst > srcAnchor && overlap > 0) {
                            float tailFade = static_cast<float>(anchorOut - dst) / static_cast<float>(overlap);
                            env *= std::clamp(tailFade, 0.0f, 1.0f);
                        }
                        laneL[kBackverb][dst] += wetL[srcRev] * normGain * reg.params.level * env;
                        laneR[kBackverb][dst] += wetR[srcRev] * normGain * reg.params.level * env;
                    }
                    applyTremolo(laneL[kBackverb], laneR[kBackverb], startOut, anchorOut, sampleRate, curBpm, reg.params.dropB);
                    break;
                }

                case kStutterVox: {
                    // Beat-locked Pre-Word Stutter Repeats (| | | I): repeats the opening syllable UP INTO the word onset without erasing the dry word!
                    int reps = static_cast<int>(kStutterRepeats[std::clamp(reg.params.dropA, 0, 4)].beatsOrMult);
                    double div = kStutterRates[std::clamp(reg.params.dropB, 0, 5)].beatsOrMult;
                    size_t slice = std::max<size_t>(512, static_cast<size_t>((60.0 / curBpm / div) * sampleRate));
                    size_t wordOnset = (s1 > activeS0 + 32) ? activeS0 : s0;
                    size_t prePad = static_cast<size_t>(0.008 * sampleRate);
                    size_t grainSrc = (wordOnset > prePad) ? (wordOnset - prePad) : wordOnset;
                    size_t stutterSpan = slice * static_cast<size_t>(reps);

                    bool preMode = (wordOnset >= slice);
                    size_t startOut = 0, outLen = 0;
                    if (preMode) {
                        // Place Repeats strictly BEFORE the word attack (`wordOnset`), ramping UP into the word!
                        startOut = (wordOnset > stutterSpan) ? (wordOnset - stutterSpan) : 0;
                        outLen = wordOnset - startOut;
                    } else {
                        // Word sits right at sample 0.00s with zero room before it -> stutter forward gracefully
                        startOut = wordOnset;
                        size_t avail = std::min(total - startOut, stutterSpan);
                        outLen = avail;
                        size_t xfMute = std::min<size_t>(outLen / 10, static_cast<size_t>(0.015 * sampleRate));
                        for (size_t i = 0; i < outLen; ++i) {
                            float envOut = (i < xfMute) ? float(i) / xfMute : ((i > outLen - xfMute) ? float(outLen - i) / xfMute : 1.0f);
                            dryMuteGain[startOut + i] = std::min(dryMuteGain[startOut + i], 1.0f - envOut);
                        }
                    }
                    if (outLen < 64) break;

                    size_t revTail = std::min<size_t>(total - startOut, outLen + static_cast<size_t>(0.85 * sampleRate));
                    std::vector<float> drySlicesL(revTail, 0.0f), drySlicesR(revTail, 0.0f);
                    size_t xf = std::min<size_t>(slice / 7, static_cast<size_t>(0.009 * sampleRate));
                    float fadeInAmt = reg.params.knob1;
                    float panWidth = std::clamp(reg.params.knob2, 0.0f, 1.0f);
                    // Align slices cleanly backward from wordOnset so the last repeat finishes strictly on the downbeat of the word!
                    size_t padLead = (outLen < stutterSpan && preMode) ? (stutterSpan - outLen) : 0;
                    for (size_t i = 0; i < outLen; ++i) {
                        size_t virtualPos = padLead + i;
                        size_t sliceIdx = virtualPos / slice;
                        size_t posInSlice = virtualPos % slice;
                        float win = 1.0f;
                        if (posInSlice < xf) win = 0.5f * (1.0f - static_cast<float>(std::cos(kPi * posInSlice / xf)));
                        else if (posInSlice > slice - xf) win = 0.5f * (1.0f - static_cast<float>(std::cos(kPi * (slice - posInSlice) / xf)));

                        // Ascending crescendo ramp (softest slice 0 -> full energy final slice leading into main vocal!)
                        double u = static_cast<double>(i) / static_cast<double>(std::max<size_t>(1, outLen - 1));
                        float ramp = (1.0f - fadeInAmt * 0.80f) + fadeInAmt * 0.80f * static_cast<float>(std::pow(u, 1.15));
                        float pan = (sliceIdx % 2 == 0) ? -panWidth * 0.85f : panWidth * 0.85f;
                        float gL = std::sqrt(0.5f * std::clamp(1.0f - pan, 0.0f, 2.0f));
                        float gR = std::sqrt(0.5f * std::clamp(1.0f + pan, 0.0f, 2.0f));

                        size_t src = std::min(total - 1, grainSrc + posInSlice);
                        drySlicesL[i] = capL[src] * win * ramp * gL * 1.18f;
                        drySlicesR[i] = capR[src] * win * ramp * gR * 1.18f;
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(drySlicesL, drySlicesR, revL, revR, sampleRate, 0.45f, 0.75f);
                    float revAmt = reg.params.knob3 * 0.65f;
                    for (size_t i = 0; i < revTail; ++i) {
                        laneL[kStutterVox][startOut + i] += (drySlicesL[i] + revL[i] * revAmt) * reg.params.level;
                        laneR[kStutterVox][startOut + i] += (drySlicesR[i] + revR[i] * revAmt) * reg.params.level;
                    }
                    break;
                }

                case kThrowVox: {
                    // Ping-Pong Stereo Delay Throws (with progressive tone darkening per repeat, DrawSwell style!)
                    double mult = kThrowTimes[std::clamp(reg.params.dropA, 0, 6)].beatsOrMult;
                    size_t dlySamples = std::max<size_t>(1024, static_cast<size_t>((60.0 / curBpm) * mult * sampleRate));
                    float fb = 0.28f + reg.params.knob1 * 0.58f;
                    float delayMix = 0.40f + reg.params.knob3 * 0.60f;
                    size_t maxEchoEnd = std::min(total, s1 + dlySamples * 6);
                    size_t bufLen = maxEchoEnd - s0;
                    if (bufLen <= len) break;

                    std::vector<float> srcL(len), srcR(len);
                    size_t edge = std::min<size_t>(len / 8, static_cast<size_t>(0.020 * sampleRate));
                    for (size_t i = 0; i < len; ++i) {
                        float w = (i < edge) ? float(i) / edge : ((i > len - edge) ? float(len - i) / edge : 1.0f);
                        srcL[i] = capL[s0 + i] * w;
                        srcR[i] = capR[s0 + i] * w;
                    }

                    std::vector<float> dlyBufL(bufLen, 0.0f), dlyBufR(bufLen, 0.0f);
                    float tapGain = fb * delayMix;
                    for (int tap = 1; tap <= 6; ++tap) {
                        size_t offset = static_cast<size_t>(tap) * dlySamples;
                        if (offset >= bufLen) break;
                        bool flip = (tap % 2 == 1);
                        float gL = flip ? 0.92f : 0.36f;
                        float gR = flip ? 0.36f : 0.92f;
                        for (size_t i = 0; i < len && (offset + i) < bufLen; ++i) {
                            dlyBufL[offset + i] += srcL[i] * tapGain * gL;
                            dlyBufR[offset + i] += srcR[i] * tapGain * gR;
                        }
                        tapGain *= fb;
                        if (tapGain < 0.015f) break;
                    }

                    Biquad hpL, hpR, lpL, lpR;
                    double lpfHz = 950.0 + reg.params.knob2 * reg.params.knob2 * 9800.0;
                    hpL.setHighPass(sampleRate, 220.0); hpR.setHighPass(sampleRate, 220.0);
                    lpL.setLowPass(sampleRate, lpfHz); lpR.setLowPass(sampleRate, lpfHz);
                    hpL.processBlock(dlyBufL); hpR.processBlock(dlyBufR);
                    lpL.processBlock(dlyBufL); lpR.processBlock(dlyBufR);

                    std::vector<float> revL, revR;
                    renderDiffusedReverb(dlyBufL, dlyBufR, revL, revR, sampleRate, 0.56f, reg.params.knob2);
                    float revAmt = reg.params.knob4 * 0.72f;
                    float wetGain = reg.params.level * 1.65f;
                    for (size_t i = 0; i < bufLen; ++i) {
                        laneL[kThrowVox][s0 + i] += (dlyBufL[i] + revL[i] * revAmt) * wetGain;
                        laneR[kThrowVox][s0 + i] += (dlyBufR[i] + revR[i] * revAmt) * wetGain;
                    }
                    break;
                }

                case kDeepVox: {
                    // DrawSwell Demon-inspired Pitch-Down (-4..-12st) + Formant Chest Tilt + Asymmetric Tube Grit + Dark Space
                    double semitones = -4.0 - reg.params.knob1 * 8.0;
                    double ratio = std::pow(2.0, semitones / 12.0);
                    std::vector<float> monoIn(total);
                    for (size_t i = 0; i < total; ++i) monoIn[i] = 0.5f * (capL[i] + capR[i]);

                    std::vector<float> pitchMono;
                    wsolaPitchShift(monoIn.data(), total, s0, len, sampleRate, ratio, pitchMono, -0.85);

                    Biquad throat, tilt, lp;
                    throat.setPeak(sampleRate, 185.0, reg.params.knob2 * 6.0, 1.0);
                    tilt.setPeak(sampleRate, 2600.0, -reg.params.knob2 * 4.5, 0.85);
                    lp.setLowPass(sampleRate, 5600.0 - reg.params.knob2 * 2400.0);
                    throat.processBlock(pitchMono);
                    tilt.processBlock(pitchMono);
                    lp.processBlock(pitchMono);

                    float drive = 1.0f + reg.params.knob3 * 3.0f;
                    float invTanh = 1.0f / std::tanh(drive);
                    for (float& x : pitchMono) {
                        float asym = x + 0.08f * reg.params.knob3 * x * x;
                        x = std::tanh(asym * drive) * invTanh * 1.18f;
                    }

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(1.0 * sampleRate));
                    std::vector<float> dryPaddedL(tailPad, 0.0f), dryPaddedR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        dryPaddedL[i] = pitchMono[i] * env;
                        dryPaddedR[i] = pitchMono[i] * env;
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(dryPaddedL, dryPaddedR, revL, revR, sampleRate, 0.48f, 0.36f);
                    float spAmt = reg.params.knob4 * 0.58f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        laneL[kDeepVox][s0 + i] += (dryPaddedL[i] + revL[i] * spAmt) * reg.params.level;
                        laneR[kDeepVox][s0 + i] += (dryPaddedR[i] + revR[i] * spAmt) * reg.params.level;
                    }
                    break;
                }

                case kHighVox: {
                    // DrawSwell Angel-inspired Wide Stereo Octave (+7..+12st) + Shimmer HF Exciter + Air Shelf + Lush Shimmer Verb
                    double baseSemitones = 7.0 + reg.params.knob1 * 5.0;
                    double baseRatio = std::pow(2.0, baseSemitones / 12.0);
                    double det = 0.006 * (0.4 + reg.params.knob2 * 0.8);

                    std::vector<float> wL, wR;
                    wsolaPitchShift(capL.data(), total, s0, len, sampleRate, baseRatio * (1.0 - det), wL, +0.90);
                    wsolaPitchShift(capR.data(), total, s0, len, sampleRate, baseRatio * (1.0 + det), wR, +0.90);

                    Biquad hpL, hpR, airL, airR;
                    hpL.setHighPass(sampleRate, 260.0); hpR.setHighPass(sampleRate, 260.0);
                    airL.setHighShelf(sampleRate, 3600.0, reg.params.knob3 * 7.0);
                    airR.setHighShelf(sampleRate, 3600.0, reg.params.knob3 * 7.0);
                    hpL.processBlock(wL); hpR.processBlock(wR);
                    airL.processBlock(wL); airR.processBlock(wR);

                    // Subtle HF shimmer harmonic sparkle
                    float shimAmt = reg.params.knob3 * 0.25f;
                    for (size_t i = 0; i < len; ++i) {
                        wL[i] = wL[i] + shimAmt * std::tanh(wL[i] * 2.0f);
                        wR[i] = wR[i] + shimAmt * std::tanh(wR[i] * 2.0f);
                    }

                    size_t haas = static_cast<size_t>(reg.params.knob2 * 0.014 * sampleRate);
                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(1.1 * sampleRate));
                    std::vector<float> outL(tailPad, 0.0f), outR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        outL[i] = wL[i] * env;
                        if (i + haas < tailPad) outR[i + haas] = wR[i] * env;
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(outL, outR, revL, revR, sampleRate, 0.52f, 0.80f);
                    float spAmt = reg.params.knob4 * 0.62f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        laneL[kHighVox][s0 + i] += (outL[i] + revL[i] * spAmt) * reg.params.level;
                        laneR[kHighVox][s0 + i] += (outR[i] + revR[i] * spAmt) * reg.params.level;
                    }
                    break;
                }

                case kTapeStop: {
                    // Magnetic Tape Braking now respects `Speed` (`dropA`: 1/8, 1/4, 1/2, 1 BAR) + Curve + Flutter + Warm LPF!
                    double speedBeats = kTapeLens[std::clamp(reg.params.dropA, 0, 3)].beatsOrMult * 4.0;
                    double speedSec = (60.0 / curBpm) * speedBeats;
                    size_t stopSpan = std::min(len, std::max<size_t>(256, static_cast<size_t>(speedSec * sampleRate)));
                    double readIdx = static_cast<double>(s0);
                    double curve = 0.72 + reg.params.knob1 * 2.2;
                    float wob = reg.params.knob3 * 0.055f;
                    std::vector<float> wetL(len, 0.0f), wetR(len, 0.0f);
                    Biquad dynLpL, dynLpR;
                    size_t edge = std::min<size_t>(len / 12, static_cast<size_t>(0.015 * sampleRate));
                    for (size_t i = 0; i < len; ++i) {
                        double p = static_cast<double>(i) / static_cast<double>(stopSpan);
                        double speed = (p < 1.0) ? std::max(0.0, 1.0 - std::pow(p, curve)) : 0.0;
                        double flutter = 1.0 + wob * std::sin(2.0 * kPi * 6.5 * (double(i) / sampleRate));
                        float env = (i < edge) ? float(i) / edge : 1.0f;
                        float fadeEnd = (p < 1.0) ? static_cast<float>(std::min(1.0, (1.0 - p) * 9.0)) : 0.0f;
                        float sL = cubicHermite(capL.data(), total, readIdx) * fadeEnd * env;
                        float sR = cubicHermite(capR.data(), total, readIdx) * fadeEnd * env;

                        if ((i & 31) == 0) {
                            double baseFc = 550.0 + reg.params.knob2 * 13500.0;
                            double sweepFc = 260.0 + baseFc * std::pow(speed, 1.35);
                            dynLpL.setLowPass(sampleRate, sweepFc);
                            dynLpR.setLowPass(sampleRate, sweepFc);
                        }
                        wetL[i] = std::tanh(dynLpL.process(sL) * 1.15f);
                        wetR[i] = std::tanh(dynLpR.process(sR) * 1.15f);
                        readIdx += speed * flutter;
                        dryMuteGain[s0 + i] = std::min(dryMuteGain[s0 + i], 1.0f - env);
                    }
                    size_t recover = std::min(total - s1, static_cast<size_t>(0.035 * sampleRate));
                    for (size_t i = 0; i < recover; ++i) {
                        float g = static_cast<float>(i) / static_cast<float>(recover);
                        dryMuteGain[s1 + i] = std::min(dryMuteGain[s1 + i], g);
                    }
                    for (size_t i = 0; i < len; ++i) {
                        laneL[kTapeStop][s0 + i] += wetL[i] * reg.params.level;
                        laneR[kTapeStop][s0 + i] += wetR[i] * reg.params.level;
                    }
                    break;
                }

                case kDoubler: {
                    // Wide Stereo Double: dual +/- detuned WSOLA + organic Haas & studio plate!
                    double cents = 5.0 + reg.params.knob2 * 14.0;
                    double rL = std::pow(2.0, -cents / 1200.0);
                    double rR = std::pow(2.0, +cents / 1200.0);
                    std::vector<float> wL, wR;
                    wsolaPitchShift(capL.data(), total, s0, len, sampleRate, rL, wL);
                    wsolaPitchShift(capR.data(), total, s0, len, sampleRate, rR, wR);

                    Biquad hpL, hpR, lpL, lpR;
                    double fc = 1400.0 + reg.params.knob3 * 12000.0;
                    hpL.setHighPass(sampleRate, 160.0); hpR.setHighPass(sampleRate, 160.0);
                    lpL.setLowPass(sampleRate, fc);     lpR.setLowPass(sampleRate, fc);
                    hpL.processBlock(wL); hpR.processBlock(wR);
                    lpL.processBlock(wL); lpR.processBlock(wR);

                    size_t offL = static_cast<size_t>((0.008 + reg.params.knob1 * 0.012) * sampleRate);
                    size_t offR = static_cast<size_t>((0.016 + reg.params.knob1 * 0.018) * sampleRate);
                    size_t tailPad = std::min<size_t>(total - s0, len + offR + static_cast<size_t>(0.9 * sampleRate));
                    std::vector<float> outL(tailPad, 0.0f), outR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        if (i + offL < tailPad) outL[i + offL] = wL[i] * env;
                        if (i + offR < tailPad) outR[i + offR] = wR[i] * env;
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(outL, outR, revL, revR, sampleRate, 0.44f, 0.68f);
                    float spAmt = reg.params.knob4 * 0.54f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        laneL[kDoubler][s0 + i] += (outL[i] + revL[i] * spAmt) * reg.params.level;
                        laneR[kDoubler][s0 + i] += (outR[i] + revR[i] * spAmt) * reg.params.level;
                    }
                    break;
                }

                case kPhone: {
                    // DrawSwell PhoneEffect: Crisp Vintage Receiver Bandpass + Warm Saturation + Safe De-aliased Grit + Room!
                    std::vector<float> bufL(len), bufR(len);
                    for (size_t i = 0; i < len; ++i) {
                        float w = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        bufL[i] = capL[s0 + i];
                        bufR[i] = capR[s0 + i];
                        dryMuteGain[s0 + i] = std::min(dryMuteGain[s0 + i], 1.0f - w);
                    }
                    double hpHz = 460.0 + reg.params.knob1 * 380.0;
                    double lpHz = 2150.0 + (1.0f - reg.params.knob1) * 1450.0;
                    Biquad hp1, hp2, lp1, lp2, midPeakL, midPeakR, postLpL, postLpR;
                    hp1.setHighPass(sampleRate, hpHz); hp2.setHighPass(sampleRate, hpHz);
                    lp1.setLowPass(sampleRate, lpHz);  lp2.setLowPass(sampleRate, lpHz);
                    midPeakL.setPeak(sampleRate, 1320.0, 5.0 + reg.params.knob3 * 4.5, 1.25);
                    midPeakR = midPeakL;
                    hp1.processBlock(bufL); hp2.processBlock(bufR);
                    lp1.processBlock(bufL); lp2.processBlock(bufR);
                    midPeakL.processBlock(bufL); midPeakR.processBlock(bufR);

                    float drv = 1.3f + reg.params.knob2 * 4.2f;
                    float invDrv = 1.0f / std::tanh(drv);
                    float crush = reg.params.knob3;
                    for (size_t i = 0; i < len; ++i) {
                        float w = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float xL = std::tanh((bufL[i] + 0.06f * bufL[i] * bufL[i]) * drv) * invDrv;
                        float xR = std::tanh((bufR[i] + 0.06f * bufR[i] * bufR[i]) * drv) * invDrv;
                        if (crush > 0.12f) {
                            float steps = 58.0f - crush * 38.0f;
                            xL = (1.0f - crush * 0.28f) * xL + crush * 0.28f * std::round(xL * steps) / steps;
                            xR = (1.0f - crush * 0.28f) * xR + crush * 0.28f * std::round(xR * steps) / steps;
                        }
                        bufL[i] = xL * w * 1.18f;
                        bufR[i] = xR * w * 1.18f;
                    }
                    postLpL.setLowPass(sampleRate, 3600.0); postLpR.setLowPass(sampleRate, 3600.0);
                    postLpL.processBlock(bufL); postLpR.processBlock(bufR);

                    std::vector<float> revL, revR;
                    renderDiffusedReverb(bufL, bufR, revL, revR, sampleRate, 0.34f, 0.42f);
                    float roomAmt = reg.params.knob4 * 0.45f;
                    for (size_t i = 0; i < len; ++i) {
                        laneL[kPhone][s0 + i] += (bufL[i] + revL[i] * roomAmt) * reg.params.level;
                        laneR[kPhone][s0 + i] += (bufR[i] + revR[i] * roomAmt) * reg.params.level;
                    }
                    break;
                }

                case kChop: {
                    // DrawSwell ChopEffect: Beat-Synced Rhythmic Trance / Stutter Gate with 4 groove patterns!
                    int pat = std::clamp(reg.params.dropA, 0, 3);
                    double rateDiv = kChopRates[std::clamp(reg.params.dropB, 0, 4)].beatsOrMult;
                    double cycSec = (60.0 / curBpm) / rateDiv;
                    double cycSamp = std::max(64.0, cycSec * sampleRate);
                    float depth = 0.35f + reg.params.knob1 * 0.65f;
                    float smoothMs = 0.002f + reg.params.knob2 * 0.020f;
                    double smFrac = std::clamp((smoothMs * sampleRate) / cycSamp, 0.02, 0.35);

                    std::vector<float> wetL(len, 0.0f), wetR(len, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        double cycIdx = std::floor(static_cast<double>(i) / cycSamp);
                        double ph = std::fmod(static_cast<double>(i), cycSamp) / cycSamp;
                        double duty = 0.52;
                        if (pat == 1) duty = (static_cast<int>(cycIdx) % 3 == 0) ? 0.72 : 0.38; // SYNC
                        else if (pat == 2) duty = 0.25 + 0.65 * (static_cast<double>(i) / len); // RAMP
                        else if (pat == 3) duty = (static_cast<int>(cycIdx) % 2 == 0) ? 0.64 : 0.42; // TRPL

                        float gate = 0.0f;
                        if (ph < smFrac) gate = 0.5f * (1.0f - static_cast<float>(std::cos(kPi * ph / smFrac)));
                        else if (ph < duty - smFrac) gate = 1.0f;
                        else if (ph < duty) gate = 0.5f * (1.0f + static_cast<float>(std::cos(kPi * (ph - (duty - smFrac)) / smFrac)));

                        float g = (1.0f - depth) + depth * gate;
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        dryMuteGain[s0 + i] = std::min(dryMuteGain[s0 + i], 1.0f - env);
                        wetL[i] = capL[s0 + i] * g * env * 1.12f;
                        wetR[i] = capR[s0 + i] * g * env * 1.12f;
                    }
                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.8 * sampleRate));
                    std::vector<float> revInL(tailPad, 0.0f), revInR(tailPad, 0.0f), revL, revR;
                    std::memcpy(revInL.data(), wetL.data(), len * sizeof(float));
                    std::memcpy(revInR.data(), wetR.data(), len * sizeof(float));
                    renderDiffusedReverb(revInL, revInR, revL, revR, sampleRate, 0.42f, 0.72f);
                    float sp = reg.params.knob3 * 0.52f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        laneL[kChop][s0 + i] += (revInL[i] + revL[i] * sp) * reg.params.level;
                        laneR[kChop][s0 + i] += (revInR[i] + revR[i] * sp) * reg.params.level;
                    }
                    break;
                }

                case kRise: {
                    // Phase-Locked Variable-Pitch WSOLA Climber + Resonant Filter Sweep Into Drop!
                    double maxSemitones = kRisePitches[std::clamp(reg.params.dropA, 0, 2)].beatsOrMult;
                    double targetRatio = std::pow(2.0, maxSemitones / 12.0);
                    double curvePow = 0.72 + reg.params.knob1 * 1.75;
                    float swellDepth = reg.params.knob2;
                    std::vector<float> wetL(len, 0.0f), wetR(len, 0.0f);

                    size_t win = std::max<size_t>(256, static_cast<size_t>(0.024 * sampleRate));
                    win = (win / 4) * 4;
                    size_t hop = win / 4;
                    std::vector<float> hann(win), norm(len, 1e-5f);
                    for (size_t k = 0; k < win; ++k) hann[k] = 0.5f * (1.0f - static_cast<float>(std::cos(2.0 * kPi * k / win)));
                    size_t spanAvail = std::max<size_t>(64, len);
                    size_t tol = std::max<size_t>(48, static_cast<size_t>(0.008 * sampleRate));

                    int64_t prevAnchorL = static_cast<int64_t>(s0);
                    for (size_t outP = 0; outP < len; outP += hop) {
                        double u = std::pow(static_cast<double>(outP) / static_cast<double>(spanAvail), curvePow);
                        double ratio = 1.0 + (targetRatio - 1.0) * u;
                        int64_t nomStart = static_cast<int64_t>(s0 + outP);
                        int64_t chosenStart = nomStart;
                        if (outP > 0) {
                            int64_t targetCont = prevAnchorL + static_cast<int64_t>(hop);
                            size_t cmpLen = std::min<size_t>(win / 2, 160);
                            double bestC = -1e9;
                            double eA = 1e-7;
                            for (size_t j = 0; j < cmpLen; j += 2) {
                                float a = (targetCont + int64_t(j) >= 0 && targetCont + int64_t(j) < int64_t(total)) ? capL[targetCont + j] : 0.0f;
                                eA += a * a;
                            }
                            for (int64_t cand = nomStart - static_cast<int64_t>(tol); cand <= nomStart + static_cast<int64_t>(tol); cand += 2) {
                                if (cand < static_cast<int64_t>(s0) || cand + static_cast<int64_t>(win * ratio) >= static_cast<int64_t>(total)) continue;
                                double dot = 0.0, eB = 1e-7;
                                for (size_t j = 0; j < cmpLen; j += 2) {
                                    float a = (targetCont + int64_t(j) >= 0 && targetCont + int64_t(j) < int64_t(total)) ? capL[targetCont + j] : 0.0f;
                                    float b = capL[cand + j];
                                    dot += a * b; eB += b * b;
                                }
                                double c = dot / std::sqrt(eA * eB);
                                if (c > bestC) { bestC = c; chosenStart = cand; }
                            }
                        }
                        prevAnchorL = chosenStart;
                        for (size_t k = 0; k < win && outP + k < len; ++k) {
                            double srcPos = static_cast<double>(chosenStart) + static_cast<double>(k) * ratio;
                            if (srcPos >= static_cast<double>(s0 + spanAvail)) {
                                srcPos = static_cast<double>(s0) + std::fmod(srcPos - static_cast<double>(s0), static_cast<double>(spanAvail));
                            }
                            wetL[outP + k] += cubicHermite(capL.data(), total, srcPos) * hann[k];
                            wetR[outP + k] += cubicHermite(capR.data(), total, srcPos) * hann[k];
                            norm[outP + k] += hann[k];
                        }
                    }
                    Biquad sweepL, sweepR, airL, airR;
                    airL.setHighShelf(sampleRate, 3200.0, reg.params.knob3 * 6.5);
                    airR.setHighShelf(sampleRate, 3200.0, reg.params.knob3 * 6.5);
                    for (size_t i = 0; i < len; ++i) {
                        double u = static_cast<double>(i) / static_cast<double>(spanAvail);
                        if ((i & 31) == 0) {
                            double sweepFc = 850.0 + std::pow(u, 1.4) * (3400.0 + reg.params.knob3 * 6500.0);
                            sweepL.setLowPass(sampleRate, sweepFc, 0.95);
                            sweepR.setLowPass(sampleRate, sweepFc, 0.95);
                        }
                        float swell = (1.0f - swellDepth * 0.70f) + swellDepth * 0.95f * static_cast<float>(std::pow(u, 1.15));
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        wetL[i] = airL.process(sweepL.process((wetL[i] / norm[i]) * swell * env));
                        wetR[i] = airR.process(sweepR.process((wetR[i] / norm[i]) * swell * env));
                        dryMuteGain[s0 + i] = std::min(dryMuteGain[s0 + i], 1.0f - env * 0.85f);
                    }
                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(1.1 * sampleRate));
                    std::vector<float> revInL(tailPad, 0.0f), revInR(tailPad, 0.0f), revL, revR;
                    std::memcpy(revInL.data(), wetL.data(), len * sizeof(float));
                    std::memcpy(revInR.data(), wetR.data(), len * sizeof(float));
                    renderDiffusedReverb(revInL, revInR, revL, revR, sampleRate, 0.58f, 0.82f);
                    for (size_t i = 0; i < tailPad; ++i) {
                        laneL[kRise][s0 + i] += (revInL[i] + revL[i] * 0.48f) * reg.params.level;
                        laneR[kRise][s0 + i] += (revInR[i] + revR[i] * 0.48f) * reg.params.level;
                    }
                    break;
                }

                case kFreeze: {
                    // DrawSwell FreezeEffect: Smooth De-Clicked Granular Sustain Cloud + Shimmer Octave Reverb (+2.4s)!
                    size_t grainSz = std::max<size_t>(512, static_cast<size_t>((0.065 + reg.params.knob1 * 0.14) * sampleRate));
                    size_t maxSafeGrain = (total > 256) ? (total / 4) : 64;
                    grainSz = std::min(grainSz, maxSafeGrain);
                    size_t core = findLoudVocalCore(s0, s1, std::min(len, grainSz));
                    if (core + grainSz * 2 >= total) core = (total > grainSz * 2) ? (total - grainSz * 2) : 0;

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(2.4 * sampleRate));
                    std::vector<float> cloudL(tailPad, 0.0f), cloudR(tailPad, 0.0f);
                    std::vector<float> norm(tailPad, 1e-5f);
                    std::vector<float> hann(grainSz);
                    for (size_t k = 0; k < grainSz; ++k) hann[k] = 0.5f * (1.0f - static_cast<float>(std::cos(2.0 * kPi * k / grainSz)));

                    size_t hop = std::max<size_t>(64, grainSz / 4);
                    double driftCents = 4.0 + reg.params.knob2 * 20.0;
                    double ratioL = std::pow(2.0, -driftCents / 1200.0);
                    double ratioR = std::pow(2.0, +driftCents / 1200.0);
                    double jitterMax = static_cast<double>(std::min<size_t>(grainSz / 3, static_cast<size_t>(0.025 * sampleRate)));
                    size_t grainIdx = 0;
                    for (size_t outP = 0; outP < tailPad; outP += hop, ++grainIdx) {
                        double envFade = 1.0;
                        if (outP > len) {
                            envFade = std::max(0.0, 1.0 - static_cast<double>(outP - len) / std::max<size_t>(1, tailPad - len));
                            envFade = envFade * envFade;
                        } else if (outP < len / 8) {
                            envFade = static_cast<double>(outP) / std::max<size_t>(1, len / 8);
                        }
                        double jitter = 0.5 * (1.0 + std::sin(grainIdx * 1.37)) * jitterMax;
                        double baseStart = static_cast<double>(core) + jitter;
                        for (size_t k = 0; k < grainSz && outP + k < tailPad; ++k) {
                            float lS = cubicHermite(capL.data(), total, baseStart + static_cast<double>(k) * ratioL);
                            float rS = cubicHermite(capR.data(), total, baseStart + static_cast<double>(k) * ratioR);
                            float w = hann[k] * static_cast<float>(envFade);
                            cloudL[outP + k] += lS * w;
                            cloudR[outP + k] += rS * w;
                            norm[outP + k] += hann[k];
                        }
                    }
                    for (size_t i = 0; i < tailPad; ++i) {
                        cloudL[i] = (cloudL[i] / norm[i]) * 0.92f;
                        cloudR[i] = (cloudR[i] / norm[i]) * 0.92f;
                    }

                    // Shimmer octave layer derived from frozen pad
                    std::vector<float> revInL = cloudL, revInR = cloudR;
                    if (reg.params.knob3 > 0.08f) {
                        std::vector<float> shimL, shimR;
                        size_t shLen = std::min(len, total - core);
                        if (shLen > 128) {
                            wsolaPitchShift(capL.data(), total, core, shLen, sampleRate, 2.0, shimL);
                            wsolaPitchShift(capR.data(), total, core, shLen, sampleRate, 2.0, shimR);
                            float shMix = reg.params.knob3 * 0.42f;
                            for (size_t i = 0; i < tailPad; ++i) {
                                size_t si = i % shLen;
                                float fadeS = (i > len) ? std::max(0.0f, 1.0f - float(i - len) / std::max<size_t>(1, tailPad - len)) : 1.0f;
                                revInL[i] += shimL[si] * shMix * fadeS;
                                revInR[i] += shimR[si] * shMix * fadeS;
                            }
                        }
                    }

                    std::vector<float> revL, revR;
                    renderDiffusedReverb(revInL, revInR, revL, revR, sampleRate, 0.78f, 0.70f + reg.params.knob4 * 0.25f);
                    Biquad airL, airR;
                    airL.setHighShelf(sampleRate, 3500.0, reg.params.knob4 * 6.5);
                    airR.setHighShelf(sampleRate, 3500.0, reg.params.knob4 * 6.5);
                    airL.processBlock(revL); airR.processBlock(revR);
                    float wetMix = 0.35f + reg.params.knob3 * 0.55f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        laneL[kFreeze][s0 + i] += (cloudL[i] * 0.62f + revL[i] * wetMix) * reg.params.level;
                        laneR[kFreeze][s0 + i] += (cloudR[i] * 0.62f + revR[i] * wetMix) * reg.params.level;
                    }
                    break;
                }

                case kWarp: {
                    // DrawSwell WarpEffect: ALIEN Quadrature Phasing Chorus / ROBOT Tuned Chord Vocoder / GIANT Sub Ensemble!
                    int mode = std::clamp(reg.params.dropA, 0, 2);
                    float amt = 0.25f + reg.params.knob1 * 0.75f;
                    double rateHz = 1.4 + reg.params.knob2 * 7.8;
                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.95 * sampleRate));
                    std::vector<float> wetL(tailPad, 0.0f), wetR(tailPad, 0.0f);

                    if (mode == 2) {
                        // GIANT: -5st + -12st thick ensemble with stereo Haas width
                        std::vector<float> mIn(total);
                        for (size_t i = 0; i < total; ++i) mIn[i] = 0.5f * (capL[i] + capR[i]);
                        std::vector<float> s5, s12;
                        wsolaPitchShift(mIn.data(), total, s0, len, sampleRate, std::pow(2.0, -5.0 / 12.0), s5, -0.5);
                        wsolaPitchShift(mIn.data(), total, s0, len, sampleRate, 0.5, s12, -0.9);
                        for (size_t i = 0; i < len; ++i) {
                            float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                            float lfo = 1.0f + amt * 0.30f * static_cast<float>(std::sin(2.0 * kPi * rateHz * (double(i) / sampleRate)));
                            float comb = 0.75f * s5[i] + 0.45f * s12[i];
                            float combR = (i > 440) ? (0.75f * s5[i - 440] + 0.45f * s12[i - 220]) : comb;
                            wetL[i] = comb * env * lfo * 1.15f;
                            wetR[i] = combR * env * lfo * 1.15f;
                            dryMuteGain[s0 + i] = std::min(dryMuteGain[s0 + i], 1.0f - env * amt);
                        }
                    } else if (mode == 1) {
                        // ROBOT: stacked fifth waveguide comb chord (110Hz + 165Hz) + warm vocoder LPF
                        size_t combA = std::max<size_t>(64, static_cast<size_t>(sampleRate / 110.0));
                        size_t combB = std::max<size_t>(48, static_cast<size_t>(sampleRate / 165.0));
                        std::vector<float> cAL(combA, 0.0f), cAR(combA, 0.0f), cBL(combB, 0.0f), cBR(combB, 0.0f);
                        size_t pA = 0, pB = 0;
                        float fb = 0.64f + amt * 0.22f;
                        Biquad dampL, dampR;
                        dampL.setLowPass(sampleRate, 3600.0); dampR.setLowPass(sampleRate, 3600.0);
                        for (size_t i = 0; i < len; ++i) {
                            float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                            float ring = 0.58f + 0.42f * static_cast<float>(std::sin(2.0 * kPi * (88.0 + rateHz * 6.0) * (double(i) / sampleRate)));
                            float xL = capL[s0 + i] * ring, xR = capR[s0 + i] * ring;
                            float yAL = cAL[pA], yAR = cAR[pA], yBL = cBL[pB], yBR = cBR[pB];
                            cAL[pA] = xL + yAL * fb; cAR[pA] = xR + yAR * fb;
                            cBL[pB] = xL + yBL * fb; cBR[pB] = xR + yBR * fb;
                            if (++pA >= combA) pA = 0;
                            if (++pB >= combB) pB = 0;
                            wetL[i] = dampL.process(std::tanh((xL * 0.40f + yAL * 0.55f + yBL * 0.40f) * 1.45f)) * env;
                            wetR[i] = dampR.process(std::tanh((xR * 0.40f + yAR * 0.55f + yBR * 0.40f) * 1.45f)) * env;
                            dryMuteGain[s0 + i] = std::min(dryMuteGain[s0 + i], 1.0f - env);
                        }
                    } else {
                        // ALIEN: opposing stereo quadrature FM vibrato + cosmic comb swirl
                        for (size_t i = 0; i < len; ++i) {
                            float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                            double ph = 2.0 * kPi * rateHz * (double(i) / sampleRate);
                            double dL = std::sin(ph) * (amt * 0.0105 * sampleRate);
                            double dR = std::cos(ph) * (amt * 0.0105 * sampleRate);
                            wetL[i] = (0.72f * cubicHermite(capL.data(), total, static_cast<double>(s0 + i) + dL)
                                     + 0.42f * cubicHermite(capL.data(), total, static_cast<double>(s0 + i) - dR * 0.65)) * env;
                            wetR[i] = (0.72f * cubicHermite(capR.data(), total, static_cast<double>(s0 + i) + dR)
                                     + 0.42f * cubicHermite(capR.data(), total, static_cast<double>(s0 + i) - dL * 0.65)) * env;
                            dryMuteGain[s0 + i] = std::min(dryMuteGain[s0 + i], 1.0f - env);
                        }
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(wetL, wetR, revL, revR, sampleRate, 0.50f, 0.72f);
                    float spAmt = reg.params.knob3 * 0.58f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        laneL[kWarp][s0 + i] += (wetL[i] + revL[i] * spAmt) * reg.params.level;
                        laneR[kWarp][s0 + i] += (wetR[i] + revR[i] * spAmt) * reg.params.level;
                    }
                    break;
                }

                case kPanning: {
                    // Constant-Power Stereo Auto-Panning (SWEEP / PING / STEP / DRIFT) + Haas 3D Depth + Space!
                    int mode = std::clamp(reg.params.dropA, 0, 3);
                    double rateMult = kPanRates[std::clamp(reg.params.dropB, 0, 4)].beatsOrMult;
                    double cycSec = (60.0 / curBpm) * (4.0 / rateMult) * 0.5;
                    double hz = 1.0 / std::max(0.04, cycSec);
                    float widthAmt = 0.20f + reg.params.knob1 * 0.80f;
                    float smAmt = reg.params.knob2;
                    size_t haasMax = static_cast<size_t>(reg.params.knob3 * 0.011 * sampleRate);

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.9 * sampleRate));
                    std::vector<float> panL(tailPad, 0.0f), panR(tailPad, 0.0f);
                    float panSm = 0.0f;
                    double smCoeff = 0.002 + (1.0 - smAmt) * 0.045;

                    for (size_t i = 0; i < len; ++i) {
                        double t = static_cast<double>(i) / sampleRate;
                        double ph = std::fmod(t * hz, 1.0);
                        float targetPan = 0.0f;
                        if (mode == 0) {
                            targetPan = static_cast<float>(std::sin(2.0 * kPi * t * hz));
                        } else if (mode == 1) {
                            targetPan = (ph < 0.5) ? 1.0f : -1.0f;
                        } else if (mode == 2) {
                            if (ph < 0.25) targetPan = -1.0f;
                            else if (ph < 0.50) targetPan = 0.0f;
                            else if (ph < 0.75) targetPan = 1.0f;
                            else targetPan = 0.0f;
                        } else {
                            targetPan = static_cast<float>(0.65 * std::sin(2.0 * kPi * t * hz) + 0.35 * std::cos(2.0 * kPi * t * hz * 0.5));
                        }
                        panSm += static_cast<float>(smCoeff) * (targetPan - panSm);
                        float pan = std::clamp(panSm * widthAmt, -1.0f, 1.0f);
                        float angle = (pan + 1.0f) * 0.25f * static_cast<float>(kPi);
                        float gL = std::cos(angle) * 1.32f;
                        float gR = std::sin(angle) * 1.32f;

                        size_t dL = (pan > 0.0f) ? static_cast<size_t>(pan * haasMax) : 0;
                        size_t dR = (pan < 0.0f) ? static_cast<size_t>(-pan * haasMax) : 0;
                        float xL = (s0 + i >= dL) ? capL[s0 + i - dL] : capL[s0 + i];
                        float xR = (s0 + i >= dR) ? capR[s0 + i - dR] : capR[s0 + i];

                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        panL[i] = xL * gL * env;
                        panR[i] = xR * gR * env;
                        dryMuteGain[s0 + i] = std::min(dryMuteGain[s0 + i], 1.0f - env);
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(panL, panR, revL, revR, sampleRate, 0.45f, 0.68f);
                    float sp = reg.params.knob4 * 0.50f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        laneL[kPanning][s0 + i] += (panL[i] + revL[i] * sp) * reg.params.level;
                        laneR[kPanning][s0 + i] += (panR[i] + revR[i] * sp) * reg.params.level;
                    }
                    break;
                }

                case kPrism: {
                    // Celestial 3-Voice Polyphonic Harmonic Stack (OCT+5 / MAJOR / MINOR / FIFTH) via WSOLA + Crystal Verb!
                    int chord = std::clamp(reg.params.dropA, 0, 3);
                    double st1 = 7.0, st2 = 12.0; // OCT+5 default
                    if (chord == 1) { st1 = 4.0; st2 = 7.0; }       // MAJOR
                    else if (chord == 2) { st1 = 3.0; st2 = 7.0; }  // MINOR
                    else if (chord == 3) { st1 = -5.0; st2 = 7.0; } // FIFTH stack

                    std::vector<float> monoIn(total);
                    for (size_t i = 0; i < total; ++i) monoIn[i] = 0.5f * (capL[i] + capR[i]);
                    std::vector<float> v1, v2, vOct;
                    wsolaPitchShift(monoIn.data(), total, s0, len, sampleRate, std::pow(2.0, st1 / 12.0), v1, (st1 < 0) ? -0.4 : 0.45);
                    wsolaPitchShift(monoIn.data(), total, s0, len, sampleRate, std::pow(2.0, st2 / 12.0), v2, 0.65);
                    wsolaPitchShift(monoIn.data(), total, s0, len, sampleRate, 2.0, vOct, 0.85);

                    float blend = 0.35f + reg.params.knob1 * 0.65f;
                    float wideAmt = reg.params.knob2;
                    size_t haas = static_cast<size_t>(wideAmt * 0.015 * sampleRate);
                    size_t tailPad = std::min<size_t>(total - s0, len + haas + static_cast<size_t>(1.25 * sampleRate));
                    std::vector<float> stackL(tailPad, 0.0f), stackR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float lCh = (0.58f * v1[i] + 0.36f * v2[i] + 0.28f * vOct[i]) * blend * env;
                        float rCh = (0.58f * v2[i] + 0.36f * v1[i] + 0.28f * vOct[i]) * blend * env;
                        stackL[i] += lCh;
                        if (i + haas < tailPad) stackR[i + haas] += rCh;
                    }
                    Biquad airL, airR;
                    airL.setHighShelf(sampleRate, 3800.0, reg.params.knob3 * 6.5);
                    airR.setHighShelf(sampleRate, 3800.0, reg.params.knob3 * 6.5);
                    airL.processBlock(stackL); airR.processBlock(stackR);
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(stackL, stackR, revL, revR, sampleRate, 0.64f, 0.80f);
                    float spAmt = 0.25f + reg.params.knob3 * 0.55f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        laneL[kPrism][s0 + i] += (stackL[i] + revL[i] * spAmt) * reg.params.level;
                        laneR[kPrism][s0 + i] += (stackR[i] + revR[i] * spAmt) * reg.params.level;
                    }
                    break;
                }
            }
        }

        for (int e = 0; e < kNumEffects; ++e) {
            bool used = false;
            for (const auto& r : regions) if (r.effectId == e) { used = true; break; }
            if (used) buildPeakOverview(laneL[e], laneR[e], total, sampleRate, wetOverview[e]);
        }
    }

    static bool writeStereoWav24(const std::string& path, const float* l, const float* r, size_t frames, uint32_t sr) {
        if (!l || !r || frames == 0) return false;
        std::ofstream ofs(pathFromUtf8(path), std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        uint32_t dataBytes = static_cast<uint32_t>(frames * 2 * 3);
        uint32_t riffSize = 36 + dataBytes;
        uint16_t audioFmt = 1, ch = 2, blockAlign = 6, bits = 24;
        uint32_t byteRate = sr * 2 * 3;
        uint32_t fmtSz = 16;
        uint8_t hdr[44]{};
        std::memcpy(hdr + 0,  "RIFF", 4);
        std::memcpy(hdr + 4,  &riffSize, 4);
        std::memcpy(hdr + 8,  "WAVE", 4);
        std::memcpy(hdr + 12, "fmt ", 4);
        std::memcpy(hdr + 16, &fmtSz, 4);
        std::memcpy(hdr + 20, &audioFmt, 2);
        std::memcpy(hdr + 22, &ch, 2);
        std::memcpy(hdr + 24, &sr, 4);
        std::memcpy(hdr + 28, &byteRate, 4);
        std::memcpy(hdr + 32, &blockAlign, 2);
        std::memcpy(hdr + 34, &bits, 2);
        std::memcpy(hdr + 36, "data", 4);
        std::memcpy(hdr + 40, &dataBytes, 4);
        ofs.write(reinterpret_cast<const char*>(hdr), 44);
        std::vector<uint8_t> pcm(dataBytes);
        for (size_t i = 0; i < frames; ++i) {
            auto enc = [&](float v, size_t off) {
                int32_t s = static_cast<int32_t>(std::clamp(std::round(v * 8388607.0f), -8388608.0f, 8388607.0f));
                pcm[off + 0] = static_cast<uint8_t>(s & 0xFF);
                pcm[off + 1] = static_cast<uint8_t>((s >> 8) & 0xFF);
                pcm[off + 2] = static_cast<uint8_t>((s >> 16) & 0xFF);
            };
            enc(l[i], i * 6);
            enc(r[i], i * 6 + 3);
        }
        ofs.write(reinterpret_cast<const char*>(pcm.data()), static_cast<std::streamsize>(dataBytes));
        return ofs.good();
    }

    static bool writeStereoWav32(const std::string& path, const float* l, const float* r, size_t frames, uint32_t sr) {
        if (!l || !r || frames == 0) return false;
        std::ofstream ofs(pathFromUtf8(path), std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        uint32_t dataBytes = static_cast<uint32_t>(frames * 2 * sizeof(float));
        uint32_t riffSize = 36 + dataBytes;
        uint16_t audioFmt = 3, ch = 2, blockAlign = 8, bits = 32;
        uint32_t byteRate = sr * 2 * 4;
        uint32_t fmtSz = 16;
        uint8_t hdr[44]{};
        std::memcpy(hdr + 0,  "RIFF", 4);
        std::memcpy(hdr + 4,  &riffSize, 4);
        std::memcpy(hdr + 8,  "WAVE", 4);
        std::memcpy(hdr + 12, "fmt ", 4);
        std::memcpy(hdr + 16, &fmtSz, 4);
        std::memcpy(hdr + 20, &audioFmt, 2);
        std::memcpy(hdr + 22, &ch, 2);
        std::memcpy(hdr + 24, &sr, 4);
        std::memcpy(hdr + 28, &byteRate, 4);
        std::memcpy(hdr + 32, &blockAlign, 2);
        std::memcpy(hdr + 34, &bits, 2);
        std::memcpy(hdr + 36, "data", 4);
        std::memcpy(hdr + 40, &dataBytes, 4);
        ofs.write(reinterpret_cast<const char*>(hdr), 44);
        std::vector<float> interleaved(frames * 2);
        for (size_t i = 0; i < frames; ++i) {
            interleaved[i * 2] = l[i];
            interleaved[i * 2 + 1] = r[i];
        }
        ofs.write(reinterpret_cast<const char*>(interleaved.data()), static_cast<std::streamsize>(dataBytes));
        return ofs.good();
    }
};

} // namespace voxpaint
