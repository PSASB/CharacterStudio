#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>

#include "../anim/PoseLibrary.h"
#include "../core/ProjectState.h"
#include "../core/Types.h"
#include "../io/FileDialog.h"
#include "../io/ObjLoader.h"
#include "../render/Dx12Renderer.h"
#include "../render/MeshBuilder.h"
#include "StudioUI.h"
#include "Theme.h"

#include <imgui.h>
#include <backends/imgui_impl_dx12.h>
#include <backends/imgui_impl_win32.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {
cs::Dx12Renderer* g_renderer = nullptr;
bool g_minimized = false;
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) {
        return true;
    }
    switch (msg) {
        case WM_NCCALCSIZE:
            if (wParam == TRUE) return 0;
            break;
        case WM_NCHITTEST: {
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hWnd, &pt);
            RECT rc{};
            GetClientRect(hWnd, &rc);
            const int border = 6;
            const bool left = pt.x < border;
            const bool right = pt.x >= rc.right - border;
            const bool top = pt.y < border;
            const bool bot = pt.y >= rc.bottom - border;
            if (top && left) return HTTOPLEFT;
            if (top && right) return HTTOPRIGHT;
            if (bot && left) return HTBOTTOMLEFT;
            if (bot && right) return HTBOTTOMRIGHT;
            if (left) return HTLEFT;
            if (right) return HTRIGHT;
            if (top) return HTTOP;
            if (bot) return HTBOTTOM;
            if (pt.y < 30 && pt.x < rc.right - 130) return HTCAPTION;
            return HTCLIENT;
        }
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
    wc.lpszClassName = L"MotionStudioWindowDX12";
    RegisterClassExW(&wc);

    const DWORD style = WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU;
    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"MotionStudio (DirectX 12)",
        style, 80, 60, 1440, 810,
        nullptr, nullptr, hInstance, nullptr);

    cs::Dx12Renderer renderer;
    g_renderer = &renderer;
    if (!renderer.Init(hwnd, 1440, 810)) {
        MessageBoxW(hwnd, L"Failed to initialize Direct3D 12 renderer.", L"MotionStudio", MB_ICONERROR);
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;

    if (std::filesystem::exists("C:\\Windows\\Fonts\\segoeui.ttf")) {
        io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 14.5f);
    }
    cs::ApplyArtisticStudioTheme();
    ImGui_ImplWin32_Init(hwnd);

    ImGui_ImplDX12_InitInfo initInfo{};
    initInfo.Device = renderer.Device();
    initInfo.CommandQueue = renderer.CommandQueue();
    initInfo.NumFramesInFlight = static_cast<int>(cs::Dx12Renderer::kFrameCount);
    initInfo.RTVFormat = renderer.RtvFormat();
    initInfo.DSVFormat = renderer.DsvFormat();
    initInfo.UserData = &renderer;
    initInfo.SrvDescriptorHeap = renderer.SrvHeap();
    initInfo.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE* cpu, D3D12_GPU_DESCRIPTOR_HANDLE* gpu) {
        static_cast<cs::Dx12Renderer*>(info->UserData)->AllocSrvDescriptor(cpu, gpu);
    };
    initInfo.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE gpu) {
        static_cast<cs::Dx12Renderer*>(info->UserData)->FreeSrvDescriptor(cpu, gpu);
    };
    ImGui_ImplDX12_Init(&initInfo);

    cs::StudioState state;
    cs::MeshData characterMesh, importedMesh, shadowDisc;
    std::vector<cs::LineVertex> overlayLines;
    int captureCounter = 1;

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
                if (m >= 0 && m <= 4) state.mode = static_cast<cs::WorkspaceMode>(m);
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
    bool pendingCapture = false;
    std::string pendingCapturePath;
    callbacks.onCaptureScreenshot = [&]() {
        std::filesystem::create_directories("captures");
        pendingCapturePath = "captures/capture_" + std::to_string(captureCounter++) + ".bmp";
        pendingCapture = true;
    };
    callbacks.onSaveProject = [&]() {
        const std::string path = cs::SaveProjectFileDialog(hwnd);
        if (path.empty()) return;
        if (cs::SaveProjectFile(path, state)) state.PushToast("Saved " + ExtractFilename(path));
    };
    callbacks.onLoadProject = [&]() {
        const std::string path = cs::OpenProjectFileDialog(hwnd);
        if (path.empty()) return;
        if (cs::LoadProjectFile(path, state)) state.PushToast("Loaded " + ExtractFilename(path));
    };
    callbacks.onWinMinimize = [hwnd]() { ShowWindow(hwnd, SW_MINIMIZE); };
    callbacks.onWinMaximize = [hwnd]() {
        ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
    };
    callbacks.onWinClose = [hwnd]() { PostMessageW(hwnd, WM_CLOSE, 0, 0); };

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
        if (state.statusToastTimer > 0.0f) state.statusToastTimer = std::max(0.0f, state.statusToastTimer - dt);
        if (state.renderMode == cs::RenderMode::PathTrace && state.ptAccumSamples < 256) {
            state.ptAccumSamples = std::min(256, state.ptAccumSamples + 4);
        }

        if (!io.WantCaptureKeyboard) {
            if (ImGui::IsKeyPressed(ImGuiKey_Space)) state.playing = !state.playing;
            if (ImGui::IsKeyPressed(ImGuiKey_F12) && callbacks.onCaptureScreenshot) callbacks.onCaptureScreenshot();
            if (state.mode == cs::WorkspaceMode::MotionMatch) {
                if (ImGui::IsKeyDown(ImGuiKey_A)) state.steerX = cs::Clamp(state.steerX - dt * 1.4f, -1.0f, 1.0f);
                if (ImGui::IsKeyDown(ImGuiKey_D)) state.steerX = cs::Clamp(state.steerX + dt * 1.4f, -1.0f, 1.0f);
                if (ImGui::IsKeyDown(ImGuiKey_W)) state.steerZ = cs::Clamp(state.steerZ + dt * 1.2f, -0.5f, 1.25f);
                if (ImGui::IsKeyDown(ImGuiKey_S)) state.steerZ = cs::Clamp(state.steerZ - dt * 1.2f, -0.5f, 1.25f);
            }
        }

        float vpX = 0, vpY = 0, vpW = 0, vpH = 0;
        cs::GetStudioViewportRect(static_cast<float>(renderer.Width()), static_cast<float>(renderer.Height()), vpX, vpY, vpW, vpH);

        const bool inViewport = (io.MousePos.x >= vpX && io.MousePos.x <= vpX + vpW &&
                                 io.MousePos.y >= vpY && io.MousePos.y <= vpY + vpH);
        if (inViewport && !io.WantCaptureMouse) {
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
                state.camDist = cs::Clamp(state.camDist - io.MouseWheel * 0.22f, 1.6f, 6.8f);
                state.ptAccumSamples = 0;
            }
        }

        const cs::Pose pose = cs::EvaluateCharacterPose(state);
        if (!state.useImportedMesh) {
            cs::BuildStudioCharacterMesh(pose, state.selectedJointIndex, characterMesh);
        }
        cs::BuildGroundShadowDisc(pose, shadowDisc);
        cs::BuildViewportOverlayLines(state, pose, overlayLines);

        renderer.BeginFrame();
        renderer.RenderScene(state, state.useImportedMesh ? importedMesh : characterMesh, shadowDisc, overlayLines, vpX, vpY, vpW, vpH);
        renderer.PrepareForImGui();

        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        cs::DrawArtisticStudioUI(state, pose, smoothFps, callbacks);
        ImGui::Render();
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), renderer.CommandList());

        ++frameCount;
        if (pendingCapture) {
            if (renderer.CaptureBackbufferBmp(pendingCapturePath)) {
                state.PushToast("Captured " + pendingCapturePath);
            } else {
                state.PushToast("Capture failed");
            }
            pendingCapture = false;
        }
        if (!autoShotPath.empty() && autoShotFrames > 0 && frameCount == autoShotFrames) {
            renderer.CaptureBackbufferBmp(autoShotPath);
            running = false;
        }
        renderer.EndFrame(true);
    }

    renderer.WaitForGpu();
    ImGui_ImplDX12_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    renderer.Shutdown();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, hInstance);
    return 0;
}
