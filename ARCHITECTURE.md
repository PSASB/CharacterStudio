# CharacterStudio Architecture

## Module Graph

```text
CharacterStudio.exe (src/app)
 ├── src/core             Math, types, .mmproj serialization
 ├── src/io               OBJ/FBX/GLB importers & Windows file dialogs
 ├── src/rig              Humanoid 65-bone hierarchy, MetaHuman bone maps, skin weights
 ├── src/anim             Procedural & imported pose evaluation, clip tags, gait phases
 ├── src/motion_matching  Trajectory generation, feature scoring, foot-contact states
 └── src/render           GPU viewport backend (D3D11 PBR now -> Wicked Engine DXR/PT next)
```

## Render Backend Abstraction

`CharacterStudio` isolates graphics APIs behind `src/render/Dx11Renderer.*` during **M0** so the UI, rigging math, animation evaluation, and motion-matching simulation stay completely API-agnostic. In **M1**, the optional `CS_ENABLE_WICKED_BACKEND` flag adds **Wicked Engine (MIT)** DX12 Hybrid RTX (`RenderPath3D`) and progressive Path Tracing (`RenderPath3D_Pathracing`).

## Asset & License Discipline

- **Permissive core only:** MIT / Apache-2.0 / BSD / zlib / MPL-2.0.
- **No GPL/LGPL static links** and **no Unreal Engine source code**.
- **No non-commercial mocap datasets** (e.g., LAFAN1) committed to git or shipped in releases.
