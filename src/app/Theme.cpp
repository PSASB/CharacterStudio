#include "Theme.h"

#include <imgui.h>

namespace cs {

void ApplyArtisticStudioTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding = ImVec2(12.0f, 10.0f);
    s.FramePadding = ImVec2(7.0f, 3.0f);
    s.ItemSpacing = ImVec2(8.0f, 5.5f);
    s.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    s.WindowRounding = 10.0f;
    s.ChildRounding = 7.0f;
    s.FrameRounding = 5.0f;
    s.PopupRounding = 8.0f;
    s.GrabRounding = 6.0f;
    s.TabRounding = 6.0f;
    s.ScrollbarSize = 7.0f;
    s.ScrollbarRounding = 6.0f;
    s.WindowBorderSize = 1.0f;
    s.FrameBorderSize = 0.0f;
    s.GrabMinSize = 7.0f;

    ImVec4* c = s.Colors;
    const ImVec4 glassBg(0.092f, 0.088f, 0.082f, 0.74f);
    const ImVec4 glassBorder(0.92f, 0.90f, 0.86f, 0.11f);
    const ImVec4 ivory(0.925f, 0.916f, 0.894f, 1.0f);
    const ImVec4 muted(0.57f, 0.55f, 0.52f, 1.0f);
    const ImVec4 sand(0.886f, 0.722f, 0.486f, 1.0f);      // Warm gallery sand accent
    const ImVec4 sandSoft(0.886f, 0.722f, 0.486f, 0.24f);
    const ImVec4 frameBg(0.15f, 0.14f, 0.13f, 0.65f);
    const ImVec4 frameHover(0.22f, 0.21f, 0.19f, 0.80f);

    c[ImGuiCol_Text] = ivory;
    c[ImGuiCol_TextDisabled] = muted;
    c[ImGuiCol_WindowBg] = glassBg;
    c[ImGuiCol_ChildBg] = ImVec4(0.11f, 0.105f, 0.098f, 0.45f);
    c[ImGuiCol_PopupBg] = ImVec4(0.09f, 0.086f, 0.080f, 0.94f);
    c[ImGuiCol_Border] = glassBorder;
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = frameBg;
    c[ImGuiCol_FrameBgHovered] = frameHover;
    c[ImGuiCol_FrameBgActive] = ImVec4(0.26f, 0.24f, 0.21f, 0.90f);
    c[ImGuiCol_Button] = ImVec4(0.16f, 0.15f, 0.14f, 0.55f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.24f, 0.23f, 0.21f, 0.80f);
    c[ImGuiCol_ButtonActive] = sandSoft;
    c[ImGuiCol_SliderGrab] = sand;
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.95f, 0.82f, 0.62f, 1.0f);
    c[ImGuiCol_CheckMark] = sand;
    c[ImGuiCol_Header] = sandSoft;
    c[ImGuiCol_HeaderHovered] = ImVec4(0.886f, 0.722f, 0.486f, 0.16f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.886f, 0.722f, 0.486f, 0.30f);
    c[ImGuiCol_Separator] = glassBorder;
    c[ImGuiCol_PlotHistogram] = sand;
    c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ResizeGripHovered] = sandSoft;
    c[ImGuiCol_ResizeGripActive] = sand;
}

} // namespace cs
