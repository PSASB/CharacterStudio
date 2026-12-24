#include "FileDialog.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#endif

namespace cs {

#ifdef _WIN32
static std::string WideToUtf8(const wchar_t* wstr) {
    if (!wstr || !*wstr) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out.data(), n, nullptr, nullptr);
    return out;
}

static std::string RunOpenDialog(void* hwnd, const wchar_t* filter) {
    wchar_t buf[MAX_PATH] = {};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = static_cast<HWND>(hwnd);
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) return WideToUtf8(buf);
    return {};
}

static std::string RunSaveDialog(void* hwnd, const wchar_t* defaultName, const wchar_t* filter, const wchar_t* defExt) {
    wchar_t buf[MAX_PATH] = {};
    lstrcpynW(buf, defaultName, MAX_PATH);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = static_cast<HWND>(hwnd);
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = defExt;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (GetSaveFileNameW(&ofn)) return WideToUtf8(buf);
    return {};
}

std::string OpenCharacterFileDialog(void* hwnd) {
    return RunOpenDialog(hwnd,
        L"3D Characters (*.fbx;*.glb;*.gltf;*.obj)\0*.fbx;*.glb;*.gltf;*.obj\0"
        L"Autodesk FBX (*.fbx)\0*.fbx\0"
        L"glTF 2.0 (*.glb;*.gltf)\0*.glb;*.gltf\0"
        L"Wavefront OBJ (*.obj)\0*.obj\0"
        L"All Files (*.*)\0*.*\0");
}

std::string OpenBvhFileDialog(void* hwnd) {
    return RunOpenDialog(hwnd, L"BVH Motion Capture (*.bvh)\0*.bvh\0All Files (*.*)\0*.*\0");
}

std::string SaveGlbFileDialog(void* hwnd) {
    return RunSaveDialog(hwnd, L"character_export.glb", L"Binary glTF 2.0 (*.glb)\0*.glb\0", L"glb");
}

std::string SaveMmdbFileDialog(void* hwnd) {
    return RunSaveDialog(hwnd, L"locomotion.mmdb", L"Motion Matching DB (*.mmdb)\0*.mmdb\0", L"mmdb");
}

std::string SaveProjectFileDialog(void* hwnd) {
    return RunSaveDialog(hwnd, L"scene.mmproj", L"MotionStudio Project (*.mmproj)\0*.mmproj\0", L"mmproj");
}

std::string OpenProjectFileDialog(void* hwnd) {
    return RunOpenDialog(hwnd, L"MotionStudio Project (*.mmproj)\0*.mmproj\0All Files (*.*)\0*.*\0");
}
#else
std::string OpenCharacterFileDialog(void*) { return {}; }
std::string OpenBvhFileDialog(void*) { return {}; }
std::string SaveGlbFileDialog(void*) { return {}; }
std::string SaveMmdbFileDialog(void*) { return {}; }
std::string SaveProjectFileDialog(void*) { return {}; }
std::string OpenProjectFileDialog(void*) { return {}; }
#endif

} // namespace cs
