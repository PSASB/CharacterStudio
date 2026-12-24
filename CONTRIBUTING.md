# Contributing

1. Fork or branch from `main` using descriptive names (`feat/...`, `fix/...`, `perf/...`, `docs/...`).
2. Format C++ code with `.clang-format` (C++20, 4-space indent, 110-col limit).
3. Keep third-party dependencies strictly permissive (MIT / Apache-2.0 / BSD / zlib / MPL-2.0). Never commit GPL code or non-commercial mocap datasets.
4. Build and run headless tests before opening a PR:

```powershell
cmake --preset win-x64-release
cmake --build --preset win-x64-release
ctest --preset win-x64-release
```

5. Keep PRs focused on a single milestone concern and update `ROADMAP.md` when completing a gate.
