cmake_minimum_required(VERSION 3.24)
project(CharacterStudio LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CS_BUILD_TESTS "Build headless unit tests" ON)
option(CS_ENABLE_PHYSICS "Enable lightweight capsule character controller" ON)

set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
set(UFBX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ufbx")
set(CGLTF_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cgltf")
set(STB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb")
set(NANOFLANN_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/nanoflann/include")

foreach(req "${IMGUI_DIR}/imgui.h" "${UFBX_DIR}/ufbx.h" "${CGLTF_DIR}/cgltf.h" "${STB_DIR}/stb_image_write.h" "${NANOFLANN_DIR}/nanoflann.hpp")
    if(NOT EXISTS "${req}")
        message(FATAL_ERROR "Missing required dependency file: ${req}. Run CI/clone steps for third_party/.")
    endif()
endforeach()

# Core math, types, project state, skeleton, poses & trajectory
add_library(cs_core STATIC
    src/core/ProjectState.cpp
    src/rig/Skeleton.cpp
    src/rig/AutoRigger.cpp
    src/anim/PoseLibrary.cpp
    src/anim/IkSolver.cpp
    src/anim/Retargeter.cpp
    src/motion_matching/Trajectory.cpp
    src/motion_matching/MotionDatabase.cpp
    src/export/GlbExporter.cpp
    src/export/MmdbExporter.cpp
)
target_include_directories(cs_core PUBLIC src runtime_sdk ${NANOFLANN_DIR})

if(CS_ENABLE_PHYSICS)
    target_sources(cs_core PRIVATE src/physics/CharacterPhysics.cpp)
    target_compile_definitions(cs_core PUBLIC CS_ENABLE_PHYSICS=1)
endif()

# Asset IO (ufbx C library + FBX/glTF/GLB/BVH/OBJ + BoneMapDetector)
add_library(ufbx STATIC ${UFBX_DIR}/ufbx.c)
target_include_directories(ufbx PUBLIC ${UFBX_DIR})
if(MSVC)
    target_compile_options(ufbx PRIVATE /W0 /utf-8)
endif()

add_library(cs_io STATIC
    src/io/ObjLoader.cpp
    src/io/BoneMapDetector.cpp
    src/io/FbxLoader.cpp
    src/io/GltfLoader.cpp
    src/io/BvhLoader.cpp
)
target_include_directories(cs_io PUBLIC src ${UFBX_DIR} ${CGLTF_DIR})
target_link_libraries(cs_io PUBLIC cs_core ufbx)

# Dear ImGui (docking + Win32 + DX12)
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx12.cpp
)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)

# Main Windows x64 executable (Native Direct3D 12)
add_executable(CharacterStudio WIN32
    src/app/main.cpp
    src/app/Theme.cpp
    src/app/StudioUI.cpp
    src/io/FileDialog.cpp
    src/render/Dx12Renderer.cpp
    src/render/MeshBuilder.cpp
)
target_include_directories(CharacterStudio PRIVATE ${STB_DIR})
target_link_libraries(CharacterStudio PRIVATE
    cs_core
    cs_io
    imgui
    d3d12
    dxgi
    d3dcompiler
    comdlg32
    shell32
)
target_compile_definitions(CharacterStudio PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

if(MSVC)
    target_compile_options(cs_core PRIVATE /W4 /EHsc /permissive- /utf-8)
    target_compile_options(cs_io PRIVATE /W4 /EHsc /permissive- /utf-8)
    target_compile_options(CharacterStudio PRIVATE /W4 /EHsc /permissive- /utf-8)
endif()

if(CS_BUILD_TESTS)
    enable_testing()

    add_executable(cs_core_tests tests/test_core.cpp)
    target_link_libraries(cs_core_tests PRIVATE cs_core)
    if(MSVC)
        target_compile_options(cs_core_tests PRIVATE /EHsc /utf-8 /UNDEBUG)
    endif()
    add_test(NAME core_sanity COMMAND cs_core_tests)

    add_executable(cs_io_tests tests/test_io.cpp)
    target_link_libraries(cs_io_tests PRIVATE cs_io)
    if(MSVC)
        target_compile_options(cs_io_tests PRIVATE /W4 /EHsc /permissive- /utf-8 /UNDEBUG)
    endif()
    add_test(NAME io_tests COMMAND cs_io_tests)

    add_executable(cs_rig_anim_tests tests/test_rig_anim.cpp)
    target_link_libraries(cs_rig_anim_tests PRIVATE cs_core)
    if(MSVC)
        target_compile_options(cs_rig_anim_tests PRIVATE /W4 /EHsc /permissive- /utf-8 /UNDEBUG)
    endif()
    add_test(NAME rig_anim_tests COMMAND cs_rig_anim_tests)

    add_executable(cs_mm_export_tests tests/test_mm_export.cpp)
    target_link_libraries(cs_mm_export_tests PRIVATE cs_core)
    if(MSVC)
        target_compile_options(cs_mm_export_tests PRIVATE /W4 /EHsc /permissive- /utf-8 /UNDEBUG)
    endif()
    add_test(NAME mm_export_tests COMMAND cs_mm_export_tests)
endif()
