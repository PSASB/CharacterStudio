#include "StudioUI.h"
#include "../motion_matching/Trajectory.h"
#include "../rig/Skeleton.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cs {

// Exact layout metrics matching the MotionStudio reference screenshot
static constexpr float kTitleBarH = 30.0f;
static constexpr float kToolbarH  = 48.0f;
static constexpr float kTopChromeH = kTitleBarH + kToolbarH;
static constexpr float kLeftPanelW  = 268.0f;
static constexpr float kRightPanelW = 268.0f;
static constexpr float kBottomBarH  = 44.0f;

// Exact colors matching the reference screenshot
static const ImU32 kColTitleBg     = IM_COL32(18, 21, 27, 255);    // #12151B
static const ImU32 kColPanelBg     = IM_COL32(22, 25, 32, 255);    // #161920
static const ImU32 kColCardBg      = IM_COL32(28, 32, 41, 255);    // #1C2029
static const ImU32 kColHoverBg     = IM_COL32(36, 42, 53, 255);    // #242A35
static const ImU32 kColActiveBg    = IM_COL32(43, 51, 64, 255);    // #2B3340
static const ImU32 kColBlueBg      = IM_COL32(28, 52, 82, 255);    // #1C3452
static const ImU32 kColBlueBorder  = IM_COL32(58, 134, 224, 255);  // #3A86E0
static const ImU32 kColBorder      = IM_COL32(43, 49, 60, 255);    // #2B313C
static const ImU32 kColTextHi      = IM_COL32(232, 236, 242, 255); // #E8ECF2
static const ImU32 kColTextMid     = IM_COL32(170, 179, 194, 255); // #AAB3C2
static const ImU32 kColTextDim     = IM_COL32(124, 133, 148, 255); // #7C8594
static const ImU32 kColTrack       = IM_COL32(48, 54, 66, 255);    // #303642
static const ImU32 kColKnob        = IM_COL32(150, 160, 176, 255); // #96A0B0

void GetStudioViewportRect(float winW, float winH, float& outX, float& outY, float& outW, float& outH) {
    outX = kLeftPanelW;
    outY = kTopChromeH;
    outW = std::max(100.0f, winW - kLeftPanelW - kRightPanelW);
    outH = std::max(100.0f, winH - kTopChromeH - kBottomBarH);
}

// Custom crisp circular-knob horizontal slider (exact match to reference Material & Sky sliders)
static bool RefSlider(const char* id, const char* label, float* value, float minV, float maxV, const char* valueFmt = nullptr) {
    const float w = ImGui::GetContentRegionAvail().x;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddText(p0, kColTextMid, label);
    if (valueFmt) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), valueFmt, *value);
        const float tw = ImGui::CalcTextSize(buf).x;
        dl->AddText(ImVec2(p0.x + w - tw, p0.y), kColTextHi, buf);
    }

    const float trackY = p0.y + 23.0f;
    const float knobR = 5.8f;
    ImGui::SetCursorScreenPos(ImVec2(p0.x, p0.y + 13.0f));
    ImGui::InvisibleButton(id, ImVec2(w, 19.0f));
    bool changed = false;
    if (ImGui::IsItemActive()) {
        const float t = Clamp((ImGui::GetIO().MousePos.x - (p0.x + knobR)) / std::max(1.0f, w - knobR * 2.0f), 0.0f, 1.0f);
        *value = minV + t * (maxV - minV);
        changed = true;
    }

    const float norm = Clamp((*value - minV) / (maxV - minV), 0.0f, 1.0f);
    const float kx = p0.x + knobR + norm * (w - knobR * 2.0f);
    dl->AddLine(ImVec2(p0.x, trackY), ImVec2(p0.x + w, trackY), kColTrack, 2.0f);
    dl->AddLine(ImVec2(p0.x, trackY), ImVec2(kx, trackY), IM_COL32(96, 108, 126, 255), 2.0f);
    dl->AddCircleFilled(ImVec2(kx, trackY), ImGui::IsItemHovered() || ImGui::IsItemActive() ? knobR + 1.0f : knobR,
                        ImGui::IsItemActive() ? kColTextHi : kColKnob, 20);
    ImGui::Dummy(ImVec2(0.0f, 2.0f));
    return changed;
}

