# Contributing to Lull

Bug fixes, packaging fixes, shader improvements, and new scenes are all welcome.

## Building locally

Lull uses CMake, Ninja, C++20, and Qt 6.8+:

```bash
cmake -B build-v2 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-v2
./build-v2/test_lull_core_and_shaders .
/usr/bin/python3 installer/install_files.py validate
/usr/bin/python3 -m unittest discover -s tests -p 'test_*.py'
```

## Adding or editing a scene

Scenes live under `worlds/<id>/` with a `world.toml` manifest and GLSL shaders. Check [docs/WORLD_CONTRACT.md](docs/WORLD_CONTRACT.md) before changing or adding one.

A few things to keep in mind:
- Keep 1080p frame time reasonable so integrated GPUs stay smooth (avoid unbounded loops).
- Respect `u_BuiltinClock`, `u_ClassicClock`, and `u_ClockSubtle`. Don't draw built-in clocks into persistent simulation buffers, so switching to Classic or Off clears on the next frame.
- You can render a test frame headlessly with:

```bash
./qt_studio/bin/lull-stage --headless-capture <world_id> --width 1920 --height 1080 --out /tmp/test.png
```

## Pull requests

- Keep PRs focused on one change and explain what it fixes or adds.
- Run `git diff --check`, `installer/install_files.py validate`, and `python3 -m unittest discover -s tests -p 'test_*.py'`.
- If you add or rename installed files, update `installer/program-files.tsv`.
- Include screenshots for UI or visual changes.
- Source code contributions are licensed under GPL-3.0-or-later and original scenes/art/audio under CC BY-NC-SA 4.0 (see [LICENSE](LICENSE)).
