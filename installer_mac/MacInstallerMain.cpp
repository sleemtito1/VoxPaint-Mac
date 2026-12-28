// installer_mac/MacInstallerMain.cpp - Team Audio Wave VoxPaint Universal macOS Studio Installer
#include <juce_gui_basics/juce_gui_basics.h>
#include <BinaryData.h>
#include "../src/VoxPaintLogo.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vpinst {

constexpr int kInstW = 820;
constexpr int kInstH = 540;
constexpr int kNumSlides = 3;
static const char* kTelegramUrl = "https://t.me/AudioWavePro";

enum class PageState { TelegramGate = 0, Ready, Installing, Complete, Error };

inline juce::Colour colRGB(uint32_t rgb, float a = 1.0f) {
    return juce::Colour::fromRGBA(
        static_cast<uint8_t>((rgb >> 16) & 0xFF),
        static_cast<uint8_t>((rgb >> 8) & 0xFF),
        static_cast<uint8_t>(rgb & 0xFF),
        static_cast<uint8_t>(std::clamp(a, 0.0f, 1.0f) * 255.0f));
}

inline juce::Font makeFont(float px, bool bold = false) {
    juce::FontOptions opts(px);
    if (bold) opts = opts.withStyle("Bold");
    return juce::Font(opts);
}

class InstallerView final : public juce::Component, private juce::Timer {
public:
    explicit InstallerView(bool testMode = false)
        : headlessTest(testMode) {
        orbImg = juce::ImageFileFormat::loadFrom(BinaryData::audiowave_orb_png, BinaryData::audiowave_orb_pngSize);
        bgImgs[0] = juce::ImageFileFormat::loadFrom(BinaryData::bg_0_jpg, BinaryData::bg_0_jpgSize);
        bgImgs[1] = juce::ImageFileFormat::loadFrom(BinaryData::bg_1_jpg, BinaryData::bg_1_jpgSize);
        bgImgs[2] = juce::ImageFileFormat::loadFrom(BinaryData::bg_2_jpg, BinaryData::bg_2_jpgSize);

        logoPill  = voxpaint::buildLogoJucePath(voxpaint::kLogoPillFigs,  voxpaint::kLogoPillFigCount,  voxpaint::kLogoPillCmds);
        logoDark  = voxpaint::buildLogoJucePath(voxpaint::kLogoDarkFigs,  voxpaint::kLogoDarkFigCount,  voxpaint::kLogoDarkCmds);
        logoWhite = voxpaint::buildLogoJucePath(voxpaint::kLogoWhiteFigs, voxpaint::kLogoWhiteFigCount, voxpaint::kLogoWhiteCmds);

        setSize(kInstW, kInstH);
        updateLayout();

        auto home = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
        vst3Root = home.getChildFile("Library/Audio/Plug-Ins/VST3");
        auRoot   = home.getChildFile("Library/Audio/Plug-Ins/Components");
        appRoot  = home.getChildFile("Applications");

        if (!headlessTest) {
            tgAutoPending = true;
            startMs = juce::Time::getMillisecondCounterHiRes();
            startTimer(20);
        }
    }

    ~InstallerView() override {
        stopTimer();
    }

    void setWindowCallbacks(std::function<void()> onMin, std::function<void()> onCls, std::function<void(int, int)> onDrag) {
        cbMinimize = std::move(onMin);
        cbClose    = std::move(onCls);
        cbDragWin  = std::move(onDrag);
    }

    bool executeTestVerify(const juce::File& stageDir, const juce::File& payloadZipOverride) {
        stageDir.createDirectory();

        auto saveSnap = [&](const juce::String& name) {
            juce::Image snap = createComponentSnapshot(getLocalBounds(), true, 1.0f);
            juce::File outF = stageDir.getChildFile(name);
            outF.deleteFile();
            if (auto os = std::unique_ptr<juce::FileOutputStream>(outF.createOutputStream())) {
                juce::PNGImageFormat png;
                png.writeImageToStream(snap, *os);
            }
        };

        page = PageState::TelegramGate;
        tgOpened = true;
        tgWaitSec = 0.0f;
        tgConfirmed = true;
        repaint();
        saveSnap("mac_installer_gate.png");

        page = PageState::Ready;
        curSlide = 0;
        slideFade = 1.0f;
        repaint();
        saveSnap("mac_installer_ready.png");

        page = PageState::Installing;
        installProgress = 0.68f;
        statusText = "Extracting VoxPaint VST3 + AU + App (Universal)...";
        curSlide = 1;
        repaint();
        saveSnap("mac_installer_installing.png");

        bool ok = true;
        if (payloadZipOverride.existsAsFile() || findPayloadZip().existsAsFile()) {
            ok = performInstall(true, stageDir, payloadZipOverride);
        }

        page = ok ? PageState::Complete : PageState::Error;
        installProgress = 1.0f;
        curSlide = 2;
        repaint();
        saveSnap("mac_installer_complete.png");
        return ok;
    }

    void paint(juce::Graphics& g) override {
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);

        // Background canvas
        {
            juce::ColourGradient bg(colRGB(0x0B081B), 0.0f, 0.0f, colRGB(0x160C30), static_cast<float>(kInstW), static_cast<float>(kInstH), false);
            g.setGradientFill(bg);
            g.fillAll();
        }
        if (bgImgs[curSlide].isValid()) {
            g.setOpacity(0.11f);
            g.drawImage(bgImgs[curSlide], 0.0f, 0.0f, static_cast<float>(kInstW), static_cast<float>(kInstH),
                        0, 0, bgImgs[curSlide].getWidth(), bgImgs[curSlide].getHeight());
            g.setOpacity(1.0f);
        }