// Custom iOS-style pill toggle switch (exact match to reference SSAO/SSR/Bloom/Bokeh DoF/AgX)
static bool RefToggle(const char* id, const char* label, bool* on) {
    const float w = ImGui::GetContentRegionAvail().x;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float rowH = 26.0f;
    ImGui::InvisibleButton(id, ImVec2(w, rowH));
    bool clicked = false;
    if (ImGui::IsItemClicked()) {
        *on = !*on;
        clicked = true;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddText(ImVec2(p0.x, p0.y + 5.0f), kColTextMid, label);

    const float swW = 34.0f, swH = 18.0f;
    const ImVec2 sp0(p0.x + w - swW, p0.y + 4.0f);
    const ImVec2 sp1(sp0.x + swW, sp0.y + swH);
    const ImU32 trackCol = *on ? IM_COL32(92, 104, 122, 255) : IM_COL32(42, 47, 58, 255);
    dl->AddRectFilled(sp0, sp1, trackCol, swH * 0.5f);
    const float cx = *on ? (sp1.x - swH * 0.5f) : (sp0.x + swH * 0.5f);
    dl->AddCircleFilled(ImVec2(cx, (sp0.y + sp1.y) * 0.5f), swH * 0.5f - 2.5f,
                        *on ? kColTextHi : IM_COL32(142, 150, 165, 255), 18);
    return clicked;
}

// Draws a crisp segmented pill bar with vertical hairline dividers
static int DrawSegmentedBar(const char* idPrefix, const char* const* items, int count, int activeIdx, const ImVec2& pos, float height, bool blueActive = false, bool showCyanDot = false) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    std::vector<float> widths(count);
    float totalW = 0.0f;
    for (int i = 0; i < count; ++i) {
        widths[i] = ImGui::CalcTextSize(items[i]).x + 24.0f;
        totalW += widths[i];
    }
    const ImVec2 end(pos.x + totalW, pos.y + height);
    dl->AddRectFilled(pos, end, kColCardBg, 6.0f);

    int clicked = -1;
    float cx = pos.x;
    for (int i = 0; i < count; ++i) {
        const ImVec2 b0(cx, pos.y);
        const ImVec2 b1(cx + widths[i], pos.y + height);
        ImGui::SetCursorScreenPos(b0);
        char bid[64];
        std::snprintf(bid, sizeof(bid), "%s_%d", idPrefix, i);
        ImGui::InvisibleButton(bid, ImVec2(widths[i], height));
        const bool hov = ImGui::IsItemHovered();
        const bool act = (i == activeIdx);
        if (ImGui::IsItemClicked()) clicked = i;

        if (act) {
            dl->AddRectFilled(ImVec2(b0.x + 1, b0.y + 1), ImVec2(b1.x - 1, b1.y - 1),
                              blueActive ? kColBlueBg : kColActiveBg, 5.0f);
            if (blueActive) {
                dl->AddRect(ImVec2(b0.x + 1, b0.y + 1), ImVec2(b1.x - 1, b1.y - 1), kColBlueBorder, 5.0f, 0, 1.0f);
            }
        } else if (hov) {
            dl->AddRectFilled(ImVec2(b0.x + 1, b0.y + 1), ImVec2(b1.x - 1, b1.y - 1), kColHoverBg, 5.0f);
        }

        const ImVec2 tsz = ImGui::CalcTextSize(items[i]);
        dl->AddText(ImVec2(b0.x + (widths[i] - tsz.x) * 0.5f, b0.y + (height - tsz.y) * 0.5f),
                    act ? kColTextHi : kColTextMid, items[i]);

        if (i + 1 < count) {
            dl->AddLine(ImVec2(b1.x, b0.y + 6.0f), ImVec2(b1.x, b1.y - 6.0f), kColBorder, 1.0f);
        }
        if (act && showCyanDot) {
            dl->AddCircleFilled(ImVec2(b1.x - 2.0f, b0.y + 2.0f), 3.0f, IM_COL32(96, 200, 255, 255), 12);
        }
        cx += widths[i];
    }
    dl->AddRect(pos, end, kColBorder, 6.0f, 0, 1.0f);
    return clicked;
}

static void DrawStudioLogo(ImDrawList* dl, const ImVec2& p) {
    // Minimal 3D cube hexagon icon matching reference
    const float r = 10.0f;
    ImVec2 pts[6];
    for (int i = 0; i < 6; ++i) {
        const float a = -1.5707963f + i * 1.0471975f;
        pts[i] = ImVec2(p.x + std::cos(a) * r, p.y + std::sin(a) * r);
    }
    dl->AddConvexPolyFilled(pts, 6, IM_COL32(42, 48, 60, 255));
    dl->AddLine(pts[0], pts[1], IM_COL32(180, 192, 212, 255), 1.3f);
    dl->AddLine(pts[1], pts[2], IM_COL32(130, 142, 162, 255), 1.3f);
    dl->AddLine(pts[2], pts[3], IM_COL32(100, 110, 128, 255), 1.3f);
    dl->AddLine(pts[3], pts[4], IM_COL32(120, 132, 150, 255), 1.3f);
    dl->AddLine(pts[4], pts[5], IM_COL32(170, 182, 202, 255), 1.3f);
    dl->AddLine(pts[5], pts[0], IM_COL32(215, 224, 238, 255), 1.3f);
    dl->AddLine(p, pts[1], IM_COL32(180, 192, 212, 200), 1.1f);
    dl->AddLine(p, pts[3], IM_COL32(110, 122, 140, 200), 1.1f);
    dl->AddLine(p, pts[5], IM_COL32(200, 210, 228, 200), 1.1f);
}

static void DrawCameraIcon(ImDrawList* dl, const ImVec2& c) {
    dl->AddCircle(c, 7.0f, kColTextMid, 18, 1.3f);
    dl->AddCircle(c, 3.2f, kColTextMid, 14, 1.2f);
    for (int i = 0; i < 6; ++i) {
        const float a = i * 1.0471975f;
        dl->AddLine(ImVec2(c.x + std::cos(a) * 3.2f, c.y + std::sin(a) * 3.2f),
                    ImVec2(c.x + std::cos(a + 0.5f) * 6.8f, c.y + std::sin(a + 0.5f) * 6.8f), kColTextDim, 1.0f);
    }
}

