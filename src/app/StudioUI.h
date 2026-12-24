#pragma once

#include "../anim/PoseLibrary.h"
#include "../core/Types.h"

#include <functional>

namespace cs {

struct UiCallbacks {
    std::function<void()> onImportObj;
    std::function<void()> onCaptureScreenshot;
    std::function<void()> onSaveProject;
    std::function<void()> onLoadProject;
};

void DrawArtisticStudioUI(StudioState& state, const Pose& pose, float fps, void* blurredBackdropTexId, const UiCallbacks& cb);

} // namespace cs
