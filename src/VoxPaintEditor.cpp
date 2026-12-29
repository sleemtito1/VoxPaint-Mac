// src/VoxPaintEditor.cpp
#include "VoxPaintEditor.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#endif

namespace voxpaint {

namespace {
#ifdef _WIN32
static constexpr UINT_PTR kCursorSubclassId = 0x56504355u;

static LRESULT CALLBACK voxPaintCursorSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                                   UINT_PTR uIdSubclass, DWORD_PTR dwRefData) {
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(hwnd, voxPaintCursorSubclassProc, uIdSubclass);
    } else if (msg == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT) {
        auto* ed = reinterpret_cast<VoxPaintEditor*>(dwRefData);
        if (ed && ed->isOsCursorHiddenForBrush()) {
            ::SetCursor(nullptr);
            return TRUE;
        }
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}
#endif
inline juce::Colour colRGB(uint32_t rgb, float a = 1.0f) {
    return juce::Colour(rgb | 0xFF000000u).withAlpha(a);
}
inline juce::Colour colF(float r, float g, float b, float a = 1.0f) {
    return juce::Colour::fromFloatRGBA(
        std::clamp(r, 0.0f, 1.0f), std::clamp(g, 0.0f, 1.0f),
        std::clamp(b, 0.0f, 1.0f), std::clamp(a, 0.0f, 1.0f));
}
inline void drawEllipticalRadialGlow(juce::Graphics& g, float cx, float cy, float rx, float ry,
                                     juce::Colour inner, juce::Colour outer) {
    if (rx <= 1.0f || ry <= 1.0f) return;
    g.saveState();
    g.addTransform(juce::AffineTransform::scale(1.0f, ry / rx, cx, cy));
    juce::ColourGradient grad(inner, cx, cy, outer, cx + rx, cy, true);
    g.setGradientFill(grad);
    g.fillEllipse(cx - rx, cy - rx, rx * 2.0f, rx * 2.0f);
    g.restoreState();
}
inline void clipRectF(juce::Graphics& g, float x, float y, float w, float h) {
    juce::Path p; p.addRectangle(x, y, w, h); g.reduceClipRegion(p);
}
} // namespace

VoxPaintEditor::VoxPaintEditor(VoxPaintProcessor& proc)
    : juce::AudioProcessorEditor(&proc), processor(proc), engine(&proc.getEngine()) {
    lastTick = std::chrono::steady_clock::now();
    formatManager.registerBasicFormats();

    logoPathPill  = buildLogoJucePath(kLogoPillFigs,  kLogoPillFigCount,  kLogoPillCmds);
    logoPathDark  = buildLogoJucePath(kLogoDarkFigs,  kLogoDarkFigCount,  kLogoDarkCmds);
    logoPathWhite = buildLogoJucePath(kLogoWhiteFigs, kLogoWhiteFigCount, kLogoWhiteCmds);

    setWantsKeyboardFocus(true);
    int initW = engine ? engine->getSavedUiWidth() : kUiWidth;
    int initH = engine ? engine->getSavedUiHeight() : kUiHeight;
    setSize(initW, initH);
    setResizable(true, true);
    setResizeLimits(760, 523, 1800, 1240);
    if (auto* c = getConstrainer()) {
        c->setFixedAspectRatio(static_cast<double>(kUiWidth) / static_cast<double>(kUiHeight));
    }

    updateLayout();
    startTimerHz(60);
    syncWin32CursorSubclass();
}

VoxPaintEditor::~VoxPaintEditor() {
    stopTimer();
    clearWin32CursorSubclass();
}

void VoxPaintEditor::resized() {
    updateLayout();
    syncWin32CursorSubclass();
    if (editorInteractiveReady && engine && getWidth() >= 760 && getHeight() >= 523) {
        engine->setSavedUiSize(getWidth(), getHeight(), true);
    }
}

void VoxPaintEditor::parentHierarchyChanged() {
    syncWin32CursorSubclass();
}

void VoxPaintEditor::syncWin32CursorSubclass() {
#ifdef _WIN32
    HWND newHwnd = nullptr;
    if (auto* peer = getPeer()) {
        newHwnd = static_cast<HWND>(peer->getNativeHandle());
    }
    if (newHwnd == static_cast<HWND>(attachedPeerHwnd)) return;
    clearWin32CursorSubclass();
    if (newHwnd != nullptr && ::IsWindow(newHwnd)) {
        if (SetWindowSubclass(newHwnd, voxPaintCursorSubclassProc, kCursorSubclassId, reinterpret_cast<DWORD_PTR>(this))) {
            attachedPeerHwnd = newHwnd;
        }
    }
#endif
}

void VoxPaintEditor::clearWin32CursorSubclass() {
#ifdef _WIN32
    if (attachedPeerHwnd != nullptr) {
        HWND hwnd = static_cast<HWND>(attachedPeerHwnd);
        if (::IsWindow(hwnd)) {
            RemoveWindowSubclass(hwnd, voxPaintCursorSubclassProc, kCursorSubclassId);
        }
        attachedPeerHwnd = nullptr;
    }
#endif
}

void VoxPaintEditor::timerCallback() {
    editorInteractiveReady = true;
    auto now = std::chrono::steady_clock::now();
    float dtSec = std::clamp(std::chrono::duration<float>(now - lastTick).count(), 0.001f, 0.05f);
    lastTick = now;
    animClock += dtSec;

    if (std::abs(tabTarget - tabScroll) > 0.25f) {
        tabScroll += (tabTarget - tabScroll) * std::min(1.0f, dtSec * 14.0f);
    } else {
        tabScroll = tabTarget;
    }
    for (int i = 0; i < kNumEffects; ++i) {
        float targetG = (i == activeEffect) ? 1.0f : (i == hoverTab ? 0.45f : 0.0f);
        tabGlow[i] += (targetG - tabGlow[i]) * std::min(1.0f, dtSec * 12.0f);
    }
    if (rippleProg < 1.0f) rippleProg = std::min(1.0f, rippleProg + dtSec * 3.0f);
    if (hitFlash > 0.0f)   hitFlash   = std::max(0.0f, hitFlash - dtSec * 3.2f);
    if (defaultSavedFlash > 0.0f) defaultSavedFlash = std::max(0.0f, defaultSavedFlash - dtSec);

    if (engine) {
        engine->consumePendingBpmRender();
        if (engine->consumePendingFinalizeCapture()) {
            viewStartSec = 0.0;
            viewDurSec = std::max(2.0, engine->getCaptureSeconds());
        }
        bool capNow = engine->isCapturing();
        size_t curFrames = engine->getCapturedFrames();
        if ((wasCapturing && !capNow && curFrames > 0) || (!capNow && curFrames > 0 && curFrames != lastKnownCapFrames)) {
            viewStartSec = 0.0;
            viewDurSec = std::max(2.0, engine->getCaptureSeconds());
        }
        lastKnownCapFrames = curFrames;
        wasCapturing = capNow;
        if (capNow) {
            viewDurSec = std::max(6.0, engine->getCaptureSeconds() * 1.15);
            viewStartSec = 0.0;
        }
    }
    updateLayout();
    repaint();
}

juce::Point<float> VoxPaintEditor::toLogical(const juce::MouseEvent& e) const {
    float w = std::max(1.0f, static_cast<float>(getWidth()));
    float h = std::max(1.0f, static_cast<float>(getHeight()));
    return { e.position.x * (static_cast<float>(kUiWidth) / w),
             e.position.y * (static_cast<float>(kUiHeight) / h) };
}

void VoxPaintEditor::updateLayout() {
    float w = static_cast<float>(kUiWidth);
    float h = static_cast<float>(kUiHeight);

    rcLogo = { 24.0f, 12.0f, 278.0f, 88.0f };
    {
        float sigY0 = 67.5f;
        rcSig = { 26.0f, sigY0, 202.0f, sigY0 + 18.0f };
    }

    float ux = w - 24.0f;
    rcSettings  = { ux - 26.0f, 14.0f, ux, 38.0f }; ux -= 32.0f;
    rcHelp      = { ux - 26.0f, 14.0f, ux, 38.0f }; ux -= 34.0f;
    rcBpm       = { ux - 74.0f, 14.0f, ux, 38.0f }; ux -= 80.0f;
    rcClear     = { ux - 78.0f, 14.0f, ux, 38.0f }; ux -= 84.0f;
    rcRedo      = { ux - 26.0f, 14.0f, ux, 38.0f }; ux -= 30.0f;
    rcUndo      = { ux - 26.0f, 14.0f, ux, 38.0f }; ux -= 34.0f;
    rcBypassBtn   = { ux - 52.0f, 14.0f, ux, 38.0f }; ux -= 58.0f;
    rcVibeBtn     = { ux - 74.0f, 14.0f, ux, 38.0f }; ux -= 80.0f;
    rcSnapBtn     = { ux - 58.0f, 14.0f, ux, 38.0f }; ux -= 64.0f;
    rcSongModeBtn = { ux - 108.0f, 14.0f, ux, 38.0f };

    float tx = w - 24.0f;
    rcDragOut   = { tx - 148.0f, 48.0f, tx - 4.0f, 84.0f };
    rcPlay      = { rcDragOut.left - 110.0f, 48.0f, rcDragOut.left - 4.0f, 84.0f };
    rcCapture   = { rcPlay.left - 116.0f, 48.0f, rcPlay.left - 4.0f, 84.0f };
    rcWetPill   = { 250.0f, 54.0f, 306.0f, 80.0f };
    rcOutPill   = { 309.0f, 54.0f, 372.0f, 80.0f };
    rcTonePill  = { 375.0f, 54.0f, 430.0f, 80.0f };
    rcWidthPill = { 433.0f, 54.0f, 489.0f, 80.0f };

    rcScrollLeft  = { 22.0f, 107.0f, 48.0f, 132.0f };
    rcScrollRight = { w - 48.0f, 107.0f, w - 22.0f, 132.0f };
    rcCarousel    = { 56.0f, 93.0f, w - 56.0f, 146.0f };

    for (int f = 0; f < 6; ++f) {
        float fx0 = 24.0f + f * 45.0f;
        rcFilterBtns[f] = { fx0, 149.0f, fx0 + 42.0f, 163.0f };
    }

    auto matchesFilter = [&](int eff) -> bool {
        if (activeFilter == 0) return true;
        if (activeFilter == 1) return engine && engine->isEffectFavorite(eff);
        return kEffectCategory[eff] == (activeFilter - 1);
    };

    std::vector<int> visIdx;
    visIdx.reserve(kNumEffects);
    for (int i = 0; i < kNumEffects; ++i) {
        if (matchesFilter(i)) visIdx.push_back(i);
    }
    int visCount = static_cast<int>(visIdx.size());
    float viewW = rcCarousel.w();
    float gap = 10.0f;
    float tabW = (viewW - 3.35f * gap) / 4.35f;
    carouselStepPx = tabW + gap;
    float totalTabsW = visCount * tabW + std::max(0, visCount - 1) * gap;
    maxTabScroll = std::max(0.0f, totalTabsW - viewW);
    tabTarget = std::clamp(tabTarget, 0.0f, maxTabScroll);
    tabScroll = std::clamp(tabScroll, 0.0f, maxTabScroll);

    for (int i = 0; i < kNumEffects; ++i) {
        rcTabs[i] = { -9999.0f, -9999.0f, -9990.0f, -9990.0f };
        rcTabStars[i] = { -9999.0f, -9999.0f, -9990.0f, -9990.0f };
        float dotsMid = 594.0f;
        float dx = dotsMid - ((kNumEffects - 1) * 12.5f) * 0.5f + i * 12.5f;
        rcCarouselDots[i] = { dx - 5.5f, 150.5f, dx + 5.5f, 161.5f };
    }
    for (int vi = 0; vi < visCount; ++vi) {
        int i = visIdx[static_cast<size_t>(vi)];
        float l = rcCarousel.left + vi * (tabW + gap) - tabScroll;
        float lift = tabGlow[i] * 1.5f;
        rcTabs[i] = { l, rcCarousel.top - lift, l + tabW, rcCarousel.bottom - lift };
        rcTabStars[i] = { rcTabs[i].right - 20.0f, rcTabs[i].bottom - 18.0f, rcTabs[i].right - 3.0f, rcTabs[i].bottom - 2.0f };
    }

    rcStage    = { 24.0f, 166.0f, w - 24.0f, h - 146.0f };
    rcMeterBox = { rcStage.right - 180.0f, rcStage.top + 5.0f, rcStage.right - 12.0f, rcStage.top + 22.0f };
    float zy = rcStage.bottom - 38.0f;
    rcZoomFit = { rcStage.right - 38.0f, zy, rcStage.right - 12.0f, zy + 26.0f };
    rcZoomIn  = { rcStage.right - 68.0f, zy, rcStage.right - 42.0f, zy + 26.0f };
    rcZoomOut = { rcStage.right - 98.0f, zy, rcStage.right - 72.0f, zy + 26.0f };
    float scx = rcStage.cx();
    rcSurpriseBtn  = { scx - 194.0f, rcStage.bottom - 74.0f, scx - 70.0f,  rcStage.bottom - 46.0f };
    rcPaintAllBtn  = { scx - 62.0f,  rcStage.bottom - 74.0f, scx + 62.0f,  rcStage.bottom - 46.0f };
    rcPaintEndsBtn = { scx + 70.0f,  rcStage.bottom - 74.0f, scx + 194.0f, rcStage.bottom - 46.0f };

    rcInspector = { 24.0f, rcStage.bottom + 12.0f, w - 24.0f, h - 18.0f };
    float iy0 = rcInspector.top;
    rcMoreBtn = { rcInspector.left + 64.0f,  iy0 + 18.0f, rcInspector.left + 111.0f, iy0 + 40.0f };
    rcMuteBtn = { rcInspector.left + 114.0f, iy0 + 18.0f, rcInspector.left + 148.0f, iy0 + 40.0f };
    rcLockBtn = { rcInspector.left + 151.0f, iy0 + 18.0f, rcInspector.left + 182.0f, iy0 + 40.0f };
    rcWetBtn  = { rcInspector.left + 185.0f, iy0 + 18.0f, rcInspector.left + 215.0f, iy0 + 40.0f };
    rcHearBtn = { rcInspector.right - 128.0f, iy0 + 18.0f, rcInspector.right - 18.0f, iy0 + 50.0f };
    rcDupBtn  = { rcInspector.right - 128.0f, iy0 + 58.0f, rcInspector.right - 76.0f, iy0 + 90.0f };
    rcDelBtn  = { rcInspector.right - 70.0f,  iy0 + 58.0f, rcInspector.right - 18.0f, iy0 + 90.0f };
}

int VoxPaintEditor::effectiveInspectorEffect() const {
    if (!engine) return activeEffect;
    int selId = engine->getSelectedRegionId();
    PaintRegion pr;
    if (selId >= 0 && engine->getRegionById(selId, pr)) return pr.effectId;
    return activeEffect;
}

void VoxPaintEditor::buildInspectorSlots(int eff, const EffectParams& p) {
    inspSlots.clear();
    rcTapeCurveBox = {};
    if (eff < 0 || eff >= kNumEffects) return;

    float x0 = rcInspector.left + 220.0f;
    float x1 = rcInspector.right - 144.0f;
    float cy = rcInspector.cy() - 7.0f;

    auto pushDrop = [&](int slotId, const char* label, const char* valStr, int dotCount, int dotActive) {
        InspectorSlot s;
        s.isDropdown = true;
        s.slotId = slotId;
        s.label = label;
        s.valueStr = valStr;
        s.dotCount = dotCount;
        s.dotActive = dotActive;
        inspSlots.push_back(s);
    };
    auto pushKnob = [&](int slotId, const char* label, float val) {
        InspectorSlot s;
        s.isDropdown = false;
        s.slotId = slotId;
        s.label = label;
        s.normVal = std::clamp(val, 0.0f, 1.0f);
        inspSlots.push_back(s);
    };

    switch (eff) {
        case kBackverb:
            pushDrop(0, "Length",  kBackverbLens[std::clamp(p.dropA, 0, 3)].label, 4, std::clamp(p.dropA, 0, 3));
            pushKnob(0, "Size",    p.knob1);
            pushKnob(1, "Tone",    p.knob2);
            pushDrop(1, "Tremolo", kTremoloRates[std::clamp(p.dropB, 0, 12)].label, 0, 0);
            pushKnob(4, "Level",   p.level);
            break;
        case kStutterVox:
            pushDrop(0, "Repeats", kStutterRepeats[std::clamp(p.dropA, 0, 4)].label, 5, std::clamp(p.dropA, 0, 4));
            pushDrop(1, "Rate",    kStutterRates[std::clamp(p.dropB, 0, 5)].label,   6, std::clamp(p.dropB, 0, 5));
            pushKnob(0, "Fade in", p.knob1);
            pushKnob(1, "Pan",     p.knob2);
            pushKnob(2, "Reverb",  p.knob3);
            pushKnob(4, "Level",   p.level);
            break;
        case kThrowVox:
            pushDrop(0, "Time",     kThrowTimes[std::clamp(p.dropA, 0, 6)].label, 7, std::clamp(p.dropA, 0, 6));
            pushKnob(0, "Feedback", p.knob1);
            pushKnob(1, "Tone",     p.knob2);
            pushKnob(2, "Delay",    p.knob3);
            pushKnob(3, "Reverb",   p.knob4);
            pushKnob(4, "Level",    p.level);
            break;
        case kDeepVox:
            pushKnob(0, "Pitch",  p.knob1);
            pushKnob(1, "Throat", p.knob2);
            pushKnob(2, "Grit",   p.knob3);
            pushKnob(3, "Space",  p.knob4);
            pushKnob(4, "Level",  p.level);
            break;
        case kHighVox:
            pushKnob(0, "Voice",  p.knob1);
            pushKnob(1, "Width",  p.knob2);
            pushKnob(2, "Air",    p.knob3);
            pushKnob(3, "Reverb", p.knob4);
            pushKnob(4, "Level",  p.level);
            break;
        case kTapeStop:
            pushDrop(0, "Speed",  kTapeLens[std::clamp(p.dropA, 0, 3)].label, 4, std::clamp(p.dropA, 0, 3));
            pushKnob(1, "Tone",   p.knob2);
            pushKnob(2, "Wobble", p.knob3);
            pushKnob(4, "Level",  p.level);
            break;
        case kDoubler:
            pushKnob(0, "Width",  p.knob1);
            pushKnob(1, "Detune", p.knob2);
            pushKnob(2, "Tone",   p.knob3);
            pushKnob(3, "Space",  p.knob4);
            pushKnob(4, "Level",  p.level);
            break;
        case kPhone:
            pushKnob(0, "Tone",   p.knob1);
            pushKnob(1, "Drive",  p.knob2);
            pushKnob(2, "Crush",  p.knob3);
            pushKnob(3, "Room",   p.knob4);
            pushKnob(4, "Level",  p.level);
            break;
        case kChop:
            pushDrop(0, "Pattern", kChopPatterns[std::clamp(p.dropA, 0, 3)].label, 4, std::clamp(p.dropA, 0, 3));
            pushDrop(1, "Rate",    kChopRates[std::clamp(p.dropB, 0, 4)].label,    5, std::clamp(p.dropB, 0, 4));
            pushKnob(0, "Depth",   p.knob1);
            pushKnob(1, "Smooth",  p.knob2);
            pushKnob(2, "Space",   p.knob3);
            pushKnob(4, "Level",   p.level);
            break;
        case kRise:
            pushDrop(0, "Climb",   kRisePitches[std::clamp(p.dropA, 0, 2)].label,  3, std::clamp(p.dropA, 0, 2));
            pushKnob(0, "Curve",   p.knob1);
            pushKnob(1, "Swell",   p.knob2);
            pushKnob(2, "Tone",    p.knob3);
            pushKnob(4, "Level",   p.level);
            break;
        case kFreeze:
            pushKnob(0, "Grain",   p.knob1);
            pushKnob(1, "Drift",   p.knob2);
            pushKnob(2, "Shimmer", p.knob3);
            pushKnob(3, "Air",     p.knob4);
            pushKnob(4, "Level",   p.level);
            break;
        case kWarp:
            pushDrop(0, "Mode",    kWarpModes[std::clamp(p.dropA, 0, 2)].label,    3, std::clamp(p.dropA, 0, 2));
            pushKnob(0, "Amount",  p.knob1);
            pushKnob(1, "Rate",    p.knob2);
            pushKnob(2, "Space",   p.knob3);
            pushKnob(4, "Level",   p.level);
            break;
        case kPanning:
            pushDrop(0, "Mode",    kPanModes[std::clamp(p.dropA, 0, 3)].label,     4, std::clamp(p.dropA, 0, 3));
            pushDrop(1, "Rate",    kPanRates[std::clamp(p.dropB, 0, 4)].label,     5, std::clamp(p.dropB, 0, 4));
            pushKnob(0, "Width",   p.knob1);
            pushKnob(1, "Smooth",  p.knob2);
            pushKnob(2, "Haas",    p.knob3);
            pushKnob(4, "Level",   p.level);
            break;
        case kPrism:
            pushDrop(0, "Chord",   kPrismChords[std::clamp(p.dropA, 0, 3)].label,  4, std::clamp(p.dropA, 0, 3));
            pushKnob(0, "Mix",     p.knob1);
            pushKnob(1, "Width",   p.knob2);
            pushKnob(2, "Air",     p.knob3);
            pushKnob(4, "Level",   p.level);
            break;
        case kFormant:
            pushDrop(0, "Mode",    kFormantModes[std::clamp(p.dropA, 0, 3)].label, 4, std::clamp(p.dropA, 0, 3));
            pushKnob(0, "Shift",   p.knob1);
            pushKnob(1, "Tone",    p.knob2);
            pushKnob(2, "Spread",  p.knob3);
            pushKnob(3, "Space",   p.knob4);
            pushKnob(4, "Level",   p.level);
            break;
        case kHarmony:
            pushDrop(0, "Chord",   kHarmonyChords[std::clamp(p.dropA, 0, 4)].label, 5, std::clamp(p.dropA, 0, 4));
            pushKnob(0, "Voices",  p.knob1);
            pushKnob(1, "Width",   p.knob2);
            pushKnob(2, "Warmth",  p.knob3);
            pushKnob(3, "Space",   p.knob4);
            pushKnob(4, "Level",   p.level);
            break;
        case kDrive:
            pushDrop(0, "Flavor",  kDriveModes[std::clamp(p.dropA, 0, 4)].label,    5, std::clamp(p.dropA, 0, 4));
            pushKnob(0, "Drive",   p.knob1);
            pushKnob(1, "Tone",    p.knob2);
            pushKnob(2, "Punch",   p.knob3);
            pushKnob(3, "Room",    p.knob4);
            pushKnob(4, "Level",   p.level);
            break;
        case kOrbit8D:
            pushDrop(0, "Orbit",   kOrbitModes[std::clamp(p.dropA, 0, 3)].label,    4, std::clamp(p.dropA, 0, 3));
            pushDrop(1, "Rate",    kOrbitRates[std::clamp(p.dropB, 0, 4)].label,    5, std::clamp(p.dropB, 0, 4));
            pushKnob(0, "Depth",   p.knob1);
            pushKnob(1, "Elev",    p.knob2);
            pushKnob(2, "Room",    p.knob3);
            pushKnob(4, "Level",   p.level);
            break;
        case kSlapback:
            pushDrop(0, "Time",    kSlapTimes[std::clamp(p.dropA, 0, 3)].label,     4, std::clamp(p.dropA, 0, 3));
            pushKnob(0, "Width",   p.knob1);
            pushKnob(1, "Tone",    p.knob2);
            pushKnob(2, "Repeat",  p.knob3);
            pushKnob(3, "Room",    p.knob4);
            pushKnob(4, "Level",   p.level);
            break;
        case kGlitch:
            pushDrop(0, "Pattern", kGlitchPatterns[std::clamp(p.dropA, 0, 3)].label, 4, std::clamp(p.dropA, 0, 3));
            pushDrop(1, "Rate",    kGlitchRates[std::clamp(p.dropB, 0, 4)].label,    5, std::clamp(p.dropB, 0, 4));
            pushKnob(0, "Reverse", p.knob1);
            pushKnob(1, "Scatter", p.knob2);
            pushKnob(2, "Space",   p.knob3);
            pushKnob(4, "Level",   p.level);
            break;
        case kAirDeEss:
            pushDrop(0, "Tone",    kAirModes[std::clamp(p.dropA, 0, 3)].label,       4, std::clamp(p.dropA, 0, 3));
            pushKnob(0, "Air",     p.knob1);
            pushKnob(1, "De-Ess",  p.knob2);
            pushKnob(2, "Focus",   p.knob3);
            pushKnob(3, "Halo",    p.knob4);
            pushKnob(4, "Level",   p.level);
            break;
        case kShimmer:
            pushDrop(0, "Octave",  kShimmerModes[std::clamp(p.dropA, 0, 3)].label,   4, std::clamp(p.dropA, 0, 3));
            pushKnob(0, "Decay",   p.knob1);
            pushKnob(1, "Shimmer", p.knob2);
            pushKnob(2, "Tone",    p.knob3);
            pushKnob(3, "Depth",   p.knob4);
            pushKnob(4, "Level",   p.level);
            break;
        case kJetSweep:
            pushDrop(0, "Mode",    kJetModes[std::clamp(p.dropA, 0, 3)].label,       4, std::clamp(p.dropA, 0, 3));
            pushDrop(1, "Rate",    kJetRates[std::clamp(p.dropB, 0, 4)].label,       5, std::clamp(p.dropB, 0, 4));
            pushKnob(0, "Depth",   p.knob1);
            pushKnob(1, "Feedbk",  p.knob2);
            pushKnob(2, "Width",   p.knob3);
            pushKnob(3, "Space",   p.knob4);
            pushKnob(4, "Level",   p.level);
            break;
        case kSubDrop:
            pushDrop(0, "Type",    kSubModes[std::clamp(p.dropA, 0, 3)].label,       4, std::clamp(p.dropA, 0, 3));
            pushKnob(0, "Sub Mix", p.knob1);
            pushKnob(1, "Growl",   p.knob2);
            pushKnob(2, "Tight",   p.knob3);
            pushKnob(3, "Room",    p.knob4);
            pushKnob(4, "Level",   p.level);
            break;
    }

    if (engine) {
        int selId = engine->getSelectedRegionId();
        PaintRegion pr;
        if (selId >= 0 && engine->getRegionById(selId, pr)) {
            pushKnob(5, "Gain", std::clamp(pr.regionGain / 1.5f, 0.0f, 1.0f));
            pushKnob(6, "Mix",  std::clamp(pr.regionMix, 0.0f, 1.0f));
        }
    }

    int n = static_cast<int>(inspSlots.size());
    if (n <= 0) return;
    if (eff == kTapeStop && n >= 2) {
        float avail = std::max(260.0f, x1 - x0);
        float dropW = std::min(62.0f, avail * 0.14f);
        inspSlots[0].rc = { x0, cy - 16.0f, x0 + dropW, cy + 12.0f };
        float curveW = std::clamp(avail * 0.29f, 122.0f, 184.0f);
        float curveX0 = x0 + dropW + 10.0f;
        rcTapeCurveBox = { curveX0, rcInspector.top + 13.0f, curveX0 + curveW, rcInspector.bottom - 24.0f };
        float kx0 = rcTapeCurveBox.right + 8.0f;
        int rem = n - 1;
        float kStep = (x1 - kx0) / static_cast<float>(std::max(1, rem));
        for (int i = 1; i < n; ++i) {
            size_t si = static_cast<size_t>(i);
            float cx = kx0 + kStep * (static_cast<float>(i - 1) + 0.5f);
            inspSlots[si].rc = { cx - 20.0f, cy - 20.0f, cx + 20.0f, cy + 20.0f };
        }
    } else {
        float step = (x1 - x0) / static_cast<float>(n);
        for (int i = 0; i < n; ++i) {
            size_t si = static_cast<size_t>(i);
            float cx = x0 + step * (i + 0.5f);
            if (inspSlots[si].isDropdown) {
                float pw = std::min(76.0f, step - 3.0f);
                inspSlots[si].rc = { cx - pw * 0.5f, cy - 16.0f, cx + pw * 0.5f, cy + 12.0f };
            } else {
                inspSlots[si].rc = { cx - 20.0f, cy - 20.0f, cx + 20.0f, cy + 20.0f };
            }
        }
    }
}

float VoxPaintEditor::getKnobValue(const EffectParams& p, int k) {
    switch (k) {
        case 0: return p.knob1;
        case 1: return p.knob2;
        case 2: return p.knob3;
        case 3: return p.knob4;
        default: return p.level;
    }
}

void VoxPaintEditor::setKnobValue(EffectParams& p, int k, float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    switch (k) {
        case 0: p.knob1 = v; break;
        case 1: p.knob2 = v; break;
        case 2: p.knob3 = v; break;
        case 3: p.knob4 = v; break;
        default: p.level = v; break;
    }
}

double VoxPaintEditor::xToSec(float x) const {
    float pad = 14.0f;
    float usableW = std::max(10.0f, rcStage.w() - pad * 2.0f);
    float t = std::clamp((x - (rcStage.left + pad)) / usableW, 0.0f, 1.0f);
    return viewStartSec + t * viewDurSec;
}

float VoxPaintEditor::secToX(double s) const {
    float pad = 14.0f;
    float usableW = std::max(10.0f, rcStage.w() - pad * 2.0f);
    return rcStage.left + pad + static_cast<float>((s - viewStartSec) / viewDurSec) * usableW;
}

void VoxPaintEditor::drawTextFit(juce::Graphics& g, const juce::String& text, const RectF& r,
                                 float fontPx, bool bold, juce::Colour col, juce::Justification just) {
    juce::FontOptions opts(fontPx);
    if (bold) opts = opts.withStyle("Bold");
    g.setFont(juce::Font(opts));
    g.setColour(col);
    g.drawText(text, r.j(), just, true);
}

void VoxPaintEditor::spawnDust(float x, float y, uint32_t rgb, float scale) {
    if (particles.size() > 140) return;
    UiParticle p{};
    p.x = x + ((std::rand() % 200) / 100.0f - 1.0f) * 8.0f;
    p.y = y + ((std::rand() % 200) / 100.0f - 1.0f) * scale * 0.45f;
    p.vx = ((std::rand() % 200) / 100.0f - 1.0f) * 18.0f;
    p.vy = -12.0f - (std::rand() % 100) * 0.25f;
    p.size = 1.6f + (std::rand() % 100) * 0.025f;
    p.life = 0.0f;
    p.maxLife = 0.55f + (std::rand() % 100) * 0.004f;
    p.colRGB = rgb;
    p.isSplash = false;
    particles.push_back(p);
}

void VoxPaintEditor::spawnSplash(float x, float y, uint32_t rgb, float scale, int n) {
    for (int i = 0; i < n && particles.size() < 160; ++i) {
        float ang = (static_cast<float>(i) / std::max(1, n)) * 6.28318f + (std::rand() % 100) * 0.02f;
        float spd = 28.0f + (std::rand() % 100) * 0.55f;
        UiParticle p{};
        p.x = x;
        p.y = y + ((std::rand() % 200) / 100.0f - 1.0f) * scale * 0.35f;
        p.vx = std::cos(ang) * spd;
        p.vy = std::sin(ang) * spd;
        p.size = 2.0f + (std::rand() % 100) * 0.025f;
        p.life = 0.0f;
        p.maxLife = 0.42f + (std::rand() % 100) * 0.003f;
        p.colRGB = rgb;
        p.isSplash = true;
        particles.push_back(p);
    }
}

void VoxPaintEditor::updateAndDrawParticles(juce::Graphics& g, float dtSec) {
    for (size_t i = 0; i < particles.size();) {
        auto& p = particles[i];
        p.life += dtSec;
        if (p.life >= p.maxLife) {
            particles[i] = particles.back();
            particles.pop_back();
            continue;
        }
        p.x += p.vx * dtSec;
        p.y += p.vy * dtSec;
        if (p.isSplash) {
            p.vx *= (1.0f - dtSec * 3.5f);
            p.vy *= (1.0f - dtSec * 3.5f);
        }
        float a = std::pow(1.0f - (p.life / p.maxLife), 1.4f);
        g.setColour(colRGB(p.colRGB, 0.25f * a));
        g.fillEllipse(p.x - p.size * 2.2f, p.y - p.size * 2.2f, p.size * 4.4f, p.size * 4.4f);
        g.setColour(colRGB(p.colRGB, 0.92f * a));
        g.fillEllipse(p.x - p.size, p.y - p.size, p.size * 2.0f, p.size * 2.0f);
        ++i;
    }
}

void VoxPaintEditor::renderBackdrop(juce::Graphics& g, float timeSec, uint32_t activeColRGB, float activeTabCx, bool capNow) {
    const int bw = kUiWidth / 2;
    const int bh = kUiHeight / 2;
    if (!bgImage.isValid() || bgImage.getWidth() != bw || bgImage.getHeight() != bh) {
        bgImage = juce::Image(juce::Image::ARGB, bw, bh, false);
    }

    float ar = ((activeColRGB >> 16) & 0xFF) / 255.0f;
    float ag = ((activeColRGB >> 8) & 0xFF) / 255.0f;
    float ab = (activeColRGB & 0xFF) / 255.0f;
    float w = static_cast<float>(kUiWidth), h = static_cast<float>(kUiHeight);
    float cx = w * 0.5f, cy = h * 0.5f;
    float stageCy = rcStage.cy();
    float shimmerPos = std::fmod(timeSec * 0.14f, 1.8f) - 0.4f;

    juce::Image::BitmapData bd(bgImage, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < bh; ++y) {
        float py = y * 2.0f + 1.0f;
        for (int x = 0; x < bw; ++x) {
            float px = x * 2.0f + 1.0f;
            float dx = px - cx, dy = py - cy;
            float vn = std::clamp(1.0f - (dx * dx / (cx * cx * 1.45f) + dy * dy / (cy * cy * 1.6f)) * 0.52f, 0.0f, 1.0f);
            float r = 0.030f + 0.038f * vn;
            float gg = 0.020f + 0.022f * vn;
            float b = 0.064f + 0.074f * vn;

            float ux = (px - cx) / (w * 0.42f);
            float uy = (py - h * 0.18f) / (h * 0.30f);
            float dome = std::exp(-(ux * ux + uy * uy));
            r += 0.075f * dome; gg += 0.032f * dome; b += 0.160f * dome;

            if (activeTabCx > 0.0f) {
                float ax = (px - activeTabCx) / 210.0f;
                float ay = (py - 145.0f) / 135.0f;
                float pool = std::exp(-(ax * ax + ay * ay)) * 0.13f;
                r += ar * pool; gg += ag * pool; b += ab * pool;
            }

            float sx = (px - cx) / (w * 0.46f);
            float sy = (py - stageCy) / 150.0f;
            float stGlow = std::exp(-(sx * sx + sy * sy));
            if (capNow) {
                r += 0.18f * stGlow; gg += 0.03f * stGlow; b += 0.05f * stGlow;
            } else {
                r += 0.042f * stGlow; gg += 0.018f * stGlow; b += 0.098f * stGlow;
            }

            float diag = (px / w) * 0.72f + (py / h) * 0.28f - shimmerPos;
            float sBand = std::exp(-diag * diag * 38.0f) * 0.028f;
            r += sBand * 0.90f; gg += sBand * 0.85f; b += sBand;

            bd.setPixelColour(x, y, juce::Colour::fromFloatRGBA(
                std::clamp(r, 0.0f, 1.0f), std::clamp(gg, 0.0f, 1.0f),
                std::clamp(b, 0.0f, 1.0f), 1.0f));
        }
    }
    g.drawImage(bgImage, juce::Rectangle<float>(0.0f, 0.0f, w, h));
}

