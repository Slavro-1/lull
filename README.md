# Lull

**Living Canvas — native OpenGL 4.6 ambient worlds, procedural soundscapes, and live wallpapers for Linux.**

Lull pairs a fast native C11 / OpenGL 4.6 stage (`lull-stage`) with an integrated Obsidian Studio UI to deliver **24 GPU-accelerated ambient worlds**, **13 per-world timepieces**, a **2-layer procedural soundscape mixer** (with zero-GPU headless background mode), **live X11 & Wayland (`zwlr_layer_shell_v1`) wallpapers**, **graphical-session idle activation**, and a **zero-Qt5 StatusNotifierItem system tray** — all controllable from the `lull` CLI or directly inside Studio.

*Lull began life inside [fun](https://github.com/Slavro-1/fun) and now ships as its own standalone desktop app so `lull` and `fun` (the pure terminal screensaver engine) can live side-by-side with zero overlap.*

<p align="center">
  <img src="assets/gallery/v5/studio_obsidian.jpg" alt="Lull Obsidian Studio Gallery and Inspector" width="100%">
  <br><sub>Lull Studio (<code>lull --studio</code> / <code>lull-config</code>) · Real GPU thumbnails, Curated &amp; full 24-world browser, and 2-layer procedural audio mixer</sub>
</p>

<p align="center">
  <img src="assets/gallery/v5/rainroom.jpg" alt="Midnight Studio Window — 2.5D Diorama with working desk clock" width="49%">
  <img src="assets/gallery/v5/hifi.jpg" alt="Analog Listening Room — 2.5D Diorama with live VU meters and digital timepiece" width="49%">
  <br><sub>Midnight Studio Window · Analog Listening Room</sub>
</p>

<p align="center">
  <img src="assets/gallery/v5/sumi.jpg" alt="Sumi-e Ink Currents — fluid ink simulation on textured paper" width="49%">
  <img src="assets/gallery/v5/mycelium.jpg" alt="Gilded Physarum — 1.5M-agent GPU compute simulation" width="49%">
  <br><sub>Sumi-e Ink Currents · Gilded Physarum</sub>
</p>

<p align="center">
  <img src="assets/gallery/v5/alcove.jpg" alt="Ember House — serene cedar and washi lantern diorama" width="49%">
  <img src="assets/gallery/v5/aurora.jpg" alt="Magnetosphere — polar aurora over snowy fjord" width="49%">
  <br><sub>Ember House · Magnetosphere</sub>
</p>

<p align="center">
  <img src="assets/gallery/v5/world_lab.jpg" alt="World Lab GPU pass profiler and A/B split-screen wipe on Celestial Planisphere" width="100%">
  <br><sub>World Lab (<code>L</code>) · Live per-pass GPU timings, A/B split-screen comparison, <code>Fresh seed</code>, <code>Fork &amp; remix</code>, and 4K PNG / 15s MP4 export</sub>
</p>

---

## Install & Try

### 1. Debian 13+ / Ubuntu 24.04+ / Pop!_OS 24.04+ (`.deb` — recommended)

Download `lull_<version>_amd64.deb` from [GitHub Releases](https://github.com/Slavro-1/lull/releases) and install with `apt` (pulls runtime libraries automatically, zero compiler required):

```bash
sudo apt install ./lull_1.0.0_amd64.deb
lull --studio
```

Remove cleanly anytime with `sudo apt remove lull` (preserves `~/.config/lull`).

### 2. Portable Linux x86_64 Bundle (zero `sudo` / try without installing)

Download and extract `lull-1.0.0-linux-x86_64.tar.xz` (requires glibc ≥ 2.38 — Ubuntu 24.04+, Pop!_OS 24.04+, Debian 13+, Fedora 39+, Arch):

```bash
tar -xf lull-1.0.0-linux-x86_64.tar.xz
cd lull-1.0.0-linux-x86_64

# Try immediately without installing anything:
./bin/lull --studio

# Or install for your user into ~/.local (no sudo):
./install-user.sh
```

Uninstall a user install anytime with `./uninstall-user.sh`.

### 3. Arch Linux & Fedora

Packaging recipes live in the repository and build directly from release tarballs:

- **Arch Linux**: [`packaging/arch/PKGBUILD`](packaging/arch/PKGBUILD) (`makepkg -si`)
- **Fedora**: [`packaging/fedora/lull.spec`](packaging/fedora/lull.spec) (`rpmbuild -bb`)

### 4. Build from Source

```bash
git clone https://github.com/Slavro-1/lull.git
cd lull
./install.sh            # system install to /usr/local (checks and offers distro packages first)
./install.sh --user     # user install to ~/.local without sudo (requires preinstalled build deps)
```

> **Why isn't Flatpak the primary package?** Lull's live wallpaper backend speaks raw Wayland `zwlr_layer_shell_v1` and X11 EWMH root/desktop stacking, its CLI (`lull`, `lull ctl`) communicates over `$XDG_RUNTIME_DIR` Unix sockets, and `lull-idle` integrates with host `xprintidle`, `ext_idle_notifier_v1`, and `loginctl` session state. Native `.deb` / RPM / Arch packages and the portable `.tar.xz` bundle give full desktop integration without sandbox breakage.

---

## Quick Start (`lull` CLI)

```bash
lull                                                    # launch fullscreen Living Canvas (press G, /, ?, or Esc)
lull --studio                                           # open Lull Studio (same as lull-config)
lull --windowed --world hifi                            # windowed Analog Listening Room
lull --ambient --preset vinyl_jazz --layer2 window_rain # zero-GPU background soundscape
lull ctl world aurora                                   # switch world in a running Studio
lull ctl --ambient sound off                            # mute ambient daemon (persists across relaunch)
lull wallpaper diagnose                                 # inspect X11/Wayland wallpaper protocol support
lull wallpaper apply rainroom                           # start live OpenGL 4.6 wallpaper (restore to stop)
lull export --world aerostat --res 3840x2160            # save a 4K PNG to ~/Pictures/lull/
lull export hifi --mode mp4 --seconds 15 --out ./hifi.mp4  # 1080p 60fps video-only MP4
lull-tray                                               # lightweight zero-Qt5 StatusNotifierItem tray
lull-idle --diagnose                                    # inspect automatic idle detection & blockers
lull --help                                             # full CLI summary
```

Inside Lull, press **G** to browse, **/** for Command Palette, **Tab** / arrows to navigate Gallery and Settings by keyboard, **I** for the Museum Placard, **L** for World Lab, **?** (or **F1**) for Keyboard Shortcuts, **H** for Zen Mode, and **Esc** to close overlays or exit.

**Export audio policy:** MP4 exports are strictly **video-only (silent H.264)** and contain no audio track.

---

## Privacy & Local-First Defaults

- **Zero unprompted geolocation or weather requests:** Local weather is **off by default** (`weather_enabled = false`). Enabling it explicitly uses HTTPS only; Lull never sends plaintext HTTP geolocation requests.
- **Space-weather & full offline switch:** Public NOAA SWPC Kp/Bz geomagnetic readings (which send zero location data) refresh periodically in Studio for *Magnetosphere* / *World Lab*; set `LULL_OFFLINE=1` to disable **all** outbound network fetches (NOAA, optional weather, and remote MPRIS album art).
- **Zero unprompted audio capture:** System audio reactivity (`audio_reactive`) is **off by default** and opens zero PipeWire/PulseAudio monitor streams until explicitly enabled. Ambient playback analyzes its own local mix internally.
- **Desktop locking & power stay under your OS:** Manual playback and the idle watcher never bypass legitimate desktop idle inhibitors (such as video players or KDE PowerDevil policies).

---

## What's Inside

- **24 OpenGL 4.6 Native Worlds** across five collections — six **Curated** favorites (*Midnight Studio Window*, *Analog Listening Room*, *Ember House*, *Sumi-e Ink Currents*, *Magnetosphere*, *Gilded Physarum*) plus 18 more across *Living Sim*, *Atmosphere*, *2.5D Diorama*, *Horology & Space*, and *Astra Original*.
- **Responsive Studio (`640×400` to 4K) & Full Keyboard Navigation:** Wide two-pane layout (`≥ 1020 px`) and clean single-pane tabbed `Browse | Settings` layout at narrow sizes, with `Tab` / `Shift+Tab` focus cycling, real background-warmed GPU thumbnails, collapsible `Advanced ▸` drawers, and integrated **Auto-Idle** settings.
- **2-Layer Procedural Soundscape Mixer & Headless Ambient Daemon:** 20 real-time synthesized soundscapes blended with an independent Layer 2 bed (`Window Rain`, `Hearth Ember`, `Snow Temple`, etc.), unified across Studio, `lull --ambient`, `lull-tray`, and `lull ctl`, with persistent mute and MPRIS auto-ducking.
- **13 Per-World Clocks & Clean Museum Placard (`I`):** Embedded object clocks (*Midnight Studio Window*, *Analog Listening Room*) plus luminance-probed, safe-area-clamped floating clocks and an uncluttered wall placard.
- **World Lab (`L`), Terrarium Memory & Tracked Exports:** Live per-pass GPU timings, A/B split-screen wipe, persistent FBO/SSBO simulation states (`mycelium`, `chladni`), `Fork & remix` into `~/.config/lull/worlds/`, and async 4K PNG / 15s 60 fps silent MP4 exports with real status/error reporting.
- **Zero-Qt5 System Tray (`lull-tray`):** Built directly on GLib/Gio.DBus (`StatusNotifierItem` + `dbusmenu`) and PyCairo — zero Qt5/PyQt5 or GTK4 dependencies.

---

## X11 & Wayland Support Matrix

Run `lull wallpaper diagnose` and `lull-idle --diagnose` on your session to see live backend capabilities.

| Surface | KDE Plasma (X11) | Other X11 WMs (XFCE, i3, Openbox) | Plasma Wayland / Hyprland / Sway / Niri / COSMIC | Stock GNOME / Mutter (Wayland) |
| --- | --- | --- | --- | --- |
| **Studio & Fullscreen Stage (`lull`, `lull-config`)** | **Live-verified** (SDL2 / OpenGL 4.6) | Supported (SDL2 / OpenGL 4.6) | Supported via SDL2 Wayland/XWayland *(Wayland login soak pending)* | Supported via SDL2 Wayland/XWayland *(Wayland login soak pending)* |
| **Live Wallpaper (`lull --wallpaper`)** | **Live-verified** EWMH below-layer click-through + stacking/workarea auto-pause to 0 GPU draws & instant uncover resume | EWMH desktop-layer click-through + stacking/workarea occlusion | `zwlr_layer_shell_v1` `BACKGROUND` layer + `wl_surface.frame` pacing (+ Hyprland fullscreen IPC) *(protocol & ASan verified on mock compositor; real Wayland compositor EGL soak pending)* | **Unsupported** — Mutter lacks `zwlr_layer_shell_v1`; `lull --wallpaper` refuses cleanly instead of opening a normal window |
| **Auto-Idle Watcher (`lull-idle`)** | **Live-verified** (`xprintidle` + zero-input dwell + inhibitor checks) | Supported (`xprintidle` + logind) | `ext_idle_notifier_v1` + compositor inhibitors *(protocol fixtures verified; live Wayland login test recommended)* | Native idle or Mutter session-bus counter |
| **System Tray (`lull-tray`)** | **Live-verified** (`GLib/Gio.DBus` StatusNotifierItem, zero Qt5) | Requires SNI tray host | Supported where SNI host is active (Plasma, Waybar, etc.) | Requires AppIndicator/SNI extension |

---

## Reproducible Benchmarks

Measured on **Pop!_OS 24.04 LTS**, **KDE Plasma (X11)**, single **1440×810 @ 144 Hz** display, **NVIDIA GeForce RTX 4050 Laptop GPU (6 GiB, driver 595.104.02)**, **20-thread laptop CPU** (Living Canvas engine, Dec 2026).

### 1. All 24 Worlds — 1920×1080 Headless EGL GPU Frame Time (on battery)

Reproduce:

```bash
./engine/bin/lull-stage --worlds-dir worlds --headless-capture <world> --times 2,5,8 --out /tmp/bench --res 1920x1080
```

| Category / Examples | Steady-State (`t=8`) GPU Frame Time @ 1080p |
| --- | ---: |
| **Fastest** (`rainroom`, `hifi`, `iris`, `counterform`) | **0.51 – 0.54 ms** |
| **Median across all 24 worlds** (`cistern`) | **1.49 ms** |
| **Compute & ink simulations** (`chladni`, `mycelium`, `ferro`, `sumi`) | **1.50 – 2.41 ms** |
| **Heaviest volumetric / caustic shaders** (`pelagic`, `stratos`, `prism`) | **4.49 – 5.29 ms** |

All 24 worlds compiled and rendered cleanly at 1920×1080 in **0.51–5.29 ms** (well inside a 6.9 ms / 144 Hz budget, even on battery power).

### 2. Live Desktop Pacing, Audio, Cold Start & Memory

| Workload & Conditions | Measured Result |
| --- | --- |
| **Cold start** (empty cache, `lull --windowed`, opening `rainroom`) | **3.80 s** to first mapped window (with stderr progress); all **24/24** GPU thumbnails warmed in background in `28.7 s` |
| **Live Studio pacing** (`rainroom`, `1280×720`, 144 Hz AC, sound off) | **Silent**: `36.0 fps` (`0.28 ms` GPU) · **Whisper**: `72.0 fps` (`0.49 ms` GPU) · **Ultra**: `143.8 fps` (`0.53 ms` GPU) |
| **Live Studio pacing on battery eco** (`mycelium`, `1280×720`, 144 Hz) | **Silent**: `24 fps` · **Whisper**: `36 fps` · **Ultra**: `144 fps` (thermal cap at ≥ 72 °C). Measured whole-GPU draw on battery (`mycelium` 1280×720): `12.5 W` Silent / `17.5 W` Whisper / `20.4 W` Ultra vs `6.2 W` desktop baseline (`2.0%–8.6%` of 1 logical CPU) |
| **Multi-world RSS soak** (3 full cycles of 7 heavy worlds returning to `rainroom`) | **`228.53 → 228.53 → 228.53 MiB`** RSS (0.00 MiB drift; disk cache `61.6 MiB`) |
| **X11 Wallpaper covered by fullscreen window** (`rainroom` → `sumi`) | `paused=True`, `fps=0.0`, `gpu_ms=0.0`, whole-GPU power settled to **`4.98 W`** |
| **Headless 2-layer Ambient Audio** (`vinyl_jazz + window_rain`, 8s steady, no recorder) | **21.5% of 1 logical CPU** (**1.07%** of 20-thread total), **12.36 MiB RSS**, 0 GPU draws; isolated PipeWire PCM `-30.7 dBFS` RMS / `-18.1 dBFS` peak, `0` clipped samples |

---

## Automatic Idle Activation (`lull-idle`)

Enable Auto-Idle inside **Lull Studio → System**, then log out and back in if you installed from source. Factory defaults: **13-minute** delay, **only while charging** enabled, and legitimate desktop idle inhibitors (video playback, PowerDevil screen-lock policies, etc.) are always honored.

```bash
lull-idle --diagnose   # inspect detected session, backend, and active blockers
lull-idle --test       # 10-second live launch, zero-input dwell, and dismissal check
lull-idle --status     # verify configured delay and watcher state
lull-idle --pause 60   # pause automatic activation for 60 minutes (--resume to clear)
```

For KDE inhibitor troubleshooting, see [Investigating a KDE idle blocker](docs/idle-inhibition.md).

---

## Development & Verification

- `engine/` — modular C11 / OpenGL 4.6 stage (`lull-stage`), GLSL prelude, and vendored `zwlr_layer_shell_v1` protocol.
- `worlds/` — 24 native world manifests, GLSL shaders, and procedural plate builders ([World & Shader Contract](docs/WORLD_CONTRACT.md)).
- `lull_app/` — shared TOML/IPC layer (`config_store.py`), Studio/wallpaper/export CLI (`studio.py`), zero-Qt5 tray (`tray.py`), and idle watcher (`idle/`).
- `packaging/` — `.deb`, portable `.tar.xz`, Arch `PKGBUILD`, Fedora `.spec`, and AppStream metadata (`io.github.slavro_1.lull`).

Run the local verification suite:

```bash
make -C engine all
make -C engine sanitize
/usr/bin/python3 installer/install_files.py validate
/usr/bin/python3 -m unittest discover -s tests -p 'test_*.py'
```

For desktop release checks, see [docs/release-checklist.md](docs/release-checklist.md).

## License

MIT. See [LICENSE](LICENSE).
