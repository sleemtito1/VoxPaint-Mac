// src/VoxPaintEngine.h - Cross-Platform C++20 Vocal Paint DSP Engine
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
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

constexpr int kNumEffects = 24;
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
    kPrism = 13,
    kFormant = 14,
    kHarmony = 15,
    kDrive = 16,
    kOrbit8D = 17,
    kSlapback = 18,
    kGlitch = 19,
    kAirDeEss = 20,
    kShimmer = 21,
    kJetSweep = 22,
    kSubDrop = 23
};

// Category Filter IDs: 1 = Space/Delay, 2 = Pitch/Choir, 3 = Time/Rhythm, 4 = Mod/Texture
inline const int kEffectCategory[kNumEffects] = {
    1, // 0 Backverb
    3, // 1 StutterVox
    1, // 2 ThrowVox
    2, // 3 DeepVox
    2, // 4 HighVox
    3, // 5 TapeStop
    2, // 6 Doubler
    4, // 7 Phone
    3, // 8 Chop
    2, // 9 Rise
    1, // 10 Freeze
    4, // 11 Warp
    4, // 12 Panning
    2, // 13 Prism
    2, // 14 Formant
    2, // 15 Harmony
    4, // 16 Drive
    1, // 17 Orbit8D
    1, // 18 Slapback
    3, // 19 Glitch
    4, // 20 AirGlow
    1, // 21 Shimmer
    4, // 22 JetSweep
    2  // 23 SubDrop
};

inline const char* kFilterNames[6] = { "ALL", "FAV", "SPACE", "PITCH", "TIME", "MOD+" };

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
    { "Prism",      "harmonic 3-voice choir stack",   0xE5C158 },
    { "Formant",    "pitch-free vocal throat tone",   0xFF7AE5 },
    { "Harmony",    "diatonic 3-voice vocal chord",   0x5EFFB2 },
    { "Drive",      "warm tape & trap saturation",    0xFF6B35 },
    { "8D Orbit",   "rotating 3D binaural motion",    0x35B8FF },
    { "Slapback",   "vintage tight stereo echo",      0xFFAA44 },
    { "Glitch",     "reverse chop & roll fills",      0x00FF9F },
    { "AirGlow",    "silk exciter + de-esser polish", 0x7AD7FF },
    { "Shimmer",    "celestial octave cloud",         0xC77DFF },
    { "JetSweep",   "metallic flanger & phaser",      0xFF8E3C },
    { "SubDrop",    "808 sub bass + trap growl",      0xFF477E }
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

inline const DropSpec kFormantModes[4] = {
    { "NATURAL", 0.0 },
    { "CHEST",   1.0 },
    { "AIRY",    2.0 },
    { "VOCALOID",3.0 }
};

inline const DropSpec kHarmonyChords[5] = {
    { "MAJ 3RD", 0.0 },
    { "MIN 3RD", 1.0 },
    { "POWER 5", 2.0 },
    { "LO+HI",   3.0 },
    { "GOSPEL",  4.0 }
};

inline const DropSpec kDriveModes[5] = {
    { "TAPE",   0.0 },
    { "TUBE",   1.0 },
    { "CRUNCH", 2.0 },
    { "FUZZ",   3.0 },
    { "LO-BIT", 4.0 }
};

inline const DropSpec kOrbitModes[4] = {
    { "CIRCLE", 0.0 },
    { "FIG-8",  1.0 },
    { "SWING",  2.0 },
    { "SPIRAL", 3.0 }
};

inline const DropSpec kOrbitRates[5] = {
    { "1/2 B", 2.00 },
    { "1 BAR", 1.00 },
    { "2 BAR", 0.50 },
    { "4 BAR", 0.25 },
    { "FAST",  4.00 }
};

inline const DropSpec kSlapTimes[4] = {
    { "60 MS",  0.060 },
    { "90 MS",  0.090 },
    { "120 MS", 0.120 },
    { "155 MS", 0.155 }
};

inline const DropSpec kGlitchPatterns[4] = {
    { "REV ROLL", 0.0 },
    { "PING CUT", 1.0 },
    { "OCT JUMP", 2.0 },
    { "CYBER",    3.0 }
};

inline const DropSpec kGlitchRates[5] = {
    { "1/8",   2.0 },
    { "1/16",  4.0 },
    { "1/16 T",6.0 },
    { "1/32",  8.0 },
    { "BURST", 12.0 }
};

inline const DropSpec kAirModes[4] = {
    { "SILK",   0.0 },
    { "POP AIR",1.0 },
    { "CRISP",  2.0 },
    { "WARMTH", 3.0 }
};

inline const char* kGenreStyleNames[6] = {
    "All Mix (Random)",
    "Trap / Mahraganat",
    "Pop / R&B",
    "Drill / Dark Rap",
    "EDM / Hyperpop",
    "Chill / 8D Ambient"
};

inline const DropSpec kShimmerModes[4] = {
    { "OCT UP",  0.0 },
    { "ANGEL+5", 1.0 },
    { "DUAL +-", 2.0 },
    { "DARK+12", 3.0 }
};

inline const DropSpec kJetModes[4] = {
    { "FLANGE", 0.0 },
    { "PHASER", 1.0 },
    { "JET UP", 2.0 },
    { "DUAL",   3.0 }
};

inline const DropSpec kJetRates[5] = {
    { "1 BAR", 0.25 },
    { "1/2",   0.50 },
    { "1/4",   1.00 },
    { "1/8",   2.00 },
    { "1/16",  4.00 }
};

inline const DropSpec kSubModes[4] = {
    { "808 SUB", 0.0 },
    { "GROWL",   1.0 },
    { "DIRTY",   2.0 },
    { "CINEMA",  3.0 }
};

inline const char* kKeyNames[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

inline const char* kScaleNames[5] = {
    "Free", "Min", "Maj", "Hijaz", "Bayati"
};

inline const char* kScaleFullNames[5] = {
    "Free (Chromatic)", "Natural Minor", "Major", "Hijaz (Arabic)", "Bayati / Phrygian"
};

inline const char* kPumpNames[4] = {
    "OFF", "1/4 Beat", "1/8 Beat", "1/16 Beat"
};

inline constexpr int kNumFactoryChains = 5;
inline const char* kFactoryChainNames[kNumFactoryChains] = {
    "Trap Lead Vox",
    "Hyperpop Glitch",
    "Dark R&B Throw",
    "Cyber Talk Warp",
    "Arena Anthemic"
};

// Semitone step tables for musical scale alignment (chord intervals + root snap)
inline double snapMidiOffsetToScale(double baseMidi, int keyIdx, int scaleIdx) {
    if (scaleIdx <= 0) return baseMidi;
    static const int kScaleMask[5][12] = {
        { 1,1,1,1,1,1,1,1,1,1,1,1 }, // Free
        { 1,0,1,1,0,1,0,1,1,0,1,0 }, // Minor (0,2,3,5,7,8,10)
        { 1,0,1,0,1,1,0,1,0,1,0,1 }, // Major (0,2,4,5,7,9,11)
        { 1,1,0,0,1,1,0,1,1,0,0,1 }, // Hijaz (0,1,4,5,7,8,11)
        { 1,1,0,1,0,1,0,1,1,0,1,0 }  // Bayati/Phrygian (0,1,3,5,7,8,10)
    };
    const int* mask = kScaleMask[std::clamp(scaleIdx, 0, 4)];
    int root = std::clamp(keyIdx, 0, 11);
    int nearest = static_cast<int>(std::llround(baseMidi));
    int bestSemi = nearest;
    int bestDist = 99;
    for (int d = -2; d <= 2; ++d) {
        int cand = nearest + d;
        int deg = ((cand - root) % 12 + 12) % 12;
        if (mask[deg]) {
            if (std::abs(d) < bestDist) { bestDist = std::abs(d); bestSemi = cand; }
        }
    }
    return static_cast<double>(bestSemi);
}

inline void resolveScaleChordIntervals(int scaleIdx, int mode, int& outSt1, int& outSt2, int& outSt3) {
    if (scaleIdx == 1 || scaleIdx == 4) { // Minor / Bayati favors minor 3rd
        if (mode == 0)      { outSt1 = 3;   outSt2 = 7;  outSt3 = -12; }
        else if (mode == 1) { outSt1 = (scaleIdx == 4) ? 1 : 3; outSt2 = 7; outSt3 = 10; }
        else if (mode == 2) { outSt1 = -5;  outSt2 = 7;  outSt3 = 12; }
        else if (mode == 3) { outSt1 = -12; outSt2 = 3;  outSt3 = 12; }
        else                { outSt1 = 3;   outSt2 = 7;  outSt3 = 10; }
    } else if (scaleIdx == 3) { // Hijaz favors dramatic +1/+4/+7/+8
        if (mode == 0)      { outSt1 = 4;   outSt2 = 7;  outSt3 = -12; }
        else if (mode == 1) { outSt1 = 1;   outSt2 = 4;  outSt3 = 7; }
        else if (mode == 2) { outSt1 = -5;  outSt2 = 7;  outSt3 = 12; }
        else if (mode == 3) { outSt1 = -12; outSt2 = 4;  outSt3 = 8; }
        else                { outSt1 = 4;   outSt2 = 8;  outSt3 = 12; }
    } else { // Major or Chromatic
        if (mode == 1)      { outSt1 = 3;   outSt2 = 7;  outSt3 = -12; }
        else if (mode == 2) { outSt1 = -5;  outSt2 = 7;  outSt3 = 12;  }
        else if (mode == 3) { outSt1 = -12; outSt2 = 4;  outSt3 = 12;  }
        else if (mode == 4) { outSt1 = 4;   outSt2 = 7;  outSt3 = 11;  }
        else                { outSt1 = 4;   outSt2 = 7;  outSt3 = -12; }
    }
}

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
    float regionGain = 1.0f;
    float regionMix = 1.0f;
    bool muted = false;
    bool locked = false;
    bool parallelBypassChain = false;
    bool killDry = false;
};

inline double snapDivisorForMode(int mode) {
    switch (mode) {
        case 1: return 1.0; // 1/4 beat
        case 2: return 2.0; // 1/8 beat
        case 3: return 4.0; // 1/16 beat
        default: return 0.0;
    }
}

// Smart Signal-Chain Routing: Pass 0 (Tone/Morph Inserts) -> Pass 1 (Harmonic Layers) -> Pass 2 (Mod/Motion) -> Pass 3 (Throws/Space)
inline int effectChainPass(int eff) {
    switch (eff) {
        case kFormant: case kWarp: case kDrive: case kPhone:
        case kAirDeEss: case kTapeStop: case kRise:
            return 0;
        case kDeepVox: case kHighVox: case kSubDrop: case kDoubler:
        case kHarmony: case kPrism:
            return 1;
        case kStutterVox: case kGlitch: case kChop: case kJetSweep:
        case kPanning: case kOrbit8D:
            return 2;
        default:
            return 3;
    }
}

inline int effectChainRank(int eff) {
    static constexpr int kRank[kNumEffects] = {
        21, 13, 20, 7, 8, 5, 10, 3, 15, 6, 22, 1, 17, 12, 0, 11, 2, 18, 19, 14, 4, 23, 16, 9
    };
    return kRank[std::clamp(eff, 0, kNumEffects - 1)];
}

inline bool isChainReplacer(int eff) {
    switch (eff) {
        case kFormant: case kWarp: case kDrive: case kPhone:
        case kAirDeEss: case kTapeStop: case kRise:
        case kGlitch: case kChop: case kJetSweep: case kPanning: case kOrbit8D:
            return true;
        default:
            return false;
    }
}

inline int findUpstreamChainSourceIdx(const std::vector<PaintRegion>& allRegs, int targetIdx) {
    if (targetIdx < 0 || targetIdx >= static_cast<int>(allRegs.size())) return -1;
    const auto& dst = allRegs[static_cast<size_t>(targetIdx)];
    if (dst.muted || dst.parallelBypassChain) return -1;
    int dstPass = effectChainPass(dst.effectId);
    int dstRank = effectChainRank(dst.effectId);
    int bestIdx = -1;
    int bestRank = -1;
    for (int i = 0; i < static_cast<int>(allRegs.size()); ++i) {
        if (i == targetIdx) continue;
        const auto& src = allRegs[static_cast<size_t>(i)];
        if (src.muted) continue;
        if (src.startSec >= dst.endSec - 0.02 || src.endSec <= dst.startSec + 0.02) continue;
        int srcPass = effectChainPass(src.effectId);
        int srcRank = effectChainRank(src.effectId);
        bool upstream = (srcPass < dstPass) || (srcPass == dstPass && dstPass != 1 && srcRank < dstRank);
        if (upstream && srcRank > bestRank) {
            bestRank = srcRank;
            bestIdx = i;
        }
    }
    return bestIdx;
}

inline double evalTapeStopCurve(const EffectParams& p, double u01) {
    double u = std::clamp(u01, 0.0, 1.0);
    double hold = static_cast<double>(std::clamp(p.dropB, 0, 42)) * 0.01;
    double endFloor = std::clamp(static_cast<double>(p.knob4), 0.0, 1.0) * 0.42;
    if (u <= hold) return 1.0;
    double s = (u - hold) / std::max(0.05, 1.0 - hold);
    double midY = std::clamp(static_cast<double>(p.knob1), 0.04, 0.96);
    double midRatio = std::clamp((midY - endFloor) / std::max(0.08, 1.0 - endFloor), 0.04, 0.96);
    double powerExp = std::clamp(std::log(1.0 - midRatio) / std::log(0.5), 0.14, 7.5);
    return std::clamp(endFloor + (1.0 - endFloor) * (1.0 - std::pow(s, powerExp)), endFloor, 1.0);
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
            p.knob1 = 0.75f; p.knob2 = 0.50f; p.knob3 = 0.24f; p.knob4 = 0.16f; p.level = 0.78f;
            break;
        case kHighVox:
            p.knob1 = 0.75f; p.knob2 = 0.62f; p.knob3 = 0.65f; p.knob4 = 0.36f; p.level = 0.78f;
            break;
        case kTapeStop:
            p.dropA = 1; p.dropB = 8;
            p.knob1 = 0.56f; p.knob2 = 0.68f; p.knob3 = 0.22f; p.knob4 = 0.0f; p.level = 0.88f;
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
        case kFormant:
            p.dropA = 0; // NATURAL
            p.knob1 = 0.70f; p.knob2 = 0.62f; p.knob3 = 0.48f; p.knob4 = 0.32f; p.level = 0.90f;
            break;
        case kHarmony:
            p.dropA = 0; // MAJ 3RD
            p.knob1 = 0.68f; p.knob2 = 0.66f; p.knob3 = 0.58f; p.knob4 = 0.40f; p.level = 0.86f;
            break;
        case kDrive:
            p.dropA = 0; // TAPE
            p.knob1 = 0.56f; p.knob2 = 0.64f; p.knob3 = 0.55f; p.knob4 = 0.24f; p.level = 0.90f;
            break;
        case kOrbit8D:
            p.dropA = 0; p.dropB = 1; // CIRCLE 1 BAR
            p.knob1 = 0.82f; p.knob2 = 0.58f; p.knob3 = 0.38f; p.level = 0.94f;
            break;
        case kSlapback:
            p.dropA = 1; // 90 MS
            p.knob1 = 0.65f; p.knob2 = 0.58f; p.knob3 = 0.26f; p.knob4 = 0.22f; p.level = 0.88f;
            break;
        case kGlitch:
            p.dropA = 0; p.dropB = 1; // REV ROLL 1/16
            p.knob1 = 0.72f; p.knob2 = 0.64f; p.knob3 = 0.34f; p.level = 0.92f;
            break;
        case kAirDeEss:
            p.dropA = 0; // SILK
            p.knob1 = 0.66f; p.knob2 = 0.54f; p.knob3 = 0.48f; p.knob4 = 0.24f; p.level = 0.94f;
            break;
        case kShimmer:
            p.dropA = 0; // OCT UP
            p.knob1 = 0.72f; p.knob2 = 0.64f; p.knob3 = 0.60f; p.knob4 = 0.52f; p.level = 0.82f;
            break;
        case kJetSweep:
            p.dropA = 0; p.dropB = 2; // FLANGE 1/4
            p.knob1 = 0.74f; p.knob2 = 0.58f; p.knob3 = 0.68f; p.knob4 = 0.28f; p.level = 0.90f;
            break;
        case kSubDrop:
            p.dropA = 0; // 808 SUB
            p.knob1 = 0.68f; p.knob2 = 0.48f; p.knob3 = 0.52f; p.knob4 = 0.22f; p.level = 0.92f;
            break;
    }
    return p;
}

inline double evalHighVoxSemitones(float knob1) {
    return std::round(3.0 + static_cast<double>(std::clamp(knob1, 0.0f, 1.0f)) * 12.0);
}

inline const char* getEffectPresetName(int effectId, int presetIdx) {
    static constexpr const char* kPresets[kNumEffects][4] = {
        /* 0 Backverb   */ { "1-Bar Vocal Swell",    "Ghost Tremolo 1/16",  "Massive Dark Hall",    "Tight Pre-Throw" },
        /* 1 StutterVox */ { "8x Build Stutter",     "Trap Roll (4x 1/16)", "Wide Stereo Stutter",  "Hyper 16x Wash" },
        /* 2 ThrowVox   */ { "1/4 DOT Tape Throw",   "Slap Dark Echo (1/8)","Spaced 1/2 Ping-Pong", "Endless Dub Throw" },
        /* 3 DeepVox    */ { "Clean Octave (-12st)",  "Chest Growl (-7st)",  "Dark Titan Sub",       "Warm Radio (-5st)" },
        /* 4 HighVox    */ { "Angel Octave (+12st)", "Fifth Harm (+7st)",   "Silk Shimmer Choir",   "Bright Air Layer" },
        /* 5 TapeStop   */ { "Default Brake (1/4)",  "Fast DJ Cut (1/8)",   "Vinyl Meltdown (1/2)", "Half-Speed Floor" },
        /* 6 Doubler    */ { "Wide Pop Double",      "Tight Subtle Stack",  "Chorus Microshift",    "Ultra Wide Hook" },
        /* 7 Phone      */ { "Warm Walkie Radio",    "AM Lo-Fi Crisp",      "Overdriven Megaphone", "Crunchy Fuzz Comms" },
        /* 8 Chop       */ { "Even 1/16 Trance",     "Syncopated Bounce",   "Ramp Acceleration",    "Triplet Chop Gate" },
        /* 9 Rise       */ { "+12 Octave Lift",      "Tight +5 Pitch Up",   "Shifting +7 Riser",    "Wide Wash Climb" },
        /*10 Freeze     */ { "Glass Pad Freeze",     "Subtle Halo Hold",    "Shimmer Cloud",        "Infinite Cathedral" },
        /*11 Warp       */ { "Alien Ring Mod",       "Detuned Cyber",       "Metallic Robot",       "Heavy Warp Core" },
        /*12 Panning    */ { "Smooth 1/8 Sweep",     "Subtle Auto-Pan",     "Hard L/R Pong",        "Fast 1/16 Tracer" },
        /*13 Prism      */ { "Octave +5 Shimmer",    "Angel Triad Stack",   "Sus4 Dream Bell",      "Full Choir Prism" },
        /*14 Formant    */ { "Natural Throat",       "Warm Deep Chest",     "Bright Chipmunk Lift", "Extreme Morph" },
        /*15 Harmony    */ { "3rd+5th Hook Stack",   "Minor R&B Choir",     "Power 5th+Octave",     "Full 4-Voice Chord" },
        /*16 Drive      */ { "Warm Tape Glue",       "Subtle Console",      "Crunch Vocal Edge",    "Aggressive Lo-Bit" },
        /*17 Orbit8D    */ { "Circular 8D Head",     "Tight Circle",        "Figure-8 Wide",        "Deep Spiral Space" },
        /*18 Slapback   */ { "90ms Studio Slap",     "Elvis 60ms Tape",     "Dark 120ms Throwback", "Wide Stereo Slap" },
        /*19 Glitch     */ { "Rev Roll 1/16",        "Ping Cut Stutter",    "Octave Jump Cyber",    "Maximum Chaos 1/32" },
        /*20 AirDeEss   */ { "Silky Air + De-Ess",   "Soft De-Ess Only",    "Crisp Pop Presence",   "Warmth Exciter" },
        /*21 Shimmer    */ { "Octave Up Cathedral",  "Angel +5 Choir",      "Dual +- Octaves",      "Dark +12 Bloom" },
        /*22 JetSweep   */ { "Slow Jet Flange",      "Subtle 1-Bar Phase",  "Jet Up Riser",         "Dual Stereo Sweep" },
        /*23 SubDrop    */ { "808 Sub Anchor",       "Soft Low Glue",       "Dirty Growl Sub",      "Cinema Boom Drop" }
    };
    return kPresets[std::clamp(effectId, 0, kNumEffects - 1)][std::clamp(presetIdx, 0, 3)];
}