void VoxPaintEditor::drawAcrylicKey3D(juce::Graphics& g, const RectF& rIn, float radius, uint32_t tintRGB,
                                      bool isActive, bool isHovered, bool isPressed, float glassOpacity) {
    if (rIn.w() < 2.0f || rIn.h() < 2.0f) return;
    float pressDy = isPressed ? 0.8f : 0.0f;
    RectF r = rIn.shifted(0.0f, pressDy);
    float tr = ((tintRGB >> 16) & 0xFF) / 255.0f;
    float tg = ((tintRGB >> 8) & 0xFF)  / 255.0f;
    float tb = (tintRGB & 0xFF)         / 255.0f;

    g.setColour(colF(0.008f, 0.004f, 0.020f, 0.34f));
    g.fillRoundedRectangle(r.left + 0.5f, r.top + 1.5f, r.w(), r.h() + 1.0f, radius + 0.5f);

    if (isActive) {
        g.setColour(colRGB(tintRGB, 0.14f));
        g.fillRoundedRectangle(r.left - 3.0f, r.top - 2.0f, r.w() + 6.0f, r.h() + 5.0f, radius + 3.0f);
    }

    float baseMix = isActive ? 0.96f : (isHovered ? 0.21f : 0.11f);
    juce::Colour cTop = colF(0.055f + tr * (baseMix + 0.04f) + (isActive ? 0.04f : 0.008f),
                             0.040f + tg * (baseMix + 0.04f) + (isActive ? 0.04f : 0.008f),
                             0.102f + tb * (baseMix + 0.04f) + (isActive ? 0.04f : 0.010f), glassOpacity);
    juce::Colour cBot = colF(0.042f + tr * (baseMix * 0.88f),
                             0.030f + tg * (baseMix * 0.88f),
                             0.082f + tb * (baseMix * 0.88f), glassOpacity);

    juce::ColourGradient grad(cTop, r.left, r.top, cBot, r.left, r.bottom, false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(r.j(), radius);

    g.setColour(colRGB(tintRGB, isActive ? 0.86f : (isHovered ? 0.65f : 0.34f)));
    g.drawRoundedRectangle(r.j(), radius, 1.0f);
}

void VoxPaintEditor::drawEffectCard(juce::Graphics& g, int i, const RectF& r, bool isSel, bool isHov) {
    drawAcrylicKey3D(g, r, 14.0f, kEffectMeta[i].colorRGB, isSel, isHov, false, isSel ? 0.98f : 0.92f);
}

void VoxPaintEditor::drawEffectIcon(juce::Graphics& g, int eff, float cx, float cy, float sz, juce::Colour col) {
    g.setColour(col);
    float s = sz * 0.5f;
    switch (eff) {
        case kBackverb: {
            juce::Path p;
            p.startNewSubPath(cx - s * 0.80f, cy);
            p.cubicTo(cx - s * 0.12f, cy - s * 0.08f, cx + s * 0.35f, cy - s * 0.35f, cx + s * 0.72f, cy - s * 0.78f);
            p.lineTo(cx + s * 0.72f, cy + s * 0.78f);
            p.cubicTo(cx + s * 0.35f, cy + s * 0.35f, cx - s * 0.12f, cy + s * 0.08f, cx - s * 0.80f, cy);
            p.closeSubPath();
            g.fillPath(p);
            break;
        }
        case kStutterVox: {
            const float xOff[4] = { -0.58f, -0.22f, 0.14f, 0.54f };
            const float hRat[4] = { 0.42f, 0.42f, 0.42f, 0.74f };
            for (int k = 0; k < 4; ++k) {
                float bx = cx + s * xOff[k];
                float bh = s * hRat[k];
                g.fillRoundedRectangle(bx - 1.5f, cy - bh, 3.0f, bh * 2.0f, 1.2f);
            }
            break;
        }
        case kThrowVox: {
            g.drawEllipse(cx - s * 0.76f, cy - s * 0.32f, s * 0.64f, s * 0.64f, 2.0f);
            g.drawEllipse(cx - s * 0.05f, cy - s * 0.19f, s * 0.38f, s * 0.38f, 1.7f);
            g.fillEllipse(cx + s * 0.47f, cy - s * 0.13f, s * 0.26f, s * 0.26f);
            break;
        }
        case kDeepVox: {
            juce::Path p;
            p.startNewSubPath(cx - s * 0.26f, cy - s * 0.76f);
            p.lineTo(cx + s * 0.26f, cy - s * 0.76f);
            p.lineTo(cx + s * 0.26f, cy + s * 0.08f);
            p.lineTo(cx + s * 0.68f, cy + s * 0.08f);
            p.lineTo(cx, cy + s * 0.80f);
            p.lineTo(cx - s * 0.68f, cy + s * 0.08f);
            p.lineTo(cx - s * 0.26f, cy + s * 0.08f);
            p.closeSubPath();
            g.fillPath(p);
            break;
        }
        case kHighVox: {
            juce::Path p;
            p.startNewSubPath(cx, cy - s * 0.80f);
            p.lineTo(cx + s * 0.68f, cy - s * 0.08f);
            p.lineTo(cx + s * 0.26f, cy - s * 0.08f);
            p.lineTo(cx + s * 0.26f, cy + s * 0.76f);
            p.lineTo(cx - s * 0.26f, cy + s * 0.76f);
            p.lineTo(cx - s * 0.26f, cy - s * 0.08f);
            p.lineTo(cx - s * 0.68f, cy - s * 0.08f);
            p.closeSubPath();
            g.fillPath(p);
            break;
        }
        case kTapeStop: {
            g.drawRoundedRectangle(cx - s * 0.82f, cy - s * 0.56f, s * 1.64f, s * 1.12f, 2.5f, 1.8f);
            g.drawEllipse(cx - s * 0.53f, cy - s * 0.24f, s * 0.38f, s * 0.38f, 1.5f);
            g.drawEllipse(cx + s * 0.15f, cy - s * 0.24f, s * 0.38f, s * 0.38f, 1.5f);
            g.drawLine(cx - s * 0.42f, cy + s * 0.34f, cx + s * 0.42f, cy + s * 0.34f, 1.5f);
            break;
        }
        case kDoubler: {
            g.drawEllipse(cx - s * 0.70f, cy - s * 0.46f, s * 0.92f, s * 0.92f, 1.9f);
            g.drawEllipse(cx - s * 0.22f, cy - s * 0.46f, s * 0.92f, s * 0.92f, 1.9f);
            break;
        }
        case kPhone: {
            g.drawRoundedRectangle(cx - s * 0.65f, cy - s * 0.42f, s * 1.30f, s * 0.84f, 3.2f, 1.8f);
            g.drawLine(cx - s * 0.36f, cy - s * 0.14f, cx + s * 0.36f, cy - s * 0.14f, 1.6f);
            g.fillEllipse(cx - s * 0.28f - 1.3f, cy + s * 0.18f - 1.3f, 2.6f, 2.6f);
            g.fillEllipse(cx - 1.3f,             cy + s * 0.18f - 1.3f, 2.6f, 2.6f);
            g.fillEllipse(cx + s * 0.28f - 1.3f, cy + s * 0.18f - 1.3f, 2.6f, 2.6f);
            break;
        }
        case kChop: {
            const float xOff[4] = { -0.58f, -0.20f, 0.20f, 0.58f };
            for (int k = 0; k < 4; ++k) {
                float bx = cx + s * xOff[k];
                float bh = (k % 2 == 0) ? s * 0.72f : s * 0.30f;
                g.fillRoundedRectangle(bx - 1.5f, cy - bh, 3.0f, bh * 2.0f, 1.2f);
            }
            break;
        }
        case kRise: {
            g.drawLine(cx - s * 0.68f, cy + s * 0.52f, cx + s * 0.58f, cy - s * 0.58f, 2.0f);
            g.drawLine(cx + s * 0.12f, cy - s * 0.58f, cx + s * 0.62f, cy - s * 0.62f, 2.0f);
            g.drawLine(cx + s * 0.62f, cy - s * 0.62f, cx + s * 0.56f, cy - s * 0.12f, 2.0f);
            break;
        }
        case kFreeze: {
            for (int k = 0; k < 3; ++k) {
                float a = k * static_cast<float>(kPi) / 3.0f;
                g.drawLine(cx - std::cos(a) * s * 0.72f, cy - std::sin(a) * s * 0.72f,
                           cx + std::cos(a) * s * 0.72f, cy + std::sin(a) * s * 0.72f, 1.6f);
            }
            g.fillEllipse(cx - s * 0.22f, cy - s * 0.22f, s * 0.44f, s * 0.44f);
            break;
        }
        case kWarp: {
            juce::Path p;
            p.startNewSubPath(cx - s * 0.78f, cy);
            p.cubicTo(cx - s * 0.40f, cy - s * 0.90f, cx - s * 0.10f, cy + s * 0.90f, cx, cy);
            p.cubicTo(cx + s * 0.10f, cy - s * 0.90f, cx + s * 0.40f, cy + s * 0.90f, cx + s * 0.78f, cy);
            g.strokePath(p, juce::PathStrokeType(2.0f));
            break;
        }
        case kPanning: {
            g.drawLine(cx - s * 0.72f, cy, cx + s * 0.72f, cy, 1.8f);
            g.drawLine(cx - s * 0.42f, cy - s * 0.34f, cx - s * 0.76f, cy, 1.8f);
            g.drawLine(cx - s * 0.42f, cy + s * 0.34f, cx - s * 0.76f, cy, 1.8f);
            g.drawLine(cx + s * 0.42f, cy - s * 0.34f, cx + s * 0.76f, cy, 1.8f);
            g.drawLine(cx + s * 0.42f, cy + s * 0.34f, cx + s * 0.76f, cy, 1.8f);
            g.fillEllipse(cx - s * 0.22f, cy - s * 0.22f, s * 0.44f, s * 0.44f);
            break;
        }
        case kPrism: {
            juce::Path p;
            p.startNewSubPath(cx, cy - s * 0.78f);
            p.lineTo(cx + s * 0.64f, cy);
            p.lineTo(cx, cy + s * 0.78f);
            p.lineTo(cx - s * 0.64f, cy);
            p.closeSubPath();
            g.strokePath(p, juce::PathStrokeType(1.8f));
            g.fillEllipse(cx - s * 0.19f, cy - s * 0.19f, s * 0.38f, s * 0.38f);
            break;
        }
        case kFormant: {
            juce::Path p;
            p.startNewSubPath(cx - s * 0.78f, cy + s * 0.46f);
            p.quadraticTo(cx - s * 0.34f, cy - s * 0.92f, cx, cy + s * 0.05f);
            p.quadraticTo(cx + s * 0.36f, cy - s * 0.76f, cx + s * 0.78f, cy + s * 0.46f);
            g.strokePath(p, juce::PathStrokeType(1.9f));
            g.fillEllipse(cx - s * 0.42f, cy - s * 0.42f, 3.4f, 3.4f);
            g.fillEllipse(cx + s * 0.28f, cy - s * 0.34f, 3.4f, 3.4f);
            break;
        }
        case kHarmony: {
            for (int k = -1; k <= 1; ++k) {
                float ny = cy + k * s * 0.40f;
                g.drawLine(cx - s * 0.62f, ny, cx + s * 0.40f, ny, 1.8f);
                g.fillEllipse(cx + s * 0.34f, ny - 2.3f, 4.6f, 4.6f);
            }
            g.drawLine(cx - s * 0.62f, cy - s * 0.46f, cx - s * 0.62f, cy + s * 0.46f, 1.9f);
            break;
        }
        case kDrive: {
            juce::Path p;
            p.startNewSubPath(cx - s * 0.24f, cy - s * 0.78f);
            p.lineTo(cx + s * 0.30f, cy - s * 0.78f);
            p.lineTo(cx + s * 0.02f, cy - s * 0.08f);
            p.lineTo(cx + s * 0.56f, cy - s * 0.08f);
            p.lineTo(cx - s * 0.32f, cy + s * 0.80f);
            p.lineTo(cx - s * 0.04f, cy + s * 0.14f);
            p.lineTo(cx - s * 0.54f, cy + s * 0.14f);
            p.closeSubPath();
            g.fillPath(p);
            break;
        }
        case kOrbit8D: {
            g.drawEllipse(cx - s * 0.74f, cy - s * 0.34f, s * 1.48f, s * 0.68f, 1.6f);
            g.drawEllipse(cx - s * 0.34f, cy - s * 0.74f, s * 0.68f, s * 1.48f, 1.6f);
            g.fillEllipse(cx + s * 0.42f - 2.5f, cy - s * 0.22f - 2.5f, 5.0f, 5.0f);
            g.fillEllipse(cx - s * 0.18f, cy - s * 0.18f, s * 0.36f, s * 0.36f);
            break;
        }
        case kSlapback: {
            g.fillRoundedRectangle(cx - s * 0.64f, cy - s * 0.52f, s * 0.42f, s * 1.04f, 2.0f);
            g.drawRoundedRectangle(cx - s * 0.04f, cy - s * 0.36f, s * 0.34f, s * 0.72f, 1.6f, 1.7f);
            g.fillEllipse(cx + s * 0.48f - 2.0f, cy - 2.0f, 4.0f, 4.0f);
            break;
        }
        case kGlitch: {
            g.drawLine(cx - s * 0.68f, cy + s * 0.48f, cx - s * 0.18f, cy - s * 0.54f, 2.0f);
            g.drawLine(cx - s * 0.18f, cy - s * 0.54f, cx + s * 0.16f, cy + s * 0.52f, 2.0f);
            g.drawLine(cx + s * 0.16f, cy + s * 0.52f, cx + s * 0.68f, cy - s * 0.48f, 2.0f);
            g.fillEllipse(cx - s * 0.70f, cy + s * 0.36f, 3.6f, 3.6f);
            g.fillEllipse(cx + s * 0.52f, cy - s * 0.60f, 3.6f, 3.6f);
            break;
        }
        case kAirDeEss: {
            for (int k = 0; k < 4; ++k) {
                float a = k * static_cast<float>(kPi) * 0.25f;
                g.drawLine(cx - std::cos(a) * s * 0.68f, cy - std::sin(a) * s * 0.68f,
                           cx + std::cos(a) * s * 0.68f, cy + std::sin(a) * s * 0.68f, 1.5f);
            }
            g.fillEllipse(cx - s * 0.22f, cy - s * 0.22f, s * 0.44f, s * 0.44f);
            break;
        }
        case kShimmer: {
            juce::Path st;
            st.startNewSubPath(cx, cy - s * 0.82f);
            st.quadraticTo(cx + s * 0.14f, cy - s * 0.14f, cx + s * 0.82f, cy);
            st.quadraticTo(cx + s * 0.14f, cy + s * 0.14f, cx, cy + s * 0.82f);
            st.quadraticTo(cx - s * 0.14f, cy + s * 0.14f, cx - s * 0.82f, cy);
            st.quadraticTo(cx - s * 0.14f, cy - s * 0.14f, cx, cy - s * 0.82f);
            st.closeSubPath();
            g.fillPath(st);
            g.fillEllipse(cx + s * 0.44f, cy - s * 0.64f, 3.0f, 3.0f);
            break;
        }
        case kJetSweep: {
            for (int k = -1; k <= 1; k += 2) {
                juce::Path jp;
                jp.startNewSubPath(cx - s * 0.76f, cy + k * s * 0.25f);
                jp.cubicTo(cx - s * 0.25f, cy - k * s * 0.72f, cx + s * 0.25f, cy + k * s * 0.72f, cx + s * 0.76f, cy - k * s * 0.25f);
                g.strokePath(jp, juce::PathStrokeType(1.75f));
            }
            break;
        }
        case kSubDrop: {
            g.drawEllipse(cx - s * 0.68f, cy - s * 0.68f, s * 1.36f, s * 1.36f, 2.0f);
            g.fillEllipse(cx - s * 0.30f, cy - s * 0.30f, s * 0.60f, s * 0.60f);
            g.drawLine(cx - s * 0.46f, cy + s * 0.64f, cx + s * 0.46f, cy + s * 0.64f, 2.0f);
            break;
        }
    }
}

void VoxPaintEditor::drawPaintbrush(juce::Graphics& g, float bx, float by, uint32_t rgb) {
    g.saveState();
    g.addTransform(juce::AffineTransform::rotation(-38.0f * static_cast<float>(kPi) / 180.0f, bx, by));

    // Drop shadow for sharp separation over white waveform crests
    g.setColour(colF(0.02f, 0.01f, 0.05f, 0.60f));
    g.fillRoundedRectangle(bx + 6.5f, by - 1.6f, 24.5f, 6.2f, 3.0f);

    // Subtle colored tip halo
    g.setColour(colRGB(rgb, 0.28f));
    g.fillEllipse(bx - 9.5f, by - 6.0f, 15.0f, 13.0f);

    // Handle + dark contour outline
    g.setColour(colF(0.97f, 0.97f, 1.0f, 1.0f));
    g.fillRoundedRectangle(bx + 6.0f, by - 2.8f, 24.0f, 5.6f, 2.8f);
    g.setColour(colF(0.06f, 0.04f, 0.12f, 0.88f));
    g.drawRoundedRectangle(bx + 6.0f, by - 2.8f, 24.0f, 5.6f, 2.8f, 1.0f);

    // Metallic ferrule
    g.setColour(colF(0.28f, 0.26f, 0.38f, 1.0f));
    g.fillRect(bx + 2.8f, by - 2.4f, 4.8f, 4.8f);

    // Colored neon bristle tip + dark outline
    juce::Path tip;
    tip.startNewSubPath(bx - 6.5f, by + 0.4f);
    tip.cubicTo(bx - 2.0f, by - 4.4f, bx + 2.5f, by - 3.9f, bx + 3.4f, by);
    tip.cubicTo(bx + 2.5f, by + 3.9f, bx - 2.0f, by + 4.0f, bx - 6.5f, by + 0.4f);
    tip.closeSubPath();
    g.setColour(colRGB(rgb, 1.0f));
    g.fillPath(tip);
    g.setColour(colF(0.05f, 0.03f, 0.10f, 0.82f));
    g.strokePath(tip, juce::PathStrokeType(0.95f));
    g.restoreState();
}

void VoxPaintEditor::drawKnob(juce::Graphics& g, const InspectorSlot& slot, uint32_t accentRGB) {
    float cx = slot.rc.cx();
    float cy = slot.rc.cy();
    float rad = 18.0f;

    g.setColour(colF(0.015f, 0.010f, 0.036f, 0.96f));
    g.fillEllipse(cx - (rad + 2.6f), cy + 2.8f - (rad + 2.6f), (rad + 2.6f) * 2.0f, (rad + 2.6f) * 2.0f);
    g.setColour(colF(0.24f, 0.21f, 0.38f, 0.78f));
    g.drawEllipse(cx - (rad + 0.5f), cy - (rad + 0.5f), (rad + 0.5f) * 2.0f, (rad + 0.5f) * 2.0f, 2.0f);
    g.setColour(colF(0.045f, 0.032f, 0.095f, 0.95f));
    g.fillEllipse(cx - (rad - 2.0f), cy + 2.2f - (rad - 2.0f), (rad - 2.0f) * 2.0f, (rad - 2.0f) * 2.0f);

    juce::ColourGradient capGrad(colF(0.20f, 0.16f, 0.32f, 1.0f), cx - 2.5f, cy - 4.0f,
                                 colF(0.038f, 0.026f, 0.075f, 1.0f), cx + rad, cy + rad, true);
    capGrad.addColour(0.60, colF(0.085f, 0.064f, 0.155f, 1.0f));
    g.setGradientFill(capGrad);
    g.fillEllipse(cx - (rad - 2.4f), cy - 0.5f - (rad - 2.4f), (rad - 2.4f) * 2.0f, (rad - 2.4f) * 2.0f);

    g.setColour(colF(1.0f, 1.0f, 1.0f, 0.10f));
    g.drawEllipse(cx - (rad - 2.5f), cy - 0.5f - (rad - 2.5f), (rad - 2.5f) * 2.0f, (rad - 2.5f) * 2.0f, 0.9f);

    float startDeg = 135.0f;
    float sweepDeg = 270.0f * std::clamp(slot.normVal, 0.0f, 1.0f);
    if (sweepDeg > 2.0f) {
        // Map degree convention matching Direct2D: 0 = +X, 90 = +Y -> JUCE uses 0 = 12 o'clock (+90 deg shift)
        float jStart = (startDeg + 90.0f) * static_cast<float>(kPi) / 180.0f;
        float jEnd   = (startDeg + sweepDeg + 90.0f) * static_cast<float>(kPi) / 180.0f;
        juce::Path arc;
        arc.addCentredArc(cx, cy, rad + 0.5f, rad + 0.5f, 0.0f, jStart, jEnd, true);
        g.setColour(colRGB(accentRGB, 0.30f));
        g.strokePath(arc, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(colRGB(accentRGB, 0.98f));
        g.strokePath(arc, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    float ang = (startDeg + sweepDeg) * static_cast<float>(kPi) / 180.0f;
    g.setColour(colF(1.0f, 1.0f, 1.0f, 0.98f));
    g.drawLine(cx + std::cos(ang) * 4.5f, cy - 0.5f + std::sin(ang) * 4.5f,
               cx + std::cos(ang) * (rad - 4.2f), cy - 0.5f + std::sin(ang) * (rad - 4.2f), 2.0f);
    g.fillEllipse(cx + std::cos(ang) * (rad + 0.5f) - 2.3f, cy + std::sin(ang) * (rad + 0.5f) - 2.3f, 4.6f, 4.6f);

    drawTextFit(g, slot.label, { cx - 34.0f, cy + rad + 5.0f, cx + 34.0f, cy + rad + 21.0f },
                10.5f, true, colF(0.78f, 0.76f, 0.90f, 1.0f));
}

void VoxPaintEditor::drawKnobValuePill(juce::Graphics& g, const InspectorSlot& slot, int eff, uint32_t accentRGB) {
    char vBuf[32];
    float v = std::clamp(slot.normVal, 0.0f, 1.0f);
    if (slot.slotId == 5) {
        std::snprintf(vBuf, sizeof(vBuf), "%d%%", static_cast<int>(std::round(v * 150.0f)));
    } else if (slot.slotId == 6) {
        std::snprintf(vBuf, sizeof(vBuf), "%d%%", static_cast<int>(std::round(v * 100.0f)));
    } else if (eff == kFormant && slot.slotId == 0) {
        std::snprintf(vBuf, sizeof(vBuf), "%+.1f st", (v - 0.5f) * 24.0f);
    } else if (eff == kDeepVox && slot.slotId == 0) {
        std::snprintf(vBuf, sizeof(vBuf), "%.0f st", std::round(-3.0 - static_cast<double>(v) * 12.0));
    } else if (eff == kHighVox && slot.slotId == 0) {
        std::snprintf(vBuf, sizeof(vBuf), "+%.0f st", evalHighVoxSemitones(v));
    } else {
        std::snprintf(vBuf, sizeof(vBuf), "%d%%", static_cast<int>(std::round(v * 100.0f)));
    }
    RectF rcTip{ slot.rc.cx() - 27.0f, slot.rc.top - 17.0f, slot.rc.cx() + 27.0f, slot.rc.top - 1.0f };
    g.setColour(colF(0.06f, 0.04f, 0.13f, 0.96f));
    g.fillRoundedRectangle(rcTip.j(), 5.0f);
    g.setColour(colRGB(accentRGB, 0.92f));
    g.drawRoundedRectangle(rcTip.j(), 5.0f, 1.0f);
    drawTextFit(g, vBuf, rcTip, 9.5f, true, colF(0.98f, 0.97f, 1.0f, 1.0f));
}

static void computeTapeCurvePlotBounds(const RectF& box, float& px0, float& py0, float& pw, float& ph) {
    px0 = box.left + 11.0f;
    float px1 = box.right - 11.0f;
    py0 = box.top + 9.0f;
    float py1 = box.bottom - 9.0f;
    pw = std::max(12.0f, px1 - px0);
    ph = std::max(12.0f, py1 - py0);
}

static std::array<juce::Point<float>, 3> getTapeCurveHandlePoints(const RectF& box, const EffectParams& p) {
    float px0 = 0, py0 = 0, pw = 0, ph = 0;
    computeTapeCurvePlotBounds(box, px0, py0, pw, ph);
    float holdFrac = static_cast<float>(std::clamp(p.dropB, 0, 42)) * 0.01f;
    float midU = holdFrac + (1.0f - holdFrac) * 0.5f;
    float v0 = static_cast<float>(evalTapeStopCurve(p, holdFrac));
    float v1 = static_cast<float>(evalTapeStopCurve(p, midU));
    float v2 = static_cast<float>(evalTapeStopCurve(p, 1.0));
    return {{
        { px0 + holdFrac * pw, py0 + (1.0f - v0) * ph },
        { px0 + midU * pw,     py0 + (1.0f - v1) * ph },
        { px0 + pw,            py0 + (1.0f - v2) * ph }
    }};
}

void VoxPaintEditor::drawTapeStopCurveEditor(juce::Graphics& g, const EffectParams& p, uint32_t accentRGB) {
    if (rcTapeCurveBox.w() < 40.0f || rcTapeCurveBox.h() < 24.0f) return;
    juce::ColourGradient boxGrad(colF(0.06f, 0.042f, 0.105f, 0.96f), rcTapeCurveBox.left, rcTapeCurveBox.top,
                                 colF(0.025f, 0.018f, 0.055f, 0.98f), rcTapeCurveBox.left, rcTapeCurveBox.bottom, false);
    g.setGradientFill(boxGrad);
    g.fillRoundedRectangle(rcTapeCurveBox.j(), 10.0f);
    g.setColour(colRGB(accentRGB, (dragMode == DragMode::TapeCurveDrag || rcTapeCurveBox.contains(mouseX, mouseY)) ? 0.72f : 0.36f));
    g.drawRoundedRectangle(rcTapeCurveBox.j(), 10.0f, 1.15f);

    float px0 = 0, py0 = 0, pw = 0, ph = 0;
    computeTapeCurvePlotBounds(rcTapeCurveBox, px0, py0, pw, ph);

    g.setColour(colF(1.0f, 1.0f, 1.0f, 0.07f));
    for (int r = 0; r <= 2; ++r) {
        float gy = py0 + (static_cast<float>(r) * 0.5f) * ph;
        g.drawLine(px0, gy, px0 + pw, gy, 0.8f);
    }
    for (int c = 1; c < 4; ++c) {
        float gx = px0 + (static_cast<float>(c) * 0.25f) * pw;
        g.drawLine(gx, py0, gx, py0 + ph, 0.8f);
    }

    juce::Path curvePath, fillPath;
    constexpr int kSteps = 44;
    for (int i = 0; i <= kSteps; ++i) {
        double u = static_cast<double>(i) / static_cast<double>(kSteps);
        float vx = px0 + static_cast<float>(u) * pw;
        float speed = static_cast<float>(evalTapeStopCurve(p, u));
        float vy = py0 + (1.0f - speed) * ph;
        if (i == 0) {
            curvePath.startNewSubPath(vx, vy);
            fillPath.startNewSubPath(vx, py0 + ph);
            fillPath.lineTo(vx, vy);
        } else {
            curvePath.lineTo(vx, vy);
            fillPath.lineTo(vx, vy);
        }
    }
    fillPath.lineTo(px0 + pw, py0 + ph);
    fillPath.closeSubPath();

    juce::ColourGradient areaGrad(colRGB(accentRGB, 0.34f), px0, py0,
                                  colRGB(accentRGB, 0.03f), px0, py0 + ph, false);
    g.setGradientFill(areaGrad);
    g.fillPath(fillPath);

    g.setColour(colRGB(accentRGB, 0.26f));
    g.strokePath(curvePath, juce::PathStrokeType(5.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(colRGB(accentRGB, 0.96f));
    g.strokePath(curvePath, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    auto pts = getTapeCurveHandlePoints(rcTapeCurveBox, p);
    for (int i = 0; i < 3; ++i) {
        bool hot = (dragMode == DragMode::TapeCurveDrag && dragTapeHandle == i) ||
                   (dragMode == DragMode::None && hoverTapeHandle == i);
        float hr = hot ? 5.2f : 4.1f;
        g.setColour(colRGB(accentRGB, hot ? 0.55f : 0.28f));
        g.fillEllipse(pts[static_cast<size_t>(i)].x - hr * 1.8f, pts[static_cast<size_t>(i)].y - hr * 1.8f, hr * 3.6f, hr * 3.6f);
        g.setColour(colF(0.05f, 0.03f, 0.10f, 0.96f));
        g.fillEllipse(pts[static_cast<size_t>(i)].x - (hr + 1.0f), pts[static_cast<size_t>(i)].y - (hr + 1.0f), (hr + 1.0f) * 2.0f, (hr + 1.0f) * 2.0f);
        g.setColour(colF(0.99f, 0.98f, 1.0f, 1.0f));
        g.fillEllipse(pts[static_cast<size_t>(i)].x - hr, pts[static_cast<size_t>(i)].y - hr, hr * 2.0f, hr * 2.0f);
    }

    if (dragMode == DragMode::TapeCurveDrag && dragTapeHandle >= 0 && dragTapeHandle < 3) {
        char tip[32];
        if (dragTapeHandle == 0) std::snprintf(tip, sizeof(tip), "Hold %d%%", std::clamp(p.dropB, 0, 42));
        else if (dragTapeHandle == 1) std::snprintf(tip, sizeof(tip), "Curve %d%%", static_cast<int>(std::round(p.knob1 * 100.0f)));
        else std::snprintf(tip, sizeof(tip), "Floor %d%%", static_cast<int>(std::round(p.knob4 * 42.0f)));
        float hx = std::clamp(pts[static_cast<size_t>(dragTapeHandle)].x, rcTapeCurveBox.left + 26.0f, rcTapeCurveBox.right - 26.0f);
        RectF rcTip{ hx - 26.0f, rcTapeCurveBox.top - 14.0f, hx + 26.0f, rcTapeCurveBox.top + 1.0f };
        g.setColour(colF(0.06f, 0.04f, 0.13f, 0.96f)); g.fillRoundedRectangle(rcTip.j(), 4.5f);
        g.setColour(colRGB(accentRGB, 0.92f)); g.drawRoundedRectangle(rcTip.j(), 4.5f, 1.0f);
        drawTextFit(g, tip, rcTip, 8.8f, true, colF(0.98f, 0.97f, 1.0f, 1.0f));
    }

    drawTextFit(g, "Drag how it slows down",
                { rcTapeCurveBox.left - 8.0f, rcTapeCurveBox.bottom + 3.0f, rcTapeCurveBox.right + 8.0f, rcTapeCurveBox.bottom + 18.0f },
                9.8f, true, colF(0.74f, 0.72f, 0.86f, 1.0f));
}

void VoxPaintEditor::drawDropdownPill(juce::Graphics& g, const InspectorSlot& slot, uint32_t accentRGB) {
    drawAcrylicKey3D(g, slot.rc, 8.0f, accentRGB, false, false, false, 0.94f);
    drawTextFit(g, slot.valueStr + " v", slot.rc, 9.4f, true, colF(0.96f, 0.96f, 1.0f, 1.0f));
    float cx = slot.rc.cx();
    if (slot.dotCount > 0) {
        float dotY = slot.rc.bottom + 7.5f;
        float span = (slot.dotCount - 1) * 7.0f;
        float dx0 = cx - span * 0.5f;
        for (int d = 0; d < slot.dotCount; ++d) {
            float dr = (d == slot.dotActive) ? 2.2f : 1.5f;
            g.setColour((d == slot.dotActive) ? colRGB(accentRGB, 1.0f) : colF(0.32f, 0.29f, 0.45f, 0.8f));
            g.fillEllipse(dx0 + d * 7.0f - dr, dotY - dr, dr * 2.0f, dr * 2.0f);
        }
    }
    drawTextFit(g, slot.label, { cx - 34.0f, slot.rc.bottom + 12.0f, cx + 34.0f, slot.rc.bottom + 28.0f },
                10.5f, true, colF(0.74f, 0.72f, 0.86f, 1.0f));
}

juce::Path VoxPaintEditor::buildStereoWavePath(const std::vector<float>& rawPeaksL, const std::vector<float>& rawPeaksR,
                                               float midY, float maxAmp, float minAmpPx, float animTime, float animDepth,
                                               float playheadFrac, bool isPlaying, bool contourLift) const {
    juce::Path pg;
    if (rawPeaksL.empty()) return pg;
    int n = static_cast<int>(rawPeaksL.size());
    const std::vector<float>& peaksR = (rawPeaksR.size() == rawPeaksL.size()) ? rawPeaksR : rawPeaksL;
    std::vector<float> smoothL(static_cast<size_t>(n), 0.0f);
    std::vector<float> smoothR(static_cast<size_t>(n), 0.0f);
    for (int i = 0; i < n; ++i) {
        float sL = 0.0f, sR = 0.0f, wsum = 0.0f;
        for (int k = -2; k <= 2; ++k) {
            int j = std::clamp(i + k, 0, n - 1);
            float w = (k == 0) ? 4.0f : (std::abs(k) == 1 ? 2.4f : 0.9f);
            sL += rawPeaksL[static_cast<size_t>(j)] * w;
            sR += peaksR[static_cast<size_t>(j)] * w;
            wsum += w;
        }
        auto shapeSample = [&](float base, float chanPhase) -> float {
            if (contourLift && base > 0.004f) base = std::pow(base, 0.80f);
            if (animDepth > 0.0001f) {
                float xFrac = static_cast<float>(i) / static_cast<float>(std::max(1, n - 1));
                float w1 = std::sin(animTime * 3.4f - xFrac * 12.5f + chanPhase);
                float w2 = std::cos(animTime * 5.2f + xFrac * 21.0f - chanPhase * 0.5f);
                float w3 = std::sin(animTime * 8.4f - xFrac * 34.0f);
                float mod = 0.58f * w1 + 0.28f * w2 + 0.14f * w3;
                if (base > 0.012f) {
                    base *= (1.0f + animDepth * mod);
                    base += animDepth * 0.042f * (0.5f + 0.5f * w1);
                } else {
                    base += animDepth * 0.018f * (0.5f + 0.5f * std::sin(animTime * 2.8f - xFrac * 10.0f));
                }
                if (isPlaying && playheadFrac >= 0.0f) {
                    float dist = (xFrac - playheadFrac);
                    float pulse = std::exp(-dist * dist * 120.0f);
                    base *= (1.0f + pulse * (0.20f + 0.08f * std::sin(animTime * 15.0f)));
                }
            }
            return std::clamp(base, 0.0f, 1.12f);
        };
        smoothL[static_cast<size_t>(i)] = shapeSample(sL / wsum, 0.0f);
        smoothR[static_cast<size_t>(i)] = shapeSample(sR / wsum, 0.25f);
    }

    float x0 = rcStage.left + 14.0f;
    float span = rcStage.w() - 28.0f;
    auto ptTop = [&](int idx) -> juce::Point<float> {
        int i = std::clamp(idx, 0, n - 1);
        float x = x0 + (static_cast<float>(i) / static_cast<float>(std::max(1, n - 1))) * span;
        float y = midY - std::max(minAmpPx, smoothL[static_cast<size_t>(i)] * maxAmp);
        return { x, y };
    };
    auto ptBot = [&](int idx) -> juce::Point<float> {
        int i = std::clamp(idx, 0, n - 1);
        float x = x0 + (static_cast<float>(i) / static_cast<float>(std::max(1, n - 1))) * span;
        float y = midY + std::max(minAmpPx, smoothR[static_cast<size_t>(i)] * maxAmp);
        return { x, y };
    };

    pg.startNewSubPath(ptTop(0));
    for (int i = 0; i < n - 1; ++i) {
        auto p0 = ptTop(i - 1), p1 = ptTop(i), p2 = ptTop(i + 1), p3 = ptTop(i + 2);
        pg.cubicTo(p1.x + (p2.x - p0.x) / 6.0f, p1.y + (p2.y - p0.y) / 6.0f,
                   p2.x - (p3.x - p1.x) / 6.0f, p2.y - (p3.y - p1.y) / 6.0f, p2.x, p2.y);
    }
    pg.lineTo(ptBot(n - 1));
    for (int i = n - 1; i > 0; --i) {
        auto p0 = ptBot(i + 1), p1 = ptBot(i), p2 = ptBot(i - 1), p3 = ptBot(i - 2);
        pg.cubicTo(p1.x + (p2.x - p0.x) / 6.0f, p1.y + (p2.y - p0.y) / 6.0f,
                   p2.x - (p3.x - p1.x) / 6.0f, p2.y - (p3.y - p1.y) / 6.0f, p2.x, p2.y);
    }
    pg.closeSubPath();
    return pg;
}

juce::Path VoxPaintEditor::buildWavePath(const std::vector<float>& rawPeaks, float midY, float maxAmp,
                                         float minAmpPx, float animTime, float animDepth,
                                         float playheadFrac, bool isPlaying, bool contourLift) const {
    return buildStereoWavePath(rawPeaks, rawPeaks, midY, maxAmp, minAmpPx, animTime, animDepth, playheadFrac, isPlaying, contourLift);
}

void VoxPaintEditor::fillWaveGradient(juce::Graphics& g, const juce::Path& path, float midY, float maxAmp,
                                      juce::Colour cCrest, juce::Colour cMid, juce::Colour cCore) const {
    if (path.isEmpty()) return;
    juce::ColourGradient grad(cCrest, 0.0f, midY - maxAmp, cCrest, 0.0f, midY + maxAmp, false);
    grad.addColour(0.28, cMid);
    grad.addColour(0.50, cCore);
    grad.addColour(0.72, cMid);
    g.setGradientFill(grad);
    g.fillPath(path);
}

void VoxPaintEditor::fillFeatheredRegion(juce::Graphics& g, const juce::Path& wavePath, float x0, float x1,
                                         float topY, float botY, const std::vector<uint32_t>& cols,
                                         float midY, float maxAmp, float t, float alpha) const {
    if (wavePath.isEmpty() || cols.empty() || x1 <= x0 + 1.0f) return;
    const float FEATHER = std::min(12.0f, (x1 - x0) * 0.24f);
    float mx0 = x0 - FEATHER * 0.5f, mx1 = x1 + FEATHER * 0.5f;

    drawEllipticalRadialGlow(g, 0.5f * (mx0 + mx1), midY,
                             std::max(36.0f, (mx1 - mx0) * 0.65f), std::max(40.0f, maxAmp * 1.18f),
                             colRGB(cols[0], 0.22f), colRGB(cols.back(), 0.0f));

    auto drawVertStrip = [&](float sx0, float sx1, float strAlpha) {
        if (sx1 <= sx0 || strAlpha <= 0.005f) return;
        g.saveState();
        clipRectF(g, sx0, topY, sx1 - sx0, botY - topY);
        if (cols.size() == 1) {
            uint32_t c = cols[0];
            juce::Colour cCore = colF(((c >> 16) & 0xFF) / 255.0f * 0.72f + 0.34f,
                                      ((c >> 8) & 0xFF)  / 255.0f * 0.72f + 0.34f,
                                      (c & 0xFF)         / 255.0f * 0.72f + 0.34f, strAlpha);
            fillWaveGradient(g, wavePath, midY, maxAmp,
                             colRGB(c, 0.56f * strAlpha), colRGB(c, 0.88f * strAlpha), cCore);
        } else {
            juce::ColourGradient grad(colRGB(cols.front(), 0.90f * strAlpha), mx0, midY,
                                      colRGB(cols.back(),  0.90f * strAlpha), mx1, midY, false);
            for (size_t i = 1; i + 1 < cols.size(); ++i) {
                float pos = static_cast<float>(i) / static_cast<float>(cols.size() - 1);
                float shift = 0.05f * std::sin(t * 2.2f + static_cast<float>(i) * 1.7f);
                grad.addColour(std::clamp(pos + shift, 0.01f, 0.99f), colRGB(cols[i], 0.90f * strAlpha));
            }
            g.setGradientFill(grad);
            g.fillPath(wavePath);
        }
        g.restoreState();
    };

    float inner0 = mx0 + FEATHER;
    float inner1 = mx1 - FEATHER;
    if (inner1 <= inner0) {
        drawVertStrip(mx0, mx1, alpha * 0.75f);
    } else {
        drawVertStrip(inner0, inner1, alpha);
        constexpr int kSteps = 5;
        float sw = FEATHER / kSteps;
        for (int s = 0; s < kSteps; ++s) {
            float u = (static_cast<float>(s) + 0.5f) / kSteps;
            drawVertStrip(mx0 + s * sw, mx0 + (s + 1) * sw, alpha * u);
            drawVertStrip(mx1 - (s + 1) * sw, mx1 - s * sw, alpha * u);
        }
    }
}

void VoxPaintEditor::drawPaintedMotionFX(juce::Graphics& g, const PaintRegion& rg, float x0, float x1,
                                         float midY, float maxAmp, float t) const {
    if (x1 <= x0 + 6.0f) return;
    uint32_t col = kEffectMeta[rg.effectId].colorRGB;
    float span = x1 - x0;
    juce::Colour cOrb  = colRGB(col, 0.86f);
    juce::Colour cSoft = colRGB(col, 0.24f);
    juce::Colour cSpec = colF(1.0f, 1.0f, 1.0f, 0.88f);

    switch (rg.effectId) {
        case kBackverb:
            if (rg.params.dropB > 0) {
                double regDur = std::max(0.05, rg.endSec - rg.startSec);
                double cyclesPerBar = kTremoloRates[std::clamp(rg.params.dropB, 0, 12)].beatsOrMult;
                double bpmNow = engine ? engine->getBpm() : 140.0;
                double hz = (bpmNow / 60.0) * (cyclesPerBar / 4.0);
                int steps = std::clamp(static_cast<int>(span * 0.42f), 20, 150);
                float dx = span / static_cast<float>(steps);
                juce::Path scallopTop, scallopBot;
                for (int s = 0; s <= steps; ++s) {
                    float uf = static_cast<float>(s) / static_cast<float>(steps);
                    double tSec = static_cast<double>(uf) * regDur;
                    float w = 0.5f + 0.5f * static_cast<float>(std::sin(2.0 * kPi * hz * tSec));
                    float env = 0.14f + 0.86f * w * w;
                    float xPos = x0 + uf * span;
                    float ampTop = midY - maxAmp * (0.20f + 0.62f * env);
                    float ampBot = midY + maxAmp * (0.20f + 0.62f * env);
                    if (s == 0) {
                        scallopTop.startNewSubPath(xPos, ampTop);
                        scallopBot.startNewSubPath(xPos, ampBot);
                    } else {
                        scallopTop.lineTo(xPos, ampTop);
                        scallopBot.lineTo(xPos, ampBot);
                    }
                    if (s < steps && env < 0.45f) {
                        float notchA = (0.45f - env) * 1.15f;
                        g.setColour(colF(0.035f, 0.022f, 0.068f, std::min(0.68f, notchA)));
                        g.fillRect(xPos, midY - maxAmp * 0.94f, dx + 0.6f, maxAmp * 1.88f);
                    }
                }
                g.setColour(colRGB(col, 0.72f));
                g.strokePath(scallopTop, juce::PathStrokeType(1.35f));
                g.strokePath(scallopBot, juce::PathStrokeType(1.35f));
            }
            for (int k = 0; k < 4; ++k) {
                float u = std::fmod(t * 0.72f + k * 0.25f, 1.0f);
                float px = x0 + u * span;
                float py = midY + std::sin(u * 8.0f + k * 1.9f) * maxAmp * 0.34f * (1.0f - u * 0.45f);
                float r = 1.8f + u * 2.8f;
                g.setColour(cSoft); g.fillEllipse(px - r * 2.6f, py - r * 2.6f, r * 5.2f, r * 5.2f);
                g.setColour(cOrb);  g.fillEllipse(px - r, py - r, r * 2.0f, r * 2.0f);
                g.setColour(cSpec); g.fillEllipse(px - r * 0.42f, py - r * 0.42f, r * 0.84f, r * 0.84f);
            }
            break;
        case kStutterVox:
            for (int k = 0; k < 4; ++k) {
                float u = std::fmod(t * 1.25f, 1.0f);
                int activeStep = static_cast<int>(std::floor(u * 4.0f));
                float px = x0 + (0.14f + 0.22f * k) * span;
                float pulse = (activeStep == k) ? 1.0f : 0.45f;
                float bh = maxAmp * (0.24f + 0.18f * k) * (0.65f + 0.35f * pulse);
                g.setColour(cSoft); g.drawLine(px, midY - bh, px, midY + bh, 4.5f);
                g.setColour(cOrb);  g.drawLine(px, midY - bh, px, midY + bh, 1.8f);
                g.setColour(cSpec);
                g.fillEllipse(px - 2.0f, midY - bh - 2.0f, 4.0f, 4.0f);
                g.fillEllipse(px - 2.0f, midY + bh - 2.0f, 4.0f, 4.0f);
            }
            break;
        case kChop:
            for (int k = 0; k < 6; ++k) {
                float px = x0 + ((static_cast<float>(k) + 0.5f) / 6.0f) * span;
                float pulse = std::max(0.0f, std::sin(t * 7.2f - k * 1.05f));
                float bh = maxAmp * (0.20f + 0.34f * pulse);
                g.setColour(cSoft); g.drawLine(px, midY - bh, px, midY + bh, 4.5f);
                g.setColour(cOrb);  g.drawLine(px, midY - bh, px, midY + bh, 1.6f);
                g.setColour(cSpec);
                g.fillEllipse(px - 2.0f, midY - bh - 2.0f, 4.0f, 4.0f);
                g.fillEllipse(px - 2.0f, midY + bh - 2.0f, 4.0f, 4.0f);
            }
            break;
        case kThrowVox:
            for (int k = 0; k < 4; ++k) {
                float u = std::fmod(t * 0.62f + k * 0.25f, 1.0f);
                float px = x0 + u * span;
                float bounce = ((k % 2 == 0) ? -1.0f : 1.0f) * std::sin(u * 3.14159f) * maxAmp * 0.48f;
                float r = (1.0f - u * 0.55f) * 3.6f;
                g.setColour(cSoft); g.drawEllipse(px - r * 2.2f, midY + bounce - r * 2.2f, r * 4.4f, r * 4.4f, 1.6f);
                g.setColour(cOrb);  g.fillEllipse(px - r, midY + bounce - r, r * 2.0f, r * 2.0f);
                g.setColour(cSpec); g.fillEllipse(px - r * 0.4f, midY + bounce - r * 0.4f, r * 0.8f, r * 0.8f);
            }
            break;
        case kDeepVox: {
            float chestPulse = 0.70f + 0.30f * std::sin(t * 2.8f);
            g.setColour(colRGB(col, 0.14f * chestPulse));
            g.fillRoundedRectangle(x0 + 2.0f, midY - maxAmp * 0.06f, std::max(4.0f, span - 4.0f), maxAmp * 0.88f, 6.0f);
            for (int k = 0; k < 3; ++k) {
                float u = std::fmod(t * 0.58f + k * 0.33f, 1.0f);
                float px = x0 + (0.24f + 0.26f * k) * span;
                float r = 5.0f + u * maxAmp * 0.44f;
                g.setColour(colRGB(col, (1.0f - u * 0.55f) * 0.34f));
                g.drawEllipse(px - r * 1.45f, midY + maxAmp * 0.24f - r * 0.72f, r * 2.90f, r * 1.44f, 2.2f);
                g.setColour(cOrb);
                g.fillEllipse(px - 2.6f, midY + maxAmp * 0.24f - 2.6f, 5.2f, 5.2f);
            }
            break;
        }
        case kHighVox:
            for (int k = 0; k < 4; ++k) {
                float u = std::fmod(t * 0.85f + k * 0.25f, 1.0f);
                float px = x0 + (0.14f + 0.24f * k) * span;
                float py = midY - maxAmp * (0.12f + u * 0.56f);
                float s = (1.0f - u * 0.6f) * 3.2f;
                g.setColour(cSoft); g.fillEllipse(px - s * 2.1f, py - s * 2.1f, s * 4.2f, s * 4.2f);
                g.setColour(cSpec); g.fillEllipse(px - s, py - s, s * 2.0f, s * 2.0f);
            }
            break;
        case kTapeStop: {
            float u = std::fmod(t * 0.70f, 1.0f);
            float px = x0 + u * span;
            float py = midY - maxAmp * 0.32f + (u * u) * maxAmp * 0.74f;
            g.setColour(cSoft); g.drawLine(x0, midY - maxAmp * 0.32f, px, py, 2.5f);
            g.fillEllipse(px - 6.5f, py - 6.5f, 13.0f, 13.0f);
            g.setColour(cSpec); g.fillEllipse(px - 3.0f, py - 3.0f, 6.0f, 6.0f);
            break;
        }
        case kDoubler:
            for (int k = 0; k < 3; ++k) {
                float u = std::fmod(t * 0.78f + k * 0.33f, 1.0f);
                float px = x0 + u * span;
                float sep = 6.0f + std::sin(u * 3.14159f) * maxAmp * 0.36f;
                g.setColour(cOrb);  g.fillEllipse(px - 2.6f, midY - sep - 2.6f, 5.2f, 5.2f);
                g.fillEllipse(px - 2.6f, midY + sep - 2.6f, 5.2f, 5.2f);
                g.setColour(cSpec); g.fillEllipse(px - 1.2f, midY - sep - 1.2f, 2.4f, 2.4f);
                g.fillEllipse(px - 1.2f, midY + sep - 1.2f, 2.4f, 2.4f);
            }
            break;
        case kPhone: {
            float cx = x0 + span * 0.5f;
            for (int k = 0; k < 3; ++k) {
                float u = std::fmod(t * 0.90f + k * 0.33f, 1.0f);
                float rad = 4.0f + u * std::min(span * 0.45f, maxAmp * 0.65f);
                g.setColour(cSoft); g.drawEllipse(cx - rad, midY - rad, rad * 2.0f, rad * 2.0f, 1.8f);
            }
            g.setColour(cSpec); g.fillEllipse(cx - 2.8f, midY - 2.8f, 5.6f, 5.6f);
            break;
        }
        case kRise:
            for (int k = 0; k < 4; ++k) {
                float u = std::fmod(t * 0.85f + k * 0.25f, 1.0f);
                float px = x0 + (0.14f + 0.72f * u) * span;
                float py = midY + maxAmp * 0.38f - u * maxAmp * 0.82f;
                g.setColour(cOrb);
                g.drawLine(px - 3.5f, py + 3.0f, px, py - 2.0f, 1.8f);
                g.drawLine(px, py - 2.0f, px + 3.5f, py + 3.0f, 1.8f);
                g.setColour(cSpec); g.fillEllipse(px - 1.6f, py - 3.6f, 3.2f, 3.2f);
            }
            break;
        case kFreeze:
            for (int k = 0; k < 4; ++k) {
                float px = x0 + (0.16f + 0.22f * k) * span;
                float py = midY + std::sin(t * 1.6f + k * 1.9f) * maxAmp * 0.42f;
                float r = 2.6f + 1.2f * std::sin(t * 3.2f + k);
                g.setColour(cSoft); g.fillEllipse(px - r * 2.4f, py - r * 2.4f, r * 4.8f, r * 4.8f);
                g.setColour(cSpec);
                g.drawLine(px - r, py, px + r, py, 1.3f);
                g.drawLine(px, py - r, px, py + r, 1.3f);
            }
            break;
        case kPanning:
            for (int k = 0; k < 4; ++k) {
                float u = static_cast<float>(k) * 0.25f + 0.12f;
                float px = x0 + u * span;
                float py = midY + std::sin(t * 5.2f + k * 1.4f) * maxAmp * 0.46f;
                g.setColour(cSoft);
                g.drawLine(px, midY - maxAmp * 0.46f, px, midY + maxAmp * 0.46f, 1.4f);
                g.fillEllipse(px - 6.0f, py - 6.0f, 12.0f, 12.0f);
                g.setColour(cSpec); g.fillEllipse(px - 2.4f, py - 2.4f, 4.8f, 4.8f);
            }
            break;
        case kPrism: {
            float cx = x0 + span * 0.5f;
            for (int k = 0; k < 3; ++k) {
                float ang = t * 2.2f + k * 2.0944f;
                float px = cx + std::cos(ang) * std::min(span * 0.36f, 48.0f);
                float py = midY + std::sin(ang * 1.4f) * maxAmp * 0.36f;
                g.setColour(cSoft);
                g.drawLine(cx, midY, px, py, 1.4f);
                g.fillEllipse(px - 6.5f, py - 6.5f, 13.0f, 13.0f);
                g.setColour(cSpec); g.fillEllipse(px - 2.4f, py - 2.4f, 4.8f, 4.8f);
            }
            break;
        }
        case kFormant:
            for (int k = 0; k < 4; ++k) {
                float u = (static_cast<float>(k) + 0.5f) / 4.0f;
                float px = x0 + u * span;
                float bh = maxAmp * (0.28f + 0.24f * std::sin(t * 3.8f + k * 1.4f));
                g.setColour(cSoft);
                g.drawLine(px - 6.0f, midY, px, midY - bh, 2.2f);
                g.drawLine(px, midY - bh, px + 6.0f, midY, 2.2f);
                g.setColour(cSpec); g.fillEllipse(px - 2.1f, midY - bh - 2.1f, 4.2f, 4.2f);
            }
            break;
        case kHarmony:
            for (int voice = -1; voice <= 1; ++voice) {
                juce::Path hp;
                float yBase = midY + voice * maxAmp * 0.24f;
                hp.startNewSubPath(x0, yBase);
                for (int k = 1; k <= 10; ++k) {
                    float u = static_cast<float>(k) / 10.0f;
                    hp.lineTo(x0 + u * span, yBase + std::sin(u * 8.0f + t * 3.2f + voice) * 5.0f);
                }
                g.setColour(voice == 0 ? cOrb : cSoft);
                g.strokePath(hp, juce::PathStrokeType(voice == 0 ? 1.8f : 1.4f));
            }
            break;
        case kDrive:
            for (int k = 0; k < 5; ++k) {
                float u = std::fmod(t * 1.35f + k * 0.20f, 1.0f);
                float px = x0 + u * span;
                float zig = ((k % 2 == 0) ? -1.0f : 1.0f) * maxAmp * 0.36f;
                g.setColour(cSoft); g.fillEllipse(px - 6.0f, midY + zig - 6.0f, 12.0f, 12.0f);
                g.setColour(cOrb);  g.drawLine(px - 4.0f, midY, px, midY + zig, 1.8f);
                g.setColour(cSpec); g.fillEllipse(px - 2.0f, midY + zig - 2.0f, 4.0f, 4.0f);
            }
            break;
        case kOrbit8D:
            for (int k = 0; k < 4; ++k) {
                float ang = t * 2.8f + k * 1.5708f;
                float px = x0 + (0.5f + 0.40f * std::sin(ang)) * span;
                float py = midY + std::cos(ang * 2.0f) * maxAmp * 0.42f;
                g.setColour(cSoft); g.drawEllipse(px - 6.5f, py - 6.5f, 13.0f, 13.0f, 1.4f);
                g.setColour(cSpec); g.fillEllipse(px - 2.3f, py - 2.3f, 4.6f, 4.6f);
            }
            break;
        case kSlapback:
            for (int k = 0; k < 2; ++k) {
                float px = x0 + (0.28f + k * 0.44f) * span;
                float bh = maxAmp * (k == 0 ? 0.52f : 0.34f);
                g.setColour(cSoft); g.drawLine(px, midY - bh, px, midY + bh, 4.0f);
                g.setColour(cSpec); g.fillEllipse(px - 2.4f, midY - bh - 2.4f, 4.8f, 4.8f);
                g.fillEllipse(px - 2.4f, midY + bh - 2.4f, 4.8f, 4.8f);
            }
            break;
        case kGlitch:
            for (int k = 0; k < 6; ++k) {
                float px = x0 + ((static_cast<float>(k) + 0.5f) / 6.0f) * span;
                float bh = maxAmp * (0.22f + 0.36f * std::abs(std::cos(t * 9.5f + k * 2.1f)));
                float sh = (k % 2 == 0) ? -8.0f : 8.0f;
                g.setColour(cOrb); g.drawLine(px, midY - bh + sh, px, midY + bh + sh, 2.0f);
                g.setColour(cSpec); g.fillEllipse(px - 1.8f, midY + sh - 1.8f, 3.6f, 3.6f);
            }
            break;
        case kAirDeEss:
            for (int k = 0; k < 4; ++k) {
                float u = std::fmod(t * 0.78f + k * 0.25f, 1.0f);
                float px = x0 + (0.14f + 0.22f * k) * span;
                float py = midY - maxAmp * (0.22f + u * 0.48f);
                g.setColour(cSoft); g.drawLine(px - 3.5f, py, px + 3.5f, py, 1.3f);
                g.drawLine(px, py - 3.5f, px, py + 3.5f, 1.3f);
                g.setColour(cSpec); g.fillEllipse(px - 1.6f, py - 1.6f, 3.2f, 3.2f);
            }
            break;
        case kShimmer:
            for (int k = 0; k < 5; ++k) {
                float u = std::fmod(t * 0.55f + k * 0.20f, 1.0f);
                float px = x0 + (0.10f + 0.20f * k) * span;
                float py = midY + maxAmp * 0.36f - u * maxAmp * 0.84f;
                float rad = 3.2f + (1.0f - u) * 2.2f;
                g.setColour(cSoft); g.fillEllipse(px - rad * 2.0f, py - rad * 2.0f, rad * 4.0f, rad * 4.0f);
                g.setColour(cSpec); g.drawLine(px - rad, py, px + rad, py, 1.3f); g.drawLine(px, py - rad, px, py + rad, 1.3f);
            }
            break;
        case kJetSweep:
            for (int waveIdx = 0; waveIdx < 2; ++waveIdx) {
                juce::Path jp;
                float ph = t * 5.2f + waveIdx * 1.6f;
                jp.startNewSubPath(x0, midY);
                for (int k = 1; k <= 14; ++k) {
                    float u = static_cast<float>(k) / 14.0f;
                    jp.lineTo(x0 + u * span, midY + std::sin(u * 10.0f - ph) * maxAmp * 0.38f);
                }
                g.setColour(waveIdx == 0 ? cOrb : cSoft);
                g.strokePath(jp, juce::PathStrokeType(waveIdx == 0 ? 1.9f : 3.2f));
            }
            break;
        case kSubDrop:
            for (int k = 0; k < 3; ++k) {
                float u = std::fmod(t * 0.85f + k * 0.33f, 1.0f);
                float px = x0 + (0.20f + 0.30f * k) * span;
                float rad = 5.0f + u * maxAmp * 0.44f;
                g.setColour(cSoft); g.drawEllipse(px - rad, midY + maxAmp * 0.14f - rad * 0.55f, rad * 2.0f, rad * 1.10f, 2.2f);
                g.setColour(cOrb);  g.fillEllipse(px - 3.0f, midY + maxAmp * 0.14f - 3.0f, 6.0f, 6.0f);
            }
            break;
        default:
            for (int k = 0; k < 5; ++k) {
                float u = std::fmod(t * 0.90f + k * 0.20f, 1.0f);
                float px = x0 + u * span;
                float py = midY + std::sin(t * 5.5f + u * 11.0f) * maxAmp * 0.34f;
                g.setColour(cSoft); g.fillEllipse(px - 5.5f, py - 5.5f, 11.0f, 11.0f);
                g.setColour(cSpec); g.fillEllipse(px - 2.2f, py - 2.2f, 4.4f, 4.4f);
            }
            break;
    }
}

void VoxPaintEditor::paint(juce::Graphics& g) {
    if (!engine) return;
    float sx = static_cast<float>(getWidth()) / static_cast<float>(kUiWidth);
    float sy = static_cast<float>(getHeight()) / static_cast<float>(kUiHeight);
    g.addTransform(juce::AffineTransform::scale(sx, sy));

    float dtSec = 1.0f / 60.0f;
    float timeSec = animClock;
    bool capNow = engine->isCapturing();
    auto regs = engine->getRegionsSnapshot();
    int selRegId = engine->getSelectedRegionId();
    int effInspector = effectiveInspectorEffect();
    uint32_t brushRGB = (effInspector >= 0) ? kEffectMeta[effInspector].colorRGB : 0xA066FF;
    float activeTabCx = (activeEffect >= 0) ? rcTabs[activeEffect].cx() : -100.0f;

    renderBackdrop(g, timeSec, brushRGB, activeTabCx, capNow);

    // 1. Logo + Create By Team Audio Wave pill
    {
        float targetH = 54.0f;
        float sc = targetH / kLogoVecH;
        float x0 = rcLogo.left;
        float y0 = 10.5f;
        juce::AffineTransform xf = juce::AffineTransform::scale(sc).translated(x0, y0);

        g.saveState();
        g.addTransform(xf);
        juce::ColourGradient pGrad(colRGB(0xC7A5F9, 1.0f), 0.0f, 4.0f, colRGB(0xB38AE8, 1.0f), 0.0f, kLogoVecH - 4.0f, false);
        g.setGradientFill(pGrad);
        g.fillPath(logoPathPill);
        g.setColour(colF(0.032f, 0.020f, 0.068f, 1.0f));
        g.fillPath(logoPathDark);
        g.setColour(colF(0.99f, 0.99f, 1.0f, 1.0f));
        g.fillPath(logoPathWhite);
        g.restoreState();

        RectF rSigDraw = rcSig.shifted(0.0f, (pressedBtn == 24) ? 1.0f : ((hoverBtn == 24) ? -0.4f : 0.0f));
        drawAcrylicKey3D(g, rSigDraw, 9.0f, 0x7A4CE0, false, hoverBtn == 24, pressedBtn == 24, 0.94f);
        drawTextFit(g, "Create By Team Audio Wave", rSigDraw, 10.0f, true,
                    hoverBtn == 24 ? colF(0.98f, 0.95f, 1.0f, 1.0f) : colRGB(0xDEC6FF, 1.0f));
    }

    auto shiftBtn = [&](const RectF& r, int btnId) -> RectF {
        float dy = (pressedBtn == btnId) ? 1.2f : ((hoverBtn == btnId) ? -0.4f : 0.0f);
        return r.shifted(0.0f, dy);
    };

    // Top-Right Utility Pills
    {
        bool withSong = engine->isWithSongMode();
        RectF rSm = shiftBtn(rcSongModeBtn, 35);
        g.setColour(colF(0.055f, 0.042f, 0.105f, 0.96f));
        g.fillRoundedRectangle(rSm.j(), 12.0f);
        g.setColour(colF(0.32f, 0.27f, 0.50f, hoverBtn == 35 ? 0.85f : 0.45f));
        g.drawRoundedRectangle(rSm.j(), 12.0f, 1.0f);
        float splitX = rSm.left + rSm.w() * 0.41f;
        RectF rSolo{ rSm.left + 2.0f, rSm.top + 2.0f, splitX - 1.0f, rSm.bottom - 2.0f };
        RectF rSong{ splitX + 1.0f, rSm.top + 2.0f, rSm.right - 2.0f, rSm.bottom - 2.0f };
        if (!withSong) {
            drawAcrylicKey3D(g, rSolo, 10.0f, 0x12D0F5, true, hoverBtn == 35, pressedBtn == 35, 0.96f);
        } else {
            drawAcrylicKey3D(g, rSong, 10.0f, 0x9E75FF, true, hoverBtn == 35, pressedBtn == 35, 0.96f);
        }
        drawTextFit(g, "Solo", rSolo, 9.5f, true, !withSong ? colF(0.04f, 0.03f, 0.08f, 1.0f) : colF(0.72f, 0.70f, 0.84f, 0.82f));
        drawTextFit(g, "With song", rSong, 9.5f, true, withSong ? colF(0.04f, 0.03f, 0.08f, 1.0f) : colF(0.72f, 0.70f, 0.84f, 0.82f));
    }

    int curSnap = engine->getSnapMode();
    const char* snapLabels[4] = { "Snap", "1/4", "1/8", "1/16" };
    drawAcrylicKey3D(g, rcSnapBtn, 12.0f, (curSnap > 0) ? 0x8F6BF0 : 0x524672, curSnap > 0, hoverBtn == 23, pressedBtn == 23, 0.96f);
    drawTextFit(g, snapLabels[curSnap], shiftBtn(rcSnapBtn, 23), 10.5f, true,
                (curSnap > 0) ? colF(0.05f, 0.03f, 0.10f, 1.0f) : colF(0.76f, 0.74f, 0.88f, 0.88f));

    drawAcrylicKey3D(g, rcVibeBtn, 12.0f, 0x524672, false, hoverBtn == 21, pressedBtn == 21, 0.96f);
    {
        RectF rVb = shiftBtn(rcVibeBtn, 21);
        int gen = engine->getPresetGenre();
        g.setColour(colRGB(brushRGB, 0.95f));
        g.fillEllipse(rVb.left + 12.5f - 3.3f, rVb.cy() - 3.3f, 6.6f, 6.6f);
        drawTextFit(g, (gen > 0) ? "Style*" : "Presets", { rVb.left + 18.0f, rVb.top, rVb.right - 5.0f, rVb.bottom },
                    10.5f, true, colRGB(0xEFEAFF, 1.0f));
    }

    bool bypNow = engine->isBypassed();
    int abSlot = engine->getCompareSlot();
    uint32_t abCol = bypNow ? 0xFF8C24 : ((abSlot == 1) ? 0x12D0F5 : 0x524672);
    bool abLit = bypNow || (abSlot == 1);
    drawAcrylicKey3D(g, rcBypassBtn, 12.0f, abCol, abLit, hoverBtn == 22, pressedBtn == 22, 0.96f);
    drawTextFit(g, bypNow ? "BYP" : ((abSlot == 1) ? "SLOT B" : "SLOT A"), shiftBtn(rcBypassBtn, 22), 9.6f, true,
                abLit ? colF(0.05f, 0.03f, 0.08f, 1.0f) : colF(0.92f, 0.90f, 0.98f, 0.95f));

    drawAcrylicKey3D(g, rcUndo, 12.0f, 0x4A4068, false, hoverBtn == 6, pressedBtn == 6, 0.96f);
    drawTextFit(g, juce::CharPointer_UTF8("\xe2\x86\xb6"), shiftBtn(rcUndo, 6), 13.0f, false,
                colF(0.92f, 0.90f, 1.0f, engine->canUndo() ? 0.96f : 0.34f));

    drawAcrylicKey3D(g, rcRedo, 12.0f, 0x4A4068, false, hoverBtn == 7, pressedBtn == 7, 0.96f);
    drawTextFit(g, juce::CharPointer_UTF8("\xe2\x86\xb7"), shiftBtn(rcRedo, 7), 13.0f, false,
                colF(0.92f, 0.90f, 1.0f, engine->canRedo() ? 0.96f : 0.34f));

    drawAcrylicKey3D(g, rcClear, 12.0f, 0x4A4068, false, hoverBtn == 8, pressedBtn == 8, 0.96f);
    {
        RectF rClr = shiftBtn(rcClear, 8);
        float clrAlpha = regs.empty() ? 0.45f : 0.96f;
        float cx = rClr.left + 14.5f, cy = rClr.cy();
        g.setColour(colF(0.93f, 0.91f, 0.99f, clrAlpha));
        g.drawLine(cx - 1.5f, cy - 5.2f, cx + 1.5f, cy - 5.2f, 1.15f);
        g.drawLine(cx - 4.2f, cy - 3.6f, cx + 4.2f, cy - 3.6f, 1.15f);
        g.drawRoundedRectangle(cx - 3.1f, cy - 3.2f, 6.2f, 7.8f, 0.9f, 1.1f);
        g.drawLine(cx - 1.1f, cy - 1.4f, cx - 1.1f, cy + 2.8f, 0.95f);
        g.drawLine(cx + 1.1f, cy - 1.4f, cx + 1.1f, cy + 2.8f, 0.95f);
        drawTextFit(g, "Clear all", { rClr.left + 22.0f, rClr.top, rClr.right - 5.0f, rClr.bottom },
                    10.5f, true, colF(0.94f, 0.92f, 1.0f, clrAlpha), juce::Justification::centredLeft);
    }

    drawAcrylicKey3D(g, rcBpm, 12.0f, 0x4A4068, false, hoverBtn == 9, pressedBtn == 9, 0.96f);
    {
        RectF rBp = shiftBtn(rcBpm, 9);
        drawTextFit(g, juce::String(static_cast<int>(std::round(engine->getBpm()))),
                    { rBp.left + 6.0f, rBp.top, rBp.left + 38.0f, rBp.bottom }, 10.5f, true,
                    colF(0.98f, 0.97f, 1.0f, 1.0f), juce::Justification::centredRight);
        drawTextFit(g, "BPM", { rBp.left + 42.0f, rBp.top, rBp.right - 6.0f, rBp.bottom }, 10.0f, true,
                    colF(0.68f, 0.65f, 0.80f, 0.86f), juce::Justification::centredLeft);
    }

    drawAcrylicKey3D(g, rcHelp, 12.0f, showHelpModal ? 0xA066FF : 0x4A4068, showHelpModal, hoverBtn == 13, pressedBtn == 13, 0.96f);
    drawTextFit(g, "?", shiftBtn(rcHelp, 13), 12.0f, true,
                showHelpModal ? colF(0.04f, 0.03f, 0.08f, 1.0f) : colF(0.94f, 0.92f, 1.0f, 0.95f));

    drawAcrylicKey3D(g, rcSettings, 12.0f, showSettingsModal ? 0x8F68FF : 0x4A4068, showSettingsModal, hoverBtn == 14, pressedBtn == 14, 0.96f);
    {
        RectF rSet = shiftBtn(rcSettings, 14);
        float sx0 = rSet.cx(), sy0 = rSet.cy();
        juce::Colour fg = showSettingsModal ? colF(0.05f, 0.03f, 0.10f, 1.0f) : colF(0.92f, 0.90f, 1.0f, 0.92f);
        juce::Colour bg = showSettingsModal ? colRGB(0x8F68FF, 1.0f) : colF(0.065f, 0.052f, 0.112f, 1.0f);
        g.setColour(fg);
        g.drawLine(sx0 - 5.2f, sy0 - 2.6f, sx0 + 5.2f, sy0 - 2.6f, 1.15f);
        g.drawLine(sx0 - 5.2f, sy0 + 2.6f, sx0 + 5.2f, sy0 + 2.6f, 1.15f);
        g.setColour(bg); g.fillEllipse(sx0 + 2.2f - 1.85f, sy0 - 2.6f - 1.85f, 3.7f, 3.7f);
        g.setColour(fg); g.drawEllipse(sx0 + 2.2f - 1.85f, sy0 - 2.6f - 1.85f, 3.7f, 3.7f, 1.15f);
        g.setColour(bg); g.fillEllipse(sx0 - 2.2f - 1.85f, sy0 + 2.6f - 1.85f, 3.7f, 3.7f);
        g.setColour(fg); g.drawEllipse(sx0 - 2.2f - 1.85f, sy0 + 2.6f - 1.85f, 3.7f, 3.7f, 1.15f);
    }

    // Master Wet, Output Trim, Master Tilt Tone & Wet Width Compact Sliders (y = 54..80)
    {
        float wetNorm   = engine->getMasterWetMix();
        float outNorm   = engine->getMasterOutTrimNorm();
        float outDb     = engine->getMasterOutTrimDb();
        float toneVal   = engine->getMacroTone();
        float toneNorm  = 0.5f + 0.5f * toneVal;
        float widthVal  = engine->getWetWidth();
        float widthNorm = std::clamp(widthVal * 0.5f, 0.0f, 1.0f);
        auto drawMasterPill = [&](const RectF& rc, float frac, const juce::String& label, uint32_t accent, int btnId) {
            bool act = (pressedBtn == btnId ||
                        (btnId == 27 && dragMode == DragMode::MasterWetDrag) ||
                        (btnId == 28 && dragMode == DragMode::MasterOutDrag) ||
                        (btnId == 32 && dragMode == DragMode::MasterToneDrag) ||
                        (btnId == 34 && dragMode == DragMode::MasterWidthDrag));
            drawAcrylicKey3D(g, rc, 10.0f, 0x4A4068, false, hoverBtn == btnId || act, act, 0.94f);
            g.saveState();
            juce::Path cp; cp.addRoundedRectangle(rc.j(), 10.0f); g.reduceClipRegion(cp);
            g.setColour(colRGB(accent, act ? 0.34f : 0.22f));
            if (btnId == 32) {
                float midX = rc.cx();
                float valX = rc.left + rc.w() * std::clamp(frac, 0.0f, 1.0f);
                g.fillRect(std::min(midX, valX), rc.top, std::max(1.5f, std::abs(valX - midX)), rc.h());
            } else {
                g.fillRect(rc.left, rc.top, rc.w() * std::clamp(frac, 0.0f, 1.0f), rc.h());
            }
            g.restoreState();
            drawTextFit(g, label, rc, 8.8f, true, colF(0.95f, 0.94f, 1.0f, 0.96f));
        };
        char wBuf[24], oBuf[24], tBuf[24], wiBuf[24];
        std::snprintf(wBuf,  sizeof(wBuf),  "WET %d%%",   static_cast<int>(std::round(wetNorm * 100.0f)));
        std::snprintf(oBuf,  sizeof(oBuf),  "OUT %+.1fdB", outDb);
        std::snprintf(tBuf,  sizeof(tBuf),  "TONE %+d",   static_cast<int>(std::round(toneVal * 100.0f)));
        std::snprintf(wiBuf, sizeof(wiBuf), "WIDE %d%%",  static_cast<int>(std::round(widthVal * 100.0f)));
        drawMasterPill(rcWetPill,   wetNorm,   wBuf,  brushRGB, 27);
        drawMasterPill(rcOutPill,   outNorm,   oBuf,  0x12D0F5, 28);
        drawMasterPill(rcTonePill,  toneNorm,  tBuf,  0x36F9D8, 32);
        drawMasterPill(rcWidthPill, widthNorm, wiBuf, 0xC77DFF, 34);
    }

    // Transport Outer Housing Capsule (Capture | Play | Drag out)
    {
        RectF rcDock{ rcCapture.left - 5.0f, rcCapture.top - 5.0f, rcDragOut.right + 5.0f, rcDragOut.bottom + 5.0f };
        g.setColour(colF(0.008f, 0.004f, 0.020f, 0.44f));
        g.fillRoundedRectangle(rcDock.left + 1.0f, rcDock.top + 2.0f, rcDock.w(), rcDock.h() + 1.0f, 23.5f);
        g.setColour(colF(0.045f, 0.033f, 0.080f, 0.96f));
        g.fillRoundedRectangle(rcDock.j(), 23.0f);
        g.setColour(colF(0.28f, 0.24f, 0.40f, 0.42f));
        g.drawRoundedRectangle(rcDock.j(), 23.0f, 1.0f);
    }

    bool armNow = engine->isListenArmed();
    bool armPulseOn = armNow && engine->isAutoCaptureOnPlay() && engine->isHostTransportSeen();
    uint32_t capCol = capNow ? 0xFF3645u : (armPulseOn ? 0xD9468Fu : 0xB82D40u);
    drawAcrylicKey3D(g, rcCapture, 18.0f, capCol, capNow || armPulseOn, hoverBtn == 1, pressedBtn == 1, 0.98f);
    {
        RectF rCapT = shiftBtn(rcCapture, 1);
        float cx = rCapT.cx(), cy = rCapT.cy();
        if (!capNow) {
            g.setColour(armPulseOn ? colF(0.24f, 0.055f, 0.16f, 0.34f) : colF(0.22f, 0.045f, 0.065f, 0.26f));
            g.fillRoundedRectangle(rCapT.j(), 18.0f);
            g.setColour(armPulseOn ? colRGB(0xFF66A8, 0.50f + 0.32f * std::sin(timeSec * 4.5f))
                                   : colF(0.75f, 0.22f, 0.28f, hoverBtn == 1 ? 0.72f : 0.44f));
            g.drawRoundedRectangle(rCapT.j(), 18.0f, armPulseOn ? 1.35f : 1.0f);
        }
        float pulseR = armPulseOn ? (1.0f + 0.22f * std::sin(timeSec * 4.5f)) : 1.0f;
        g.setColour(colRGB(armPulseOn ? 0xFF66A8u : 0xFF3848u, capNow ? 0.44f : (armPulseOn ? 0.36f : 0.22f)));
        g.fillEllipse(cx - 32.0f - 7.0f * pulseR, cy - 7.0f * pulseR, 14.0f * pulseR, 14.0f * pulseR);
        g.setColour(capNow ? colF(1.0f, 0.96f, 0.96f, 1.0f) : colRGB(armPulseOn ? 0xFF7AE5u : 0xEF4444u, 1.0f));
        g.fillEllipse(cx - 32.0f - 4.2f, cy - 4.2f, 8.4f, 8.4f);
        juce::String capTxt = capNow ? "Stop" : (armPulseOn ? "Listen..." : "Listen");
        drawTextFit(g, capTxt, { cx - 20.0f, rCapT.top, rCapT.right - 6.0f, rCapT.bottom },
                    12.2f, true, colF(0.98f, 0.97f, 1.0f, 1.0f), juce::Justification::centredLeft);
    }

    bool playingNow = engine->isPlaying();
    drawAcrylicKey3D(g, rcPlay, 18.0f, playingNow ? 0xB985FF : 0x5E4A99, playingNow, hoverBtn == 2, pressedBtn == 2, 0.98f);
    {
        RectF rPlayT = shiftBtn(rcPlay, 2);
        float cx = rPlayT.cx(), cy = rPlayT.cy();
        g.setColour(playingNow ? colF(0.05f, 0.03f, 0.10f, 1.0f) : colRGB(0x9474FF, 1.0f));
        if (playingNow) {
            g.fillRoundedRectangle(cx - 26.0f, cy - 4.4f, 8.8f, 8.8f, 1.2f);
        } else {
            juce::Path tri;
            tri.addTriangle(cx - 24.5f, cy - 5.2f, cx - 15.5f, cy, cx - 24.5f, cy + 5.2f);
            g.fillPath(tri);
        }
        drawTextFit(g, playingNow ? "Stop" : "Play", { cx - 10.0f, rPlayT.top, rPlayT.right - 8.0f, rPlayT.bottom },
                    12.8f, true, playingNow ? colF(0.05f, 0.03f, 0.10f, 1.0f) : colF(0.97f, 0.96f, 1.0f, 1.0f),
                    juce::Justification::centredLeft);
    }

    bool canDragOut = !regs.empty();
    {
        RectF rDragT = shiftBtn(rcDragOut, 5);
        if (canDragOut) {
            g.setColour(colRGB(0xC9A7FF, hoverBtn == 5 ? 0.24f : 0.14f));
            g.fillRoundedRectangle(rDragT.left - 2.0f, rDragT.top - 1.5f, rDragT.w() + 4.0f, rDragT.h() + 3.5f, 19.5f);
            juce::ColourGradient dGrad(colRGB(hoverBtn == 5 ? 0xEAD8FF : 0xDFC8FF, 1.0f), rDragT.left, rDragT.top,
                                       colRGB(hoverBtn == 5 ? 0xD7BAFF : 0xCAADFF, 1.0f), rDragT.left, rDragT.bottom, false);
            g.setGradientFill(dGrad);
            g.fillRoundedRectangle(rDragT.j(), 18.0f);
            g.setColour(colRGB(0xF5EBFF, 0.78f));
            g.drawRoundedRectangle(rDragT.j(), 18.0f, 1.0f);
        } else {
            drawAcrylicKey3D(g, rcDragOut, 18.0f, 0x564A7A, false, hoverBtn == 5, pressedBtn == 5, 0.96f);
        }

        float cy = rDragT.cy();
        float iconX = canDragOut ? (rDragT.left + 17.0f) : (rDragT.cx() - 34.0f);
        juce::Colour fgCol = canDragOut ? colF(0.06f, 0.04f, 0.12f, 1.0f) : colF(0.92f, 0.90f, 1.0f, 0.94f);
        juce::Path tray;
        tray.startNewSubPath(iconX, cy + 2.0f); tray.lineTo(iconX, cy - 5.2f);
        tray.startNewSubPath(iconX - 3.2f, cy - 2.2f); tray.lineTo(iconX, cy - 5.4f); tray.lineTo(iconX + 3.2f, cy - 2.2f);
        tray.startNewSubPath(iconX - 5.2f, cy + 1.2f); tray.lineTo(iconX - 5.2f, cy + 4.8f);
        tray.lineTo(iconX + 5.2f, cy + 4.8f); tray.lineTo(iconX + 5.2f, cy + 1.2f);
        g.setColour(fgCol);
        g.strokePath(tray, juce::PathStrokeType(1.65f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (canDragOut) {
            drawTextFit(g, makingExport ? "Making..." : "Drag out", { rDragT.left + 26.0f, rDragT.top, rDragT.right - 34.0f, rDragT.bottom },
                        11.6f, true, fgCol, juce::Justification::centredLeft);
            bool seen[kNumEffects]{};
            std::vector<int> usedEffs;
            for (const auto& rg : regs) if (!seen[rg.effectId]) { seen[rg.effectId] = true; usedEffs.push_back(rg.effectId); }
            int count = std::min(static_cast<int>(usedEffs.size()), 6);
            float dotRight = rDragT.right - 11.0f, step = 4.2f;
            float dotLeft = dotRight - static_cast<float>(std::max(0, count - 1)) * step;
            if (dotLeft < rDragT.left + 84.0f) {
                count = std::max(1, static_cast<int>((dotRight - (rDragT.left + 84.0f)) / step) + 1);
                dotLeft = dotRight - static_cast<float>(count - 1) * step;
            }
            for (int k = 0; k < count; ++k) {
                float dx = dotLeft + k * step;
                g.setColour(colRGB(kEffectMeta[usedEffs[static_cast<size_t>(k)]].colorRGB, 1.0f));
                g.fillEllipse(dx - 3.8f, cy - 3.8f, 7.6f, 7.6f);
                g.setColour(colF(0.08f, 0.05f, 0.14f, 0.94f));
                g.drawEllipse(dx - 3.8f, cy - 3.8f, 7.6f, 7.6f, 1.1f);
            }
        } else {
            drawTextFit(g, makingExport ? "Making..." : "Drag out", { iconX + 10.0f, rDragT.top, rDragT.right - 8.0f, rDragT.bottom },
                        12.2f, true, fgCol, juce::Justification::centredLeft);
        }
    }

    // 2. Effect Carousel
    drawAcrylicKey3D(g, rcScrollLeft, 13.0f, 0x8C6BFF, false, tabScroll > 2.0f && rcScrollLeft.contains(mouseX, mouseY),
                     false, (tabScroll > 2.0f) ? 0.95f : 0.65f);
    drawTextFit(g, "<", rcScrollLeft, 13.0f, true, colF(1, 1, 1, (tabScroll > 2.0f) ? 0.96f : 0.35f));
    drawAcrylicKey3D(g, rcScrollRight, 13.0f, 0x8C6BFF, false, tabScroll < maxTabScroll - 2.0f && rcScrollRight.contains(mouseX, mouseY),
                     false, (tabScroll < maxTabScroll - 2.0f) ? 0.95f : 0.65f);
    drawTextFit(g, ">", rcScrollRight, 13.0f, true, colF(1, 1, 1, (tabScroll < maxTabScroll - 2.0f) ? 0.96f : 0.35f));

    {
        g.saveState();
        clipRectF(g, rcCarousel.left - 4.0f, rcCarousel.top - 10.0f, rcCarousel.w() + 8.0f, rcCarousel.h() + 22.0f);
        for (int i = 0; i < kNumEffects; ++i) {
            bool isSel = (activeEffect == i), isHov = (hoverTab == i);
            uint32_t c = kEffectMeta[i].colorRGB;
            drawEffectCard(g, i, rcTabs[i], isSel, isHov);

            if (rippleTab == i && rippleProg < 1.0f) {
                float rad = 16.0f + rippleProg * 110.0f;
                g.saveState();
                juce::Path rp; rp.addRoundedRectangle(rcTabs[i].j(), 14.0f);
                g.reduceClipRegion(rp);
                g.setColour(colRGB(c, (1.0f - rippleProg) * 0.35f));
                g.fillEllipse(rcTabs[i].cx() - rad, rcTabs[i].cy() - rad * 0.55f, rad * 2.0f, rad * 1.10f);
                g.restoreState();
            }

            float icx = rcTabs[i].left + 24.0f;
            float icy = rcTabs[i].cy() + (isHov && !isSel ? -0.5f : 0.0f);
            g.setColour(isSel ? colF(0.05f, 0.03f, 0.12f, 0.16f) : colRGB(c, 0.14f));
            g.fillRoundedRectangle(icx - 13.0f, icy - 12.5f, 26.0f, 25.0f, 7.5f);
            g.setColour(isSel ? colF(1.0f, 1.0f, 1.0f, 0.32f) : colRGB(c, 0.38f));
            g.drawRoundedRectangle(icx - 13.0f, icy - 12.5f, 26.0f, 25.0f, 7.5f, 0.9f);
            drawEffectIcon(g, i, icx, icy, 16.5f, isSel ? colF(0.04f, 0.03f, 0.08f, 1.0f) : colRGB(c));

            drawTextFit(g, kEffectMeta[i].name, { rcTabs[i].left + 44.0f, rcTabs[i].top, rcTabs[i].right - 16.0f, rcTabs[i].bottom },
                        12.2f, true, isSel ? colF(0.04f, 0.03f, 0.08f, 1.0f) : colF(0.96f, 0.96f, 1.0f, 1.0f),
                        juce::Justification::centredLeft);

            bool isFav = engine->isEffectFavorite(i);
            bool starHov = rcTabStars[i].contains(mouseX, mouseY);
            if (isFav || isHov || isSel || starHov) {
                float sxS = rcTabStars[i].cx(), syS = rcTabStars[i].cy();
                juce::Path star;
                for (int ptIdx = 0; ptIdx < 10; ++ptIdx) {
                    float radS = ((ptIdx & 1) == 0) ? 5.2f : 2.3f;
                    double angS = (ptIdx * 36.0 - 90.0) * kPi / 180.0;
                    float pxS = sxS + radS * static_cast<float>(std::cos(angS));
                    float pyS = syS + radS * static_cast<float>(std::sin(angS));
                    if (ptIdx == 0) star.startNewSubPath(pxS, pyS); else star.lineTo(pxS, pyS);
                }
                star.closeSubPath();
                if (isFav) {
                    g.setColour(colRGB(0xFFD15C, 1.0f));
                    g.fillPath(star);
                } else {
                    g.setColour(isSel ? colF(0.04f, 0.03f, 0.08f, starHov ? 0.85f : 0.42f) : colF(0.92f, 0.90f, 1.0f, starHov ? 0.88f : 0.36f));
                    g.strokePath(star, juce::PathStrokeType(1.05f));
                }
            }

            int cnt = engine->getRegionCountForEffect(i);
            if (cnt > 0) {
                RectF badge{ rcTabs[i].right - 19.0f, rcTabs[i].top - 5.0f, rcTabs[i].right + 1.0f, rcTabs[i].top + 15.0f };
                drawAcrylicKey3D(g, badge, 10.0f, c, true, false, false, 1.0f);
                drawTextFit(g, juce::String(cnt), badge, 10.0f, true, colF(0.04f, 0.03f, 0.08f, 1.0f));
            }
        }
        if (tabScroll > 2.0f) {
            juce::ColourGradient lFade(colF(0.065f, 0.036f, 0.135f, 0.80f), rcCarousel.left - 2.0f, rcCarousel.cy(),
                                       colF(0.065f, 0.036f, 0.135f, 0.0f),  rcCarousel.left + 22.0f, rcCarousel.cy(), false);
            g.setGradientFill(lFade);
            g.fillRoundedRectangle(rcCarousel.left - 2.0f, rcCarousel.top - 1.0f, 24.0f, rcCarousel.h() + 2.0f, 8.0f);
        }
        if (tabScroll < maxTabScroll - 2.0f) {
            juce::ColourGradient rFade(colF(0.065f, 0.036f, 0.135f, 0.0f),  rcCarousel.right - 26.0f, rcCarousel.cy(),
                                       colF(0.065f, 0.036f, 0.135f, 0.78f), rcCarousel.right + 2.0f,  rcCarousel.cy(), false);
            g.setGradientFill(rFade);
            g.fillRoundedRectangle(rcCarousel.right - 26.0f, rcCarousel.top - 1.0f, 28.0f, rcCarousel.h() + 2.0f, 8.0f);
        }
        g.restoreState();
    }

    // Category Filter Chips (6: ALL / FAV / SPACE / PITCH / TIME / MOD+) + Dots Track
    auto matchesFilterPaint = [&](int eff) -> bool {
        if (activeFilter == 0) return true;
        if (activeFilter == 1) return engine->isEffectFavorite(eff);
        return kEffectCategory[eff] == (activeFilter - 1);
    };
    for (int f = 0; f < 6; ++f) {
        bool fAct = (activeFilter == f);
        bool fHov = rcFilterBtns[f].contains(mouseX, mouseY);
        uint32_t fCol = (f == 1) ? 0xFFD15C : brushRGB;
        drawAcrylicKey3D(g, rcFilterBtns[f], 7.0f, fAct ? fCol : 0x524672, fAct, fHov, false, fAct ? 0.96f : 0.78f);
        drawTextFit(g, kFilterNames[f], rcFilterBtns[f], 8.2f, true,
                    fAct ? colF(0.04f, 0.03f, 0.08f, 1.0f) : colF(0.84f, 0.82f, 0.94f, 0.88f));
    }
    for (int i = 0; i < kNumEffects; ++i) {
        bool inFilt = matchesFilterPaint(i);
        bool vis = inFilt && (rcTabs[i].right > rcCarousel.left + 8.0f && rcTabs[i].left < rcCarousel.right - 8.0f);
        bool isAct = (i == activeEffect);
        bool isHovDot = rcCarouselDots[i].contains(mouseX, mouseY);
        float dr = isAct ? 3.2f : (isHovDot ? 2.8f : (vis ? 2.2f : (inFilt ? 1.75f : 1.35f)));
        g.setColour(colRGB(kEffectMeta[i].colorRGB, isAct ? 1.0f : (vis ? 0.74f : (inFilt ? 0.34f : 0.14f))));
        g.fillEllipse(rcCarouselDots[i].cx() - dr, rcCarouselDots[i].cy() - dr, dr * 2.0f, dr * 2.0f);
    }

    // 3. Waveform Stage
    uint32_t stageBorderCol = capNow ? 0xFF425A : brushRGB;
    g.setColour(colF(0.038f, 0.025f, 0.072f, 0.88f));
    g.fillRoundedRectangle(rcStage.j(), 14.0f);
    g.setColour(colRGB(stageBorderCol, capNow ? 0.88f : ((usedOnce || !regs.empty()) ? 0.34f : 0.62f)));
    g.drawRoundedRectangle(rcStage.j(), 14.0f, capNow ? 1.6f : 1.25f);

    {
        g.saveState();
        juce::Path clipStage; clipStage.addRoundedRectangle(rcStage.j(), 14.0f);
        g.reduceClipRegion(clipStage);

        drawEllipticalRadialGlow(g, rcStage.cx(), rcStage.cy() * 0.92f, rcStage.w() * 0.45f, 150.0f,
                                 capNow ? colRGB(0xFF364D, 0.14f) : colF(0.18f, 0.11f, 0.34f, 0.22f), colF(0, 0, 0, 0));

        // Adaptive Bar Grid & Ruler
        double secPerBar = (60.0 / engine->getBpm()) * 4.0;
        int startBar = engine->getCaptureStartBar();
        if (secPerBar > 0.05) {
            int snapM = engine->getSnapMode();
            if (snapM > 0) {
                double stepSec = (60.0 / engine->getBpm()) / snapDivisorForMode(snapM);
                if (stepSec > 0.01 && (viewDurSec / stepSec) <= 140.0) {
                    int g0 = static_cast<int>(std::floor(viewStartSec / stepSec));
                    int g1 = static_cast<int>(std::ceil((viewStartSec + viewDurSec) / stepSec));
                    g.setColour(colF(0.55f, 0.45f, 0.92f, 0.10f));
                    for (int gi = g0; gi <= g1; ++gi) {
                        float gx = secToX(gi * stepSec);
                        if (gx >= rcStage.left + 12.0f && gx <= rcStage.right - 12.0f)
                            g.drawLine(gx, rcStage.top + 28.0f, gx, rcStage.bottom - 34.0f, 0.8f);
                    }
                }
            }
            int firstB = static_cast<int>(std::floor(viewStartSec / secPerBar));
            int lastB  = static_cast<int>(std::ceil((viewStartSec + viewDurSec) / secPerBar));
            double pxPerBar = rcStage.w() * (secPerBar / std::max(0.01, viewDurSec));
            int gridStep  = (pxPerBar < 9.0) ? 4 : ((pxPerBar < 18.0) ? 2 : 1);
            int labelStep = (pxPerBar < 8.0) ? 16 : ((pxPerBar < 15.0) ? 8 : ((pxPerBar < 26.0) ? 4 : ((pxPerBar < 44.0) ? 2 : 1)));
            float rulerMaxX = rcMeterBox.left - 14.0f;
            for (int b = firstB; b <= lastB; ++b) {
                float bx = secToX(b * secPerBar);
                if (bx >= rcStage.left + 12.0f && bx <= rcStage.right - 12.0f) {
                    bool isMajor = (b % labelStep) == 0;
                    if (isMajor) {
                        g.setColour(colF(0.55f, 0.48f, 0.78f, 0.22f));
                        g.drawLine(bx, rcStage.top + 28.0f, bx, rcStage.bottom - 34.0f, 1.0f);
                    } else if ((b % gridStep) == 0) {
                        g.setColour(colF(0.45f, 0.40f, 0.65f, 0.11f));
                        g.drawLine(bx, rcStage.top + 28.0f, bx, rcStage.bottom - 34.0f, 0.85f);
                    }
                    if (isMajor && bx + 12.0f < rulerMaxX) {
                        drawTextFit(g, juce::String(startBar + b), { bx - 16.0f, rcStage.top + 15.0f, bx + 16.0f, rcStage.top + 27.5f },
                                    9.8f, true, colF(0.58f, 0.56f, 0.74f, 0.92f));
                    }
                }
            }
        }

        // Pump Beat Pulse Grid
        int pModeNow = engine->getPumpMode();
        float pDepthNow = engine->getPumpDepth();
        double phSecNow = static_cast<double>(engine->getPlayhead()) / std::max(1.0, engine->getSampleRate());
        if (pModeNow > 0 && pDepthNow > 0.01f && engine->getCapturedFrames() > 0 && secPerBar > 0.05) {
            double beatDiv = (pModeNow == 1) ? 1.0 : ((pModeNow == 2) ? 2.0 : 4.0);
            double beatSec = (60.0 / engine->getBpm()) / beatDiv;
            if (beatSec > 0.02 && (viewDurSec / beatSec) <= 96.0) {
                int b0 = static_cast<int>(std::floor(viewStartSec / beatSec));
                int b1 = static_cast<int>(std::ceil((viewStartSec + viewDurSec) / beatSec));
                double phBeat = playingNow ? (phSecNow / beatSec) : (timeSec * (engine->getBpm() / 60.0) * beatDiv * 0.5);
                float phaseGlow = 0.5f + 0.5f * std::cos(static_cast<float>(phBeat - std::floor(phBeat)) * 6.28318f);
                float beatAlpha = std::clamp(pDepthNow * (playingNow ? (0.045f + 0.065f * phaseGlow) : 0.048f), 0.012f, 0.14f);
                for (int bi = b0; bi <= b1; ++bi) {
                    float pxB = secToX(bi * beatSec);
                    float bw = std::clamp(static_cast<float>(rcStage.w() * (beatSec * 0.22 / std::max(0.01, viewDurSec))), 3.0f, 11.0f);
                    if (pxB + bw >= rcStage.left + 12.0f && pxB <= rcStage.right - 12.0f) {
                        g.setColour(colRGB(0xC77DFF, beatAlpha));
                        g.fillRect(std::max(rcStage.left + 12.0f, pxB - 1.0f), rcStage.top + 28.0f,
                                   bw, rcStage.bottom - rcStage.top - 62.0f);
                    }
                }
            }
        }

        // Loop Phrase Background Tint
        {
            double audS0 = 0.0, audS1 = 0.0;
            bool audLoop = false;
            if (engine->getAuditionSpanSec(audS0, audS1, audLoop) && audLoop) {
                float lx0 = std::clamp(secToX(audS0), rcStage.left + 8.0f, rcStage.right - 8.0f);
                float lx1 = std::clamp(secToX(audS1), rcStage.left + 8.0f, rcStage.right - 8.0f);
                if (lx1 > lx0 + 4.0f) {
                    g.setColour(colRGB(0x00F5FF, 0.055f));
                    g.fillRect(lx0, rcStage.top + 28.0f, lx1 - lx0, rcStage.bottom - rcStage.top - 62.0f);
                }
            }
        }

        // Word Detection Guides on Stage Hover
        if (engine->getCapturedFrames() > 0 && !cachedWordBounds.empty() &&
            rcStage.contains(mouseX, mouseY) && openPopup == PopupKind::None && !showHelpModal && !showSettingsModal) {
            double hovSec = xToSec(mouseX);
            for (const auto& wb : cachedWordBounds) {
                float wx0 = std::clamp(secToX(wb.first),  rcStage.left + 10.0f, rcStage.right - 10.0f);
                float wx1 = std::clamp(secToX(wb.second), rcStage.left + 10.0f, rcStage.right - 10.0f);
                if (wx1 - wx0 < 3.0f) continue;
                bool isHotWord = (hovSec >= wb.first && hovSec <= wb.second && dragMode == DragMode::None);
                if (isHotWord) {
                    g.setColour(colRGB(brushRGB, 0.085f));
                    g.fillRect(wx0, rcStage.top + 28.0f, wx1 - wx0, rcStage.bottom - rcStage.top - 62.0f);
                }
                g.setColour(isHotWord ? colRGB(brushRGB, 0.45f) : colF(0.62f, 0.56f, 0.88f, 0.16f));
                g.drawLine(wx0, rcStage.top + 28.0f, wx0, rcStage.bottom - 36.0f, isHotWord ? 1.2f : 0.75f);
                g.drawLine(wx1, rcStage.top + 28.0f, wx1, rcStage.bottom - 36.0f, isHotWord ? 1.2f : 0.75f);
            }
        }

        float midY = rcStage.top + rcStage.h() * 0.43f;
        float maxAmp = (rcStage.h() - 68.0f) * 0.48f;
        float rmsLive = 0.5f * (engine->getLiveRmsL() + engine->getLiveRmsR());
        float animDepth = (engine->isPlaying() || capNow) ? std::clamp(0.145f + rmsLive * 0.22f, 0.14f, 0.28f) : 0.088f;
        float phFracNow = (viewDurSec > 0.01) ? static_cast<float>((phSecNow - viewStartSec) / viewDurSec) : -1.0f;

        // Live Stereo Meter + Phase Correlation + Limiter GR / Sidechain + CLIP
        {
            float mX = rcMeterBox.left, mY = rcMeterBox.top + 2.0f, mW = 42.0f;
            float pkL = std::clamp(engine->getLivePeakL(), 0.0f, 1.0f);
            float pkR = std::clamp(engine->getLivePeakR(), 0.0f, 1.0f);
            float lNorm = std::clamp(engine->getLiveRmsL() * 2.8f, 0.0f, 1.0f);
            float rNorm = std::clamp(engine->getLiveRmsR() * 2.8f, 0.0f, 1.0f);
            float grNorm = std::clamp(engine->getLiveGrDb() / 8.0f, 0.0f, 1.0f);
            float scLvl = engine->getExtSidechainLevel();
            float corr = std::clamp(engine->getLivePhaseCorr(), -1.0f, 1.0f);
            bool clipped = engine->isClipped();

            g.setColour(colF(0.12f, 0.09f, 0.22f, 0.85f));
            g.fillRoundedRectangle(mX, mY, mW, 4.5f, 2.2f);
            g.fillRoundedRectangle(mX, mY + 6.5f, mW, 4.5f, 2.2f);
            if (lNorm > 0.01f) {
                g.setColour((pkL > 0.88f) ? colRGB(0xFFAB1F, 0.95f) : colRGB(brushRGB, 0.92f));
                g.fillRoundedRectangle(mX, mY, mW * lNorm, 4.5f, 2.2f);
            }
            if (rNorm > 0.01f) {
                g.setColour((pkR > 0.88f) ? colRGB(0xFFAB1F, 0.95f) : colRGB(0x12D0F5, 0.92f));
                g.fillRoundedRectangle(mX, mY + 6.5f, mW * rNorm, 4.5f, 2.2f);
            }
            g.setColour(colF(1.0f, 1.0f, 1.0f, 0.92f));
            if (pkL > 0.03f) g.drawLine(mX + mW * pkL, mY, mX + mW * pkL, mY + 4.5f, 1.5f);
            if (pkR > 0.03f) g.drawLine(mX + mW * pkR, mY + 6.5f, mX + mW * pkR, mY + 11.0f, 1.5f);

            // Stereo Phase Correlation Bar (-1 Red .. 0 Amber .. +1 Mint)
            RectF rcPhi{ mX + mW + 5.0f, mY - 1.0f, mX + mW + 46.0f, mY + 12.0f };
            g.setColour(colF(0.11f, 0.08f, 0.20f, 0.86f));
            g.fillRoundedRectangle(rcPhi.j(), 4.0f);
            float midPhi = rcPhi.cx();
            g.setColour(colF(0.45f, 0.42f, 0.62f, 0.45f));
            g.drawLine(midPhi, rcPhi.top + 2.0f, midPhi, rcPhi.bottom - 2.0f, 1.0f);
            float needleX = rcPhi.left + 3.0f + (corr * 0.5f + 0.5f) * (rcPhi.w() - 6.0f);
            uint32_t phiCol = (corr < 0.0f) ? 0xFF4757u : ((corr < 0.35f) ? 0xFFAB1Fu : 0x36F9D8u);
            g.setColour(colRGB(phiCol, 0.55f));
            g.fillRoundedRectangle(std::min(midPhi, needleX), rcPhi.top + 2.5f, std::max(2.0f, std::abs(needleX - midPhi)), rcPhi.h() - 5.0f, 2.0f);
            g.setColour(colRGB(phiCol, 1.0f));
            g.fillRoundedRectangle(needleX - 1.25f, rcPhi.top + 1.5f, 2.5f, rcPhi.h() - 3.0f, 1.0f);

            // Limiter GR / External Sidechain Active Badge
            RectF rcGr{ rcPhi.right + 4.0f, mY - 1.0f, rcPhi.right + 32.0f, mY + 12.0f };
            bool limOn = engine->isLimiterEnabled();
            bool scAct = (scLvl > 0.008f);
            g.setColour(scAct ? colRGB(0x00FF9F, 0.25f) : colF(0.11f, 0.08f, 0.20f, 0.86f));
            g.fillRoundedRectangle(rcGr.j(), 4.0f);
            if (grNorm > 0.02f && !scAct) {
                g.setColour(colRGB(0xFFAB1F, 0.85f));
                g.fillRoundedRectangle(rcGr.left + 1.0f, rcGr.top + 1.0f, (rcGr.w() - 2.0f) * grNorm, rcGr.h() - 2.0f, 3.0f);
            } else if (scAct) {
                float scNorm = std::clamp(scLvl * 2.5f, 0.0f, 1.0f);
                g.setColour(colRGB(0x36F9D8, 0.80f));
                g.fillRoundedRectangle(rcGr.left + 1.0f, rcGr.top + 1.0f, (rcGr.w() - 2.0f) * scNorm, rcGr.h() - 2.0f, 3.0f);
            }
            drawTextFit(g, scAct ? "SC" : (limOn ? "GR" : "LIM-"), rcGr, 8.2f, true,
                        (scAct || grNorm > 0.05f) ? colF(0.05f, 0.03f, 0.08f, 1.0f) : colF(0.65f, 0.62f, 0.78f, limOn ? 0.85f : 0.42f));

            RectF rcClip{ rcGr.right + 4.0f, mY - 1.0f, rcMeterBox.right, mY + 12.0f };
            g.setColour(clipped ? colRGB(0xFF3648, 0.95f) : colF(0.11f, 0.08f, 0.20f, 0.86f));
            g.fillRoundedRectangle(rcClip.j(), 4.0f);
            g.setColour(clipped ? colRGB(0xFF8090, 0.95f) : colF(0.32f, 0.28f, 0.48f, 0.42f));
            g.drawRoundedRectangle(rcClip.j(), 4.0f, 0.9f);
            drawTextFit(g, "CLIP", rcClip, 9.2f, true, clipped ? colF(1, 1, 1, 1) : colF(0.55f, 0.52f, 0.68f, 0.68f));
        }

        std::vector<float> peaksL, peaksR;
        engine->getStereoWaveformPeaks(viewStartSec, viewStartSec + viewDurSec, 340, peaksL, peaksR);
        juce::Path wavePg;
        if (engine->getCapturedFrames() > 0) {
            wavePg = buildStereoWavePath(peaksL, peaksR, midY, maxAmp, 1.25f, timeSec, animDepth, phFracNow, playingNow || capNow, true);
        }

        if (!wavePg.isEmpty()) {
            g.setColour(colF(0.75f, 0.68f, 1.0f, 0.14f));
            g.strokePath(wavePg, juce::PathStrokeType(5.0f));
            fillWaveGradient(g, wavePg, midY, maxAmp, colRGB(0x6D53AE, 0.82f), colRGB(0xAC92E8, 0.93f), colRGB(0xFAF8FF, 0.99f));

            auto innerPg = buildStereoWavePath(peaksL, peaksR, midY, maxAmp * 0.42f, 0.4f, timeSec * 1.18f + 0.5f, animDepth * 0.85f, phFracNow, playingNow || capNow, true);
            if (!innerPg.isEmpty()) {
                fillWaveGradient(g, innerPg, midY, maxAmp * 0.42f, colRGB(0xCFC0F7, 0.18f), colRGB(0xEFEAFF, 0.56f), colF(1.0f, 1.0f, 1.0f, 0.94f));
            }
            g.setColour(colF(0.84f, 0.78f, 1.0f, 0.28f));
            g.strokePath(wavePg, juce::PathStrokeType(1.0f));
            g.setColour(colF(1.0f, 1.0f, 1.0f, 0.42f));
            g.drawLine(rcStage.left + 12.0f, midY, rcStage.right - 12.0f, midY, 0.8f);
            drawTextFit(g, "L", { rcStage.left + 6.0f, midY - 19.0f, rcStage.left + 17.0f, midY - 4.0f }, 8.5f, true, colF(0.78f, 0.72f, 0.96f, 0.36f));
            drawTextFit(g, "R", { rcStage.left + 6.0f, midY + 4.0f,  rcStage.left + 17.0f, midY + 19.0f }, 8.5f, true, colF(0.78f, 0.72f, 0.96f, 0.36f));
        } else {
            g.setColour(colF(0.56f, 0.48f, 0.82f, 0.30f));
            g.drawLine(rcStage.left + 14.0f, midY, rcStage.right - 14.0f, midY, 1.0f);
            juce::Path idlePg;
            idlePg.startNewSubPath(rcStage.left + 14.0f, midY);
            for (int k = 0; k <= 120; ++k) {
                float u = static_cast<float>(k) / 120.0f;
                float env = std::sin(u * 3.14159f);
                float dy = (8.0f * std::sin(u * 22.0f - timeSec * 2.2f) + 4.0f * std::cos(u * 37.0f + timeSec * 3.1f)) * env * env;
                idlePg.lineTo(rcStage.left + 14.0f + u * (rcStage.w() - 28.0f), midY + dy);
            }
            g.setColour(colRGB(brushRGB, 0.28f));
            g.strokePath(idlePg, juce::PathStrokeType(1.6f));
        }

        if (!wavePg.isEmpty() && !regs.empty()) {
            for (int e = 0; e < kNumEffects; ++e) {
                std::vector<float> wPeaksL, wPeaksR;
                engine->getStereoWetLanePeaks(e, viewStartSec, viewStartSec + viewDurSec, 340, wPeaksL, wPeaksR);
                bool anyWet = false;
                for (float& v : wPeaksL) { v = std::min(0.85f, v); if (v > 0.01f) anyWet = true; }
                for (float& v : wPeaksR) { v = std::min(0.85f, v); if (v > 0.01f) anyWet = true; }
                if (!anyWet) continue;
                auto wetPg = buildStereoWavePath(wPeaksL, wPeaksR, midY, maxAmp * 0.72f, 0.0f, timeSec + e * 0.8f, 0.055f);
                if (!wetPg.isEmpty()) {
                    fillWaveGradient(g, wetPg, midY, maxAmp * 0.72f,
                                     colRGB(kEffectMeta[e].colorRGB, 0.14f),
                                     colRGB(kEffectMeta[e].colorRGB, 0.25f),
                                     colRGB(kEffectMeta[e].colorRGB, 0.34f));
                }
            }

            std::vector<double> cuts;
            for (const auto& rg : regs) { cuts.push_back(rg.startSec); cuts.push_back(rg.endSec); }
            std::sort(cuts.begin(), cuts.end());
            cuts.erase(std::unique(cuts.begin(), cuts.end(), [](double a, double b) { return std::abs(a - b) < 1e-4; }), cuts.end());

            for (size_t idx = 0; idx + 1 < cuts.size(); ++idx) {
                double t0 = cuts[idx], t1 = cuts[idx + 1], tm = 0.5 * (t0 + t1);
                std::vector<uint32_t> cols;
                for (const auto& rg : regs) if (!rg.muted && rg.startSec <= tm && tm <= rg.endSec) cols.push_back(kEffectMeta[rg.effectId].colorRGB);
                if (cols.empty()) continue;
                float x0 = std::clamp(secToX(t0), rcStage.left + 8.0f, rcStage.right - 8.0f);
                float x1 = std::clamp(secToX(t1), rcStage.left + 8.0f, rcStage.right - 8.0f);
                if (x1 > x0 + 1.0f) {
                    fillFeatheredRegion(g, wavePg, x0, x1, midY - maxAmp - 3.0f, midY + maxAmp + 3.0f, cols, midY, maxAmp, timeSec, 0.94f);
                }
            }
            for (const auto& rg : regs) {
                if (rg.muted) continue;
                float x0 = std::clamp(secToX(rg.startSec), rcStage.left + 8.0f, rcStage.right - 8.0f);
                float x1 = std::clamp(secToX(rg.endSec),   rcStage.left + 8.0f, rcStage.right - 8.0f);
                drawPaintedMotionFX(g, rg, x0, x1, midY, maxAmp, timeSec);
            }

            // Per-Region / On-Wave Clipping Warning Strip (>= 0.985 peak / -0.13 dBFS)
            std::vector<float> clipPeaks;
            engine->getClipPeaks(viewStartSec, viewStartSec + viewDurSec, 340,
                                 engine->getMasterWetMix(), engine->getMasterDryGain(),
                                 engine->getMasterOutTrimLin(), clipPeaks);
            float colW = (rcStage.w() - 16.0f) / static_cast<float>(std::max<size_t>(1, clipPeaks.size()));
            for (size_t b = 0; b < clipPeaks.size(); ++b) {
                if (clipPeaks[b] < 0.985f) continue;
                float cx0 = rcStage.left + 8.0f + static_cast<float>(b) * colW;
                float cw  = std::max(2.0f, colW + 0.5f);
                g.setColour(colRGB(0xFF3648, 0.24f));
                g.fillRect(cx0, rcStage.top + 28.0f, cw, rcStage.h() - 68.0f);
                g.setColour(colRGB(0xFF3648, 0.94f));
                g.fillRoundedRectangle(cx0, rcStage.top + 27.0f, cw, 3.2f, 1.2f);
            }
        }

        if (!wavePg.isEmpty() && dragMode == DragMode::PaintNew && activeEffect >= 0) {
            double p0 = std::min(dragAnchorSec, dragCurSec), p1 = std::max(dragAnchorSec, dragCurSec);
            float x0 = std::clamp(secToX(p0), rcStage.left + 8.0f, rcStage.right - 8.0f);
            float x1 = std::clamp(secToX(p1), rcStage.left + 8.0f, rcStage.right - 8.0f);
            uint32_t c = kEffectMeta[activeEffect].colorRGB;
            if (x1 > x0 + 2.0f) {
                g.setColour(colRGB(c, 0.14f));
                g.fillRoundedRectangle(x0, midY - maxAmp - 4.0f, x1 - x0, maxAmp * 2.0f + 8.0f, 5.0f);
                g.setColour(colRGB(c, 0.45f));
                g.drawRoundedRectangle(x0, midY - maxAmp - 4.0f, x1 - x0, maxAmp * 2.0f + 8.0f, 5.0f, 1.0f);
                fillFeatheredRegion(g, wavePg, x0, x1, midY - maxAmp - 2.0f, midY + maxAmp + 2.0f, { c }, midY, maxAmp, timeSec, 0.96f);
            }
            float cx = secToX(dragCurSec);
            g.setColour(colRGB(c, 0.22f)); g.drawLine(cx, rcStage.top + 18.0f, cx, rcStage.bottom - 38.0f, 10.0f);
            g.setColour(colRGB(c, 0.85f)); g.drawLine(cx, rcStage.top + 18.0f, cx, rcStage.bottom - 38.0f, 2.0f);
        }

        if (hitFlash > 0.01f) {
            g.setColour(colRGB(hitFlashCol, hitFlash * 0.24f));
            g.drawLine(hitFlashX, rcStage.top + 16.0f, hitFlashX, rcStage.bottom - 24.0f, 16.0f * hitFlash);
            g.setColour(colRGB(hitFlashCol, hitFlash * 0.72f));
            g.drawLine(hitFlashX, rcStage.top + 16.0f, hitFlashX, rcStage.bottom - 24.0f, 4.0f * hitFlash);
        }

        // Playhead
        if (engine->getCapturedFrames() > 0 || capNow) {
            double phSec = static_cast<double>(engine->getPlayhead()) / engine->getSampleRate();
            float px = secToX(phSec);
            if (px >= rcStage.left + 8.0f && px <= rcStage.right - 8.0f) {
                juce::Colour phCol = capNow ? colRGB(0xFF425A, 0.96f) : colF(1.0f, 1.0f, 1.0f, 0.95f);
                g.setColour(capNow ? colRGB(0xFF425A, 0.28f) : colF(1.0f, 1.0f, 1.0f, 0.16f));
                g.drawLine(px, rcStage.top + 21.0f, px, rcStage.bottom - 24.0f, 8.0f);
                g.setColour(phCol);
                g.drawLine(px, rcStage.top + 21.0f, px, rcStage.bottom - 24.0f, 1.8f);
                juce::Path capPg;
                capPg.startNewSubPath(px - 4.5f, rcStage.top + 15.0f);
                capPg.lineTo(px + 4.5f, rcStage.top + 15.0f);
                capPg.lineTo(px + 4.5f, rcStage.top + 19.5f);
                capPg.lineTo(px,        rcStage.top + 24.0f);
                capPg.lineTo(px - 4.5f, rcStage.top + 19.5f);
                capPg.closeSubPath();
                g.fillPath(capPg);
            }
        }

        // Region Horizontal Pills & Smart Serial FX Chain Links
        pillHits.clear();
        std::vector<int> chainSrcIdx(regs.size(), -1);
        const bool chainOn = engine->isChainOverlapFx();
        if (chainOn) {
            for (size_t ri = 0; ri < regs.size(); ++ri) {
                chainSrcIdx[ri] = findUpstreamChainSourceIdx(regs, static_cast<int>(ri));
            }
        }
        float laneRight[4] = { -1e6f, -1e6f, -1e6f, -1e6f };
        for (size_t ri = 0; ri < regs.size(); ++ri) {
            const auto& rg = regs[ri];
            float x0 = std::clamp(secToX(rg.startSec), rcStage.left + 10.0f, rcStage.right - 10.0f);
            float x1 = std::clamp(secToX(rg.endSec),   rcStage.left + 10.0f, rcStage.right - 10.0f);
            if (x1 <= x0 + 2.0f) continue;

            uint32_t c = kEffectMeta[rg.effectId].colorRGB;
            bool isSel = (rg.id == selRegId);
            bool activeNow = (playingNow || capNow) && !rg.muted && phSecNow >= rg.startSec && phSecNow <= rg.endSec;
            bool isMulti = (std::find(multiSelectedIds.begin(), multiSelectedIds.end(), rg.id) != multiSelectedIds.end());
            bool isChained = (chainSrcIdx[ri] >= 0);
            bool compactIconOnly = (!isSel && (x1 - x0) < 58.0f);
            float selMinW = 108.0f + (isChained || rg.parallelBypassChain ? 16.0f : 0.0f) + (rg.locked ? 18.0f : 0.0f) + (rg.muted ? 20.0f : 0.0f) + (rg.killDry ? 24.0f : 0.0f);
            float spanW = isSel ? std::max(selMinW, x1 - x0) : (compactIconOnly ? std::max(28.0f, x1 - x0) : (x1 - x0));
            float pillX0 = std::clamp(x0 + (x1 - x0) * 0.5f - spanW * 0.5f, rcStage.left + 12.0f, rcStage.right - 12.0f - spanW);
            int lane = 0;
            for (; lane < 3; ++lane) if (pillX0 >= laneRight[lane] + 6.0f) break;
            laneRight[lane] = pillX0 + spanW;
            float pillY = rcStage.bottom - 58.0f - lane * 20.0f;
            RectF rcPill{ pillX0, pillY, pillX0 + spanW, pillY + 15.0f };

            if (activeNow) {
                float pGlow = 0.55f + 0.45f * std::sin(timeSec * 12.0f);
                g.setColour(colRGB(c, 0.22f * pGlow));
                g.fillRoundedRectangle(rcPill.left - 3.0f, rcPill.top - 2.5f, rcPill.w() + 6.0f, rcPill.h() + 5.0f, 10.0f);
                g.setColour(colRGB(c, 0.14f * pGlow));
                g.fillRoundedRectangle(x0, midY - maxAmp * 0.92f, std::max(4.0f, x1 - x0), maxAmp * 1.84f, 6.0f);
            }
            float pillOp = rg.muted ? 0.36f : 0.96f;
            drawAcrylicKey3D(g, rcPill, 7.5f, rg.muted ? 0x524A68 : c, !rg.muted, activeNow, false, pillOp);
            if (activeNow) {
                g.setColour(colF(1.0f, 1.0f, 1.0f, 0.92f));
                g.drawRoundedRectangle(rcPill.j(), 7.5f, 1.35f);
            } else if (isMulti && !isSel) {
                g.setColour(colRGB(0x36F9D8, 0.92f));
                g.drawRoundedRectangle(rcPill.j(), 7.5f, 1.35f);
            } else if (rg.locked) {
                g.setColour(colRGB(0xFFD15C, 0.92f));
                g.drawRoundedRectangle(rcPill.j(), 7.5f, 1.35f);
            }
            PillHit hit; hit.regionId = rg.id; hit.locked = rg.locked; hit.rcPill = rcPill;

            if (isSel) {
                float usableSpan = std::max(1.0f, x1 - x0);
                float durMs = std::max(10.0f, static_cast<float>((rg.endSec - rg.startSec) * 1000.0));
                float finPx  = std::clamp(usableSpan * (rg.fadeInMs  / durMs), 4.0f, usableSpan * 0.46f);
                float foutPx = std::clamp(usableSpan * (rg.fadeOutMs / durMs), 4.0f, usableSpan * 0.46f);
                g.setColour(colRGB(c, rg.muted ? 0.35f : 0.95f));
                g.drawLine(x0, rcStage.top + 28.0f, x0, pillY + 7.0f, 1.8f);
                g.drawLine(x1, rcStage.top + 28.0f, x1, pillY + 7.0f, 1.8f);
                {
                    float topY = rcStage.top + 31.0f;
                    float botY = rcStage.top + 56.0f;
                    juce::Path finCurve, foutCurve, finWedge, foutWedge;
                    finCurve.startNewSubPath(x0, botY);
                    finCurve.cubicTo(x0 + finPx * 0.45f, botY, x0 + finPx * 0.55f, topY, x0 + finPx, topY);
                    finWedge = finCurve;
                    finWedge.lineTo(x0, topY);
                    finWedge.closeSubPath();

                    foutCurve.startNewSubPath(x1 - foutPx, topY);
                    foutCurve.cubicTo(x1 - foutPx * 0.55f, topY, x1 - foutPx * 0.45f, botY, x1, botY);
                    foutWedge = foutCurve;
                    foutWedge.lineTo(x1, topY);
                    foutWedge.closeSubPath();

                    g.setColour(colRGB(c, rg.muted ? 0.08f : 0.18f));
                    g.fillPath(finWedge);
                    g.fillPath(foutWedge);
                    g.setColour(colRGB(c, rg.muted ? 0.24f : 0.68f));
                    g.strokePath(finCurve, juce::PathStrokeType(1.6f));
                    g.strokePath(foutCurve, juce::PathStrokeType(1.6f));
                }

                if (!rg.locked) {
                    hit.rcFadeInHandle  = { x0 + finPx - 5.0f,  rcStage.top + 26.0f, x0 + finPx + 5.0f,  rcStage.top + 36.0f };
                    hit.rcFadeOutHandle = { x1 - foutPx - 5.0f, rcStage.top + 26.0f, x1 - foutPx + 5.0f, rcStage.top + 36.0f };
                    for (const auto& fh : { hit.rcFadeInHandle, hit.rcFadeOutHandle }) {
                        g.setColour(colRGB(c, 0.96f)); g.fillRoundedRectangle(fh.j(), 4.5f);
                        g.setColour(colF(0.04f, 0.03f, 0.08f, 1.0f)); g.drawRoundedRectangle(fh.j(), 4.5f, 1.0f);
                    }

                    hit.rcLeftHandle  = { x0 - 9.0f, midY - 14.0f, x0 + 5.0f, midY + 14.0f };
                    hit.rcRightHandle = { x1 - 5.0f, midY - 14.0f, x1 + 9.0f, midY + 14.0f };
                    drawAcrylicKey3D(g, hit.rcLeftHandle,  4.5f, c, true, false, false, 0.96f);
                    drawAcrylicKey3D(g, hit.rcRightHandle, 4.5f, c, true, false, false, 0.96f);
                    drawTextFit(g, "<", hit.rcLeftHandle,  10.0f, true, colF(0.04f, 0.03f, 0.08f, 1.0f));
                    drawTextFit(g, ">", hit.rcRightHandle, 10.0f, true, colF(0.04f, 0.03f, 0.08f, 1.0f));

                    hit.rcCloseBtn = { rcPill.right - 16.0f, rcPill.top + 1.5f, rcPill.right - 2.0f, rcPill.bottom - 1.5f };
                    g.setColour(colF(0.04f, 0.03f, 0.08f, 0.85f));
                    g.fillRoundedRectangle(hit.rcCloseBtn.j(), 6.0f);
                    drawTextFit(g, "x", hit.rcCloseBtn, 9.5f, true, colF(1, 1, 1, 1));
                }

                juce::String labelStr = juce::String(rg.parallelBypassChain ? "|| " : (isChained ? "-> " : "")) + kEffectMeta[rg.effectId].name;
                if (rg.locked) labelStr = "[L] " + labelStr;
                if (rg.muted)  labelStr += " [M]";
                if (rg.killDry) labelStr += " [W]";
                drawTextFit(g, labelStr, { rcPill.left + 8.0f, rcPill.top, rcPill.right - (rg.locked ? 8.0f : 20.0f), rcPill.bottom },
                            10.0f, true, rg.muted ? colF(0.86f, 0.84f, 0.92f, 0.92f) : colF(0.04f, 0.03f, 0.08f, 1.0f),
                            juce::Justification::centredLeft);
            } else if (compactIconOnly) {
                drawEffectIcon(g, rg.effectId, rcPill.cx(), rcPill.cy(), 11.0f,
                               rg.muted ? colF(0.84f, 0.82f, 0.90f, 0.72f) : colF(0.04f, 0.03f, 0.08f, 1.0f));
                if (isChained) {
                    g.setColour(colF(1.0f, 1.0f, 1.0f, 0.95f));
                    g.fillEllipse(rcPill.right - 6.0f, rcPill.top + 2.0f, 4.0f, 4.0f);
                }
            } else {
                juce::String labelStr = juce::String(rg.parallelBypassChain ? "|| " : (isChained ? "-> " : "")) + kEffectMeta[rg.effectId].name;
                if (rg.locked) labelStr = "[L] " + labelStr;
                if (rg.muted)  labelStr += " [M]";
                if (rg.killDry) labelStr += " [W]";
                drawTextFit(g, labelStr, { rcPill.left + 8.0f, rcPill.top, rcPill.right - 8.0f, rcPill.bottom },
                            10.0f, true, rg.muted ? colF(0.86f, 0.84f, 0.92f, 0.86f) : colF(0.04f, 0.03f, 0.08f, 1.0f),
                            juce::Justification::centredLeft);
            }
            pillHits.push_back(hit);
        }

        if (chainOn) {
            for (size_t ri = 0; ri < regs.size(); ++ri) {
                int srcIdx = chainSrcIdx[ri];
                if (srcIdx < 0) continue;
                int dstId = regs[ri].id, srcId = regs[static_cast<size_t>(srcIdx)].id;
                const PillHit* pSrc = nullptr; const PillHit* pDst = nullptr;
                for (const auto& ph : pillHits) {
                    if (ph.regionId == srcId) pSrc = &ph;
                    if (ph.regionId == dstId) pDst = &ph;
                }
                if (pSrc && pDst) {
                    float ov0 = std::max(pSrc->rcPill.left + 4.0f, pDst->rcPill.left + 4.0f);
                    float ov1 = std::min(pSrc->rcPill.right - 4.0f, pDst->rcPill.right - 4.0f);
                    float lx = (ov1 > ov0) ? 0.5f * (ov0 + ov1) : pDst->rcPill.cx();
                    float linkSy = (pSrc->rcPill.cy() > pDst->rcPill.cy()) ? pSrc->rcPill.top : pSrc->rcPill.bottom;
                    float linkDy = (pSrc->rcPill.cy() > pDst->rcPill.cy()) ? pDst->rcPill.bottom : pDst->rcPill.top;
                    uint32_t sc = kEffectMeta[regs[static_cast<size_t>(srcIdx)].effectId].colorRGB;
                    uint32_t dc = kEffectMeta[regs[ri].effectId].colorRGB;
                    g.setColour(colRGB(dc, 0.72f));
                    g.drawLine(lx, linkSy, lx, linkDy, 1.8f);
                    g.setColour(colRGB(sc, 0.96f));
                    g.fillEllipse(lx - 2.4f, linkSy - 2.4f, 4.8f, 4.8f);
                    g.setColour(colF(1.0f, 1.0f, 1.0f, 0.96f));
                    g.fillEllipse(lx - 2.2f, linkDy - 2.2f, 4.4f, 4.4f);
                }
            }
        }

        updateAndDrawParticles(g, dtSec);

        if (capNow) {
            drawTextFit(g, "Up to 3 minutes", { rcStage.left, rcStage.bottom - 34.0f, rcStage.right, rcStage.bottom - 12.0f },
                        11.5f, false, colF(0.95f, 0.65f, 0.72f, 0.92f));
        } else if (multiSelectedIds.size() > 1) {
            drawTextFit(g, juce::String(static_cast<int>(multiSelectedIds.size())) + juce::String(juce::CharPointer_UTF8(" regions selected  \xe2\x80\xa2  Batch Knobs  \xe2\x80\xa2  M Mute  \xe2\x80\xa2  K Lock  \xe2\x80\xa2  Del")),
                        { rcStage.left, rcStage.bottom - 34.0f, rcStage.right, rcStage.bottom - 12.0f },
                        10.5f, true, colRGB(0x36F9D8, 0.94f));
        } else if (selRegId >= 0) {
            PaintRegion sr;
            bool isLocked = engine->getRegionById(selRegId, sr) && sr.locked;
            drawTextFit(g, isLocked ? juce::String(juce::CharPointer_UTF8("Locked region (K unlock)  \xe2\x80\xa2  Ctrl+C Copy  \xe2\x80\xa2  F Zoom"))
                                    : juce::String(juce::CharPointer_UTF8("Right-click menu  \xe2\x80\xa2  Ctrl+E Split  \xe2\x80\xa2  Ctrl+C/V  \xe2\x80\xa2  Alt+Drag clone")),
                        { rcStage.left, rcStage.bottom - 34.0f, rcStage.right, rcStage.bottom - 12.0f },
                        10.5f, true, isLocked ? colRGB(0xFFD15C, 0.92f) : colF(0.68f, 0.66f, 0.82f, 0.9f));
        } else if (regs.empty()) {
            bool hasAudio = (engine->getCapturedFrames() > 0);
            bool armedNow = engine->isListenArmed() && engine->isAutoCaptureOnPlay() && engine->isHostTransportSeen();
            juce::String msg = hasAudio
                ? juce::String("Pick a colour above & paint words — or use quick presets below")
                : (armedNow ? juce::String(juce::CharPointer_UTF8("Armed  \xe2\x80\xa2  Press Play in DAW to auto-listen  \xe2\x80\xa2  or drop audio/.vxpreset"))
                            : juce::String(juce::CharPointer_UTF8("Click Listen to arm  \xe2\x80\xa2  or drop an audio/.vxpreset file here")));
            drawTextFit(g, msg, { rcStage.left, rcStage.bottom - 34.0f, rcStage.right, rcStage.bottom - 12.0f },
                        10.5f, true, armedNow ? colRGB(0xFF9CD6, 0.92f) : colF(0.72f, 0.70f, 0.84f, 0.9f));
            if (hasAudio) {
                drawAcrylicKey3D(g, rcSurpriseBtn, 14.0f, 0xA066FF, false, hoverBtn == 20, pressedBtn == 20, 0.94f);
                drawTextFit(g, "Surprise me", shiftBtn(rcSurpriseBtn, 20), 10.6f, true, colF(0.96f, 0.94f, 1.0f, 1.0f));
                drawAcrylicKey3D(g, rcPaintAllBtn, 14.0f, brushRGB, false, hoverBtn == 30, pressedBtn == 30, 0.94f);
                drawTextFit(g, "Paint All", shiftBtn(rcPaintAllBtn, 30), 10.6f, true, colF(0.96f, 0.94f, 1.0f, 1.0f));
                drawAcrylicKey3D(g, rcPaintEndsBtn, 14.0f, 0x36F9D8, false, hoverBtn == 36, pressedBtn == 36, 0.94f);
                drawTextFit(g, "Phrase Ends", shiftBtn(rcPaintEndsBtn, 36), 10.6f, true, colF(0.96f, 0.94f, 1.0f, 1.0f));
            }
        }

        // Bar.Beat Timeline Snap Tooltip during Paint / Resize / Move drags
        if (engine->getCapturedFrames() > 0 &&
            (dragMode == DragMode::PaintNew || dragMode == DragMode::MoveRegion ||
             dragMode == DragMode::ResizeLeft || dragMode == DragMode::ResizeRight)) {
            double sec = std::clamp(xToSec(mouseX), 0.0, engine->getCaptureSeconds());
            double beats = sec * (engine->getBpm() / 60.0);
            int bar  = engine->getCaptureStartBar() + static_cast<int>(std::floor(beats / 4.0));
            int beat = 1 + (static_cast<int>(std::floor(beats)) % 4);
            char tipTxt[48];
            std::snprintf(tipTxt, sizeof(tipTxt), "B%d.%d | %.2fs", bar, beat, sec);
            float tx0 = std::clamp(mouseX - 42.0f, rcStage.left + 8.0f, rcStage.right - 92.0f);
            RectF rcTip{ tx0, rcStage.top + 29.0f, tx0 + 84.0f, rcStage.top + 45.0f };
            g.setColour(colF(0.06f, 0.04f, 0.13f, 0.94f)); g.fillRoundedRectangle(rcTip.j(), 5.0f);
            g.setColour(colRGB(brushRGB, 0.88f)); g.drawRoundedRectangle(rcTip.j(), 5.0f, 1.0f);
            drawTextFit(g, tipTxt, rcTip, 9.2f, true, colF(0.98f, 0.97f, 1.0f, 1.0f));
        }

        drawAcrylicKey3D(g, rcZoomOut, 13.0f, 0x8A6BFF, false, hoverBtn == 10, pressedBtn == 10, 0.94f);
        drawTextFit(g, "-", shiftBtn(rcZoomOut, 10), 14.0f, true, colF(0.95f, 0.95f, 1.0f, 1.0f));
        drawAcrylicKey3D(g, rcZoomIn, 13.0f, 0x8A6BFF, false, hoverBtn == 11, pressedBtn == 11, 0.94f);
        drawTextFit(g, "+", shiftBtn(rcZoomIn, 11), 14.0f, true, colF(0.95f, 0.95f, 1.0f, 1.0f));
        drawAcrylicKey3D(g, rcZoomFit, 13.0f, 0x8A6BFF, false, hoverBtn == 12, pressedBtn == 12, 0.94f);
        {
            RectF rZf = shiftBtn(rcZoomFit, 12);
            float cx = rZf.cx(), cy = rZf.cy(), r = 4.4f;
            g.setColour(colF(0.92f, 0.92f, 0.98f, 1.0f));
            g.drawLine(cx - r, cy - r, cx - r + 2.8f, cy - r, 1.3f); g.drawLine(cx - r, cy - r, cx - r, cy - r + 2.8f, 1.3f);
            g.drawLine(cx + r, cy - r, cx + r - 2.8f, cy - r, 1.3f); g.drawLine(cx + r, cy - r, cx + r, cy - r + 2.8f, 1.3f);
            g.drawLine(cx - r, cy + r, cx - r + 2.8f, cy + r, 1.3f); g.drawLine(cx - r, cy + r, cx - r, cy + r - 2.8f, 1.3f);
            g.drawLine(cx + r, cy + r, cx + r - 2.8f, cy + r, 1.3f); g.drawLine(cx + r, cy + r, cx + r, cy + r - 2.8f, 1.3f);
        }

        {
            double audS0 = 0.0, audS1 = 0.0;
            bool audLoop = false;
            if (engine->getAuditionSpanSec(audS0, audS1, audLoop) && audLoop) {
                float lx0 = std::clamp(secToX(audS0), rcStage.left + 8.0f, rcStage.right - 8.0f);
                float lx1 = std::clamp(secToX(audS1), rcStage.left + 8.0f, rcStage.right - 8.0f);
                if (lx1 > lx0 + 4.0f) {
                    g.setColour(colRGB(0x091F2C, 0.94f));
                    g.fillRoundedRectangle(lx0, rcStage.top + 15.0f, lx1 - lx0, 14.0f, 4.5f);
                    g.setColour(colRGB(0x00F5FF, 0.18f));
                    g.fillRoundedRectangle(lx0, rcStage.top + 15.0f, lx1 - lx0, 14.0f, 4.5f);
                    g.setColour(colRGB(0x00F5FF, 0.94f));
                    g.drawRoundedRectangle(lx0, rcStage.top + 15.0f, lx1 - lx0, 14.0f, 4.5f, 1.15f);
                    if (lx1 - lx0 >= 44.0f) {
                        drawTextFit(g, "LOOP  x", { lx0 + 3.0f, rcStage.top + 15.0f, lx1 - 3.0f, rcStage.top + 29.0f },
                                    8.8f, true, colRGB(0x00F5FF, 1.0f));
                    }
                }
            }
        }

        double capDurNav = engine->getCaptureSeconds();
        if (engine->getCapturedFrames() > 0 && capDurNav > 0.1) {
            rcTimelineScroll = { rcStage.left + 14.0f, rcStage.top + 4.5f, rcMeterBox.left - 14.0f, rcStage.top + 13.0f };
            g.setColour(colF(0.11f, 0.08f, 0.21f, 0.85f));
            g.fillRoundedRectangle(rcTimelineScroll.j(), 4.0f);
            g.setColour(colF(0.32f, 0.27f, 0.50f, 0.55f));
            g.drawRoundedRectangle(rcTimelineScroll.j(), 4.0f, 0.8f);

            {
                g.saveState();
                juce::Path clipMini; clipMini.addRoundedRectangle(rcTimelineScroll.j(), 4.0f);
                g.reduceClipRegion(clipMini);
                float mw = rcTimelineScroll.w();
                for (const auto& rg : regs) {
                    float f0 = static_cast<float>(std::clamp(rg.startSec / capDurNav, 0.0, 1.0));
                    float f1 = static_cast<float>(std::clamp(rg.endSec   / capDurNav, 0.0, 1.0));
                    float mx0 = rcTimelineScroll.left + f0 * mw;
                    float mx1 = std::max(mx0 + 3.0f, rcTimelineScroll.left + f1 * mw);
                    mx1 = std::min(mx1, rcTimelineScroll.right);
                    g.setColour(colRGB(kEffectMeta[rg.effectId].colorRGB, rg.muted ? 0.30f : 0.92f));
                    g.fillRoundedRectangle(mx0, rcTimelineScroll.top + 1.2f, std::max(2.0f, mx1 - mx0), rcTimelineScroll.h() - 2.4f, 2.2f);
                }
                double phMini = static_cast<double>(engine->getPlayhead()) / engine->getSampleRate();
                float mphX = rcTimelineScroll.left + static_cast<float>(std::clamp(phMini / capDurNav, 0.0, 1.0)) * mw;
                g.setColour(colF(1.0f, 1.0f, 1.0f, 0.82f));
                g.fillRect(mphX - 0.8f, rcTimelineScroll.top, 1.6f, rcTimelineScroll.h());
                g.restoreState();
            }

            if (viewDurSec < capDurNav - 0.05) {
                double sFrac = std::clamp(viewStartSec / capDurNav, 0.0, 1.0);
                double eFrac = std::clamp((viewStartSec + viewDurSec) / capDurNav, 0.0, 1.0);
                float tx0 = rcTimelineScroll.left + static_cast<float>(sFrac) * rcTimelineScroll.w();
                float tx1 = std::max(tx0 + 18.0f, rcTimelineScroll.left + static_cast<float>(eFrac) * rcTimelineScroll.w());
                tx1 = std::min(tx1, rcTimelineScroll.right);
                if (tx1 - tx0 < 18.0f) tx0 = std::max(rcTimelineScroll.left, tx1 - 18.0f);
                bool hotScroll = (dragMode == DragMode::ScrollbarDrag) || rcTimelineScroll.contains(mouseX, mouseY);
                g.setColour(colF(0.95f, 0.92f, 1.0f, hotScroll ? 0.24f : 0.14f));
                g.fillRoundedRectangle(tx0, rcTimelineScroll.top - 0.5f, tx1 - tx0, rcTimelineScroll.h() + 1.0f, 4.0f);
                g.setColour(colRGB(0xE8D8FF, hotScroll ? 0.96f : 0.72f));
                g.drawRoundedRectangle(tx0, rcTimelineScroll.top - 0.5f, tx1 - tx0, rcTimelineScroll.h() + 1.0f, 4.0f, 1.25f);
            }
        } else {
            rcTimelineScroll = {};
        }

        if (isBrushStageCursor(mouseX, mouseY)) {
            uint32_t bc = kEffectMeta[activeEffect].colorRGB;
            if (engine->getCapturedFrames() > 0 && dragMode == DragMode::None) {
                g.setColour(colRGB(bc, 0.16f)); g.drawLine(mouseX, rcStage.top + 27.0f, mouseX, rcStage.bottom - 38.0f, 10.0f);
                g.setColour(colRGB(bc, 0.72f)); g.drawLine(mouseX, rcStage.top + 27.0f, mouseX, rcStage.bottom - 38.0f, 1.5f);
            }
            drawPaintbrush(g, mouseX, mouseY, bc);
        }
        g.restoreState();
    }

    // 4. Bottom Inspector
    g.setColour(colF(0.072f, 0.052f, 0.125f, 1.0f));
    g.fillRoundedRectangle(rcInspector.j(), 14.0f);
    g.setColour((effInspector >= 0) ? colRGB(brushRGB, 0.70f) : colF(0.25f, 0.21f, 0.38f, 0.8f));
    g.drawRoundedRectangle(rcInspector.j(), 14.0f, 1.4f);

    if (effInspector < 0) {
        inspSlots.clear();
        drawTextFit(g, "Click a highlight to change it", rcInspector, 11.5f, false, colF(0.68f, 0.66f, 0.80f, 0.9f));
    } else {
        g.saveState();
        juce::Path clipInsp; clipInsp.addRoundedRectangle(rcInspector.j(), 14.0f);
        g.reduceClipRegion(clipInsp);
        drawEllipticalRadialGlow(g, rcInspector.left + 84.0f, rcInspector.top + 30.0f, 240.0f, 110.0f,
                                 colRGB(brushRGB, 0.16f), colRGB(brushRGB, 0.0f));
        g.restoreState();

        drawEffectIcon(g, effInspector, rcInspector.left + 36.0f, rcInspector.top + 30.0f, 22.0f, colRGB(brushRGB));
        drawAcrylicKey3D(g, rcMoreBtn, 11.0f, brushRGB, false, hoverBtn == 15, pressedBtn == 15, 0.94f);
        drawTextFit(g, "More v", shiftBtn(rcMoreBtn, 15), 10.0f, true, colF(0.95f, 0.94f, 1.0f, 1.0f));

        PaintRegion selPr;
        bool hasSel = (selRegId >= 0 && engine->getRegionById(selRegId, selPr));
        bool isMuted = hasSel && selPr.muted;
        bool isLocked = hasSel && selPr.locked;
        bool isWetOnly = hasSel && selPr.killDry;

        drawAcrylicKey3D(g, rcMuteBtn, 10.0f, isMuted ? 0xFF5A36 : 0x524672, isMuted, hoverBtn == 25, pressedBtn == 25, hasSel ? 0.94f : 0.45f);
        drawTextFit(g, "MUTE", shiftBtn(rcMuteBtn, 25), 8.8f, true,
                    isMuted ? colF(0.05f, 0.03f, 0.08f, 1.0f) : colF(0.94f, 0.92f, 1.0f, hasSel ? 0.92f : 0.42f));

        drawAcrylicKey3D(g, rcLockBtn, 10.0f, isLocked ? 0xFFD15C : 0x524672, isLocked, hoverBtn == 26, pressedBtn == 26, hasSel ? 0.94f : 0.45f);
        drawTextFit(g, isLocked ? "LOCK" : "Lock", shiftBtn(rcLockBtn, 26), 8.8f, true,
                    isLocked ? colF(0.05f, 0.03f, 0.08f, 1.0f) : colF(0.94f, 0.92f, 1.0f, hasSel ? 0.92f : 0.42f));

        drawAcrylicKey3D(g, rcWetBtn, 10.0f, isWetOnly ? 0x36F9D8 : 0x524672, isWetOnly, hoverBtn == 33, pressedBtn == 33, hasSel ? 0.94f : 0.45f);
        drawTextFit(g, "WET", shiftBtn(rcWetBtn, 33), 8.8f, true,
                    isWetOnly ? colF(0.05f, 0.03f, 0.08f, 1.0f) : colF(0.94f, 0.92f, 1.0f, hasSel ? 0.92f : 0.42f));

        drawTextFit(g, kEffectMeta[effInspector].name, { rcInspector.left + 22.0f, rcInspector.top + 52.0f, rcInspector.left + 200.0f, rcInspector.top + 76.0f },
                    16.0f, true, colF(0.98f, 0.97f, 1.0f, 1.0f), juce::Justification::centredLeft);
        drawTextFit(g, kEffectMeta[effInspector].desc, { rcInspector.left + 22.0f, rcInspector.top + 76.0f, rcInspector.left + 210.0f, rcInspector.top + 96.0f },
                    10.5f, true, colF(0.62f, 0.60f, 0.76f, 1.0f), juce::Justification::centredLeft);

        EffectParams ep = engine->getActiveParams(selRegId, effInspector);
        buildInspectorSlots(effInspector, ep);
        if (effInspector == kTapeStop) {
            drawTapeStopCurveEditor(g, ep, brushRGB);
        }
        for (const auto& s : inspSlots) {
            if (s.isDropdown) {
                drawDropdownPill(g, s, brushRGB);
            } else {
                drawKnob(g, s, brushRGB);
                bool showVal = (dragMode == DragMode::Knob && activeKnobSlot == s.slotId) ||
                               (dragMode == DragMode::None && hoverKnobSlot == s.slotId && openPopup == PopupKind::None);
                if (showVal) drawKnobValuePill(g, s, effInspector, brushRGB);
            }
        }

        drawAcrylicKey3D(g, rcHearBtn, 16.0f, brushRGB, false, hoverBtn == 16, pressedBtn == 16, 0.94f);
        drawTextFit(g, juce::CharPointer_UTF8("\xe2\x99\xaa  Hear it"), shiftBtn(rcHearBtn, 16), 13.0f, true,
                    colF(0.97f, 0.96f, 1.0f, selRegId >= 0 ? 1.0f : 0.45f));

        drawAcrylicKey3D(g, rcDupBtn, 10.0f, 0x8F6BF0, false, hoverBtn == 17, pressedBtn == 17, 0.94f);
        drawTextFit(g, juce::CharPointer_UTF8("\xe2\xa7\x89"), shiftBtn(rcDupBtn, 17), 13.0f, true,
                    colF(0.94f, 0.93f, 1.0f, selRegId >= 0 ? 1.0f : 0.4f));

        drawAcrylicKey3D(g, rcDelBtn, 10.0f, 0xFF3E4D, false, hoverBtn == 18, pressedBtn == 18, 0.94f);
        drawTextFit(g, juce::CharPointer_UTF8("\xe2\x9c\x95"), shiftBtn(rcDelBtn, 18), 13.0f, true,
                    colRGB(0xFF5A68, selRegId >= 0 ? 1.0f : 0.42f));
    }

    // 5. Floating Overlays
    if (openPopup != PopupKind::None && !popupItems.empty()) {
        g.setColour(colF(0.085f, 0.065f, 0.155f, 0.98f));
        g.fillRoundedRectangle(rcPopupBox.j(), 10.0f);
        g.setColour(colF(0.38f, 0.34f, 0.56f, 0.95f));
        g.drawRoundedRectangle(rcPopupBox.j(), 10.0f, 1.2f);
        drawTextFit(g, popupTitle, { rcPopupBox.left + 10.0f, rcPopupBox.top + 4.0f, rcPopupBox.right - 10.0f, rcPopupBox.top + 24.0f },
                    10.0f, true, colF(0.60f, 0.58f, 0.74f, 1.0f), juce::Justification::centredLeft);

        EffectParams ep = engine->getActiveParams(selRegId, effInspector);
        PaintRegion ctxPr;
        int activeIdx = -1;
        if (openPopup == PopupKind::DropA) activeIdx = ep.dropA;
        else if (openPopup == PopupKind::DropB) activeIdx = ep.dropB;
        else if (openPopup == PopupKind::GenreStyle) activeIdx = engine->getPresetGenre();
        else if (openPopup == PopupKind::SwapEffect && engine->getRegionById(contextRegionId, ctxPr)) activeIdx = ctxPr.effectId;
        for (size_t i = 0; i < popupItems.size(); ++i) {
            const auto& pi = popupItems[i];
            bool hov = (hoverPopupIdx == static_cast<int>(i));
            bool act = (activeIdx == pi.index);
            if (hov || act) {
                uint32_t hlCol = (openPopup == PopupKind::SwapEffect && pi.index >= 0 && pi.index < kNumEffects)
                    ? kEffectMeta[pi.index].colorRGB : brushRGB;
                g.setColour(hov ? colRGB(hlCol, 0.34f) : colRGB(hlCol, 0.16f));
                g.fillRoundedRectangle(pi.rc.j(), 5.0f);
            }
            if (openPopup == PopupKind::SwapEffect && pi.index >= 0 && pi.index < kNumEffects) {
                g.setColour(colRGB(kEffectMeta[pi.index].colorRGB, 0.95f));
                g.fillEllipse(pi.rc.left + 5.0f, pi.rc.cy() - 3.0f, 6.0f, 6.0f);
                drawTextFit(g, pi.text, { pi.rc.left + 14.0f, pi.rc.top, pi.rc.right - 2.0f, pi.rc.bottom },
                            9.8f, act, act ? colF(1, 1, 1, 1) : colF(0.88f, 0.86f, 0.96f, 1.0f), juce::Justification::centredLeft);
            } else {
                std::string rowTxt = act ? ("* " + pi.text) : ("   " + pi.text);
                drawTextFit(g, rowTxt, { pi.rc.left + 6.0f, pi.rc.top, pi.rc.right - 4.0f, pi.rc.bottom },
                            10.5f, true, act ? colF(1, 1, 1, 1) : colF(0.84f, 0.82f, 0.94f, 1.0f), juce::Justification::centredLeft);
            }
        }
    }

    if (canDragOut && rcDragOut.contains(mouseX, mouseY) && openPopup == PopupKind::None) {
        RectF rcTip{ rcDragOut.left - 82.0f, rcDragOut.bottom + 4.0f, rcDragOut.right, rcDragOut.bottom + 24.0f };
        g.setColour(colF(0.09f, 0.07f, 0.16f, 0.96f)); g.fillRoundedRectangle(rcTip.j(), 6.0f);
        g.setColour(colF(0.45f, 0.40f, 0.65f, 0.9f)); g.drawRoundedRectangle(rcTip.j(), 6.0f, 1.0f);
        drawTextFit(g, "Bar " + juce::String(engine->getCaptureStartBar()) + " | Shift+Drag: Phrase | R-Click: Save", rcTip, 9.6f, true, colF(0.95f, 0.95f, 1.0f, 1.0f));
    } else if (rcCapture.contains(mouseX, mouseY) && openPopup == PopupKind::None && !showHelpModal && !showSettingsModal) {
        RectF rcTip{ rcCapture.left - 36.0f, rcCapture.bottom + 4.0f, rcCapture.right + 44.0f, rcCapture.bottom + 24.0f };
        g.setColour(colF(0.09f, 0.07f, 0.16f, 0.96f)); g.fillRoundedRectangle(rcTip.j(), 6.0f);
        g.setColour(colF(0.45f, 0.40f, 0.65f, 0.9f)); g.drawRoundedRectangle(rcTip.j(), 6.0f, 1.0f);
        drawTextFit(g, "Click: Smart Listen | R-Click: Manual Record", rcTip, 9.4f, true, colF(0.95f, 0.95f, 1.0f, 1.0f));
    }

    if (showHelpModal) {
        RectF box{ kUiWidth * 0.5f - 246.0f, kUiHeight * 0.5f - 134.0f, kUiWidth * 0.5f + 246.0f, kUiHeight * 0.5f + 134.0f };
        g.setColour(colF(0.08f, 0.06f, 0.15f, 0.97f)); g.fillRoundedRectangle(box.j(), 14.0f);
        g.setColour(colRGB(0xA066FF, 0.9f)); g.drawRoundedRectangle(box.j(), 14.0f, 1.4f);
        drawTextFit(g, "VoxPaint v3.5 Guide  -  Team Audio Wave", { box.left, box.top + 14.0f, box.right, box.top + 42.0f }, 15.0f, true, colF(1, 1, 1, 1));
        g.setFont(juce::Font(juce::FontOptions(11.4f)));
        g.setColour(colF(0.86f, 0.85f, 0.96f, 1.0f));
        g.drawMultiLineText(
            "1. Smart Listen arms automatically for DAW Play (R-Click Listen = Manual Record)\n"
            "2. SLOT A/B Compare (R-Click Bypass) | Phrase Ends Only + Spectral De-Breath\n"
            "3. Per-region WET / Gain / Mix knobs (Red Rail = Clip) | Alt+Hover Scrub Audio\n"
            "4. Keys: Space Play | R Loop | Middle-Drag Pan | Ctrl+E Split | Ctrl+C/V | Del\n"
            "5. More Menu: Chain Presets + 8 User Presets + Load/Save .vxpreset | Save Default",
            static_cast<int>(box.left + 18.0f), static_cast<int>(box.top + 56.0f), static_cast<int>(box.w() - 36.0f));
    } else if (showSettingsModal) {
        RectF box{ kUiWidth * 0.5f - 205.0f, kUiHeight * 0.5f - 278.0f, kUiWidth * 0.5f + 205.0f, kUiHeight * 0.5f + 278.0f };
        g.setColour(colF(0.08f, 0.06f, 0.15f, 0.98f)); g.fillRoundedRectangle(box.j(), 14.0f);
        g.setColour(colRGB(0x8F68FF, 0.9f)); g.drawRoundedRectangle(box.j(), 14.0f, 1.4f);
        drawTextFit(g, "Settings & FX Chain", { box.left, box.top + 10.0f, box.right, box.top + 34.0f }, 15.0f, true, colF(1, 1, 1, 1));
        const char* snapNames[4] = { "OFF", "1/4 Beat", "1/8 Beat", "1/16 Beat" };
        auto row = [&](float y0, float y1, const juce::String& t, juce::Colour col) {
            drawTextFit(g, t, { box.left + 22.0f, y0, box.right - 22.0f, y1 }, 11.0f, false, col, juce::Justification::centredLeft);
        };
        float ry = box.top + 38.0f;
        const float rh = 24.0f;
        row(ry, ry + rh, juce::String(engine->isHostSyncBpm() ? "[ON] " : "[OFF] ") + "Host BPM Sync", colF(0.95f, 0.95f, 1.0f, 1.0f)); ry += rh;
        row(ry, ry + rh, juce::String(engine->isLoopPlayback() ? "[ON] " : "[OFF] ") + "Loop Playback", colF(0.95f, 0.95f, 1.0f, 1.0f)); ry += rh;
        row(ry, ry + rh, juce::String(engine->isWithSongMode() ? "[ON] Mode: With song" : "[OFF] Mode: Solo"), colF(0.95f, 0.95f, 1.0f, 1.0f)); ry += rh;
        row(ry, ry + rh, juce::String(engine->isFollowHostTransport() ? "[ON] " : "[OFF] ") + "Follow DAW Playhead", colF(0.95f, 0.95f, 1.0f, 1.0f)); ry += rh;
        int exM = engine->getExportMode();
        const char* exLabels[3] = {
            "[STEMS] Drag out: Separate Effect Stems",
            "[MIX] Drag out: Full Wet+Dry Mix",
            "[WET SUM] Drag out: Combined Wet Only"
        };
        uint32_t exCols[3] = { 0xA066FF, 0x12D0F5, 0x36F9D8 };
        row(ry, ry + rh, juce::String(exLabels[std::clamp(exM, 0, 2)]), colRGB(exCols[std::clamp(exM, 0, 2)], 1.0f)); ry += rh;
        row(ry, ry + rh, juce::String(engine->isExport24Bit() ? "[24B] WAV Format: 24-bit PCM" : "[32F] WAV Format: 32-bit Float"), colRGB(0x12D0F5, 1.0f)); ry += rh;
        row(ry, ry + rh, juce::String("[SNAP] Beat Grid: ") + snapNames[engine->getSnapMode()], colF(0.95f, 0.92f, 1.0f, 1.0f)); ry += rh;
        int duckPct = static_cast<int>(std::round(engine->getAutoDuckAmount() * 100.0f));
        row(ry, ry + rh, (duckPct > 0) ? (juce::String("[DUCK ") + juce::String(duckPct) + "%] Auto-Duck Tail Cleaner") : juce::String("[OFF] Auto-Duck Tail Cleaner"),
            (duckPct > 0) ? colRGB(0x5EFFB2, 1.0f) : colF(0.88f, 0.86f, 0.96f, 0.92f)); ry += rh;
        int gatePct = static_cast<int>(std::round(engine->getSmartGateAmount() * 100.0f));
        row(ry, ry + rh, (gatePct > 0) ? (juce::String("[GATE ") + juce::String(gatePct) + "%] Smart Vocal Noise Gate") : juce::String("[OFF] Smart Vocal Noise Gate"),
            (gatePct > 0) ? colRGB(0x7AD7FF, 1.0f) : colF(0.88f, 0.86f, 0.96f, 0.92f)); ry += rh;
        int deBrPct = static_cast<int>(std::round(engine->getDeBreathAmount() * 100.0f));
        row(ry, ry + rh, (deBrPct > 0) ? (juce::String("[DE-BR ") + juce::String(deBrPct) + "%] Vocal De-Breath Cleaner") : juce::String("[OFF] Vocal De-Breath Cleaner"),
            (deBrPct > 0) ? colRGB(0xFF9CD6, 1.0f) : colF(0.88f, 0.86f, 0.96f, 0.92f)); ry += rh;
        int pMode = engine->getPumpMode();
        row(ry, ry + rh, juce::String("[PUMP] Live Sidechain Pulse: ") + kPumpNames[pMode],
            (pMode > 0) ? colRGB(0xC77DFF, 1.0f) : colF(0.88f, 0.86f, 0.96f, 0.92f)); ry += rh;
        row(ry, ry + rh, juce::String(engine->isLimiterEnabled() ? "[ON] " : "[OFF] ") + "Master Soft Safety Limiter",
            engine->isLimiterEnabled() ? colRGB(0xFFAB1F, 1.0f) : colF(0.88f, 0.86f, 0.96f, 0.92f)); ry += rh;
        row(ry, ry + rh, juce::String(engine->isChainOverlapFx() ? "[CHAIN] " : "[PARL] ") + "Chain Overlapping FX (A -> B)",
            engine->isChainOverlapFx() ? colRGB(0x00FF9F, 1.0f) : colF(0.88f, 0.86f, 0.96f, 0.92f)); ry += rh;
        row(ry, ry + rh, juce::String(engine->isAutoCaptureOnPlay() ? "[AUTO] " : "[OFF] ") + "Smart Listen on DAW Play",
            engine->isAutoCaptureOnPlay() ? colRGB(0xFF7AE5, 1.0f) : colF(0.88f, 0.86f, 0.96f, 0.92f)); ry += rh;
        row(ry, ry + rh, juce::String("[STYLE] Genre: ") + kGenreStyleNames[engine->getPresetGenre()],
            colRGB(0xFFD15C, 1.0f)); ry += rh;
        row(ry, ry + rh, juce::String(engine->isWetLowCut() ? "[HPF ON] " : "[OFF] ") + "Wet Low-Cut 90Hz (Mud Cleaner)",
            engine->isWetLowCut() ? colRGB(0x5EFFB2, 1.0f) : colF(0.88f, 0.86f, 0.96f, 0.92f)); ry += rh;
        row(ry, ry + rh, juce::String(engine->isAutoGainMatch() ? "[MATCH ON] " : "[OFF] ") + "Auto-Gain Match (Equal-Loudness A/B)",
            engine->isAutoGainMatch() ? colRGB(0x36F9D8, 1.0f) : colF(0.88f, 0.86f, 0.96f, 0.92f)); ry += rh;
        row(ry, ry + rh, juce::String("[NORM] Normalize Audio Clip (-1.0 dBFS)"),
            (engine->getCapturedFrames() > 0) ? colRGB(0x18E8B5, 1.0f) : colF(0.55f, 0.52f, 0.68f, 0.65f)); ry += rh;
        row(ry, ry + rh,
            (defaultSavedFlash > 0.0f) ? juce::String("[SAVED!] Default Settings Stored") : juce::String("[SAVE] Save Current Settings as Default"),
            (defaultSavedFlash > 0.0f) ? colRGB(0x5EFFB2, 1.0f) : colRGB(0xFFD15C, 1.0f));

        char sMix[128];
        std::snprintf(sMix, sizeof(sMix), "7 VST3 Auto | Wet %d%% | Width %d%% | Trim %+.1fdB | Tone %+d%%",
                      static_cast<int>(std::round(engine->getMasterWetMix() * 100.0f)),
                      static_cast<int>(std::round(engine->getWetWidth() * 100.0f)),
                      engine->getMasterOutTrimDb(),
                      static_cast<int>(std::round(engine->getMacroTone() * 100.0f)));
        drawTextFit(g, sMix, { box.left + 12.0f, box.top + 506.0f, box.right - 12.0f, box.bottom - 6.0f },
                    9.8f, true, colF(0.68f, 0.64f, 0.84f, 0.92f));
    }
}

void VoxPaintEditor::buildPopupItems(PopupKind kind, int eff, const EffectParams&) {
    popupItems.clear();
    rcPopupBox = {};
    if (kind == PopupKind::None || eff < 0 || eff >= kNumEffects) return;

    std::vector<std::string> labels;
    float anchorX = 0, anchorY = 0;
    if (kind == PopupKind::MorePresets) {
        popupTitle = std::string(kEffectMeta[eff].name) + " PRESETS & CHAINS";
        labels = {
            getEffectPresetName(eff, 0),
            getEffectPresetName(eff, 1),
            getEffectPresetName(eff, 2),
            getEffectPresetName(eff, 3),
            "Apply to All Phrases",
            "Apply to Phrase Ends Only",
            "Random Full-Song Presets",
            "Chain: Trap Lead Vox",
            "Chain: Hyperpop Glitch",
            "Chain: Dark R&B Throw",
            "Chain: Cyber Talk Warp",
            "Chain: Arena Anthemic",
            "Studio Intro + End Throw",
            "Radio Start -> Wide Drop",
            "Stereo Pan & Throw Hook",
            "Angel Prism Choir Stack",
            "Rich Choir & Motion",
            "Save User Chain Preset",
            "Save Preset As... (.vxpreset)",
            "Load Preset... (.vxpreset)"
        };
        cachedUserPresets.clear();
        if (engine) {
            auto allUps = engine->listUserPresets();
            size_t startIdx = (allUps.size() > 8) ? (allUps.size() - 8) : 0;
            for (size_t i = startIdx; i < allUps.size(); ++i) {
                cachedUserPresets.push_back(allUps[i]);
                labels.push_back("* " + allUps[i]);
            }
        }
        anchorX = rcMoreBtn.left;
        anchorY = rcMoreBtn.top;
    } else if (kind == PopupKind::GenreStyle) {
        popupTitle = "PRESETS GENRE STYLE";
        for (int g = 0; g < 6; ++g) labels.emplace_back(kGenreStyleNames[g]);
        float boxW = 192.0f, itemH = 22.0f;
        float boxH = 26.0f + labels.size() * itemH + 8.0f;
        float bx0 = std::clamp(rcVibeBtn.left, 18.0f, static_cast<float>(kUiWidth) - boxW - 18.0f);
        float by0 = rcVibeBtn.bottom + 4.0f;
        rcPopupBox = { bx0, by0, bx0 + boxW, by0 + boxH };
        for (size_t i = 0; i < labels.size(); ++i) {
            PopupItem pi; pi.text = labels[i]; pi.index = static_cast<int>(i);
            float iy = by0 + 26.0f + i * itemH;
            pi.rc = { bx0 + 4.0f, iy, bx0 + boxW - 4.0f, iy + itemH };
            popupItems.push_back(pi);
        }
        return;
    } else if (kind == PopupKind::StageMenu) {
        popupTitle = "TIMELINE QUICK ACTIONS";
        labels = {
            std::string("Paint All Words (") + kEffectMeta[eff].name + ")",
            std::string("Paint Phrase Ends Only (") + kEffectMeta[eff].name + ")",
            "Quantize Regions to Beat",
            "Normalize Audio Clip (-1.0 dBFS)",
            "Trim Intro Silence",
            "Load Vocal Take (Keep FX)...",
            "Export WAVs to Folder...",
            "Re-Roll Unlocked Presets",
            "Fit Full Song View",
            copiedSettings.valid ? "Paste Settings on Word" : "Jump Playhead Here"
        };
        float boxW = 216.0f, itemH = 22.0f;
        float boxH = 26.0f + labels.size() * itemH + 8.0f;
        float bx0 = std::clamp(mouseX - boxW * 0.5f, 18.0f, static_cast<float>(kUiWidth) - boxW - 18.0f);
        float by0 = std::clamp(mouseY - boxH * 0.5f, 16.0f, static_cast<float>(kUiHeight) - boxH - 16.0f);
        rcPopupBox = { bx0, by0, bx0 + boxW, by0 + boxH };
        for (size_t i = 0; i < labels.size(); ++i) {
            PopupItem pi; pi.text = labels[i]; pi.index = static_cast<int>(i);
            float iy = by0 + 26.0f + i * itemH;
            pi.rc = { bx0 + 4.0f, iy, bx0 + boxW - 4.0f, iy + itemH };
            popupItems.push_back(pi);
        }
        return;
    } else if (kind == PopupKind::RegionMenu) {
        popupTitle = "REGION QUICK MENU";
        PaintRegion pr;
        bool hasR = (engine && engine->getRegionById(contextRegionId, pr));
        labels = {
            "Hear Solo",
            "Loop Phrase (Double-Click / R)",
            "Split Here",
            "Split into Words",
            "Copy Settings (Ctrl+C)",
            copiedSettings.valid ? "Paste Settings (Ctrl+V)" : "Paste Settings (Empty)",
            (hasR && pr.muted)   ? "Unmute Region" : "Mute Region",
            (hasR && pr.killDry) ? "[WET] Restore Dry Vocal" : "Wet Only (Kill Dry)",
            (hasR && pr.locked)  ? "Unlock Region" : "Lock Region",
            (hasR && pr.parallelBypassChain) ? "Follow Chain (A -> B)" : "Force Parallel (Unlink)",
            "Duplicate Region",
            "Save Phrase WAV...",
            "Swap Effect  >",
            "Delete Region"
        };
        float boxW = 204.0f, itemH = 20.0f;
        float boxH = 26.0f + labels.size() * itemH + 8.0f;
        float bx0 = std::clamp(mouseX - boxW * 0.5f, 18.0f, static_cast<float>(kUiWidth) - boxW - 18.0f);
        float by0 = std::clamp(mouseY - boxH - 8.0f, 16.0f, static_cast<float>(kUiHeight) - boxH - 16.0f);
        rcPopupBox = { bx0, by0, bx0 + boxW, by0 + boxH };
        for (size_t i = 0; i < labels.size(); ++i) {
            PopupItem pi; pi.text = labels[i]; pi.index = static_cast<int>(i);
            float iy = by0 + 26.0f + i * itemH;
            pi.rc = { bx0 + 4.0f, iy, bx0 + boxW - 4.0f, iy + itemH };
            popupItems.push_back(pi);
        }
        return;
    } else if (kind == PopupKind::SwapEffect) {
        popupTitle = "SWAP REGION TO EFFECT (24 FX)";
        const int cols = 5;
        const int rows = (kNumEffects + cols - 1) / cols;
        float colW = 94.0f, itemH = 22.0f;
        float boxW = cols * colW + 12.0f;
        float boxH = 28.0f + rows * itemH + 8.0f;
        float bx0 = std::clamp(mouseX - boxW * 0.5f, 18.0f, static_cast<float>(kUiWidth) - boxW - 18.0f);
        float by0 = std::clamp(mouseY - boxH * 0.5f, 16.0f, static_cast<float>(kUiHeight) - boxH - 16.0f);
        rcPopupBox = { bx0, by0, bx0 + boxW, by0 + boxH };
        for (int i = 0; i < kNumEffects; ++i) {
            PopupItem pi; pi.text = kEffectMeta[i].name; pi.index = i;
            int r = i / cols, c = i % cols;
            float ix = bx0 + 6.0f + c * colW;
            float iy = by0 + 26.0f + r * itemH;
            pi.rc = { ix, iy, ix + colW - 4.0f, iy + itemH - 1.0f };
            popupItems.push_back(pi);
        }
        return;
    } else {
        int targetSlot = (kind == PopupKind::DropA) ? 0 : 1;
        const InspectorSlot* found = nullptr;
        for (const auto& s : inspSlots) if (s.isDropdown && s.slotId == targetSlot) { found = &s; break; }
        if (!found) return;
        anchorX = found->rc.left - 8.0f;
        anchorY = found->rc.top;
        if (eff == kBackverb && targetSlot == 0)      { popupTitle = "LENGTH";  for (const auto& d : kBackverbLens)   labels.emplace_back(d.label); }
        else if (eff == kBackverb && targetSlot == 1) { popupTitle = "TREMOLO"; for (const auto& d : kTremoloRates)   labels.emplace_back(d.label); }
        else if (eff == kStutterVox && targetSlot == 0){ popupTitle = "REPEATS"; for (const auto& d : kStutterRepeats) labels.emplace_back(d.label); }
        else if (eff == kStutterVox && targetSlot == 1){ popupTitle = "RATE";    for (const auto& d : kStutterRates)   labels.emplace_back(d.label); }
        else if (eff == kThrowVox && targetSlot == 0) { popupTitle = "TIME";    for (const auto& d : kThrowTimes)     labels.emplace_back(d.label); }
        else if (eff == kTapeStop && targetSlot == 0) { popupTitle = "SPEED";   for (const auto& d : kTapeLens)       labels.emplace_back(d.label); }
        else if (eff == kChop && targetSlot == 0)     { popupTitle = "PATTERN"; for (const auto& d : kChopPatterns)   labels.emplace_back(d.label); }
        else if (eff == kChop && targetSlot == 1)     { popupTitle = "RATE";    for (const auto& d : kChopRates)      labels.emplace_back(d.label); }
        else if (eff == kRise && targetSlot == 0)     { popupTitle = "CLIMB";   for (const auto& d : kRisePitches)    labels.emplace_back(d.label); }
        else if (eff == kWarp && targetSlot == 0)     { popupTitle = "MODE";    for (const auto& d : kWarpModes)      labels.emplace_back(d.label); }
        else if (eff == kPanning && targetSlot == 0)  { popupTitle = "MODE";    for (const auto& d : kPanModes)       labels.emplace_back(d.label); }
        else if (eff == kPanning && targetSlot == 1)  { popupTitle = "RATE";    for (const auto& d : kPanRates)       labels.emplace_back(d.label); }
        else if (eff == kPrism && targetSlot == 0)    { popupTitle = "CHORD";   for (const auto& d : kPrismChords)    labels.emplace_back(d.label); }
        else if (eff == kFormant && targetSlot == 0)  { popupTitle = "MODE";    for (const auto& d : kFormantModes)   labels.emplace_back(d.label); }
        else if (eff == kHarmony && targetSlot == 0)  { popupTitle = "CHORD";   for (const auto& d : kHarmonyChords)  labels.emplace_back(d.label); }
        else if (eff == kDrive && targetSlot == 0)    { popupTitle = "FLAVOR";  for (const auto& d : kDriveModes)     labels.emplace_back(d.label); }
        else if (eff == kOrbit8D && targetSlot == 0)  { popupTitle = "ORBIT";   for (const auto& d : kOrbitModes)     labels.emplace_back(d.label); }
        else if (eff == kOrbit8D && targetSlot == 1)  { popupTitle = "RATE";    for (const auto& d : kOrbitRates)     labels.emplace_back(d.label); }
        else if (eff == kSlapback && targetSlot == 0) { popupTitle = "TIME";    for (const auto& d : kSlapTimes)      labels.emplace_back(d.label); }
        else if (eff == kGlitch && targetSlot == 0)   { popupTitle = "PATTERN"; for (const auto& d : kGlitchPatterns) labels.emplace_back(d.label); }
        else if (eff == kGlitch && targetSlot == 1)   { popupTitle = "RATE";    for (const auto& d : kGlitchRates)    labels.emplace_back(d.label); }
        else if (eff == kAirDeEss && targetSlot == 0) { popupTitle = "TONE";    for (const auto& d : kAirModes)       labels.emplace_back(d.label); }
        else if (eff == kShimmer && targetSlot == 0)  { popupTitle = "OCTAVE";  for (const auto& d : kShimmerModes)   labels.emplace_back(d.label); }
        else if (eff == kJetSweep && targetSlot == 0) { popupTitle = "MODE";    for (const auto& d : kJetModes)       labels.emplace_back(d.label); }
        else if (eff == kJetSweep && targetSlot == 1) { popupTitle = "RATE";    for (const auto& d : kJetRates)       labels.emplace_back(d.label); }
        else if (eff == kSubDrop && targetSlot == 0)  { popupTitle = "TYPE";    for (const auto& d : kSubModes)       labels.emplace_back(d.label); }
    }
    if (labels.empty()) return;

    float itemH = (kind == PopupKind::MorePresets) ? (labels.size() > 21 ? 16.0f : 18.0f) : ((labels.size() > 8) ? 19.0f : 23.0f);
    float boxW  = (kind == PopupKind::MorePresets) ? 216.0f : 124.0f;
    float boxH  = 26.0f + labels.size() * itemH + 8.0f;
    float bx0   = std::clamp(anchorX, 18.0f, static_cast<float>(kUiWidth) - boxW - 18.0f);
    float by1   = anchorY - 6.0f;
    float by0   = std::max(16.0f, by1 - boxH);
    rcPopupBox  = { bx0, by0, bx0 + boxW, by0 + boxH };

    for (size_t i = 0; i < labels.size(); ++i) {
        PopupItem pi;
        pi.text = labels[i];
        pi.index = static_cast<int>(i);
        float iy = by0 + 26.0f + i * itemH;
        pi.rc = { bx0 + 4.0f, iy, bx0 + boxW - 4.0f, iy + itemH };
        popupItems.push_back(pi);
    }
}

void VoxPaintEditor::applyPopupSelection(int idx) {
    int selId = engine->getSelectedRegionId();
    int eff = effectiveInspectorEffect();
    if (eff < 0) return;
    auto matchesFilterPop = [&](int eId) -> bool {
        if (activeFilter == 0) return true;
        if (activeFilter == 1) return engine && engine->isEffectFavorite(eId);
        return kEffectCategory[eId] == (activeFilter - 1);
    };
    auto scrollTabIntoView = [&](int t) {
        if (t < 0 || t >= kNumEffects) return;
        if (!matchesFilterPop(t)) {
            activeFilter = 0;
            updateLayout();
        }
        if (rcTabs[t].left < rcCarousel.left - 4.0f) {
            tabTarget = std::max(0.0f, tabTarget - (rcCarousel.left - rcTabs[t].left + 8.0f));
        } else if (rcTabs[t].right > rcCarousel.right + 4.0f) {
            tabTarget = std::min(maxTabScroll, tabTarget + (rcTabs[t].right - rcCarousel.right + 8.0f));
        }
    };
    if (openPopup == PopupKind::GenreStyle) {
        engine->setPresetGenre(idx);
        engine->applyRandomSongPreset();
        viewStartSec = 0.0; viewDurSec = std::max(2.0, engine->getCaptureSeconds());
        PaintRegion pr;
        if (engine->getRegionById(engine->getSelectedRegionId(), pr)) {
            activeEffect = pr.effectId;
            engine->setLiveEffectId(activeEffect);
            scrollTabIntoView(activeEffect);
        }
        openPopup = PopupKind::None; popupItems.clear(); return;
    }
    if (openPopup == PopupKind::StageMenu) {
        if (idx == 0 && engine->getCapturedFrames() > 0) {
            engine->applyEffectToAllWords(eff);
        } else if (idx == 1 && engine->getCapturedFrames() > 0) {
            engine->applyEffectToPhraseEnds(eff);
        } else if (idx == 2 && engine->getCapturedFrames() > 0) {
            engine->quantizeAllRegions();
        } else if (idx == 3 && engine->getCapturedFrames() > 0) {
            engine->normalizeCapture();
        } else if (idx == 4 && engine->getCapturedFrames() > 0) {
            if (engine->trimLeadingSilence() > 0.0) {
                viewStartSec = 0.0;
                viewDurSec = std::max(2.0, engine->getCaptureSeconds());
                cachedWordBounds = engine->getWordBoundsSnapshot();
                cachedWordsFrames = engine->getCapturedFrames();
            }
        } else if (idx == 5) {
            openPopup = PopupKind::None; popupItems.clear();
            triggerLoadVocalTakeKeepFx();
            return;
        } else if (idx == 6 && engine->getCapturedFrames() > 0) {
            openPopup = PopupKind::None; popupItems.clear();
            triggerExportToFolder();
            return;
        } else if (idx == 7 && engine->getCapturedFrames() > 0) {
            engine->applyRandomSongPreset();
        } else if (idx == 8 && engine->getCapturedFrames() > 0) {
            viewStartSec = 0.0; viewDurSec = std::max(2.0, engine->getCaptureSeconds());
        } else if (idx == 9) {
            if (copiedSettings.valid && engine->getCapturedFrames() > 0) {
                double s0 = 0.0, s1 = 0.0;
                if (engine->detectWordBounds(contextClickSec, s0, s1)) {
                    int nid = engine->addRegion(copiedSettings.effectId, s0, s1);
                    if (nid >= 0) {
                        engine->applyCopiedSettings(nid, copiedSettings.effectId, copiedSettings.params,
                                                    copiedSettings.regionGain, copiedSettings.fadeInMs, copiedSettings.fadeOutMs,
                                                    copiedSettings.regionMix, copiedSettings.parallelBypassChain, copiedSettings.killDry);
                        activeEffect = copiedSettings.effectId;
                        engine->setLiveEffectId(activeEffect);
                        multiSelectedIds = { nid };
                    }
                }
            } else {
                engine->setPlayheadSec(contextClickSec);
            }
        }
        openPopup = PopupKind::None; popupItems.clear(); return;
    }
    if (openPopup == PopupKind::RegionMenu) {
        if (contextRegionId >= 0) {
            if (idx == 0) engine->auditionRegion(contextRegionId, false);
            else if (idx == 1) engine->auditionRegion(contextRegionId, true);
            else if (idx == 2) {
                int rightId = engine->splitRegionAt(contextRegionId, contextClickSec);
                if (rightId >= 0) multiSelectedIds = { rightId };
            } else if (idx == 3) {
                auto splitIds = engine->splitRegionIntoWords(contextRegionId);
                if (!splitIds.empty()) multiSelectedIds = splitIds;
            } else if (idx == 4) {
                PaintRegion pr;
                if (engine->getRegionById(contextRegionId, pr)) {
                    copiedSettings = { true, pr.effectId, pr.params, pr.regionGain, pr.regionMix, pr.fadeInMs, pr.fadeOutMs, pr.parallelBypassChain, pr.killDry };
                }
            } else if (idx == 5) {
                if (copiedSettings.valid) {
                    engine->applyCopiedSettings(contextRegionId, copiedSettings.effectId, copiedSettings.params,
                                                copiedSettings.regionGain, copiedSettings.fadeInMs, copiedSettings.fadeOutMs,
                                                copiedSettings.regionMix, copiedSettings.parallelBypassChain, copiedSettings.killDry);
                    activeEffect = copiedSettings.effectId;
                    engine->setLiveEffectId(activeEffect);
                }
            } else if (idx == 6) engine->toggleRegionMute(contextRegionId);
            else if (idx == 7) engine->toggleRegionKillDry(contextRegionId);
            else if (idx == 8) engine->toggleRegionLock(contextRegionId);
            else if (idx == 9) engine->toggleRegionParallelBypass(contextRegionId);
            else if (idx == 10) engine->duplicateRegion(contextRegionId);
            else if (idx == 11) {
                int rid = contextRegionId;
                openPopup = PopupKind::None; popupItems.clear();
                triggerExportPhraseWav(rid);
                return;
            } else if (idx == 12) {
                openPopup = PopupKind::SwapEffect;
                buildPopupItems(openPopup, eff, EffectParams{});
                return;
            } else if (idx == 13) {
                engine->removeRegionById(contextRegionId);
                multiSelectedIds.clear();
            }
        }
        openPopup = PopupKind::None; popupItems.clear(); return;
    }
    if (openPopup == PopupKind::SwapEffect) {
        if (contextRegionId >= 0 && engine->setRegionEffect(contextRegionId, idx)) {
            activeEffect = std::clamp(idx, 0, kNumEffects - 1);
            engine->setLiveEffectId(activeEffect);
            scrollTabIntoView(activeEffect);
        }
        openPopup = PopupKind::None; popupItems.clear(); return;
    }
    if (openPopup == PopupKind::MorePresets) {
        if (idx <= 3) {
            EffectParams np = makePresetFlavor(eff, idx);
            if (multiSelectedIds.size() > 1) {
                engine->pushUndoSnapshot();
                engine->batchUpdateMatchingRegionsParams(multiSelectedIds, eff, np, false);
            } else {
                engine->updateRegionParams(selId, eff, np);
            }
        } else if (idx == 4) {
            engine->applyEffectToAllWords(eff);
        } else if (idx == 5) {
            engine->applyEffectToPhraseEnds(eff);
        } else if (idx == 6) {
            engine->applyRandomSongPreset();
            viewStartSec = 0.0;
            viewDurSec = std::max(2.0, engine->getCaptureSeconds());
            PaintRegion pr;
            if (engine->getRegionById(engine->getSelectedRegionId(), pr)) {
                activeEffect = pr.effectId;
                engine->setLiveEffectId(activeEffect);
                scrollTabIntoView(activeEffect);
            }
        } else if (idx >= 7 && idx <= 11) {
            engine->applyFactoryChain(idx - 7);
            if (engine->getCapturedFrames() > 0) {
                viewStartSec = 0.0;
                viewDurSec = std::max(2.0, engine->getCaptureSeconds());
            }
            PaintRegion pr;
            if (engine->getRegionById(engine->getSelectedRegionId(), pr)) {
                activeEffect = pr.effectId;
                engine->setLiveEffectId(activeEffect);
                scrollTabIntoView(activeEffect);
            }
        } else if (idx >= 12 && idx <= 16) {
            static const int kMappedSongs[5] = { 1, 2, 3, 4, 11 };
            engine->applySongPreset(kMappedSongs[idx - 12]);
            viewStartSec = 0.0;
            viewDurSec = std::max(2.0, engine->getCaptureSeconds());
            PaintRegion pr;
            if (engine->getRegionById(engine->getSelectedRegionId(), pr)) {
                activeEffect = pr.effectId;
                engine->setLiveEffectId(activeEffect);
                scrollTabIntoView(activeEffect);
            }
        } else if (idx == 17) {
            std::string savedName;
            engine->saveUserChainPreset(eff, savedName);
        } else if (idx == 18) {
            juce::File startDir(juce::String::fromUTF8(DspEngine::getUserPresetDir().c_str()));
            presetChooser = std::make_unique<juce::FileChooser>(
                "Save User Preset As",
                startDir.getChildFile("MyVocalChain.vxpreset"),
                "*.vxpreset");
            juce::Component::SafePointer<VoxPaintEditor> safeEd(this);
            presetChooser->launchAsync(
                juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                [safeEd, eff](const juce::FileChooser& fc) {
                    if (!safeEd || !safeEd->engine) return;
                    auto f = fc.getResult();
                    if (f != juce::File()) {
                        if (!f.hasFileExtension(".vxpreset")) f = f.withFileExtension(".vxpreset");
                        safeEd->engine->exportChainPresetToFile(f.getFullPathName().toStdString(), eff);
                    }
                    safeEd->presetChooser.reset();
                });
        } else if (idx == 19) {
            juce::File startDir(juce::String::fromUTF8(DspEngine::getUserPresetDir().c_str()));
            presetChooser = std::make_unique<juce::FileChooser>(
                "Load VoxPaint Preset (.vxpreset)",
                startDir,
                "*.vxpreset");
            juce::Component::SafePointer<VoxPaintEditor> safeEd(this);
            presetChooser->launchAsync(
                juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [safeEd](const juce::FileChooser& fc) {
                    if (!safeEd || !safeEd->engine) return;
                    auto f = fc.getResult();
                    if (f.existsAsFile() && safeEd->engine->importUserPresetFile(f.getFullPathName().toStdString())) {
                        safeEd->viewStartSec = 0.0;
                        safeEd->viewDurSec = std::max(2.0, safeEd->engine->getCaptureSeconds());
                        PaintRegion pr;
                        if (safeEd->engine->getRegionById(safeEd->engine->getSelectedRegionId(), pr)) {
                            safeEd->activeEffect = pr.effectId;
                            safeEd->engine->setLiveEffectId(safeEd->activeEffect);
                            if (safeEd->activeEffect >= 0 && safeEd->activeEffect < kNumEffects) {
                                if (safeEd->rcTabs[safeEd->activeEffect].left < safeEd->rcCarousel.left - 4.0f) {
                                    safeEd->tabTarget = std::max(0.0f, safeEd->tabTarget - (safeEd->rcCarousel.left - safeEd->rcTabs[safeEd->activeEffect].left + 8.0f));
                                } else if (safeEd->rcTabs[safeEd->activeEffect].right > safeEd->rcCarousel.right + 4.0f) {
                                    safeEd->tabTarget = std::min(safeEd->maxTabScroll, safeEd->tabTarget + (safeEd->rcTabs[safeEd->activeEffect].right - safeEd->rcCarousel.right + 8.0f));
                                }
                            }
                        }
                        safeEd->repaint();
                    }
                    safeEd->presetChooser.reset();
                });
        } else if (idx >= 20) {
            size_t ui = static_cast<size_t>(idx - 20);
            if (ui < cachedUserPresets.size() && engine->loadUserPreset(cachedUserPresets[ui])) {
                viewStartSec = 0.0;
                viewDurSec = std::max(2.0, engine->getCaptureSeconds());
                PaintRegion pr;
                if (engine->getRegionById(engine->getSelectedRegionId(), pr)) {
                    activeEffect = pr.effectId;
                    engine->setLiveEffectId(activeEffect);
                    scrollTabIntoView(activeEffect);
                }
            }
        }
        openPopup = PopupKind::None;
        popupItems.clear();
        return;
    }
    EffectParams p = engine->getActiveParams(selId, eff);
    if (openPopup == PopupKind::DropA) p.dropA = idx;
    else if (openPopup == PopupKind::DropB) p.dropB = idx;
    if (selId >= 0) engine->pushUndoSnapshot();
    if (multiSelectedIds.size() > 1) engine->batchUpdateMatchingRegionsParams(multiSelectedIds, eff, p, false);
    else engine->updateRegionParams(selId, eff, p);
    openPopup = PopupKind::None;
    popupItems.clear();
}

void VoxPaintEditor::selectEffectTab(int idx) {
    activeEffect = idx;
    rippleTab = idx;
    rippleProg = 0.0f;
    if (engine) {
        engine->setSelectedRegionId(-1);
        engine->setLiveEffectId(idx);
    }
    updateLayout();
}

void VoxPaintEditor::updateHoverBtn(float x, float y) {
    if (rcCapture.contains(x, y)) hoverBtn = 1;
    else if (rcPlay.contains(x, y)) hoverBtn = 2;
    else if (rcDragOut.contains(x, y)) hoverBtn = 5;
    else if (rcUndo.contains(x, y)) hoverBtn = 6;
    else if (rcRedo.contains(x, y)) hoverBtn = 7;
    else if (rcClear.contains(x, y)) hoverBtn = 8;
    else if (rcBpm.contains(x, y)) hoverBtn = 9;
    else if (rcZoomOut.contains(x, y)) hoverBtn = 10;
    else if (rcZoomIn.contains(x, y)) hoverBtn = 11;
    else if (rcZoomFit.contains(x, y)) hoverBtn = 12;
    else if (rcHelp.contains(x, y)) hoverBtn = 13;
    else if (rcSettings.contains(x, y)) hoverBtn = 14;
    else if (rcMoreBtn.contains(x, y)) hoverBtn = 15;
    else if (rcMuteBtn.contains(x, y)) hoverBtn = 25;
    else if (rcLockBtn.contains(x, y)) hoverBtn = 26;
    else if (rcWetBtn.contains(x, y)) hoverBtn = 33;
    else if (rcHearBtn.contains(x, y)) hoverBtn = 16;
    else if (rcDupBtn.contains(x, y)) hoverBtn = 17;
    else if (rcDelBtn.contains(x, y)) hoverBtn = 18;
    else if (rcSurpriseBtn.contains(x, y)) hoverBtn = 20;
    else if (rcVibeBtn.contains(x, y)) hoverBtn = 21;
    else if (rcBypassBtn.contains(x, y)) hoverBtn = 22;
    else if (rcSnapBtn.contains(x, y)) hoverBtn = 23;
    else if (rcSongModeBtn.contains(x, y)) hoverBtn = 35;
    else if (rcSig.contains(x, y)) hoverBtn = 24;
    else if (rcWetPill.contains(x, y)) hoverBtn = 27;
    else if (rcOutPill.contains(x, y)) hoverBtn = 28;
    else if (rcTonePill.contains(x, y)) hoverBtn = 32;
    else if (rcWidthPill.contains(x, y)) hoverBtn = 34;
    else if (rcPaintAllBtn.contains(x, y)) hoverBtn = 30;
    else if (rcPaintEndsBtn.contains(x, y)) hoverBtn = 36;
    else hoverBtn = 0;

    hoverKnobSlot = -1;
    hoverTapeHandle = -1;
    if (rcInspector.contains(x, y) && effectiveInspectorEffect() >= 0) {
        for (const auto& s : inspSlots) {
            if (!s.isDropdown && s.rc.contains(x, y)) { hoverKnobSlot = s.slotId; break; }
        }
        if (effectiveInspectorEffect() == kTapeStop && rcTapeCurveBox.contains(x, y) && engine) {
            EffectParams ep = engine->getActiveParams(engine->getSelectedRegionId(), kTapeStop);
            auto pts = getTapeCurveHandlePoints(rcTapeCurveBox, ep);
            float bestD = 18.0f;
            for (int hi = 0; hi < 3; ++hi) {
                float d = std::hypot(x - pts[static_cast<size_t>(hi)].x, y - pts[static_cast<size_t>(hi)].y);
                if (d < bestD) { bestD = d; hoverTapeHandle = hi; }
            }
        }
    }
}

void VoxPaintEditor::triggerDragOut(bool singlePhrase) {
    makingExport = true;
    repaint();
    if (auto* peer = getPeer()) peer->performAnyPendingRepaintsNow();
    auto tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("VoxPaint_Out");
    tempDir.createDirectory();
    std::vector<std::string> files;
    int selReg = engine->getSelectedRegionId();
    if (singlePhrase && selReg >= 0) {
        std::string pf = engine->exportRegionWavToDir(selReg, tempDir.getFullPathName().toStdString());
        if (!pf.empty()) files.push_back(pf);
    } else {
        files = engine->exportStemsToDir(tempDir.getFullPathName().toStdString());
    }
    makingExport = false;
    repaint();
    if (files.empty()) return;
    juce::StringArray juceFiles;
    for (const auto& f : files) juceFiles.add(juce::String::fromUTF8(f.c_str()));
    performExternalDragDropOfFiles(juceFiles, false, this);
}

void VoxPaintEditor::triggerExportToFolder() {
    if (!engine || engine->getCapturedFrames() == 0) return;
    exportChooser = std::make_unique<juce::FileChooser>(
        "Save VoxPaint WAVs to Folder...",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory));
    auto browseFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories;
    juce::Component::SafePointer<VoxPaintEditor> safe(this);
    exportChooser->launchAsync(browseFlags, [safe](const juce::FileChooser& fc) {
        if (!safe || !safe->engine) return;
        auto dir = fc.getResult();
        if (!dir.exists() || !dir.isDirectory()) return;
        safe->makingExport = true;
        safe->repaint();
        if (auto* peer = safe->getPeer()) peer->performAnyPendingRepaintsNow();
        auto files = safe->engine->exportStemsToDir(dir.getFullPathName().toStdString());
        (void)files;
        safe->makingExport = false;
        safe->repaint();
    });
}

void VoxPaintEditor::triggerExportPhraseWav(int regionId) {
    if (!engine || engine->getCapturedFrames() == 0) return;
    PaintRegion pr;
    if (!engine->getRegionById(regionId, pr)) return;
    juce::String defName = juce::String(kEffectMeta[std::clamp(pr.effectId, 0, kNumEffects - 1)].name).toUpperCase().replaceCharacter(' ', '_') + "_PHRASE.wav";
    exportChooser = std::make_unique<juce::FileChooser>(
        "Save Selected Phrase WAV",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile(defName),
        "*.wav");
    auto saveFlags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting;
    juce::Component::SafePointer<VoxPaintEditor> safe(this);
    exportChooser->launchAsync(saveFlags, [safe, regionId](const juce::FileChooser& fc) {
        if (!safe || !safe->engine) return;
        auto f = fc.getResult();
        if (f != juce::File()) {
            if (!f.hasFileExtension(".wav")) f = f.withFileExtension(".wav");
            safe->engine->exportRegionWavToFile(regionId, f.getFullPathName().toStdString());
        }
        safe->repaint();
    });
}

void VoxPaintEditor::triggerLoadVocalTakeKeepFx() {
    if (!engine) return;
    exportChooser = std::make_unique<juce::FileChooser>(
        "Load Vocal Take (Keep Painted FX)",
        juce::File::getSpecialLocation(juce::File::userDesktopDirectory),
        "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    auto openFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
    juce::Component::SafePointer<VoxPaintEditor> safe(this);
    exportChooser->launchAsync(openFlags, [safe](const juce::FileChooser& fc) {
        if (!safe || !safe->engine) return;
        auto f = fc.getResult();
        if (!f.existsAsFile()) return;
        bool loaded = false;
        if (f.hasFileExtension(".wav")) {
            loaded = safe->engine->loadWavFile(f.getFullPathName().toStdString(), true);
        }
        if (!loaded) {
            if (auto reader = std::unique_ptr<juce::AudioFormatReader>(safe->formatManager.createReaderFor(f))) {
                size_t total = static_cast<size_t>(std::min<int64_t>(reader->lengthInSamples,
                                                                     static_cast<int64_t>(kMaxCaptureSeconds * reader->sampleRate)));
                if (total > 0) {
                    juce::AudioBuffer<float> buf(std::max<int>(1, static_cast<int>(reader->numChannels)), static_cast<int>(total));
                    if (reader->read(&buf, 0, static_cast<int>(total), 0, true, true)) {
                        const float* l = buf.getReadPointer(0);
                        const float* r = (buf.getNumChannels() >= 2) ? buf.getReadPointer(1) : l;
                        loaded = safe->engine->loadStereoBuffer(l, r, total, reader->sampleRate, true);
                    }
                }
            }
        }
        if (loaded) {
            safe->viewStartSec = 0.0;
            safe->viewDurSec = std::max(2.0, safe->engine->getCaptureSeconds());
            safe->cachedWordBounds = safe->engine->getWordBoundsSnapshot();
            safe->cachedWordsFrames = safe->engine->getCapturedFrames();
            safe->repaint();
        }
    });
}

void VoxPaintEditor::resetInspectorKnobSlot(int slotId) {
    if (!engine) return;
    int selRegId = engine->getSelectedRegionId();
    int eff = effectiveInspectorEffect();
    bool batch = (multiSelectedIds.size() > 1);
    if (slotId == 5 && selRegId >= 0) {
        engine->pushUndoSnapshot();
        if (batch) engine->batchSetRegionGain(multiSelectedIds, 1.0f, true);
        else engine->setRegionGain(selRegId, 1.0f, true);
    } else if (slotId == 6 && selRegId >= 0) {
        engine->pushUndoSnapshot();
        if (batch) engine->batchSetRegionMix(multiSelectedIds, 1.0f, true);
        else engine->setRegionMix(selRegId, 1.0f, true);
    } else if (eff >= 0 && slotId >= 0 && slotId <= 4) {
        EffectParams cur = engine->getActiveParams(selRegId, eff);
        EffectParams def = makeDefaultParams(eff);
        setKnobValue(cur, slotId, getKnobValue(def, slotId));
        if (selRegId >= 0) engine->pushUndoSnapshot();
        if (batch && selRegId >= 0) engine->batchUpdateMatchingRegionsParams(multiSelectedIds, eff, cur, slotId == 4);
        else engine->updateRegionParams(selRegId, eff, cur);
    }
}

bool VoxPaintEditor::keyPressed(const juce::KeyPress& key) {
    if (!engine) return false;
    bool cmd = key.getModifiers().isCommandDown();
    bool shift = key.getModifiers().isShiftDown();
    int kc = key.getKeyCode();

    if (kc == juce::KeyPress::spaceKey) { engine->togglePlaying(); repaint(); return true; }
    if (cmd && (kc == 'z' || kc == 'Z')) { if (shift) engine->redo(); else engine->undo(); multiSelectedIds.clear(); repaint(); return true; }
    if (cmd && (kc == 'y' || kc == 'Y')) { engine->redo(); multiSelectedIds.clear(); repaint(); return true; }
    if (cmd && (kc == 'a' || kc == 'A')) {
        multiSelectedIds.clear();
        for (const auto& r : engine->getRegionsSnapshot()) multiSelectedIds.push_back(r.id);
        if (!multiSelectedIds.empty()) engine->setSelectedRegionId(multiSelectedIds.back());
        repaint(); return true;
    }
    if (cmd && (kc == 'c' || kc == 'C')) {
        int sid = engine->getSelectedRegionId();
        PaintRegion pr;
        if (sid >= 0 && engine->getRegionById(sid, pr)) {
            copiedSettings = { true, pr.effectId, pr.params, pr.regionGain, pr.regionMix, pr.fadeInMs, pr.fadeOutMs, pr.parallelBypassChain, pr.killDry };
        }
        return true;
    }
    if (cmd && (kc == 'v' || kc == 'V')) {
        if (copiedSettings.valid) {
            if (multiSelectedIds.size() > 1) {
                for (int id : multiSelectedIds) {
                    engine->applyCopiedSettings(id, copiedSettings.effectId, copiedSettings.params,
                                                copiedSettings.regionGain, copiedSettings.fadeInMs, copiedSettings.fadeOutMs,
                                                copiedSettings.regionMix, copiedSettings.parallelBypassChain, copiedSettings.killDry);
                }
            } else {
                int sid = engine->getSelectedRegionId();
                if (sid >= 0) {
                    engine->applyCopiedSettings(sid, copiedSettings.effectId, copiedSettings.params,
                                                copiedSettings.regionGain, copiedSettings.fadeInMs, copiedSettings.fadeOutMs,
                                                copiedSettings.regionMix, copiedSettings.parallelBypassChain, copiedSettings.killDry);
                }
            }
            activeEffect = copiedSettings.effectId;
            engine->setLiveEffectId(activeEffect);
            repaint();
        }
        return true;
    }
    if (cmd && (kc == 'e' || kc == 'E')) {
        int sid = engine->getSelectedRegionId();
        PaintRegion pr;
        if (sid >= 0 && engine->getRegionById(sid, pr)) {
            double phSec = static_cast<double>(engine->getPlayhead()) / std::max(1.0, engine->getSampleRate());
            double splitT = (phSec > pr.startSec + 0.06 && phSec < pr.endSec - 0.06)
                ? phSec : (0.5 * (pr.startSec + pr.endSec));
            int rightId = engine->splitRegionAt(sid, splitT);
            if (rightId >= 0) multiSelectedIds = { rightId };
            repaint();
        }
        return true;
    }
    if (!cmd && (kc == 'f' || kc == 'F') && engine->getCapturedFrames() > 0) {
        int sid = engine->getSelectedRegionId();
        PaintRegion pr;
        double capDur = std::max(1.0, engine->getCaptureSeconds());
        if (sid >= 0 && engine->getRegionById(sid, pr)) {
            double span = std::max(0.4, pr.endSec - pr.startSec);
            double pad = std::max(0.25, span * 0.45);
            double wantS0 = std::max(0.0, pr.startSec - pad);
            double wantDur = std::clamp(span + pad * 2.0, 0.6, capDur);
            if (std::abs(viewDurSec - wantDur) < 0.08 && std::abs(viewStartSec - wantS0) < 0.08) {
                viewStartSec = 0.0; viewDurSec = std::max(2.0, capDur);
            } else {
                viewStartSec = std::clamp(wantS0, 0.0, std::max(0.0, capDur - wantDur));
                viewDurSec = wantDur;
            }
        } else {
            viewStartSec = 0.0; viewDurSec = std::max(2.0, capDur);
        }
        repaint(); return true;
    }
    if (cmd && (kc == 'd' || kc == 'D')) {
        int sid = engine->getSelectedRegionId();
        if (sid >= 0) {
            int nid = engine->duplicateRegion(sid);
            if (nid >= 0) multiSelectedIds = { nid };
        }
        repaint(); return true;
    }
    if (kc == juce::KeyPress::deleteKey || kc == juce::KeyPress::backspaceKey) {
        if (multiSelectedIds.size() > 1) {
            engine->batchRemoveRegions(multiSelectedIds);
            multiSelectedIds.clear();
        } else {
            int sid = engine->getSelectedRegionId();
            if (sid >= 0) engine->removeRegionById(sid);
            multiSelectedIds.clear();
        }
        repaint(); return true;
    }
    if (!cmd && (kc == juce::KeyPress::leftKey || kc == juce::KeyPress::rightKey) && engine->getCapturedFrames() > 0) {
        double stepSec = 0.010;
        if (!shift) {
            int sn = engine->getSnapMode();
            stepSec = (sn > 0) ? ((60.0 / engine->getBpm()) / snapDivisorForMode(sn))
                               : ((60.0 / engine->getBpm()) * 0.25);
        }
        double dir = (kc == juce::KeyPress::leftKey) ? -1.0 : 1.0;
        std::vector<int> targets = (multiSelectedIds.size() > 1)
            ? multiSelectedIds
            : ((engine->getSelectedRegionId() >= 0) ? std::vector<int>{ engine->getSelectedRegionId() } : std::vector<int>{});
        if (!targets.empty()) {
            engine->nudgeSelectedRegions(targets, dir * stepSec);
            repaint(); return true;
        }
    }
    if (!cmd && (kc == 'b' || kc == 'B')) { processor.setBypassFromUi(!engine->isBypassed()); repaint(); return true; }
    if (!cmd && (kc == 's' || kc == 'S')) { engine->setSnapMode((engine->getSnapMode() + 1) % 4); repaint(); return true; }
    if (!cmd && (kc == 'l' || kc == 'L')) { engine->setLoopPlayback(!engine->isLoopPlayback()); repaint(); return true; }
    if (!cmd && (kc == 'r' || kc == 'R')) {
        if (engine->isAuditionLooping()) {
            engine->stopAudition();
        } else {
            int sid = engine->getSelectedRegionId();
            if (sid >= 0) engine->auditionRegion(sid, true);
        }
        repaint(); return true;
    }
    if (!cmd && (kc == 'm' || kc == 'M')) {
        if (multiSelectedIds.size() > 1) {
            PaintRegion pr; bool anyUnmuted = false;
            for (int id : multiSelectedIds) if (engine->getRegionById(id, pr) && !pr.muted) anyUnmuted = true;
            engine->batchMuteRegions(multiSelectedIds, anyUnmuted);
        } else {
            int sid = engine->getSelectedRegionId();
            if (sid >= 0) engine->toggleRegionMute(sid);
        }
        repaint(); return true;
    }
    if (!cmd && (kc == 'k' || kc == 'K')) {
        if (multiSelectedIds.size() > 1) {
            PaintRegion pr; bool anyUnlocked = false;
            for (int id : multiSelectedIds) if (engine->getRegionById(id, pr) && !pr.locked) anyUnlocked = true;
            engine->batchLockRegions(multiSelectedIds, anyUnlocked);
        } else {
            int sid = engine->getSelectedRegionId();
            if (sid >= 0) engine->toggleRegionLock(sid);
        }
        repaint(); return true;
    }
    return false;
}

void VoxPaintEditor::mouseMove(const juce::MouseEvent& e) {
    auto pt = toLogical(e);
    mouseX = pt.x; mouseY = pt.y;
    updateHoverBtn(mouseX, mouseY);

    hoverTab = -1;
    if (rcCarousel.contains(mouseX, mouseY)) {
        for (int i = 0; i < kNumEffects; ++i) if (rcTabs[i].contains(mouseX, mouseY)) { hoverTab = i; break; }
    }
    hoverPopupIdx = -1;
    if (openPopup != PopupKind::None && rcPopupBox.contains(mouseX, mouseY)) {
        for (size_t i = 0; i < popupItems.size(); ++i) if (popupItems[i].rc.contains(mouseX, mouseY)) { hoverPopupIdx = static_cast<int>(i); break; }
    }

    if (e.mods.isAltDown() && dragMode == DragMode::None && openPopup == PopupKind::None &&
        !showHelpModal && !showSettingsModal && engine && engine->getCapturedFrames() > 0 &&
        !engine->isCapturing() && rcStage.contains(mouseX, mouseY) && !isOverStageControl(mouseX, mouseY)) {
        double nowMs = juce::Time::getMillisecondCounterHiRes();
        if (std::abs(mouseX - lastScrubX) >= 6.0f && (nowMs - lastScrubMs) >= 135.0) {
            lastScrubMs = nowMs;
            lastScrubX = mouseX;
            engine->scrubAtSec(xToSec(mouseX), 0.22);
        }
    }

    updateActiveCursor();
    repaint();
}

void VoxPaintEditor::mouseExit(const juce::MouseEvent&) {
    mouseX = -100.0f; mouseY = -100.0f;
    hoverBtn = 0; hoverTab = -1; hoverPopupIdx = -1;
    brushOsCursorHidden = false;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    repaint();
}

bool VoxPaintEditor::isOverStageControl(float x, float y) const {
    if (rcZoomOut.contains(x, y) || rcZoomIn.contains(x, y) || rcZoomFit.contains(x, y) || rcMeterBox.contains(x, y))
        return true;
    if (rcTimelineScroll.w() > 10.0f &&
        RectF{ rcTimelineScroll.left, rcTimelineScroll.top - 4.0f, rcTimelineScroll.right, rcTimelineScroll.bottom + 4.0f }.contains(x, y))
        return true;
    if (engine && engine->getCapturedFrames() > 0 && engine->getRegionsSnapshot().empty() &&
        (rcSurpriseBtn.contains(x, y) || rcPaintAllBtn.contains(x, y) || rcPaintEndsBtn.contains(x, y)))
        return true;
    for (const auto& ph : pillHits) {
        if (ph.rcPill.contains(x, y) || ph.rcLeftHandle.contains(x, y) || ph.rcRightHandle.contains(x, y) ||
            ph.rcCloseBtn.contains(x, y) || ph.rcFadeInHandle.contains(x, y) || ph.rcFadeOutHandle.contains(x, y)) {
            return true;
        }
    }
    return false;
}

bool VoxPaintEditor::isBrushStageCursor(float x, float y) const {
    if (openPopup != PopupKind::None || showHelpModal || showSettingsModal) return false;
    if (activeEffect < 0) return false;
    if (dragMode == DragMode::PaintNew) return true;
    if (dragMode != DragMode::None) return false;
    if (!rcStage.contains(x, y)) return false;
    return !isOverStageControl(x, y);
}

void VoxPaintEditor::updateActiveCursor() {
    syncWin32CursorSubclass();
    if (isBrushStageCursor(mouseX, mouseY)) {
        brushOsCursorHidden = true;
        setMouseCursor(juce::MouseCursor::NoCursor);
        juce::Desktop::getInstance().getMainMouseSource().forceMouseCursorUpdate();
        return;
    }

    brushOsCursorHidden = false;
    if (rcSig.contains(mouseX, mouseY) || dragMode == DragMode::TapeCurveDrag ||
        (effectiveInspectorEffect() == kTapeStop && rcTapeCurveBox.contains(mouseX, mouseY))) {
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    } else if (dragMode == DragMode::PanView || dragMode == DragMode::ScrollbarDrag ||
               (rcTimelineScroll.w() > 10.0f && RectF{ rcTimelineScroll.left, rcTimelineScroll.top - 4.0f, rcTimelineScroll.right, rcTimelineScroll.bottom + 4.0f }.contains(mouseX, mouseY))) {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    } else {
        bool overHandle = false, overDraggablePill = false;
        for (const auto& ph : pillHits) {
            if (ph.rcLeftHandle.contains(mouseX, mouseY) || ph.rcRightHandle.contains(mouseX, mouseY)) { overHandle = true; break; }
            if (!ph.locked && ph.rcPill.contains(mouseX, mouseY) && !ph.rcCloseBtn.contains(mouseX, mouseY)) { overDraggablePill = true; }
        }
        setMouseCursor(overHandle ? juce::MouseCursor::LeftRightResizeCursor
                                  : (overDraggablePill ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor));
    }
}

void VoxPaintEditor::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    if (!engine) return;
    auto pt = toLogical(e);
    float x = pt.x, y = pt.y;
    mouseX = x; mouseY = y;
    downMouseX = x; downMouseY = y;
    dragOutTriggered = false;
    updateHoverBtn(x, y);
    pressedBtn = hoverBtn;

    if (e.mods.isPopupMenu()) {
        pressedBtn = 0;
        if (rcCapture.contains(x, y)) {
            bool stopping = engine->isCapturing();
            engine->toggleCapture();
            viewStartSec = 0.0;
            if (stopping) viewDurSec = std::max(2.0, engine->getCaptureSeconds());
            repaint(); return;
        }
        if (rcPlay.contains(x, y)) { engine->setWithSongMode(!engine->isWithSongMode()); repaint(); return; }
        if (rcBypassBtn.contains(x, y)) { processor.setBypassFromUi(!engine->isBypassed()); repaint(); return; }
        if (rcDragOut.contains(x, y)) { triggerExportToFolder(); repaint(); return; }
        if (rcVibeBtn.contains(x, y)) {
            openPopup = (openPopup == PopupKind::GenreStyle) ? PopupKind::None : PopupKind::GenreStyle;
            buildPopupItems(openPopup, std::max(0, activeEffect), EffectParams{});
            updateActiveCursor(); repaint(); return;
        }
        if (rcStage.contains(x, y)) {
            double s = xToSec(x);
            contextClickSec = s;
            auto regs = engine->getRegionsSnapshot();
            int hitId = -1;
            for (const auto& ph : pillHits) if (ph.rcPill.contains(x, y)) { hitId = ph.regionId; break; }
            if (hitId < 0) {
                for (size_t i = regs.size(); i-- > 0;) {
                    if (s >= regs[i].startSec && s <= regs[i].endSec) { hitId = regs[i].id; break; }
                }
            }
            if (hitId >= 0) {
                if (e.mods.isShiftDown()) {
                    engine->removeRegionById(hitId);
                    multiSelectedIds.clear();
                } else {
                    engine->setSelectedRegionId(hitId);
                    multiSelectedIds = { hitId };
                    PaintRegion pr;
                    int rEff = std::max(0, activeEffect);
                    if (engine->getRegionById(hitId, pr)) { rEff = pr.effectId; activeEffect = pr.effectId; }
                    contextRegionId = hitId;
                    openPopup = PopupKind::RegionMenu;
                    buildPopupItems(openPopup, rEff, EffectParams{});
                    updateActiveCursor();
                }
                repaint(); return;
            } else {
                openPopup = PopupKind::StageMenu;
                buildPopupItems(openPopup, std::max(0, activeEffect), EffectParams{});
                updateActiveCursor();
                repaint(); return;
            }
        }
        return;
    }

    if (openPopup != PopupKind::None) {
        if (rcPopupBox.contains(x, y)) {
            for (const auto& pi : popupItems) if (pi.rc.contains(x, y)) { applyPopupSelection(pi.index); repaint(); return; }
            return;
        }
        openPopup = PopupKind::None;
        popupItems.clear();
    }

    if (showSettingsModal) {
        RectF box{ kUiWidth * 0.5f - 205.0f, kUiHeight * 0.5f - 278.0f, kUiWidth * 0.5f + 205.0f, kUiHeight * 0.5f + 278.0f };
        if (box.contains(x, y)) {
            int rIdx = static_cast<int>(std::floor((y - (box.top + 38.0f)) / 24.0f));
            if (rIdx == 0)      engine->setHostSyncBpm(!engine->isHostSyncBpm());
            else if (rIdx == 1) engine->setLoopPlayback(!engine->isLoopPlayback());
            else if (rIdx == 2) engine->setWithSongMode(!engine->isWithSongMode());
            else if (rIdx == 3) engine->setFollowHostTransport(!engine->isFollowHostTransport());
            else if (rIdx == 4) engine->setExportMode((engine->getExportMode() + 1) % 3);
            else if (rIdx == 5) engine->setExport24Bit(!engine->isExport24Bit());
            else if (rIdx == 6) engine->setSnapMode((engine->getSnapMode() + 1) % 4);
            else if (rIdx == 7) {
                float curD = engine->getAutoDuckAmount();
                float nextD = (curD < 0.1f) ? 0.35f : ((curD < 0.5f) ? 0.65f : ((curD < 0.8f) ? 0.90f : 0.0f));
                engine->setAutoDuckAmount(nextD);
                engine->renderAllLanes();
            } else if (rIdx == 8) {
                float curG = engine->getSmartGateAmount();
                float nextG = (curG < 0.1f) ? 0.25f : ((curG < 0.4f) ? 0.55f : ((curG < 0.7f) ? 0.85f : 0.0f));
                engine->setSmartGateAmount(nextG);
                engine->renderAllLanes();
            } else if (rIdx == 9) {
                float curB = engine->getDeBreathAmount();
                float nextB = (curB < 0.1f) ? 0.35f : ((curB < 0.5f) ? 0.65f : ((curB < 0.8f) ? 0.90f : 0.0f));
                engine->setDeBreathAmount(nextB);
                engine->renderAllLanes();
            } else if (rIdx == 10) {
                engine->setPumpMode((engine->getPumpMode() + 1) % 4);
            } else if (rIdx == 11) {
                engine->setLimiterEnabled(!engine->isLimiterEnabled());
            } else if (rIdx == 12) {
                engine->setChainOverlapFx(!engine->isChainOverlapFx());
                engine->renderAllLanes();
            } else if (rIdx == 13) {
                engine->setAutoCaptureOnPlay(!engine->isAutoCaptureOnPlay());
            } else if (rIdx == 14) {
                engine->setPresetGenre((engine->getPresetGenre() + 1) % 6);
            } else if (rIdx == 15) {
                engine->setWetLowCut(!engine->isWetLowCut());
                engine->renderAllLanes();
            } else if (rIdx == 16) {
                engine->setAutoGainMatch(!engine->isAutoGainMatch());
                engine->renderAllLanes();
            } else if (rIdx == 17) {
                if (engine->normalizeCapture()) {
                    cachedWordBounds = engine->getWordBoundsSnapshot();
                    cachedWordsFrames = engine->getCapturedFrames();
                }
            } else if (rIdx == 18) {
                if (engine->saveUserDefaults()) defaultSavedFlash = 1.8f;
            }
        } else {
            showSettingsModal = false;
        }
        repaint(); return;
    }
    if (showHelpModal) { showHelpModal = false; repaint(); return; }

    if (rcSig.contains(x, y)) {
        juce::URL("https://t.me/AudioWavePro").launchInDefaultBrowser();
        return;
    }

    if (rcSongModeBtn.contains(x, y)) {
        bool wantSong = (x >= rcSongModeBtn.left + rcSongModeBtn.w() * 0.41f);
        if (wantSong == engine->isWithSongMode()) wantSong = !wantSong;
        engine->setWithSongMode(wantSong);
        repaint(); return;
    }
    if (rcSnapBtn.contains(x, y))   { engine->setSnapMode((engine->getSnapMode() + 1) % 4); repaint(); return; }
    if (rcVibeBtn.contains(x, y)) {
        engine->applyRandomSongPreset();
        viewStartSec = 0.0; viewDurSec = std::max(2.0, engine->getCaptureSeconds());
        PaintRegion pr;
        if (engine->getRegionById(engine->getSelectedRegionId(), pr)) {
            activeEffect = pr.effectId;
            if (rcTabs[activeEffect].left < rcCarousel.left - 4.0f) tabTarget = std::max(0.0f, tabTarget - (rcCarousel.left - rcTabs[activeEffect].left + 8.0f));
            else if (rcTabs[activeEffect].right > rcCarousel.right + 4.0f) tabTarget = std::min(maxTabScroll, tabTarget + (rcTabs[activeEffect].right - rcCarousel.right + 8.0f));
        }
        repaint(); return;
    }
    if (rcBypassBtn.contains(x, y)) {
        if (engine->isBypassed()) {
            processor.setBypassFromUi(false);
        } else {
            processor.toggleCompareSlotFromUi();
            PaintRegion pr;
            if (engine->getRegionById(engine->getSelectedRegionId(), pr)) {
                activeEffect = pr.effectId;
                engine->setLiveEffectId(activeEffect);
            }
        }
        repaint(); return;
    }
    if (rcUndo.contains(x, y))      { engine->undo(); repaint(); return; }
    if (rcRedo.contains(x, y))      { engine->redo(); repaint(); return; }
    if (rcClear.contains(x, y))     { engine->clearAll(); if (activeEffect < 0) activeEffect = kBackverb; repaint(); return; }
    if (rcHelp.contains(x, y))      { showHelpModal = !showHelpModal; repaint(); return; }
    if (rcSettings.contains(x, y))  { showSettingsModal = !showSettingsModal; repaint(); return; }
    if (rcBpm.contains(x, y)) {
        dragMode = DragMode::BpmDrag;
        knobStartY = y;
        bpmStartVal = engine->getBpm();
        return;
    }
    if (rcWetPill.contains(x, y)) {
        dragMode = DragMode::MasterWetDrag;
        float nv = std::clamp((x - rcWetPill.left) / std::max(1.0f, rcWetPill.w()), 0.0f, 1.0f);
        processor.setWetMixFromUi(nv);
        repaint(); return;
    }
    if (rcOutPill.contains(x, y)) {
        dragMode = DragMode::MasterOutDrag;
        float nv = std::clamp((x - rcOutPill.left) / std::max(1.0f, rcOutPill.w()), 0.0f, 1.0f);
        processor.setOutTrimNormFromUi(nv);
        repaint(); return;
    }
    if (rcTonePill.contains(x, y)) {
        dragMode = DragMode::MasterToneDrag;
        float nv = std::clamp((x - rcTonePill.left) / std::max(1.0f, rcTonePill.w()), 0.0f, 1.0f);
        processor.setMacroToneFromUi(nv * 2.0f - 1.0f);
        repaint(); return;
    }
    if (rcWidthPill.contains(x, y)) {
        dragMode = DragMode::MasterWidthDrag;
        float nv = std::clamp((x - rcWidthPill.left) / std::max(1.0f, rcWidthPill.w()), 0.0f, 1.0f);
        processor.setWetWidthNormFromUi(nv);
        repaint(); return;
    }

    if (rcCapture.contains(x, y)) {
        bool stopping = engine->isCapturing();
        engine->toggleListen(true);
        viewStartSec = 0.0;
        if (stopping) viewDurSec = std::max(2.0, engine->getCaptureSeconds());
        repaint(); return;
    }
    if (rcPlay.contains(x, y)) { engine->togglePlaying(); repaint(); return; }
    if (rcDragOut.contains(x, y)) { return; }

    if (tabScroll > 2.0f && rcScrollLeft.contains(x, y)) {
        tabTarget = std::max(0.0f, tabTarget - carouselStepPx); repaint(); return;
    }
    if (tabScroll < maxTabScroll - 2.0f && rcScrollRight.contains(x, y)) {
        tabTarget = std::min(maxTabScroll, tabTarget + carouselStepPx); repaint(); return;
    }
    auto matchesFilterDown = [&](int eId) -> bool {
        if (activeFilter == 0) return true;
        if (activeFilter == 1) return engine->isEffectFavorite(eId);
        return kEffectCategory[eId] == (activeFilter - 1);
    };
    for (int f = 0; f < 6; ++f) {
        if (rcFilterBtns[f].contains(x, y)) {
            activeFilter = f;
            tabTarget = 0.0f;
            if (activeFilter != 0 && (activeEffect < 0 || !matchesFilterDown(activeEffect))) {
                for (int i = 0; i < kNumEffects; ++i) {
                    if (matchesFilterDown(i)) {
                        activeEffect = i;
                        engine->setLiveEffectId(activeEffect);
                        break;
                    }
                }
            }
            updateLayout();
            repaint(); return;
        }
    }
    if (rcCarousel.contains(x, y)) {
        for (int i = 0; i < kNumEffects; ++i) {
            if (rcTabStars[i].contains(x, y)) {
                engine->toggleEffectFavorite(i);
                updateLayout();
                repaint(); return;
            }
            if (rcTabs[i].contains(x, y)) { selectEffectTab(i); repaint(); return; }
        }
        return;
    }
    for (int i = 0; i < kNumEffects; ++i) {
        if (rcCarouselDots[i].contains(x, y)) {
            if (!matchesFilterDown(i)) activeFilter = 0;
            selectEffectTab(i);
            updateLayout();
            if (rcTabs[i].left < rcCarousel.left + 2.0f) tabTarget = std::max(0.0f, tabTarget - (rcCarousel.left - rcTabs[i].left + 12.0f));
            else if (rcTabs[i].right > rcCarousel.right - 2.0f) tabTarget = std::min(maxTabScroll, tabTarget + (rcTabs[i].right - rcCarousel.right + 12.0f));
            repaint(); return;
        }
    }

    if (rcZoomOut.contains(x, y) && engine->getCapturedFrames() > 0) {
        double capDur = std::max(1.0, engine->getCaptureSeconds());
        viewDurSec = std::clamp(viewDurSec * 1.35, 0.6, capDur);
        viewStartSec = std::clamp(viewStartSec, 0.0, std::max(0.0, capDur - viewDurSec));
        repaint(); return;
    }
    if (rcZoomIn.contains(x, y) && engine->getCapturedFrames() > 0) {
        double mid = viewStartSec + viewDurSec * 0.5;
        viewDurSec = std::max(0.6, viewDurSec * 0.72);
        viewStartSec = std::max(0.0, mid - viewDurSec * 0.5);
        repaint(); return;
    }
    if (rcZoomFit.contains(x, y) && engine->getCapturedFrames() > 0) {
        viewStartSec = 0.0; viewDurSec = std::max(2.0, engine->getCaptureSeconds());
        repaint(); return;
    }

    if (rcStage.contains(x, y)) {
        if (rcMeterBox.contains(x, y)) { engine->resetClip(); repaint(); return; }
        if (e.mods.isMiddleButtonDown() && engine->getCapturedFrames() > 0) {
            dragMode = DragMode::PanView;
            dragAnchorSec = viewStartSec;
            downMouseX = x;
            updateActiveCursor();
            return;
        }
        if (rcTimelineScroll.w() > 10.0f &&
            RectF{ rcTimelineScroll.left, rcTimelineScroll.top - 4.0f, rcTimelineScroll.right, rcTimelineScroll.bottom + 1.5f }.contains(x, y)) {
            dragMode = DragMode::ScrollbarDrag;
            double capDur = std::max(0.5, engine->getCaptureSeconds());
            double frac = std::clamp((x - rcTimelineScroll.left) / std::max(1.0f, rcTimelineScroll.w()), 0.0f, 1.0f);
            if (viewDurSec < capDur - 0.05) {
                viewStartSec = std::clamp(frac * capDur - viewDurSec * 0.5, 0.0, std::max(0.0, capDur - viewDurSec));
            } else {
                engine->setPlayheadSec(frac * capDur);
            }
            updateActiveCursor();
            repaint();
            return;
        }
        if (engine->getCapturedFrames() > 0 && engine->getRegionsSnapshot().empty()) {
            if (rcSurpriseBtn.contains(x, y)) {
                engine->applySongPreset(0);
                viewStartSec = 0.0; viewDurSec = std::max(2.0, engine->getCaptureSeconds());
                repaint(); return;
            }
            if (rcPaintAllBtn.contains(x, y) && activeEffect >= 0) {
                engine->applyEffectToAllWords(activeEffect);
                repaint(); return;
            }
            if (rcPaintEndsBtn.contains(x, y) && activeEffect >= 0) {
                engine->applyEffectToPhraseEnds(activeEffect);
                repaint(); return;
            }
        }
        for (size_t i = pillHits.size(); i-- > 0;) {
            const auto& ph = pillHits[i];
            if (ph.rcFadeInHandle.w() > 0.0f && ph.rcFadeInHandle.contains(x, y)) {
                PaintRegion rg;
                if (engine->getRegionById(ph.regionId, rg)) {
                    engine->pushUndoSnapshot();
                    dragMode = DragMode::FadeIn; dragRegionId = ph.regionId;
                    origStartSec = rg.startSec; origEndSec = rg.endSec;
                    origFadeInMs = rg.fadeInMs; origFadeOutMs = rg.fadeOutMs;
                    return;
                }
            }
            if (ph.rcFadeOutHandle.w() > 0.0f && ph.rcFadeOutHandle.contains(x, y)) {
                PaintRegion rg;
                if (engine->getRegionById(ph.regionId, rg)) {
                    engine->pushUndoSnapshot();
                    dragMode = DragMode::FadeOut; dragRegionId = ph.regionId;
                    origStartSec = rg.startSec; origEndSec = rg.endSec;
                    origFadeInMs = rg.fadeInMs; origFadeOutMs = rg.fadeOutMs;
                    return;
                }
            }
            if (ph.rcCloseBtn.w() > 0.0f && ph.rcCloseBtn.contains(x, y)) { engine->removeRegionById(ph.regionId); repaint(); return; }
            if (ph.rcLeftHandle.w() > 0.0f && ph.rcLeftHandle.contains(x, y)) {
                PaintRegion rg;
                if (engine->getRegionById(ph.regionId, rg)) {
                    engine->pushUndoSnapshot();
                    dragMode = DragMode::ResizeLeft; dragRegionId = ph.regionId;
                    origStartSec = rg.startSec; origEndSec = rg.endSec;
                    return;
                }
            }
            if (ph.rcRightHandle.w() > 0.0f && ph.rcRightHandle.contains(x, y)) {
                PaintRegion rg;
                if (engine->getRegionById(ph.regionId, rg)) {
                    engine->pushUndoSnapshot();
                    dragMode = DragMode::ResizeRight; dragRegionId = ph.regionId;
                    origStartSec = rg.startSec; origEndSec = rg.endSec;
                    return;
                }
            }
            if (ph.rcPill.contains(x, y)) {
                if (e.mods.isShiftDown()) {
                    auto it = std::find(multiSelectedIds.begin(), multiSelectedIds.end(), ph.regionId);
                    if (it != multiSelectedIds.end()) multiSelectedIds.erase(it);
                    else multiSelectedIds.push_back(ph.regionId);
                } else if (std::find(multiSelectedIds.begin(), multiSelectedIds.end(), ph.regionId) == multiSelectedIds.end()) {
                    multiSelectedIds = { ph.regionId };
                }
                engine->setSelectedRegionId(ph.regionId);
                PaintRegion rg;
                if (engine->getRegionById(ph.regionId, rg)) {
                    activeEffect = rg.effectId;
                    engine->setLiveEffectId(activeEffect);
                    if (!e.mods.isShiftDown() && !rg.locked) {
                        dragMode = DragMode::MoveRegion;
                        dragRegionId = ph.regionId;
                        origStartSec = rg.startSec;
                        origEndSec = rg.endSec;
                        dragAnchorSec = xToSec(x);
                        altDragClonePending = e.mods.isAltDown();
                        moveUndoPushed = false;
                        dragGroupStarts.clear();
                        for (int mid : multiSelectedIds) {
                            PaintRegion mr;
                            if (engine->getRegionById(mid, mr) && !mr.locked) {
                                dragGroupStarts.emplace_back(mid, mr.startSec);
                            }
                        }
                    }
                }
                repaint(); return;
            }
        }
        if (y <= rcStage.top + 31.0f) {
            double ls0 = 0.0, ls1 = 0.0;
            bool isAudL = false;
            if (engine->getAuditionSpanSec(ls0, ls1, isAudL) && isAudL) {
                float lx0 = std::clamp(secToX(ls0), rcStage.left + 8.0f, rcStage.right - 8.0f);
                float lx1 = std::clamp(secToX(ls1), rcStage.left + 8.0f, rcStage.right - 8.0f);
                if (x >= lx0 - 4.0f && x <= lx1 + 4.0f) {
                    engine->stopAudition();
                    repaint(); return;
                }
            }
            dragMode = DragMode::ScrubPlayhead;
            engine->setPlayheadSec(xToSec(x));
            repaint(); return;
        }
        double cSec = xToSec(x);
        if (activeEffect < 0) {
            auto regs = engine->getRegionsSnapshot();
            for (size_t i = regs.size(); i-- > 0;) {
                if (cSec >= regs[i].startSec && cSec <= regs[i].endSec) {
                    engine->setSelectedRegionId(regs[i].id);
                    activeEffect = regs[i].effectId;
                    engine->setLiveEffectId(activeEffect);
                    repaint(); return;
                }
            }
            engine->setSelectedRegionId(-1); repaint(); return;
        }
        if (engine->getCapturedFrames() > 0 && activeEffect >= 0) {
            usedOnce = true;
            dragMode = DragMode::PaintNew;
            dragAnchorSec = (!e.mods.isAltDown() && engine->getSnapMode() > 0) ? engine->quantizeSec(cSec) : cSec;
            dragCurSec = dragAnchorSec;
            lastDragX = x;
        }
        updateActiveCursor();
        repaint(); return;
    }

    int selRegId = engine->getSelectedRegionId();
    int eff = effectiveInspectorEffect();
    if (eff >= 0 && rcInspector.contains(x, y)) {
        if (rcMoreBtn.contains(x, y)) {
            EffectParams ep = engine->getActiveParams(selRegId, eff);
            openPopup = (openPopup == PopupKind::MorePresets) ? PopupKind::None : PopupKind::MorePresets;
            buildPopupItems(openPopup, eff, ep);
            repaint(); return;
        }
        if (rcMuteBtn.contains(x, y) && selRegId >= 0) {
            if (multiSelectedIds.size() > 1) {
                PaintRegion pr; bool anyUnmuted = false;
                for (int id : multiSelectedIds) if (engine->getRegionById(id, pr) && !pr.muted) anyUnmuted = true;
                engine->batchMuteRegions(multiSelectedIds, anyUnmuted);
            } else engine->toggleRegionMute(selRegId);
            repaint(); return;
        }
        if (rcLockBtn.contains(x, y) && selRegId >= 0) {
            if (multiSelectedIds.size() > 1) {
                PaintRegion pr; bool anyUnlocked = false;
                for (int id : multiSelectedIds) if (engine->getRegionById(id, pr) && !pr.locked) anyUnlocked = true;
                engine->batchLockRegions(multiSelectedIds, anyUnlocked);
            } else engine->toggleRegionLock(selRegId);
            repaint(); return;
        }
        if (rcWetBtn.contains(x, y) && selRegId >= 0) {
            if (multiSelectedIds.size() > 1) {
                PaintRegion pr; bool anyDry = false;
                for (int id : multiSelectedIds) if (engine->getRegionById(id, pr) && !pr.killDry) anyDry = true;
                for (int id : multiSelectedIds) engine->setRegionKillDry(id, anyDry, false);
                engine->renderAllLanes();
            } else engine->toggleRegionKillDry(selRegId);
            repaint(); return;
        }
        if (rcHearBtn.contains(x, y) && selRegId >= 0) { engine->auditionRegion(selRegId); repaint(); return; }
        if (rcDupBtn.contains(x, y) && selRegId >= 0)  {
            int nid = engine->duplicateRegion(selRegId);
            if (nid >= 0) multiSelectedIds = { nid };
            repaint(); return;
        }
        if (rcDelBtn.contains(x, y) && selRegId >= 0)  {
            if (multiSelectedIds.size() > 1) engine->batchRemoveRegions(multiSelectedIds);
            else engine->removeRegionById(selRegId);
            multiSelectedIds.clear();
            repaint(); return;
        }

        if (eff == kTapeStop && rcTapeCurveBox.contains(x, y)) {
            EffectParams ep = engine->getActiveParams(selRegId, eff);
            if (e.mods.isCommandDown()) {
                EffectParams def = makeDefaultParams(kTapeStop);
                ep.dropB = def.dropB; ep.knob1 = def.knob1; ep.knob4 = def.knob4;
                if (selRegId >= 0) engine->pushUndoSnapshot();
                engine->updateRegionParams(selRegId, eff, ep);
                repaint(); return;
            }
            auto pts = getTapeCurveHandlePoints(rcTapeCurveBox, ep);
            int bestH = 1;
            float bestD = 1e9f;
            for (int hi = 0; hi < 3; ++hi) {
                float d = std::hypot(x - pts[static_cast<size_t>(hi)].x, y - pts[static_cast<size_t>(hi)].y);
                if (d < bestD) { bestD = d; bestH = hi; }
            }
            dragMode = DragMode::TapeCurveDrag;
            dragTapeHandle = bestH;
            if (selRegId >= 0) engine->pushUndoSnapshot();
            mouseDrag(e);
            return;
        }

        for (const auto& s : inspSlots) {
            if (s.rc.contains(x, y)) {
                EffectParams ep = engine->getActiveParams(selRegId, eff);
                if (s.isDropdown) {
                    PopupKind pk = (s.slotId == 0) ? PopupKind::DropA : PopupKind::DropB;
                    openPopup = (openPopup == pk) ? PopupKind::None : pk;
                    buildPopupItems(openPopup, eff, ep);
                    repaint(); return;
                } else {
                    if (e.mods.isCommandDown()) {
                        resetInspectorKnobSlot(s.slotId);
                        repaint(); return;
                    }
                    dragMode = DragMode::Knob;
                    activeKnobSlot = s.slotId;
                    knobStartY = y;
                    if (s.slotId == 5 && selRegId >= 0) {
                        PaintRegion pr;
                        knobStartVal = engine->getRegionById(selRegId, pr) ? std::clamp(pr.regionGain / 1.5f, 0.0f, 1.0f) : 0.667f;
                        engine->pushUndoSnapshot();
                    } else if (s.slotId == 6 && selRegId >= 0) {
                        PaintRegion pr;
                        knobStartVal = engine->getRegionById(selRegId, pr) ? std::clamp(pr.regionMix, 0.0f, 1.0f) : 1.0f;
                        engine->pushUndoSnapshot();
                    } else {
                        knobStartVal = getKnobValue(ep, s.slotId);
                        if (selRegId >= 0) engine->pushUndoSnapshot();
                    }
                    return;
                }
            }
        }
    }
}

void VoxPaintEditor::mouseDrag(const juce::MouseEvent& e) {
    if (!engine) return;
    auto pt = toLogical(e);
    mouseX = pt.x; mouseY = pt.y;

    if (pressedBtn == 5 && !dragOutTriggered && std::hypot(mouseX - downMouseX, mouseY - downMouseY) > 4.0f) {
        dragOutTriggered = true;
        triggerDragOut(e.mods.isShiftDown());
        pressedBtn = 0;
        return;
    }

    if (dragMode == DragMode::BpmDrag) {
        engine->setHostSyncBpm(false);
        engine->setBpm(bpmStartVal + (knobStartY - mouseY) * 0.45);
    } else if (dragMode == DragMode::MasterWetDrag) {
        processor.setWetMixFromUi((mouseX - rcWetPill.left) / std::max(1.0f, rcWetPill.w()));
    } else if (dragMode == DragMode::MasterOutDrag) {
        processor.setOutTrimNormFromUi((mouseX - rcOutPill.left) / std::max(1.0f, rcOutPill.w()));
    } else if (dragMode == DragMode::MasterToneDrag) {
        float nv = std::clamp((mouseX - rcTonePill.left) / std::max(1.0f, rcTonePill.w()), 0.0f, 1.0f);
        processor.setMacroToneFromUi(nv * 2.0f - 1.0f);
    } else if (dragMode == DragMode::MasterWidthDrag) {
        float nv = std::clamp((mouseX - rcWidthPill.left) / std::max(1.0f, rcWidthPill.w()), 0.0f, 1.0f);
        processor.setWetWidthNormFromUi(nv);
    } else if (dragMode == DragMode::Knob && activeKnobSlot >= 0) {
        float nv = std::clamp(knobStartVal + (knobStartY - mouseY) / 105.0f, 0.0f, 1.0f);
        int selRegId = engine->getSelectedRegionId();
        int eff = effectiveInspectorEffect();
        bool batch = (multiSelectedIds.size() > 1);
        if (activeKnobSlot == 5 && selRegId >= 0) {
            if (batch) engine->batchSetRegionGain(multiSelectedIds, nv * 1.5f, true, true);
            else engine->setRegionGain(selRegId, nv * 1.5f, true, true);
        } else if (activeKnobSlot == 6 && selRegId >= 0) {
            if (batch) engine->batchSetRegionMix(multiSelectedIds, nv, true, true);
            else engine->setRegionMix(selRegId, nv, true, true);
        } else if (eff >= 0) {
            auto p = engine->getActiveParams(selRegId, eff);
            setKnobValue(p, activeKnobSlot, nv);
            if (batch && selRegId >= 0) engine->batchUpdateMatchingRegionsParams(multiSelectedIds, eff, p, activeKnobSlot == 4, true);
            else engine->updateRegionParams(selRegId, eff, p, true);
        }
    } else if (dragMode == DragMode::TapeCurveDrag && dragTapeHandle >= 0) {
        int selRegId = engine->getSelectedRegionId();
        if (effectiveInspectorEffect() == kTapeStop) {
            float px0 = 0, py0 = 0, pw = 0, ph = 0;
            computeTapeCurvePlotBounds(rcTapeCurveBox, px0, py0, pw, ph);
            EffectParams p = engine->getActiveParams(selRegId, kTapeStop);
            if (dragTapeHandle == 0) {
                float u = std::clamp((mouseX - px0) / pw, 0.0f, 0.42f);
                p.dropB = static_cast<int>(std::round(u * 100.0f));
            } else if (dragTapeHandle == 1) {
                p.knob1 = std::clamp(1.0f - (mouseY - py0) / ph, 0.04f, 0.96f);
            } else if (dragTapeHandle == 2) {
                float spd = std::clamp(1.0f - (mouseY - py0) / ph, 0.0f, 0.42f);
                p.knob4 = std::clamp(spd / 0.42f, 0.0f, 1.0f);
            }
            if (multiSelectedIds.size() > 1 && selRegId >= 0) {
                engine->batchUpdateMatchingRegionsParams(multiSelectedIds, kTapeStop, p, false, true);
            } else {
                engine->updateRegionParams(selRegId, kTapeStop, p, true);
            }
        }
    } else if (dragMode == DragMode::MoveRegion && dragRegionId >= 0) {
        if (std::abs(mouseX - downMouseX) > 3.0f) {
            if (altDragClonePending) {
                int newId = engine->duplicateRegionAt(dragRegionId, origStartSec);
                altDragClonePending = false;
                if (newId >= 0) {
                    dragRegionId = newId;
                    multiSelectedIds = { newId };
                    dragGroupStarts = { { newId, origStartSec } };
                    moveUndoPushed = true;
                }
            } else if (!moveUndoPushed) {
                engine->pushUndoSnapshot();
                moveUndoPushed = true;
            }
            double delta = xToSec(mouseX) - dragAnchorSec;
            double targetStart = origStartSec + delta;
            if (!e.mods.isAltDown() && engine->getSnapMode() > 0) targetStart = engine->quantizeSec(targetStart);
            double snappedDelta = targetStart - origStartSec;
            if (dragGroupStarts.size() > 1) {
                std::vector<std::pair<int, double>> targets;
                targets.reserve(dragGroupStarts.size());
                for (const auto& gs : dragGroupStarts) targets.emplace_back(gs.first, gs.second + snappedDelta);
                engine->moveRegionGroup(targets, true, true);
            } else {
                engine->moveRegion(dragRegionId, targetStart, true, true);
            }
        }
    } else if (dragMode == DragMode::PaintNew && activeEffect >= 0) {
        double rawS = xToSec(mouseX);
        dragCurSec = (!e.mods.isAltDown() && engine->getSnapMode() > 0) ? engine->quantizeSec(rawS) : rawS;
        float dragDist = (lastDragX < 0) ? 0.0f : std::abs(mouseX - lastDragX);
        lastDragX = mouseX;
        float midY = rcStage.top + rcStage.h() * 0.47f;
        float maxAmp = (rcStage.h() - 90.0f) * 0.46f;
        if (dragDist > 0.5f && (std::rand() % 10) < 6) spawnDust(mouseX, midY, kEffectMeta[activeEffect].colorRGB, maxAmp * 1.1f);
        if (dragDist > 5.0f) spawnSplash(mouseX, midY, kEffectMeta[activeEffect].colorRGB, maxAmp * 0.9f, 2);
    } else if (dragMode == DragMode::ResizeLeft && dragRegionId >= 0) {
        double rawS = xToSec(mouseX);
        if (!e.mods.isAltDown() && engine->getSnapMode() > 0) rawS = engine->quantizeSec(rawS);
        engine->resizeRegion(dragRegionId, std::min(rawS, origEndSec - 0.05), origEndSec, true, true);
    } else if (dragMode == DragMode::ResizeRight && dragRegionId >= 0) {
        double rawS = xToSec(mouseX);
        if (!e.mods.isAltDown() && engine->getSnapMode() > 0) rawS = engine->quantizeSec(rawS);
        engine->resizeRegion(dragRegionId, origStartSec, std::max(rawS, origStartSec + 0.05), true, true);
    } else if (dragMode == DragMode::FadeIn && dragRegionId >= 0) {
        engine->resizeRegionFades(dragRegionId, std::max(2.0f, static_cast<float>((xToSec(mouseX) - origStartSec) * 1000.0)), origFadeOutMs, true, true);
    } else if (dragMode == DragMode::FadeOut && dragRegionId >= 0) {
        engine->resizeRegionFades(dragRegionId, origFadeInMs, std::max(2.0f, static_cast<float>((origEndSec - xToSec(mouseX)) * 1000.0)), true, true);
    } else if (dragMode == DragMode::ScrubPlayhead) {
        engine->setPlayheadSec(xToSec(mouseX));
    } else if (dragMode == DragMode::PanView) {
        double capDur = std::max(0.5, engine->getCaptureSeconds());
        double deltaSec = (static_cast<double>(downMouseX - mouseX) / std::max(1.0f, rcStage.w())) * viewDurSec;
        viewStartSec = std::clamp(dragAnchorSec + deltaSec, 0.0, std::max(0.0, capDur - viewDurSec));
    } else if (dragMode == DragMode::ScrollbarDrag) {
        double capDur = std::max(0.5, engine->getCaptureSeconds());
        double frac = std::clamp((mouseX - rcTimelineScroll.left) / std::max(1.0f, rcTimelineScroll.w()), 0.0f, 1.0f);
        if (viewDurSec < capDur - 0.05) {
            viewStartSec = std::clamp(frac * capDur - viewDurSec * 0.5, 0.0, std::max(0.0, capDur - viewDurSec));
        } else {
            engine->setPlayheadSec(frac * capDur);
        }
    }
    updateActiveCursor();
    repaint();
}

void VoxPaintEditor::mouseUp(const juce::MouseEvent& e) {
    if (!engine) return;
    auto pt = toLogical(e);
    float upX = pt.x;

    if (!e.mods.isPopupMenu() && pressedBtn == 5 && !dragOutTriggered && rcDragOut.contains(upX, pt.y) && !engine->getRegionsSnapshot().empty()) {
        triggerDragOut(e.mods.isShiftDown());
    }

    DragMode finishedMode = dragMode;
    int finishedRegion = dragRegionId;
    int finishedKnob = activeKnobSlot;
    bool moved = moveUndoPushed;
    dragMode = DragMode::None;
    dragRegionId = -1;
    dragGroupStarts.clear();
    activeKnobSlot = -1;
    dragTapeHandle = -1;
    altDragClonePending = false;
    moveUndoPushed = false;
    pressedBtn = 0;
    lastDragX = -1.0f;
    if (finishedMode == DragMode::MoveRegion && !moved && !e.mods.isShiftDown() && finishedRegion >= 0 && multiSelectedIds.size() > 1) {
        multiSelectedIds = { finishedRegion };
    }

    if (finishedMode == DragMode::PaintNew && activeEffect >= 0) {
        float dragPx = std::abs(upX - downMouseX);
        double s0 = 0.0, s1 = 0.0;
        if (dragPx <= 6.0f) {
            double clickSec = dragAnchorSec;
            auto regs = engine->getRegionsSnapshot();
            bool selectedExisting = false;
            for (size_t i = regs.size(); i-- > 0;) {
                if (clickSec >= regs[i].startSec && clickSec <= regs[i].endSec && regs[i].effectId == activeEffect) {
                    engine->setSelectedRegionId(regs[i].id);
                    selectedExisting = true;
                    break;
                }
            }
            if (!selectedExisting && engine->detectWordBounds(clickSec, s0, s1)) {
                int nid = engine->addRegion(activeEffect, s0, s1);
                if (nid >= 0) multiSelectedIds = { nid };
                float midY = rcStage.top + rcStage.h() * 0.47f;
                float maxAmp = (rcStage.h() - 90.0f) * 0.46f;
                spawnSplash(secToX(0.5 * (s0 + s1)), midY, kEffectMeta[activeEffect].colorRGB, maxAmp * 1.1f, 7);
                hitFlash = 1.0f;
                hitFlashX = secToX(clickSec);
                hitFlashCol = kEffectMeta[activeEffect].colorRGB;
            }
        } else {
            double aS = dragAnchorSec, cS = dragCurSec;
            if (!e.mods.isAltDown() && engine->getSnapMode() > 0) {
                aS = engine->quantizeSec(aS);
                cS = engine->quantizeSec(cS);
            }
            s0 = std::min(aS, cS);
            s1 = std::max(aS, cS);
            if (s1 - s0 > 0.03) {
                int nid = engine->addRegion(activeEffect, s0, s1);
                if (nid >= 0) multiSelectedIds = { nid };
                float midY = rcStage.top + rcStage.h() * 0.47f;
                float maxAmp = (rcStage.h() - 90.0f) * 0.46f;
                spawnSplash(upX, midY, kEffectMeta[activeEffect].colorRGB, maxAmp * 1.1f, 7);
            }
        }
    } else if (finishedMode == DragMode::ResizeLeft || finishedMode == DragMode::ResizeRight ||
               finishedMode == DragMode::FadeIn || finishedMode == DragMode::FadeOut ||
               (finishedMode == DragMode::MoveRegion && moved) ||
               finishedMode == DragMode::TapeCurveDrag ||
               (finishedMode == DragMode::Knob && finishedKnob >= 0)) {
        engine->renderAllLanes();
    }
    updateActiveCursor();
    repaint();
}

void VoxPaintEditor::mouseDoubleClick(const juce::MouseEvent& e) {
    if (!engine) return;
    auto pt = toLogical(e);
    if (rcWetPill.contains(pt.x, pt.y))   { processor.setWetMixFromUi(1.0f); repaint(); return; }
    if (rcOutPill.contains(pt.x, pt.y))   { processor.setOutTrimNormFromUi(12.0f / 18.0f); repaint(); return; }
    if (rcTonePill.contains(pt.x, pt.y))  { processor.setMacroToneFromUi(0.0f); repaint(); return; }
    if (rcWidthPill.contains(pt.x, pt.y)) { processor.setWetWidthNormFromUi(0.5f); repaint(); return; }
    if (rcInspector.contains(pt.x, pt.y) && effectiveInspectorEffect() >= 0) {
        if (effectiveInspectorEffect() == kTapeStop && rcTapeCurveBox.contains(pt.x, pt.y)) {
            int selRegId = engine->getSelectedRegionId();
            EffectParams ep = engine->getActiveParams(selRegId, kTapeStop);
            EffectParams def = makeDefaultParams(kTapeStop);
            ep.dropB = def.dropB; ep.knob1 = def.knob1; ep.knob4 = def.knob4;
            if (selRegId >= 0) engine->pushUndoSnapshot();
            engine->updateRegionParams(selRegId, kTapeStop, ep);
            repaint();
            return;
        }
        for (const auto& s : inspSlots) {
            if (!s.isDropdown && s.rc.contains(pt.x, pt.y)) {
                resetInspectorKnobSlot(s.slotId);
                repaint();
                return;
            }
        }
    }
    if (rcStage.contains(pt.x, pt.y) && engine->getCapturedFrames() > 0) {
        for (size_t i = pillHits.size(); i-- > 0;) {
            if (pillHits[i].rcPill.contains(pt.x, pt.y)) {
                engine->setSelectedRegionId(pillHits[i].regionId);
                engine->auditionRegion(pillHits[i].regionId, true);
                repaint(); return;
            }
        }
        viewStartSec = 0.0;
        viewDurSec = std::max(2.0, engine->getCaptureSeconds());
        repaint();
    }
}

void VoxPaintEditor::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) {
    if (!engine) return;
    auto pt = toLogical(e);
    float delta = wheel.deltaY * 120.0f;
    if (rcCarousel.contains(pt.x, pt.y)) {
        tabTarget = std::clamp(tabTarget - delta * 0.65f, 0.0f, maxTabScroll);
        repaint(); return;
    }
    if (rcStage.contains(pt.x, pt.y) && engine->getCapturedFrames() > 0) {
        double capDur = std::max(1.0, engine->getCaptureSeconds());
        double factor = (delta > 0.0f) ? 0.80 : 1.25;
        double cursorSec = xToSec(pt.x);
        double rel = (cursorSec - viewStartSec) / viewDurSec;
        viewDurSec = std::clamp(viewDurSec * factor, 0.6, capDur);
        viewStartSec = std::clamp(cursorSec - rel * viewDurSec, 0.0, std::max(0.0, capDur - viewDurSec));
        repaint();
    }
}

bool VoxPaintEditor::isInterestedInFileDrag(const juce::StringArray& files) {
    for (const auto& f : files) {
        if (f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".aif") || f.endsWithIgnoreCase(".aiff") ||
            f.endsWithIgnoreCase(".flac") || f.endsWithIgnoreCase(".ogg") || f.endsWithIgnoreCase(".mp3") ||
            f.endsWithIgnoreCase(".vxpreset")) {
            return true;
        }
    }
    return false;
}

void VoxPaintEditor::filesDropped(const juce::StringArray& files, int, int) {
    if (!engine || files.isEmpty()) return;
    juce::File f(files[0]);
    if (!f.existsAsFile()) return;
    if (f.hasFileExtension(".vxpreset")) {
        if (engine->importUserPresetFile(f.getFullPathName().toStdString())) {
            viewStartSec = 0.0;
            viewDurSec = std::max(2.0, engine->getCaptureSeconds());
            PaintRegion pr;
            if (engine->getRegionById(engine->getSelectedRegionId(), pr)) {
                activeEffect = pr.effectId;
                if (rcTabs[activeEffect].left < rcCarousel.left - 4.0f) {
                    tabTarget = std::max(0.0f, tabTarget - (rcCarousel.left - rcTabs[activeEffect].left + 8.0f));
                } else if (rcTabs[activeEffect].right > rcCarousel.right + 4.0f) {
                    tabTarget = std::min(maxTabScroll, tabTarget + (rcTabs[activeEffect].right - rcCarousel.right + 8.0f));
                }
            }
            repaint();
        }
        return;
    }
    bool keepFx = juce::ModifierKeys::currentModifiers.isAltDown();
    bool loaded = false;
    if (f.hasFileExtension(".wav")) {
        loaded = engine->loadWavFile(f.getFullPathName().toStdString(), keepFx);
    }
    if (!loaded) {
        if (auto reader = std::unique_ptr<juce::AudioFormatReader>(formatManager.createReaderFor(f))) {
            size_t total = static_cast<size_t>(std::min<int64_t>(reader->lengthInSamples,
                                                                 static_cast<int64_t>(kMaxCaptureSeconds * reader->sampleRate)));
            if (total > 0) {
                juce::AudioBuffer<float> buf(std::max<int>(1, static_cast<int>(reader->numChannels)), static_cast<int>(total));
                if (reader->read(&buf, 0, static_cast<int>(total), 0, true, true)) {
                    const float* l = buf.getReadPointer(0);
                    const float* r = (buf.getNumChannels() >= 2) ? buf.getReadPointer(1) : l;
                    loaded = engine->loadStereoBuffer(l, r, total, reader->sampleRate, keepFx);
                }
            }
        }
    }
    if (loaded) {
        viewStartSec = 0.0;
        viewDurSec = std::max(2.0, engine->getCaptureSeconds());
        particles.clear();
        if (!keepFx) usedOnce = false;
        repaint();
    }
}

} // namespace voxpaint
