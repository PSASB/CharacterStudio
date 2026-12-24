#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>

#include "../anim/IkSolver.h"
#include "../anim/PoseLibrary.h"
#include "../core/ProjectState.h"
#include "../core/Types.h"
#include "../export/GlbExporter.h"
#include "../export/MmdbExporter.h"
#include "../io/AssetBundle.h"
#include "../io/BoneMapDetector.h"
#include "../io/FileDialog.h"
#include "../io/ObjLoader.h"
#include "../motion_matching/MotionDatabase.h"
#include "../physics/CharacterPhysics.h"
#include "../render/Dx12Renderer.h"
#include "../render/MeshBuilder.h"
#include "../rig/AutoRigger.h"
#include "StudioUI.h"
#include "Theme.h"

#include <imgui.h>
#include <backends/imgui_impl_dx12.h>
#include <backends/imgui_impl_win32.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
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

static std::string ToLowerExt(const std::string& path) {
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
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

    // Core subsystems (M1–M6 integrated live)
    cs::StudioState state;
    cs::MeshData characterMesh, importedMesh, shadowDisc;
    std::vector<cs::RenderSubMeshBatch> importedBatches;
    std::vector<cs::GpuMaterialTextures> importedMaterials;
    std::vector<cs::LineVertex> overlayLines;
    int captureCounter = 1;

    auto loadCharacterFromPath = [&](const std::string& path) {
        if (path.empty()) return;
        const std::string ext = ToLowerExt(path);
        std::string err;
        if (ext == ".obj") {
            if (cs::LoadObjMesh(path, importedMesh, err)) {
                renderer.ClearCustomMaterials();
                importedBatches.clear();
                importedMaterials.clear();
                state.useImportedMesh = true;
                state.loadedAssetPath = path;
                state.loadedAssetName = ExtractFilename(path);
                const auto landmarks = cs::GenerateHumanoidLandmarks(1.78f);
                cs::SkinBinding bind = cs::ComputeAutoSkinWeights(importedMesh, landmarks, static_cast<int>(state.bindSolver));
                cs::UpdateWeightPreviewAttribute(importedMesh, bind, state.selectedJointIndex);
                state.PushToast("Imported & auto-bound " + state.loadedAssetName);
            } else {
                state.PushToast("Import failed: " + err, 3.5f);
            }
        } else {
            cs::ImportedCharacter asset;
            if (cs::LoadCharacterAsset(path, asset, err)) {
                renderer.ClearCustomMaterials();
                importedBatches.clear();
                importedMaterials.clear();

                // Upload real PBR texture SRVs for every material slot (incl. embedded GLB + hair alpha cutout)
                importedMaterials.reserve(asset.materials.size());
                int loadedTexCount = 0;
                for (const auto& mat : asset.materials) {
                    cs::GpuMaterialTextures gpuMat{};
                    if (renderer.UploadMaterialTextures(
                            mat.albedoPath, mat.normalPath, mat.roughnessPath, mat.metallicPath,
                            mat.albedoBytes, mat.normalBytes, mat.roughnessBytes, mat.metallicBytes,
                            mat.alphaCutoff, gpuMat)) {
                        if (gpuMat.hasAlbedo) ++loadedTexCount;
                        if (gpuMat.hasNormal) ++loadedTexCount;
                    }
                    importedMaterials.push_back(gpuMat);
                }

                importedBatches.reserve(asset.submeshes.size());
                for (auto& sm : asset.submeshes) {
                    cs::RenderSubMeshBatch b;
                    b.mesh = std::move(sm.mesh);
                    b.materialIndex = sm.materialIndex;
                    importedBatches.push_back(std::move(b));
                }

                importedMesh = std::move(asset.mergedMesh);
                state.useImportedMesh = !importedBatches.empty() || !importedMesh.Empty();
                state.loadedAssetPath = path;
                state.loadedAssetName = ExtractFilename(path);
                state.boneMapPreset = asset.detectedPreset;
                state.PushToast(std::string("Imported ") + state.loadedAssetName + " [" +
                                cs::GetBoneMapPresetLabel(static_cast<int>(asset.detectedPreset)) +
                                ", " + std::to_string(loadedTexCount) + " tex]");
            } else {
                state.PushToast("Import failed: " + err, 3.5f);
            }
        }
    };

    // Build ready-to-run procedural motion matching database (nanoflann KD-tree + inertializer)
    cs::MotionDatabase motionDb;
    motionDb.BuildDatabase(cs::GenerateProceduralLocomotionLibrary());
    cs::Inertializer inertializer;
    uint32_t lastClipIdx = 0;
    bool inertializerInit = false;
    cs::Pose currentMmPose{};
    cs::CharacterController physicsCtrl;

    std::string autoShotPath;
    std::string autoLoadPath;
    int autoShotFrames = -1;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i + 1 < argc; ++i) {
            std::wstring a = argv[i];
            auto toUtf8 = [](const wchar_t* v) {
                const int n = WideCharToMultiByte(CP_UTF8, 0, v, -1, nullptr, 0, nullptr, nullptr);
                std::string s;
                if (n > 1) {
                    s.assign(static_cast<size_t>(n - 1), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, v, -1, s.data(), n, nullptr, nullptr);
                }
                return s;
            };
            if (a == L"--screenshot") {
                autoShotPath = toUtf8(argv[i + 1]);
            } else if (a == L"--load") {
                autoLoadPath = toUtf8(argv[i + 1]);
            } else if (a == L"--frames") {
                autoShotFrames = _wtoi(argv[i + 1]);
            } else if (a == L"--mode") {
                int m = _wtoi(argv[i + 1]);
                if (m >= 0 && m <= 4) state.mode = static_cast<cs::WorkspaceMode>(m);
            }
        }
        LocalFree(argv);
    }

    if (!autoLoadPath.empty()) {
        loadCharacterFromPath(autoLoadPath);
    }

    cs::UiCallbacks callbacks;
    callbacks.onImportAsset = [&]() {
        loadCharacterFromPath(cs::OpenCharacterFileDialog(hwnd));
    };
    callbacks.onExportBundle = [&]() {
        std::filesystem::create_directories("exports");
        const cs::MeshData& activeMesh = state.useImportedMesh ? importedMesh : characterMesh;
        const cs::Pose exportPose = cs::EvaluateCharacterPose(state);
        const bool glbOk = cs::ExportGlb("exports/character_hero.glb", activeMesh, &exportPose, state.loadedAssetName);
        const bool mmdbOk = cs::SaveMmdbFile("exports/locomotion.mmdb", "exports/locomotion_schema.json", motionDb);
        if (glbOk && mmdbOk) {
            state.PushToast("Exported exports/character_hero.glb + locomotion.mmdb");
        } else {
            state.PushToast("Export failed (check exports/ permissions)", 3.5f);
        }
    };
    bool pendingCapture = false;
    std::string pendingCapturePath;
    callbacks.onCaptureScreenshot = [&]() {
        std::filesystem::create_directories("captures");
        pendingCapturePath = "captures/capture_" + std::to_string(captureCounter++) + ".png";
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

        // Evaluate live pose: KD-tree Motion Matching + Inertializer in Motion Match mode, PoseLibrary otherwise
        cs::Pose pose;
        if (state.mode == cs::WorkspaceMode::MotionMatch && motionDb.IsBuilt()) {
            std::array<float, cs::kFeatureDim> query{};
            const float times[4] = {0.2f, 0.4f, 0.6f, 1.0f};
            for (int i = 0; i < 4; ++i) {
                query[i * 2 + 0] = state.steerX * times[i] * times[i] * 1.4f;
                query[i * 2 + 1] = state.steerZ * times[i] * 3.2f;
            }
            const cs::Vec3 dir = cs::Normalize({state.steerX, 0.0f, std::max(0.15f, state.steerZ)});
            query[8] = dir.x;  query[9] = dir.z;
            query[10] = dir.x; query[11] = dir.z;
            query[16] = state.steerX * 1.8f;
            query[17] = state.steerZ * 3.2f;

            cs::FeatureWeights w{};
            w.trajPos = state.weightTrajPos;
            w.trajDir = state.weightTrajDir;
            w.footPos = state.weightFootPos;
            const cs::MotionSearchResult res = motionDb.Search(query, w);
            const cs::Pose* matchedPose = res.valid ? motionDb.GetPose(res.clipIdx, res.frameIdx) : nullptr;
            if (matchedPose) {
                const cs::Pose& targetPose = *matchedPose;
                if (!inertializerInit) {
                    currentMmPose = targetPose;
                    lastClipIdx = res.clipIdx;
                    inertializerInit = true;
                } else if (res.clipIdx != lastClipIdx) {
                    inertializer.SetHalflife(state.inertializeBlendSec);
                    inertializer.TriggerTransition(currentMmPose, targetPose);
                    lastClipIdx = res.clipIdx;
                }
                currentMmPose = inertializer.Update(dt, targetPose);
                cs::ApplyTrajectoryWarping(currentMmPose, state.steerX * 0.25f, 0.45f);
                pose = currentMmPose;
            } else {
                pose = cs::EvaluateCharacterPose(state);
            }
            physicsCtrl.Step(dt, cs::Vec3{state.steerX, 0.0f, state.steerZ}, false);
        } else {
            pose = cs::EvaluateCharacterPose(state);
        }

        // Apply live analytic foot ground lock
        if (state.footGroundLock) {
            cs::ApplyFootGroundLock(pose, 0.0f, 0.07f);
        }

        if (!state.useImportedMesh) {
            cs::BuildStudioCharacterMesh(pose, state.selectedJointIndex, characterMesh);
        }
        cs::BuildGroundShadowDisc(pose, shadowDisc);
        cs::BuildViewportOverlayLines(state, pose, overlayLines);

        renderer.BeginFrame();
        const bool hasTextured = state.useImportedMesh && !importedBatches.empty();
        renderer.RenderScene(
            state,
            state.useImportedMesh ? importedMesh : characterMesh,
            shadowDisc,
            overlayLines,
            vpX, vpY, vpW, vpH,
            hasTextured ? &importedBatches : nullptr,
            hasTextured ? &importedMaterials : nullptr);
        renderer.PrepareForImGui();

        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        cs::DrawArtisticStudioUI(state, pose, smoothFps, callbacks);
        ImGui::Render();
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), renderer.CommandList());

        ++frameCount;
        if (pendingCapture) {
            if (renderer.CaptureBackbufferImage(pendingCapturePath)) {
                state.PushToast("Captured " + pendingCapturePath);
            } else {
                state.PushToast("Capture failed");
            }
            pendingCapture = false;
        }
        if (!autoShotPath.empty() && autoShotFrames > 0 && frameCount == autoShotFrames) {
            renderer.CaptureBackbufferImage(autoShotPath);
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
