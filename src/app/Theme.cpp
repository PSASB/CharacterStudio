#include "Theme.h"

#include <imgui.h>

namespace cs {

void ApplyArtisticStudioTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding = ImVec2(12.0f, 10.0f);
    s.FramePadding = ImVec2(7.0f, 3.0f);
    s.ItemSpacing = ImVec2(8.0f, 5.0f);
    s.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    s.WindowRounding = 14.0f;
    s.ChildRounding = 9.0f;
    s.FrameRounding = 7.0f;
    s.PopupRounding = 10.0f;
    s.GrabRounding = 7.0f;
    s.TabRounding = 7.0f;
    s.ScrollbarSize = 6.0f;
    s.ScrollbarRounding = 6.0f;
    s.WindowBorderSize = 0.0f; // Drawn manually as liquid-glass specular rim
    s.FrameBorderSize = 0.0f;
    s.GrabMinSize = 8.0f;

    ImVec4* c = s.Colors;
    const ImVec4 white(1.00f, 1.00f, 1.00f, 1.00f);
    const ImVec4 silver(0.62f, 0.62f, 0.64f, 1.00f);
    const ImVec4 glassHover(1.00f, 1.00f, 1.00f, 0.14f);
    const ImVec4 glassActive(1.00f, 1.00f, 1.00f, 0.22f);
    const ImVec4 frameBg(1.00f, 1.00f, 1.00f, 0.07f);
    const ImVec4 border(1.00f, 1.00f, 1.00f, 0.16f);

    c[ImGuiCol_Text] = white;
    c[ImGuiCol_TextDisabled] = silver;
    c[ImGuiCol_WindowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f); // Glass backdrop painted per panel
    c[ImGuiCol_ChildBg] = ImVec4(1.00f, 1.00f, 1.00f, 0.04f);
    c[ImGuiCol_PopupBg] = ImVec4(0.06f, 0.06f, 0.065f, 0.92f);
    c[ImGuiCol_Border] = border;
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = frameBg;
    c[ImGuiCol_FrameBgHovered] = glassHover;
    c[ImGuiCol_FrameBgActive] = glassActive;
    c[ImGuiCol_Button] = ImVec4(1.00f, 1.00f, 1.00f, 0.06f);
    c[ImGuiCol_ButtonHovered] = glassHover;
    c[ImGuiCol_ButtonActive] = glassActive;
    c[ImGuiCol_SliderGrab] = white;
    c[ImGuiCol_SliderGrabActive] = white;
    c[ImGuiCol_CheckMark] = white;
    c[ImGuiCol_Header] = glassActive;
    c[ImGuiCol_HeaderHovered] = glassHover;
    c[ImGuiCol_HeaderActive] = ImVec4(1.00f, 1.00f, 1.00f, 0.28f);
    c[ImGuiCol_Separator] = ImVec4(1.00f, 1.00f, 1.00f, 0.10f);
    c[ImGuiCol_PlotHistogram] = ImVec4(0.95f, 0.95f, 0.96f, 0.92f);
    c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ResizeGripHovered] = glassHover;
    c[ImGuiCol_ResizeGripActive] = white;
}

} // namespace cs