inline EffectParams makePresetFlavor(int effectId, int presetIdx) {
    EffectParams p = makeDefaultParams(effectId);
    if (presetIdx <= 0) return p;
    if (effectId == kDeepVox) {
        if (presetIdx == 1) { p.knob1 = 0.34f; p.knob2 = 0.62f; p.knob3 = 0.52f; p.knob4 = 0.22f; p.level = 0.84f; } // -7st Growl
        else if (presetIdx == 2) { p.knob1 = 0.92f; p.knob2 = 0.88f; p.knob3 = 0.42f; p.knob4 = 0.38f; p.level = 0.88f; } // Dark Titan (-14st)
        else { p.knob1 = 0.17f; p.knob2 = 0.44f; p.knob3 = 0.35f; p.knob4 = 0.10f; p.level = 0.72f; } // -5st Warm Radio
        return p;
    }
    if (effectId == kHighVox) {
        if (presetIdx == 1) { p.knob1 = 0.333f; p.knob2 = 0.52f; p.knob3 = 0.48f; p.knob4 = 0.28f; p.level = 0.74f; } // +7st Fifth Harm
        else if (presetIdx == 2) { p.knob1 = 0.75f; p.knob2 = 0.88f; p.knob3 = 0.72f; p.knob4 = 0.68f; p.level = 0.82f; } // Silk Shimmer Choir
        else { p.knob1 = 0.75f; p.knob2 = 0.70f; p.knob3 = 0.90f; p.knob4 = 0.22f; p.level = 0.84f; } // Bright Air Layer
        return p;
    }
    if (effectId == kTapeStop) {
        if (presetIdx == 1) { p.dropA = 0; p.dropB = 4; p.knob1 = 0.42f; p.knob4 = 0.0f; p.level = 0.92f; } // Fast 1/8 DJ
        else if (presetIdx == 2) { p.dropA = 2; p.dropB = 14; p.knob1 = 0.68f; p.knob3 = 0.48f; p.knob4 = 0.0f; p.level = 0.88f; } // Vinyl Meltdown
        else { p.dropA = 1; p.dropB = 8; p.knob1 = 0.58f; p.knob4 = 0.62f; p.level = 0.86f; } // Half-Speed Floor
        return p;
    }
    if (effectId == kThrowVox) {
        if (presetIdx == 1) { p.dropA = 1; p.knob1 = 0.44f; p.knob2 = 0.42f; p.knob3 = 0.68f; p.knob4 = 0.24f; p.level = 0.78f; }
        else if (presetIdx == 2) { p.dropA = 4; p.knob1 = 0.58f; p.knob2 = 0.66f; p.knob3 = 0.78f; p.knob4 = 0.52f; p.level = 0.85f; }
        else { p.dropA = 3; p.knob1 = 0.78f; p.knob2 = 0.54f; p.knob3 = 0.86f; p.knob4 = 0.68f; p.level = 0.90f; }
        return p;
    }
    if (presetIdx == 1) {
        p.knob1 = std::max(0.18f, p.knob1 * 0.68f);
        p.knob2 = std::min(0.85f, p.knob2 + 0.10f);
        p.knob3 = std::max(0.15f, p.knob3 * 0.70f);
        p.knob4 = std::max(0.15f, p.knob4 * 0.60f);
        p.level = 0.68f;
        if (effectId == kBackverb) { p.dropA = 1; p.dropB = 10; }
        if (effectId == kStutterVox) { p.dropA = 1; p.dropB = 3; }
    } else if (presetIdx == 2) {
        p.knob1 = std::min(0.92f, p.knob1 + 0.20f);
        p.knob2 = 0.74f;
        p.knob3 = std::min(0.92f, p.knob3 + 0.22f);
        p.knob4 = 0.70f;
        p.level = 0.88f;
        if (effectId == kBackverb) { p.dropA = 3; p.dropB = 7; }
        if (effectId == kStutterVox) { p.dropA = 3; p.dropB = 4; }
    } else {
        p.knob1 = 0.88f; p.knob2 = 0.80f; p.knob3 = 0.82f; p.knob4 = 0.78f; p.level = 0.96f;
        if (effectId == kBackverb) { p.dropA = 0; p.dropB = 0; p.level = 0.76f; }
        if (effectId == kStutterVox) { p.dropA = 4; p.dropB = 5; }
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

    void setLowShelf(double sr, double fc, double gainDb) {
        fc = std::clamp(fc, 40.0, sr * 0.42);
        double A = std::pow(10.0, gainDb / 40.0);
        double w0 = 2.0 * kPi * fc / sr;
        double cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw * 0.5 * std::sqrt((A + 1.0 / A) * 0.5 + 2.0);
        double sqA = std::sqrt(A);
        double a0 = (A + 1.0) + (A - 1.0) * cw + 2.0 * sqA * alpha;
        b0 = (A * ((A + 1.0) - (A - 1.0) * cw + 2.0 * sqA * alpha)) / a0;
        b1 = (2.0 * A * ((A - 1.0) - (A + 1.0) * cw)) / a0;
        b2 = (A * ((A + 1.0) - (A - 1.0) * cw - 2.0 * sqA * alpha)) / a0;
        a1 = (-2.0 * ((A - 1.0) + (A + 1.0) * cw)) / a0;
        a2 = ((A + 1.0) + (A - 1.0) * cw - 2.0 * sqA * alpha) / a0;
    }

    void setBandPass(double sr, double fc, double q = 3.0) {
        fc = std::clamp(fc, 60.0, sr * 0.44);
        double w0 = 2.0 * kPi * fc / sr;
        double cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw / (2.0 * std::max(0.4, q));
        double a0 = 1.0 + alpha;
        b0 = (sw * 0.5) / a0;
        b1 = 0.0;
        b2 = -b0;
        a1 = (-2.0 * cw) / a0;
        a2 = (1.0 - alpha) / a0;
    }

    void setNotch(double sr, double fc, double q = 1.8) {
        fc = std::clamp(fc, 60.0, sr * 0.44);
        double w0 = 2.0 * kPi * fc / sr;
        double cw = std::cos(w0), sw = std::sin(w0);
        double alpha = sw / (2.0 * std::max(0.3, q));
        double a0 = 1.0 + alpha;
        b0 = 1.0 / a0;
        b1 = (-2.0 * cw) / a0;
        b2 = 1.0 / a0;
        a1 = (-2.0 * cw) / a0;
        a2 = (1.0 - alpha) / a0;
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
    static constexpr int kLiveScopeBins = 96;

    DspEngine() {
        for (int i = 0; i < kNumEffects; ++i) {
            defaultParams[i] = makeDefaultParams(i);
            liveDefaultParams[i] = defaultParams[i];
        }
        liveState.init(44100.0);
    }

    ~DspEngine() {
        stopAsyncRenderWorker();
    }

    void prepare(double sr) {
        WinLockGuard lock(dataMutex);
        if (sr < 8000.0) sr = 44100.0;
        if (std::abs(sampleRate - sr) > 1.0 || capL.empty() || liveState.dlyL.empty()) {
            sampleRate = sr;
            maxFrames = static_cast<size_t>(kMaxCaptureSeconds * sampleRate);
            capL.assign(maxFrames, 0.0f);
            capR.assign(maxFrames, 0.0f);
            listenPreL.assign(kListenPreRollFrames, 0.0f);
            listenPreR.assign(kListenPreRollFrames, 0.0f);
            listenPreW = 0;
            listenPreCount = 0;
            for (int i = 0; i < kNumEffects; ++i) {
                laneL[i].clear();
                laneR[i].clear();
                wetOverview[i].clear();
                wetOverviewR[i].clear();
            }
            dryOverview.clear();
            dryOverviewR.clear();
            dryPartOverview.clear();
            wetSumOverview.clear();
            unityMixOverview.clear();
            capturedFrames.store(0);
            playhead.store(0);
            liveState.init(sampleRate);
        }
    }

    void setBpm(double newBpm) {
        double clamped = std::clamp(newBpm, 40.0, 240.0);
        double prev = bpm.exchange(clamped);
        if (std::abs(clamped - prev) > 0.15 && capturedFrames.load() > 0) {
            pendingBpmRender.store(false);
            requestAsyncRender();
        }
    }
    double getBpm() const { return bpm.load(); }

    bool consumePendingBpmRender() {
        if (pendingBpmRender.exchange(false)) {
            if (capturedFrames.load() > 0) requestAsyncRender();
            return true;
        }
        return false;
    }

    float getExtSidechainLevel() const { return extScLevel.load(); }
    float getLivePhaseCorr() const { return livePhaseCorr.load(); }

    int quantizeAllRegions() {
        WinLockGuard lock(dataMutex);
        if (regions.empty()) return 0;
        double maxDur = std::max(0.2, static_cast<double>(capturedFrames.load()) / std::max(1.0, sampleRate));
        int sn = snapMode.load();
        double div = (sn > 0) ? snapDivisorForMode(sn) : 2.0; // default 1/8 beat if Snap=OFF
        double stepSec = (60.0 / std::max(40.0, bpm.load())) / std::max(0.25, div);
        double minLen = std::max(0.05, stepSec * 0.5);
        std::vector<PaintRegion> cand = regions;
        int movedCount = 0;
        for (auto& r : cand) {
            if (r.locked) continue;
            double ns = std::clamp(std::round(r.startSec / stepSec) * stepSec, 0.0, std::max(0.0, maxDur - minLen));
            double ne = std::clamp(std::round(r.endSec / stepSec) * stepSec, ns + minLen, maxDur);
            if (std::abs(ns - r.startSec) > 1e-4 || std::abs(ne - r.endSec) > 1e-4) {
                r.startSec = ns;
                r.endSec = ne;
                ++movedCount;
            }
        }
        if (movedCount > 0) {
            undoStack.push_back(regions);
            redoStack.clear();
            regions = std::move(cand);
            renderAllLanesLocked();
        }
        return movedCount;
    }

    void setHostSyncBpm(bool s) { syncHostBpm.store(s); }
    bool isHostSyncBpm() const { return syncHostBpm.load(); }

    void setLoopPlayback(bool l) { loopPlayback.store(l); }
    bool isLoopPlayback() const { return loopPlayback.load(); }

    void setWithSongMode(bool w) { withSongMode.store(w); }
    bool isWithSongMode() const { return withSongMode.load(); }

    void setFollowHostTransport(bool f) { followHostTransport.store(f); }
    bool isFollowHostTransport() const { return followHostTransport.load(); }

    void setExportMixMode(bool m) { exportMode.store(m ? 1 : 0); }
    bool isExportMixMode() const { return exportMode.load() == 1; }
    void setExportMode(int m) { exportMode.store(std::clamp(m, 0, 2)); }
    int  getExportMode() const { return exportMode.load(); }

    void setWetLowCut(bool b) { wetLowCut.store(b); }
    bool isWetLowCut() const { return wetLowCut.load(); }

    int getCompareSlot() const { return compareSlot.load(); }

    void toggleCompareSlotAB() {
        WinLockGuard lock(dataMutex);
        int cur = std::clamp(compareSlot.load(), 0, 1);
        int nxt = 1 - cur;
        auto saveTo = [&](CompareSlot& s) {
            s.populated = true;
            s.regs = regions;
            s.selRegId = selectedRegionId.load();
            for (int i = 0; i < kNumEffects; ++i) s.defs[i] = defaultParams[i];
            s.wetMix = masterWetMix.load();
            s.dryGain = masterDryGain.load();
            s.trimNorm = masterOutTrimNorm.load();
            s.macroTone = macroTone.load();
            s.wetWidth = wetWidth.load();
            s.pumpDepth = pumpDepth.load();
            s.pumpMode = pumpMode.load();
            s.autoDuck = autoDuckAmount.load();
            s.smartGate = smartGateAmount.load();
            s.deBreath = deBreathAmount.load();
            s.chainOverlap = chainOverlapFx.load();
            s.wetLowCut = wetLowCut.load();
            s.autoGainMatch = autoGainMatch.load();
        };
        saveTo(compareSlots[cur]);
        if (!compareSlots[nxt].populated) {
            compareSlots[nxt] = compareSlots[cur];
        } else {
            const auto& d = compareSlots[nxt];
            regions = d.regs;
            for (int i = 0; i < kNumEffects; ++i) {
                defaultParams[i] = d.defs[i];
                liveDefaultParams[i] = d.defs[i];
            }
            masterWetMix.store(d.wetMix);
            masterDryGain.store(d.dryGain);
            masterOutTrimNorm.store(d.trimNorm);
            macroTone.store(d.macroTone);
            wetWidth.store(d.wetWidth);
            pumpDepth.store(d.pumpDepth);
            pumpMode.store(d.pumpMode);
            autoDuckAmount.store(d.autoDuck);
            smartGateAmount.store(d.smartGate);
            deBreathAmount.store(d.deBreath);
            chainOverlapFx.store(d.chainOverlap);
            wetLowCut.store(d.wetLowCut);
            autoGainMatch.store(d.autoGainMatch);
            for (const auto& r : regions) nextRegionId = std::max(nextRegionId, r.id + 1);
            selectedRegionId.store(d.selRegId);
            undoStack.clear();
            redoStack.clear();
            renderAllLanesLocked();
        }
        compareSlot.store(nxt);
        if (livePlayingActive.load()) triggerSlotFade.store(true);
    }

    double getTailLengthSeconds() const {
        WinLockGuard lock(dataMutex);
        double maxTail = 0.0;
        for (const auto& r : regions) {
            if (r.muted) continue;
            if (r.effectId == kThrowVox || r.effectId == kShimmer || r.effectId == kFreeze ||
                r.effectId == kJetSweep || r.effectId == kBackverb) {
                maxTail = std::max(maxTail, 3.2);
            } else if (r.effectId == kSlapback || r.effectId == kOrbit8D || r.effectId == kDoubler ||
                       r.effectId == kWarp || r.effectId == kPrism || r.effectId == kHarmony) {
                maxTail = std::max(maxTail, 1.6);
            } else {
                maxTail = std::max(maxTail, 0.45);
            }
        }
        return maxTail;
    }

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

    void setBypass(bool b) {
        if (b == bypassAll.load()) return;
        bypassAll.store(b);
        if (!livePlayingActive.load()) snapBypassImmediate.store(true);
    }
    bool isBypassed() const { return bypassAll.load(); }

    void setAutoDuckAmount(float v) { autoDuckAmount.store(std::clamp(v, 0.0f, 1.0f)); }
    float getAutoDuckAmount() const { return autoDuckAmount.load(); }

    void setSmartGateAmount(float v) { smartGateAmount.store(std::clamp(v, 0.0f, 1.0f)); }
    float getSmartGateAmount() const { return smartGateAmount.load(); }

    void setDeBreathAmount(float v) { deBreathAmount.store(std::clamp(v, 0.0f, 1.0f)); }
    float getDeBreathAmount() const { return deBreathAmount.load(); }

    void setPresetGenre(int g) { presetGenre.store(std::clamp(g, 0, 5)); }
    int getPresetGenre() const { return presetGenre.load(); }

    void setMusicalKey(int k) { musicalKey.store(std::clamp(k, 0, 11)); }
    int getMusicalKey() const { return musicalKey.load(); }

    void setMusicalScale(int s) { musicalScale.store(std::clamp(s, 0, 4)); }
    int getMusicalScale() const { return musicalScale.load(); }

    void setPumpMode(int m) { pumpMode.store(std::clamp(m, 0, 3)); }
    int getPumpMode() const { return pumpMode.load(); }

    void setPumpDepth(float d) { pumpDepth.store(std::clamp(d, 0.0f, 1.0f)); }
    float getPumpDepth() const { return pumpDepth.load(); }

    void setLimiterEnabled(bool e) { limiterEnabled.store(e); }
    bool isLimiterEnabled() const { return limiterEnabled.load(); }
    float getLiveGrDb() const { return liveGrDb.load(); }

    void setChainOverlapFx(bool c) { chainOverlapFx.store(c); }
    bool isChainOverlapFx() const { return chainOverlapFx.load(); }

    void setLiveFxEnabled(bool e) { liveFxEnabled.store(e); }
    bool isLiveFxEnabled() const { return liveFxEnabled.load(); }

    void setLiveEffectId(int eff) { liveEffectId.store(std::clamp(eff, 0, kNumEffects - 1)); }
    int  getLiveEffectId() const { return liveEffectId.load(); }

    void setMacroTone(float t) { macroTone.store(std::clamp(t, -1.0f, 1.0f)); }
    float getMacroTone() const { return macroTone.load(); }

    void setWetWidth(float w) { wetWidth.store(std::clamp(w, 0.0f, 2.0f)); }
    float getWetWidth() const { return wetWidth.load(); }

    void setAutoGainMatch(bool b) { autoGainMatch.store(b); }
    bool isAutoGainMatch() const { return autoGainMatch.load(); }

    void setSavedUiSize(int w, int h, bool persistPrefs = false) {
        savedUiWidth.store(std::clamp(w, 760, 1800));
        savedUiHeight.store(std::clamp(h, 523, 1240));
        if (persistPrefs && autoPersistFavorites.load()) saveFavorites();
    }
    int getSavedUiWidth() const { return savedUiWidth.load(); }
    int getSavedUiHeight() const { return savedUiHeight.load(); }

    void setAutoPersistFavorites(bool b) { autoPersistFavorites.store(b); }

    void setFavMask(uint32_t m) { favMask.store(m & ((1u << kNumEffects) - 1u)); }
    uint32_t getFavMask() const { return favMask.load(); }
    bool isEffectFavorite(int eff) const {
        return (eff >= 0 && eff < kNumEffects) && ((favMask.load() & (1u << eff)) != 0u);
    }
    void toggleEffectFavorite(int eff) {
        if (eff < 0 || eff >= kNumEffects) return;
        uint32_t bit = 1u << eff;
        uint32_t cur = favMask.load();
        while (!favMask.compare_exchange_weak(cur, cur ^ bit)) {}
        if (autoPersistFavorites.load()) saveFavorites();
    }

    void getLiveScopePeaks(int numBins, std::vector<float>& outPeaks) const {
        outPeaks.assign(static_cast<size_t>(std::max(0, numBins)), 0.0f);
        if (numBins <= 0) return;
        int wPos = liveScopePos.load();
        for (int b = 0; b < numBins; ++b) {
            int ringIdx = (wPos - kLiveScopeBins + (b * kLiveScopeBins) / numBins);
            ringIdx = ((ringIdx % kLiveScopeBins) + kLiveScopeBins) % kLiveScopeBins;
            float pk = liveScopeBins[static_cast<size_t>(ringIdx)].load();
            outPeaks[static_cast<size_t>(b)] = std::pow(std::clamp(pk * 1.45f, 0.0f, 1.0f), 0.85f);
        }
    }

    bool normalizeCapture(float targetPeak = 0.89125f) {
        WinLockGuard lock(dataMutex);
        size_t total = capturedFrames.load();
        if (total == 0 || capL.size() < total) return false;
        float pk = 0.0f;
        for (size_t i = 0; i < total; ++i) {
            pk = std::max(pk, std::max(std::abs(capL[i]), std::abs(capR[i])));
        }
        if (pk < 1e-4f) return false;
        float sc = std::clamp(targetPeak / pk, 0.05f, 24.0f);
        for (size_t i = 0; i < total; ++i) {
            capL[i] *= sc;
            capR[i] *= sc;
        }
        rebuildDryOverviewLocked();
        renderAllLanesLocked();
        return true;
    }

    double trimLeadingSilence(float thresh = 0.015f) {
        WinLockGuard lock(dataMutex);
        double trimSec = trimLeadingSilenceLocked(thresh);
        if (trimSec > 0.0) {
            rebuildDryOverviewLocked();
            renderAllLanesLocked();
        }
        return trimSec;
    }

    double trimLeadingSilenceLocked(float thresh = 0.015f) {
        size_t total = capturedFrames.load();
        if (total < static_cast<size_t>(0.25 * sampleRate) || capL.size() < total) return 0.0;
        size_t firstAudible = total;
        for (size_t i = 0; i < total; ++i) {
            float v = std::max(std::abs(capL[i]), (i < capR.size()) ? std::abs(capR[i]) : 0.0f);
            if (v >= thresh) { firstAudible = i; break; }
        }
        if (firstAudible >= total) return 0.0;
        size_t preRoll = static_cast<size_t>(0.04 * sampleRate);
        size_t trimFrames = (firstAudible > preRoll) ? (firstAudible - preRoll) : 0u;
        if (trimFrames < static_cast<size_t>(0.10 * sampleRate)) return 0.0;
        double trimSec = static_cast<double>(trimFrames) / sampleRate;
        size_t remain = total - trimFrames;
        for (size_t i = 0; i < remain; ++i) {
            capL[i] = capL[i + trimFrames];
            capR[i] = capR[i + trimFrames];
        }
        std::fill(capL.begin() + static_cast<std::ptrdiff_t>(remain), capL.end(), 0.0f);
        std::fill(capR.begin() + static_cast<std::ptrdiff_t>(remain), capR.end(), 0.0f);
        capturedFrames.store(remain);
        double newDur = static_cast<double>(remain) / sampleRate;
        undoStack.push_back(regions);
        redoStack.clear();
        std::vector<PaintRegion> shifted;
        shifted.reserve(regions.size());
        for (auto r : regions) {
            r.startSec -= trimSec;
            r.endSec   -= trimSec;
            if (r.endSec <= 0.04) continue;
            r.startSec = std::clamp(r.startSec, 0.0, std::max(0.0, newDur - 0.04));
            r.endSec   = std::clamp(r.endSec, r.startSec + 0.04, newDur);
            shifted.push_back(r);
        }
        regions = std::move(shifted);
        playhead.store(0);
        stopAudition();
        return trimSec;
    }

    EffectParams getDefaultParams(int eff) const {
        WinLockGuard lock(dataMutex);
        if (eff >= 0 && eff < kNumEffects) return defaultParams[eff];
        return EffectParams{};
    }

    void setAutoCaptureOnPlay(bool a) { autoCaptureOnPlay.store(a); }
    bool isAutoCaptureOnPlay() const { return autoCaptureOnPlay.load(); }
    bool isListenArmed() const { return listenArmed.load() && !capturing.load(); }
    bool isHostTransportSeen() const { return hostTransportSeen.load(); }
    void setListenArmed(bool a) { listenArmed.store(a); }

    void toggleListen(bool directIfStandalone = true) {
        if (capturing.load()) {
            stopCapture();
            listenArmed.store(false);
            return;
        }
        if (autoCaptureOnPlay.load() && (hostTransportSeen.load() || !directIfStandalone)) {
            listenArmed.store(!listenArmed.load());
        } else {
            listenArmed.store(false);
            startCapture();
        }
    }

    bool consumePendingFinalizeCapture() {
        if (pendingFinalizeCapture.exchange(false)) {
            WinLockGuard lock(dataMutex);
            (void)trimLeadingSilenceLocked(0.010f);
            rebuildDryOverviewLocked();
            renderAllLanesLocked();
            return true;
        }
        return false;
    }

    float getLiveRmsL() const { return liveRmsL.load(); }
    float getLiveRmsR() const { return liveRmsR.load(); }
    float getLivePeakL() const { return livePeakL.load(); }
    float getLivePeakR() const { return livePeakR.load(); }
    bool  isClipped() const { return clipHoldCount.load() > 0; }
    void  resetClip() { clipHoldCount.store(0); livePeakL.store(0.0f); livePeakR.store(0.0f); }

    void setCaptureStartBar(int bar) { captureStartBar.store(std::max(1, bar)); }
    int getCaptureStartBar() const { return captureStartBar.load(); }

    void updateHostContext(double hostBpm, bool hasBpm, double projectTimeMusic, bool hasTimeMusic, bool hostPlaying) {
        if (hasBpm || hasTimeMusic || hostPlaying) hostTransportSeen.store(true);
        bool prevHost = lastHostPlaying.load();
        if (syncHostBpm.load() && hasBpm && hostBpm >= 40.0 && hostBpm <= 240.0) {
            double prevB = bpm.exchange(hostBpm);
            if (std::abs(hostBpm - prevB) > 0.15 && capturedFrames.load() > 0) {
                pendingBpmRender.store(true);
            }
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
        if (autoCaptureOnPlay.load()) {
            if (!hostPlaying && prevHost && capturing.load() && autoCapStarted.load()) {
                capturing.store(false);
                autoCapStarted.store(false);
                if (capturedFrames.load() > 0) {
                    listenArmed.store(false);
                    pendingFinalizeCapture.store(true);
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
        dryOverviewR.clear();
        dryPartOverview.clear();
        wetSumOverview.clear();
        unityMixOverview.clear();
        for (int i = 0; i < kNumEffects; ++i) {
            laneL[i].clear();
            laneR[i].clear();
            wetOverview[i].clear();
            wetOverviewR[i].clear();
        }
        auditioning.store(false);
        playing.store(false);
        autoCapStarted.store(false);
        listenArmed.store(false);
        capturing.store(true);
    }

    void stopCapture() {
        capturing.store(false);
        autoCapStarted.store(false);
        listenArmed.store(false);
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

    bool getAuditionSpanSec(double& outS0, double& outS1, bool& outLoop) const {
        if (!auditioning.load() || sampleRate <= 1.0) return false;
        outS0 = static_cast<double>(audStart) / sampleRate;
        outS1 = static_cast<double>(audEnd) / sampleRate;
        outLoop = auditionLoop.load();
        return outS1 > outS0;
    }

    void stopAudition() {
        auditioning.store(false);
        auditionLoop.store(false);
    }

    bool scrubAtSec(double sec, double spanSec = 0.22) {
        size_t total = capturedFrames.load();
        if (total == 0 || sampleRate <= 1.0) return false;
        double dur = static_cast<double>(total) / sampleRate;
        double t0 = std::clamp(sec - 0.02, 0.0, std::max(0.0, dur - 0.05));
        double t1 = std::clamp(t0 + std::clamp(spanSec, 0.06, 0.65), t0 + 0.04, dur);
        audStart = static_cast<size_t>(t0 * sampleRate);
        audEnd   = static_cast<size_t>(t1 * sampleRate);
        if (audEnd <= audStart) return false;
        audEffect = -1;
        playhead.store(audStart);
        playing.store(false);
        capturing.store(false);
        auditionLoop.store(false);
        auditioning.store(true);
        return true;
    }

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
                if (++qCount >= quietRunNeeded) { leftB += static_cast<size_t>(quietRunNeeded - 1); break; }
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
                if (++qCount >= quietRunNeeded) { rightB -= static_cast<size_t>(quietRunNeeded - 1); break; }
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

    float pumpGainForFrame(size_t frame) const {
        int pMode = std::clamp(pumpMode.load(), 0, 3);
        float pDepth = std::clamp(pumpDepth.load(), 0.0f, 1.0f);
        if (pMode <= 0 || pDepth <= 0.01f) return 1.0f;
        double mult = (pMode == 1) ? 1.0 : ((pMode == 2) ? 2.0 : 4.0);
        double beatSec = 60.0 / std::max(40.0, bpm.load());
        double cycSamp = std::max(64.0, (beatSec / mult) * sampleRate);
        double phase = std::fmod(static_cast<double>(frame), cycSamp) / cycSamp;
        return 1.0f - pDepth * 0.84f * static_cast<float>(std::exp(-phase * 5.2));
    }

    void applyMacroToneSample(float& l, float& r, float toneVal,
                              Biquad& loL, Biquad& loR, Biquad& hiL, Biquad& hiR,
                              double& lastTone, double& lastSr) const {
        if (std::abs(toneVal) < 0.01f) return;
        if (std::abs(static_cast<double>(toneVal) - lastTone) > 0.005 || std::abs(sampleRate - lastSr) > 1.0) {
            loL.setLowShelf(sampleRate, 380.0, -static_cast<double>(toneVal) * 5.5);
            loR.b0 = loL.b0; loR.b1 = loL.b1; loR.b2 = loL.b2; loR.a1 = loL.a1; loR.a2 = loL.a2;
            hiL.setHighShelf(sampleRate, 2800.0, static_cast<double>(toneVal) * 6.0);
            hiR.b0 = hiL.b0; hiR.b1 = hiL.b1; hiR.b2 = hiL.b2; hiR.a1 = hiL.a1; hiR.a2 = hiL.a2;
            lastTone = static_cast<double>(toneVal);
            lastSr = sampleRate;
        }
        l = hiL.process(loL.process(l));
        r = hiR.process(loR.process(r));
    }

    void processLiveFxBlock(const float* inL, const float* srcR, float* outL, float* outR, int numSamples,
                            float wetScale, float dryScale, float outTrim, float toneVal, float& outPreClip) {
        if (liveState.dlyL.empty()) liveState.init(sampleRate);
        int eff = std::clamp(liveEffectId.load(), 0, kNumEffects - 1);
        EffectParams p = liveDefaultParams[eff];
        {
            WinTryLock dlock(dataMutex);
            if (dlock.owns_lock()) p = defaultParams[eff];
        }
        if (liveState.lastEff != eff) {
            liveState.lastEff = eff;
            liveState.bpL.reset(); liveState.bpR.reset();
            liveState.hpL.reset(); liveState.hpR.reset();
            liveState.lpL.reset(); liveState.lpR.reset();
            if (eff == kPhone) {
                liveState.hpL.setHighPass(sampleRate, 340.0); liveState.hpR = liveState.hpL;
                liveState.lpL.setLowPass(sampleRate, 2700.0); liveState.lpR = liveState.lpL;
            } else if (eff == kFormant) {
                double fFc = 550.0 + p.knob1 * 1800.0;
                liveState.bpL.setBandPass(sampleRate, fFc, 2.8); liveState.bpR = liveState.bpL;
            } else if (eff == kAirDeEss) {
                liveState.hpL.setHighPass(sampleRate, 5600.0); liveState.hpR = liveState.hpL;
                liveState.lpL.setHighShelf(sampleRate, 8800.0, 6.0); liveState.lpR = liveState.lpL;
            }
        }
        double curBpm = std::max(40.0, bpm.load());
        double beatSec = 60.0 / curBpm;
        bool byp = bypassAll.load();
        float blockMax = 0.0f;
        float lvl = std::clamp(p.level, 0.0f, 1.5f);

        auto pushCombVerb = [&](float xL, float xR, float fb, float damp, float& vL, float& vR) {
            float sL = 0.0f, sR = 0.0f;
            for (int c = 0; c < 4; ++c) {
                size_t ci = liveState.combIdx[c];
                size_t len = kLiveCombLens[c];
                float oL = liveState.combL[c][ci];
                float oR = liveState.combR[c][(ci + 73u) % len];
                liveState.combL[c][ci] = xL + oL * fb * (1.0f - damp * 0.28f);
                liveState.combR[c][ci] = xR + oR * fb * (1.0f - damp * 0.28f);
                liveState.combIdx[c] = (ci + 1u) % len;
                sL += oL * 0.28f;
                sR += oR * 0.28f;
            }
            vL = sL; vR = sR;
        };

        auto readPitchGrain = [&](double ratio, float& pL, float& pR) {
            size_t grLen = 2048u;
            double step = (1.0 - ratio) / static_cast<double>(grLen);
            liveState.grainPh = std::fmod(liveState.grainPh + step + 2.0, 1.0);
            double phA = liveState.grainPh;
            double phB = std::fmod(phA + 0.5, 1.0);
            auto readTap = [&](double ph, float& tL, float& tR) {
                double d = ph * static_cast<double>(grLen);
                size_t i0 = (liveState.grW + kLiveGrMask + 1u - static_cast<size_t>(d)) & kLiveGrMask;
                size_t i1 = (i0 + kLiveGrMask) & kLiveGrMask;
                float frac = static_cast<float>(d - std::floor(d));
                float w = 0.5f * (1.0f - static_cast<float>(std::cos(2.0 * kPi * ph)));
                tL = (liveState.grL[i0] * (1.0f - frac) + liveState.grL[i1] * frac) * w;
                tR = (liveState.grR[i0] * (1.0f - frac) + liveState.grR[i1] * frac) * w;
            };
            float aL = 0.0f, aR = 0.0f, bL = 0.0f, bR = 0.0f;
            readTap(phA, aL, aR);
            readTap(phB, bL, bR);
            pL = aL + bL; pR = aR + bR;
        };

        for (int i = 0; i < numSamples; ++i) {
            float xL = inL[i], xR = srcR[i];
            blockMax = std::max(blockMax, std::max(std::abs(xL), std::abs(xR)));
            liveState.dlyL[liveState.dlyW] = xL;
            liveState.dlyR[liveState.dlyW] = xR;
            liveState.grL[liveState.grW] = xL;
            liveState.grR[liveState.grW] = xR;

            float wetL = 0.0f, wetR = 0.0f;
            float dGain = dryScale;

            if (!byp) {
                if (eff == kBackverb || eff == kFreeze || eff == kShimmer) {
                    float fb = (eff == kFreeze) ? 0.90f : (0.58f + p.knob1 * 0.30f);
                    float vL = 0.0f, vR = 0.0f;
                    float inSumL = xL, inSumR = xR;
                    if (eff == kShimmer) {
                        float upL = 0.0f, upR = 0.0f;
                        readPitchGrain(2.0, upL, upR);
                        inSumL = xL * 0.4f + upL * 0.75f;
                        inSumR = xR * 0.4f + upR * 0.75f;
                    }
                    pushCombVerb(inSumL, inSumR, fb, p.knob2, vL, vR);
                    wetL = vL * (0.7f + p.knob2 * 0.5f);
                    wetR = vR * (0.7f + p.knob2 * 0.5f);
                } else if (eff == kThrowVox || eff == kSlapback) {
                    double beatMult = (eff == kThrowVox) ? kThrowTimes[std::clamp(p.dropA, 0, 6)].beatsOrMult : 0.22;
                    size_t tapL = std::clamp<size_t>(static_cast<size_t>(beatSec * beatMult * sampleRate), 64u, kLiveDlyMask - 64u);
                    size_t tapR = std::clamp<size_t>(static_cast<size_t>(static_cast<double>(tapL) * (eff == kThrowVox ? 1.5 : 1.18)), 64u, kLiveDlyMask - 64u);
                    float dL = liveState.dlyL[(liveState.dlyW + kLiveDlyMask + 1u - tapL) & kLiveDlyMask];
                    float dR = liveState.dlyR[(liveState.dlyW + kLiveDlyMask + 1u - tapR) & kLiveDlyMask];
                    float fb = (eff == kThrowVox) ? (0.30f + p.knob1 * 0.52f) : (0.14f + p.knob1 * 0.25f);
                    liveState.dlyL[liveState.dlyW] = xL + dR * fb;
                    liveState.dlyR[liveState.dlyW] = xR + dL * fb;
                    float vL = 0.0f, vR = 0.0f;
                    pushCombVerb(dL * 0.5f, dR * 0.5f, 0.58f, 0.4f, vL, vR);
                    wetL = dL * 0.72f + vL * p.knob3 * 0.55f;
                    wetR = dR * 0.72f + vR * p.knob3 * 0.55f;
                } else if (eff == kDeepVox || eff == kHighVox || eff == kSubDrop || eff == kDoubler || eff == kPrism || eff == kHarmony || eff == kRise) {
                    double semi = (eff == kDeepVox) ? std::round(-3.0 - p.knob1 * 12.0) : ((eff == kHighVox) ? evalHighVoxSemitones(p.knob1) : ((eff == kSubDrop) ? -12.0 : ((eff == kHarmony || eff == kPrism) ? 7.0 : 0.15)));
                    if (eff == kRise) {
                        liveState.ph1 = std::fmod(liveState.ph1 + (1.0 / (beatSec * 2.0 * sampleRate)), 1.0);
                        semi = 1.0 + liveState.ph1 * 11.0;
                    }
                    double ratio = std::pow(2.0, semi / 12.0);
                    float gL = 0.0f, gR = 0.0f;
                    readPitchGrain(ratio, gL, gR);
                    if (eff == kSubDrop) {
                        double subF = 55.0 + p.knob1 * 40.0;
                        liveState.ph2 = std::fmod(liveState.ph2 + subF / sampleRate, 1.0);
                        float det = std::max(std::abs(xL), std::abs(xR));
                        liveState.envF = (det > liveState.envF) ? (liveState.envF * 0.85f + det * 0.15f) : (liveState.envF * 0.9992f + det * 0.0008f);
                        float subS = static_cast<float>(std::sin(2.0 * kPi * liveState.ph2)) * liveState.envF * 1.4f;
                        wetL = gL * 0.65f + subS;
                        wetR = gR * 0.65f + subS;
                    } else if (eff == kDoubler) {
                        size_t d1 = static_cast<size_t>(0.014 * sampleRate);
                        size_t d2 = static_cast<size_t>(0.023 * sampleRate);
                        wetL = liveState.dlyL[(liveState.dlyW + kLiveDlyMask + 1u - d1) & kLiveDlyMask] * 0.78f + gL * 0.35f;
                        wetR = liveState.dlyR[(liveState.dlyW + kLiveDlyMask + 1u - d2) & kLiveDlyMask] * 0.78f + gR * 0.35f;
                    } else if (eff == kDeepVox) {
                        float monoG = 0.5f * (gL + gR);
                        float satG = std::tanh(monoG * (1.25f + p.knob3 * 2.0f));
                        wetL = satG * 1.05f;
                        wetR = satG * 1.05f;
                    } else {
                        wetL = gL * (0.85f + p.knob1 * 0.35f);
                        wetR = gR * (0.85f + p.knob1 * 0.35f);
                    }
                } else if (eff == kStutterVox || eff == kGlitch) {
                    size_t slice = std::max<size_t>(512u, static_cast<size_t>((beatSec / 4.0) * sampleRate));
                    size_t rPos = (liveState.liveFrame % slice);
                    size_t srcIdx = (liveState.stutterHoldIdx + rPos) & kLiveDlyMask;
                    if (rPos == 0) liveState.stutterHoldIdx = (liveState.dlyW + kLiveDlyMask + 1u - slice) & kLiveDlyMask;
                    wetL = liveState.dlyL[srcIdx] * 0.85f;
                    wetR = liveState.dlyR[srcIdx] * 0.85f;
                    dGain *= 0.25f;
                } else if (eff == kChop || eff == kPanning || eff == kOrbit8D || eff == kJetSweep) {
                    double rHz = (1.0 / std::max(0.1, beatSec)) * 2.0;
                    liveState.ph1 = std::fmod(liveState.ph1 + rHz / sampleRate, 1.0);
                    if (eff == kChop) {
                        float gate = (liveState.ph1 < (0.35 + p.knob1 * 0.4)) ? 1.0f : (0.12f * (1.0f - p.knob2));
                        wetL = xL * gate; wetR = xR * gate;
                        dGain = 0.0f;
                    } else if (eff == kPanning || eff == kOrbit8D) {
                        double pan = 0.5 + 0.5 * std::sin(2.0 * kPi * liveState.ph1);
                        float gL = static_cast<float>(std::cos(pan * kPi * 0.5)) * 1.15f;
                        float gR = static_cast<float>(std::sin(pan * kPi * 0.5)) * 1.15f;
                        wetL = xL * gL; wetR = xR * gR;
                        dGain *= 0.15f;
                    } else { // kJetSweep
                        size_t flD = static_cast<size_t>((0.001 + 0.005 * (0.5 + 0.5 * std::sin(2.0 * kPi * liveState.ph1))) * sampleRate);
                        float fL = liveState.dlyL[(liveState.dlyW + kLiveDlyMask + 1u - flD) & kLiveDlyMask];
                        float fR = liveState.dlyR[(liveState.dlyW + kLiveDlyMask + 1u - flD) & kLiveDlyMask];
                        wetL = (xL + fL * (0.65f + p.knob1 * 0.3f)) * 0.72f;
                        wetR = (xR - fR * (0.65f + p.knob1 * 0.3f)) * 0.72f;
                        dGain *= 0.25f;
                    }
                } else if (eff == kPhone || eff == kDrive || eff == kFormant || eff == kAirDeEss || eff == kTapeStop) {
                    if (eff == kPhone) {
                        float bL = liveState.lpL.process(liveState.hpL.process(xL));
                        float bR = liveState.lpR.process(liveState.hpR.process(xR));
                        float sat = 1.6f + p.knob1 * 4.5f;
                        wetL = std::tanh(bL * sat) * 0.78f;
                        wetR = std::tanh(bR * sat) * 0.78f;
                        dGain *= 0.10f;
                    } else if (eff == kDrive) {
                        float drv = 1.5f + p.knob1 * 8.0f;
                        wetL = std::tanh(xL * drv) * 0.72f;
                        wetR = std::tanh(xR * drv) * 0.72f;
                        dGain *= 0.20f;
                    } else if (eff == kFormant) {
                        wetL = liveState.bpL.process(xL) * 2.2f;
                        wetR = liveState.bpR.process(xR) * 2.2f;
                        dGain *= 0.18f;
                    } else if (eff == kAirDeEss) {
                        float sL = liveState.hpL.process(xL);
                        float sR = liveState.hpR.process(xR);
                        float envD = std::max(std::abs(sL), std::abs(sR));
                        liveState.envF = (envD > liveState.envF) ? (liveState.envF * 0.9f + envD * 0.1f) : (liveState.envF * 0.995f + envD * 0.005f);
                        float cut = std::clamp((liveState.envF - 0.03f) * 6.0f, 0.0f, 1.0f) * p.knob2 * 0.65f;
                        wetL = liveState.lpL.process(xL - sL * cut);
                        wetR = liveState.lpR.process(xR - sR * cut);
                        dGain *= 0.10f;
                    } else { // kTapeStop live vibrato / drag drop
                        liveState.ph1 = std::fmod(liveState.ph1 + (1.0 / (beatSec * sampleRate)), 1.0);
                        size_t drag = static_cast<size_t>(liveState.ph1 * 0.045 * sampleRate);
                        wetL = liveState.dlyL[(liveState.dlyW + kLiveDlyMask + 1u - drag) & kLiveDlyMask];
                        wetR = liveState.dlyR[(liveState.dlyW + kLiveDlyMask + 1u - drag) & kLiveDlyMask];
                        dGain *= 0.15f;
                    }
                } else if (eff == kWarp) {
                    int mKey = musicalKey.load();
                    int mScale = musicalScale.load();
                    int st1 = 4, st2 = 7, st3 = -12;
                    resolveScaleChordIntervals(std::max(1, mScale), std::clamp(p.dropA, 0, 3), st1, st2, st3);
                    int rootMidi = 48 + mKey;
                    double n0 = 440.0 * std::pow(2.0, (rootMidi - 69) / 12.0);
                    double n1 = 440.0 * std::pow(2.0, (rootMidi + st1 - 69) / 12.0);
                    double n2 = 440.0 * std::pow(2.0, (rootMidi + st2 - 69) / 12.0);
                    liveState.ph1 = std::fmod(liveState.ph1 + n0 / sampleRate, 1.0);
                    liveState.ph2 = std::fmod(liveState.ph2 + n1 / sampleRate, 1.0);
                    liveState.ph3 = std::fmod(liveState.ph3 + n2 / sampleRate, 1.0);
                    float cSaw = static_cast<float>((2.0 * liveState.ph1 - 1.0) + (2.0 * liveState.ph2 - 1.0) + (2.0 * liveState.ph3 - 1.0)) * 0.33f;
                    wetL = xL * cSaw * 1.45f;
                    wetR = xR * cSaw * 1.45f;
                    dGain *= 0.15f;
                }
            }

            float pG = pumpGainForFrame(liveState.liveFrame);
            float wW = wetWidth.load();
            float adjWetL = wetL, adjWetR = wetR;
            applyWetStereoWidth(adjWetL, adjWetR, wW);
            float l = byp ? xL : ((xL * dGain + adjWetL * lvl * wetScale * pG) * outTrim);
            float r = byp ? xR : ((xR * dGain + adjWetR * lvl * wetScale * pG) * outTrim);
            if (!byp) {
                applyMacroToneSample(l, r, toneVal,
                                     liveState.tiltLoL, liveState.tiltLoR,
                                     liveState.tiltHiL, liveState.tiltHiR,
                                     liveState.lastTone, liveState.lastSr);
            }
            outPreClip = std::max(outPreClip, std::max(std::abs(l), std::abs(r)));
            liveSafetyLimit(l, r);
            outL[i] = l;
            outR[i] = r;

            liveState.dlyW = (liveState.dlyW + 1u) & kLiveDlyMask;
            liveState.grW  = (liveState.grW + 1u) & kLiveGrMask;
            ++liveState.liveFrame;
        }
        int sp = liveScopePos.load();
        liveScopeBins[static_cast<size_t>(sp)].store(blockMax);
        liveScopePos.store((sp + 1) % kLiveScopeBins);
    }

    void processAudio(const float* inL, const float* inR, float* outL, float* outR, int numSamples,
                      const float* scL = nullptr, const float* scR = nullptr) {
        if (numSamples <= 0 || !inL || !outL || !outR) return;
        const float* srcR = inR ? inR : inL;
        const float* srcScR = (scL && scR) ? scR : scL;
        float wetScale = masterWetMix.load();
        float dryScale = masterDryGain.load();
        float outTrim  = getMasterOutTrimLin();
        float toneVal  = macroTone.load();
        float wWidth   = wetWidth.load();
        float scDepth  = std::clamp(pumpDepth.load() * 1.15f, 0.20f, 0.92f);
        float scAtt = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.002 * sampleRate)));
        float scRel = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.140 * sampleRate)));
        auto nextSidechainDuck = [&](int idx) -> float {
            if (!scL) { extScEnv *= scRel; return 1.0f; }
            float v = std::max(std::abs(scL[idx]), std::abs(srcScR[idx]));
            extScEnv = (v > extScEnv) ? (scAtt * extScEnv + (1.0f - scAtt) * v)
                                      : (scRel * extScEnv + (1.0f - scRel) * v);
            if (extScEnv <= 0.003f) return 1.0f;
            float envNorm = std::clamp((extScEnv - 0.003f) * 3.2f, 0.0f, 1.0f);
            return 1.0f - envNorm * scDepth;
        };

        auto finishMeters = [&](float preClipMax) {
            extScLevel.store(scL ? extScEnv : 0.0f);
            double sL = 0.0, sR = 0.0, dotLR = 0.0;
            float pL = 0.0f, pR = 0.0f;
            for (int i = 0; i < numSamples; ++i) {
                float al = std::abs(outL[i]), ar = std::abs(outR[i]);
                if (al > pL) pL = al;
                if (ar > pR) pR = ar;
                sL += outL[i] * outL[i];
                sR += outR[i] * outR[i];
                dotLR += static_cast<double>(outL[i]) * static_cast<double>(outR[i]);
            }
            float rL = static_cast<float>(std::sqrt(sL / numSamples));
            float rR = static_cast<float>(std::sqrt(sR / numSamples));
            float oldL = liveRmsL.load(), oldR = liveRmsR.load();
            liveRmsL.store(rL > oldL ? (oldL * 0.35f + rL * 0.65f) : (oldL * 0.86f + rL * 0.14f));
            liveRmsR.store(rR > oldR ? (oldR * 0.35f + rR * 0.65f) : (oldR * 0.86f + rR * 0.14f));
            float opL = livePeakL.load(), opR = livePeakR.load();
            livePeakL.store(pL > opL ? pL : (opL * 0.94f + pL * 0.06f));
            livePeakR.store(pR > opR ? pR : (opR * 0.94f + pR * 0.06f));
            double corrDen = std::sqrt(sL * sR);
            float rawCorr = (corrDen > 1e-6) ? static_cast<float>(std::clamp(dotLR / corrDen, -1.0, 1.0)) : 1.0f;
            float prevC = livePhaseCorr.load();
            livePhaseCorr.store(prevC * 0.78f + rawCorr * 0.22f);
            if (preClipMax >= 0.995f) {
                clipHoldCount.store(90);
            } else {
                int c = clipHoldCount.load();
                if (c > 0) clipHoldCount.store(c - 1);
            }
        };

        if (!capturing.load() && autoCaptureOnPlay.load() && listenArmed.load() &&
            lastHostPlaying.load() && !capL.empty() && !playing.load() && !auditioning.load()) {
            float inPeak = 0.0f;
            for (int i = 0; i < numSamples; ++i) {
                float a = std::max(std::abs(inL[i]), std::abs(srcR[i]));
                if (a > inPeak) inPeak = a;
            }
            if (inPeak >= 0.0045f) {
                WinTryLock dlock(dataMutex);
                if (dlock.owns_lock()) {
                    double hm = lastHostMusic.load();
                    if (hm >= 0.0) {
                        double preSec = static_cast<double>(std::min<size_t>(listenPreCount, kListenPreRollFrames)) / std::max(8000.0, sampleRate);
                        double adjHm = std::max(0.0, hm - preSec * (bpm.load() / 60.0));
                        captureStartBar.store(std::max(1, static_cast<int>(std::floor(adjHm / 4.0)) + 1));
                    }
                    size_t preMax = std::min<size_t>(maxFrames / 4, std::min<size_t>(listenPreCount, static_cast<size_t>(0.085 * sampleRate)));
                    size_t bufSz = listenPreL.size();
                    size_t preN = (bufSz >= kListenPreRollFrames) ? preMax : 0u;
                    if (preN > 0) {
                        size_t startIdx = (listenPreW + bufSz - preN) % bufSz;
                        for (size_t k = 0; k < preN; ++k) {
                            size_t ri = (startIdx + k) % bufSz;
                            capL[k] = listenPreL[ri];
                            capR[k] = listenPreR[ri];
                        }
                    }
                    capturedFrames.store(preN);
                    playhead.store(preN);
                    regions.clear();
                    undoStack.clear();
                    redoStack.clear();
                    selectedRegionId.store(-1);
                    dryOverview.clear();
                    dryOverviewR.clear();
                    dryPartOverview.clear();
                    wetSumOverview.clear();
                    unityMixOverview.clear();
                    for (int e = 0; e < kNumEffects; ++e) {
                        laneL[e].clear();
                        laneR[e].clear();
                        wetOverview[e].clear();
                        wetOverviewR[e].clear();
                    }
                    autoCapStarted.store(true);
                    capturing.store(true);
                }
            }
        }

        if (!capturing.load() && listenPreL.size() == kListenPreRollFrames) {
            for (int i = 0; i < numSamples; ++i) {
                listenPreL[listenPreW] = inL[i];
                listenPreR[listenPreW] = srcR[i];
                listenPreW = (listenPreW + 1u) % kListenPreRollFrames;
            }
            listenPreCount = std::min<size_t>(kListenPreRollFrames, listenPreCount + static_cast<size_t>(numSamples));
        }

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

        livePlayingActive.store(false);

        if (auditioning.load()) {
            livePlayingActive.store(true);
            size_t total = capturedFrames.load();
            WinTryLock lock(renderMutex);
            size_t pos = playhead.load();
            int eff = audEffect;
            bool byp = bypassAll.load();
            bool audLoop = auditionLoop.load();
            float xStep = 1.0f / static_cast<float>(std::max(1.0, 0.010 * sampleRate));
            if (snapBypassImmediate.exchange(false)) bypassEnv = byp ? 1.0f : 0.0f;
            if (triggerSlotFade.exchange(false))     slotXfade = 0.0f;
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
                float bTgt = byp ? 1.0f : 0.0f;
                if (bypassEnv < bTgt) bypassEnv = std::min(bTgt, bypassEnv + xStep);
                else if (bypassEnv > bTgt) bypassEnv = std::max(bTgt, bypassEnv - xStep);
                if (slotXfade < 1.0f) slotXfade = std::min(1.0f, slotXfade + xStep);

                float bypL = capL[pos], bypR = capR[pos];
                if (bypassEnv >= 0.9999f) {
                    outL[i] = bypL;
                    outR[i] = bypR;
                    ++pos;
                    continue;
                }
                float muteGain = (lock.owns_lock() && pos < dryMuteGain.size()) ? dryMuteGain[pos] : 1.0f;
                float l = capL[pos] * muteGain * dryScale;
                float r = capR[pos] * muteGain * dryScale;
                if (lock.owns_lock()) {
                    float pg = pumpGainForFrame(pos) * nextSidechainDuck(i);
                    float awL = 0.0f, awR = 0.0f;
                    if (eff >= 0 && eff < kNumEffects) {
                        if (pos < laneL[eff].size()) {
                            awL = laneL[eff][pos] * pg;
                            awR = laneR[eff][pos] * pg;
                        }
                    } else {
                        for (int e = 0; e < kNumEffects; ++e) {
                            if (pos < laneL[e].size()) {
                                awL += laneL[e][pos] * pg;
                                awR += laneR[e][pos] * pg;
                            }
                        }
                    }
                    applyWetStereoWidth(awL, awR, wWidth);
                    l += awL * wetScale * slotXfade;
                    r += awR * wetScale * slotXfade;
                } else {
                    (void)nextSidechainDuck(i);
                }
                l *= outTrim; r *= outTrim;
                applyMacroToneSample(l, r, toneVal,
                                     liveState.tiltLoL, liveState.tiltLoR,
                                     liveState.tiltHiL, liveState.tiltHiR,
                                     liveState.lastTone, liveState.lastSr);
                l = bypL + (1.0f - bypassEnv) * (l - bypL);
                r = bypR + (1.0f - bypassEnv) * (r - bypR);
                preClip = std::max(preClip, std::max(std::abs(l), std::abs(r)));
                liveSafetyLimit(l, r);
                outL[i] = l;
                outR[i] = r;
                ++pos;
            }
            playhead.store(pos);
            finishMeters(preClip);
            return;
        }

        if (playing.load()) {
            livePlayingActive.store(true);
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
            float xStep = 1.0f / static_cast<float>(std::max(1.0, 0.010 * sampleRate));
            if (snapBypassImmediate.exchange(false)) bypassEnv = byp ? 1.0f : 0.0f;
            if (triggerSlotFade.exchange(false))     slotXfade = 0.0f;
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
                float bTgt = byp ? 1.0f : 0.0f;
                if (bypassEnv < bTgt) bypassEnv = std::min(bTgt, bypassEnv + xStep);
                else if (bypassEnv > bTgt) bypassEnv = std::max(bTgt, bypassEnv - xStep);
                if (slotXfade < 1.0f) slotXfade = std::min(1.0f, slotXfade + xStep);

                float bypL = withSong ? inL[i] : capL[pos];
                float bypR = withSong ? srcR[i] : capR[pos];
                if (bypassEnv >= 0.9999f) {
                    outL[i] = bypL;
                    outR[i] = bypR;
                    ++pos;
                    continue;
                }
                float muteGain = (lock.owns_lock() && solo < 0 && pos < dryMuteGain.size()) ? dryMuteGain[pos] : 1.0f;
                float dryL = withSong ? (inL[i] * muteGain * dryScale) : (capL[pos] * muteGain * dryScale);
                float dryR = withSong ? (srcR[i] * muteGain * dryScale) : (capR[pos] * muteGain * dryScale);
                float wL = 0.0f, wR = 0.0f;
                if (lock.owns_lock()) {
                    float pg = pumpGainForFrame(pos) * nextSidechainDuck(i);
                    for (int e = 0; e < kNumEffects; ++e) {
                        if (solo >= 0 && solo != e) continue;
                        if (pos < laneL[e].size()) {
                            wL += laneL[e][pos] * pg;
                            wR += laneR[e][pos] * pg;
                        }
                    }
                    applyWetStereoWidth(wL, wR, wWidth);
                } else {
                    (void)nextSidechainDuck(i);
                }
                float l = (dryL + wL * wetScale * slotXfade) * outTrim;
                float r = (dryR + wR * wetScale * slotXfade) * outTrim;
                applyMacroToneSample(l, r, toneVal,
                                     liveState.tiltLoL, liveState.tiltLoR,
                                     liveState.tiltHiL, liveState.tiltHiR,
                                     liveState.lastTone, liveState.lastSr);
                l = bypL + (1.0f - bypassEnv) * (l - bypL);
                r = bypR + (1.0f - bypassEnv) * (r - bypR);
                preClip = std::max(preClip, std::max(std::abs(l), std::abs(r)));
                liveSafetyLimit(l, r);
                outL[i] = l;
                outR[i] = r;
                ++pos;
            }
            playhead.store(pos);
            finishMeters(preClip);
            return;
        }

        // Even when host plays DAW timeline without internal audition button, mix live wet lanes when synced!
        if (lastHostPlaying.load() && followHostTransport.load() && capturedFrames.load() > 0 && !liveFxEnabled.load()) {
            livePlayingActive.store(true);
            size_t total = capturedFrames.load();
            size_t pos = playhead.load();
            bool byp = bypassAll.load();
            float xStep = 1.0f / static_cast<float>(std::max(1.0, 0.010 * sampleRate));
            if (snapBypassImmediate.exchange(false)) bypassEnv = byp ? 1.0f : 0.0f;
            if (triggerSlotFade.exchange(false))     slotXfade = 0.0f;
            WinTryLock lock(renderMutex);
            float preClip = 0.0f;
            for (int i = 0; i < numSamples; ++i) {
                float bTgt = byp ? 1.0f : 0.0f;
                if (bypassEnv < bTgt) bypassEnv = std::min(bTgt, bypassEnv + xStep);
                else if (bypassEnv > bTgt) bypassEnv = std::max(bTgt, bypassEnv - xStep);
                if (slotXfade < 1.0f) slotXfade = std::min(1.0f, slotXfade + xStep);

                float bypL = inL[i], bypR = srcR[i];
                float l = bypL, r = bypR;
                if (bypassEnv < 0.9999f && lock.owns_lock() && pos < total) {
                    float mg = (pos < dryMuteGain.size()) ? dryMuteGain[pos] : 1.0f;
                    l *= mg * dryScale; r *= mg * dryScale;
                    float pg = pumpGainForFrame(pos) * nextSidechainDuck(i);
                    float wL = 0.0f, wR = 0.0f;
                    for (int e = 0; e < kNumEffects; ++e) {
                        if (pos < laneL[e].size()) { wL += laneL[e][pos] * pg; wR += laneR[e][pos] * pg; }
                    }
                    applyWetStereoWidth(wL, wR, wWidth);
                    l = (l + wL * wetScale * slotXfade) * outTrim;
                    r = (r + wR * wetScale * slotXfade) * outTrim;
                    applyMacroToneSample(l, r, toneVal,
                                         liveState.tiltLoL, liveState.tiltLoR,
                                         liveState.tiltHiL, liveState.tiltHiR,
                                         liveState.lastTone, liveState.lastSr);
                    l = bypL + (1.0f - bypassEnv) * (l - bypL);
                    r = bypR + (1.0f - bypassEnv) * (r - bypR);
                }
                preClip = std::max(preClip, std::max(std::abs(l), std::abs(r)));
                liveSafetyLimit(l, r);
                outL[i] = l;
                outR[i] = r;
                if (pos < total) ++pos;
            }
            playhead.store(pos);
            finishMeters(preClip);
            return;
        }

        if (liveFxEnabled.load()) {
            float preClip = 0.0f;
            processLiveFxBlock(inL, srcR, outL, outR, numSamples, wetScale, dryScale, outTrim, toneVal, preClip);
            finishMeters(preClip);
            return;
        }

        liveGrDb.store(liveGrDb.load() * 0.85f);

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

    void resizeRegionFades(int regionId, float fadeInMs, float fadeOutMs, bool reRender = true, bool async = false) {
        WinLockGuard lock(dataMutex);
        for (auto& r : regions) {
            if (r.id == regionId) {
                if (r.locked) return;
                float maxHalfMs = static_cast<float>((r.endSec - r.startSec) * 480.0);
                r.fadeInMs  = std::clamp(fadeInMs, 2.0f, std::max(8.0f, std::min(1500.0f, maxHalfMs)));
                r.fadeOutMs = std::clamp(fadeOutMs, 2.0f, std::max(8.0f, std::min(1500.0f, maxHalfMs)));
                if (reRender) { if (async) requestAsyncRender(); else renderAllLanesLocked(); }
                return;
            }
        }
    }

    void resizeRegion(int regionId, double newStartSec, double newEndSec, bool reRender = true, bool async = false) {
        WinLockGuard lock(dataMutex);
        double maxDur = std::max(0.1, static_cast<double>(capturedFrames.load()) / sampleRate);
        for (auto& r : regions) {
            if (r.id == regionId) {
                if (r.locked) return;
                r.startSec = std::clamp(newStartSec, 0.0, maxDur - 0.04);
                r.endSec   = std::clamp(newEndSec, r.startSec + 0.04, maxDur);
                if (reRender) { if (async) requestAsyncRender(); else renderAllLanesLocked(); }
                return;
            }
        }
    }

    bool moveRegion(int regionId, double newStartSec, bool reRender = true, bool async = false) {
        WinLockGuard lock(dataMutex);
        double maxDur = std::max(0.1, static_cast<double>(capturedFrames.load()) / sampleRate);
        for (auto& r : regions) {
            if (r.id == regionId) {
                if (r.locked) return false;
                double span = std::max(0.04, r.endSec - r.startSec);
                double ns = std::clamp(newStartSec, 0.0, std::max(0.0, maxDur - span));
                r.startSec = ns;
                r.endSec = std::min(maxDur, ns + span);
                if (reRender) { if (async) requestAsyncRender(); else renderAllLanesLocked(); }
                return true;
            }
        }
        return false;
    }

    bool moveRegionGroup(const std::vector<std::pair<int, double>>& targets, bool reRender = true, bool async = false) {
        if (targets.empty()) return false;
        WinLockGuard lock(dataMutex);
        double maxDur = std::max(0.1, static_cast<double>(capturedFrames.load()) / sampleRate);
        bool moved = false;
        for (const auto& kv : targets) {
            for (auto& r : regions) {
                if (r.id == kv.first && !r.locked) {
                    double span = std::max(0.04, r.endSec - r.startSec);
                    double ns = std::clamp(kv.second, 0.0, std::max(0.0, maxDur - span));
                    r.startSec = ns;
                    r.endSec = std::min(maxDur, ns + span);
                    moved = true;
                    break;
                }
            }
        }
        if (moved && reRender) { if (async) requestAsyncRender(); else renderAllLanesLocked(); }
        return moved;
    }

    bool nudgeSelectedRegions(const std::vector<int>& ids, double deltaSec) {
        WinLockGuard lock(dataMutex);
        if (ids.empty() || std::abs(deltaSec) < 1e-6) return false;
        double maxDur = std::max(0.1, static_cast<double>(capturedFrames.load()) / sampleRate);
        bool anyMovable = false;
        for (const auto& r : regions) {
            if (!r.locked && std::find(ids.begin(), ids.end(), r.id) != ids.end()) {
                anyMovable = true;
                break;
            }
        }
        if (!anyMovable) return false;
        undoStack.push_back(regions);
        redoStack.clear();
        bool moved = false;
        for (auto& r : regions) {
            if (r.locked || std::find(ids.begin(), ids.end(), r.id) == ids.end()) continue;
            double span = std::max(0.04, r.endSec - r.startSec);
            double ns = std::clamp(r.startSec + deltaSec, 0.0, std::max(0.0, maxDur - span));
            if (std::abs(ns - r.startSec) > 1e-6) {
                r.startSec = ns;
                r.endSec = std::min(maxDur, ns + span);
                moved = true;
            }
        }
        if (moved) renderAllLanesLocked();
        else undoStack.pop_back();
        return moved;
    }

    int duplicateRegionAt(int regionId, double newStartSec) {
        WinLockGuard lock(dataMutex);
        double maxDur = static_cast<double>(capturedFrames.load()) / sampleRate;
        for (const auto& r : regions) {
            if (r.id == regionId) {
                double span = std::max(0.04, r.endSec - r.startSec);
                double ns = (maxDur > 0.1) ? std::clamp(newStartSec, 0.0, std::max(0.0, maxDur - span)) : std::max(0.0, newStartSec);
                double ne = (maxDur > 0.1) ? std::min(maxDur, ns + span) : (ns + span);
                undoStack.push_back(regions);
                redoStack.clear();
                PaintRegion copy = r;
                copy.id = nextRegionId++;
                copy.startSec = ns;
                copy.endSec = ne;
                copy.locked = false;
                regions.push_back(copy);
                selectedRegionId.store(copy.id);
                renderAllLanesLocked();
                return copy.id;
            }
        }
        return -1;
    }

    void setRegionGain(int regionId, float gain, bool reRender = true, bool async = false) {
        WinLockGuard lock(dataMutex);
        float g = std::clamp(gain, 0.0f, 1.5f);
        for (auto& r : regions) {
            if (r.id == regionId) {
                r.regionGain = g;
                if (reRender) { if (async) requestAsyncRender(); else renderAllLanesLocked(); }
                return;
            }
        }
    }

    void setRegionMix(int regionId, float mix01, bool reRender = true, bool async = false) {
        WinLockGuard lock(dataMutex);
        float m = std::clamp(mix01, 0.0f, 1.0f);
        for (auto& r : regions) {
            if (r.id == regionId) {
                r.regionMix = m;
                if (reRender) { if (async) requestAsyncRender(); else renderAllLanesLocked(); }
                return;
            }
        }
    }

    void batchSetRegionGain(const std::vector<int>& ids, float gain, bool reRender = true, bool async = false) {
        if (ids.empty()) return;
        WinLockGuard lock(dataMutex);
        float g = std::clamp(gain, 0.0f, 1.5f);
        bool touched = false;
        for (auto& r : regions) {
            if (std::find(ids.begin(), ids.end(), r.id) != ids.end()) {
                r.regionGain = g;
                touched = true;
            }
        }
        if (touched && reRender) { if (async) requestAsyncRender(); else renderAllLanesLocked(); }
    }

    void batchSetRegionMix(const std::vector<int>& ids, float mix01, bool reRender = true, bool async = false) {
        if (ids.empty()) return;
        WinLockGuard lock(dataMutex);
        float m = std::clamp(mix01, 0.0f, 1.0f);
        bool touched = false;
        for (auto& r : regions) {
            if (std::find(ids.begin(), ids.end(), r.id) != ids.end()) {
                r.regionMix = m;
                touched = true;
            }
        }
        if (touched && reRender) { if (async) requestAsyncRender(); else renderAllLanesLocked(); }
    }

    void batchUpdateMatchingRegionsParams(const std::vector<int>& ids, int effectId, const EffectParams& p,
                                          bool levelOnly = false, bool async = false) {
        if (ids.empty()) return;
        WinLockGuard lock(dataMutex);
        if (effectId >= 0 && effectId < kNumEffects) {
            defaultParams[effectId] = p;
            liveDefaultParams[effectId] = p;
        }
        bool touched = false;
        float clampedLvl = std::clamp(p.level, 0.0f, 1.5f);
        for (auto& r : regions) {
            if (std::find(ids.begin(), ids.end(), r.id) == ids.end()) continue;
            if (levelOnly) {
                r.params.level = clampedLvl;
                touched = true;
            } else if (r.effectId == effectId) {
                r.params = p;
                touched = true;
            }
        }
        if (touched) { if (async) requestAsyncRender(); else renderAllLanesLocked(); }
    }

    bool setRegionParallelBypass(int regionId, bool forceParallel, bool reRender = true) {
        WinLockGuard lock(dataMutex);
        for (auto& r : regions) {
            if (r.id == regionId) {
                undoStack.push_back(regions);
                redoStack.clear();
                r.parallelBypassChain = forceParallel;
                if (reRender) renderAllLanesLocked();
                return true;
            }
        }
        return false;
    }

    bool toggleRegionParallelBypass(int regionId) {
        WinLockGuard lock(dataMutex);
        for (auto& r : regions) {
            if (r.id == regionId) {
                undoStack.push_back(regions);
                redoStack.clear();
                r.parallelBypassChain = !r.parallelBypassChain;
                renderAllLanesLocked();
                return r.parallelBypassChain;
            }
        }
        return false;
    }

    bool setRegionKillDry(int regionId, bool killDryVal, bool reRender = true) {
        WinLockGuard lock(dataMutex);
        for (auto& r : regions) {
            if (r.id == regionId) {
                undoStack.push_back(regions);
                redoStack.clear();
                r.killDry = killDryVal;
                if (reRender) renderAllLanesLocked();
                return true;
            }
        }
        return false;
    }

    bool toggleRegionKillDry(int regionId) {
        WinLockGuard lock(dataMutex);
        for (auto& r : regions) {
            if (r.id == regionId) {
                undoStack.push_back(regions);
                redoStack.clear();
                r.killDry = !r.killDry;
                renderAllLanesLocked();
                return r.killDry;
            }
        }
        return false;
    }

    bool toggleRegionMute(int regionId) {
        WinLockGuard lock(dataMutex);
        for (auto& r : regions) {
            if (r.id == regionId) {
                undoStack.push_back(regions);
                redoStack.clear();
                r.muted = !r.muted;
                renderAllLanesLocked();
                return r.muted;
            }
        }
        return false;
    }

    bool toggleRegionLock(int regionId) {
        WinLockGuard lock(dataMutex);
        for (auto& r : regions) {
            if (r.id == regionId) {
                undoStack.push_back(regions);
                redoStack.clear();
                r.locked = !r.locked;
                return r.locked;
            }
        }
        return false;
    }

    bool setRegionEffect(int regionId, int newEffectId) {
        WinLockGuard lock(dataMutex);
        int eff = std::clamp(newEffectId, 0, kNumEffects - 1);
        for (auto& r : regions) {
            if (r.id == regionId) {
                if (r.locked) return false;
                undoStack.push_back(regions);
                redoStack.clear();
                r.effectId = eff;
                r.params = defaultParams[eff];
                renderAllLanesLocked();
                return true;
            }
        }
        return false;
    }

    int splitRegionAt(int regionId, double splitSec) {
        WinLockGuard lock(dataMutex);
        for (size_t i = 0; i < regions.size(); ++i) {
            auto& r = regions[i];
            if (r.id == regionId) {
                if (r.locked) return -1;
                if (splitSec <= r.startSec + 0.05 || splitSec >= r.endSec - 0.05) return -1;
                undoStack.push_back(regions);
                redoStack.clear();
                PaintRegion rightPart = r;
                rightPart.id = nextRegionId++;
                rightPart.startSec = splitSec;
                rightPart.fadeInMs = std::min(rightPart.fadeInMs, 16.0f);
                r.endSec = splitSec;
                r.fadeOutMs = std::min(r.fadeOutMs, 16.0f);
                regions.push_back(rightPart);
                selectedRegionId.store(rightPart.id);
                renderAllLanesLocked();
                return rightPart.id;
            }
        }
        return -1;
    }

    std::vector<int> splitRegionIntoWords(int regionId) {
        WinLockGuard lock(dataMutex);
        if (capturedFrames.load() == 0) return {};
        PaintRegion orig{};
        size_t origIdx = regions.size();
        for (size_t i = 0; i < regions.size(); ++i) {
            if (regions[i].id == regionId) { orig = regions[i]; origIdx = i; break; }
        }
        if (origIdx >= regions.size() || orig.locked) return {};
        std::vector<std::pair<double, double>> words;
        detectAllWordsLocked(words, false);
        std::vector<std::pair<double, double>> clipped;
        for (const auto& w : words) {
            double sa = std::max(orig.startSec, w.first);
            double sb = std::min(orig.endSec, w.second);
            if (sb - sa >= 0.08) clipped.emplace_back(sa, sb);
        }
        if (clipped.size() < 2) return {};
        undoStack.push_back(regions);
        redoStack.clear();
        regions.erase(regions.begin() + static_cast<std::ptrdiff_t>(origIdx));
        std::vector<int> outIds;
        for (const auto& sp : clipped) {
            PaintRegion nr = orig;
            nr.id = nextRegionId++;
            nr.startSec = sp.first;
            nr.endSec = sp.second;
            nr.fadeInMs = std::min(orig.fadeInMs, 20.0f);
            nr.fadeOutMs = std::min(orig.fadeOutMs, 24.0f);
            regions.push_back(nr);
            outIds.push_back(nr.id);
        }
        if (!outIds.empty()) selectedRegionId.store(outIds.front());
        renderAllLanesLocked();
        return outIds;
    }

    bool applyCopiedSettings(int regionId, int eff, const EffectParams& p, float gain, float finMs, float foutMs,
                             float mix01 = 1.0f, bool parallelBypass = false, bool killDryVal = false) {
        WinLockGuard lock(dataMutex);
        for (auto& r : regions) {
            if (r.id == regionId) {
                if (r.locked) return false;
                undoStack.push_back(regions);
                redoStack.clear();
                r.effectId = std::clamp(eff, 0, kNumEffects - 1);
                r.params = p;
                r.regionGain = std::clamp(gain, 0.0f, 1.5f);
                r.regionMix = std::clamp(mix01, 0.0f, 1.0f);
                r.parallelBypassChain = parallelBypass;
                r.killDry = killDryVal;
                r.fadeInMs = std::clamp(finMs, 2.0f, 1500.0f);
                r.fadeOutMs = std::clamp(foutMs, 2.0f, 1500.0f);
                renderAllLanesLocked();
                return true;
            }
        }
        return false;
    }

    void batchMuteRegions(const std::vector<int>& ids, bool muteVal) {
        if (ids.empty()) return;
        WinLockGuard lock(dataMutex);
        undoStack.push_back(regions);
        redoStack.clear();
        for (auto& r : regions) {
            if (std::find(ids.begin(), ids.end(), r.id) != ids.end()) r.muted = muteVal;
        }
        renderAllLanesLocked();
    }

    void batchLockRegions(const std::vector<int>& ids, bool lockVal) {
        if (ids.empty()) return;
        WinLockGuard lock(dataMutex);
        undoStack.push_back(regions);
        redoStack.clear();
        for (auto& r : regions) {
            if (std::find(ids.begin(), ids.end(), r.id) != ids.end()) r.locked = lockVal;
        }
    }

    void batchRemoveRegions(const std::vector<int>& ids) {
        if (ids.empty()) return;
        WinLockGuard lock(dataMutex);
        auto it = std::remove_if(regions.begin(), regions.end(), [&](const PaintRegion& r) {
            return !r.locked && std::find(ids.begin(), ids.end(), r.id) != ids.end();
        });
        if (it != regions.end()) {
            undoStack.push_back(regions);
            redoStack.clear();
            regions.erase(it, regions.end());
            selectedRegionId.store(regions.empty() ? -1 : regions.back().id);
            renderAllLanesLocked();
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
                copy.locked = false;
                regions.push_back(copy);
                selectedRegionId.store(copy.id);
                renderAllLanesLocked();
                return copy.id;
            }
        }
        return -1;
    }

    void removeRegionById(int regionId, bool ignoreLock = false) {
        WinLockGuard lock(dataMutex);
        auto it = std::remove_if(regions.begin(), regions.end(), [&](const PaintRegion& r) {
            return r.id == regionId && (ignoreLock || !r.locked);
        });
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

    void clearAll(bool includeLocked = false) {
        WinLockGuard lock(dataMutex);
        if (regions.empty()) return;
        std::vector<PaintRegion> kept;
        if (!includeLocked) {
            for (const auto& r : regions) if (r.locked) kept.push_back(r);
            if (kept.size() == regions.size()) return;
        }
        undoStack.push_back(regions);
        redoStack.clear();
        regions = std::move(kept);
        selectedRegionId.store(regions.empty() ? -1 : regions.back().id);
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

    void updateRegionParams(int regionId, int effectId, const EffectParams& p, bool async = false) {
        WinLockGuard lock(dataMutex);
        if (effectId >= 0 && effectId < kNumEffects) {
            defaultParams[effectId] = p;
            liveDefaultParams[effectId] = p;
        }
        bool touched = false;
        for (auto& r : regions) {
            if ((regionId >= 0 && r.id == regionId) || (regionId < 0 && r.effectId == effectId)) {
                r.params = p;
                touched = true;
            }
        }
        if (touched) { if (async) requestAsyncRender(); else renderAllLanesLocked(); }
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

    std::vector<std::pair<double, double>> getWordBoundsSnapshot() const {
        WinLockGuard lock(dataMutex);
        std::vector<std::pair<double, double>> words;
        if (capturedFrames.load() > 0) detectAllWordsLocked(words, false);
        return words;
    }

    void getStereoWaveformPeaks(double viewStartSec, double viewEndSec, int numBins,
                                std::vector<float>& outPeaksL, std::vector<float>& outPeaksR) const {
        outPeaksL.assign(static_cast<size_t>(std::max(0, numBins)), 0.0f);
        outPeaksR.assign(static_cast<size_t>(std::max(0, numBins)), 0.0f);
        size_t total = capturedFrames.load();
        if (total == 0 || numBins <= 0 || viewEndSec <= viewStartSec) return;
        double dur = static_cast<double>(total) / sampleRate;
        float dispScale = dryDisplayScale.load();
        auto shapeAmp = [&](float rawPk) -> float {
            float scaled = std::clamp(rawPk * dispScale, 0.0f, 1.0f);
            return std::pow(scaled, 0.90f);
        };
        if (!capturing.load() && !dryOverview.empty() && dryOverviewR.size() == dryOverview.size()) {
            double binSec = kOverviewBinSec;
            size_t nOv = dryOverview.size();
            for (int b = 0; b < numBins; ++b) {
                double t0 = viewStartSec + (viewEndSec - viewStartSec) * (double(b) / numBins);
                double t1 = viewStartSec + (viewEndSec - viewStartSec) * (double(b + 1) / numBins);
                if (t1 < 0.0 || t0 > dur) continue;
                size_t i0 = static_cast<size_t>(std::max(0.0, t0) / binSec);
                size_t i1 = static_cast<size_t>(std::min(dur, t1) / binSec);
                if (i1 <= i0) i1 = i0 + 1;
                float pkL = 0.0f, pkR = 0.0f;
                for (size_t k = i0; k < i1 && k < nOv; ++k) {
                    if (dryOverview[k]  > pkL) pkL = dryOverview[k];
                    if (dryOverviewR[k] > pkR) pkR = dryOverviewR[k];
                }
                outPeaksL[static_cast<size_t>(b)] = shapeAmp(pkL);
                outPeaksR[static_cast<size_t>(b)] = shapeAmp(pkR);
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
            float pkL = 0.0f, pkR = 0.0f;
            for (size_t s = s0; s < s1 && s < total; s += step) {
                pkL = std::max(pkL, std::abs(capL[s]));
                pkR = std::max(pkR, std::abs(capR[s]));
            }
            outPeaksL[static_cast<size_t>(b)] = shapeAmp(pkL);
            outPeaksR[static_cast<size_t>(b)] = shapeAmp(pkR);
        }
    }

    void getWaveformPeaks(double viewStartSec, double viewEndSec, int numBins, std::vector<float>& outPeaks) const {
        std::vector<float> rPeaks;
        getStereoWaveformPeaks(viewStartSec, viewEndSec, numBins, outPeaks, rPeaks);
        for (size_t i = 0; i < outPeaks.size() && i < rPeaks.size(); ++i) {
            outPeaks[i] = std::max(outPeaks[i], rPeaks[i]);
        }
    }

    void getStereoWetLanePeaks(int effectId, double viewStartSec, double viewEndSec, int numBins,
                               std::vector<float>& outPeaksL, std::vector<float>& outPeaksR) const {
        outPeaksL.assign(static_cast<size_t>(std::max(0, numBins)), 0.0f);
        outPeaksR.assign(static_cast<size_t>(std::max(0, numBins)), 0.0f);
        if (effectId < 0 || effectId >= kNumEffects || numBins <= 0 || viewEndSec <= viewStartSec) return;
        WinLockGuard lock(dataMutex);
        const auto& ovL = wetOverview[effectId];
        const auto& ovR = wetOverviewR[effectId];
        if (ovL.empty()) return;
        size_t nOv = ovL.size();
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
            float pkL = 0.0f, pkR = 0.0f;
            for (size_t k = i0; k < i1 && k < nOv; ++k) {
                if (ovL[k] > pkL) pkL = ovL[k];
                if (k < ovR.size() && ovR[k] > pkR) pkR = ovR[k];
            }
            outPeaksL[static_cast<size_t>(b)] = std::pow(std::clamp(pkL * dispScale, 0.0f, 1.0f), 0.90f);
            outPeaksR[static_cast<size_t>(b)] = std::pow(std::clamp(pkR * dispScale, 0.0f, 1.0f), 0.90f);
        }
    }

    void getWetLanePeaks(int effectId, double viewStartSec, double viewEndSec, int numBins, std::vector<float>& outPeaks) const {
        std::vector<float> rPeaks;
        getStereoWetLanePeaks(effectId, viewStartSec, viewEndSec, numBins, outPeaks, rPeaks);
        for (size_t i = 0; i < outPeaks.size() && i < rPeaks.size(); ++i) {
            outPeaks[i] = std::max(outPeaks[i], rPeaks[i]);
        }
    }

    void getClipPeaks(double viewStartSec, double viewEndSec, int numBins,
                      float wetScale, float dryScale, float outTrimLin,
                      std::vector<float>& outPeaks) const {
        outPeaks.assign(static_cast<size_t>(std::max(0, numBins)), 0.0f);
        if (numBins <= 0 || viewEndSec <= viewStartSec) return;
        WinLockGuard lock(dataMutex);
        if (unityMixOverview.empty() || dryPartOverview.size() != unityMixOverview.size()) return;
        size_t nOv = unityMixOverview.size();
        double dur = static_cast<double>(capturedFrames.load()) / std::max(1.0, sampleRate);
        double binSec = kOverviewBinSec;
        bool useUnityExact = (wetScale >= 0.94f && dryScale >= 0.94f);
        for (int b = 0; b < numBins; ++b) {
            double t0 = viewStartSec + (viewEndSec - viewStartSec) * (double(b) / numBins);
            double t1 = viewStartSec + (viewEndSec - viewStartSec) * (double(b + 1) / numBins);
            if (t1 < 0.0 || t0 > dur) continue;
            size_t i0 = static_cast<size_t>(std::max(0.0, t0) / binSec);
            size_t i1 = static_cast<size_t>(std::min(dur, t1) / binSec);
            if (i1 <= i0) i1 = i0 + 1;
            float pk = 0.0f;
            for (size_t k = i0; k < i1 && k < nOv; ++k) {
                float raw = useUnityExact
                    ? unityMixOverview[k]
                    : std::min(dryPartOverview[k] * dryScale + wetSumOverview[k] * wetScale,
                               unityMixOverview[k] * std::max(wetScale, dryScale) +
                               dryPartOverview[k] * std::abs(dryScale - wetScale));
                if (raw > pk) pk = raw;
            }
            outPeaks[static_cast<size_t>(b)] = pk * outTrimLin;
        }
    }

    void renderAllLanes() {
        WinLockGuard lock(dataMutex);
        renderAllLanesLocked();
    }

    void renderAllLanesAsync() {
        requestAsyncRender();
    }

    uint64_t getCompletedRenderGen() const {
        return completedRenderGen.load();
    }

    bool waitForAsyncRender(int maxWaitMs = 4000) {
        uint64_t want = renderGen.load();
        auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(10, maxWaitMs));
        std::unique_lock<std::mutex> lk(asyncDoneMtx);
        return asyncDoneCv.wait_until(lk, deadline, [&]() { return completedRenderGen.load() >= want || asyncStop.load(); });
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

    bool applyFactoryChain(int chainIdx) {
        WinLockGuard lock(dataMutex);
        int cid = std::clamp(chainIdx, 0, kNumFactoryChains - 1);
        size_t total = capturedFrames.load();
        double dur = (total > 0) ? (static_cast<double>(total) / sampleRate) : 4.0;
        std::vector<std::pair<double, double>> words;
        if (total > 0) detectAllWordsLocked(words, true);
        if (words.empty()) {
            words.emplace_back(0.06 * dur, 0.36 * dur);
            words.emplace_back(0.32 * dur, 0.68 * dur);
            words.emplace_back(0.64 * dur, 0.94 * dur);
        }
        auto spanFor = [&](size_t idx) -> std::pair<double, double> {
            return words[idx % words.size()];
        };
        if (total > 0) {
            undoStack.push_back(regions);
            redoStack.clear();
            std::vector<PaintRegion> kept;
            for (const auto& r : regions) if (r.locked) kept.push_back(r);
            regions = std::move(kept);
        }
        auto pushNode = [&](int eff, double s0, double s1, float mix01, EffectParams prm, bool parBypass = false) {
            defaultParams[eff] = prm;
            liveDefaultParams[eff] = prm;
            if (total == 0) return;
            PaintRegion r;
            r.id = nextRegionId++;
            r.effectId = eff;
            r.startSec = std::clamp(s0, 0.0, std::max(0.0, dur - 0.08));
            r.endSec   = std::clamp(s1, r.startSec + 0.06, dur);
            r.params   = prm;
            r.regionMix = mix01;
            r.parallelBypassChain = parBypass;
            regions.push_back(r);
            selectedRegionId.store(r.id);
        };
        auto w0 = spanFor(0);
        auto w1 = spanFor(words.size() > 1 ? 1 : 0);
        auto w2 = spanFor(words.size() > 2 ? (words.size() - 1) : 0);
        if (cid == 0) { // Trap Lead Vox
            chainOverlapFx.store(true); pumpMode.store(0);
            auto pPh = makeDefaultParams(kPhone);    pPh.level = 0.86f;
            auto pTh = makeDefaultParams(kThrowVox); pTh.dropA = 2; pTh.level = 0.72f;
            auto pBk = makeDefaultParams(kBackverb); pBk.dropA = 1; pBk.level = 0.78f;
            auto pHi = makeDefaultParams(kHighVox);  pHi.level = 0.74f;
            pushNode(kPhone,    w0.first, w0.second, 0.82f, pPh);
            pushNode(kThrowVox, w0.first, w0.second, 0.85f, pTh);
            pushNode(kBackverb, w1.first, w1.second, 1.00f, pBk);
            pushNode(kHighVox,  w2.first, w2.second, 0.72f, pHi);
        } else if (cid == 1) { // Hyperpop Glitch
            chainOverlapFx.store(true); pumpMode.store(2); pumpDepth.store(0.42f);
            auto pFm = makeDefaultParams(kFormant); pFm.knob1 = 0.68f; pFm.level = 0.90f;
            auto pGl = makeDefaultParams(kGlitch);  pGl.dropB = 2; pGl.level = 0.84f;
            auto pHi = makeDefaultParams(kHighVox); pHi.level = 0.78f;
            auto pSh = makeDefaultParams(kShimmer); pSh.level = 0.74f;
            pushNode(kFormant, w0.first, w1.second, 0.88f, pFm);
            pushNode(kGlitch,  w1.first, w1.second, 0.90f, pGl);
            pushNode(kHighVox, w2.first, w2.second, 0.80f, pHi);
            pushNode(kShimmer, w2.first, w2.second, 0.78f, pSh);
        } else if (cid == 2) { // Dark R&B Throw
            chainOverlapFx.store(true); pumpMode.store(1); pumpDepth.store(0.35f);
            auto pDp = makeDefaultParams(kDeepVox);  pDp.level = 0.82f;
            auto pOr = makeDefaultParams(kOrbit8D);  pOr.level = 0.80f;
            auto pSl = makeDefaultParams(kSlapback); pSl.level = 0.76f;
            auto pFr = makeDefaultParams(kFreeze);   pFr.level = 0.70f;
            pushNode(kDeepVox,  w0.first, w0.second, 0.84f, pDp);
            pushNode(kOrbit8D,  w0.first, w1.second, 0.78f, pOr);
            pushNode(kSlapback, w1.first, w1.second, 0.86f, pSl);
            pushNode(kFreeze,   w2.first, w2.second, 0.75f, pFr);
        } else if (cid == 3) { // Cyber Talk Warp
            chainOverlapFx.store(true); pumpMode.store(0);
            auto pWp = makeDefaultParams(kWarp);     pWp.dropA = 1; pWp.level = 0.88f;
            auto pPn = makeDefaultParams(kPanning);  pPn.dropA = 1; pPn.level = 0.82f;
            auto pCh = makeDefaultParams(kChop);     pCh.dropA = 1; pCh.level = 0.84f;
            auto pTh = makeDefaultParams(kThrowVox); pTh.dropA = 3; pTh.level = 0.76f;
            pushNode(kWarp,     w0.first, w2.second, 0.86f, pWp);
            pushNode(kPanning,  w0.first, w1.second, 0.76f, pPn);
            pushNode(kChop,     w1.first, w1.second, 0.80f, pCh);
            pushNode(kThrowVox, w2.first, w2.second, 0.85f, pTh);
        } else { // Arena Anthemic
            chainOverlapFx.store(true); pumpMode.store(1); pumpDepth.store(0.28f);
            auto pAi = makeDefaultParams(kAirDeEss); pAi.level = 0.92f;
            auto pPr = makeDefaultParams(kPrism);    pPr.dropA = 1; pPr.level = 0.74f;
            auto pDb = makeDefaultParams(kDoubler);  pDb.level = 0.80f;
            auto pSh = makeDefaultParams(kShimmer);  pSh.dropA = 1; pSh.level = 0.80f;
            auto pSb = makeDefaultParams(kSubDrop);  pSb.level = 0.78f;
            pushNode(kAirDeEss, w0.first, w1.second, 0.90f, pAi);
            pushNode(kPrism,    w1.first, w1.second, 0.76f, pPr);
            pushNode(kDoubler,  w0.first, w0.second, 0.85f, pDb);
            pushNode(kShimmer,  w2.first, w2.second, 0.82f, pSh);
            pushNode(kSubDrop,  w2.first, w2.first + std::min(0.85, w2.second - w2.first), 0.74f, pSb, true);
        }
        if (total > 0) renderAllLanesLocked();
        return true;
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

    int applyEffectToPhraseEnds(int effectId) {
        WinLockGuard lock(dataMutex);
        size_t total = capturedFrames.load();
        if (total == 0 || effectId < 0 || effectId >= kNumEffects) return 0;
        std::vector<std::pair<double, double>> phrases;
        detectAllWordsLocked(phrases, false);
        if (phrases.empty()) return 0;

        undoStack.push_back(regions);
        redoStack.clear();

        double minGapForEnd = 0.14;
        double binSec = 0.012;
        size_t binFrames = std::max<size_t>(128, static_cast<size_t>(binSec * sampleRate));
        int added = 0;
        for (size_t pi = 0; pi < phrases.size(); ++pi) {
            double p0 = phrases[pi].first;
            double p1 = phrases[pi].second;
            bool hasPauseAfter = (pi + 1 == phrases.size()) || ((phrases[pi + 1].first - p1) >= minGapForEnd);
            if (!hasPauseAfter) continue;

            double e0 = p0;
            if ((p1 - p0) > 0.92) {
                double lookA = std::max(p0 + 0.12, p1 - 1.12);
                double lookB = std::max(lookA + 0.04, p1 - 0.22);
                size_t b0 = static_cast<size_t>(lookA / binSec);
                size_t b1 = static_cast<size_t>(lookB / binSec);
                size_t numBins = (total + binFrames - 1) / binFrames;
                b0 = std::min(b0, numBins > 0 ? numBins - 1 : 0);
                b1 = std::min(b1, numBins > 0 ? numBins - 1 : 0);
                size_t minB = b0;
                float minE = 1e9f;
                for (size_t b = b0; b <= b1; ++b) {
                    size_t s0 = b * binFrames;
                    size_t s1 = std::min(total, s0 + binFrames);
                    float pk = 0.0f;
                    for (size_t s = s0; s < s1; s += 4) pk = std::max(pk, std::max(std::abs(capL[s]), std::abs(capR[s])));
                    if (pk < minE) { minE = pk; minB = b; }
                }
                e0 = std::clamp(static_cast<double>(minB) * binSec, std::max(p0, p1 - 1.15), std::max(p0, p1 - 0.24));
            }
            if (p1 - e0 < 0.14) e0 = std::max(p0, p1 - 0.45);
            PaintRegion r;
            r.id = nextRegionId++;
            r.effectId = effectId;
            r.startSec = e0;
            r.endSec = p1;
            r.params = defaultParams[effectId];
            regions.push_back(r);
            selectedRegionId.store(r.id);
            ++added;
        }
        if (added > 0) renderAllLanesLocked();
        else if (!undoStack.empty()) undoStack.pop_back();
        return added;
    }

    bool loadStereoBuffer(const float* srcL, const float* srcR, size_t srcFrames, double sr, bool keepRegions = false) {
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
        listenArmed.store(false);
        playing.store(false);
        auditioning.store(false);
        double newDur = static_cast<double>(dstFrames) / std::max(1.0, sampleRate);
        if (keepRegions) {
            undoStack.push_back(regions);
            redoStack.clear();
            regions.erase(std::remove_if(regions.begin(), regions.end(), [&](PaintRegion& r) {
                if (r.startSec >= newDur - 0.05) return true;
                r.endSec = std::min(r.endSec, newDur);
                return r.endSec <= r.startSec + 0.03;
            }), regions.end());
            if (regions.empty()) selectedRegionId.store(-1);
        } else {
            regions.clear();
            undoStack.clear();
            redoStack.clear();
            selectedRegionId.store(-1);
        }
        capturedFrames.store(dstFrames);
        playhead.store(0);
        rebuildDryOverviewLocked();
        renderAllLanesLocked();
        return dstFrames > 0;
    }

    bool loadWavFile(const std::string& path, bool keepRegions = false) {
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
        return loadStereoBuffer(tmpL.data(), tmpR.data(), srcFrames, static_cast<double>(sr), keepRegions);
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
            "PHONE", "CHOP", "RISE", "FREEZE", "WARP", "PANNING", "PRISM",
            "FORMANT", "HARMONY", "DRIVE", "ORBIT8D",
            "SLAPBACK", "GLITCH", "AIRGLOW",
            "SHIMMER", "JETSWEEP", "SUBDROP"
        };
        std::string ts = std::to_string(static_cast<int>(std::round(bpm.load()))) + "BPM " + std::string(tsBuf);
        auto writeWav = [&](const std::string& fn, const float* l, const float* r, size_t n) -> bool {
            return export24Bit.load() ? writeStereoWav24(fn, l, r, n, static_cast<uint32_t>(sampleRate))
                                      : writeStereoWav32(fn, l, r, n, static_cast<uint32_t>(sampleRate));
        };
        int exMode = exportMode.load();
        if (exMode == 1 || exMode == 2) {
            float drySc = (exMode == 2) ? 0.0f : masterDryGain.load();
            float wetSc = masterWetMix.load();
            float wW    = wetWidth.load();
            float trim  = getMasterOutTrimLin();
            float mTone = macroTone.load();
            Biquad exLoL, exLoR, exHiL, exHiR;
            double exLastT = -99.0, exLastSr = 0.0;
            std::vector<float> mixL(total, 0.0f), mixR(total, 0.0f);
            for (size_t i = 0; i < total; ++i) {
                float mg = (i < dryMuteGain.size()) ? dryMuteGain[i] : 1.0f;
                float l = capL[i] * mg * drySc, r = capR[i] * mg * drySc;
                float pg = pumpGainForFrame(i);
                float wL = 0.0f, wR = 0.0f;
                for (int e = 0; e < kNumEffects; ++e) {
                    if (i < laneL[e].size()) { wL += laneL[e][i] * pg; wR += laneR[e][i] * pg; }
                }
                applyWetStereoWidth(wL, wR, wW);
                float ml = (l + wL * wetSc) * trim;
                float mr = (r + wR * wetSc) * trim;
                applyMacroToneSample(ml, mr, mTone, exLoL, exLoR, exHiL, exHiR, exLastT, exLastSr);
                mixL[i] = softLimit(ml);
                mixR[i] = softLimit(mr);
            }
            std::string prefix = (exMode == 2) ? "VOXPAINT_WET " : "VOXPAINT_MIX ";
            std::string fn = utf8FromPath(baseDir / (prefix + ts + ".wav"));
            if (writeWav(fn, mixL.data(), mixR.data(), total)) outFiles.push_back(fn);
            return outFiles;
        }

        for (int e = 0; e < kNumEffects; ++e) {
            bool hasRegion = false;
            for (const auto& r : regions) {
                if (r.effectId == e && !r.muted) { hasRegion = true; break; }
            }
            if (!hasRegion) continue;
            std::vector<float> stemL = laneL[e], stemR = laneR[e];
            if (pumpMode.load() > 0 && pumpDepth.load() > 0.01f) {
                for (size_t i = 0; i < stemL.size(); ++i) {
                    float pg = pumpGainForFrame(i);
                    stemL[i] *= pg;
                    stemR[i] *= pg;
                }
            }
            std::string fn = utf8FromPath(baseDir / (std::string(stemNames[e]) + " " + ts + " #2.wav"));
            if (writeWav(fn, stemL.data(), stemR.data(), stemL.size())) outFiles.push_back(fn);
        }
        if (outFiles.empty()) {
            std::string fn = utf8FromPath(baseDir / ("VOXPAINT " + ts + ".wav"));
            if (writeWav(fn, capL.data(), capR.data(), total)) outFiles.push_back(fn);
        }
        return outFiles;
    }

    bool exportRegionWavToFile(int regionId, const std::string& wavPath) {
        WinLockGuard lock(dataMutex);
        renderAllLanesLocked();
        size_t total = capturedFrames.load();
        if (total == 0) return false;
        PaintRegion tgt{};
        bool found = false;
        for (const auto& r : regions) {
            if (r.id == regionId) { tgt = r; found = true; break; }
        }
        if (!found) return false;

        double tailSec = 0.55;
        if (tgt.effectId == kThrowVox || tgt.effectId == kShimmer || tgt.effectId == kFreeze ||
            tgt.effectId == kJetSweep || tgt.effectId == kBackverb) {
            tailSec = 3.2;
        } else if (tgt.effectId == kSlapback || tgt.effectId == kOrbit8D || tgt.effectId == kDoubler ||
                   tgt.effectId == kWarp || tgt.effectId == kPrism || tgt.effectId == kHarmony) {
            tailSec = 1.6;
        }
        size_t s0 = std::min<size_t>(total - 1u, static_cast<size_t>(std::max(0.0, tgt.startSec * sampleRate)));
        size_t coreEnd = std::min<size_t>(total, static_cast<size_t>(std::max(0.0, tgt.endSec * sampleRate)));
        size_t s1 = std::min<size_t>(total, static_cast<size_t>(std::max(0.0, (tgt.endSec + tailSec) * sampleRate)));
        if (s1 <= s0 + 16u) return false;

        int exMode = exportMode.load();
        float drySc = (exMode == 2 || tgt.killDry) ? 0.0f : masterDryGain.load();
        float wetSc = masterWetMix.load();
        float wW    = wetWidth.load();
        float trim  = getMasterOutTrimLin();
        float mTone = macroTone.load();
        Biquad loL, loR, hiL, hiR;
        double lastT = -99.0, lastSr = 0.0;
        size_t outLen = s1 - s0;
        std::vector<float> outL(outLen, 0.0f), outR(outLen, 0.0f);
        size_t activeLast = (coreEnd > s0) ? (coreEnd - s0) : outLen;
        for (size_t i = 0; i < outLen; ++i) {
            size_t pos = s0 + i;
            float mg = (pos < dryMuteGain.size()) ? dryMuteGain[pos] : 1.0f;
            float dl = capL[pos] * mg * drySc;
            float dr = capR[pos] * mg * drySc;
            float pg = pumpGainForFrame(pos);
            float wl = (pos < laneL[tgt.effectId].size()) ? laneL[tgt.effectId][pos] * pg : 0.0f;
            float wr = (pos < laneR[tgt.effectId].size()) ? laneR[tgt.effectId][pos] * pg : 0.0f;
            applyWetStereoWidth(wl, wr, wW);
            float ml = (dl + wl * wetSc) * trim;
            float mr = (dr + wr * wetSc) * trim;
            applyMacroToneSample(ml, mr, mTone, loL, loR, hiL, hiR, lastT, lastSr);
            outL[i] = softLimit(ml);
            outR[i] = softLimit(mr);
            if (std::max(std::abs(outL[i]), std::abs(outR[i])) > 3e-4f) activeLast = std::max(activeLast, i + 1u);
        }
        size_t trimmedLen = std::min(outLen, std::max(activeLast + static_cast<size_t>(0.025 * sampleRate),
                                                      (coreEnd > s0) ? (coreEnd - s0) : static_cast<size_t>(64u)));
        return export24Bit.load()
            ? writeStereoWav24(wavPath, outL.data(), outR.data(), trimmedLen, static_cast<uint32_t>(sampleRate))
            : writeStereoWav32(wavPath, outL.data(), outR.data(), trimmedLen, static_cast<uint32_t>(sampleRate));
    }

    std::string exportRegionWavToDir(int regionId, const std::string& dir) {
        PaintRegion pr{};
        if (!getRegionById(regionId, pr)) return {};
        std::filesystem::path baseDir = pathFromUtf8(dir);
        std::error_code ec;
        std::filesystem::create_directories(baseDir, ec);
        std::time_t now = std::time(nullptr);
        std::tm lt{};
#ifdef _WIN32
        localtime_s(&lt, &now);
#else
        localtime_r(&lt, &now);
#endif
        char tsBuf[32];
        std::snprintf(tsBuf, sizeof(tsBuf), "%02d%02d%02d-%02d%02d%02d",
                      (lt.tm_year + 1900) % 100, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec);
        std::string ename = kEffectMeta[std::clamp(pr.effectId, 0, kNumEffects - 1)].name;
        for (char& ch : ename) {
            if (ch == ' ') ch = '_';
            else ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        }
        int bpmTag = static_cast<int>(std::round(bpm.load()));
        std::string fn = utf8FromPath(baseDir / (ename + "_PHRASE " + std::to_string(bpmTag) + "BPM " + tsBuf + ".wav"));
        return exportRegionWavToFile(regionId, fn) ? fn : std::string{};
    }

    // Full Project Recall Serialization (VP03 + backward-compatible VP02/VP01 readers)
    struct DiskRegionV2 {
        int id;
        int effectId;
        double startSec;
        double endSec;
        EffectParams params;
        float fadeInMs;
        float fadeOutMs;
    };
    struct DiskRegionV3 {
        int32_t id;
        int32_t effectId;
        double startSec;
        double endSec;
        EffectParams params;
        float fadeInMs;
        float fadeOutMs;
        float regionGain;
        uint8_t muted;
        uint8_t locked;
        uint8_t reserved[2];
    };

    struct DiskRegionV4 {
        int32_t id;
        int32_t effectId;
        double startSec;
        double endSec;
        EffectParams params;
        float fadeInMs;
        float fadeOutMs;
        float regionGain;
        uint8_t muted;
        uint8_t locked;
        uint8_t parallelBypassChain;
        uint8_t killDry;
        float regionMix;
    };

    void serializeState(std::vector<uint8_t>& out) const {
        WinLockGuard lock(dataMutex);
        out.clear();
        auto appendBytes = [&](const void* p, size_t n) {
            const uint8_t* b = static_cast<const uint8_t*>(p);
            out.insert(out.end(), b, b + n);
        };
        uint32_t magic = 0x56503038u; // VP08 (backward-compat VP01..VP07 readers)
        appendBytes(&magic, 4);
        uint32_t flags = 0;
        if (syncHostBpm.load())         flags |= 1u << 0;
        if (loopPlayback.load())        flags |= 1u << 1;
        if (withSongMode.load())        flags |= 1u << 2;
        if (followHostTransport.load()) flags |= 1u << 3;
        if (exportMode.load() == 1)     flags |= 1u << 4;
        if (bypassAll.load())           flags |= 1u << 5;
        if (export24Bit.load())         flags |= 1u << 6;
        if (autoCaptureOnPlay.load())   flags |= 1u << 7;
        if (limiterEnabled.load())      flags |= 1u << 8;
        if (chainOverlapFx.load())      flags |= 1u << 9;
        flags |= 1u << 10; // explicit VP05+ chain flag marker
        if (liveFxEnabled.load())       flags |= 1u << 11;
        if (exportMode.load() == 2)     flags |= 1u << 12;
        if (wetLowCut.load())           flags |= 1u << 13;
        if (autoGainMatch.load())       flags |= 1u << 14;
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
        float duck = autoDuckAmount.load();
        float gate = smartGateAmount.load();
        int32_t genre = presetGenre.load();
        int32_t mKey = musicalKey.load(), mScale = musicalScale.load(), pMode = pumpMode.load();
        float pDepth = pumpDepth.load();
        float mTone = macroTone.load();
        uint32_t fMask = favMask.load();
        float wWidth = wetWidth.load();
        int32_t uiW = savedUiWidth.load();
        int32_t uiH = savedUiHeight.load();
        float deBr = deBreathAmount.load();
        appendBytes(&b, 8);
        appendBytes(&recSr, 8);
        appendBytes(&wet, 4);
        appendBytes(&dry, 4);
        appendBytes(&trimN, 4);
        appendBytes(&duck, 4);
        appendBytes(&gate, 4);
        appendBytes(&genre, 4);
        appendBytes(&mKey, 4);
        appendBytes(&mScale, 4);
        appendBytes(&pMode, 4);
        appendBytes(&pDepth, 4);
        appendBytes(&mTone, 4);
        appendBytes(&fMask, 4);
        appendBytes(&wWidth, 4);
        appendBytes(&uiW, 4);
        appendBytes(&uiH, 4);
        appendBytes(&deBr, 4);

        uint32_t numEff = kNumEffects;
        appendBytes(&numEff, 4);
        appendBytes(defaultParams, sizeof(EffectParams) * kNumEffects);

        uint32_t regCount = static_cast<uint32_t>(std::min<size_t>(regions.size(), 256));
        appendBytes(&regCount, 4);
        for (uint32_t i = 0; i < regCount; ++i) {
            const auto& r = regions[i];
            DiskRegionV4 dr{};
            dr.id = r.id;
            dr.effectId = r.effectId;
            dr.startSec = r.startSec;
            dr.endSec = r.endSec;
            dr.params = r.params;
            dr.fadeInMs = r.fadeInMs;
            dr.fadeOutMs = r.fadeOutMs;
            dr.regionGain = r.regionGain;
            dr.muted = r.muted ? 1u : 0u;
            dr.locked = r.locked ? 1u : 0u;
            dr.parallelBypassChain = r.parallelBypassChain ? 1u : 0u;
            dr.killDry = r.killDry ? 1u : 0u;
            dr.regionMix = r.regionMix;
            appendBytes(&dr, sizeof(DiskRegionV4));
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
            bpm.store(std::clamp(b, 40.0, 240.0));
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

        if (magic != 0x56503032u && magic != 0x56503033u && magic != 0x56503034u &&
            magic != 0x56503035u && magic != 0x56503036u && magic != 0x56503037u &&
            magic != 0x56503038u) return false;
        const bool isV3Plus = (magic >= 0x56503033u && magic <= 0x56503038u);
        const bool isV4Plus = (magic >= 0x56503034u && magic <= 0x56503038u);
        const bool isV5Plus = (magic >= 0x56503035u && magic <= 0x56503038u);
        const bool isV6     = (magic >= 0x56503036u && magic <= 0x56503038u);
        const bool isV7     = (magic >= 0x56503037u && magic <= 0x56503038u);
        const bool isV8Plus = (magic == 0x56503038u);
        uint32_t flags = 0, fMask = 0u;
        int32_t snMode = 0, stBar = 1, selId = -1, genre = 0, mKey = 0, mScale = 0, pMode = 0, uiW = 900, uiH = 620;
        double b = 140.0, recSr = 44100.0;
        float wet = 1.0f, dry = 1.0f, trimN = 12.0f / 18.0f, duck = 0.0f, gate = 0.0f, pDepth = 0.55f, mTone = 0.0f, wWidth = 1.0f, deBr = 0.0f;
        if (!readBytes(&flags, 4) || !readBytes(&snMode, 4) || !readBytes(&stBar, 4) || !readBytes(&selId, 4)) return false;
        if (!readBytes(&b, 8) || !readBytes(&recSr, 8) || !readBytes(&wet, 4) || !readBytes(&dry, 4) || !readBytes(&trimN, 4)) return false;
        if (isV3Plus && !readBytes(&duck, 4)) return false;
        if (isV4Plus && (!readBytes(&gate, 4) || !readBytes(&genre, 4))) return false;
        if (isV5Plus && (!readBytes(&mKey, 4) || !readBytes(&mScale, 4) || !readBytes(&pMode, 4) || !readBytes(&pDepth, 4))) return false;
        if (isV6     && (!readBytes(&mTone, 4) || !readBytes(&fMask, 4))) return false;
        if (isV7     && (!readBytes(&wWidth, 4) || !readBytes(&uiW, 4) || !readBytes(&uiH, 4))) return false;
        if (isV8Plus && !readBytes(&deBr, 4)) return false;

        uint32_t numEff = 0;
        if (!readBytes(&numEff, 4)) return false;
        EffectParams tmpDef[kNumEffects]{};
        for (int i = 0; i < kNumEffects; ++i) tmpDef[i] = makeDefaultParams(i);
        const bool remapOld25 = (numEff == 25u);
        if (remapOld25) {
            for (uint32_t i = 0; i < 25u; ++i) {
                EffectParams ep{};
                if (!readBytes(&ep, sizeof(ep))) return false;
                if (i < 21u) tmpDef[i] = ep;
                else if (i >= 22u && (i - 1u) < static_cast<uint32_t>(kNumEffects)) tmpDef[i - 1u] = ep;
            }
            uint32_t lo = fMask & ((1u << 21) - 1u);
            uint32_t hi = (fMask >> 22) & 0x7u;
            fMask = lo | (hi << 21);
        } else {
            uint32_t loadEff = std::min<uint32_t>(numEff, kNumEffects);
            if (loadEff > 0 && !readBytes(tmpDef, sizeof(EffectParams) * loadEff)) return false;
            for (uint32_t i = loadEff; i < numEff; ++i) { EffectParams skip; readBytes(&skip, sizeof(skip)); }
        }
        auto mapOldEff = [&](int eid) -> int {
            if (remapOld25) {
                if (eid == 21) return kWarp;
                if (eid > 21) return std::clamp(eid - 1, 0, kNumEffects - 1);
            }
            return std::clamp(eid, 0, kNumEffects - 1);
        };

        uint32_t regCount = 0;
        if (!readBytes(&regCount, 4)) return false;
        regCount = std::min<uint32_t>(regCount, 256);
        std::vector<PaintRegion> newRegs;
        newRegs.reserve(regCount);
        for (uint32_t i = 0; i < regCount; ++i) {
            PaintRegion r{};
            if (isV6) {
                DiskRegionV4 dr{};
                if (!readBytes(&dr, sizeof(DiskRegionV4))) return false;
                r.id = dr.id;
                r.effectId = mapOldEff(dr.effectId);
                r.startSec = dr.startSec;
                r.endSec = dr.endSec;
                r.params = dr.params;
                r.fadeInMs = std::clamp(dr.fadeInMs, 2.0f, 1500.0f);
                r.fadeOutMs = std::clamp(dr.fadeOutMs, 2.0f, 1500.0f);
                r.regionGain = std::clamp(dr.regionGain, 0.0f, 1.5f);
                r.regionMix = std::clamp(dr.regionMix, 0.0f, 1.0f);
                r.muted = (dr.muted != 0);
                r.locked = (dr.locked != 0);
                r.parallelBypassChain = (dr.parallelBypassChain != 0);
                r.killDry = (dr.killDry != 0);
            } else if (isV3Plus) {
                DiskRegionV3 dr{};
                if (!readBytes(&dr, sizeof(DiskRegionV3))) return false;
                r.id = dr.id;
                r.effectId = mapOldEff(dr.effectId);
                r.startSec = dr.startSec;
                r.endSec = dr.endSec;
                r.params = dr.params;
                r.fadeInMs = std::clamp(dr.fadeInMs, 2.0f, 1500.0f);
                r.fadeOutMs = std::clamp(dr.fadeOutMs, 2.0f, 1500.0f);
                r.regionGain = std::clamp(dr.regionGain, 0.0f, 1.5f);
                r.regionMix = 1.0f;
                r.muted = (dr.muted != 0);
                r.locked = (dr.locked != 0);
                r.parallelBypassChain = false;
            } else {
                DiskRegionV2 dr{};
                if (!readBytes(&dr, sizeof(DiskRegionV2))) return false;
                r.id = dr.id;
                r.effectId = mapOldEff(dr.effectId);
                r.startSec = dr.startSec;
                r.endSec = dr.endSec;
                r.params = dr.params;
                r.fadeInMs = std::clamp(dr.fadeInMs, 2.0f, 1500.0f);
                r.fadeOutMs = std::clamp(dr.fadeOutMs, 2.0f, 1500.0f);
                r.regionGain = 1.0f;
                r.regionMix = 1.0f;
                r.muted = false;
                r.locked = false;
                r.parallelBypassChain = false;
            }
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

        bpm.store(std::clamp(b, 40.0, 240.0));
        syncHostBpm.store((flags & (1u << 0)) != 0);
        loopPlayback.store((flags & (1u << 1)) != 0);
        withSongMode.store((flags & (1u << 2)) != 0);
        followHostTransport.store((flags & (1u << 3)) != 0);
        exportMode.store((flags & (1u << 12)) ? 2 : ((flags & (1u << 4)) ? 1 : 0));
        bypassAll.store((flags & (1u << 5)) != 0);
        export24Bit.store((flags & (1u << 6)) != 0);
        autoCaptureOnPlay.store(isV3Plus ? ((flags & (1u << 7)) != 0) : false);
        limiterEnabled.store(isV5Plus ? ((flags & (1u << 8)) != 0) : true);
        chainOverlapFx.store((isV5Plus && (flags & (1u << 10)) != 0) ? ((flags & (1u << 9)) != 0) : true);
        liveFxEnabled.store(isV6 ? ((flags & (1u << 11)) != 0) : false);
        wetLowCut.store((flags & (1u << 13)) != 0);
        autoGainMatch.store(isV7 ? ((flags & (1u << 14)) != 0) : false);
        deBreathAmount.store(isV8Plus ? std::clamp(deBr, 0.0f, 1.0f) : 0.0f);
        snapMode.store(std::clamp<int>(snMode, 0, 3));
        captureStartBar.store(std::max<int>(1, stBar));
        masterWetMix.store(std::clamp(wet, 0.0f, 1.0f));
        masterDryGain.store(std::clamp(dry, 0.0f, 1.0f));
        masterOutTrimNorm.store(std::clamp(trimN, 0.0f, 1.0f));
        autoDuckAmount.store(std::clamp(duck, 0.0f, 1.0f));
        smartGateAmount.store(isV4Plus ? std::clamp(gate, 0.0f, 1.0f) : 0.0f);
        presetGenre.store(isV4Plus ? std::clamp<int>(genre, 0, 5) : 0);
        musicalKey.store(isV5Plus ? std::clamp<int>(mKey, 0, 11) : 0);
        musicalScale.store(isV5Plus ? std::clamp<int>(mScale, 0, 4) : 0);
        pumpMode.store(isV5Plus ? std::clamp<int>(pMode, 0, 3) : 0);
        pumpDepth.store(isV5Plus ? std::clamp(pDepth, 0.0f, 1.0f) : 0.55f);
        macroTone.store(isV6 ? std::clamp(mTone, -1.0f, 1.0f) : 0.0f);
        wetWidth.store(isV7 ? std::clamp(wWidth, 0.0f, 2.0f) : 1.0f);
        if (isV7) {
            savedUiWidth.store(std::clamp<int>(uiW, 760, 1800));
            savedUiHeight.store(std::clamp<int>(uiH, 523, 1240));
        }
        favMask.store(isV6 ? (fMask & ((1u << kNumEffects) - 1u)) : 0u);
        if (autoPersistFavorites.load()) {
            loadFavoritesMaskOnly(getFavoritesPath());
        }
        listenArmed.store(decL.empty());

        WinLockGuard lock(dataMutex);
        if (capL.empty()) prepare(sampleRate);
        for (int i = 0; i < kNumEffects; ++i) {
            defaultParams[i] = tmpDef[i];
            liveDefaultParams[i] = tmpDef[i];
        }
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
        compareSlots[0].populated = false;
        compareSlots[1].populated = false;
        compareSlot.store(0);
        selectedRegionId.store(selId);
        renderAllLanesLocked();
        return true;
    }

    // Custom User Preset Persistence (Cross-platform VoxPaint/Presets/*.vxpreset VPPR v1/v2)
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

    bool writeChainPresetToPath(const std::filesystem::path& p, int activeEff) const {
        WinLockGuard lock(dataMutex);
        double dur = std::max(0.1, static_cast<double>(capturedFrames.load()) / sampleRate);
        struct DiskItemV3 {
            int32_t effectId;
            float normStart;
            float normEnd;
            EffectParams params;
            float fadeInMs;
            float fadeOutMs;
            float regionGain;
            uint8_t muted;
            uint8_t locked;
            uint8_t parallelBypassChain;
            uint8_t killDry;
            float regionMix;
        };
        std::vector<DiskItemV3> items;
        if (!regions.empty()) {
            for (const auto& r : regions) {
                DiskItemV3 d{};
                d.effectId   = r.effectId;
                d.normStart  = static_cast<float>(std::clamp(r.startSec / dur, 0.0, 1.0));
                d.normEnd    = static_cast<float>(std::clamp(r.endSec   / dur, 0.0, 1.0));
                d.params     = r.params;
                d.fadeInMs   = r.fadeInMs;
                d.fadeOutMs  = r.fadeOutMs;
                d.regionGain = r.regionGain;
                d.muted      = r.muted ? 1u : 0u;
                d.locked     = r.locked ? 1u : 0u;
                d.parallelBypassChain = r.parallelBypassChain ? 1u : 0u;
                d.killDry    = r.killDry ? 1u : 0u;
                d.regionMix  = r.regionMix;
                items.push_back(d);
            }
        } else {
            int eff = std::clamp(activeEff, 0, kNumEffects - 1);
            DiskItemV3 d{ eff, 0.12f, 0.88f, defaultParams[eff], 24.0f, 32.0f, 1.0f, 0u, 0u, 0u, 0u, 1.0f };
            items.push_back(d);
        }

        std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        uint32_t hdr[3] = { 0x56505052u, 3u, static_cast<uint32_t>(items.size()) }; // VPPR v3
        ofs.write(reinterpret_cast<const char*>(hdr), sizeof(hdr));
        if (!items.empty()) {
            ofs.write(reinterpret_cast<const char*>(items.data()), static_cast<std::streamsize>(items.size() * sizeof(DiskItemV3)));
        }
        return ofs.good();
    }

    bool saveUserChainPreset(int activeEff, std::string& outSavedName) const {
        WinLockGuard lock(dataMutex);
        std::filesystem::path dir = pathFromUtf8(getUserPresetDir());
        auto existing = listUserPresets();
        int idx = static_cast<int>(existing.size()) + 1;
        const char* tagNames[kNumEffects] = {
            "Backverb", "StutterVox", "ThrowVox", "DeepVox", "HighVox", "TapeStop", "Doubler",
            "Phone", "Chop", "Rise", "Freeze", "Warp", "Panning", "Prism",
            "Formant", "Harmony", "Drive", "Orbit8D",
            "Slapback", "Glitch", "AirGlow",
            "Shimmer", "JetSweep", "SubDrop"
        };
        int tagEff = (!regions.empty()) ? regions.back().effectId : std::clamp(activeEff, 0, kNumEffects - 1);
        char nameBuf[96];
        std::snprintf(nameBuf, sizeof(nameBuf), "User_%02d_%s", idx, tagNames[tagEff]);
        outSavedName = nameBuf;
        return writeChainPresetToPath(dir / (outSavedName + ".vxpreset"), activeEff);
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

    bool loadUserPresetFromPath(const std::filesystem::path& p) {
        std::ifstream ifs(p, std::ios::binary);
        if (!ifs) return false;
        uint32_t hdr[3]{};
        if (!ifs.read(reinterpret_cast<char*>(hdr), sizeof(hdr)) || hdr[0] != 0x56505052u) return false;
        uint32_t ver = hdr[1];
        uint32_t cnt = std::min<uint32_t>(hdr[2], 128);
        struct LoadedItem {
            int32_t effectId;
            float normStart;
            float normEnd;
            EffectParams params;
            float fadeInMs;
            float fadeOutMs;
            float regionGain;
            float regionMix;
            bool muted;
            bool locked;
            bool parallelBypassChain;
            bool killDry;
        };
        std::vector<LoadedItem> items;
        items.reserve(cnt);
        if (ver >= 3u) {
            struct DiskItemV3 {
                int32_t effectId;
                float normStart;
                float normEnd;
                EffectParams params;
                float fadeInMs;
                float fadeOutMs;
                float regionGain;
                uint8_t muted;
                uint8_t locked;
                uint8_t parallelBypassChain;
                uint8_t killDry;
                float regionMix;
            };
            std::vector<DiskItemV3> raw(cnt);
            if (cnt > 0 && !ifs.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(cnt * sizeof(DiskItemV3)))) return false;
            for (const auto& d : raw) {
                items.push_back({ d.effectId, d.normStart, d.normEnd, d.params, d.fadeInMs, d.fadeOutMs,
                                  std::clamp(d.regionGain, 0.0f, 1.5f), std::clamp(d.regionMix, 0.0f, 1.0f),
                                  d.muted != 0, d.locked != 0, d.parallelBypassChain != 0, d.killDry != 0 });
            }
        } else if (ver == 2u) {
            struct DiskItemV2 {
                int32_t effectId;
                float normStart;
                float normEnd;
                EffectParams params;
                float fadeInMs;
                float fadeOutMs;
                float regionGain;
                uint8_t muted;
                uint8_t locked;
                uint8_t reserved[2];
            };
            std::vector<DiskItemV2> raw(cnt);
            if (cnt > 0 && !ifs.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(cnt * sizeof(DiskItemV2)))) return false;
            for (const auto& d : raw) {
                items.push_back({ d.effectId, d.normStart, d.normEnd, d.params, d.fadeInMs, d.fadeOutMs,
                                  std::clamp(d.regionGain, 0.0f, 1.5f), 1.0f, d.muted != 0, d.locked != 0, false, false });
            }
        } else {
            struct DiskItem {
                int32_t effectId;
                float normStart;
                float normEnd;
                EffectParams params;
                float fadeInMs;
                float fadeOutMs;
            };
            std::vector<DiskItem> raw(cnt);
            if (cnt > 0 && !ifs.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(cnt * sizeof(DiskItem)))) return false;
            for (const auto& d : raw) {
                items.push_back({ d.effectId, d.normStart, d.normEnd, d.params, d.fadeInMs, d.fadeOutMs, 1.0f, 1.0f, false, false, false, false });
            }
        }

        WinLockGuard lock(dataMutex);
        if (capturedFrames.load() == 0) {
            for (const auto& d : items) {
                int eff = std::clamp<int>(d.effectId, 0, kNumEffects - 1);
                defaultParams[eff] = d.params;
                liveDefaultParams[eff] = d.params;
            }
            return true;
        }
        double dur = static_cast<double>(capturedFrames.load()) / sampleRate;
        undoStack.push_back(regions);
        redoStack.clear();
        std::vector<PaintRegion> keptLocked;
        for (const auto& r : regions) if (r.locked) keptLocked.push_back(r);
        regions = std::move(keptLocked);
        for (const auto& d : items) {
            PaintRegion r;
            r.id = nextRegionId++;
            r.effectId = std::clamp<int>(d.effectId, 0, kNumEffects - 1);
            r.startSec = std::clamp(static_cast<double>(d.normStart) * dur, 0.0, std::max(0.0, dur - 0.06));
            r.endSec   = std::clamp(static_cast<double>(d.normEnd)   * dur, r.startSec + 0.05, dur);
            r.params   = d.params;
            r.fadeInMs = std::clamp(d.fadeInMs, 2.0f, 1500.0f);
            r.fadeOutMs = std::clamp(d.fadeOutMs, 2.0f, 1500.0f);
            r.regionGain = d.regionGain;
            r.regionMix = d.regionMix;
            r.muted = d.muted;
            r.locked = d.locked;
            r.parallelBypassChain = d.parallelBypassChain;
            r.killDry = d.killDry;
            regions.push_back(r);
            selectedRegionId.store(r.id);
        }
        renderAllLanesLocked();
        return true;
    }

    bool loadUserPreset(const std::string& name) {
        return loadUserPresetFromPath(pathFromUtf8(getUserPresetDir()) / (name + ".vxpreset"));
    }

    bool importUserPresetFile(const std::string& filePath) {
        std::filesystem::path src = pathFromUtf8(filePath);
        if (!loadUserPresetFromPath(src)) return false;
        std::error_code ec;
        std::filesystem::path dstDir = pathFromUtf8(getUserPresetDir());
        std::filesystem::path dst = dstDir / src.filename();
        if (src != dst) {
            std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec);
        }
        return true;
    }

    bool exportChainPresetToFile(const std::string& filePath, int activeEff) const {
        return writeChainPresetToPath(pathFromUtf8(filePath), activeEff);
    }

    struct UserDefaultsV1 {
        uint32_t magic = 0x56504431u; // VPD1
        uint32_t flags = 0u;
        int32_t exportModeVal = 0;
        int32_t snapModeVal = 0;
        int32_t genreVal = 0;
        int32_t pumpModeVal = 0;
        float autoDuck = 0.0f;
        float smartGate = 0.0f;
        float pumpDepthVal = 0.55f;
        float masterWet = 1.0f;
        float macroToneVal = 0.0f;
        uint32_t favMaskVal = 0u;
    };

    struct UserDefaultsV2 {
        UserDefaultsV1 v1{};
        float wetWidthVal = 1.0f;
        int32_t uiWidthVal = 900;
        int32_t uiHeightVal = 620;
    };

    struct UserDefaultsV3 {
        UserDefaultsV2 v2{};
        float deBreathVal = 0.0f;
    };

    struct UserPrefsV2 {
        uint32_t magic = 0x56504632u; // VPF2
        uint32_t favMaskVal = 0u;
        int32_t uiWidthVal = 900;
        int32_t uiHeightVal = 620;
    };

    static std::filesystem::path getUserDefaultsPath() {
        return pathFromUtf8(getUserPresetDir()) / "defaults.vpd";
    }

    static std::filesystem::path getFavoritesPath() {
        return pathFromUtf8(getUserPresetDir()) / "favorites.vpf";
    }

    bool saveFavoritesToPath(const std::filesystem::path& p) const {
        UserPrefsV2 pr{};
        pr.favMaskVal  = favMask.load();
        pr.uiWidthVal  = savedUiWidth.load();
        pr.uiHeightVal = savedUiHeight.load();
        std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(reinterpret_cast<const char*>(&pr), sizeof(pr));
        return ofs.good();
    }

    bool saveFavorites() const {
        return saveFavoritesToPath(getFavoritesPath());
    }

    bool loadFavoritesMaskOnly(const std::filesystem::path& p) {
        std::ifstream ifs(p, std::ios::binary);
        if (!ifs) return false;
        UserPrefsV2 pr{};
        ifs.read(reinterpret_cast<char*>(&pr), sizeof(pr));
        if (ifs.gcount() >= 8 && (pr.magic == 0x56504631u || pr.magic == 0x56504632u)) {
            favMask.store(pr.favMaskVal & ((1u << kNumEffects) - 1u));
            return true;
        }
        return false;
    }

    bool loadFavoritesFromPath(const std::filesystem::path& p) {
        std::ifstream ifs(p, std::ios::binary);
        if (!ifs) return false;
        UserPrefsV2 pr{};
        ifs.read(reinterpret_cast<char*>(&pr), sizeof(pr));
        if (ifs.gcount() >= 8 && (pr.magic == 0x56504631u || pr.magic == 0x56504632u)) {
            favMask.store(pr.favMaskVal & ((1u << kNumEffects) - 1u));
            if (pr.magic == 0x56504632u && ifs.gcount() >= static_cast<std::streamsize>(sizeof(UserPrefsV2))) {
                savedUiWidth.store(std::clamp<int>(pr.uiWidthVal, 760, 1800));
                savedUiHeight.store(std::clamp<int>(pr.uiHeightVal, 523, 1240));
            }
            return true;
        }
        return false;
    }

    bool loadFavorites() {
        return loadFavoritesFromPath(getFavoritesPath());
    }

    bool saveUserDefaultsToPath(const std::filesystem::path& p) const {
        UserDefaultsV3 d3{};
        auto& d2 = d3.v2;
        auto& d = d2.v1;
        d.magic = 0x56504433u; // VPD3
        uint32_t fl = 0u;
        if (syncHostBpm.load())         fl |= 1u << 0;
        if (loopPlayback.load())        fl |= 1u << 1;
        if (withSongMode.load())        fl |= 1u << 2;
        if (followHostTransport.load()) fl |= 1u << 3;
        if (export24Bit.load())         fl |= 1u << 4;
        if (wetLowCut.load())           fl |= 1u << 5;
        if (limiterEnabled.load())      fl |= 1u << 6;
        if (chainOverlapFx.load())      fl |= 1u << 7;
        if (autoCaptureOnPlay.load())   fl |= 1u << 8;
        if (autoGainMatch.load())       fl |= 1u << 9;
        d.flags         = fl;
        d.exportModeVal = exportMode.load();
        d.snapModeVal   = snapMode.load();
        d.genreVal      = presetGenre.load();
        d.pumpModeVal   = pumpMode.load();
        d.autoDuck      = autoDuckAmount.load();
        d.smartGate     = smartGateAmount.load();
        d.pumpDepthVal  = pumpDepth.load();
        d.masterWet     = masterWetMix.load();
        d.macroToneVal  = macroTone.load();
        d.favMaskVal    = favMask.load();
        d2.wetWidthVal  = wetWidth.load();
        d2.uiWidthVal   = savedUiWidth.load();
        d2.uiHeightVal  = savedUiHeight.load();
        d3.deBreathVal  = deBreathAmount.load();
        std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
        if (!ofs) return false;
        ofs.write(reinterpret_cast<const char*>(&d3), sizeof(d3));
        return ofs.good();
    }

    bool saveUserDefaults() const {
        return saveUserDefaultsToPath(getUserDefaultsPath());
    }

    bool loadUserDefaultsFromPath(const std::filesystem::path& p) {
        std::ifstream ifs(p, std::ios::binary);
        if (!ifs) return false;
        UserDefaultsV3 d3{};
        ifs.read(reinterpret_cast<char*>(&d3), sizeof(d3));
        auto got = ifs.gcount();
        const auto& d2 = d3.v2;
        const auto& d = d2.v1;
        if (got < static_cast<std::streamsize>(sizeof(UserDefaultsV1))) return false;
        if (d.magic != 0x56504431u && d.magic != 0x56504432u && d.magic != 0x56504433u) return false;
        syncHostBpm.store((d.flags & (1u << 0)) != 0);
        loopPlayback.store((d.flags & (1u << 1)) != 0);
        withSongMode.store((d.flags & (1u << 2)) != 0);
        followHostTransport.store((d.flags & (1u << 3)) != 0);
        export24Bit.store((d.flags & (1u << 4)) != 0);
        wetLowCut.store((d.flags & (1u << 5)) != 0);
        limiterEnabled.store((d.flags & (1u << 6)) != 0);
        chainOverlapFx.store((d.flags & (1u << 7)) != 0);
        if (d.magic == 0x56504433u) {
            autoCaptureOnPlay.store((d.flags & (1u << 8)) != 0);
        }
        autoGainMatch.store((d.flags & (1u << 9)) != 0);
        exportMode.store(std::clamp<int>(d.exportModeVal, 0, 2));
        snapMode.store(std::clamp<int>(d.snapModeVal, 0, 3));
        presetGenre.store(std::clamp<int>(d.genreVal, 0, 5));
        pumpMode.store(std::clamp<int>(d.pumpModeVal, 0, 3));
        autoDuckAmount.store(std::clamp(d.autoDuck, 0.0f, 1.0f));
        smartGateAmount.store(std::clamp(d.smartGate, 0.0f, 1.0f));
        pumpDepth.store(std::clamp(d.pumpDepthVal, 0.0f, 1.0f));
        masterWetMix.store(std::clamp(d.masterWet, 0.0f, 1.0f));
        macroTone.store(std::clamp(d.macroToneVal, -1.0f, 1.0f));
        favMask.store(d.favMaskVal & ((1u << kNumEffects) - 1u));
        if ((d.magic == 0x56504432u || d.magic == 0x56504433u) && got >= static_cast<std::streamsize>(sizeof(UserDefaultsV2))) {
            wetWidth.store(std::clamp(d2.wetWidthVal, 0.0f, 2.0f));
            savedUiWidth.store(std::clamp<int>(d2.uiWidthVal, 760, 1800));
            savedUiHeight.store(std::clamp<int>(d2.uiHeightVal, 523, 1240));
        }
        if (d.magic == 0x56504433u && got >= static_cast<std::streamsize>(sizeof(UserDefaultsV3))) {
            deBreathAmount.store(std::clamp(d3.deBreathVal, 0.0f, 1.0f));
        }
        return true;
    }

    bool loadUserDefaults() {
        return loadUserDefaultsFromPath(getUserDefaultsPath());
    }

private:
    mutable WinLock dataMutex;
    WinLock renderMutex;
    double sampleRate = 44100.0;
    size_t maxFrames = 0;
    static constexpr size_t kListenPreRollFrames = 4096u;
    std::vector<float> capL, capR;
    std::vector<float> listenPreL, listenPreR;
    size_t listenPreW = 0, listenPreCount = 0;
    std::vector<float> dryOverview, dryOverviewR;
    std::vector<float> dryPartOverview, wetSumOverview, unityMixOverview;
    std::vector<float> laneL[kNumEffects], laneR[kNumEffects];
    std::vector<float> wetOverview[kNumEffects], wetOverviewR[kNumEffects];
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
    std::atomic<int>  exportMode{0};
    std::atomic<bool> export24Bit{false};
    std::atomic<bool> wetLowCut{false};
    std::atomic<int>  snapMode{0};
    std::atomic<float> masterWetMix{1.0f};
    std::atomic<float> masterDryGain{1.0f};
    std::atomic<float> masterOutTrimNorm{12.0f / 18.0f};
    std::atomic<float> autoDuckAmount{0.0f};
    std::atomic<float> smartGateAmount{0.0f};
    std::atomic<float> deBreathAmount{0.0f};
    std::atomic<int>   presetGenre{0};
    std::atomic<int>   musicalKey{0};
    std::atomic<int>   musicalScale{0};
    std::atomic<int>   pumpMode{0};
    std::atomic<float> pumpDepth{0.55f};
    std::atomic<bool>  limiterEnabled{true};
    std::atomic<bool>  chainOverlapFx{true};
    std::atomic<bool>  liveFxEnabled{false};
    std::atomic<int>   liveEffectId{kBackverb};
    std::atomic<float> macroTone{0.0f};
    std::atomic<float> wetWidth{1.0f};
    std::atomic<bool>  autoGainMatch{false};
    std::atomic<int>   savedUiWidth{900};
    std::atomic<int>   savedUiHeight{620};
    std::atomic<bool>  autoPersistFavorites{true};
    std::atomic<uint32_t> favMask{0u};

    static void applyWetStereoWidth(float& wL, float& wR, float width) {
        if (std::abs(width - 1.0f) <= 0.005f) return;
        float mid  = 0.5f * (wL + wR);
        float side = 0.5f * (wL - wR) * width;
        wL = mid + side;
        wR = mid - side;
    }
    EffectParams liveDefaultParams[kNumEffects];
    std::atomic<float> liveGrDb{0.0f};
    std::atomic<float> livePhaseCorr{1.0f};
    std::atomic<float> extScLevel{0.0f};
    float extScEnv = 0.0f;
    std::atomic<bool> pendingBpmRender{false};
    struct CompareSlot {
        bool populated = false;
        std::vector<PaintRegion> regs;
        int selRegId = -1;
        EffectParams defs[kNumEffects]{};
        float wetMix = 1.0f, dryGain = 1.0f, trimNorm = 12.0f / 18.0f;
        float macroTone = 0.0f, wetWidth = 1.0f, pumpDepth = 0.55f, autoDuck = 0.0f, smartGate = 0.0f, deBreath = 0.0f;
        int pumpMode = 0;
        bool chainOverlap = true, wetLowCut = false, autoGainMatch = false;
    };
    CompareSlot compareSlots[2];
    std::atomic<int> compareSlot{0};
    float limiterEnv = 0.0f;

    static constexpr size_t kLiveDlyMask = 131071u;
    static constexpr size_t kLiveGrMask  = 16383u;
    static constexpr size_t kLiveCombLens[4] = { 1553u, 1931u, 2287u, 2713u };
    struct LiveDspState {
        std::vector<float> dlyL, dlyR;
        std::vector<float> grL, grR;
        std::vector<float> combL[4], combR[4];
        size_t dlyW = 0, grW = 0;
        size_t combIdx[4]{};
        double ph1 = 0.0, ph2 = 0.0, ph3 = 0.0, ph4 = 0.0;
        double grainPh = 0.0;
        size_t liveFrame = 0;
        size_t stutterHoldIdx = 0;
        float envF = 0.0f, gateEnv = 1.0f;
        float vocEnv[8]{};
        Biquad bpL, bpR, hpL, hpR, lpL, lpR;
        Biquad tiltLoL, tiltLoR, tiltHiL, tiltHiR;
        Biquad modBp[8], carBpL[8], carBpR[8];
        double lastTone = -99.0;
        double lastSr = 0.0;
        int lastEff = -1;
        void init(double sr) {
            dlyL.assign(kLiveDlyMask + 1u, 0.0f);
            dlyR.assign(kLiveDlyMask + 1u, 0.0f);
            grL.assign(kLiveGrMask + 1u, 0.0f);
            grR.assign(kLiveGrMask + 1u, 0.0f);
            for (int c = 0; c < 4; ++c) {
                combL[c].assign(kLiveCombLens[c], 0.0f);
                combR[c].assign(kLiveCombLens[c], 0.0f);
                combIdx[c] = 0u;
            }
            dlyW = grW = liveFrame = stutterHoldIdx = 0u;
            ph1 = ph2 = ph3 = ph4 = grainPh = 0.0;
            envF = 0.0f; gateEnv = 1.0f;
            for (int b = 0; b < 8; ++b) vocEnv[b] = 0.0f;
            lastTone = -99.0;
            lastSr = sr;
            lastEff = -1;
            bpL.reset(); bpR.reset(); hpL.reset(); hpR.reset(); lpL.reset(); lpR.reset();
            tiltLoL.reset(); tiltLoR.reset(); tiltHiL.reset(); tiltHiR.reset();
            static const double kBands[8] = { 190.0, 340.0, 580.0, 960.0, 1580.0, 2550.0, 4100.0, 6600.0 };
            for (int b = 0; b < 8; ++b) {
                modBp[b].setBandPass(sr, kBands[b], 3.4);
                carBpL[b].setBandPass(sr, kBands[b], 3.4);
                carBpR[b].setBandPass(sr, kBands[b], 3.4);
            }
        }
    };
    LiveDspState liveState;
    std::atomic<float> liveScopeBins[kLiveScopeBins]{};
    std::atomic<int> liveScopePos{0};
    std::atomic<bool> autoCaptureOnPlay{true};
    std::atomic<bool> listenArmed{true};
    std::atomic<bool> hostTransportSeen{false};
    std::atomic<bool> autoCapStarted{false};
    std::atomic<bool> pendingFinalizeCapture{false};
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

    std::atomic<bool> livePlayingActive{false};
    std::atomic<bool> snapBypassImmediate{false};
    std::atomic<bool> triggerSlotFade{false};
    float bypassEnv = 0.0f;
    float slotXfade = 1.0f;

    std::mutex asyncMtx, asyncDoneMtx;
    std::condition_variable asyncCv, asyncDoneCv;
    std::thread asyncThread;
    std::atomic<bool> asyncStarted{false};
    std::atomic<bool> asyncStop{false};
    std::atomic<uint64_t> renderGen{0};
    std::atomic<uint64_t> renderEpoch{0};
    std::atomic<uint64_t> completedRenderGen{0};

    void requestAsyncRender() {
        {
            std::lock_guard<std::mutex> lk(asyncMtx);
            renderGen.fetch_add(1);
            if (!asyncStarted.load() && !asyncStop.load()) {
                asyncStarted.store(true);
                asyncThread = std::thread([this]() { asyncWorkerLoop(); });
            }
        }
        asyncCv.notify_one();
    }

    void stopAsyncRenderWorker() {
        if (!asyncStarted.load()) return;
        {
            std::lock_guard<std::mutex> lk(asyncMtx);
            asyncStop.store(true);
        }
        asyncCv.notify_all();
        asyncDoneCv.notify_all();
        if (asyncThread.joinable()) asyncThread.join();
        asyncStarted.store(false);
    }

    void asyncWorkerLoop() {
        uint64_t seenGen = 0;
        for (;;) {
            RenderJobSnapshot snap;
            {
                std::unique_lock<std::mutex> lk(asyncMtx);
                asyncCv.wait(lk, [&]() { return asyncStop.load() || renderGen.load() != seenGen; });
                if (asyncStop.load()) break;
                seenGen = renderGen.load();
            }
            {
                WinLockGuard dlock(dataMutex);
                snap.gen = renderGen.load();
                snap.epoch = renderEpoch.load();
                snap.total = capturedFrames.load();
                snap.sr = sampleRate;
                snap.curBpm = bpm.load();
                snap.gateAmt = smartGateAmount.load();
                snap.deBreathAmt = deBreathAmount.load();
                snap.duckAmt = autoDuckAmount.load();
                snap.doChain = chainOverlapFx.load();
                snap.useLowCut = wetLowCut.load();
                snap.useGainMatch = autoGainMatch.load();
                snap.keyIdx = musicalKey.load();
                snap.scaleIdx = musicalScale.load();
                snap.regs = regions;
                if (snap.total > 0 && capL.size() >= snap.total && capR.size() >= snap.total) {
                    snap.srcL.assign(capL.begin(), capL.begin() + static_cast<std::ptrdiff_t>(snap.total));
                    snap.srcR.assign(capR.begin(), capR.begin() + static_cast<std::ptrdiff_t>(snap.total));
                }
            }
            if (asyncStop.load()) break;
            seenGen = snap.gen;
            if (snap.gen <= completedRenderGen.load()) {
                asyncDoneCv.notify_all();
                continue;
            }
            RenderBuffers out;
            std::atomic<int> kAtom{ snap.keyIdx };
            std::atomic<int> sAtom{ snap.scaleIdx };
            synthesizeSnapshot(snap.srcL, snap.srcR, snap.total, snap.sr, snap.curBpm,
                               snap.gateAmt, snap.deBreathAmt, snap.duckAmt, snap.doChain, snap.useLowCut, snap.useGainMatch,
                               kAtom, sAtom, snap.regs,
                               out.laneL, out.laneR, out.ovL, out.ovR, out.dryMuteGain,
                               out.dryPartOv, out.wetSumOv, out.unityMixOv);
            if (asyncStop.load()) break;
            {
                WinLockGuard dlock(dataMutex);
                if (renderEpoch.load() == snap.epoch &&
                    capturedFrames.load() == snap.total &&
                    renderGen.load() == snap.gen) {
                    commitRenderOutputsLocked(out);
                }
            }
            {
                std::lock_guard<std::mutex> dlk(asyncDoneMtx);
                if (snap.gen > completedRenderGen.load()) completedRenderGen.store(snap.gen);
            }
            asyncDoneCv.notify_all();
        }
    }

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

    void liveSafetyLimit(float& l, float& r) {
        if (!limiterEnabled.load()) {
            liveGrDb.store(0.0f);
            l = softLimit(l);
            r = softLimit(r);
            return;
        }
        float pk = std::max(std::abs(l), std::abs(r));
        float att = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.0005 * sampleRate)));
        float rel = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.065 * sampleRate)));
        limiterEnv = (pk > limiterEnv) ? (att * limiterEnv + (1.0f - att) * pk) : (rel * limiterEnv + (1.0f - rel) * pk);
        constexpr float kCeiling = 0.92f;
        float gain = (limiterEnv > kCeiling) ? (kCeiling / limiterEnv) : 1.0f;
        float grDb = (gain < 0.999f) ? (-20.0f * std::log10(std::max(0.05f, gain))) : 0.0f;
        liveGrDb.store(grDb);
        l = softLimit(l * gain);
        r = softLimit(r * gain);
    }

    static void buildPeakOverviewStereo(const std::vector<float>& srcL, const std::vector<float>& srcR, size_t total, double sr,
                                        std::vector<float>& outOvL, std::vector<float>& outOvR) {
        outOvL.clear();
        outOvR.clear();
        if (total == 0 || srcL.empty()) return;
        size_t binFrames = std::max<size_t>(32, static_cast<size_t>(kOverviewBinSec * sr));
        size_t numOv = (total + binFrames - 1) / binFrames;
        outOvL.assign(numOv, 0.0f);
        outOvR.assign(numOv, 0.0f);
        size_t stride = std::max<size_t>(1, binFrames / 16);
        for (size_t b = 0; b < numOv; ++b) {
            size_t s0 = b * binFrames;
            size_t s1 = std::min(total, s0 + binFrames);
            float pkL = 0.0f, pkR = 0.0f;
            for (size_t s = s0; s < s1; s += stride) {
                float vL = std::abs(srcL[s]);
                float vR = (s < srcR.size()) ? std::abs(srcR[s]) : vL;
                if (vL > pkL) pkL = vL;
                if (vR > pkR) pkR = vR;
            }
            outOvL[b] = std::min(1.0f, pkL);
            outOvR[b] = std::min(1.0f, pkR);
        }
    }

    void rebuildDryOverviewLocked() {
        buildPeakOverviewStereo(capL, capR, capturedFrames.load(), sampleRate, dryOverview, dryOverviewR);
        float maxPk = 0.01f;
        for (size_t i = 0; i < dryOverview.size(); ++i) {
            float v = std::max(dryOverview[i], (i < dryOverviewR.size()) ? dryOverviewR[i] : 0.0f);
            if (v > maxPk) maxPk = v;
        }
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
        bool deepShift = (pitchRatio < 0.82);
        size_t win = std::max<size_t>(256, static_cast<size_t>((deepShift ? 0.036 : 0.026) * sr));
        win = (win / 4) * 4;
        size_t synHop = win / 4;
        size_t tol = std::max<size_t>(64, static_cast<size_t>((deepShift ? 0.012 : 0.010) * sr));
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
                size_t cmpLen = std::clamp(win / 2, static_cast<size_t>(256), static_cast<size_t>((deepShift ? 0.015 : 0.008) * sr));
                double eA = 1e-7;
                for (size_t j = 0; j < cmpLen; j += 2) {
                    float a = (targetContinue + static_cast<int64_t>(j) < static_cast<int64_t>(total) && targetContinue >= 0)
                                ? src[static_cast<size_t>(targetContinue) + j] : 0.0f;
                    eA += static_cast<double>(a) * static_cast<double>(a);
                }
                auto scoreCand = [&](int64_t cand, size_t stride) -> double {
                    if (cand < 0 || cand + static_cast<int64_t>(win) >= static_cast<int64_t>(total)) return -1e9;
                    double dot = 0.0, eB = 1e-7;
                    for (size_t j = 0; j < cmpLen; j += stride) {
                        float a = (targetContinue + static_cast<int64_t>(j) < static_cast<int64_t>(total) && targetContinue >= 0)
                                    ? src[static_cast<size_t>(targetContinue) + j] : 0.0f;
                        float b = src[static_cast<size_t>(cand) + j];
                        dot += static_cast<double>(a) * static_cast<double>(b);
                        eB  += static_cast<double>(b) * static_cast<double>(b);
                    }
                    return dot / std::sqrt(eA * eB);
                };
                double bestCorr = -1e9;
                int64_t coarseBest = nomStart;
                int64_t coarseStep = deepShift ? 2 : 4;
                for (int64_t cand = nomStart - static_cast<int64_t>(tol); cand <= nomStart + static_cast<int64_t>(tol); cand += coarseStep) {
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
            std::vector<float> ap(static_cast<size_t>(std::max(8, dSamp)), 0.0f);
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
            std::vector<float> dlL(static_cast<size_t>(std::max(8, combsL[c])), 0.0f);
            std::vector<float> dlR(static_cast<size_t>(std::max(8, combsR[c])), 0.0f);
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
                    double s1 = static_cast<double>((b - static_cast<size_t>(silentGap) + 1u) * binFrames) / sampleRate;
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
        if (eff == kTapeStop)   { p.dropA = static_cast<int>(nextU() % 3); p.dropB = static_cast<int>(nextU() % 18); p.knob1 = rf(0.28f, 0.80f); p.knob4 = ((nextU() % 4) == 0) ? rf(0.08f, 0.36f) : 0.0f; }
        if (eff == kChop)       { p.dropA = static_cast<int>(nextU() % 4); p.dropB = static_cast<int>(1 + (nextU() % 4)); }
        if (eff == kRise)       { p.dropA = static_cast<int>(nextU() % 3); }
        if (eff == kWarp)       { p.dropA = static_cast<int>(nextU() % 3); }
        if (eff == kPanning)    { p.dropA = static_cast<int>(nextU() % 4); p.dropB = static_cast<int>(1 + (nextU() % 4)); }
        if (eff == kPrism)      { p.dropA = static_cast<int>(nextU() % 4); }
        if (eff == kFormant)    { p.dropA = static_cast<int>(nextU() % 4); p.knob1 = rf(0.24f, 0.80f); }
        if (eff == kHarmony)    { p.dropA = static_cast<int>(nextU() % 5); }
        if (eff == kDrive)      { p.dropA = static_cast<int>(nextU() % 5); p.knob1 = rf(0.32f, 0.72f); }
        if (eff == kOrbit8D)    { p.dropA = static_cast<int>(nextU() % 4); p.dropB = static_cast<int>(nextU() % 5); }
        if (eff == kSlapback)   { p.dropA = static_cast<int>(nextU() % 4); }
        if (eff == kGlitch)     { p.dropA = static_cast<int>(nextU() % 4); p.dropB = static_cast<int>(1 + (nextU() % 4)); }
        if (eff == kAirDeEss)   { p.dropA = static_cast<int>(nextU() % 4); }
        if (eff == kShimmer)    { p.dropA = static_cast<int>(nextU() % 4); }
        if (eff == kJetSweep)   { p.dropA = static_cast<int>(nextU() % 4); p.dropB = static_cast<int>(1 + (nextU() % 4)); }
        if (eff == kSubDrop)    { p.dropA = static_cast<int>(nextU() % 4); }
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
        std::vector<PaintRegion> lockedRegs;
        for (const auto& r : regions) if (r.locked) lockedRegs.push_back(r);
        regions = lockedRegs;

        // Single-lane non-overlapping scheduler: clean breathing room, zero cluttered piles + preserves locked pills
        double lastPlacedEnd = -1.0;
        double minInterGap = (totalDur > 26.0) ? std::clamp(totalDur / 20.0, 1.4, 4.2) : 0.34;
        int maxRegs = static_cast<int>(lockedRegs.size()) + ((totalDur > 26.0) ? 12 : 7);

        auto overlapsLocked = [&](double a, double b) -> bool {
            for (const auto& lr : lockedRegs) {
                if (a < lr.endSec - 0.04 && b > lr.startSec + 0.04) return true;
            }
            return false;
        };
        auto pushClean = [&](int eff, double a, double b, float fin = 28.0f, float fout = 40.0f) -> bool {
            if (static_cast<int>(regions.size()) >= maxRegs) return false;
            double sa = std::max(a, (lastPlacedEnd >= 0.0) ? lastPlacedEnd + 0.08 : 0.0);
            if (b - sa < 0.22) return false;
            if (overlapsLocked(sa, b)) return false;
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
                        size_t pick = (i + static_cast<size_t>(nextU() % static_cast<uint64_t>(midCount))) % static_cast<size_t>(midCount);
                        int eff = midPool[pick];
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

        int genre = std::clamp(presetGenre.load(), 0, 5);
        int shuffled[6]{};
        int introEff = kBackverb, outroEff = kThrowVox;

        if (genre == 1) { // Trap / Mahraganat
            static const int p[6] = { kStutterVox, kSubDrop, kThrowVox, kWarp, kSlapback, kGlitch };
            static const int iC[3] = { kStutterVox, kSubDrop, kBackverb };
            static const int oC[3] = { kThrowVox, kTapeStop, kGlitch };
            for (int k = 0; k < 6; ++k) shuffled[k] = p[k];
            introEff = iC[nextU() % 3]; outroEff = oC[nextU() % 3];
        } else if (genre == 2) { // Pop / R&B
            static const int p[6] = { kHarmony, kShimmer, kHighVox, kAirDeEss, kPanning, kSlapback };
            static const int iC[3] = { kBackverb, kAirDeEss, kShimmer };
            static const int oC[3] = { kThrowVox, kShimmer, kOrbit8D };
            for (int k = 0; k < 6; ++k) shuffled[k] = p[k];
            introEff = iC[nextU() % 3]; outroEff = oC[nextU() % 3];
        } else if (genre == 3) { // Drill / Dark Rap
            static const int p[6] = { kSubDrop, kDeepVox, kPhone, kDrive, kSlapback, kGlitch };
            static const int iC[3] = { kPhone, kBackverb, kSubDrop };
            static const int oC[3] = { kTapeStop, kThrowVox, kSubDrop };
            for (int k = 0; k < 6; ++k) shuffled[k] = p[k];
            introEff = iC[nextU() % 3]; outroEff = oC[nextU() % 3];
        } else if (genre == 4) { // EDM / Hyperpop
            static const int p[6] = { kChop, kPrism, kJetSweep, kGlitch, kOrbit8D, kRise };
            static const int iC[3] = { kRise, kJetSweep, kStutterVox };
            static const int oC[3] = { kShimmer, kThrowVox, kGlitch };
            for (int k = 0; k < 6; ++k) shuffled[k] = p[k];
            introEff = iC[nextU() % 3]; outroEff = oC[nextU() % 3];
        } else if (genre == 5) { // Chill / 8D Ambient
            static const int p[6] = { kOrbit8D, kShimmer, kFreeze, kAirDeEss, kJetSweep, kHarmony };
            static const int iC[3] = { kBackverb, kShimmer, kAirDeEss };
            static const int oC[3] = { kShimmer, kOrbit8D, kFreeze };
            for (int k = 0; k < 6; ++k) shuffled[k] = p[k];
            introEff = iC[nextU() % 3]; outroEff = oC[nextU() % 3];
        } else {
            static const int stylePools[10][6] = {
                { kDoubler,   kPanning,    kShimmer,    kThrowVox,   kHarmony,  kAirDeEss },
                { kStutterVox, kSubDrop,   kDrive,      kThrowVox,   kSlapback, kGlitch   },
                { kPhone,     kWarp,       kOrbit8D,    kThrowVox,   kFormant,  kFreeze   },
                { kHighVox,   kHarmony,    kPrism,      kShimmer,    kOrbit8D,  kAirDeEss },
                { kChop,      kJetSweep,   kGlitch,     kPrism,      kDrive,    kStutterVox},
                { kFreeze,    kShimmer,    kOrbit8D,    kHarmony,    kThrowVox, kSlapback },
                { kFormant,   kSubDrop,    kDeepVox,    kTapeStop,   kThrowVox, kGlitch   },
                { kOrbit8D,   kHarmony,    kJetSweep,   kSlapback,   kThrowVox, kAirDeEss },
                { kDrive,     kPhone,      kSlapback,   kFormant,    kThrowVox, kChop     },
                { kHarmony,   kPrism,      kShimmer,    kBackverb,   kJetSweep, kSubDrop  }
            };
            static const int introChoices[6] = { kBackverb, kRise, kPhone, kStutterVox, kJetSweep, kAirDeEss };
            static const int outroChoices[6] = { kThrowVox, kShimmer, kTapeStop, kBackverb, kOrbit8D, kGlitch };
            int styleIdx = static_cast<int>((salt + nextU()) % 10);
            for (int k = 0; k < 6; ++k) shuffled[k] = stylePools[styleIdx][k];
            introEff = introChoices[nextU() % 6];
            outroEff = outroChoices[nextU() % 6];
        }
        for (int k = 5; k > 0; --k) {
            int j = static_cast<int>(nextU() % static_cast<uint64_t>(k + 1));
            std::swap(shuffled[k], shuffled[j]);
        }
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

    struct RenderBuffers {
        std::vector<float> laneL[kNumEffects], laneR[kNumEffects];
        std::vector<float> ovL[kNumEffects], ovR[kNumEffects];
        std::vector<float> dryMuteGain;
        std::vector<float> dryPartOv, wetSumOv, unityMixOv;
    };

    struct RenderJobSnapshot {
        uint64_t gen = 0;
        uint64_t epoch = 0;
        size_t total = 0;
        double sr = 44100.0;
        double curBpm = 140.0;
        float gateAmt = 0.0f;
        float deBreathAmt = 0.0f;
        float duckAmt = 0.0f;
        bool doChain = true;
        bool useLowCut = false;
        bool useGainMatch = false;
        int keyIdx = 0;
        int scaleIdx = 0;
        std::vector<float> srcL, srcR;
        std::vector<PaintRegion> regs;
    };

    static void synthesizeSnapshot(const std::vector<float>& rawCapL, const std::vector<float>& rawCapR,
                                   size_t total, double synthSr, double curBpm,
                                   float gateAmt, float deBreathAmt, float duckAmt, bool doChain, bool useLowCut, bool useGainMatch,
                                   const std::atomic<int>& synthKey, const std::atomic<int>& synthScale,
                                   const std::vector<PaintRegion>& srcRegs,
                                   std::vector<float> dstLaneL[kNumEffects], std::vector<float> dstLaneR[kNumEffects],
                                   std::vector<float> dstOvL[kNumEffects], std::vector<float> dstOvR[kNumEffects],
                                   std::vector<float>& dstDryMute,
                                   std::vector<float>& dstDryPartOv, std::vector<float>& dstWetSumOv, std::vector<float>& dstUnityMixOv) {
        for (int e = 0; e < kNumEffects; ++e) {
            dstLaneL[e].assign(total, 0.0f);
            dstLaneR[e].assign(total, 0.0f);
            dstOvL[e].clear();
            dstOvR[e].clear();
        }
        dstDryMute.assign(total, 1.0f);
        dstDryPartOv.clear();
        dstWetSumOv.clear();
        dstUnityMixOv.clear();
        if (total == 0) return;

        // Spectral De-Breath Cleaner: attenuates sustained HF unvoiced inhale breaths (>= 42ms, > 1.95kHz) without touching voiced vowels or short consonants
        std::vector<float> cleanCapL, cleanCapR;
        if (deBreathAmt > 0.01f && total > 64 && rawCapL.size() >= total && rawCapR.size() >= total) {
            cleanCapL.assign(rawCapL.begin(), rawCapL.begin() + static_cast<std::ptrdiff_t>(total));
            cleanCapR.assign(rawCapR.begin(), rawCapR.begin() + static_cast<std::ptrdiff_t>(total));
            std::vector<float> voicedBuf(total, 0.0f), breathBuf(total, 0.0f);
            float refPk = 0.02f;
            for (size_t i = 0; i < total; ++i) {
                float m = 0.5f * (cleanCapL[i] + cleanCapR[i]);
                voicedBuf[i] = m;
                breathBuf[i] = m;
                refPk = std::max(refPk, std::max(std::abs(cleanCapL[i]), std::abs(cleanCapR[i])));
            }
            Biquad vHp, vLp, bHp, bLp;
            vHp.setHighPass(synthSr, 85.0);   vLp.setLowPass(synthSr, 920.0);
            bHp.setHighPass(synthSr, 1950.0); bLp.setLowPass(synthSr, 6800.0);
            vHp.processBlock(voicedBuf); vLp.processBlock(voicedBuf);
            bHp.processBlock(breathBuf); bLp.processBlock(breathBuf);

            float att = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.016 * synthSr)));
            float rel = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.045 * synthSr)));
            float gAtt = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.012 * synthSr)));
            float gRel = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.032 * synthSr)));
            size_t minBreathSamples = static_cast<size_t>(0.042 * synthSr);
            float softCap = std::max(0.05f, refPk * 0.42f);
            float vEnv = 0.0f, bEnv = 0.0f, tEnv = 0.0f, gSm = 1.0f;
            size_t breathRun = 0;
            float maxCut = 1.0f - deBreathAmt * 0.84f;
            for (size_t i = 0; i < total; ++i) {
                float vAbs = std::abs(voicedBuf[i]);
                float bAbs = std::abs(breathBuf[i]);
                float tAbs = std::max(std::abs(cleanCapL[i]), std::abs(cleanCapR[i]));
                vEnv = (vAbs > vEnv) ? (att * vEnv + (1.0f - att) * vAbs) : (rel * vEnv + (1.0f - rel) * vAbs);
                bEnv = (bAbs > bEnv) ? (att * bEnv + (1.0f - att) * bAbs) : (rel * bEnv + (1.0f - rel) * bAbs);
                tEnv = (tAbs > tEnv) ? (att * tEnv + (1.0f - att) * tAbs) : (rel * tEnv + (1.0f - rel) * tAbs);
                bool isBreathCond = (bEnv > vEnv * 1.40f + 0.002f) && (bEnv > 0.0025f) && (tEnv < softCap);
                if (isBreathCond) ++breathRun;
                else breathRun = 0;
                float targetG = (breathRun >= minBreathSamples) ? maxCut : 1.0f;
                gSm = (targetG < gSm) ? (gAtt * gSm + (1.0f - gAtt) * targetG) : (gRel * gSm + (1.0f - gRel) * targetG);
                cleanCapL[i] *= gSm;
                cleanCapR[i] *= gSm;
                dstDryMute[i] *= gSm;
            }
        }
        const std::vector<float>& srcCapL = (!cleanCapL.empty()) ? cleanCapL : rawCapL;
        const std::vector<float>& srcCapR = (!cleanCapR.empty()) ? cleanCapR : rawCapR;

        auto findVocalTransient = [&](size_t a, size_t b) -> size_t {
            float mx = 0.001f;
            for (size_t i = a; i < b; i += 8) {
                float v = std::max(std::abs(srcCapL[i]), std::abs(srcCapR[i]));
                if (v > mx) mx = v;
            }
            float thr = std::max(0.012f, mx * 0.22f);
            for (size_t i = a; i < b; ++i) {
                if (std::max(std::abs(srcCapL[i]), std::abs(srcCapR[i])) >= thr) return i;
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
                    float m = 0.5f * (srcCapL[p + k] + srcCapR[p + k]);
                    eSum += m * m;
                }
                if (eSum > bestE) { bestE = eSum; bestPos = p; }
            }
            // Prefer earliest strong syllable that still carries >= 55% of max RMS energy so Stutter grabs the leading consonant+vowel cleanly!
            double threshold = bestE * 0.45;
            for (size_t p = a; p + winLen <= b; p += step) {
                double eSum = 0.0;
                for (size_t k = 0; k < winLen; k += 8) {
                    float m = 0.5f * (srcCapL[p + k] + srcCapR[p + k]);
                    eSum += m * m;
                }
                if (eSum >= threshold) return p;
            }
            return bestPos;
        };

        std::vector<uint8_t> coreMask[kNumEffects];
        auto markCore = [&](int eff, size_t a, size_t b) {
            if (duckAmt <= 0.01f || eff < 0 || eff >= kNumEffects) return;
            if (coreMask[eff].empty()) coreMask[eff].assign(total, 0);
            size_t ca = std::min(a, total), cb = std::min(b, total);
            for (size_t i = ca; i < cb; ++i) coreMask[eff][i] = 1;
        };

        std::vector<PaintRegion> orderedRegs;
        orderedRegs.reserve(srcRegs.size());
        for (const auto& r : srcRegs) if (!r.muted) orderedRegs.push_back(r);
        if (doChain && orderedRegs.size() > 1) {
            std::stable_sort(orderedRegs.begin(), orderedRegs.end(), [](const PaintRegion& a, const PaintRegion& b) {
                int pa = effectChainPass(a.effectId), pb = effectChainPass(b.effectId);
                if (pa != pb) return pa < pb;
                int ra = effectChainRank(a.effectId), rb = effectChainRank(b.effectId);
                if (ra != rb) return ra < rb;
                return a.startSec < b.startSec;
            });
        }

        std::vector<float> busL, busR;
        std::vector<std::pair<double, double>> upstreamSpans;
        std::vector<std::pair<double, double>> deferredPassSpans;
        bool busDirty = false;
        int curPass = -1;

        auto hasUpstreamOverlap = [&](double startS, double endS) -> bool {
            for (const auto& sp : upstreamSpans) {
                if (sp.first < endS - 0.02 && sp.second > startS + 0.02) return true;
            }
            return false;
        };

        auto ensureBusUpToDate = [&]() {
            if (!busDirty && !busL.empty()) return;
            busL.assign(total, 0.0f);
            busR.assign(total, 0.0f);
            for (size_t i = 0; i < total; ++i) {
                float mg = dstDryMute[i];
                busL[i] = srcCapL[i] * mg;
                busR[i] = srcCapR[i] * mg;
            }
            for (int e = 0; e < kNumEffects; ++e) {
                if (dstLaneL[e].size() < total) continue;
                for (size_t i = 0; i < total; ++i) {
                    busL[i] += dstLaneL[e][i];
                    busR[i] += dstLaneR[e][i];
                }
            }
            busDirty = false;
        };

        for (const auto& reg : orderedRegs) {
            if (reg.muted) continue;
            const float rMix = std::clamp(reg.regionMix, 0.0f, 1.0f);
            if (rMix <= 0.001f) continue;
            size_t s0 = static_cast<size_t>(std::max(0.0, reg.startSec) * synthSr);
            size_t s1 = static_cast<size_t>(std::min(static_cast<double>(total) / synthSr, reg.endSec) * synthSr);
            if (s0 >= total || s1 > total || s1 <= s0 + 16) continue;
            size_t len = s1 - s0;
            size_t activeS0 = findVocalTransient(s0, s1);
            size_t edgeIn  = std::min<size_t>(len / 2, std::max<size_t>(16, static_cast<size_t>(std::clamp(reg.fadeInMs,  2.0f, 1500.0f) * 0.001f * synthSr)));
            size_t edgeOut = std::min<size_t>(len / 2, std::max<size_t>(16, static_cast<size_t>(std::clamp(reg.fadeOutMs, 2.0f, 1500.0f) * 0.001f * synthSr)));
            const float rLevel = reg.params.level * std::clamp(reg.regionGain, 0.0f, 1.5f);
            markCore(reg.effectId, s0, s1);

            int regPass = effectChainPass(reg.effectId);
            if (doChain && regPass != curPass) {
                if (!deferredPassSpans.empty()) {
                    upstreamSpans.insert(upstreamSpans.end(), deferredPassSpans.begin(), deferredPassSpans.end());
                    deferredPassSpans.clear();
                    busDirty = true;
                }
                curPass = regPass;
            }

            const bool useChainBus = doChain && !reg.parallelBypassChain && hasUpstreamOverlap(reg.startSec, reg.endSec);
            if (useChainBus) {
                ensureBusUpToDate();
                if (isChainReplacer(reg.effectId)) {
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float keep = 1.0f - env * rMix;
                        for (int pe = 0; pe < kNumEffects; ++pe) {
                            if (pe != reg.effectId && dstLaneL[pe].size() >= total) {
                                dstLaneL[pe][s0 + i] *= keep;
                                dstLaneR[pe][s0 + i] *= keep;
                            }
                        }
                    }
                }
            }
            const std::vector<float>& chInL = useChainBus ? busL : srcCapL;
            const std::vector<float>& chInR = useChainBus ? busR : srcCapR;

            std::vector<float> savedLaneL, savedLaneR, savedDryMute;
            if (rMix < 0.999f || useGainMatch) {
                savedLaneL   = dstLaneL[reg.effectId];
                savedLaneR   = dstLaneR[reg.effectId];
                savedDryMute = dstDryMute;
            }

            switch (reg.effectId) {
                case kBackverb: {
                    // Authentic Reverse Reverb Swell crescendoing INTO the vocal attack (`activeS0`)!
                    double barMult = kBackverbLens[std::clamp(reg.params.dropA, 0, 3)].beatsOrMult;
                    double swellSec = std::clamp((60.0 / curBpm) * 4.0 * barMult, 0.25, 4.5);
                    size_t swellFrames = static_cast<size_t>(synthSr * swellSec);
                    size_t srcLen = (s1 > activeS0 + 32) ? (s1 - activeS0) : len;
                    size_t srcAnchor = (s1 > activeS0 + 32) ? activeS0 : s0;
                    size_t revInLen = std::min<size_t>(srcLen, static_cast<size_t>(1.0 * synthSr));
                    size_t edge = std::min<size_t>(revInLen / 4, static_cast<size_t>(0.025 * synthSr));
                    size_t bufLen = revInLen + swellFrames;
                    std::vector<float> tmpL(bufLen, 0.0f), tmpR(bufLen, 0.0f);
                    float wordPeak = 0.01f;
                    for (size_t i = 0; i < revInLen; ++i) {
                        float w = 1.0f;
                        if (i < edge) w = static_cast<float>(i) / edge;
                        else if (i > revInLen - edge) w = static_cast<float>(revInLen - i) / edge;
                        size_t src = srcAnchor + (revInLen - 1 - i);
                        tmpL[i] = chInL[src] * w;
                        tmpR[i] = chInR[src] * w;
                        wordPeak = std::max(wordPeak, std::max(std::abs(chInL[src]), std::abs(chInR[src])));
                    }
                    // Pre-HPF 220Hz removes low muddy chest boom from the reversed tail before reverb diffusion
                    Biquad preHpL, preHpR;
                    preHpL.setHighPass(synthSr, 220.0); preHpR.setHighPass(synthSr, 220.0);
                    preHpL.processBlock(tmpL); preHpR.processBlock(tmpR);

                    std::vector<float> wetL, wetR;
                    renderDiffusedReverb(tmpL, tmpR, wetL, wetR, synthSr, 0.48f + reg.params.knob1 * 0.52f, reg.params.knob2);
                    Biquad lpL, lpR;
                    double fc = 1100.0 + reg.params.knob2 * reg.params.knob2 * 9800.0;
                    lpL.setLowPass(synthSr, fc); lpR.setLowPass(synthSr, fc);
                    lpL.processBlock(wetL); lpR.processBlock(wetR);

                    size_t overlap = std::min<size_t>(len / 4, static_cast<size_t>(0.055 * synthSr));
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
                    float normGain = std::min(6.0f, (wordPeak * 1.12f) / wetPeak);

                    markCore(kBackverb, startOut, anchorOut);
                    for (size_t i = 0; i < writeSpan; ++i) {
                        size_t dst = startOut + i;
                        size_t srcRev = tailBase + (writeSpan - 1 - i);
                        double u = static_cast<double>(i) / static_cast<double>(writeSpan);
                        float smoothIn = (u < 0.20) ? static_cast<float>(0.5 - 0.5 * std::cos(kPi * (u / 0.20))) : 1.0f;
                        float env = static_cast<float>(std::pow(u, 1.85)) * smoothIn;
                        if (dst > srcAnchor && overlap > 0) {
                            float tailFade = static_cast<float>(anchorOut - dst) / static_cast<float>(overlap);
                            env *= std::clamp(tailFade, 0.0f, 1.0f);
                        }
                        dstLaneL[kBackverb][dst] += wetL[srcRev] * normGain * rLevel * env;
                        dstLaneR[kBackverb][dst] += wetR[srcRev] * normGain * rLevel * env;
                    }
                    applyTremolo(dstLaneL[kBackverb], dstLaneR[kBackverb], startOut, anchorOut, synthSr, curBpm, reg.params.dropB);
                    break;
                }

                case kStutterVox: {
                    // Beat-locked Pre-Word Stutter Repeats (| | | I): repeats the opening syllable UP INTO the word onset without erasing the dry word!
                    int reps = static_cast<int>(kStutterRepeats[std::clamp(reg.params.dropA, 0, 4)].beatsOrMult);
                    double div = kStutterRates[std::clamp(reg.params.dropB, 0, 5)].beatsOrMult;
                    size_t slice = std::max<size_t>(512, static_cast<size_t>((60.0 / curBpm / div) * synthSr));
                    size_t wordOnset = (s1 > activeS0 + 32) ? activeS0 : s0;
                    size_t prePad = static_cast<size_t>(0.008 * synthSr);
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
                        size_t xfMute = std::min<size_t>(outLen / 10, static_cast<size_t>(0.015 * synthSr));
                        for (size_t i = 0; i < outLen; ++i) {
                            float envOut = (i < xfMute) ? float(i) / xfMute : ((i > outLen - xfMute) ? float(outLen - i) / xfMute : 1.0f);
                            dstDryMute[startOut + i] = std::min(dstDryMute[startOut + i], 1.0f - envOut);
                        }
                    }
                    if (outLen < 64) break;

                    size_t revTail = std::min<size_t>(total - startOut, outLen + static_cast<size_t>(0.85 * synthSr));
                    std::vector<float> drySlicesL(revTail, 0.0f), drySlicesR(revTail, 0.0f);
                    size_t xf = std::min<size_t>(slice / 7, static_cast<size_t>(0.009 * synthSr));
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
                        drySlicesL[i] = chInL[src] * win * ramp * gL * 1.18f;
                        drySlicesR[i] = chInR[src] * win * ramp * gR * 1.18f;
                    }
                    markCore(kStutterVox, startOut, startOut + outLen);
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(drySlicesL, drySlicesR, revL, revR, synthSr, 0.45f, 0.75f);
                    float revAmt = reg.params.knob3 * 0.65f;
                    for (size_t i = 0; i < revTail; ++i) {
                        dstLaneL[kStutterVox][startOut + i] += (drySlicesL[i] + revL[i] * revAmt) * rLevel;
                        dstLaneR[kStutterVox][startOut + i] += (drySlicesR[i] + revR[i] * revAmt) * rLevel;
                    }
                    break;
                }

                case kThrowVox: {
                    // Progressive Per-Tap Analog Tape Delay Throws + Vocal-Triggered Tail Ducking!
                    double mult = kThrowTimes[std::clamp(reg.params.dropA, 0, 6)].beatsOrMult;
                    size_t dlySamples = std::max<size_t>(1024, static_cast<size_t>((60.0 / curBpm) * mult * synthSr));
                    float fb = 0.28f + reg.params.knob1 * 0.58f;
                    float delayMix = 0.42f + reg.params.knob3 * 0.58f;
                    size_t maxEchoEnd = std::min(total, s1 + dlySamples * 6);
                    size_t bufLen = maxEchoEnd - s0;
                    if (bufLen <= len) break;

                    std::vector<float> srcL(len), srcR(len);
                    size_t edge = std::min<size_t>(len / 8, static_cast<size_t>(0.020 * synthSr));
                    for (size_t i = 0; i < len; ++i) {
                        float w = (i < edge) ? float(i) / edge : ((i > len - edge) ? float(len - i) / edge : 1.0f);
                        srcL[i] = chInL[s0 + i] * w;
                        srcR[i] = chInR[s0 + i] * w;
                    }
                    Biquad tapHpL, tapHpR;
                    tapHpL.setHighPass(synthSr, 230.0); tapHpR.setHighPass(synthSr, 230.0);
                    tapHpL.processBlock(srcL); tapHpR.processBlock(srcR);

                    std::vector<float> dlyBufL(bufLen, 0.0f), dlyBufR(bufLen, 0.0f);
                    double baseLpf = 1100.0 + reg.params.knob2 * reg.params.knob2 * 9600.0;
                    float tapGain = fb * delayMix;
                    std::vector<float> progL = srcL, progR = srcR;
                    for (int tap = 1; tap <= 6; ++tap) {
                        size_t offset = static_cast<size_t>(tap) * dlySamples;
                        if (offset >= bufLen) break;
                        double tapFc = std::max(480.0, baseLpf * std::pow(0.74, static_cast<double>(tap - 1)));
                        Biquad tLpL, tLpR;
                        tLpL.setLowPass(synthSr, tapFc); tLpR.setLowPass(synthSr, tapFc);
                        tLpL.processBlock(progL); tLpR.processBlock(progR);
                        bool flip = (tap % 2 == 1);
                        float gL = flip ? 0.94f : 0.34f;
                        float gR = flip ? 0.34f : 0.94f;
                        for (size_t i = 0; i < len && (offset + i) < bufLen; ++i) {
                            dlyBufL[offset + i] += progL[i] * tapGain * gL;
                            dlyBufR[offset + i] += progR[i] * tapGain * gR;
                        }
                        tapGain *= fb;
                        if (tapGain < 0.015f) break;
                    }

                    // Automatic dry vocal ducking past the source word so repeats bloom in gaps without muddying the next line
                    float duckEnv = 0.0f;
                    float dAtt = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.010 * synthSr)));
                    float dRel = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.160 * synthSr)));
                    for (size_t i = len; i < bufLen; ++i) {
                        float dryAbs = std::max(std::abs(srcCapL[s0 + i]), std::abs(srcCapR[s0 + i]));
                        duckEnv = (dryAbs > duckEnv) ? (dAtt * duckEnv + (1.0f - dAtt) * dryAbs) : (dRel * duckEnv + (1.0f - dRel) * dryAbs);
                        float duckGain = std::clamp(1.0f - duckEnv * 3.8f, 0.34f, 1.0f);
                        dlyBufL[i] *= duckGain;
                        dlyBufR[i] *= duckGain;
                    }

                    std::vector<float> revL, revR;
                    renderDiffusedReverb(dlyBufL, dlyBufR, revL, revR, synthSr, 0.56f, reg.params.knob2);
                    float revAmt = reg.params.knob4 * 0.72f;
                    float wetGain = rLevel * 1.65f;
                    for (size_t i = 0; i < bufLen; ++i) {
                        dstLaneL[kThrowVox][s0 + i] += (dlyBufL[i] + revL[i] * revAmt) * wetGain;
                        dstLaneR[kThrowVox][s0 + i] += (dlyBufR[i] + revR[i] * revAmt) * wetGain;
                    }
                    break;
                }

                case kDeepVox: {
                    // Video-Accurate DeepVox: Musical In-Tune Sub-Octave (-3..-15st, -12st @75%) + Pure Sub-Chest Core + Formant Throat + Mid Tube Grit + Opto Glue + Tight Dark Room
                    double semitones = std::round(-3.0 - static_cast<double>(reg.params.knob1) * 12.0);
                    double ratio = std::pow(2.0, semitones / 12.0);
                    std::vector<float> monoIn(total);
                    for (size_t i = 0; i < total; ++i) monoIn[i] = 0.5f * (chInL[i] + chInR[i]);

                    std::vector<float> pitchMono;
                    wsolaPitchShift(monoIn.data(), total, s0, len, synthSr, ratio, pitchMono, 0.0);

                    // 1) Pure Sub-Chest Fundamental Anchor (42..180Hz) kept free of harsh saturation mud
                    std::vector<float> subCore = pitchMono;
                    Biquad subHp, subLp;
                    subHp.setHighPass(synthSr, 42.0);
                    subLp.setLowPass(synthSr, 180.0);
                    subHp.processBlock(subCore);
                    subLp.processBlock(subCore);
                    for (float& s : subCore) s = std::tanh(s * 1.45f) * 0.92f;

                    // 2) Formant Throat Cavity + Velvety Dark Contour
                    double throat = std::clamp(static_cast<double>(reg.params.knob2), 0.0, 1.0);
                    double chestFc  = 225.0 - throat * 105.0; // 225Hz -> 120Hz deep chest resonance
                    double hollowFc = 1480.0 - throat * 460.0;
                    double darkLpFc = 5400.0 - throat * 3400.0; // 5400Hz -> 2000Hz dark velvet
                    Biquad cleanHp, subShelf, chestPeak, hollowCut, velvetLp1, velvetLp2;
                    cleanHp.setHighPass(synthSr, 42.0);
                    subShelf.setLowShelf(synthSr, 92.0, 0.8 + throat * 2.6);
                    chestPeak.setPeak(synthSr, chestFc, 1.5 + throat * 3.8, 0.85);
                    hollowCut.setPeak(synthSr, hollowFc, -1.2 - throat * 3.4, 0.85);
                    velvetLp1.setLowPass(synthSr, darkLpFc);
                    velvetLp2.setLowPass(synthSr, darkLpFc + 650.0);
                    cleanHp.processBlock(pitchMono);
                    subShelf.processBlock(pitchMono);
                    chestPeak.processBlock(pitchMono);
                    hollowCut.processBlock(pitchMono);
                    velvetLp1.processBlock(pitchMono);
                    if (throat > 0.30) velvetLp2.processBlock(pitchMono);

                    // 3) Mid-Band Focused Asymmetric Tube Grit (preserves pure bottom weight)
                    float grit = std::clamp(reg.params.knob3, 0.0f, 1.0f);
                    std::vector<float> tubeBand = pitchMono;
                    Biquad gritHp, gritLp;
                    gritHp.setHighPass(synthSr, 145.0);
                    gritLp.setLowPass(synthSr, 4200.0);
                    gritHp.processBlock(tubeBand);
                    gritLp.processBlock(tubeBand);
                    float drive = 1.15f + grit * 3.2f;
                    float invTanh = 1.0f / std::tanh(drive);
                    for (float& g : tubeBand) {
                        float asym = g + 0.14f * grit * g * g;
                        g = std::tanh(asym * drive) * invTanh;
                    }
                    float subBlend = 0.22f + 0.28f * static_cast<float>(throat);
                    float gritMix = 0.14f + 0.48f * grit;

                    // 4) Combine + Smooth Opto Vocal Pocket Glue Compression (headroom-safe)
                    float rmsEnv = 0.0f;
                    float attC = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.012 * synthSr)));
                    float relC = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.095 * synthSr)));
                    for (size_t i = 0; i < len; ++i) {
                        float base = pitchMono[i] * (0.86f - 0.28f * grit) + tubeBand[i] * gritMix + subCore[i] * subBlend;
                        float ax = std::abs(base);
                        rmsEnv = (ax > rmsEnv) ? (attC * rmsEnv + (1.0f - attC) * ax) : (relC * rmsEnv + (1.0f - relC) * ax);
                        float glueG = std::clamp(1.02f / (0.68f + rmsEnv * 2.15f), 0.42f, 1.32f);
                        pitchMono[i] = std::tanh(base * glueG * 0.90f) * 0.88f;
                    }

                    // 5) Tight Dark Chest Room Space + Subtle Haas Glue
                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.75 * synthSr));
                    std::vector<float> dryPaddedL(tailPad, 0.0f), dryPaddedR(tailPad, 0.0f);
                    std::vector<float> roomSeedL(tailPad, 0.0f), roomSeedR(tailPad, 0.0f);
                    size_t haasShift = std::max<size_t>(1, static_cast<size_t>(0.0032 * synthSr));
                    float space = std::clamp(reg.params.knob4, 0.0f, 1.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float v = pitchMono[i] * env;
                        dryPaddedL[i] = v;
                        size_t rSrc = (i >= haasShift) ? (i - haasShift) : 0;
                        float vDelay = (i >= haasShift) ? (pitchMono[rSrc] * cosineFadeEnv(rSrc, len, edgeIn, edgeOut)) : v;
                        dryPaddedR[i] = v * (1.0f - 0.22f * space) + vDelay * (0.22f * space);
                        roomSeedL[i] = dryPaddedL[i];
                        roomSeedR[i] = dryPaddedR[i];
                    }
                    Biquad rmHpL, rmHpR, rmLpL, rmLpR;
                    rmHpL.setHighPass(synthSr, 115.0); rmHpR.setHighPass(synthSr, 115.0);
                    rmLpL.setLowPass(synthSr, 2100.0); rmLpR.setLowPass(synthSr, 2100.0);
                    rmHpL.processBlock(roomSeedL); rmHpR.processBlock(roomSeedR);
                    rmLpL.processBlock(roomSeedL); rmLpR.processBlock(roomSeedR);
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(roomSeedL, roomSeedR, revL, revR, synthSr, 0.22f + space * 0.26f, 0.24f);
                    float spAmt = space * 0.48f;
                    float deepOutGain = rLevel * 0.96f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kDeepVox][s0 + i] += (dryPaddedL[i] + revL[i] * spAmt) * deepOutGain;
                        dstLaneR[kDeepVox][s0 + i] += (dryPaddedR[i] + revR[i] * spAmt) * deepOutGain;
                    }
                    break;
                }

                case kHighVox: {
                    // Video-Accurate Angel HighVox: Musical In-Tune +3..+15st (+12st @75%) + Dual Detune + HF Air Exciter (>3.1kHz) + Smooth Shimmer Plate!
                    double baseSemitones = evalHighVoxSemitones(reg.params.knob1);
                    double baseRatio = std::pow(2.0, baseSemitones / 12.0);
                    float width = std::clamp(reg.params.knob2, 0.0f, 1.0f);
                    float air = std::clamp(reg.params.knob3, 0.0f, 1.0f);
                    float rev = std::clamp(reg.params.knob4, 0.0f, 1.0f);
                    double det = 0.005 * (0.25 + width * 1.05);

                    std::vector<float> wL, wR;
                    wsolaPitchShift(chInL.data(), total, s0, len, synthSr, baseRatio * (1.0 - det), wL, +0.65);
                    wsolaPitchShift(chInR.data(), total, s0, len, synthSr, baseRatio * (1.0 + det), wR, +0.65);

                    // Clean up mud & soften harsh 2.4kHz nasal spike before pure Air Sparkle
                    Biquad hpL, hpR, nasalL, nasalR, airShelfL, airShelfR;
                    hpL.setHighPass(synthSr, 260.0); hpR.setHighPass(synthSr, 260.0);
                    nasalL.setPeak(synthSr, 2350.0, -2.8, 1.15);
                    nasalR.setPeak(synthSr, 2350.0, -2.8, 1.15);
                    airShelfL.setHighShelf(synthSr, 5000.0, air * 6.2);
                    airShelfR.setHighShelf(synthSr, 5000.0, air * 6.2);
                    hpL.processBlock(wL); hpR.processBlock(wR);
                    nasalL.processBlock(wL); nasalR.processBlock(wR);
                    airShelfL.processBlock(wL); airShelfR.processBlock(wR);

                    // Pure High-Frequency Angel Air Exciter (>3.1kHz ONLY — zero harsh low/mid grit!)
                    std::vector<float> airBandL = wL, airBandR = wR;
                    Biquad excHpL, excHpR;
                    excHpL.setHighPass(synthSr, 3100.0); excHpR.setHighPass(synthSr, 3100.0);
                    excHpL.processBlock(airBandL); excHpR.processBlock(airBandR);
                    float excDrive = 1.25f + air * 2.4f;
                    float airMix = 0.08f + air * 0.34f;
                    for (size_t i = 0; i < len; ++i) {
                        wL[i] = wL[i] + airMix * std::tanh(airBandL[i] * excDrive);
                        wR[i] = wR[i] + airMix * std::tanh(airBandR[i] * excDrive);
                    }

                    // Symmetric Stereo Micro-Width + Silky Angel Reverb Veil
                    size_t haasL = std::max<size_t>(1, static_cast<size_t>(0.0020 * synthSr));
                    size_t haasR = static_cast<size_t>((0.0020 + width * 0.0110) * synthSr);
                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(1.15 * synthSr));
                    std::vector<float> outL(tailPad, 0.0f), outR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float mid = 0.5f * (wL[i] + wR[i]);
                        float side = 0.5f * (wL[i] - wR[i]) * (0.4f + width * 1.4f);
                        float sL = (mid + side) * env;
                        float sR = (mid - side) * env;
                        if (i + haasL < tailPad) outL[i + haasL] += sL;
                        if (i + haasR < tailPad) outR[i + haasR] += sR;
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(outL, outR, revL, revR, synthSr, 0.58f, 0.85f);
                    float spAmt = rev * 0.58f;
                    float hiGain = rLevel * 0.86f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kHighVox][s0 + i] += std::tanh((outL[i] + revL[i] * spAmt) * 0.82f) * hiGain;
                        dstLaneR[kHighVox][s0 + i] += std::tanh((outR[i] + revR[i] * spAmt) * 0.82f) * hiGain;
                    }
                    break;
                }

                case kTapeStop: {
                    // Interactive 3-point Magnetic Tape Braking: Speed (dropA), Start Hold (dropB), Mid Curve (knob1), End Floor (knob4), Tone, Wobble!
                    double speedBeats = kTapeLens[std::clamp(reg.params.dropA, 0, 3)].beatsOrMult * 4.0;
                    double speedSec = (60.0 / curBpm) * speedBeats;
                    size_t stopSpan = std::min(len, std::max<size_t>(256, static_cast<size_t>(speedSec * synthSr)));
                    double readIdx = static_cast<double>(s0);
                    double endFloor = std::clamp(static_cast<double>(reg.params.knob4), 0.0, 1.0) * 0.42;
                    float wob = reg.params.knob3 * 0.055f;
                    std::vector<float> wetL(len, 0.0f), wetR(len, 0.0f);
                    Biquad dynLpL, dynLpR;
                    size_t edge = std::min<size_t>(len / 12, static_cast<size_t>(0.015 * synthSr));
                    size_t endTail = std::min<size_t>(len / 6, static_cast<size_t>(0.035 * synthSr));
                    for (size_t i = 0; i < len; ++i) {
                        double p = static_cast<double>(i) / static_cast<double>(stopSpan);
                        double speed = (p < 1.0) ? evalTapeStopCurve(reg.params, p) : endFloor;
                        double flutter = 1.0 + wob * std::sin(2.0 * kPi * 6.5 * (double(i) / synthSr));
                        float env = (i < edge) ? float(i) / edge : 1.0f;
                        float fadeEnd = 1.0f;
                        if (endFloor < 0.015) {
                            fadeEnd = (p < 1.0) ? static_cast<float>(std::min(1.0, (1.0 - p) * 9.0)) : 0.0f;
                        } else if (len > endTail && i >= len - endTail) {
                            fadeEnd = static_cast<float>(len - i) / static_cast<float>(std::max<size_t>(1, endTail));
                        }
                        float sL = cubicHermite(chInL.data(), total, readIdx) * fadeEnd * env;
                        float sR = cubicHermite(chInR.data(), total, readIdx) * fadeEnd * env;

                        if ((i & 31) == 0) {
                            double baseFc = 550.0 + reg.params.knob2 * 13500.0;
                            double sweepFc = 260.0 + baseFc * std::pow(std::max(0.0, speed), 1.35);
                            dynLpL.setLowPass(synthSr, sweepFc);
                            dynLpR.setLowPass(synthSr, sweepFc);
                        }
                        wetL[i] = std::tanh(dynLpL.process(sL) * 1.15f);
                        wetR[i] = std::tanh(dynLpR.process(sR) * 1.15f);
                        readIdx += speed * flutter;
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                    }
                    size_t recover = std::min(total - s1, static_cast<size_t>(0.035 * synthSr));
                    for (size_t i = 0; i < recover; ++i) {
                        float g = static_cast<float>(i) / static_cast<float>(recover);
                        dstDryMute[s1 + i] = std::min(dstDryMute[s1 + i], g);
                    }
                    for (size_t i = 0; i < len; ++i) {
                        dstLaneL[kTapeStop][s0 + i] += wetL[i] * rLevel;
                        dstLaneR[kTapeStop][s0 + i] += wetR[i] * rLevel;
                    }
                    break;
                }

                case kDoubler: {
                    // Organic Dual-Take Vocal Doubler: +/- detuned WSOLA + asymmetric L/R humanize pitch/timing drift + boxy notch + studio plate!
                    double cents = 5.0 + reg.params.knob2 * 14.0;
                    double rL = std::pow(2.0, -cents / 1200.0);
                    double rR = std::pow(2.0, +cents / 1200.0);
                    std::vector<float> wL, wR;
                    wsolaPitchShift(chInL.data(), total, s0, len, synthSr, rL, wL);
                    wsolaPitchShift(chInR.data(), total, s0, len, synthSr, rR, wR);

                    Biquad hpL, hpR, boxL, boxR, lpL, lpR;
                    double fc = 1400.0 + reg.params.knob3 * 12000.0;
                    hpL.setHighPass(synthSr, 170.0);  hpR.setHighPass(synthSr, 170.0);
                    boxL.setPeak(synthSr, 420.0, -1.8, 0.85); boxR = boxL;
                    lpL.setLowPass(synthSr, fc);      lpR.setLowPass(synthSr, fc);
                    hpL.processBlock(wL); hpR.processBlock(wR);
                    boxL.processBlock(wL); boxR.processBlock(wR);
                    lpL.processBlock(wL); lpR.processBlock(wR);

                    double widthFactor = 0.35 + reg.params.knob1 * 0.65;
                    double baseOffL = (0.008 + reg.params.knob1 * 0.011) * synthSr;
                    double baseOffR = (0.015 + reg.params.knob1 * 0.017) * synthSr;
                    double maxModSmp = 0.0030 * synthSr * widthFactor;
                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.042 * synthSr) + static_cast<size_t>(0.9 * synthSr));
                    std::vector<float> outL(tailPad, 0.0f), outR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        double t = static_cast<double>(i) / synthSr;
                        double dOffL = baseOffL + maxModSmp * std::sin(2.0 * kPi * 0.43 * t);
                        double dOffR = baseOffR + maxModSmp * std::cos(2.0 * kPi * 0.61 * t + 0.8);
                        float sL = cubicHermite(wL.data(), len, static_cast<double>(i) - (dOffL - baseOffL));
                        float sR = cubicHermite(wR.data(), len, static_cast<double>(i) - (dOffR - baseOffR));
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        size_t iL = i + static_cast<size_t>(baseOffL);
                        size_t iR = i + static_cast<size_t>(baseOffR);
                        if (iL < tailPad) outL[iL] += sL * env;
                        if (iR < tailPad) outR[iR] += sR * env;
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(outL, outR, revL, revR, synthSr, 0.44f, 0.68f);
                    float spAmt = reg.params.knob4 * 0.54f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kDoubler][s0 + i] += (outL[i] + revL[i] * spAmt) * rLevel;
                        dstLaneR[kDoubler][s0 + i] += (outR[i] + revR[i] * spAmt) * rLevel;
                    }
                    break;
                }

                case kPhone: {
                    // DrawSwell PhoneEffect: Crisp Vintage Receiver Bandpass + Warm Saturation + Safe De-aliased Grit + Room!
                    std::vector<float> bufL(len), bufR(len);
                    for (size_t i = 0; i < len; ++i) {
                        float w = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        bufL[i] = chInL[s0 + i];
                        bufR[i] = chInR[s0 + i];
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - w);
                    }
                    double hpHz = 460.0 + reg.params.knob1 * 380.0;
                    double lpHz = 2150.0 + (1.0f - reg.params.knob1) * 1450.0;
                    Biquad hp1, hp2, lp1, lp2, midPeakL, midPeakR, postLpL, postLpR;
                    hp1.setHighPass(synthSr, hpHz); hp2.setHighPass(synthSr, hpHz);
                    lp1.setLowPass(synthSr, lpHz);  lp2.setLowPass(synthSr, lpHz);
                    midPeakL.setPeak(synthSr, 1320.0, 5.0 + reg.params.knob3 * 4.5, 1.25);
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
                    postLpL.setLowPass(synthSr, 3600.0); postLpR.setLowPass(synthSr, 3600.0);
                    postLpL.processBlock(bufL); postLpR.processBlock(bufR);

                    std::vector<float> revL, revR;
                    renderDiffusedReverb(bufL, bufR, revL, revR, synthSr, 0.34f, 0.42f);
                    float roomAmt = reg.params.knob4 * 0.45f;
                    for (size_t i = 0; i < len; ++i) {
                        dstLaneL[kPhone][s0 + i] += (bufL[i] + revL[i] * roomAmt) * rLevel;
                        dstLaneR[kPhone][s0 + i] += (bufR[i] + revR[i] * roomAmt) * rLevel;
                    }
                    break;
                }

                case kChop: {
                    // DrawSwell ChopEffect: Beat-Synced Rhythmic Trance / Stutter Gate with 4 groove patterns!
                    int pat = std::clamp(reg.params.dropA, 0, 3);
                    double rateDiv = kChopRates[std::clamp(reg.params.dropB, 0, 4)].beatsOrMult;
                    double cycSec = (60.0 / curBpm) / rateDiv;
                    double cycSamp = std::max(64.0, cycSec * synthSr);
                    float depth = 0.35f + reg.params.knob1 * 0.65f;
                    float smoothMs = 0.002f + reg.params.knob2 * 0.020f;
                    double smFrac = std::clamp((smoothMs * synthSr) / cycSamp, 0.02, 0.35);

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
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                        wetL[i] = chInL[s0 + i] * g * env * 1.12f;
                        wetR[i] = chInR[s0 + i] * g * env * 1.12f;
                    }
                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.8 * synthSr));
                    std::vector<float> revInL(tailPad, 0.0f), revInR(tailPad, 0.0f), revL, revR;
                    std::memcpy(revInL.data(), wetL.data(), len * sizeof(float));
                    std::memcpy(revInR.data(), wetR.data(), len * sizeof(float));
                    renderDiffusedReverb(revInL, revInR, revL, revR, synthSr, 0.42f, 0.72f);
                    float sp = reg.params.knob3 * 0.52f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kChop][s0 + i] += (revInL[i] + revL[i] * sp) * rLevel;
                        dstLaneR[kChop][s0 + i] += (revInR[i] + revR[i] * sp) * rLevel;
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

                    size_t win = std::max<size_t>(256, static_cast<size_t>(0.024 * synthSr));
                    win = (win / 4) * 4;
                    size_t hop = win / 4;
                    std::vector<float> hann(win), norm(len, 1e-5f);
                    for (size_t k = 0; k < win; ++k) hann[k] = 0.5f * (1.0f - static_cast<float>(std::cos(2.0 * kPi * k / win)));
                    size_t spanAvail = std::max<size_t>(64, len);
                    size_t tol = std::max<size_t>(48, static_cast<size_t>(0.008 * synthSr));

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
                                float a = (targetCont + int64_t(j) >= 0 && targetCont + int64_t(j) < int64_t(total)) ? chInL[static_cast<size_t>(targetCont) + j] : 0.0f;
                                eA += a * a;
                            }
                            for (int64_t cand = nomStart - static_cast<int64_t>(tol); cand <= nomStart + static_cast<int64_t>(tol); cand += 2) {
                                if (cand < static_cast<int64_t>(s0) || cand + static_cast<int64_t>(win * ratio) >= static_cast<int64_t>(total)) continue;
                                double dot = 0.0, eB = 1e-7;
                                for (size_t j = 0; j < cmpLen; j += 2) {
                                    float a = (targetCont + int64_t(j) >= 0 && targetCont + int64_t(j) < int64_t(total)) ? chInL[static_cast<size_t>(targetCont) + j] : 0.0f;
                                    float b = chInL[static_cast<size_t>(cand) + j];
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
                            wetL[outP + k] += cubicHermite(chInL.data(), total, srcPos) * hann[k];
                            wetR[outP + k] += cubicHermite(chInR.data(), total, srcPos) * hann[k];
                            norm[outP + k] += hann[k];
                        }
                    }
                    Biquad sweepL, sweepR, airL, airR;
                    airL.setHighShelf(synthSr, 3200.0, reg.params.knob3 * 6.5);
                    airR.setHighShelf(synthSr, 3200.0, reg.params.knob3 * 6.5);
                    for (size_t i = 0; i < len; ++i) {
                        double u = static_cast<double>(i) / static_cast<double>(spanAvail);
                        if ((i & 31) == 0) {
                            double sweepFc = 850.0 + std::pow(u, 1.4) * (3400.0 + reg.params.knob3 * 6500.0);
                            sweepL.setLowPass(synthSr, sweepFc, 0.95);
                            sweepR.setLowPass(synthSr, sweepFc, 0.95);
                        }
                        float swell = (1.0f - swellDepth * 0.70f) + swellDepth * 0.95f * static_cast<float>(std::pow(u, 1.15));
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        wetL[i] = airL.process(sweepL.process((wetL[i] / norm[i]) * swell * env));
                        wetR[i] = airR.process(sweepR.process((wetR[i] / norm[i]) * swell * env));
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env * 0.85f);
                    }
                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(1.1 * synthSr));
                    std::vector<float> revInL(tailPad, 0.0f), revInR(tailPad, 0.0f), revL, revR;
                    std::memcpy(revInL.data(), wetL.data(), len * sizeof(float));
                    std::memcpy(revInR.data(), wetR.data(), len * sizeof(float));
                    renderDiffusedReverb(revInL, revInR, revL, revR, synthSr, 0.58f, 0.82f);
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kRise][s0 + i] += (revInL[i] + revL[i] * 0.48f) * rLevel;
                        dstLaneR[kRise][s0 + i] += (revInR[i] + revR[i] * 0.48f) * rLevel;
                    }
                    break;
                }

                case kFreeze: {
                    // Celestial Glass Freeze Pad: 6x Dense Hann OLA + incommensurate L/R walk + click-free ping-pong Shimmer!
                    size_t grainSz = std::max<size_t>(512, static_cast<size_t>((0.068 + reg.params.knob1 * 0.145) * synthSr));
                    size_t maxSafeGrain = (total > 256) ? (total / 4) : 64;
                    grainSz = std::min(grainSz, maxSafeGrain);
                    size_t core = findLoudVocalCore(s0, s1, std::min(len, grainSz));
                    if (core + grainSz * 2 >= total) core = (total > grainSz * 2) ? (total - grainSz * 2) : 0;

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(2.4 * synthSr));
                    std::vector<float> cloudL(tailPad, 0.0f), cloudR(tailPad, 0.0f);
                    std::vector<float> norm(tailPad, 1e-5f);
                    std::vector<float> hann(grainSz);
                    for (size_t k = 0; k < grainSz; ++k) hann[k] = 0.5f * (1.0f - static_cast<float>(std::cos(2.0 * kPi * k / grainSz)));

                    size_t hop = std::max<size_t>(48, grainSz / 6);
                    double driftCents = 4.0 + reg.params.knob2 * 20.0;
                    double ratioL = std::pow(2.0, -driftCents / 1200.0);
                    double ratioR = std::pow(2.0, +driftCents / 1200.0);
                    double jitterMax = static_cast<double>(std::min<size_t>(grainSz / 2, static_cast<size_t>(0.032 * synthSr)));
                    for (size_t outP = 0; outP < tailPad; outP += hop) {
                        double tOut = static_cast<double>(outP) / synthSr;
                        double envFade = 1.0;
                        if (outP > len) {
                            envFade = std::max(0.0, 1.0 - static_cast<double>(outP - len) / std::max<size_t>(1, tailPad - len));
                            envFade = envFade * envFade;
                        } else if (outP < len / 8) {
                            envFade = static_cast<double>(outP) / std::max<size_t>(1, len / 8);
                        }
                        double walkL = 0.5 * (1.0 + std::sin(2.0 * kPi * 0.31 * tOut)) * jitterMax;
                        double walkR = 0.5 * (1.0 + std::sin(2.0 * kPi * 0.47 * tOut + 1.1)) * jitterMax;
                        double startL = static_cast<double>(core) + walkL;
                        double startR = static_cast<double>(core) + walkR;
                        for (size_t k = 0; k < grainSz && outP + k < tailPad; ++k) {
                            float lS = cubicHermite(chInL.data(), total, startL + static_cast<double>(k) * ratioL);
                            float rS = cubicHermite(chInR.data(), total, startR + static_cast<double>(k) * ratioR);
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

                    // Click-free triangle-folded Shimmer octave layer derived from frozen pad
                    std::vector<float> revInL = cloudL, revInR = cloudR;
                    if (reg.params.knob3 > 0.08f) {
                        std::vector<float> shimL, shimR;
                        size_t shLen = std::min(len, total - core);
                        if (shLen > 128) {
                            wsolaPitchShift(chInL.data(), total, core, shLen, synthSr, 2.0, shimL);
                            wsolaPitchShift(chInR.data(), total, core, shLen, synthSr, 2.0, shimR);
                            float shMix = reg.params.knob3 * 0.42f;
                            size_t spanWrap = std::max<size_t>(2, shLen * 2 - 2);
                            for (size_t i = 0; i < tailPad; ++i) {
                                size_t m = i % spanWrap;
                                size_t si = (m < shLen) ? m : (spanWrap - m);
                                float fadeS = (i > len) ? std::max(0.0f, 1.0f - float(i - len) / std::max<size_t>(1, tailPad - len)) : 1.0f;
                                revInL[i] += shimL[si] * shMix * fadeS;
                                revInR[i] += shimR[si] * shMix * fadeS;
                            }
                        }
                    }

                    std::vector<float> revL, revR;
                    renderDiffusedReverb(revInL, revInR, revL, revR, synthSr, 0.80f, 0.72f + reg.params.knob4 * 0.24f);
                    Biquad airL, airR;
                    airL.setHighShelf(synthSr, 3500.0, reg.params.knob4 * 6.5);
                    airR.setHighShelf(synthSr, 3500.0, reg.params.knob4 * 6.5);
                    airL.processBlock(revL); airR.processBlock(revR);
                    float wetMix = 0.35f + reg.params.knob3 * 0.55f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kFreeze][s0 + i] += (cloudL[i] * 0.62f + revL[i] * wetMix) * rLevel;
                        dstLaneR[kFreeze][s0 + i] += (cloudR[i] * 0.62f + revR[i] * wetMix) * rLevel;
                    }
                    break;
                }

                case kWarp: {
                    // DrawSwell WarpEffect: ALIEN Quadrature Phasing Chorus / ROBOT Tuned Chord Vocoder / GIANT Sub Ensemble!
                    int mode = std::clamp(reg.params.dropA, 0, 2);
                    float amt = 0.25f + reg.params.knob1 * 0.75f;
                    double rateHz = 1.4 + reg.params.knob2 * 7.8;
                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.95 * synthSr));
                    std::vector<float> wetL(tailPad, 0.0f), wetR(tailPad, 0.0f);

                    if (mode == 2) {
                        // GIANT: -5st + -12st thick ensemble with stereo Haas width
                        std::vector<float> mIn(total);
                        for (size_t i = 0; i < total; ++i) mIn[i] = 0.5f * (chInL[i] + chInR[i]);
                        std::vector<float> s5, s12;
                        wsolaPitchShift(mIn.data(), total, s0, len, synthSr, std::pow(2.0, -5.0 / 12.0), s5, -0.5);
                        wsolaPitchShift(mIn.data(), total, s0, len, synthSr, 0.5, s12, -0.9);
                        for (size_t i = 0; i < len; ++i) {
                            float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                            float lfo = 1.0f + amt * 0.30f * static_cast<float>(std::sin(2.0 * kPi * rateHz * (double(i) / synthSr)));
                            float comb = 0.75f * s5[i] + 0.45f * s12[i];
                            float combR = (i > 440) ? (0.75f * s5[i - 440] + 0.45f * s12[i - 220]) : comb;
                            wetL[i] = comb * env * lfo * 1.15f;
                            wetR[i] = combR * env * lfo * 1.15f;
                            dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env * amt);
                        }
                    } else if (mode == 1) {
                        // ROBOT: stacked fifth waveguide comb chord (110Hz + 165Hz) + warm vocoder LPF
                        size_t combA = std::max<size_t>(64, static_cast<size_t>(synthSr / 110.0));
                        size_t combB = std::max<size_t>(48, static_cast<size_t>(synthSr / 165.0));
                        std::vector<float> cAL(combA, 0.0f), cAR(combA, 0.0f), cBL(combB, 0.0f), cBR(combB, 0.0f);
                        size_t pA = 0, pB = 0;
                        float fb = 0.64f + amt * 0.22f;
                        Biquad dampL, dampR;
                        dampL.setLowPass(synthSr, 3600.0); dampR.setLowPass(synthSr, 3600.0);
                        for (size_t i = 0; i < len; ++i) {
                            float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                            float ring = 0.58f + 0.42f * static_cast<float>(std::sin(2.0 * kPi * (88.0 + rateHz * 6.0) * (double(i) / synthSr)));
                            float xL = chInL[s0 + i] * ring, xR = chInR[s0 + i] * ring;
                            float yAL = cAL[pA], yAR = cAR[pA], yBL = cBL[pB], yBR = cBR[pB];
                            cAL[pA] = xL + yAL * fb; cAR[pA] = xR + yAR * fb;
                            cBL[pB] = xL + yBL * fb; cBR[pB] = xR + yBR * fb;
                            if (++pA >= combA) pA = 0;
                            if (++pB >= combB) pB = 0;
                            wetL[i] = dampL.process(std::tanh((xL * 0.40f + yAL * 0.55f + yBL * 0.40f) * 1.45f)) * env;
                            wetR[i] = dampR.process(std::tanh((xR * 0.40f + yAR * 0.55f + yBR * 0.40f) * 1.45f)) * env;
                            dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                        }
                    } else {
                        // ALIEN: opposing stereo quadrature FM vibrato + cosmic comb swirl
                        for (size_t i = 0; i < len; ++i) {
                            float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                            double ph = 2.0 * kPi * rateHz * (double(i) / synthSr);
                            double dL = std::sin(ph) * (amt * 0.0105 * synthSr);
                            double dR = std::cos(ph) * (amt * 0.0105 * synthSr);
                            wetL[i] = (0.72f * cubicHermite(chInL.data(), total, static_cast<double>(s0 + i) + dL)
                                     + 0.42f * cubicHermite(chInL.data(), total, static_cast<double>(s0 + i) - dR * 0.65)) * env;
                            wetR[i] = (0.72f * cubicHermite(chInR.data(), total, static_cast<double>(s0 + i) + dR)
                                     + 0.42f * cubicHermite(chInR.data(), total, static_cast<double>(s0 + i) - dL * 0.65)) * env;
                            dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                        }
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(wetL, wetR, revL, revR, synthSr, 0.50f, 0.72f);
                    float spAmt = reg.params.knob3 * 0.58f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kWarp][s0 + i] += (wetL[i] + revL[i] * spAmt) * rLevel;
                        dstLaneR[kWarp][s0 + i] += (wetR[i] + revR[i] * spAmt) * rLevel;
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
                    size_t haasMax = static_cast<size_t>(reg.params.knob3 * 0.011 * synthSr);

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.9 * synthSr));
                    std::vector<float> panL(tailPad, 0.0f), panR(tailPad, 0.0f);
                    float panSm = 0.0f;
                    double smCoeff = 0.002 + (1.0 - smAmt) * 0.045;

                    for (size_t i = 0; i < len; ++i) {
                        double t = static_cast<double>(i) / synthSr;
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
                        float xL = (s0 + i >= dL) ? chInL[s0 + i - dL] : chInL[s0 + i];
                        float xR = (s0 + i >= dR) ? chInR[s0 + i - dR] : chInR[s0 + i];

                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        panL[i] = xL * gL * env;
                        panR[i] = xR * gR * env;
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(panL, panR, revL, revR, synthSr, 0.45f, 0.68f);
                    float sp = reg.params.knob4 * 0.50f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kPanning][s0 + i] += (panL[i] + revL[i] * sp) * rLevel;
                        dstLaneR[kPanning][s0 + i] += (panR[i] + revR[i] * sp) * rLevel;
                    }
                    break;
                }

                case kPrism: {
                    // Celestial 3-Voice Polyphonic Harmonic Stack (Scale-Locked when Scale > Free!)
                    int chord = std::clamp(reg.params.dropA, 0, 3);
                    int mKey = synthKey.load(), mScale = synthScale.load();
                    int ist1 = 7, ist2 = 12, ist3 = 0;
                    if (mScale > 0 && (chord == 1 || chord == 2)) {
                        resolveScaleChordIntervals(mScale, chord == 2 ? 1 : 0, ist1, ist2, ist3);
                    } else if (chord == 1) { ist1 = 4; ist2 = 7; }
                    else if (chord == 2)   { ist1 = 3; ist2 = 7; }
                    else if (chord == 3)   { ist1 = -5; ist2 = 7; }
                    double st1 = (mScale > 0) ? snapMidiOffsetToScale(ist1, mKey, mScale) : static_cast<double>(ist1);
                    double st2 = (mScale > 0) ? snapMidiOffsetToScale(ist2, mKey, mScale) : static_cast<double>(ist2);

                    std::vector<float> monoIn(total);
                    for (size_t i = 0; i < total; ++i) monoIn[i] = 0.5f * (chInL[i] + chInR[i]);
                    std::vector<float> v1, v2, vOct;
                    wsolaPitchShift(monoIn.data(), total, s0, len, synthSr, std::pow(2.0, st1 / 12.0), v1, (st1 < 0) ? -0.4 : 0.45);
                    wsolaPitchShift(monoIn.data(), total, s0, len, synthSr, std::pow(2.0, st2 / 12.0), v2, 0.65);
                    wsolaPitchShift(monoIn.data(), total, s0, len, synthSr, 2.0, vOct, 0.85);

                    float blend = 0.35f + reg.params.knob1 * 0.65f;
                    float wideAmt = reg.params.knob2;
                    size_t haas = static_cast<size_t>(wideAmt * 0.015 * synthSr);
                    size_t tailPad = std::min<size_t>(total - s0, len + haas + static_cast<size_t>(1.25 * synthSr));
                    std::vector<float> stackL(tailPad, 0.0f), stackR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float lCh = (0.58f * v1[i] + 0.36f * v2[i] + 0.28f * vOct[i]) * blend * env;
                        float rCh = (0.58f * v2[i] + 0.36f * v1[i] + 0.28f * vOct[i]) * blend * env;
                        stackL[i] += lCh;
                        if (i + haas < tailPad) stackR[i + haas] += rCh;
                    }
                    Biquad airL, airR;
                    airL.setHighShelf(synthSr, 3800.0, reg.params.knob3 * 6.5);
                    airR.setHighShelf(synthSr, 3800.0, reg.params.knob3 * 6.5);
                    airL.processBlock(stackL); airR.processBlock(stackR);
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(stackL, stackR, revL, revR, synthSr, 0.64f, 0.80f);
                    float spAmt = 0.25f + reg.params.knob3 * 0.55f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kPrism][s0 + i] += (stackL[i] + revL[i] * spAmt) * rLevel;
                        dstLaneR[kPrism][s0 + i] += (stackR[i] + revR[i] * spAmt) * rLevel;
                    }
                    break;
                }

                case kFormant: {
                    // Pitch-Locked WSOLA Synchronous Grain Formant Shifter (-12..+12st) + Vocal Tract Polish!
                    int mode = std::clamp(reg.params.dropA, 0, 3);
                    double shiftSt = (static_cast<double>(reg.params.knob1) - 0.5) * 24.0;
                    double fRatio = std::pow(2.0, shiftSt / 12.0);
                    double toneShift = (static_cast<double>(reg.params.knob2) - 0.5) * 10.0;
                    size_t haas = static_cast<size_t>(reg.params.knob3 * 0.012 * synthSr);

                    size_t win = std::max<size_t>(256, static_cast<size_t>(0.024 * synthSr));
                    win = (win / 4) * 4;
                    size_t hop = win / 4;
                    size_t tol = std::max<size_t>(48, static_cast<size_t>(0.008 * synthSr));
                    std::vector<float> hann(win), fL(len, 0.0f), fR(len, 0.0f), norm(len, 1e-5f);
                    for (size_t k = 0; k < win; ++k) hann[k] = 0.5f * (1.0f - static_cast<float>(std::cos(2.0 * kPi * k / win)));
                    double halfWin = static_cast<double>(win) * 0.5;
                    int64_t bestPrevStart = static_cast<int64_t>(s0);

                    for (size_t outPos = 0; outPos < len; outPos += hop) {
                        int64_t nomStart = static_cast<int64_t>(s0 + outPos);
                        int64_t chosenStart = nomStart;
                        if (outPos > 0) {
                            int64_t targetContinue = bestPrevStart + static_cast<int64_t>(hop);
                            size_t cmpLen = std::min<size_t>(win / 2, 160);
                            double eA = 1e-7;
                            for (size_t j = 0; j < cmpLen; j += 2) {
                                float a = (targetContinue + int64_t(j) >= 0 && targetContinue + int64_t(j) < int64_t(total)) ? chInL[static_cast<size_t>(targetContinue) + j] : 0.0f;
                                eA += static_cast<double>(a) * a;
                            }
                            double bestCorr = -1e9;
                            for (int64_t cand = nomStart - static_cast<int64_t>(tol); cand <= nomStart + static_cast<int64_t>(tol); cand += 2) {
                                if (cand < 0 || cand + static_cast<int64_t>(win) >= static_cast<int64_t>(total)) continue;
                                double dot = 0.0, eB = 1e-7;
                                for (size_t j = 0; j < cmpLen; j += 2) {
                                    float a = (targetContinue + int64_t(j) >= 0 && targetContinue + int64_t(j) < int64_t(total)) ? chInL[static_cast<size_t>(targetContinue) + j] : 0.0f;
                                    float b = chInL[static_cast<size_t>(cand) + j];
                                    dot += static_cast<double>(a) * b;
                                    eB  += static_cast<double>(b) * b;
                                }
                                double c = dot / std::sqrt(eA * eB);
                                if (c > bestCorr) { bestCorr = c; chosenStart = cand; }
                            }
                        }
                        bestPrevStart = chosenStart;
                        for (size_t k = 0; k < win && outPos + k < len; ++k) {
                            double srcPos = static_cast<double>(chosenStart) + halfWin + (static_cast<double>(k) - halfWin) * fRatio;
                            fL[outPos + k] += cubicHermite(chInL.data(), total, srcPos) * hann[k];
                            fR[outPos + k] += cubicHermite(chInR.data(), total, srcPos) * hann[k];
                            norm[outPos + k] += hann[k];
                        }
                    }

                    for (size_t i = 0; i < len; ++i) {
                        fL[i] /= norm[i];
                        fR[i] /= norm[i];
                    }

                    Biquad bodyL, bodyR, airL, airR, formL, formR;
                    double fFreq = (fRatio >= 1.0) ? std::clamp(1150.0 * fRatio, 1150.0, 2900.0) : std::clamp(980.0 * fRatio, 380.0, 980.0);
                    formL.setPeak(synthSr, fFreq, (mode == 3) ? 6.5 : 3.6, (mode == 3) ? 2.2 : 1.1);
                    formR = formL;
                    double bodyDb = (mode == 1) ? 4.8 : (toneShift < 0.0 ? -toneShift * 0.55 : -1.2);
                    double airDb  = (mode == 2) ? (4.5 + toneShift * 0.45) : toneShift;
                    bodyL.setPeak(synthSr, 240.0, bodyDb, 0.85); bodyR = bodyL;
                    airL.setHighShelf(synthSr, 3200.0, airDb);  airR = airL;
                    formL.processBlock(fL); formR.processBlock(fR);
                    bodyL.processBlock(fL); bodyR.processBlock(fR);
                    airL.processBlock(fL);  airR.processBlock(fR);

                    size_t tailPad = std::min<size_t>(total - s0, len + haas + static_cast<size_t>(0.95 * synthSr));
                    std::vector<float> outL(tailPad, 0.0f), outR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float xL = fL[i] * env * 1.12f;
                        float xR = fR[i] * env * 1.12f;
                        if (mode == 3) {
                            xL = std::tanh(xL * 1.45f) * 0.88f;
                            xR = std::tanh(xR * 1.45f) * 0.88f;
                        }
                        outL[i] += xL;
                        if (i + haas < tailPad) outR[i + haas] += xR;
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(outL, outR, revL, revR, synthSr, 0.46f, 0.72f);
                    float spAmt = reg.params.knob4 * 0.56f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kFormant][s0 + i] += (outL[i] + revL[i] * spAmt) * rLevel;
                        dstLaneR[kFormant][s0 + i] += (outR[i] + revR[i] * spAmt) * rLevel;
                    }
                    break;
                }

                case kHarmony: {
                    // Diatonic 3-Voice Chord Choir (Scale-Locked to Musical Key + Scale when active!)
                    int mode = std::clamp(reg.params.dropA, 0, 4);
                    int mKey = synthKey.load(), mScale = synthScale.load();
                    int ist1 = 4, ist2 = 7, ist3 = -12;
                    if (mScale > 0) {
                        resolveScaleChordIntervals(mScale, mode, ist1, ist2, ist3);
                    } else {
                        if (mode == 1)      { ist1 = 3;   ist2 = 7;  ist3 = -12; }
                        else if (mode == 2) { ist1 = -5;  ist2 = 7;  ist3 = 12;  }
                        else if (mode == 3) { ist1 = -12; ist2 = 4;  ist3 = 12;  }
                        else if (mode == 4) { ist1 = 4;   ist2 = 7;  ist3 = 11;  }
                    }
                    double st1 = static_cast<double>(ist1), st2 = static_cast<double>(ist2), st3 = static_cast<double>(ist3);
                    if (mScale > 0) {
                        st1 = snapMidiOffsetToScale(st1, mKey, mScale);
                        st2 = snapMidiOffsetToScale(st2, mKey, mScale);
                    }

                    std::vector<float> monoIn(total);
                    for (size_t i = 0; i < total; ++i) monoIn[i] = 0.5f * (chInL[i] + chInR[i]);
                    std::vector<float> h1, h2, h3;
                    wsolaPitchShift(monoIn.data(), total, s0, len, synthSr, std::pow(2.0, st1 / 12.0), h1, (st1 < 0) ? -0.55 : 0.40);
                    wsolaPitchShift(monoIn.data(), total, s0, len, synthSr, std::pow(2.0, st2 / 12.0), h2, (st2 < 0) ? -0.55 : 0.55);
                    wsolaPitchShift(monoIn.data(), total, s0, len, synthSr, std::pow(2.0, st3 / 12.0), h3, (st3 < 0) ? -0.70 : 0.70);

                    float voiceMix = 0.30f + reg.params.knob1 * 0.72f;
                    float widthAmt = reg.params.knob2;
                    size_t haas1 = static_cast<size_t>(widthAmt * 0.011 * synthSr);
                    size_t haas2 = static_cast<size_t>(widthAmt * 0.018 * synthSr);
                    size_t tailPad = std::min<size_t>(total - s0, len + haas2 + static_cast<size_t>(1.15 * synthSr));
                    std::vector<float> chL(tailPad, 0.0f), chR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float panSpread = 0.35f + widthAmt * 0.55f;
                        float lV = (h1[i] * (0.52f + 0.36f * panSpread) + h2[i] * (0.52f - 0.24f * panSpread) + h3[i] * 0.34f) * voiceMix * env;
                        float rV = (h2[i] * (0.52f + 0.36f * panSpread) + h1[i] * (0.52f - 0.24f * panSpread) + h3[i] * 0.34f) * voiceMix * env;
                        if (i + haas1 < tailPad) chL[i + haas1] += lV;
                        if (i + haas2 < tailPad) chR[i + haas2] += rV;
                    }
                    Biquad airL, airR;
                    double shelfDb = (static_cast<double>(reg.params.knob3) - 0.42) * 8.0;
                    airL.setHighShelf(synthSr, 3200.0, shelfDb);
                    airR.setHighShelf(synthSr, 3200.0, shelfDb);
                    airL.processBlock(chL); airR.processBlock(chR);
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(chL, chR, revL, revR, synthSr, 0.60f, 0.78f);
                    float spAmt = 0.16f + reg.params.knob4 * 0.62f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kHarmony][s0 + i] += (chL[i] + revL[i] * spAmt) * rLevel;
                        dstLaneR[kHarmony][s0 + i] += (chR[i] + revR[i] * spAmt) * rLevel;
                    }
                    break;
                }

                case kDrive: {
                    // 2x Oversampled Analog Tape / Tube / Crunch / Fuzz / Lo-Bit Vocal Saturator!
                    int mode = std::clamp(reg.params.dropA, 0, 4);
                    float drvGain = 1.25f + reg.params.knob1 * reg.params.knob1 * 10.5f;
                    double toneFc = 2200.0 + reg.params.knob2 * reg.params.knob2 * 13800.0;
                    float punchMix = 0.42f + reg.params.knob3 * 0.58f;

                    auto shapeSamp = [&](float x, size_t idx) -> float {
                        if (mode == 0) {
                            float a = (x + 0.14f * x * x) * drvGain;
                            return std::tanh(a) / std::max(0.25f, std::tanh(drvGain));
                        }
                        if (mode == 1) {
                            float a = x * drvGain;
                            return (a >= 0.0f) ? (std::tanh(a * 1.15f) / std::max(0.25f, std::tanh(drvGain)))
                                               : (0.86f * std::tanh(a * 0.85f) / std::max(0.25f, std::tanh(drvGain)));
                        }
                        if (mode == 2) {
                            float a = x * drvGain * 1.25f;
                            return std::clamp(0.65f * a, -0.95f, 0.95f) + 0.35f * std::tanh(a);
                        }
                        if (mode == 3) {
                            float a = (x + 0.35f * std::abs(x)) * drvGain * 1.3f;
                            return std::sin(std::clamp(a * 1.1f, -2.6f, 2.6f)) * 0.78f;
                        }
                        int decimate = std::max(2, 2 + static_cast<int>(reg.params.knob1 * 7.0f));
                        (void)idx;
                        float steps = 28.0f - reg.params.knob1 * 20.0f;
                        float q = std::round(x * steps) / std::max(4.0f, steps);
                        return std::tanh(q * (1.2f + reg.params.knob1 * 2.2f)) * (decimate > 0 ? 1.0f : 1.0f);
                    };

                    std::vector<float> satL(len, 0.0f), satR(len, 0.0f);
                    int holdN = (mode == 4) ? std::max(2, 2 + static_cast<int>(reg.params.knob1 * 6.0f)) : 1;
                    float heldL = 0.0f, heldR = 0.0f;
                    for (size_t i = 0; i < len; ++i) {
                        double p0 = static_cast<double>(s0 + i);
                        float x0L = chInL[s0 + i], x0R = chInR[s0 + i];
                        float xmL = cubicHermite(chInL.data(), total, p0 + 0.5);
                        float xmR = cubicHermite(chInR.data(), total, p0 + 0.5);
                        float y0L = 0.5f * (shapeSamp(x0L, i * 2) + shapeSamp(xmL, i * 2 + 1));
                        float y0R = 0.5f * (shapeSamp(x0R, i * 2) + shapeSamp(xmR, i * 2 + 1));
                        if (mode == 4) {
                            if ((static_cast<int>(i) % holdN) == 0) { heldL = y0L; heldR = y0R; }
                            y0L = heldL; y0R = heldR;
                        }
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        satL[i] = (x0L * (1.0f - punchMix) + y0L * punchMix * 1.15f) * env;
                        satR[i] = (x0R * (1.0f - punchMix) + y0R * punchMix * 1.15f) * env;
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                    }
                    Biquad hpL, hpR, lpL, lpR, bodyL, bodyR;
                    hpL.setHighPass(synthSr, (mode == 0 || mode == 1) ? 95.0 : 180.0); hpR = hpL;
                    lpL.setLowPass(synthSr, toneFc); lpR = lpL;
                    bodyL.setPeak(synthSr, (mode == 0) ? 165.0 : 1850.0, 2.8, 0.9); bodyR = bodyL;
                    hpL.processBlock(satL); hpR.processBlock(satR);
                    bodyL.processBlock(satL); bodyR.processBlock(satR);
                    lpL.processBlock(satL); lpR.processBlock(satR);

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.65 * synthSr));
                    std::vector<float> revInL(tailPad, 0.0f), revInR(tailPad, 0.0f), revL, revR;
                    std::memcpy(revInL.data(), satL.data(), len * sizeof(float));
                    std::memcpy(revInR.data(), satR.data(), len * sizeof(float));
                    renderDiffusedReverb(revInL, revInR, revL, revR, synthSr, 0.34f, 0.58f);
                    float rmAmt = reg.params.knob4 * 0.44f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kDrive][s0 + i] += (revInL[i] + revL[i] * rmAmt) * rLevel;
                        dstLaneR[kDrive][s0 + i] += (revInR[i] + revR[i] * rmAmt) * rLevel;
                    }
                    break;
                }

                case kOrbit8D: {
                    // 3D Binaural 8D Orbit (ITD micro-delay + ILD + Front/Back Pinna Head-Shadow LPF + Room)!
                    int mode = std::clamp(reg.params.dropA, 0, 3);
                    double rateMult = kOrbitRates[std::clamp(reg.params.dropB, 0, 4)].beatsOrMult;
                    double barSec = (60.0 / curBpm) * 4.0;
                    double hz = rateMult / std::max(0.15, barSec);
                    float depthAmt = 0.28f + reg.params.knob1 * 0.72f;
                    float elevAmt  = reg.params.knob2;
                    double maxItdSamp = 0.00068 * synthSr * depthAmt;

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(1.05 * synthSr));
                    std::vector<float> orbL(tailPad, 0.0f), orbR(tailPad, 0.0f);
                    Biquad headL, headR, notchL, notchR;
                    for (size_t i = 0; i < len; ++i) {
                        double t = static_cast<double>(i) / synthSr;
                        double w = 2.0 * kPi * hz * t;
                        if (mode == 3) w += 0.45 * std::sin(2.0 * kPi * (hz * 0.35) * t);
                        double sinV = std::sin(w);
                        double cosV = (mode == 1) ? std::sin(2.0 * w) : std::cos(w);
                        if (mode == 2) sinV = std::tanh(1.45 * sinV);

                        float az = static_cast<float>(std::clamp(sinV * depthAmt, -1.0, 1.0));
                        float fb = static_cast<float>(std::clamp(cosV * depthAmt, -1.0, 1.0));

                        double itdL = (az > 0.0f) ? (az * maxItdSamp) : 0.0;
                        double itdR = (az < 0.0f) ? (-az * maxItdSamp) : 0.0;
                        float sL = cubicHermite(chInL.data(), total, static_cast<double>(s0 + i) - itdL);
                        float sR = cubicHermite(chInR.data(), total, static_cast<double>(s0 + i) - itdR);

                        if ((i & 15) == 0) {
                            float rearAtten = std::max(0.0f, -fb);
                            double baseFc = 17500.0 - rearAtten * (4200.0 + elevAmt * 4200.0);
                            double fcL = std::max(1800.0, baseFc - std::max(0.0f,  az) * 11200.0);
                            double fcR = std::max(1800.0, baseFc - std::max(0.0f, -az) * 11200.0);
                            headL.setLowPass(synthSr, fcL);
                            headR.setLowPass(synthSr, fcR);
                            double nFc = 5200.0 - rearAtten * 1800.0 + az * 650.0;
                            double nDb = -elevAmt * (2.5 + 4.5 * rearAtten);
                            notchL.setPeak(synthSr, nFc, nDb, 2.0);
                            notchR.setPeak(synthSr, nFc, nDb, 2.0);
                        }

                        float fL = notchL.process(headL.process(sL));
                        float fR = notchR.process(headR.process(sR));
                        float ang = (az + 1.0f) * 0.25f * static_cast<float>(kPi);
                        float frontBack = 1.0f - std::max(0.0f, -fb) * 0.22f;
                        float gL = std::cos(ang) * 1.30f * frontBack;
                        float gR = std::sin(ang) * 1.30f * frontBack;
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);

                        orbL[i] = fL * gL * env;
                        orbR[i] = fR * gR * env;
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(orbL, orbR, revL, revR, synthSr, 0.56f, 0.72f);
                    float rmAmt = 0.14f + reg.params.knob3 * 0.54f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kOrbit8D][s0 + i] += (orbL[i] + revL[i] * rmAmt) * rLevel;
                        dstLaneR[kOrbit8D][s0 + i] += (orbR[i] + revR[i] * rmAmt) * rLevel;
                    }
                    break;
                }

                case kSlapback: {
                    // Analog Reel Tape Slapback Echo: fractional wow/flutter drift + warm tape saturation + darker progressive 2nd bounce!
                    double dlySec = kSlapTimes[std::clamp(reg.params.dropA, 0, 3)].beatsOrMult;
                    size_t tapL = std::max<size_t>(256, static_cast<size_t>(dlySec * synthSr));
                    size_t widthOff = static_cast<size_t>(reg.params.knob1 * 0.022 * synthSr);
                    size_t tapR = tapL + widthOff;
                    size_t tap2 = tapL * 2 + widthOff / 2;
                    size_t tailPad = std::min<size_t>(total - s0, len + tap2 + static_cast<size_t>(0.55 * synthSr));
                    std::vector<float> wetSrcL(len, 0.0f), wetSrcR(len, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float rawL = chInL[s0 + i] * env;
                        float rawR = chInR[s0 + i] * env;
                        wetSrcL[i] = std::tanh((rawL + 0.08f * rawL * rawL) * 1.35f) / 1.15f;
                        wetSrcR[i] = std::tanh((rawR + 0.08f * rawR * rawR) * 1.35f) / 1.15f;
                    }
                    std::vector<float> sbL(tailPad, 0.0f), sbR(tailPad, 0.0f), sb2L(tailPad, 0.0f), sb2R(tailPad, 0.0f);
                    double wowAmpSmp = 0.00095 * synthSr;
                    float rep2 = reg.params.knob3 * 0.42f;
                    for (size_t i = 0; i < len; ++i) {
                        double t = static_cast<double>(i) / synthSr;
                        double driftL = wowAmpSmp * std::sin(2.0 * kPi * 0.68 * t);
                        double driftR = wowAmpSmp * std::cos(2.0 * kPi * 1.13 * t);
                        float xL = cubicHermite(wetSrcL.data(), len, static_cast<double>(i) - driftL);
                        float xR = cubicHermite(wetSrcR.data(), len, static_cast<double>(i) - driftR);
                        if (i + tapL < tailPad) sbL[i + tapL] += xL * 0.92f + xR * 0.22f;
                        if (i + tapR < tailPad) sbR[i + tapR] += xR * 0.92f + xL * 0.22f;
                        if (rep2 > 0.03f && i + tap2 < tailPad) {
                            sb2L[i + tap2] += xR * rep2;
                            sb2R[i + tap2] += xL * rep2;
                        }
                    }
                    if (rep2 > 0.03f) {
                        Biquad b2L, b2R;
                        b2L.setLowPass(synthSr, 2900.0); b2R.setLowPass(synthSr, 2900.0);
                        b2L.processBlock(sb2L); b2R.processBlock(sb2R);
                        for (size_t i = 0; i < tailPad; ++i) { sbL[i] += sb2L[i]; sbR[i] += sb2R[i]; }
                    }
                    Biquad hpL, hpR, lpL, lpR;
                    double lpfFc = 1400.0 + reg.params.knob2 * reg.params.knob2 * 7200.0;
                    hpL.setHighPass(synthSr, 240.0); hpR.setHighPass(synthSr, 240.0);
                    lpL.setLowPass(synthSr, lpfFc);  lpR.setLowPass(synthSr, lpfFc);
                    hpL.processBlock(sbL); hpR.processBlock(sbR);
                    lpL.processBlock(sbL); lpR.processBlock(sbR);
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(sbL, sbR, revL, revR, synthSr, 0.34f, 0.60f);
                    float rmAmt = reg.params.knob4 * 0.42f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kSlapback][s0 + i] += (sbL[i] + revL[i] * rmAmt) * rLevel;
                        dstLaneR[kSlapback][s0 + i] += (sbR[i] + revR[i] * rmAmt) * rLevel;
                    }
                    break;
                }

                case kGlitch: {
                    // Beat-Synced Glitch / Reverse Slice Roll Transition Engine!
                    int pat = std::clamp(reg.params.dropA, 0, 3);
                    double div = kGlitchRates[std::clamp(reg.params.dropB, 0, 4)].beatsOrMult;
                    size_t sliceLen = std::max<size_t>(512, static_cast<size_t>((60.0 / curBpm / div) * synthSr));
                    sliceLen = std::min(sliceLen, std::max<size_t>(512, len / 2));
                    float revProb = reg.params.knob1;
                    float scatAmt = reg.params.knob2;

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.75 * synthSr));
                    std::vector<float> glL(tailPad, 0.0f), glR(tailPad, 0.0f);
                    size_t xf = std::min<size_t>(sliceLen / 6, static_cast<size_t>(0.008 * synthSr));

                    for (size_t i = 0; i < len; ++i) {
                        size_t sliceIdx = i / sliceLen;
                        size_t posInSl  = i % sliceLen;
                        size_t baseSrc  = s0 + (sliceIdx * sliceLen);
                        if (pat == 1) baseSrc = activeS0 + ((sliceIdx % 2 == 0) ? 0 : sliceLen / 2);

                        bool doReverse = (pat == 0) ? ((sliceIdx % 2) == 1 && revProb > 0.15f)
                                                    : (static_cast<int>((sliceIdx * 7 + 3) % 10) < static_cast<int>(revProb * 10.0f));
                        double readOff = doReverse ? static_cast<double>(sliceLen - 1 - posInSl) : static_cast<double>(posInSl);
                        if (pat == 2 && (sliceIdx % 3 == 2)) readOff *= 1.5; // pitch burst +7st
                        else if (pat == 3 && (sliceIdx % 2 == 0)) readOff = std::fmod(readOff * 2.0, static_cast<double>(sliceLen));

                        float xL = cubicHermite(chInL.data(), total, std::clamp(static_cast<double>(baseSrc) + readOff, 0.0, static_cast<double>(total - 1)));
                        float xR = cubicHermite(chInR.data(), total, std::clamp(static_cast<double>(baseSrc) + readOff, 0.0, static_cast<double>(total - 1)));

                        float slWin = 1.0f;
                        if (posInSl < xf) slWin = 0.5f * (1.0f - static_cast<float>(std::cos(kPi * posInSl / xf)));
                        else if (posInSl > sliceLen - xf) slWin = 0.5f * (1.0f - static_cast<float>(std::cos(kPi * (sliceLen - posInSl) / xf)));

                        float pan = ((sliceIdx % 2 == 0) ? -1.0f : 1.0f) * scatAmt * 0.85f;
                        float gL = std::sqrt(0.5f * std::clamp(1.0f - pan, 0.0f, 2.0f));
                        float gR = std::sqrt(0.5f * std::clamp(1.0f + pan, 0.0f, 2.0f));
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        glL[i] = xL * slWin * env * gL * 1.15f;
                        glR[i] = xR * slWin * env * gR * 1.15f;
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(glL, glR, revL, revR, synthSr, 0.45f, 0.78f);
                    float sp = reg.params.knob3 * 0.50f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kGlitch][s0 + i] += (glL[i] + revL[i] * sp) * rLevel;
                        dstLaneR[kGlitch][s0 + i] += (glR[i] + revR[i] * sp) * rLevel;
                    }
                    break;
                }

                case kAirDeEss: {
                    // Silk Exciter + Dynamic Sibilance De-Esser (6-9kHz detector + 10-14kHz airy gloss)
                    int mode = std::clamp(reg.params.dropA, 0, 3);
                    float airAmt   = reg.params.knob1;
                    float deEssAmt = reg.params.knob2;
                    float focAmt   = reg.params.knob3;

                    std::vector<float> bufL(len), bufR(len), sibL(len), sibR(len);
                    for (size_t i = 0; i < len; ++i) {
                        bufL[i] = sibL[i] = chInL[s0 + i];
                        bufR[i] = sibR[i] = chInR[s0 + i];
                    }
                    Biquad sibHp, sibLp;
                    sibHp.setHighPass(synthSr, 5400.0);
                    sibLp.setLowPass(synthSr, 9600.0);
                    sibHp.processBlock(sibL); sibLp.processBlock(sibL);
                    Biquad sibHpR = sibHp, sibLpR = sibLp;
                    sibHpR.processBlock(sibR); sibLpR.processBlock(sibR);

                    float envS = 0.0f;
                    float attS = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.0015 * synthSr)));
                    float relS = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.045 * synthSr)));
                    for (size_t i = 0; i < len; ++i) {
                        float det = std::max(std::abs(sibL[i]), std::abs(sibR[i]));
                        envS = (det > envS) ? (attS * envS + (1.0f - attS) * det) : (relS * envS + (1.0f - relS) * det);
                        float over = std::clamp((envS - 0.035f) * 6.5f, 0.0f, 1.0f);
                        float cut = over * deEssAmt * 0.72f;
                        bufL[i] -= sibL[i] * cut;
                        bufR[i] -= sibR[i] * cut;
                    }

                    Biquad subCleanL, subCleanR, presL, presR, airL, airR;
                    subCleanL.setHighPass(synthSr, (mode == 3) ? 85.0 : 120.0); subCleanR = subCleanL;
                    double presDb = focAmt * ((mode == 2) ? 5.2 : 3.5);
                    double airFc  = (mode == 0) ? 9500.0 : ((mode == 1) ? 7500.0 : ((mode == 2) ? 6200.0 : 4800.0));
                    double airDb  = airAmt * ((mode == 1) ? 7.5 : 5.8);
                    presL.setPeak(synthSr, 2400.0, presDb, 0.9); presR = presL;
                    airL.setHighShelf(synthSr, airFc, airDb);    airR = airL;
                    subCleanL.processBlock(bufL); subCleanR.processBlock(bufR);
                    presL.processBlock(bufL);     presR.processBlock(bufR);
                    airL.processBlock(bufL);      airR.processBlock(bufR);

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.75 * synthSr));
                    std::vector<float> outL(tailPad, 0.0f), outR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        // Gentle harmonic air sheen
                        float sheenL = std::tanh(sibL[i] * 2.4f) * (airAmt * 0.14f);
                        float sheenR = std::tanh(sibR[i] * 2.4f) * (airAmt * 0.14f);
                        outL[i] = (bufL[i] + sheenL * (1.0f - deEssAmt * 0.5f)) * env;
                        outR[i] = (bufR[i] + sheenR * (1.0f - deEssAmt * 0.5f)) * env;
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(outL, outR, revL, revR, synthSr, 0.44f, 0.85f);
                    float haloAmt = reg.params.knob4 * 0.48f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kAirDeEss][s0 + i] += (outL[i] + revL[i] * haloAmt) * rLevel;
                        dstLaneR[kAirDeEss][s0 + i] += (outR[i] + revR[i] * haloAmt) * rLevel;
                    }
                    break;
                }

                case kShimmer: {
                    // Celestial Octave Shimmer Reverb Cloud (+12st + +7st / -12st lush tail)
                    int mode = std::clamp(reg.params.dropA, 0, 3);
                    std::vector<float> monoIn(total);
                    for (size_t i = 0; i < total; ++i) monoIn[i] = 0.5f * (chInL[i] + chInR[i]);
                    std::vector<float> octUp, fifthOrDown;
                    wsolaPitchShift(monoIn.data(), total, s0, len, synthSr, 2.0, octUp, 0.75);
                    double secRatio = (mode == 1) ? std::pow(2.0, 7.0 / 12.0) : ((mode == 2) ? 0.5 : 2.0);
                    wsolaPitchShift(monoIn.data(), total, s0, len, synthSr, secRatio, fifthOrDown, (secRatio < 1.0) ? -0.4 : 0.65);

                    float decay = 0.52f + reg.params.knob1 * 0.42f;
                    float shimMix = reg.params.knob2;
                    size_t extraTail = static_cast<size_t>((1.6 + reg.params.knob1 * 2.1) * synthSr);
                    size_t tailPad = std::min<size_t>(total - s0, len + extraTail);
                    std::vector<float> feedL(tailPad, 0.0f), feedR(tailPad, 0.0f);
                    size_t haas = static_cast<size_t>(0.014 * synthSr);

                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float dryM = 0.5f * (chInL[s0 + i] + chInR[s0 + i]);
                        float shL = (dryM * (1.0f - shimMix * 0.55f) + octUp[i] * shimMix * 0.85f + fifthOrDown[i] * (mode == 1 || mode == 2 ? shimMix * 0.45f : 0.0f)) * env;
                        float shR = (dryM * (1.0f - shimMix * 0.55f) + octUp[i] * shimMix * 0.75f + fifthOrDown[i] * (mode == 1 || mode == 2 ? shimMix * 0.55f : 0.0f)) * env;
                        feedL[i] += shL;
                        if (i + haas < tailPad) feedR[i + haas] += shR;
                    }
                    Biquad hpL, hpR, lpL, lpR;
                    hpL.setHighPass(synthSr, (mode == 2) ? 140.0 : 280.0); hpR = hpL;
                    double lpfFc = (mode == 3) ? 4500.0 : (3600.0 + reg.params.knob3 * reg.params.knob3 * 12000.0);
                    lpL.setLowPass(synthSr, lpfFc); lpR = lpL;
                    hpL.processBlock(feedL); hpR.processBlock(feedR);
                    lpL.processBlock(feedL); lpR.processBlock(feedR);

                    std::vector<float> revL, revR;
                    renderDiffusedReverb(feedL, feedR, revL, revR, synthSr, decay, 0.55f + reg.params.knob3 * 0.42f, 0.024f);
                    float depth = 0.45f + reg.params.knob4 * 0.85f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        double t = static_cast<double>(i) / synthSr;
                        float mod = 0.88f + 0.12f * static_cast<float>(std::sin(2.0 * kPi * 0.45 * t));
                        dstLaneL[kShimmer][s0 + i] += revL[i] * depth * mod * rLevel;
                        dstLaneR[kShimmer][s0 + i] += revR[i] * depth * (2.0f - mod) * rLevel;
                    }
                    break;
                }

                case kJetSweep: {
                    // BPM-Synced Stereo Through-Zero Metallic Flanger + Cascaded Phaser Sweep
                    int mode = std::clamp(reg.params.dropA, 0, 3);
                    double rateMult = kJetRates[std::clamp(reg.params.dropB, 0, 4)].beatsOrMult;
                    double barSec = (60.0 / curBpm) * 4.0;
                    double hz = rateMult / std::max(0.15, barSec);
                    float depthAmt = 0.25f + reg.params.knob1 * 0.75f;
                    float fb = (reg.params.knob2 - 0.12f) * 0.82f;
                    fb = std::clamp(fb, -0.78f, 0.82f);
                    double stOff = reg.params.knob3 * kPi * 0.85;

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.75 * synthSr));
                    std::vector<float> jetL(tailPad, 0.0f), jetR(tailPad, 0.0f);
                    const size_t maxDel = static_cast<size_t>(0.020 * synthSr) + 32;
                    std::vector<float> dlL(maxDel, 0.0f), dlR(maxDel, 0.0f);
                    size_t wr = 0;
                    Biquad phL[4], phR[4];

                    for (size_t i = 0; i < len; ++i) {
                        double t = static_cast<double>(i) / synthSr;
                        double lfoL = 0.5 + 0.5 * std::sin(2.0 * kPi * hz * t);
                        double lfoR = 0.5 + 0.5 * std::sin(2.0 * kPi * hz * t + stOff);
                        if (mode == 2) {
                            double saw = std::fmod(hz * t, 1.0);
                            lfoL = saw;
                            lfoR = std::fmod(hz * t + stOff / (2.0 * kPi), 1.0);
                        }

                        float xL = chInL[s0 + i], xR = chInR[s0 + i];
                        float outS_L = xL, outS_R = xR;

                        if (mode != 1) { // Flanger / Jet / Dual
                            double delSampL = (0.00035 + lfoL * 0.0068 * depthAmt) * synthSr;
                            double delSampR = (0.00035 + lfoR * 0.0068 * depthAmt) * synthSr;
                            auto readRing = [&](const std::vector<float>& ring, double dS) -> float {
                                double rp = static_cast<double>(wr) - dS;
                                while (rp < 0.0) rp += static_cast<double>(maxDel);
                                size_t i0 = static_cast<size_t>(rp) % maxDel;
                                size_t i1 = (i0 + 1) % maxDel;
                                double frac = rp - std::floor(rp);
                                return ring[i0] * static_cast<float>(1.0 - frac) + ring[i1] * static_cast<float>(frac);
                            };
                            float yL = readRing(dlL, delSampL);
                            float yR = readRing(dlR, delSampR);
                            dlL[wr] = std::tanh(xL + yL * fb);
                            dlR[wr] = std::tanh(xR + yR * fb);
                            wr = (wr + 1) % maxDel;
                            outS_L = (xL + yL * 0.92f) * 0.68f;
                            outS_R = (xR + yR * 0.92f) * 0.68f;
                        }
                        if (mode == 1 || mode == 3) { // Multi-stage notch phaser sweep
                            if ((i & 7) == 0) {
                                double fcL = 240.0 * std::pow(18.0, lfoL * depthAmt + (1.0 - depthAmt) * 0.3);
                                double fcR = 240.0 * std::pow(18.0, lfoR * depthAmt + (1.0 - depthAmt) * 0.3);
                                for (int s = 0; s < 4; ++s) {
                                    phL[s].setNotch(synthSr, std::min(synthSr * 0.42, fcL * (1.0 + s * 0.55)), 1.9);
                                    phR[s].setNotch(synthSr, std::min(synthSr * 0.42, fcR * (1.0 + s * 0.55)), 1.9);
                                }
                            }
                            float pL = outS_L, pR = outS_R;
                            for (int s = 0; s < 4; ++s) { pL = phL[s].process(pL); pR = phR[s].process(pR); }
                            outS_L = (outS_L * 0.45f + pL * 0.95f) * 0.95f;
                            outS_R = (outS_R * 0.45f + pR * 0.95f) * 0.95f;
                        }

                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        jetL[i] = outS_L * env;
                        jetR[i] = outS_R * env;
                        dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(jetL, jetR, revL, revR, synthSr, 0.38f, 0.68f);
                    float sp = reg.params.knob4 * 0.46f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kJetSweep][s0 + i] += (jetL[i] + revL[i] * sp) * rLevel;
                        dstLaneR[kJetSweep][s0 + i] += (jetR[i] + revR[i] * sp) * rLevel;
                    }
                    break;
                }

                case kSubDrop: {
                    // 808 Sub Octave Divider + Trap Growl Sub Layer (-12st WSOLA + Sine/Growl Sub Synth)
                    int mode = std::clamp(reg.params.dropA, 0, 3);
                    float subMix  = 0.35f + reg.params.knob1 * 0.70f;
                    float growl   = reg.params.knob2;
                    float tight   = reg.params.knob3;

                    std::vector<float> monoIn(total);
                    for (size_t i = 0; i < total; ++i) monoIn[i] = 0.5f * (chInL[i] + chInR[i]);
                    std::vector<float> octDown;
                    wsolaPitchShift(monoIn.data(), total, s0, len, synthSr, 0.5, octDown, -0.70);

                    // Phase-flip octave-down sub-harmonic generator
                    std::vector<float> subOsc(len, 0.0f);
                    bool flipSign = false;
                    float prevM = 0.0f, envSub = 0.0f;
                    float attSub = std::exp(-1.0f / static_cast<float>(std::max(1.0, (0.002 + tight * 0.006) * synthSr)));
                    float relSub = std::exp(-1.0f / static_cast<float>(std::max(1.0, (0.14 - tight * 0.09) * synthSr)));
                    for (size_t i = 0; i < len; ++i) {
                        float x = monoIn[s0 + i];
                        if (prevM <= 0.0f && x > 0.0f) flipSign = !flipSign;
                        prevM = x;
                        float ax = std::abs(x);
                        envSub = (ax > envSub) ? (attSub * envSub + (1.0f - attSub) * ax) : (relSub * envSub + (1.0f - relSub) * ax);
                        subOsc[i] = (flipSign ? 1.0f : -1.0f) * envSub;
                    }
                    Biquad subLp, subHp;
                    subHp.setHighPass(synthSr, 32.0);
                    subLp.setLowPass(synthSr, (mode == 1 || mode == 2) ? 210.0 : 125.0, 0.85);
                    subHp.processBlock(subOsc);
                    subLp.processBlock(subOsc);

                    size_t tailPad = std::min<size_t>(total - s0, len + static_cast<size_t>(0.75 * synthSr));
                    std::vector<float> sdL(tailPad, 0.0f), sdR(tailPad, 0.0f);
                    for (size_t i = 0; i < len; ++i) {
                        float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                        float rawSub = (octDown[i] * 0.72f + subOsc[i] * (mode == 3 ? 1.25f : 0.95f)) * subMix;
                        float sat = std::tanh(rawSub * (1.2f + growl * 3.8f));
                        float cleanL = chInL[s0 + i] * 0.25f + sat * 0.95f;
                        float cleanR = chInR[s0 + i] * 0.25f + sat * 0.95f;
                        if (mode == 2) { cleanL = std::tanh(cleanL * 1.6f); cleanR = std::tanh(cleanR * 1.6f); }
                        sdL[i] = cleanL * env;
                        sdR[i] = cleanR * env;
                    }
                    std::vector<float> revL, revR;
                    renderDiffusedReverb(sdL, sdR, revL, revR, synthSr, 0.42f, 0.45f);
                    float rmAmt = reg.params.knob4 * 0.44f;
                    for (size_t i = 0; i < tailPad; ++i) {
                        dstLaneL[kSubDrop][s0 + i] += (sdL[i] + revL[i] * rmAmt) * rLevel;
                        dstLaneR[kSubDrop][s0 + i] += (sdR[i] + revR[i] * rmAmt) * rLevel;
                    }
                    break;
                }
            }
            if (reg.killDry) {
                for (size_t i = 0; i < len; ++i) {
                    float env = cosineFadeEnv(i, len, edgeIn, edgeOut);
                    dstDryMute[s0 + i] = std::min(dstDryMute[s0 + i], 1.0f - env);
                }
            }
            if (rMix < 0.999f) {
                float invMix = 1.0f - rMix;
                for (size_t i = 0; i < total; ++i) {
                    dstLaneL[reg.effectId][i] = savedLaneL[i] + (dstLaneL[reg.effectId][i] - savedLaneL[i]) * rMix;
                    dstLaneR[reg.effectId][i] = savedLaneR[i] + (dstLaneR[reg.effectId][i] - savedLaneR[i]) * rMix;
                    dstDryMute[i] = savedDryMute[i] * invMix + dstDryMute[i] * rMix;
                }
            }
            if (useGainMatch && len > 32) {
                double drySq = 0.0, mixSq = 0.0;
                for (size_t i = 0; i < len; ++i) {
                    size_t idx = s0 + i;
                    float dL = srcCapL[idx], dR = srcCapR[idx];
                    float mG = dstDryMute[idx];
                    float aL = dstLaneL[reg.effectId][idx] - savedLaneL[idx];
                    float aR = dstLaneR[reg.effectId][idx] - savedLaneR[idx];
                    float cL = dL * mG + aL;
                    float cR = dR * mG + aR;
                    drySq += static_cast<double>(dL * dL + dR * dR);
                    mixSq += static_cast<double>(cL * cL + cR * cR);
                }
                if (drySq > 1e-4 && mixSq > 1e-4) {
                    float rmsRatio = static_cast<float>(std::sqrt(drySq / mixSq));
                    float matchG = std::clamp(rmsRatio, 0.35f, 1.65f);
                    if (std::abs(matchG - 1.0f) > 0.02f) {
                        size_t tailEnd = std::min<size_t>(total, s1 + static_cast<size_t>(4.0 * synthSr));
                        size_t edgeFade = std::min<size_t>(128u, len / 4u);
                        for (size_t idx = s0; idx < tailEnd; ++idx) {
                            float env = 1.0f;
                            if (edgeFade > 0 && idx < s0 + edgeFade) {
                                env = static_cast<float>(idx - s0) / static_cast<float>(edgeFade);
                            }
                            float sc = 1.0f + (matchG - 1.0f) * env;
                            dstLaneL[reg.effectId][idx] = savedLaneL[idx] + (dstLaneL[reg.effectId][idx] - savedLaneL[idx]) * sc;
                            dstLaneR[reg.effectId][idx] = savedLaneR[idx] + (dstLaneR[reg.effectId][idx] - savedLaneR[idx]) * sc;
                            if (idx < s1 && matchG < 1.0f) {
                                dstDryMute[idx] *= (1.0f + (matchG - 1.0f) * env);
                            }
                        }
                    }
                }
            }
            if (doChain) {
                if (regPass == 1) {
                    deferredPassSpans.emplace_back(reg.startSec, reg.endSec);
                } else {
                    upstreamSpans.emplace_back(reg.startSec, reg.endSec);
                    busDirty = true;
                }
            }
        }

        // Smart Vocal Noise Gate: cleans quiet mic hiss / breath noise between sung phrases across rendered wet lanes & dry transitions
        if (gateAmt > 0.01f && total > 32) {
            float refPk = 0.02f;
            for (size_t i = 0; i < total; i += 4) {
                float pk = std::max(std::abs(srcCapL[i]), std::abs(srcCapR[i]));
                if (pk > refPk) refPk = pk;
            }
            float att = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.003 * synthSr)));
            float rel = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.115 * synthSr)));
            size_t holdSamples = static_cast<size_t>(0.045 * synthSr);
            float thr = std::max(0.005f, refPk * (0.03f + gateAmt * 0.12f));
            float env = 0.0f;
            size_t holdLeft = 0;
            std::vector<float> gateEnv(total, 1.0f);
            float minFloor = 1.0f - gateAmt * 0.94f;
            for (size_t i = 0; i < total; ++i) {
                float v = std::max(std::abs(srcCapL[i]), std::abs(srcCapR[i]));
                env = (v > env) ? (att * env + (1.0f - att) * v) : (rel * env + (1.0f - rel) * v);
                if (env >= thr) holdLeft = holdSamples;
                else if (holdLeft > 0) --holdLeft;
                float gTarget = (holdLeft > 0 || env >= thr) ? 1.0f
                              : std::clamp(minFloor + (1.0f - minFloor) * (env / std::max(1e-4f, thr)), minFloor, 1.0f);
                gateEnv[i] = gTarget;
                dstDryMute[i] = std::min(dstDryMute[i], gTarget);
            }
            for (int e = 0; e < kNumEffects; ++e) {
                if (dstLaneL[e].size() < total) continue;
                for (size_t i = 0; i < total; ++i) {
                    if (coreMask[e].empty() || coreMask[e][i] != 0) {
                        dstLaneL[e][i] *= gateEnv[i];
                        dstLaneR[e][i] *= gateEnv[i];
                    }
                }
            }
        }

        // Auto-Duck Sidechain Tail Cleaner: cleanly ducks spillover tails outside core srcRegs when dry vocal phrases re-enter
        if (duckAmt > 0.01f && total > 32) {
            float dryRefPk = 0.02f;
            for (size_t i = 0; i < total; i += 4) {
                float d = std::max(std::abs(srcCapL[i]), std::abs(srcCapR[i])) * ((dstDryMute[i] > 0.25f) ? dstDryMute[i] : 0.0f);
                if (d > dryRefPk) dryRefPk = d;
            }
            float att = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.005 * synthSr)));
            float rel = std::exp(-1.0f / static_cast<float>(std::max(1.0, 0.145 * synthSr)));
            float env = 0.0f;
            float thr = std::max(0.015f, dryRefPk * 0.18f);
            float scaleNorm = 1.0f / std::max(0.04f, dryRefPk * 0.55f);
            std::vector<float> duckGain(total, 1.0f);
            for (size_t i = 0; i < total; ++i) {
                float dKey = std::max(std::abs(srcCapL[i]), std::abs(srcCapR[i])) * ((dstDryMute[i] > 0.25f) ? dstDryMute[i] : 0.0f);
                env = (dKey > env) ? (att * env + (1.0f - att) * dKey) : (rel * env + (1.0f - rel) * dKey);
                float over = std::clamp((env - thr) * scaleNorm, 0.0f, 1.0f);
                duckGain[i] = 1.0f - duckAmt * 0.86f * over;
            }
            for (int e = 0; e < kNumEffects; ++e) {
                if (coreMask[e].empty()) continue;
                for (size_t i = 0; i < total; ++i) {
                    if (coreMask[e][i] == 0) {
                        dstLaneL[e][i] *= duckGain[i];
                        dstLaneR[e][i] *= duckGain[i];
                    }
                }
            }
        }

        for (int e = 0; e < kNumEffects; ++e) {
            bool used = false;
            for (const auto& r : srcRegs) if (r.effectId == e && !r.muted) { used = true; break; }
            if (used) {
                if (useLowCut && e != kSubDrop) {
                    Biquad hpfL, hpfR;
                    hpfL.setHighPass(synthSr, 90.0, 0.707);
                    hpfR = hpfL;
                    for (size_t i = 0; i < total; ++i) {
                        dstLaneL[e][i] = hpfL.process(dstLaneL[e][i]);
                        dstLaneR[e][i] = hpfR.process(dstLaneR[e][i]);
                    }
                }
                buildPeakOverviewStereo(dstLaneL[e], dstLaneR[e], total, synthSr, dstOvL[e], dstOvR[e]);
            }
        }
        if (total > 0) {
            size_t binFrames = std::max<size_t>(32, static_cast<size_t>(kOverviewBinSec * synthSr));
            size_t numOv = (total + binFrames - 1) / binFrames;
            dstDryPartOv.assign(numOv, 0.0f);
            dstWetSumOv.assign(numOv, 0.0f);
            dstUnityMixOv.assign(numOv, 0.0f);
            size_t stride = std::max<size_t>(1, binFrames / 16);
            for (size_t b = 0; b < numOv; ++b) {
                size_t s0 = b * binFrames;
                size_t s1 = std::min(total, s0 + binFrames);
                float dPk = 0.0f, wPk = 0.0f, mPk = 0.0f;
                for (size_t s = s0; s < s1; s += stride) {
                    float mg = dstDryMute[s];
                    float dl = rawCapL[s] * mg;
                    float dr = ((s < rawCapR.size()) ? rawCapR[s] : rawCapL[s]) * mg;
                    float wl = 0.0f, wr = 0.0f;
                    for (int e = 0; e < kNumEffects; ++e) {
                        if (s < dstLaneL[e].size()) { wl += dstLaneL[e][s]; wr += dstLaneR[e][s]; }
                    }
                    dPk = std::max(dPk, std::max(std::abs(dl), std::abs(dr)));
                    wPk = std::max(wPk, std::max(std::abs(wl), std::abs(wr)));
                    mPk = std::max(mPk, std::max(std::abs(dl + wl), std::abs(dr + wr)));
                }
                dstDryPartOv[b] = dPk;
                dstWetSumOv[b]  = wPk;
                dstUnityMixOv[b] = mPk;
            }
        }
        }

    void commitRenderOutputsLocked(RenderBuffers& buf) {
        WinLockGuard rlock(renderMutex);
        for (int e = 0; e < kNumEffects; ++e) {
            laneL[e].swap(buf.laneL[e]);
            laneR[e].swap(buf.laneR[e]);
            wetOverview[e].swap(buf.ovL[e]);
            wetOverviewR[e].swap(buf.ovR[e]);
        }
        dryMuteGain.swap(buf.dryMuteGain);
        dryPartOverview.swap(buf.dryPartOv);
        wetSumOverview.swap(buf.wetSumOv);
        unityMixOverview.swap(buf.unityMixOv);
    }

    void renderAllLanesLocked() {
        renderEpoch.fetch_add(1);
        renderGen.fetch_add(1);
        RenderBuffers tmp;
        size_t total = capturedFrames.load();
        double sr = sampleRate;
        double curBpm = bpm.load();
        float gateAmt = smartGateAmount.load();
        float deBrAmt = deBreathAmount.load();
        float duckAmt = autoDuckAmount.load();
        bool doChain = chainOverlapFx.load();
        bool useLowCut = wetLowCut.load();
        bool useGainMatch = autoGainMatch.load();
        std::atomic<int> kSync{ musicalKey.load() };
        std::atomic<int> sSync{ musicalScale.load() };
        synthesizeSnapshot(capL, capR, total, sr, curBpm, gateAmt, deBrAmt, duckAmt, doChain, useLowCut, useGainMatch,
                           kSync, sSync, regions,
                           tmp.laneL, tmp.laneR, tmp.ovL, tmp.ovR, tmp.dryMuteGain,
                           tmp.dryPartOv, tmp.wetSumOv, tmp.unityMixOv);
        commitRenderOutputsLocked(tmp);
        {
            std::lock_guard<std::mutex> dlk(asyncDoneMtx);
            uint64_t curG = renderGen.load();
            if (curG > completedRenderGen.load()) completedRenderGen.store(curG);
        }
        asyncDoneCv.notify_all();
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
