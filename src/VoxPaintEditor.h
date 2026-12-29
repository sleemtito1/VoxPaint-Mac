// src/VoxPaintEditor.h
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "VoxPaintProcessor.h"
#include "VoxPaintLogo.h"
#include <chrono>
#include <vector>

namespace voxpaint {

constexpr int kUiWidth  = 900;
constexpr int kUiHeight = 620;

struct RectF {
    float left = 0, top = 0, right = 0, bottom = 0;
    float w() const { return right - left; }
    float h() const { return bottom - top; }
    float cx() const { return 0.5f * (left + right); }
    float cy() const { return 0.5f * (top + bottom); }
    bool contains(float x, float y) const { return x >= left && x <= right && y >= top && y <= bottom; }
    juce::Rectangle<float> j() const { return { left, top, right - left, bottom - top }; }
    RectF shifted(float dx, float dy) const { return { left + dx, top + dy, right + dx, bottom + dy }; }
};

struct UiParticle {
    float x, y, vx, vy, size, life, maxLife;
    uint32_t colRGB;
    bool isSplash;
};

struct InspectorSlot {
    bool isDropdown = false;
    int slotId = 0;
    std::string label;
    std::string valueStr;
    float normVal = 0.5f;
    int dotCount = 0;
    int dotActive = 0;
    RectF rc{};
};

struct PopupItem {
    std::string text;
    int index = 0;
    RectF rc{};
};

struct PillHit {
    int regionId = -1;
    bool locked = false;
    RectF rcPill{};
    RectF rcLeftHandle{};
    RectF rcRightHandle{};
    RectF rcCloseBtn{};
    RectF rcFadeInHandle{};
    RectF rcFadeOutHandle{};
};

class VoxPaintEditor : public juce::AudioProcessorEditor,
                       public juce::Timer,
                       public juce::FileDragAndDropTarget,
                       public juce::DragAndDropContainer {
public:
    explicit VoxPaintEditor(VoxPaintProcessor& proc);
    ~VoxPaintEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void parentHierarchyChanged() override;
    void timerCallback() override;

    bool isOsCursorHiddenForBrush() const noexcept { return brushOsCursorHidden; }

    bool keyPressed(const juce::KeyPress& key) override;

    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

private:
    VoxPaintProcessor& processor;
    DspEngine* engine = nullptr;
    juce::AudioFormatManager formatManager;

    juce::Path logoPathPill, logoPathDark, logoPathWhite;
    juce::Image bgImage;

    int activeEffect = kBackverb;
    int hoverTab = -1;
    int hoverBtn = 0;
    int pressedBtn = 0;
    bool usedOnce = false;
    bool wasCapturing = false;
    size_t lastKnownCapFrames = 0;
    bool showHelpModal = false;
    bool showSettingsModal = false;
    bool dragOutTriggered = false;
    bool makingExport = false;
    bool brushOsCursorHidden = false;
    bool editorInteractiveReady = false;
#ifdef _WIN32
    void* attachedPeerHwnd = nullptr;
#endif

    enum class PopupKind { None = 0, MorePresets, DropA, DropB, RegionMenu, SwapEffect, GenreStyle, StageMenu };
    PopupKind openPopup = PopupKind::None;
    RectF rcPopupBox{};
    std::string popupTitle;
    std::vector<PopupItem> popupItems;
    int hoverPopupIdx = -1;
    int contextRegionId = -1;
    double contextClickSec = 0.0;

    int activeFilter = 0; // 0=All, 1=Fav, 2=Space, 3=Pitch, 4=Time, 5=Mod+
    std::vector<int> multiSelectedIds;
    std::vector<std::pair<int, double>> dragGroupStarts;
    struct CopiedSettings {
        bool valid = false;
        int effectId = 0;
        EffectParams params{};
        float regionGain = 1.0f;
        float regionMix = 1.0f;
        float fadeInMs = 24.0f;
        float fadeOutMs = 32.0f;
        bool parallelBypassChain = false;
        bool killDry = false;
    } copiedSettings;

    float tabScroll = 0.0f;
    float tabTarget = 0.0f;
    float maxTabScroll = 0.0f;
    float tabGlow[kNumEffects]{};
    int rippleTab = -1;
    float rippleProg = 1.0f;

    double viewStartSec = 0.0;
    double viewDurSec = 10.0;

    enum class DragMode { None = 0, PaintNew, MoveRegion, ResizeLeft, ResizeRight, FadeIn, FadeOut, Knob, TapeCurveDrag, ScrubPlayhead, BpmDrag, MasterWetDrag, MasterOutDrag, MasterToneDrag, MasterWidthDrag, PanView, ScrollbarDrag };
    DragMode dragMode = DragMode::None;
    int dragRegionId = -1;
    int activeKnobSlot = -1;
    int hoverKnobSlot = -1;
    int dragTapeHandle = -1;
    int hoverTapeHandle = -1;
    float carouselStepPx = 252.0f;
    double dragAnchorSec = 0.0;
    double dragCurSec = 0.0;
    double origStartSec = 0.0;
    double origEndSec = 0.0;
    float origFadeInMs = 24.0f;
    float origFadeOutMs = 32.0f;
    bool altDragClonePending = false;
    bool moveUndoPushed = false;
    float knobStartY = 0.0f;
    float knobStartVal = 0.0f;
    double bpmStartVal = 140.0;
    float mouseX = -100.0f, mouseY = -100.0f;
    float downMouseX = 0.0f, downMouseY = 0.0f;
    float lastDragX = -1.0f;

    double lastScrubMs = 0.0;
    float lastScrubX = -100.0f;
    float hitFlash = 0.0f;
    float hitFlashX = 0.0f;
    float defaultSavedFlash = 0.0f;
    uint32_t hitFlashCol = 0xA066FF;

    std::chrono::steady_clock::time_point lastTick;
    float animClock = 0.0f;

    std::vector<UiParticle> particles;
    std::vector<InspectorSlot> inspSlots;
    std::vector<PillHit> pillHits;
    std::vector<std::string> cachedUserPresets;

    RectF rcLogo{}, rcSig{}, rcWetPill{}, rcOutPill{}, rcTonePill{}, rcWidthPill{};
    RectF rcSongModeBtn{}, rcSnapBtn{}, rcVibeBtn{}, rcBypassBtn{}, rcUndo{}, rcRedo{}, rcClear{}, rcBpm{}, rcHelp{}, rcSettings{};
    RectF rcCapture{}, rcPlay{}, rcDragOut{};
    RectF rcScrollLeft{}, rcScrollRight{}, rcCarousel{};
    RectF rcFilterBtns[6]{};
    RectF rcTabs[kNumEffects]{};
    RectF rcTabStars[kNumEffects]{};
    RectF rcCarouselDots[kNumEffects]{};
    RectF rcStage{}, rcMeterBox{}, rcZoomOut{}, rcZoomIn{}, rcZoomFit{}, rcTimelineScroll{}, rcSurpriseBtn{}, rcPaintAllBtn{}, rcPaintEndsBtn{};
    RectF rcInspector{}, rcTapeCurveBox{}, rcMoreBtn{}, rcMuteBtn{}, rcLockBtn{}, rcWetBtn{}, rcHearBtn{}, rcDupBtn{}, rcDelBtn{};
    std::unique_ptr<juce::FileChooser> presetChooser;
    std::unique_ptr<juce::FileChooser> exportChooser;
    std::vector<std::pair<double, double>> cachedWordBounds;
    size_t cachedWordsFrames = 0;

    juce::Point<float> toLogical(const juce::MouseEvent& e) const;
    void updateLayout();
    int effectiveInspectorEffect() const;
    void buildInspectorSlots(int eff, const EffectParams& p);
    static float getKnobValue(const EffectParams& p, int k);
    static void setKnobValue(EffectParams& p, int k, float v);
    double xToSec(float x) const;
    float secToX(double s) const;
    void selectEffectTab(int idx);
    void updateHoverBtn(float x, float y);
    bool isOverStageControl(float x, float y) const;
    bool isBrushStageCursor(float x, float y) const;
    void updateActiveCursor();
    void syncWin32CursorSubclass();
    void clearWin32CursorSubclass();
    void buildPopupItems(PopupKind kind, int eff, const EffectParams& p);
    void applyPopupSelection(int idx);
    void triggerDragOut(bool singlePhrase = false);
    void triggerExportToFolder();
    void triggerExportPhraseWav(int regionId);
    void triggerLoadVocalTakeKeepFx();
    void resetInspectorKnobSlot(int slotId);

    void spawnDust(float x, float y, uint32_t rgb, float scale);
    void spawnSplash(float x, float y, uint32_t rgb, float scale, int n);
    void updateAndDrawParticles(juce::Graphics& g, float dtSec);

    void renderBackdrop(juce::Graphics& g, float timeSec, uint32_t activeColRGB, float activeTabCx, bool capNow);
    void drawAcrylicKey3D(juce::Graphics& g, const RectF& rIn, float radius, uint32_t tintRGB,
                          bool isActive = false, bool isHovered = false, bool isPressed = false,
                          float glassOpacity = 0.96f);
    void drawEffectCard(juce::Graphics& g, int i, const RectF& r, bool isSel, bool isHov);
    void drawEffectIcon(juce::Graphics& g, int eff, float cx, float cy, float sz, juce::Colour col);
    void drawPaintbrush(juce::Graphics& g, float bx, float by, uint32_t rgb);
    void drawKnob(juce::Graphics& g, const InspectorSlot& slot, uint32_t accentRGB);
    void drawKnobValuePill(juce::Graphics& g, const InspectorSlot& slot, int eff, uint32_t accentRGB);
    void drawTapeStopCurveEditor(juce::Graphics& g, const EffectParams& p, uint32_t accentRGB);
    void drawDropdownPill(juce::Graphics& g, const InspectorSlot& slot, uint32_t accentRGB);
    void drawTextFit(juce::Graphics& g, const juce::String& text, const RectF& r, float fontPx,
                     bool bold, juce::Colour col, juce::Justification just = juce::Justification::centred);

    juce::Path buildStereoWavePath(const std::vector<float>& rawPeaksL, const std::vector<float>& rawPeaksR,
                                   float midY, float maxAmp, float minAmpPx = 1.25f,
                                   float animTime = 0.0f, float animDepth = 0.0f,
                                   float playheadFrac = -1.0f, bool isPlaying = false, bool contourLift = true) const;
    juce::Path buildWavePath(const std::vector<float>& rawPeaks, float midY, float maxAmp,
                             float minAmpPx = 1.25f, float animTime = 0.0f, float animDepth = 0.0f,
                             float playheadFrac = -1.0f, bool isPlaying = false, bool contourLift = true) const;
    void fillWaveGradient(juce::Graphics& g, const juce::Path& path, float midY, float maxAmp,
                          juce::Colour cCrest, juce::Colour cMid, juce::Colour cCore) const;
    void fillFeatheredRegion(juce::Graphics& g, const juce::Path& wavePath, float x0, float x1,
                             float topY, float botY, const std::vector<uint32_t>& cols,
                             float midY, float maxAmp, float t, float alpha = 0.94f) const;
    void drawPaintedMotionFX(juce::Graphics& g, const PaintRegion& rg, float x0, float x1,
                             float midY, float maxAmp, float t) const;
};

} // namespace voxpaint