static void DrawGearIcon(ImDrawList* dl, const ImVec2& c) {
    for (int i = 0; i < 8; ++i) {
        const float a = i * 0.785398f;
        dl->AddLine(ImVec2(c.x + std::cos(a) * 5.0f, c.y + std::sin(a) * 5.0f),
                    ImVec2(c.x + std::cos(a) * 7.6f, c.y + std::sin(a) * 7.6f), kColTextMid, 2.0f);
    }
    dl->AddCircleFilled(c, 5.2f, kColTextMid, 16);
    dl->AddCircleFilled(c, 2.5f, kColCardBg, 14);
}

static void DrawHeaderWithChevron(ImDrawList* dl, const char* title, const ImVec2& pos, float panelInnerW) {
    dl->AddText(pos, kColTextHi, title);
    const float cx = pos.x + panelInnerW - 8.0f;
    const float cy = pos.y + 7.5f;
    dl->AddLine(ImVec2(cx - 4.0f, cy - 2.0f), ImVec2(cx, cy + 2.0f), kColTextMid, 1.4f);
    dl->AddLine(ImVec2(cx, cy + 2.0f), ImVec2(cx + 4.0f, cy - 2.0f), kColTextMid, 1.4f);
}

static void DrawOrientationGizmo(ImDrawList* dl, const StudioState& /*state*/, const ImVec2& c) {
    const float len = 24.0f;
    const ImVec2 py(c.x, c.y - len);
    const ImVec2 ny(c.x, c.y + len);
    const ImVec2 nx(c.x - len, c.y);
    const ImVec2 px(c.x + len, c.y);

    dl->AddLine(c, nx, IM_COL32(180, 62, 62, 200), 1.6f);
    dl->AddLine(c, ny, IM_COL32(62, 112, 200, 200), 1.6f);
    dl->AddLine(c, py, IM_COL32(66, 135, 245, 255), 1.8f);
    dl->AddLine(c, px, IM_COL32(220, 74, 74, 255), 1.8f);

    dl->AddCircleFilled(nx, 4.5f, IM_COL32(185, 62, 62, 220), 14);
    dl->AddCircleFilled(ny, 4.5f, IM_COL32(58, 108, 205, 220), 14);
    dl->AddCircleFilled(c, 5.2f, IM_COL32(118, 186, 68, 255), 16);
    dl->AddCircleFilled(py, 7.6f, IM_COL32(66, 135, 245, 255), 18);
    dl->AddText(ImVec2(py.x - 3.5f, py.y - 6.8f), IM_COL32(255, 255, 255, 255), "Y");
    dl->AddCircleFilled(px, 7.6f, IM_COL32(214, 72, 72, 255), 18);
    dl->AddText(ImVec2(px.x - 3.5f, px.y - 6.8f), IM_COL32(255, 255, 255, 255), "Z");
}

// Studio cyclorama panorama HDRI preview with draggable Key / Rim / Fill labeled pins
static void DrawStudioHdriBox(StudioState& state, float w, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + w, p0.y + h);

    // Rich studio softbox cyclorama interior
    dl->AddRectFilledMultiColor(p0, p1,
        IM_COL32(28, 30, 36, 255), IM_COL32(24, 26, 30, 255),
        IM_COL32(46, 48, 52, 255), IM_COL32(36, 38, 42, 255));
    // Curved white studio infinity sweep inside panorama
    dl->AddRectFilled(ImVec2(p0.x + w * 0.28f, p0.y + h * 0.38f), ImVec2(p0.x + w * 0.72f, p0.y + h * 0.96f),
                      IM_COL32(205, 208, 212, 220), 18.0f);
    // Overhead softbox panels
    dl->AddRectFilled(ImVec2(p0.x + w * 0.14f, p0.y + 8), ImVec2(p0.x + w * 0.36f, p0.y + 18), IM_COL32(255, 255, 255, 210), 4.0f);
    dl->AddRectFilled(ImVec2(p0.x + w * 0.44f, p0.y + 5), ImVec2(p0.x + w * 0.60f, p0.y + 14), IM_COL32(255, 255, 255, 235), 4.0f);
    dl->AddRectFilled(ImVec2(p0.x + w * 0.68f, p0.y + 10), ImVec2(p0.x + w * 0.88f, p0.y + 20), IM_COL32(230, 240, 255, 200), 4.0f);
    // Dark side light flags / stands
    dl->AddRectFilled(ImVec2(p0.x + 12, p0.y + h * 0.28f), ImVec2(p0.x + w * 0.19f, p0.y + h * 0.85f), IM_COL32(14, 15, 18, 230), 2.0f);
    dl->AddRectFilled(ImVec2(p0.x + w * 0.78f, p0.y + h * 0.26f), ImVec2(p0.x + w * 0.89f, p0.y + h * 0.84f), IM_COL32(14, 15, 18, 220), 2.0f);
    // Side rim highlight bar on right
    dl->AddRectFilled(ImVec2(p0.x + w * 0.88f, p0.y + h * 0.35f), ImVec2(p0.x + w * 0.96f, p0.y + h * 0.72f), IM_COL32(190, 215, 245, 130), 3.0f);
    dl->AddRect(p0, p1, kColBorder, 8.0f, 0, 1.0f);

    static int activePin = -1;
    ImGui::InvisibleButton("sky_hdri_box", ImVec2(w, h));
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (ImGui::IsItemActive() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        float best = 20.0f;
        activePin = -1;
        for (int i = 0; i < 3; ++i) {
            const ImVec2 lp(p0.x + state.lights[i].u * w, p0.y + state.lights[i].v * h);
            const float d = std::hypot(mouse.x - lp.x, mouse.y - lp.y);
            if (d < best) { best = d; activePin = i; }
        }
    }
    if (activePin >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        state.lights[activePin].u = Clamp((mouse.x - p0.x) / w, 0.08f, 0.88f);
        state.lights[activePin].v = Clamp((mouse.y - p0.y) / h, 0.14f, 0.86f);
        state.ptAccumSamples = 0;
    } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        activePin = -1;
    }

    const ImU32 pinCols[3] = {
        IM_COL32(245, 176, 65, 255),  // Key (amber)
        IM_COL32(56, 176, 248, 255),  // Rim (blue)
        IM_COL32(215, 220, 228, 255)  // Fill (silver-white)
    };
    for (int i = 0; i < 3; ++i) {
        const auto& L = state.lights[i];
        const ImVec2 lp(p0.x + L.u * w, p0.y + L.v * h);
        dl->AddCircleFilled(lp, 10.0f, (pinCols[i] & 0x00FFFFFF) | 0x44000000, 18);
        dl->AddCircleFilled(lp, 5.8f, pinCols[i], 18);
        dl->AddCircle(lp, 6.4f, IM_COL32(255, 255, 255, 220), 18, 1.0f);

        const ImVec2 tsz = ImGui::CalcTextSize(L.name);
        const ImVec2 tag0(lp.x + 10.0f, lp.y - 8.5f);
        const ImVec2 tag1(tag0.x + tsz.x + 10.0f, lp.y + 8.5f);
        dl->AddRectFilled(tag0, tag1, IM_COL32(14, 16, 20, 215), 4.0f);
        dl->AddText(ImVec2(tag0.x + 5.0f, tag0.y + 1.5f), kColTextHi, L.name);
    }
    ImGui::Dummy(ImVec2(w, 8.0f));
}

