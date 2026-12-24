cmake_minimum_required(VERSION 3.24)
project(CharacterStudio LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CS_BUILD_TESTS "Build headless unit tests" ON)
option(CS_ENABLE_WICKED_BACKEND "Enable Wicked Engine DX12 RTX / Path Tracing backend (M1)" OFF)
option(CS_ENABLE_FBX "Enable ufbx FBX & MetaHuman importer (M1)" OFF)
option(CS_ENABLE_AUTO_RIG_BBW "Enable libigl + Eigen BBW solver (M2)" OFF)
option(CS_ENABLE_PHYSICS "Enable Jolt Physics playground (M5)" OFF)

set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
if(NOT EXISTS "${IMGUI_DIR}/imgui.h")
    message(FATAL_ERROR "Dear ImGui not found in ${IMGUI_DIR}. Run: git clone --depth 1 --branch docking https://github.com/ocornut/imgui.git third_party/imgui")
endif()

add_library(cs_core STATIC
    src/core/ProjectState.cpp
    src/rig/Skeleton.cpp
    src/anim/PoseLibrary.cpp
    src/motion_matching/Trajectory.cpp
)
target_include_directories(cs_core PUBLIC src)

add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)

add_executable(CharacterStudio WIN32
    src/app/main.cpp
    src/app/Theme.cpp
    src/app/StudioUI.cpp
    src/io/ObjLoader.cpp
    src/io/FileDialog.cpp
    src/render/Dx11Renderer.cpp
    src/render/MeshBuilder.cpp
)
target_link_libraries(CharacterStudio PRIVATE
    cs_core
    imgui
    d3d11
    dxgi
    d3dcompiler
    comdlg32
    shell32
)
target_compile_definitions(CharacterStudio PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

if(MSVC)
    target_compile_options(cs_core PRIVATE /W4 /EHsc /permissive- /utf-8)
    target_compile_options(CharacterStudio PRIVATE /W4 /EHsc /permissive- /utf-8)
endif()

if(CS_BUILD_TESTS)
    enable_testing()
    add_executable(cs_core_tests tests/test_core.cpp)
    target_link_libraries(cs_core_tests PRIVATE cs_core)
    if(MSVC)
        target_compile_options(cs_core_tests PRIVATE /EHsc /utf-8)
    endif()
    add_test(NAME core_sanity COMMAND cs_core_tests)
endif()