        auto drawCard = [&](juce::Rectangle<float> r, float rad, juce::Colour fill, juce::Colour border, float bw = 1.1f) {
            g.setColour(fill);
            g.fillRoundedRectangle(r, rad);
            if (border.getAlpha() > 0) {
                g.setColour(border);
                g.drawRoundedRectangle(r, rad, bw);
            }
        };

        auto drawGradBtn = [&](juce::Rectangle<float> r, float rad, uint32_t c0, uint32_t c1,
                               bool hov, bool prs, const juce::String& txt, bool enabled = true) {
            juce::Rectangle<float> dr = prs ? r.translated(0.0f, 1.0f) : r;
            float alpha = enabled ? (hov ? 1.0f : 0.94f) : 0.55f;
            juce::ColourGradient gr(colRGB(c0, alpha), dr.getX(), dr.getY(),
                                    colRGB(c1, alpha), dr.getRight(), dr.getBottom(), false);
            g.setGradientFill(gr);
            g.fillRoundedRectangle(dr, rad);
            g.setColour(colRGB(enabled ? (hov ? 0xA8DCFF : 0x5B92D8) : 0x454A6A, enabled ? 0.55f : 0.35f));
            g.drawRoundedRectangle(dr, rad, 1.0f);
            g.setColour(colRGB(0xFFFFFF, enabled ? 1.0f : 0.55f));
            g.setFont(makeFont(13.5f, true));
            g.drawText(txt, dr.toNearestInt(), juce::Justification::centred, true);
        };

        // 1. Left Hero Panel
        drawCard(rcLeftCard, 16.0f, juce::Colour::fromFloatRGBA(0.045f, 0.045f, 0.110f, 0.88f), colRGB(0x7B5EE8, 0.38f), 1.2f);
        if (orbImg.isValid()) {
            g.drawImage(orbImg, 84.0f, 34.0f, 150.0f, 150.0f, 0, 0, orbImg.getWidth(), orbImg.getHeight());
        }

        // Vector VoxPaint Pill Logo centered in left hero card
        {
            float targetH = 44.0f;
            float sc = targetH / voxpaint::kLogoVecH;
            float lw = voxpaint::kLogoVecW * sc;
            float lx = rcLeftCard.getCentreX() - lw * 0.5f;
            float ly = 194.0f;
            auto xf = juce::AffineTransform::scale(sc).translated(lx, ly);

            g.saveState();
            g.addTransform(xf);
            juce::ColourGradient pGrad(colRGB(0xC5A3FF), 0.0f, 4.0f, colRGB(0xAC82FD), 0.0f, voxpaint::kLogoVecH - 4.0f, false);
            g.setGradientFill(pGrad);
            g.fillPath(logoPill);
            g.setColour(colRGB(0x0A0614));
            g.fillPath(logoDark);
            g.setColour(colRGB(0xFCFCFF));
            g.fillPath(logoWhite);
            g.restoreState();
        }

        // Signature Pill
        drawCard(rcSigLink, 11.0f, hoverBtn == 1 ? colRGB(0x28264E, 0.96f) : colRGB(0x181434, 0.88f),
                 colRGB(hoverBtn == 1 ? 0x6EC6FF : 0xB898FF, hoverBtn == 1 ? 0.85f : 0.45f), 1.0f);
        g.setColour(colRGB(hoverBtn == 1 ? 0x7CE0FF : 0xC8B2FF));
        g.setFont(makeFont(11.5f, true));
        g.drawText("Create By Team Audio Wave", rcSigLink.toNearestInt(), juce::Justification::centred, true);

        // Highlights Box
        {
            juce::Rectangle<float> rcFeat(38.0f, 290.0f, 242.0f, 208.0f);
            drawCard(rcFeat, 12.0f, juce::Colour::fromFloatRGBA(0.055f, 0.058f, 0.130f, 0.72f), colRGB(0x6D56B8, 0.30f), 1.0f);
            g.setColour(colRGB(0x52C2FF, 0.95f));
            g.setFont(makeFont(11.0f, true));
            g.drawText("macOS UNIVERSAL HIGHLIGHTS", juce::Rectangle<int>(52, 298, 214, 22), juce::Justification::centredLeft);

            g.setColour(colRGB(0xDCE3FA, 0.95f));
            g.setFont(makeFont(12.0f, false));
            const char* bullets[] = {
                "Apple Silicon (arm64) + Intel",
                "VST3 + AudioUnit (Logic Pro)",
                "25 Vocal Paint DSP Effects",
                "SLOT A/B Compare & WET Only",
                "7 VST3/AU Automations & Width",
                "Full VP07 Audio Project Recall",
                "Auto-Saved Favorites & Win Size",
                "Stems / Mix / WET SUM Export"
            };
            for (int i = 0; i < 8; ++i) {
                g.setColour(colRGB(0x62C4FF, 0.92f));
                g.fillEllipse(53.0f, 331.5f + static_cast<float>(i) * 21.0f, 4.5f, 4.5f);
                g.setColour(colRGB(0xDCE3FA, 0.95f));
                g.drawText(bullets[i], juce::Rectangle<int>(64, 324 + i * 21, 204, 20), juce::Justification::centredLeft);
            }
        }