static void DrawOutlinerRow(const char* id, int idx, const char* label, int indent, bool hasArrow, bool expanded, int& selectedIdx, const char* iconType) {
    const float w = ImGui::GetContentRegionAvail().x;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float rowH = 27.0f;
    ImGui::InvisibleButton(id, ImVec2(w, rowH));
    if (ImGui::IsItemClicked()) selectedIdx = idx;
    const bool sel = (selectedIdx == idx);
    const bool hov = ImGui::IsItemHovered();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (sel) {
        dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + rowH), IM_COL32(39, 46, 58, 255), 5.0f);
        dl->AddRect(p0, ImVec2(p0.x + w, p0.y + rowH), IM_COL32(58, 67, 82, 255), 5.0f);
    } else if (hov) {
        dl->AddRectFilled(p0, ImVec2(p0.x + w, p0.y + rowH), kColHoverBg, 5.0f);
    }

    const float x = p0.x + 8.0f + indent * 16.0f;
    const float cy = p0.y + rowH * 0.5f;
    if (hasArrow) {
        if (expanded) {
            dl->AddTriangleFilled(ImVec2(x, cy - 2), ImVec2(x + 6, cy - 2), ImVec2(x + 3, cy + 3), kColTextMid);
        } else {
            dl->AddTriangleFilled(ImVec2(x + 1, cy - 3), ImVec2(x + 6, cy), ImVec2(x + 1, cy + 3), kColTextMid);
        }
    }
    const float ix = x + 16.0f;
    if (iconType[0] == 'p') { // Character icon
        dl->AddCircleFilled(ImVec2(ix, cy - 4), 2.5f, kColTextMid, 12);
        dl->AddLine(ImVec2(ix - 4, cy + 1), ImVec2(ix + 4, cy + 1), kColTextMid, 1.4f);
        dl->AddLine(ImVec2(ix, cy - 1), ImVec2(ix, cy + 4), kColTextMid, 1.4f);
        dl->AddLine(ImVec2(ix, cy + 4), ImVec2(ix - 3, cy + 8), kColTextMid, 1.3f);
        dl->AddLine(ImVec2(ix, cy + 4), ImVec2(ix + 3, cy + 8), kColTextMid, 1.3f);
    } else if (iconType[0] == 'f') { // Floor icon
        dl->AddRectFilled(ImVec2(ix - 5, cy - 2), ImVec2(ix + 5, cy + 4), IM_COL32(140, 150, 166, 200), 1.5f);
        dl->AddTriangleFilled(ImVec2(ix - 6, cy - 1), ImVec2(ix + 6, cy - 1), ImVec2(ix, cy - 5), kColTextHi);
    } else if (iconType[0] == 'l') { // Light bulb icon
        dl->AddCircleFilled(ImVec2(ix, cy - 1), 4.0f, kColTextMid, 14);
        dl->AddRectFilled(ImVec2(ix - 2, cy + 3), ImVec2(ix + 2, cy + 6), kColTextDim, 1.0f);
    } else if (iconType[0] == 'r') { // Rim sun icon
        dl->AddCircleFilled(ImVec2(ix, cy), 3.0f, kColTextMid, 12);
        for (int i = 0; i < 8; ++i) {
            const float a = i * 0.7854f;
            dl->AddLine(ImVec2(ix + std::cos(a) * 4.5f, cy + std::sin(a) * 4.5f),
                        ImVec2(ix + std::cos(a) * 6.5f, cy + std::sin(a) * 6.5f), kColTextDim, 1.1f);
        }
    }
    dl->AddText(ImVec2(ix + 14.0f, p0.y + 6.0f), sel ? kColTextHi : kColTextMid, label);
}

