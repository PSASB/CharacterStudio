# CharacterStudio

A lightweight, modular **C++20** standalone Windows studio for the full character pipeline:

**Import (incl. MetaHuman presets) → Auto-Rig & Skinning → Control Rig / IK → Animation Retargeting → Motion Matching Locomotion → Production Export**

Designed around a **minimalistic, artistic, Marmoset Toolbag-inspired** viewport (85%+ uninterrupted canvas, warm-graphite frosted-glass floating UI, single warm-sand accent).

## Milestone Status

- **M0 (Current):** Bootable standalone `CharacterStudio.exe` with native Direct3D 11 GPU PBR studio renderer, AgX/ACES/Neutral tone mapping, interactive HDRI light-pin sky dome, camera focal-length & vignette controls, full artistic floating-glass UI across `Look` / `Rig` / `Motion` / `Export`, live articulated studio mannequin, hairline skeleton & muted weight-wash overlays, live WASD-steered trajectory ribbon & foot-contact indicators, `.obj` mesh import, `.mmproj` save/load, PNG/BMP frame capture, and GitHub Actions Windows CI.
- **M1:** Wicked Engine (MIT) DX12 Hybrid RTX + Path Tracing backend drop-in, `.fbx` (`ufbx`) + `.glb` (`fastgltf`) + MetaHuman multi-mesh & bone-map preset importer.
- **M2:** Landmark editor, Voxel Geodesic + BBW skinning, Dual-Quaternion Skinning, weight brush, 2-bone / Aim IK.
- **M3:** Batch `.bvh`/`.fbx`/`.glb` loader, IK-preserving retargeter, clip mirroring, auto foot-contact detection.
- **M4:** Full `nanoflann` KD-tree motion matching DB builder, inertialization blending, foot-lock IK, trajectory warping.
- **M5:** Jolt Physics `CharacterVirtual` playground & ragdoll toggle.
- **M6:** Compiled `.mmdb` binary exporter + standalone C++ runtime header + batch `.glb` export.

## Build (Windows x64)

```powershell
# Clone with Dear ImGui (docking)
git clone --depth 1 --branch docking https://github.com/ocornut/imgui.git third_party/imgui

# Configure & build (from VS Developer Prompt or with vcvars64.bat loaded)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
.\build\CharacterStudio.exe
```

## Controls

| Input | Action |
|---|---|
| `LMB Drag` | Orbit camera |
| `RMB / MMB Drag` | Pan camera height |
| `Scroll` | Zoom |
| `W A S D` / Arrows | Steer desired trajectory arc in `Motion` mode |
| `Space` | Play / Pause animation |
| `H` | Toggle UI (clean showcase mode) |
| `F12` | Capture viewport screenshot to `captures/` |
| `1 / 2 / 3 / 4` | Switch mode (`Look` / `Rig` / `Motion` / `Export`) |

## License Notes

- Application source code: **MIT**
- **Dear ImGui** (fetched separately into `third_party/imgui`): **MIT**
- Non-commercial datasets (e.g., LAFAN1) are excluded via `.gitignore`.