        // 2. Right Setup Card
        drawCard(rcRightCard, 16.0f, juce::Colour::fromFloatRGBA(0.042f, 0.044f, 0.104f, 0.88f), colRGB(0x7B5EE8, 0.38f), 1.2f);
        g.setColour(colRGB(0x8EA4D8, 0.90f));
        g.setFont(makeFont(11.0f, true));
        g.drawText(juce::String::fromUTF8("VOXPAINT macOS STUDIO SETUP  \xe2\x80\xa2  v1.0.0 Universal"),
                   juce::Rectangle<int>(338, 28, 392, 24), juce::Justification::centredLeft);

        drawCard(rcMin, 6.0f, hoverBtn == 2 ? colRGB(0x2E3356, 0.9f) : colRGB(0x16162E, 0.8f), colRGB(0x5A608F, 0.4f), 0.9f);
        g.setColour(colRGB(0xE8EEFF));
        g.fillRect(rcMin.getCentreX() - 4.5f, rcMin.getCentreY() - 0.8f, 9.0f, 1.6f);

        drawCard(rcClose, 6.0f, hoverBtn == 3 ? colRGB(0xE8364A, 0.92f) : colRGB(0x16162E, 0.8f), colRGB(0x725275, 0.4f), 0.9f);
        g.setColour(colRGB(0xFFFFFF));
        {
            juce::Path xp;
            float cx = rcClose.getCentreX(), cy = rcClose.getCentreY();
            xp.startNewSubPath(cx - 4.0f, cy - 4.0f); xp.lineTo(cx + 4.0f, cy + 4.0f);
            xp.startNewSubPath(cx + 4.0f, cy - 4.0f); xp.lineTo(cx - 4.0f, cy + 4.0f);
            g.strokePath(xp, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Preview Gallery Showcase
        {
            drawCard(rcPreviewBox.expanded(2.0f), 11.0f, colRGB(0x04040A, 0.95f), colRGB(0x3AA6FF, 0.55f), 1.1f);
            juce::Path clipP;
            clipP.addRoundedRectangle(rcPreviewBox, 9.0f);
            g.saveState();
            g.reduceClipRegion(clipP);

            juce::Rectangle<float> imgDst(rcPreviewBox.getX(), rcPreviewBox.getY() - 34.0f, rcPreviewBox.getWidth(), rcPreviewBox.getHeight() + 68.0f);
            if (slideFade < 1.0f && bgImgs[prevSlide].isValid()) {
                g.setOpacity(1.0f - slideFade);
                g.drawImage(bgImgs[prevSlide], imgDst);
            }
            if (bgImgs[curSlide].isValid()) {
                g.setOpacity(slideFade);
                g.drawImage(bgImgs[curSlide], imgDst);
            }
            g.setOpacity(1.0f);
            g.setColour(juce::Colour::fromFloatRGBA(0.02f, 0.02f, 0.06f, 0.78f));
            g.fillRect(rcPreviewBox.getX(), rcPreviewBox.getBottom() - 28.0f, rcPreviewBox.getWidth(), 28.0f);
            g.restoreState();

            const char* slideTitles[kNumSlides] = {
                "Preview 1/3  \xe2\x80\xa2  Word-Paint Workflow & Wave Engine",
                "Preview 2/3  \xe2\x80\xa2  Harmonic Prism, Freeze, Beat Snap & Fades",
                "Preview 3/3  \xe2\x80\xa2  Start & End Vocal Auto-Preset Flow"
            };
            g.setColour(colRGB(0xEBEFFF, 0.96f));
            g.setFont(makeFont(11.0f, false));
            g.drawText(juce::String::fromUTF8(slideTitles[curSlide]), juce::Rectangle<int>(350, 206, 355, 24), juce::Justification::centredLeft);

            for (int i = 0; i < kNumSlides; ++i) {
                bool act = (i == curSlide);
                drawCard(rcDots[i], 5.0f, act ? colRGB(0x289CFF, 0.98f) : colRGB(0x3E4060, 0.75f), juce::Colours::transparentBlack, 0.0f);
            }
        }

        auto drawCheckMark = [&](juce::Rectangle<float> box, float thick, juce::Colour c) {
            juce::Path ck;
            float cx = box.getCentreX(), cy = box.getCentreY();
            ck.startNewSubPath(cx - box.getWidth() * 0.24f, cy + box.getHeight() * 0.02f);
            ck.lineTo(cx - box.getWidth() * 0.04f, cy + box.getHeight() * 0.22f);
            ck.lineTo(cx + box.getWidth() * 0.28f, cy - box.getHeight() * 0.20f);
            g.setColour(c);
            g.strokePath(ck, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };

        // Dynamic Lower-Right Wizard Area
        if (page == PageState::TelegramGate) {
            g.setColour(juce::Colours::white);
            g.setFont(makeFont(21.0f, true));
            g.drawText("Step 1: Join @AudioWavePro", juce::Rectangle<int>(338, 240, 438, 26), juce::Justification::centredLeft);

            g.setColour(colRGB(0x9CB2E0, 0.96f));
            g.setFont(makeFont(12.5f, false));
            g.drawText("Subscribe to Team Audio Wave on Telegram first to unlock Mac Install.",
                       juce::Rectangle<int>(338, 268, 438, 22), juce::Justification::centredLeft);

            bool timerDone = (tgOpened && tgWaitSec <= 0.0f);
            drawCard(rcGateCard, 11.0f, colRGB(0x0F132A, 0.96f),
                     colRGB(timerDone ? 0x2AE8A8 : (hoverBtn == 9 ? 0x3CB4FF : 0x2A88FF), 0.78f), 1.2f);
            juce::Rectangle<float> badge(rcGateCard.getX() + 14.0f, rcGateCard.getY() + 16.0f, 38.0f, 38.0f);
            drawCard(badge, 19.0f, colRGB(0x229ED9, 0.25f), colRGB(0x2CA8E8, 0.95f), 1.2f);
            {
                juce::Path tg;
                float bx = badge.getCentreX(), by = badge.getCentreY();
                tg.startNewSubPath(bx + 8.5f, by - 6.5f);
                tg.lineTo(bx - 8.5f, by + 0.5f);
                tg.lineTo(bx - 2.0f, by + 3.0f);
                tg.lineTo(bx + 4.5f, by - 3.5f);
                tg.lineTo(bx - 0.5f, by + 4.2f);
                tg.lineTo(bx + 5.0f, by + 7.5f);
                tg.closeSubPath();
                g.setColour(colRGB(0x4BD2FF));
                g.fillPath(tg);
            }

            g.setColour(colRGB(0xF2F7FF));
            g.setFont(makeFont(13.0f, false));
            g.drawText("Telegram Channel: https://t.me/AudioWavePro",
                       juce::Rectangle<int>(static_cast<int>(rcGateCard.getX()) + 66, static_cast<int>(rcGateCard.getY()) + 12, 358, 24),
                       juce::Justification::centredLeft);

            juce::String stStr;
            if (!tgOpened) {
                stStr = "Opening Telegram... Click button below if browser did not open.";
            } else if (tgWaitSec > 0.0f) {
                int sec = static_cast<int>(std::ceil(tgWaitSec));
                stStr = juce::String::fromUTF8("Opened t.me/AudioWavePro  \xe2\x80\xa2  Please join channel (") + juce::String(sec) + "s)";
            } else {
                stStr = "Channel opened! Tick confirmation below to unlock Install.";
            }
            g.setColour(colRGB(timerDone ? 0x4CFFB8 : 0x6EC6FF, 0.98f));
            g.setFont(makeFont(11.5f, false));
            g.drawText(stStr,
                       juce::Rectangle<int>(static_cast<int>(rcGateCard.getX()) + 66, static_cast<int>(rcGateCard.getY()) + 36, 358, 24),
                       juce::Justification::centredLeft);

            juce::Rectangle<float> box(rcGateChk.getX(), rcGateChk.getY() + 6.0f, 18.0f, 18.0f);
            drawCard(box, 5.0f,
                     tgConfirmed ? colRGB(0x25C890, 0.95f) : colRGB(0x14142B, timerDone ? 0.95f : 0.45f),
                     colRGB(tgConfirmed ? 0x5EFFC4 : (timerDone ? 0x42A8FF : 0x464B6C), hoverBtn == 10 ? 0.95f : 0.70f), 1.15f);
            if (tgConfirmed) drawCheckMark(box, 2.0f, juce::Colours::white);
            g.setColour(colRGB(0xE6EDFC, timerDone ? 0.98f : 0.48f));
            g.setFont(makeFont(12.5f, false));
            g.drawText("I subscribed to @AudioWavePro on Telegram",
                       juce::Rectangle<int>(static_cast<int>(rcGateChk.getX()) + 28, static_cast<int>(rcGateChk.getY()), 410, 30),
                       juce::Justification::centredLeft);

            bool unlocked = (timerDone && tgConfirmed);
            drawGradBtn(rcSecondaryBtn, 12.0f, 0x1A6CB8, 0x2095E8, hoverBtn == 8, pressedBtn == 8,
                        juce::String::fromUTF8("Open Telegram  \xe2\x86\x97"));
            if (unlocked) {
                drawGradBtn(rcPrimaryBtn, 12.0f, 0x22A2FF, 0x22C88C, hoverBtn == 7, pressedBtn == 7,
                            juce::String::fromUTF8("Unlock & Install  \xe2\x86\x92"));
            } else {
                drawGradBtn(rcPrimaryBtn, 12.0f, 0x1B1C30, 0x141526, false, false,
                            timerDone ? juce::String("Confirm Check Above") : juce::String::fromUTF8("Locked  \xe2\x80\xa2  Join First"), false);
            }
        } else if (page == PageState::Ready) {
            g.setColour(juce::Colours::white);
            g.setFont(makeFont(21.0f, true));
            g.drawText("Install VoxPaint (macOS Universal)", juce::Rectangle<int>(338, 240, 438, 26), juce::Justification::centredLeft);

            drawCard(rcPathBox, 8.0f, colRGB(0x101025, 0.95f), colRGB(0x465288, 0.65f), 1.0f);
            g.setColour(colRGB(0xEEF2FF));
            g.setFont(makeFont(11.5f, false));
            g.drawText("VST3 + AudioUnit (~/Library/Audio/Plug-Ins) + App (~/Applications)",
                       rcPathBox.reduced(10.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft);

            auto drawChk = [&](juce::Rectangle<float> r, bool checked, const juce::String& label, int bid) {
                juce::Rectangle<float> box(r.getX(), r.getY() + 5.0f, 18.0f, 18.0f);
                drawCard(box, 5.0f, checked ? colRGB(0x259BFF, 0.92f) : colRGB(0x14142B, 0.95f),
                         colRGB(checked ? 0x62C4FF : 0x565C88, hoverBtn == bid ? 0.95f : 0.65f), 1.1f);
                if (checked) drawCheckMark(box, 2.0f, juce::Colours::white);
                g.setColour(colRGB(0xE0E6FA, 0.96f));
                g.setFont(makeFont(12.5f, false));
                g.drawText(label, juce::Rectangle<int>(static_cast<int>(r.getX()) + 26, static_cast<int>(r.getY()), 412, 28),
                           juce::Justification::centredLeft);
            };
            drawChk(rcChk1, optPresets, "Initialize Presets folder (~/Library/Application Support/VoxPaint)", 5);
            drawChk(rcChk2, optDesktop, "Add \"Team Audio Wave\" Telegram shortcut on Desktop", 6);

            drawGradBtn(rcSecondaryBtn, 12.0f, 0x1A213E, 0x13172E, hoverBtn == 8, pressedBtn == 8, "@AudioWavePro");
            drawGradBtn(rcPrimaryBtn,   12.0f, 0x2299FF, 0x8C58FF, hoverBtn == 7, pressedBtn == 7,
                        juce::String::fromUTF8("Install VoxPaint  \xe2\x86\x92"));
        } else if (page == PageState::Installing) {
            g.setColour(juce::Colours::white);
            g.setFont(makeFont(21.0f, true));
            g.drawText("Installing VoxPaint Universal...", juce::Rectangle<int>(338, 254, 438, 30), juce::Justification::centredLeft);
            g.setColour(colRGB(0xA6C0FF, 0.96f));
            g.setFont(makeFont(13.0f, false));
            g.drawText(statusText, juce::Rectangle<int>(338, 294, 438, 26), juce::Justification::centredLeft);

            juce::Rectangle<float> rcTrack(338.0f, 336.0f, 438.0f, 18.0f);
            drawCard(rcTrack, 9.0f, colRGB(0x0F0F24, 0.96f), colRGB(0x465488, 0.5f), 1.0f);
            float fillW = std::max(14.0f, (rcTrack.getWidth() - 4.0f) * std::clamp(installProgress, 0.0f, 1.0f));
            juce::Rectangle<float> rcBar(rcTrack.getX() + 2.0f, rcTrack.getY() + 2.0f, fillW, rcTrack.getHeight() - 4.0f);
            juce::ColourGradient pgr(colRGB(0x22A2FF), rcBar.getX(), rcBar.getY(), colRGB(0xA066FF), rcBar.getRight(), rcBar.getBottom(), false);
            g.setGradientFill(pgr);
            g.fillRoundedRectangle(rcBar, 7.0f);

            g.setColour(colRGB(0xF2F7FF));
            g.setFont(makeFont(14.0f, true));
            g.drawText(juce::String(static_cast<int>(std::round(installProgress * 100.0f))) + "%",
                       juce::Rectangle<int>(338, 362, 438, 24), juce::Justification::centred);
        } else if (page == PageState::Complete) {
            juce::Rectangle<float> chkOrb(338.0f, 250.0f, 38.0f, 38.0f);
            drawCard(chkOrb, 19.0f, colRGB(0x16B87A, 0.24f), colRGB(0x26ECA0, 0.90f), 1.4f);
            drawCheckMark(chkOrb, 2.5f, colRGB(0x36FFB4));

            g.setColour(juce::Colours::white);
            g.setFont(makeFont(21.0f, true));
            g.drawText("VoxPaint macOS Installed!", juce::Rectangle<int>(388, 250, 388, 38), juce::Justification::centredLeft);

            juce::String info = "Deployed VST3 + AU (.component) + App:\n"
                                "~/Library/Audio/Plug-Ins/VST3/VoxPaint.vst3\n"
                                "~/Library/Audio/Plug-Ins/Components/VoxPaint.component\n"
                                "~/Applications/VoxPaint.app\n\n"
                                "Open Logic Pro, GarageBand, FL Studio or Ableton Live.";
            g.setColour(colRGB(0xDCE3FA, 0.96f));
            g.setFont(makeFont(12.5f, false));
            g.drawFittedText(info, juce::Rectangle<int>(338, 300, 438, 128), juce::Justification::topLeft, 8);

            drawGradBtn(rcSecondaryBtn, 12.0f, 0x1A213E, 0x13172E, hoverBtn == 8, pressedBtn == 8, "Join @AudioWavePro");
            drawGradBtn(rcPrimaryBtn,   12.0f, 0x22A2FF, 0x1EC888, hoverBtn == 7, pressedBtn == 7, "Finish");
        } else if (page == PageState::Error) {
            g.setColour(colRGB(0xFF5468));
            g.setFont(makeFont(21.0f, true));
            g.drawText("Installation Issue", juce::Rectangle<int>(338, 250, 438, 34), juce::Justification::centredLeft);
            g.setColour(colRGB(0xF2E0E5, 0.98f));
            g.setFont(makeFont(12.5f, false));
            g.drawFittedText(errorMsg, juce::Rectangle<int>(338, 294, 438, 118), juce::Justification::topLeft, 6);
            drawGradBtn(rcSecondaryBtn, 12.0f, 0x251C28, 0x1A121D, hoverBtn == 8, pressedBtn == 8, "Cancel");
            drawGradBtn(rcPrimaryBtn,   12.0f, 0x2299FF, 0x8C58FF, hoverBtn == 7, pressedBtn == 7, "Retry Install");
        }
    }

    void mouseMove(const juce::MouseEvent& e) override {
        updateHover(e.position);
        repaint();
    }

    void mouseDown(const juce::MouseEvent& e) override {
        auto p = e.position;
        updateHover(p);
        pressedBtn = hoverBtn;

        if (rcMin.contains(p))   { if (cbMinimize) cbMinimize(); return; }
        if (rcClose.contains(p)) { if (cbClose) cbClose(); return; }
        if (rcSigLink.contains(p)) { juce::URL(kTelegramUrl).launchInDefaultBrowser(); return; }

        for (int i = 0; i < kNumSlides; ++i) {
            if (rcDots[i].contains(p)) { prevSlide = curSlide; curSlide = i; slideFade = 0.0f; slideTimerMs = 0.0; repaint(); return; }
        }

        if (page == PageState::TelegramGate) {
            auto launchTg = [&]() {
                juce::URL(kTelegramUrl).launchInDefaultBrowser();
                if (!tgOpened) tgWaitSec = 4.0f;
                tgOpened = true;
            };
            if (rcGateCard.contains(p) || rcSecondaryBtn.contains(p)) { launchTg(); repaint(); return; }
            if (rcGateChk.contains(p)) {
                if (tgOpened && tgWaitSec <= 0.0f) tgConfirmed = !tgConfirmed;
                repaint();
                return;
            }
            if (rcPrimaryBtn.contains(p)) {
                if (!tgOpened) { launchTg(); repaint(); return; }
                if (tgWaitSec <= 0.0f && tgConfirmed) { page = PageState::Ready; repaint(); return; }
                return;
            }
        } else if (page == PageState::Ready) {
            if (rcChk1.contains(p)) { optPresets = !optPresets; repaint(); return; }
            if (rcChk2.contains(p)) { optDesktop = !optDesktop; repaint(); return; }
            if (rcSecondaryBtn.contains(p)) { juce::URL(kTelegramUrl).launchInDefaultBrowser(); return; }
            if (rcPrimaryBtn.contains(p)) {
                page = PageState::Installing;
                installStep = 0;
                installProgress = 0.12f;
                statusText = "Preparing macOS VST3 + AudioUnit + App payload...";
                repaint();
                return;
            }
        } else if (page == PageState::Complete) {
            if (rcSecondaryBtn.contains(p)) { juce::URL(kTelegramUrl).launchInDefaultBrowser(); return; }
            if (rcPrimaryBtn.contains(p)) { if (cbClose) cbClose(); return; }
        } else if (page == PageState::Error) {
            if (rcSecondaryBtn.contains(p)) { if (cbClose) cbClose(); return; }
            if (rcPrimaryBtn.contains(p)) {
                page = PageState::Installing;
                installStep = 3;
                installProgress = 0.45f;
                statusText = "Retrying installation...";
                repaint();
                return;
            }
        }

        if (hoverBtn == 0) {
            draggingWin = true;
            dragStartScreen = e.getScreenPosition();
        }
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (draggingWin && cbDragWin) {
            auto delta = e.getScreenPosition() - dragStartScreen;
            dragStartScreen = e.getScreenPosition();
            cbDragWin(delta.x, delta.y);
        }
    }

    void mouseUp(const juce::MouseEvent&) override {
        pressedBtn = 0;
        draggingWin = false;
        repaint();
    }

private:
    void timerCallback() override {
        double nowMs = juce::Time::getMillisecondCounterHiRes();
        if (tgAutoPending && (nowMs - startMs >= 220.0)) {
            tgAutoPending = false;
            tgOpened = true;
            tgWaitSec = 4.0f;
            juce::URL(kTelegramUrl).launchInDefaultBrowser();
        }
        if (page == PageState::TelegramGate && tgOpened && tgWaitSec > 0.0f) {
            tgWaitSec = std::max(0.0f, tgWaitSec - 0.02f);
        }
        slideTimerMs += 20.0;
        if (slideTimerMs > 4200.0 && page == PageState::Ready) {
            slideTimerMs = 0.0;
            prevSlide = curSlide;
            curSlide = (curSlide + 1) % kNumSlides;
            slideFade = 0.0f;
        }
        if (slideFade < 1.0f) slideFade = std::min(1.0f, slideFade + 0.06f);

        if (page == PageState::Installing) {
            ++installStep;
            if (installStep == 2) {
                statusText = "Extracting Universal VST3 + AudioUnit + App...";
                installProgress = 0.35f;
            } else if (installStep == 6) {
                statusText = "Deploying Audio Plug-Ins & Refreshing CoreAudio...";
                installProgress = 0.72f;
            } else if (installStep == 10) {
                if (performInstall(false, {}, {})) {
                    installProgress = 1.0f;
                    page = PageState::Complete;
                } else {
                    page = PageState::Error;
                }
            }
        }
        repaint();
    }

    void updateHover(juce::Point<float> p) {
        hoverBtn = 0;
        if      (rcSigLink.contains(p))      hoverBtn = 1;
        else if (rcMin.contains(p))          hoverBtn = 2;
        else if (rcClose.contains(p))        hoverBtn = 3;
        else if (page == PageState::TelegramGate) {
            if      (rcGateCard.contains(p))     hoverBtn = 9;
            else if (rcGateChk.contains(p))      hoverBtn = 10;
            else if (rcPrimaryBtn.contains(p))   hoverBtn = 7;
            else if (rcSecondaryBtn.contains(p)) hoverBtn = 8;
        } else if (page == PageState::Ready) {
            if      (rcChk1.contains(p))         hoverBtn = 5;
            else if (rcChk2.contains(p))         hoverBtn = 6;
            else if (rcPrimaryBtn.contains(p))   hoverBtn = 7;
            else if (rcSecondaryBtn.contains(p)) hoverBtn = 8;
        } else if (page == PageState::Complete || page == PageState::Error) {
            if      (rcPrimaryBtn.contains(p))   hoverBtn = 7;
            else if (rcSecondaryBtn.contains(p)) hoverBtn = 8;
        }
        setMouseCursor(hoverBtn > 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    }

    void updateLayout() {
        rcLeftCard     = { 20.0f,  20.0f, 278.0f, 500.0f };
        rcRightCard    = { 314.0f, 20.0f, 486.0f, 500.0f };
        rcMin          = { 742.0f, 30.0f, 22.0f,  20.0f  };
        rcClose        = { 768.0f, 30.0f, 22.0f,  20.0f  };
        rcSigLink      = { 44.0f,  248.0f, 230.0f, 22.0f };
        rcPreviewBox   = { 338.0f, 62.0f, 438.0f, 170.0f };
        for (int i = 0; i < kNumSlides; ++i) {
            rcDots[i] = { 720.0f + i * 18.0f, 212.0f, 14.0f, 12.0f };
        }
        rcGateCard     = { 338.0f, 300.0f, 438.0f, 70.0f };
        rcGateChk      = { 338.0f, 384.0f, 438.0f, 30.0f };
        rcPathBox      = { 338.0f, 286.0f, 438.0f, 34.0f };
        rcChk1         = { 338.0f, 338.0f, 438.0f, 28.0f };
        rcChk2         = { 338.0f, 370.0f, 438.0f, 28.0f };
        rcSecondaryBtn = { 338.0f, 446.0f, 196.0f, 46.0f };
        rcPrimaryBtn   = { 548.0f, 446.0f, 228.0f, 46.0f };
    }

    static juce::File findPayloadZip() {
        auto exe = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
        auto resZip = exe.getParentDirectory().getSiblingFile("Resources").getChildFile("VoxPaintPayload.zip");
        if (resZip.existsAsFile()) return resZip;
        auto sibZip = exe.getSiblingFile("VoxPaintPayload.zip");
        if (sibZip.existsAsFile()) return sibZip;
        return {};
    }

    bool performInstall(bool sandboxOnly, const juce::File& stageBase, const juce::File& zipOverride) {
        juce::File zipFile = zipOverride.existsAsFile() ? zipOverride : findPayloadZip();
        if (!zipFile.existsAsFile()) {
            errorMsg = "VoxPaintPayload.zip was not found inside application resources.";
            return false;
        }

        juce::File tmpStage = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                  .getNonexistentChildFile("vp_mac_extract", "", false);
        tmpStage.createDirectory();
        bool extracted = false;
#if JUCE_MAC
        {
            juce::ChildProcess proc;
            juce::StringArray cmd{ "/usr/bin/ditto", "-x", "-k", zipFile.getFullPathName(), tmpStage.getFullPathName() };
            if (proc.start(cmd)) {
                proc.waitForProcessToFinish(60000);
                extracted = (proc.getExitCode() == 0);
            }
        }
#else
        {
            juce::ZipFile zf(zipFile);
            extracted = zf.uncompressTo(tmpStage, true).wasOk();
        }
#endif
        if (!extracted) {
            errorMsg = "Failed to extract VoxPaint Universal archive.";
            tmpStage.deleteRecursively();
            return false;
        }

        juce::File dstVst3 = sandboxOnly ? stageBase.getChildFile("VST3")        : vst3Root;
        juce::File dstAu   = sandboxOnly ? stageBase.getChildFile("Components")  : auRoot;
        juce::File dstApp  = sandboxOnly ? stageBase.getChildFile("Applications"): appRoot;
        dstVst3.createDirectory();
        dstAu.createDirectory();
        dstApp.createDirectory();

        auto copyBundle = [&](const juce::String& name, const juce::File& targetDir) -> bool {
            juce::File srcB = tmpStage.getChildFile(name);
            if (!srcB.exists()) srcB = tmpStage.getChildFile("dist-mac").getChildFile(name);
            if (!srcB.exists()) return false;
            juce::File dstB = targetDir.getChildFile(name);
            dstB.deleteRecursively();
#if JUCE_MAC
            juce::ChildProcess cp;
            if (cp.start(juce::StringArray{ "/usr/bin/ditto", srcB.getFullPathName(), dstB.getFullPathName() })) {
                cp.waitForProcessToFinish(30000);
                return cp.getExitCode() == 0;
            }
            return false;
#else
            return srcB.copyDirectoryTo(dstB);
#endif
        };

        bool okV = copyBundle("VoxPaint.vst3", dstVst3);
        bool okA = true, okP = true;
        if (tmpStage.getChildFile("VoxPaint.component").exists() || tmpStage.getChildFile("dist-mac").getChildFile("VoxPaint.component").exists())
            okA = copyBundle("VoxPaint.component", dstAu);
        if (tmpStage.getChildFile("VoxPaint.app").exists() || tmpStage.getChildFile("dist-mac").getChildFile("VoxPaint.app").exists())
            okP = copyBundle("VoxPaint.app", dstApp);

        tmpStage.deleteRecursively();
        if (!okV || !okA || !okP) {
            errorMsg = "Could not copy VoxPaint bundles into target directories.";
            return false;
        }

#if JUCE_MAC
        {
            juce::ChildProcess xa;
            xa.start(juce::StringArray{
                "/usr/bin/xattr", "-cr",
                dstVst3.getChildFile("VoxPaint.vst3").getFullPathName(),
                dstAu.getChildFile("VoxPaint.component").getFullPathName(),
                dstApp.getChildFile("VoxPaint.app").getFullPathName()
            });
            xa.waitForProcessToFinish(10000);
        }
#endif
        if (sandboxOnly) return true;

#if JUCE_MAC
        {
            juce::ChildProcess ka;
            ka.start(juce::StringArray{ "/usr/bin/killall", "-9", "AudioComponentRegistrar" });
            ka.waitForProcessToFinish(5000);
        }
#endif
        if (optPresets) {
            auto home = juce::File::getSpecialLocation(juce::File::userHomeDirectory);
            home.getChildFile("Library/Application Support/VoxPaint/Presets").createDirectory();
        }
        if (optDesktop) {
            auto desktop = juce::File::getSpecialLocation(juce::File::userDesktopDirectory);
#if JUCE_MAC
            auto linkFile = desktop.getChildFile("Team Audio Wave.webloc");
            linkFile.replaceWithText(
                "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                "<plist version=\"1.0\"><dict><key>URL</key><string>https://t.me/AudioWavePro</string></dict></plist>\n");
#else
            auto linkFile = desktop.getChildFile("Team Audio Wave.url");
            linkFile.replaceWithText("[InternetShortcut]\r\nURL=https://t.me/AudioWavePro\r\n");
#endif
        }
        return true;
    }

    bool headlessTest = false;
    juce::Image orbImg;
    juce::Image bgImgs[kNumSlides];
    juce::Path logoPill, logoDark, logoWhite;

    PageState page = PageState::TelegramGate;
    bool tgAutoPending = false;
    bool tgOpened = false;
    bool tgConfirmed = false;
    float tgWaitSec = 4.0f;
    double startMs = 0.0;

    juce::File vst3Root, auRoot, appRoot;
    juce::String statusText = "Ready to install VoxPaint";
    juce::String errorMsg;
    bool optPresets = true;
    bool optDesktop = true;
    float installProgress = 0.0f;
    int installStep = 0;

    int curSlide = 0, prevSlide = 0;
    float slideFade = 1.0f;
    double slideTimerMs = 0.0;

    int hoverBtn = 0, pressedBtn = 0;
    bool draggingWin = false;
    juce::Point<int> dragStartScreen;

    juce::Rectangle<float> rcLeftCard, rcRightCard, rcMin, rcClose, rcSigLink, rcPreviewBox;
    juce::Rectangle<float> rcDots[kNumSlides], rcGateCard, rcGateChk, rcPathBox, rcChk1, rcChk2, rcSecondaryBtn, rcPrimaryBtn;

    std::function<void()> cbMinimize, cbClose;
    std::function<void(int, int)> cbDragWin;
};

class InstallerWindow final : public juce::DocumentWindow {
public:
    explicit InstallerWindow(InstallerView* v)
        : juce::DocumentWindow("VoxPaint Setup - Team Audio Wave", colRGB(0x0B081B), 0) {
        setUsingNativeTitleBar(false);
        setTitleBarHeight(0);
        setResizable(false, false);
        setContentOwned(v, true);
        v->setWindowCallbacks(
            [this]() { setMinimised(true); },
            []() { juce::JUCEApplication::getInstance()->systemRequestedQuit(); },
            [this](int dx, int dy) { setTopLeftPosition(getX() + dx, getY() + dy); }
        );
        centreWithSize(kInstW, kInstH);
        setVisible(true);
    }

    void closeButtonPressed() override {
        juce::JUCEApplication::getInstance()->systemRequestedQuit();
    }
};

class VoxPaintMacInstallerApp final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override    { return "Install VoxPaint"; }
    const juce::String getApplicationVersion() override { return "1.0.0"; }

    void initialise(const juce::String& cmdLine) override {
        juce::StringArray args = juce::StringArray::fromTokens(cmdLine, true);
        if (args.size() >= 2 && args[0] == "--test-verify") {
            juce::File stage(args[1].unquoted());
            juce::File zipOverride = (args.size() >= 3) ? juce::File(args[2].unquoted()) : juce::File();
            InstallerView view(true);
            bool ok = view.executeTestVerify(stage, zipOverride);
            setApplicationReturnValue(ok ? 0 : 3);
            quit();
            return;
        }
        win = std::make_unique<InstallerWindow>(new InstallerView(false));
    }

    void shutdown() override { win.reset(); }

private:
    std::unique_ptr<InstallerWindow> win;
};

} // namespace vpinst

START_JUCE_APPLICATION(vpinst::VoxPaintMacInstallerApp)