void DrawArtisticStudioUI(StudioState& state, const Pose& /*pose*/, float fps, const UiCallbacks& cb) {
    const ImGuiIO& io = ImGui::GetIO();
    const float W = io.DisplaySize.x;
    const float H = io.DisplaySize.y;
    const ImGuiWindowFlags shellFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                        ImGuiWindowFlags_NoScrollbar;

    // -------------------------------------------------------------------------
    // 1. TOP TITLE BAR + MAIN TOOLBAR
    // -------------------------------------------------------------------------
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(ImVec2(W, kTopChromeH));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.071f, 0.082f, 0.106f, 1.0f));
    if (ImGui::Begin("##top_chrome", nullptr, shellFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Title bar window buttons (_ [] X)
        const float btnW = 42.0f;
        const float bx0 = W - btnW * 3.0f;
        ImGui::SetCursorScreenPos(ImVec2(bx0, 0));
        if (ImGui::InvisibleButton("win_min", ImVec2(btnW, kTitleBarH)) && cb.onWinMinimize) cb.onWinMinimize();
        if (ImGui::IsItemHovered()) dl->AddRectFilled(ImVec2(bx0, 0), ImVec2(bx0 + btnW, kTitleBarH), kColHoverBg);
        dl->AddLine(ImVec2(bx0 + 16, kTitleBarH * 0.5f), ImVec2(bx0 + 26, kTitleBarH * 0.5f), kColTextMid, 1.2f);

        ImGui::SetCursorScreenPos(ImVec2(bx0 + btnW, 0));
        if (ImGui::InvisibleButton("win_max", ImVec2(btnW, kTitleBarH)) && cb.onWinMaximize) cb.onWinMaximize();
        if (ImGui::IsItemHovered()) dl->AddRectFilled(ImVec2(bx0 + btnW, 0), ImVec2(bx0 + btnW * 2, kTitleBarH), kColHoverBg);
        dl->AddRect(ImVec2(bx0 + btnW + 16, 10), ImVec2(bx0 + btnW + 26, 20), kColTextMid, 0.0f, 0, 1.2f);

        ImGui::SetCursorScreenPos(ImVec2(bx0 + btnW * 2, 0));
        if (ImGui::InvisibleButton("win_cls", ImVec2(btnW, kTitleBarH)) && cb.onWinClose) cb.onWinClose();
        if (ImGui::IsItemHovered()) dl->AddRectFilled(ImVec2(bx0 + btnW * 2, 0), ImVec2(W, kTitleBarH), IM_COL32(196, 43, 28, 255));
        dl->AddLine(ImVec2(bx0 + btnW * 2 + 16, 10), ImVec2(bx0 + btnW * 2 + 26, 20), kColTextHi, 1.3f);
        dl->AddLine(ImVec2(bx0 + btnW * 2 + 26, 10), ImVec2(bx0 + btnW * 2 + 16, 20), kColTextHi, 1.3f);

        // Divider between titlebar & toolbar
        const float ty = kTitleBarH;
        dl->AddRectFilled(ImVec2(0, ty), ImVec2(W, kTopChromeH), kColPanelBg);
        dl->AddLine(ImVec2(0, ty), ImVec2(W, ty), IM_COL32(28, 33, 42, 255), 1.0f);
        dl->AddLine(ImVec2(0, kTopChromeH - 1), ImVec2(W, kTopChromeH - 1), kColBorder, 1.0f);

        // Left: Logo + MotionStudio
        DrawStudioLogo(dl, ImVec2(24, ty + kToolbarH * 0.5f));
        dl->AddText(ImVec2(44, ty + 16), kColTextHi, "MotionStudio");

        // Center: Import | Rig | Animate | Motion Match | Export
        const char* modes[] = {"Import", "Rig", "Animate", "Motion Match", "Export"};
        float modeBarW = 0.0f;
        for (auto* m : modes) modeBarW += ImGui::CalcTextSize(m).x + 24.0f;
        const int mClick = DrawSegmentedBar("mode_tab", modes, 5, static_cast<int>(state.mode),
                                            ImVec2((W - modeBarW) * 0.5f, ty + 9.0f), 30.0f, false, false);
        if (mClick >= 0) {
            state.mode = static_cast<WorkspaceMode>(mClick);
            if (state.mode == WorkspaceMode::Import && cb.onImportAsset) cb.onImportAsset();
            if (state.mode == WorkspaceMode::Export && cb.onExportBundle) cb.onExportBundle();
        }

        // Right: Raster | Hybrid RTX | Path Trace  +  RTX 3060 • 256 SPP  +  Camera button
        const char* renders[] = {"Raster", "Hybrid RTX", "Path Trace"};
        char statText[48];
        if (state.renderMode == RenderMode::PathTrace) {
            std::snprintf(statText, sizeof(statText), "RTX 3060  •  %d SPP", state.ptAccumSamples);
        } else {
            std::snprintf(statText, sizeof(statText), "RTX 3060  •  %.0f FPS", fps);
        }
        const float statW = ImGui::CalcTextSize(statText).x + 20.0f;
        const float camBtnW = 30.0f;
        float renderBarW = 0.0f;
        for (auto* r : renders) renderBarW += ImGui::CalcTextSize(r).x + 24.0f;
        const float rightStart = W - 14.0f - camBtnW - 8.0f - statW - 8.0f - renderBarW;

        const int rClick = DrawSegmentedBar("render_tab", renders, 3, static_cast<int>(state.renderMode),
                                            ImVec2(rightStart, ty + 9.0f), 30.0f, true, state.renderMode == RenderMode::PathTrace);
        if (rClick >= 0) {
            state.renderMode = static_cast<RenderMode>(rClick);
            if (state.renderMode == RenderMode::PathTrace) state.ptAccumSamples = 0;
        }

        const ImVec2 st0(rightStart + renderBarW + 8.0f, ty + 9.0f);
        const ImVec2 st1(st0.x + statW, st0.y + 30.0f);
        dl->AddRectFilled(st0, st1, kColCardBg, 6.0f);
        dl->AddRect(st0, st1, kColBorder, 6.0f);
        dl->AddText(ImVec2(st0.x + 10.0f, st0.y + 7.5f), kColTextMid, statText);

        const ImVec2 c0(st1.x + 8.0f, ty + 9.0f);
        ImGui::SetCursorScreenPos(c0);
        if (ImGui::InvisibleButton("btn_cam_capture", ImVec2(camBtnW, 30.0f)) && cb.onCaptureScreenshot) {
            cb.onCaptureScreenshot();
        }
        dl->AddRectFilled(c0, ImVec2(c0.x + camBtnW, c0.y + 30.0f), ImGui::IsItemHovered() ? kColHoverBg : kColCardBg, 6.0f);
        dl->AddRect(c0, ImVec2(c0.x + camBtnW, c0.y + 30.0f), kColBorder, 6.0f);
        DrawCameraIcon(dl, ImVec2(c0.x + camBtnW * 0.5f, c0.y + 15.0f));
    }
    ImGui::End();
    ImGui::PopStyleColor();

    // -------------------------------------------------------------------------
    // 2. LEFT DOCKED PANEL (SCENE OUTLINER + MATERIAL INSPECTOR)
    // -------------------------------------------------------------------------
    ImGui::SetNextWindowPos(ImVec2(0, kTopChromeH));
    ImGui::SetNextWindowSize(ImVec2(kLeftPanelW, H - kTopChromeH));
    if (ImGui::Begin("##left_panel", nullptr, shellFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddLine(ImVec2(kLeftPanelW - 1, kTopChromeH), ImVec2(kLeftPanelW - 1, H), kColBorder, 1.0f);

        ImGui::SetCursorPos(ImVec2(14, 14));
        const float outlinerH = (H - kTopChromeH) * 0.36f;
        ImGui::BeginChild("##outliner_zone", ImVec2(kLeftPanelW - 28.0f, outlinerH), false, ImGuiWindowFlags_NoScrollbar);
        DrawHeaderWithChevron(ImGui::GetWindowDrawList(), "SCENE OUTLINER", ImGui::GetCursorScreenPos(), kLeftPanelW - 28.0f);
        ImGui::Dummy(ImVec2(0, 22));
        DrawOutlinerRow("o_hero", 0, state.loadedAssetName.c_str(), 0, true, state.heroNodeOpen, state.selectedOutlinerItem, "p");
        DrawOutlinerRow("o_skel", 1, "Skeleton_65B", 1, true, false, state.selectedOutlinerItem, "p");
        DrawOutlinerRow("o_flr",  2, "Studio_Floor", 0, true, state.floorNodeOpen, state.selectedOutlinerItem, "f");
        DrawOutlinerRow("o_key",  3, "Key_Light",    0, false, false, state.selectedOutlinerItem, "l");
        DrawOutlinerRow("o_rim",  4, "Rim_Light",    0, false, false, state.selectedOutlinerItem, "r");
        ImGui::EndChild();

        const float splitFrac = 0.41f;
        const float divY = kTopChromeH + (H - kTopChromeH) * splitFrac;
        dl->AddLine(ImVec2(0, divY), ImVec2(kLeftPanelW - 1, divY), kColBorder, 1.0f);

        ImGui::SetCursorPos(ImVec2(14, (H - kTopChromeH) * splitFrac + 14.0f));
        ImGui::BeginChild("##mat_zone", ImVec2(kLeftPanelW - 28.0f, (H - kTopChromeH) * (1.0f - splitFrac) - 20.0f), false, ImGuiWindowFlags_NoScrollbar);
        ImDrawList* mdl = ImGui::GetWindowDrawList();
        DrawHeaderWithChevron(mdl, "MATERIAL INSPECTOR", ImGui::GetCursorScreenPos(), kLeftPanelW - 28.0f);
        ImGui::Dummy(ImVec2(0, 22));

        // PBR Material header card with shaded sphere icon
        const ImVec2 mc0 = ImGui::GetCursorScreenPos();
        const ImVec2 mc1(mc0.x + kLeftPanelW - 28.0f, mc0.y + 34.0f);
        mdl->AddRectFilled(mc0, mc1, kColCardBg, 6.0f);
        mdl->AddRect(mc0, mc1, kColBorder, 6.0f);
        mdl->AddCircleFilled(ImVec2(mc0.x + 19, mc0.y + 17), 9.0f, IM_COL32(42, 46, 54, 255), 20);
        mdl->AddCircleFilled(ImVec2(mc0.x + 16, mc0.y + 14), 3.6f, IM_COL32(150, 156, 168, 220), 14);
        mdl->AddText(ImVec2(mc0.x + 36, mc0.y + 9.5f), kColTextHi, "PBR Material");
        ImGui::Dummy(ImVec2(0, 40));

        RefSlider("##m_met", "Metallic",    &state.matMetallic,   0.0f, 1.0f);
        RefSlider("##m_rgh", "Roughness",   &state.matRoughness,  0.05f, 1.0f);
        RefSlider("##m_cc",  "Clearcoat",   &state.matClearcoat,  0.0f, 1.0f);
        RefSlider("##m_shn", "Cloth Sheen", &state.matSheen,      0.0f, 1.0f);
        RefSlider("##m_ani", "Anisotropy",  &state.matAnisotropy, 0.0f, 1.0f);
        RefSlider("##m_sss", "Subsurface",  &state.matSkinSSS,    0.0f, 1.0f);
        ImGui::EndChild();
    }
    ImGui::End();

    // -------------------------------------------------------------------------
    // 3. RIGHT DOCKED PANEL (SKY & CAMERA)
    // -------------------------------------------------------------------------
    ImGui::SetNextWindowPos(ImVec2(W - kRightPanelW, kTopChromeH));
    ImGui::SetNextWindowSize(ImVec2(kRightPanelW, H - kTopChromeH));
    if (ImGui::Begin("##right_panel", nullptr, shellFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float px = W - kRightPanelW;
        dl->AddLine(ImVec2(px, kTopChromeH), ImVec2(px, H), kColBorder, 1.0f);

        ImGui::SetCursorPos(ImVec2(14, 14));
        ImGui::BeginChild("##sky_zone", ImVec2(kRightPanelW - 28.0f, H - kTopChromeH - 64.0f), false, ImGuiWindowFlags_NoScrollbar);
        ImDrawList* sdl = ImGui::GetWindowDrawList();
        DrawHeaderWithChevron(sdl, "SKY & CAMERA", ImGui::GetCursorScreenPos(), kRightPanelW - 28.0f);
        ImGui::Dummy(ImVec2(0, 22));

        DrawStudioHdriBox(state, kRightPanelW - 28.0f, 108.0f);
        ImGui::Dummy(ImVec2(0, 6));

        if (RefSlider("##sky_rot", "Sky Rotation", &state.skyRotationDeg, 0.0f, 360.0f)) state.ptAccumSamples = 0;
        if (RefSlider("##sky_exp", "Exposure",     &state.exposureEv, -1.5f, 1.5f)) state.ptAccumSamples = 0;
        RefSlider("##cam_fl",  "Focal Length", &state.focalLengthMm, 24.0f, 135.0f, "%.0fmm");
        RefSlider("##cam_ap",  "Aperture",     &state.apertureFStop, 1.4f, 11.0f, "f/%.1f");

        ImGui::Dummy(ImVec2(0, 4));
        const ImVec2 l0 = ImGui::GetCursorScreenPos();
        sdl->AddLine(ImVec2(l0.x - 14.0f, l0.y), ImVec2(l0.x + kRightPanelW - 14.0f, l0.y), kColBorder, 1.0f);
        ImGui::Dummy(ImVec2(0, 12));

        RefToggle("##tog_ssao",  "SSAO",      &state.ssaoEnabled);
        RefToggle("##tog_ssr",   "SSR",       &state.ssrEnabled);
        RefToggle("##tog_bloom", "Bloom",     &state.bloomEnabled);
        RefToggle("##tog_dof",   "Bokeh DoF", &state.dofEnabled);
        if (RefToggle("##tog_agx", "AgX",     &state.agxEnabled)) {
            state.toneMapper = state.agxEnabled ? ToneMapper::AgX : ToneMapper::Neutral;
        }
        ImGui::EndChild();

        // Bottom Path Tracing progress bar inside right panel
        const float pbY = H - 40.0f;
        dl->AddLine(ImVec2(px, pbY - 12.0f), ImVec2(W, pbY - 12.0f), kColBorder, 1.0f);
        char ptLabel[64];
        float prog = 1.0f;
        if (state.renderMode == RenderMode::PathTrace) {
            prog = Clamp(static_cast<float>(state.ptAccumSamples) / 256.0f, 0.0f, 1.0f);
            std::snprintf(ptLabel, sizeof(ptLabel), "Path Tracing: %d / 256  •  %s",
                          state.ptAccumSamples, state.ptAccumSamples >= 256 ? "Done" : "Tracing");
        } else if (state.renderMode == RenderMode::HybridRTX) {
            std::snprintf(ptLabel, sizeof(ptLabel), "Hybrid RTX: Live  •  %.0f FPS", fps);
        } else {
            std::snprintf(ptLabel, sizeof(ptLabel), "Raster Fast: Live  •  %.0f FPS", fps);
        }
        dl->AddText(ImVec2(px + 14.0f, pbY - 2.0f), kColTextMid, ptLabel);
        dl->AddRectFilled(ImVec2(px + 14.0f, pbY + 19.0f), ImVec2(W - 14.0f, pbY + 23.0f), kColTrack, 2.0f);
        dl->AddRectFilled(ImVec2(px + 14.0f, pbY + 19.0f), ImVec2(px + 14.0f + (kRightPanelW - 28.0f) * prog, pbY + 23.0f),
                          IM_COL32(150, 162, 180, 255), 2.0f);
    }
    ImGui::End();

    // -------------------------------------------------------------------------
    // 4. BOTTOM VIEWPORT BAR (Hero/A-Pose/T-Pose/Squat  |  Studio/Dramatic/Overcast)
    // -------------------------------------------------------------------------
    const float vpW = W - kLeftPanelW - kRightPanelW;
    ImGui::SetNextWindowPos(ImVec2(kLeftPanelW, H - kBottomBarH));
    ImGui::SetNextWindowSize(ImVec2(vpW, kBottomBarH));
    if (ImGui::Begin("##bottom_bar", nullptr, shellFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddLine(ImVec2(kLeftPanelW, H - kBottomBarH), ImVec2(W - kRightPanelW, H - kBottomBarH), kColBorder, 1.0f);

        const char* poses[] = {"Hero", "A-Pose", "T-Pose", "Squat"};
        const int pClick = DrawSegmentedBar("pose_bar", poses, 4, static_cast<int>(state.posePreset),
                                            ImVec2(kLeftPanelW + 12.0f, H - kBottomBarH + 8.0f), 28.0f);
        if (pClick >= 0) {
            state.posePreset = static_cast<PosePreset>(pClick);
            state.ptAccumSamples = 0;
        }

        const char* presets[] = {"Studio Softbox", "Hero Dramatic", "Overcast"};
        float presW = 0.0f;
        for (auto* p : presets) presW += ImGui::CalcTextSize(p).x + 24.0f;
        const int lClick = DrawSegmentedBar("light_bar", presets, 3, static_cast<int>(state.lightingPreset),
                                            ImVec2(W - kRightPanelW - 12.0f - presW, H - kBottomBarH + 8.0f), 28.0f);
        if (lClick >= 0) state.ApplyLightingPreset(static_cast<LightingPreset>(lClick));
    }
    ImGui::End();

    // -------------------------------------------------------------------------
    // 5. VIEWPORT IN-FRAME OVERLAYS (Lit|Albedo|Rough|Normal|Wire|Bones  +  XYZ Gizmo + Gear)
    // -------------------------------------------------------------------------
    ImGui::SetNextWindowPos(ImVec2(kLeftPanelW, kTopChromeH));
    ImGui::SetNextWindowSize(ImVec2(vpW, H - kTopChromeH - kBottomBarH));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    if (ImGui::Begin("##vp_overlay", nullptr, shellFlags | ImGuiWindowFlags_NoInputs)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float vx = kLeftPanelW;
        const float vy = kTopChromeH;

        const char* shades[] = {"Lit", "Albedo", "Rough", "Normal", "Wire", "Bones"};
        int activeShade = state.showSkeleton ? 5 : std::min(static_cast<int>(state.shadingMode), 4);
        // Handle clicks via a small interactive region
        float sw = 0.0f;
        for (auto* sh : shades) sw += ImGui::CalcTextSize(sh).x + 24.0f;
        (void)activeShade;
        DrawOrientationGizmo(dl, state, ImVec2(vx + vpW - 88.0f, vy + 46.0f));

        // Gear icon button box
        const ImVec2 g0(vx + vpW - 40.0f, vy + 12.0f);
        dl->AddRectFilled(g0, ImVec2(g0.x + 28.0f, g0.y + 28.0f), kColCardBg, 6.0f);
        dl->AddRect(g0, ImVec2(g0.x + 28.0f, g0.y + 28.0f), kColBorder, 6.0f);
        DrawGearIcon(dl, ImVec2(g0.x + 14.0f, g0.y + 14.0f));
        (void)sw;
    }
    ImGui::End();
    ImGui::PopStyleColor();

    // Interactive top-left shading pill bar (explicit size so ImGui never asserts)
    const char* shades[] = {"Lit", "Albedo", "Rough", "Normal", "Wire", "Bones"};
    float shadeTotalW = 0.0f;
    for (auto* sh : shades) shadeTotalW += ImGui::CalcTextSize(sh).x + 24.0f;
    ImGui::SetNextWindowPos(ImVec2(kLeftPanelW + 12.0f, kTopChromeH + 12.0f));
    ImGui::SetNextWindowSize(ImVec2(shadeTotalW + 2.0f, 30.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    if (ImGui::Begin("##vp_shades", nullptr, shellFlags)) {
        const int activeShade = state.showSkeleton ? 5 : std::min(static_cast<int>(state.shadingMode), 4);
        const int sClick = DrawSegmentedBar("shade_bar", shades, 6, activeShade,
                                            ImVec2(kLeftPanelW + 12.0f, kTopChromeH + 12.0f), 28.0f);
        if (sClick >= 0) {
            if (sClick == 5) {
                state.showSkeleton = !state.showSkeleton;
            } else {
                state.shadingMode = static_cast<ShadingMode>(sClick);
                state.showSkeleton = false;
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleColor();

    // Transient toast
    if (state.statusToastTimer > 0.0f && !state.statusToast.empty()) {
        const ImVec2 tsz = ImGui::CalcTextSize(state.statusToast.c_str());
        ImGui::SetNextWindowPos(ImVec2(kLeftPanelW + (vpW - tsz.x - 28.0f) * 0.5f, kTopChromeH + 54.0f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.11f, 0.125f, 0.16f, 0.94f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 7));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.0f);
        if (ImGui::Begin("##toast", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs)) {
            ImGui::TextUnformatted(state.statusToast.c_str());
        }
        ImGui::End();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor();
    }
}

} // namespace cs
