# CharacterStudio (`MotionStudio`)

A lightweight (~**1.3 MB**), modular **C++20 / DirectX 12** standalone Windows studio for the complete character pipeline:

**Import (`FBX` / `MetaHuman` / `GLB` / `glTF` / `OBJ` / `BVH`) → Auto-Rig & DQS Skinning → 2-Bone / Aim IK & Retargeting → `nanoflann` KD-Tree Motion Matching → Capsule Physics → Binary `.glb` / `.mmdb` & C++ Runtime SDK Export**

## Highlights (`v1.0.0`)

- **Native Direct3D 12 Viewport:** Triple-buffered `FLIP_DISCARD` swap chain, RTX 3060 hardware adapter selection, Cook-Torrance GGX PBR shader (Metallic, Roughness, Clearcoat, Cloth Sheen, Anisotropy, Skin Subsurface), `AgX` / `ACES` / `Neutral` tone mapping, `SSAO` / `SSR` / `Bloom` / `Bokeh DoF` controls, draggable HDRI light pins, and PNG screenshot capture (`stb_image_write`).
- **Asset Import (`src/io/`):** `ufbx` (`.fbx`), `cgltf` (`.glb`/`.gltf`), `.obj`, `.bvh`, plus `BoneMapDetector` auto-detecting **MetaHuman**, **UE5 Mannequin**, **Mixamo**, **CC4**, **Rigify**, and **VRM**.
- **Rigging, Skinning & IK (`src/rig/`, `src/anim/`):** Mirrored humanoid landmarks, 3 auto-skinning solvers (max 4 influences, partition of unity), Paint/Smooth/Mirror/Normalize weight brush, Linear & **Dual-Quaternion Skinning (DQS)**, analytic **2-bone IK**, **Foot Ground Lock**, **Look-At Aim IK**, proportional **Retargeter**, hysteresis **foot-contact detection**, **root-motion extraction**, and **clip mirroring**.
- **Motion Matching (`src/motion_matching/`):** 18-D feature extraction, mean/std normalization, **`nanoflann` KD-tree** nearest-neighbor search with runtime weight & tag filtering, critically damped spring **`Inertializer`**, **trajectory warping**, and a built-in 8-clip procedural locomotion library running live out of the box.
- **Physics & Export (`src/physics/`, `src/export/`, `runtime_sdk/`):** Capsule `CharacterController` (ramps, stairs, slope limits, jump), binary **`.glb` 2.0** exporter, **`.mmdb`** + JSON schema compiler, and header-only **`runtime_sdk/motion_matching_rt.h`** loader/evaluator.

## Build & Test (Windows x64)

```powershell
# Fetch permissive third-party dependencies
git clone --depth 1 --branch docking https://github.com/ocornut/imgui.git third_party/imgui
git clone --depth 1 https://github.com/ufbx/ufbx.git third_party/ufbx
git clone --depth 1 https://github.com/jkuhlmann/cgltf.git third_party/cgltf
git clone --depth 1 https://github.com/nothings/stb.git third_party/stb
git clone --depth 1 https://github.com/jlblancoc/nanoflann.git third_party/nanoflann

# Configure, build, and execute all 4 headless CTest suites (from VS Developer Prompt)
cmake --preset win-x64-release
cmake --build --preset win-x64-release
ctest --preset win-x64-release --output-on-failure

# Run
.\build\win-x64-release\CharacterStudio.exe
```

## Headless Test Suites (`4/4` Passing)
- `core_sanity` — skeleton hierarchy, pose eval, trajectory, `.mmproj` round-trip
- `io_tests` — 6 bone-map presets, BVH 3-frame world eval, embedded glTF parse, dispatcher
- `rig_anim_tests` — landmark symmetry, partition-of-unity skin weights, LBS/DQS, 2-bone IK, foot lock, retargeting & mirroring
- `mm_export_tests` — `nanoflann` KD-tree search & tag filter, `Inertializer` convergence, capsule slopes/stairs/jump, `.mmdb` SDK round-trip, binary `.glb` validation

## Controls
- `LMB Drag`: Orbit · `RMB / MMB Drag`: Pan · `Scroll`: Zoom
- `W A S D`: Steer live trajectory arc in `Motion Match` mode
- `Space`: Play / Pause · `F12` or Camera Icon: Capture PNG to `captures/`
- `Import` / `Export` tabs: Load `.fbx`/`.glb`/`.gltf`/`.obj`/`.bvh`, export `exports/character_hero.glb` + `exports/locomotion.mmdb`

## Permissive License Summary
- **CharacterStudio:** MIT
- **Dependencies (fetched separately):** Dear ImGui (MIT), `ufbx` (MIT/Unlicense), `cgltf` (MIT), `stb` (PD/MIT), `nanoflann` (BSD-2)
- Non-commercial datasets (e.g., LAFAN1) are excluded via `.gitignore`.
