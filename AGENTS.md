# Lull — Agent & Contributor Guide

## Architecture (Option A: Cross-Platform C++20 + Qt 6.8 `QRhi`)
- `lull_core/` — Pure C++20 engine core (zero Qt dependency): TOML parser, atomic locked `ConfigStore` (`studio.toml` + `world_params.toml`), `WorldCatalog`, `ShaderPreprocessor` (auto-remaps OpenGL world/compute shaders to Vulkan GLSL 450 set=0 bindings), `SimulationClock` (240-byte `std140` `GlobalsUniform`, astronomy, parallax, touch, Amber Watch), and cross-platform `AudioEngine` (20-preset procedural synth, lock-free seqlock 64-band FFT, and system-audio monitor loopback with playback echo cancellation on Linux PipeWire/Pulse + Windows WASAPI).
- `lull_rhi/` — Qt 6.8 LTS `QRhi` + `QShaderBaker` multipass renderer (`RhiShaderCache` with backend-targeted `.qsb` hash cache, `RhiPipeline` with `RenderQuality` auto-1080p SSAA / 4-tap RGSS + tuned RCAS sharpening, single-batch UBO uploads, cached Kawase bloom UBOs, ping-pong `RGBA16F` sim targets, compute SSBO/image passes, 2.5D PBR plates, 6-level Dual-Kawase HDR bloom, cinema crossfade, and non-blocking async 8×8 5-zone luma readback). Targets **Vulkan** (Linux), **Direct3D 12** (Windows), **Metal** (macOS), and **OpenGL** fallback.
- `lull_platform/` — Per-OS desktop wallpaper & screensaver window hosts (Linux X11 desktop + XShape click-through AND Wayland `zwlr_layer_shell_v1` background layer, Windows `WorkerW` + `.scr`, macOS desktop layer).
- `lull_stage/` — Sole standalone C++20 + `QRhi` runner (`qt_studio/bin/lull-stage`, zero QML/SDL2/Cairo/Python) for `--saver`, `--wallpaper`, `--ambient`, `--gen-thumbs`, `--probe-wallpaper`, and `--headless-capture` PNG export.
- `qt_studio/` — Sole Studio UI (Qt 6.8 Quick / C++20 / QML / Liquid Glass shaders, binary `qt_studio/bin/lull-studio`, **zero Python runtime**), hosting the canvas via **`QQuickRhiItem`** (`LullCanvasItem`), native C++ `LiveTelemetryService` (Weather, Cosmos, NVML/DRM GPU, battery), and native vector `ClassicClockOverlay.qml`. Override backend with `LULL_RHI_BACKEND=vulkan|d3d12|metal|opengl|software`.
- `data/studio_metadata.json` — Single source of truth for moods, playlists, circadian day-arc, sound groups/order/aliases, clock styles/positions/labels, world subtitles, and wallpaper aliases.
- `worlds/` — 24 GLSL scenes + `world.toml` manifests (see `docs/WORLD_CONTRACT.md`). All 48 world/post-FX shaders cross-compile via `QShaderBaker` to SPIR-V, GLSL, HLSL, and MSL.
- `lull_app/` — Linux CLI launcher (`studio.py`), config store, auto-idle watcher, tray, updater, ambilight. Legacy `engine/` has been retired and removed completely.
- `installer/program-files.tsv` — Strict install manifest used by `install.sh` and all distro packagers.

## Build & Verification Commands (Local Qt 6.8.3 LTS SDK in `~/.local/opt/Qt`)
```bash
~/.local/opt/Qt/Tools/CMake/bin/cmake -B build-v2 -G Ninja \
  -DCMAKE_PREFIX_PATH="$HOME/.local/opt/Qt/6.8.3/gcc_64" -DCMAKE_BUILD_TYPE=Release
~/.local/opt/Qt/Tools/CMake/bin/cmake --build build-v2
./build-v2/test_lull_core_and_shaders .
./qt_studio/bin/lull-stage --headless-capture rainroom --width 1920 --height 1080 --out /tmp/rainroom_1080p.png
/usr/bin/python3 installer/install_files.py validate
/usr/bin/python3 -m unittest discover -s tests -p 'test_*.py'
```

## Agentic Workflow Guidelines
- **Model tiering**: Delegate broad read-only codebase audits to lightweight/fast subagents (`flash` tier) returning concise structured summaries (<150 lines) rather than dumping large files into the primary context.
- **Deterministic checks first**: Run `grep`, `cmake --build`, `install_files.py validate`, or `unittest` before reasoning over code.
- **Licensing**: `REUSE.toml` marks `assets/**` and `worlds/**` as `CC-BY-NC-SA-4.0`, `third_party/miniaudio/**` as `MIT-0 OR Unlicense`, and all other code (`**`, including `data/`, `lull_core/`, `lull_rhi/`, `lull_platform/`, `lull_stage/`, `lull_app/`, `qt_studio/`) as `GPL-3.0-or-later`.
