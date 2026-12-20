# Contributing to Lull

Thanks for taking an interest in Lull. Bug fixes, packaging improvements, shader optimizations, and new worlds are all welcome.

## Local Build & Verification

Lull splits cleanly into two native build targets plus the Python CLI/service layer:

```bash
# 1. Build the C11 / OpenGL 4.6 engine (lull-stage + liblull_engine.so)
make -C engine all

# 2. Build the Qt 6 / QML Studio (lull-studio)
make -C qt_studio

# 3. Validate the install manifest and run the full test suite
/usr/bin/python3 installer/install_files.py validate
/usr/bin/python3 -m unittest discover -s tests -p 'test_*.py'
```

When touching C engine code, also verify the AddressSanitizer build:

```bash
make -C engine sanitize
```

## Adding or Editing a World

Every world lives under `worlds/<id>/` with a `world.toml` manifest and GLSL 4.60 shaders. Read [docs/WORLD_CONTRACT.md](docs/WORLD_CONTRACT.md) before writing or modifying a world.

Key guidelines for worlds:

- Keep 1920×1080 steady-state GPU time well inside the 144 Hz frame budget (`< 2.0 ms` target for standard worlds, `< 6.0 ms` max for heavy volumetrics).
- Respect `u_BuiltinClock`, `u_ClassicClock`, and `u_ClockSubtle`. Built-in clocks must never write into persistent simulation buffers so switching to `Classic` or `Off` clears cleanly on the very next frame.
- Verify shader compilation and visual output headlessly:

```bash
./engine/bin/lull-stage --clock-mode builtin --headless-capture <world_id>
./engine/bin/lull-stage --clock-mode classic --headless-capture <world_id>
./engine/bin/lull-stage --clock-mode off     --headless-capture <world_id>
```

## Pull Request Checklist

- Keep PRs focused on one topic and explain *why* the change is needed.
- Run `git diff --check`, `installer/install_files.py validate`, and `python3 -m unittest discover -s tests -p 'test_*.py'`.
- If you add or rename files that must be installed, update `installer/program-files.tsv`.
- For visual or UI changes, attach before/after screenshots.
