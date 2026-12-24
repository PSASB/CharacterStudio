#pragma once

#include "../anim/PoseLibrary.h"
#include "../core/Types.h"

#include <functional>

namespace cs {

struct UiCallbacks {
    std::function<void()> onImportAsset;
    std::function<void()> onExportBundle;
    std::function<void()> onCaptureScreenshot;
    std::function<void()> onSaveProject;
    std::function<void()> onLoadProject;
    std::function<void()> onWinMinimize;
    std::function<void()> onWinMaximize;
    std::function<void()> onWinClose;
};

void DrawArtisticStudioUI(StudioState& state, const Pose& pose, float fps, const UiCallbacks& cb);

// Returns exact center viewport rectangle in client pixels so the 3D scene renders strictly inside the viewport pane.
void GetStudioViewportRect(float winW, float winH, float& outX, float& outY, float& outW, float& outH);

} // namespace cs
