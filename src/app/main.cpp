#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

#include "../anim/PoseLibrary.h"
#include "../core/ProjectState.h"
#include "../core/Types.h"
#include "../io/FileDialog.h"
#include "../io/ObjLoader.h"
#include "../render/Dx11Renderer.h"
#include "../render/MeshBuilder.h"
#include "StudioUI.h"
#include "Theme.h"

#include <imgui.h>
#include <backends/imgui_impl_dx11.h>
#include <backends/imgui_impl_win32.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {
cs::Dx11Renderer* g_renderer = nullptr;
bool g_minimized = false;
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) {
        return true;
    }
    switch (msg) {
        case WM_SIZE:
            g_minimized = (wParam == SIZE_MINIMIZED);
            if (g_renderer && !g_minimized) {
                g_renderer->Resize(static_cast<UINT>(LOWORD(lParam)), static_cast<UINT>(HIWORD(lParam)));
            }
            return 0;
        case WM_SYSCOMMAND:
            if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static std::string ExtractFilename(const std::string& path) {
    return std::filesystem::path(path).filename().string();
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDPIAware();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"CharacterStudioWindow";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"CharacterStudio — Look-Dev, Rig & Motion Matching",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1440, 860,
        nullptr, nullptr, hInstance, nullptr);

    cs::Dx11Renderer renderer;
    g_renderer = &renderer;
    if (!renderer.Init(hwnd, 1440, 860)) {
        MessageBoxW(hwnd, L"Failed to initialize Direct3D 11 renderer.", L"CharacterStudio", MB_ICONERROR);
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

    // Load crisp Segoe UI font if available on Windows
    if (std::filesystem::exists("C:\\Windows\\Fonts\\segoeui.ttf")) {
        io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 15.5f);
    }
    cs::ApplyArtisticStudioTheme();
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(renderer.Device(), renderer.Context());

    cs::StudioState state;
    cs::MeshData characterMesh, importedMesh, shadowDisc;
    std::vector<cs::LineVertex> overlayLines;
    int captureCounter = 1;

    // Support optional CLI --screenshot <out.bmp> --frames <N> for automated visual QA
    std::string autoShotPath;
    int autoShotFrames = -1;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i + 1 < argc; ++i) {
            std::wstring a = argv[i];
            if (a == L"--screenshot") {
                const wchar_t* v = argv[i + 1];
                const int n = WideCharToMultiByte(CP_UTF8, 0, v, -1, nullptr, 0, nullptr, nullptr);
                if (n > 1) {
                    autoShotPath.assign(static_cast<size_t>(n - 1), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, v, -1, autoShotPath.data(), n, nullptr, nullptr);
                }
            } else if (a == L"--frames") {
                autoShotFrames = _wtoi(argv[i + 1]);
            } else if (a == L"--mode") {
                int m = _wtoi(argv[i + 1]);
                if (m >= 0 && m <= 3) state.mode = static_cast<cs::WorkspaceMode>(m);
                if (state.mode == cs::WorkspaceMode::Rig) state.shadingMode = cs::ShadingMode::WeightWash;
            }
        }
        LocalFree(argv);
    }

    cs::UiCallbacks callbacks;
    callbacks.onImportObj = [&]() {
        const std::string path = cs::OpenCharacterFileDialog(hwnd);
        if (path.empty()) return;
        std::string err;
        if (cs::LoadObjMesh(path, importedMesh, err)) {
            state.useImportedMesh = true;
            state.loadedAssetPath = path;
            state.loadedAssetName = ExtractFilename(path);
            state.PushToast("Imported " + state.loadedAssetName);
        } else {
            state.PushToast("Import failed: " + err, 4.0f);
        }
    };
    callbacks.onCaptureScreenshot = [&]() {
        std::filesystem::create_directories("captures");
        const std::string file = "captures/capture_" + std::to_string(captureCounter++) + ".bmp";
        if (renderer.CaptureBackbufferBmp(file)) {
            state.PushToast("Captured " + file);
        } else {
            state.PushToast("Capture failed");
        }
    };
    callbacks.onSaveProject = [&]() {
        const std::string path = cs::SaveProjectFileDialog(hwnd);
        if (path.empty()) return;
        if (cs::SaveProjectFile(path, state)) state.PushToast("Saved " + ExtractFilename(path));
        else state.PushToast("Failed to save project");
    };
    callbacks.onLoadProject = [&]() {
        const std::string path = cs::OpenProjectFileDialog(hwnd);
        if (path.empty()) return;
        if (cs::LoadProjectFile(path, state)) state.PushToast("Loaded " + ExtractFilename(path));
        else state.PushToast("Failed to load project");
    };

    auto prevTime = std::chrono::steady_clock::now();
    float smoothFps = 60.0f;
    int frameCount = 0;

    MSG msg{};
    bool running = true;
    while (running) {
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) running = false;
        }
        if (!running) break;
        if (g_minimized) { Sleep(16); continue; }

        const auto now = std::chrono::steady_clock::now();
        const float dt = std::min(0.05f, std::chrono::duration<float>(now - prevTime).count());
        prevTime = now;
        if (dt > 1e-4f) smoothFps = smoothFps * 0.92f + (1.0f / dt) * 0.08f;

        if (state.playing) state.animTime += dt;
        if (state.turntable) { state.camYaw += dt * 0.36f; state.ptAccumSamples = 0; }
        if (state.statusToastTimer > 0.0f) state.statusToastTimer = std::max(0.0f, state.statusToastTimer - dt);
        if (state.renderMode == cs::RenderMode::PathTracePreview && state.ptAccumSamples < 256) {
            state.ptAccumSamples = std::min(256, state.ptAccumSamples + 4);
        }

        // Keyboard shortcuts when ImGui isn't capturing text
        if (!io.WantCaptureKeyboard) {
            if (ImGui::IsKeyPressed(ImGuiKey_H)) state.uiVisible = !state.uiVisible;
            if (ImGui::IsKeyPressed(ImGuiKey_Space)) state.playing = !state.playing;
            if (ImGui::IsKeyPressed(ImGuiKey_F12) && callbacks.onCaptureScreenshot) callbacks.onCaptureScreenshot();
            if (ImGui::IsKeyPressed(ImGuiKey_1)) { state.mode = cs::WorkspaceMode::Look; if (state.shadingMode == cs::ShadingMode::WeightWash) state.shadingMode = cs::ShadingMode::Lit; }
            if (ImGui::IsKeyPressed(ImGuiKey_2)) { state.mode = cs::WorkspaceMode::Rig; state.shadingMode = cs::ShadingMode::WeightWash; }
            if (ImGui::IsKeyPressed(ImGuiKey_3)) { state.mode = cs::WorkspaceMode::Motion; if (state.shadingMode == cs::ShadingMode::WeightWash) state.shadingMode = cs::ShadingMode::Lit; }
            if (ImGui::IsKeyPressed(ImGuiKey_4)) { state.mode = cs::WorkspaceMode::Export; }

            if (state.mode == cs::WorkspaceMode::Motion) {
                if (ImGui::IsKeyDown(ImGuiKey_A) || ImGui::IsKeyDown(ImGuiKey_LeftArrow))  state.steerX = cs::Clamp(state.steerX - dt * 1.4f, -1.0f, 1.0f);
                if (ImGui::IsKeyDown(ImGuiKey_D) || ImGui::IsKeyDown(ImGuiKey_RightArrow)) state.steerX = cs::Clamp(state.steerX + dt * 1.4f, -1.0f, 1.0f);
                if (ImGui::IsKeyDown(ImGuiKey_W) || ImGui::IsKeyDown(ImGuiKey_UpArrow))    state.steerZ = cs::Clamp(state.steerZ + dt * 1.2f, -0.5f, 1.25f);
                if (ImGui::IsKeyDown(ImGuiKey_S) || ImGui::IsKeyDown(ImGuiKey_DownArrow))  state.steerZ = cs::Clamp(state.steerZ - dt * 1.2f, -0.5f, 1.25f);
            }
        }

        // Orbit / Pan / Zoom when pointer is over the viewport
        if (!io.WantCaptureMouse) {
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                state.camYaw -= io.MouseDelta.x * 0.007f;
                state.camPitch = cs::Clamp(state.camPitch + io.MouseDelta.y * 0.006f, -0.35f, 0.92f);
                state.ptAccumSamples = 0;
            }
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Right) || ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
                state.camTargetY = cs::Clamp(state.camTargetY + io.MouseDelta.y * 0.003f, 0.25f, 1.75f);
                state.ptAccumSamples = 0;
            }
            if (std::abs(io.MouseWheel) > 0.01f) {
                state.camDist = cs::Clamp(state.camDist - io.MouseWheel * 0.22f, 1.55f, 6.2f);
                state.ptAccumSamples = 0;
            }
        }

        // Evaluate rig pose & geometry
        const cs::Pose pose = cs::EvaluateCharacterPose(state);
        if (!state.useImportedMesh) {
            cs::BuildStudioCharacterMesh(pose, state.selectedJointIndex, characterMesh);
        }
        cs::BuildGroundShadowDisc(pose, shadowDisc);
        cs::BuildViewportOverlayLines(state, pose, overlayLines);

        // Render 3D viewport -> blur pass for real frosted glass -> glass ImGui UI
        renderer.BeginFrame();
        renderer.RenderScene(state, state.useImportedMesh ? importedMesh : characterMesh, shadowDisc, overlayLines);
        renderer.PrepareFrostedGlassBackdrop();

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        cs::DrawArtisticStudioUI(state, pose, smoothFps, renderer.BlurredSceneSRV(), callbacks);
        ImGui::Render();
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        ++frameCount;
        if (!autoShotPath.empty() && autoShotFrames > 0 && frameCount == autoShotFrames) {
            renderer.CaptureBackbufferBmp(autoShotPath);
            running = false;
        }
        renderer.EndFrame(true);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    renderer.Shutdown();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, hInstance);
    return 0;
}
