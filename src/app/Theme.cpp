#include "Theme.h"

#include <imgui.h>

namespace cs {

void ApplyArtisticStudioTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding = ImVec2(0.0f, 0.0f);
    s.FramePadding = ImVec2(8.0f, 4.0f);
    s.ItemSpacing = ImVec2(8.0f, 6.0f);
    s.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    s.WindowRounding = 0.0f;
    s.ChildRounding = 6.0f;
    s.FrameRounding = 5.0f;
    s.PopupRounding = 6.0f;
    s.GrabRounding = 10.0f;
    s.ScrollbarSize = 7.0f;
    s.ScrollbarRounding = 4.0f;
    s.WindowBorderSize = 0.0f;
    s.FrameBorderSize = 0.0f;
    s.GrabMinSize = 11.0f;

    ImVec4* c = s.Colors;
    // Exact slate dark palette from MotionStudio reference
    c[ImGuiCol_Text]                 = ImVec4(0.91f, 0.925f, 0.95f, 1.0f);
    c[ImGuiCol_TextDisabled]         = ImVec4(0.56f, 0.60f, 0.66f, 1.0f);
    c[ImGuiCol_WindowBg]             = ImVec4(0.086f, 0.098f, 0.125f, 1.0f); // #161920
    c[ImGuiCol_ChildBg]              = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_PopupBg]              = ImVec4(0.098f, 0.114f, 0.145f, 0.98f);
    c[ImGuiCol_Border]               = ImVec4(0.169f, 0.192f, 0.235f, 1.0f); // #2B313C
    c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]              = ImVec4(0.110f, 0.125f, 0.161f, 1.0f); // #1C2029
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.145f, 0.165f, 0.208f, 1.0f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.175f, 0.200f, 0.250f, 1.0f);
    c[ImGuiCol_Button]               = ImVec4(0.110f, 0.125f, 0.161f, 1.0f);
    c[ImGuiCol_ButtonHovered]        = ImVec4(0.160f, 0.184f, 0.232f, 1.0f);
    c[ImGuiCol_ButtonActive]         = ImVec4(0.200f, 0.235f, 0.295f, 1.0f);
    c[ImGuiCol_SliderGrab]           = ImVec4(0.56f, 0.60f, 0.67f, 1.0f);
    c[ImGuiCol_SliderGrabActive]     = ImVec4(0.84f, 0.87f, 0.92f, 1.0f);
    c[ImGuiCol_CheckMark]            = ImVec4(0.32f, 0.64f, 0.96f, 1.0f);
    c[ImGuiCol_Header]               = ImVec4(0.145f, 0.173f, 0.220f, 1.0f);
    c[ImGuiCol_HeaderHovered]        = ImVec4(0.165f, 0.195f, 0.248f, 1.0f);
    c[ImGuiCol_HeaderActive]         = ImVec4(0.190f, 0.225f, 0.285f, 1.0f);
    c[ImGuiCol_Separator]            = ImVec4(0.169f, 0.192f, 0.235f, 1.0f);
}

} // namespace cs
