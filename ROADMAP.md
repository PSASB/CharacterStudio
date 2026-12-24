# Roadmap

- [x] **M0 — Bootable Artistic UI Shell:** Standalone Windows x64 `CharacterStudio.exe`, D3D11 Cook-Torrance GGX PBR studio cyclorama, AgX/ACES/Neutral tone mapping, draggable HDRI light pins, `Look` / `Rig` / `Motion` / `Export` frosted-glass UI, hairline skeleton & muted weight-wash overlays, live WASD trajectory ribbon & foot-contact rings, `.obj` import, `.mmproj` save/load, screenshot capture, headless CTest suite, and GitHub Actions CI.
- [ ] **M1 — Wicked Engine RTX / Path Tracing & MetaHuman Importer:** Optional DX12 DXR backend, `ufbx` (FBX), `fastgltf`/`tinygltf` (GLB/glTF), multi-mesh MetaHuman assembly, blendshapes, auto-assigned skin/eye/hair/cloth PBR shaders.
- [ ] **M2 — Auto-Rig, Skinning & Control Rig:** Mirrored landmark editor, Voxel Geodesic + `libigl`/Eigen BBW skinning, Dual-Quaternion Skinning, weight paint/smooth/mirror brush, 2-bone & Aim IK.
- [ ] **M3 — Animation Pipeline & Retargeting:** Batch `.bvh`/`.fbx`/`.glb` loader, IK-preserving retargeter, clip mirroring, auto foot-contact detection, root-motion extraction.
- [ ] **M4 — Production Motion Matching Solver:** Feature normalizer, `nanoflann` KD-tree DB builder, inertialization blending, foot-lock IK + toe roll, trajectory warping.
- [ ] **M5 — Jolt Physics Playground:** `CharacterVirtual` slopes/stairs, ragdoll blend, input record/replay.
- [ ] **M6 — Production Export & Runtime SDK:** Versioned binary `.mmdb` compiler + schema JSON + header-only C++ runtime evaluator, batch `.glb` export.
