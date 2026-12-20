<div align="center">

<img src="assets/icons/lull.svg" alt="Lull" width="84" height="84">

# Lull

**Native OpenGL 4.6 ambient worlds, procedural soundscapes, and live wallpapers for Linux.**

[![License: MIT](https://img.shields.io/badge/License-MIT-e6c088.svg?style=flat-square)](LICENSE)
[![OpenGL 4.6](https://img.shields.io/badge/OpenGL-4.6-4b8bbe.svg?style=flat-square)](docs/WORLD_CONTRACT.md)
[![Qt 6 Studio](https://img.shields.io/badge/Studio-Qt%206%20%2F%20QML-41cd52.svg?style=flat-square)](#architecture--development)
[![Linux x86_64](https://img.shields.io/badge/Linux-X11%20%26%20Wayland-2d333b.svg?style=flat-square)](#x11--wayland-support)
[![Releases](https://img.shields.io/github/v/release/Slavro-1/lull?style=flat-square&color=8ab4f8)](https://github.com/Slavro-1/lull/releases)

<br>

<img src="assets/gallery/hero_mosaic.jpg" alt="Six Lull worlds — Midnight Studio Window, Analog Listening Room, Ferrofluid, Vesper, Sumi-e Ink Currents, and Carillon" width="100%">

</div>

---

Lull combines a C11 / OpenGL 4.6 rendering engine (`liblull_engine.so` and `lull-stage`) with a hardware-accelerated Qt 6 / QML Liquid Glass interface (`lull-studio`). It ships with **24 real-time GPU worlds**, **24 world-native built-in clocks**, an **adaptive Now-Playing surface** with live MPRIS artwork, a **2-layer procedural soundscape mixer**, **live X11 and Wayland wallpapers**, **automatic idle activation**, and a lightweight **StatusNotifierItem system tray**.

*Lull began inside [fun](https://github.com/Slavro-1/fun) and now lives as its own standalone Linux desktop application so both can run side-by-side cleanly.*

---

## Gallery

<p align="center">
  <img src="assets/gallery/studio_liquid_glass.jpg" alt="Lull Studio — Qt 6 Liquid Glass dock and adaptive Now-Playing card over Sumi-e Ink Currents" width="100%">
  <br><sub><b>Lull Studio</b> (<code>lull --studio</code>) — Floating Liquid Glass dock, adaptive Now-Playing with live MPRIS artwork, and real-time 144 Hz rendering</sub>
</p>

<p align="center">
  <img src="assets/gallery/clocks_showcase.jpg" alt="World-native built-in clocks across Calyx, Stratos, Yukimi, Carillon, Chladni, Coral, Selvedge, and Mycelium" width="100%">
  <br><sub><b>World-Native Built-in Clocks</b> — Every world renders its own integrated timepiece using the scene's own matter, light, or geometry (plus Classic and Off modes)</sub>
</p>

<p align="center">
  <img src="assets/gallery/ferro.jpg" alt="Ferrofluid — magnetic oil sculpture with matching miniature bronze tabletop chronometer" width="49%">
  <img src="assets/gallery/vesper.jpg" alt="Vesper — tilted gas giant with planetary rings and celestial starlight orrery" width="49%">
  <br><sub>Ferrofluid · Vesper</sub>
</p>

<p align="center">
  <img src="assets/gallery/rainroom.jpg" alt="Midnight Studio Window — 2.5D diorama with working brass desk clock" width="49%">
  <img src="assets/gallery/hifi.jpg" alt="Analog Listening Room — 2.5D diorama with live VU meters and 12-hour phosphor clock" width="49%">
  <br><sub>Midnight Studio Window · Analog Listening Room</sub>
</p>

<p align="center">
  <img src="assets/gallery/sumi.jpg" alt="Sumi-e Ink Currents — fluid ink simulation on handmade washi paper with calligraphic brush clock" width="49%">
  <img src="assets/gallery/mycelium.jpg" alt="Gilded Physarum — 1.5M-agent GPU compute simulation with lower-right vascular spore dial" width="49%">
  <br><sub>Sumi-e Ink Currents · Gilded Physarum</sub>
</p>

---

## What's Included

- **24 Native OpenGL 4.6 Worlds** spanning *2.5D Dioramas*, *Living Simulations* (1.5M-agent Physarum, Chladni brass sand, Gray–Scott coral, fluid ink), *Atmosphere*, *Horology & Space*, and *Kinetic Craft*, with live pointer parallax and touch-the-canvas ripples.
- **24 Bespoke Built-in Clocks + 3-Mode Switcher (`Built-in` · `Classic` · `Off`):** Every world ships with its own physically integrated built-in clock by default (12-hour format, with a 24-hour toggle). Switch to `Classic` for clean themed corner readouts or `Off` for a pure clock-free canvas on the next frame with zero simulation ghosting.
- **Qt 6 Liquid Glass Studio (`lull-studio`):** Real-time shader refraction backed directly by `liblull_engine.so`, locked at up to 144 Hz, with left-anchored **Look & Clocks** and **Sound** sheets, live thumbnails, and zero-stall controls.
- **Adaptive Now-Playing Surface:** Displays live MPRIS cover art and track info with automatic luminance adaptation (dark obsidian glass over dark worlds, frosted parchment glass over bright worlds like *Sumi* and *Counterform*) and hover-reveal transport controls.
- **2-Layer Procedural Soundscape Mixer:** 20 real-time synthesized soundscapes blended with an independent Layer 2 ambient bed (*Window Rain*, *Hearth Ember*, *Snow Temple*, and more), available inside Studio or headless with zero GPU usage via `lull --ambient`, with persistent mute and MPRIS auto-ducking.
- **World Lab (`L`) & Tracked Exports:** Live per-pass GPU timings, per-world shader sliders, A/B split-screen comparison, `Fork & remix` into `~/.config/lull/worlds/`, and async 4K PNG or 1080p 60 fps silent H.264 MP4 exports.
- **Live Wallpapers, Auto-Idle & System Tray:** Native X11 EWMH and Wayland `zwlr_layer_shell_v1` wallpapers that pause to `0` GPU draws when covered by a fullscreen window, an inhibitor-aware idle watcher (`lull-idle`), and a GLib/Gio.DBus StatusNotifierItem tray (`lull-tray`) with zero Qt5 dependencies.

---

## Installation

### Debian 13+ / Ubuntu 24.04+ / Pop!_OS 24.04+ (`.deb` — Recommended)

Download `lull_<version>_amd64.deb` from [GitHub Releases](https://github.com/Slavro-1/lull/releases) and install with `apt`:

```bash
sudo apt install ./lull_1.0.0_amd64.deb
lull --studio
```

Remove cleanly anytime with `sudo apt remove lull` (preserves `~/.config/lull`).

### Portable Linux x86_64 Tarball (No `sudo` Required)

Download and extract `lull-1.0.0-linux-x86_64.tar.xz` (requires glibc ≥ 2.38):

```bash
tar -xf lull-1.0.0-linux-x86_64.tar.xz
cd lull-1.0.0-linux-x86_64

# Run directly without installing:
./bin/lull --studio

# Or install to ~/.local:
./install-user.sh
```

Remove a user install with `./uninstall-user.sh`.

### Arch Linux & Fedora

Packaging recipes are maintained in-tree and build directly from release tarballs:

- **Arch Linux:** [`packaging/arch/PKGBUILD`](packaging/arch/PKGBUILD) (`makepkg -si`)
- **Fedora:** [`packaging/fedora/lull.spec`](packaging/fedora/lull.spec) (`rpmbuild -bb`)

### Build from Source

```bash
git clone https://github.com/Slavro-1/lull.git
cd lull
./install.sh          # system install to /usr/local
./install.sh --user   # user install to ~/.local (no sudo)
```

> **Why native packages instead of Flatpak?** Lull's live wallpaper mode speaks Wayland `zwlr_layer_shell_v1` and X11 EWMH root/desktop stacking directly, `lull ctl` communicates over `$XDG_RUNTIME_DIR` Unix sockets, and `lull-idle` queries host `xprintidle`, `ext_idle_notifier_v1`, and `loginctl` session state. Native packages and the portable tarball deliver full desktop integration without sandbox restrictions.

---

## Quick Start & CLI

```bash
lull                                                    # fullscreen canvas
lull --studio                                           # open Lull Studio (alias: lull-config)
lull --windowed --world hifi                            # windowed Analog Listening Room
lull --clock-mode builtin|classic|off                   # select timepiece mode
lull --ambient --preset vinyl_jazz --layer2 window_rain # zero-GPU background soundscape
lull ctl world ferro                                    # switch world in a running instance
lull ctl --ambient sound off                            # mute ambient daemon
lull wallpaper diagnose                                 # inspect X11/Wayland wallpaper support
lull wallpaper apply rainroom                           # start live OpenGL 4.6 wallpaper
lull wallpaper restore                                  # stop live wallpaper
lull export --world vesper --res 3840x2160              # save a 4K PNG to ~/Pictures/lull/
lull export hifi --mode mp4 --seconds 15 --out hifi.mp4 # 1080p 60 fps silent H.264 MP4
lull-tray                                               # lightweight StatusNotifierItem tray
lull-idle --diagnose                                    # inspect idle detection & blockers
```

Inside **Lull Studio**, press **`W`** for Worlds, **`S`** for Sound, **`C`** for Look & Clocks, **`L`** for World Lab, **`/`** for Command Palette, **`F`** for Fullscreen, **`?`** for Keyboard Shortcuts, and **`Esc`** to dismiss sheets.

---

## Privacy & Local-First Defaults

- **No unprompted geolocation or weather:** Local weather is off by default (`weather_enabled = false`). When explicitly enabled, requests use HTTPS only.
- **Offline switch:** Set `LULL_OFFLINE=1` to disable every outbound network fetch (optional weather, NOAA SWPC geomagnetic data, and remote MPRIS cover art).
- **No unprompted audio capture:** System audio reactivity (`audio_reactive`) is off by default and opens zero PipeWire/PulseAudio monitor streams until enabled.
- **OS power & idle policies respected:** `lull-idle` never overrides active desktop idle inhibitors (such as fullscreen video playback or KDE PowerDevil lock rules).

---

## X11 & Wayland Support

Run `lull wallpaper diagnose` and `lull-idle --diagnose` to inspect live protocol support on your session.

| Surface | KDE Plasma (X11) | Other X11 WMs (XFCE, i3, Openbox) | Plasma Wayland / Hyprland / Sway / Niri / COSMIC | Stock GNOME / Mutter (Wayland) |
| --- | --- | --- | --- | --- |
| **Studio & Stage (`lull`, `lull-studio`)** | Live-verified (Qt 6 / OpenGL 4.6) | Supported (OpenGL 4.6) | Supported via Qt 6 / SDL2 Wayland | Supported via Qt 6 / SDL2 Wayland |
| **Live Wallpaper (`lull --wallpaper`)** | Live-verified EWMH below-layer + cover auto-pause to `0` GPU draws | EWMH desktop-layer + occlusion pause | `zwlr_layer_shell_v1` `BACKGROUND` layer + `wl_surface.frame` pacing | Unsupported (Mutter lacks `zwlr_layer_shell_v1`; refuses cleanly) |
| **Auto-Idle (`lull-idle`)** | Live-verified (`xprintidle` + inhibitors) | Supported (`xprintidle` + logind) | `ext_idle_notifier_v1` + compositor inhibitors | Native idle / Mutter session bus |
| **System Tray (`lull-tray`)** | Live-verified (`GLib/Gio.DBus` SNI) | Requires SNI tray host | Supported with SNI host (Plasma, Waybar, etc.) | Requires AppIndicator/SNI extension |

---

## Performance

Measured on Linux (KDE Plasma X11, NVIDIA GeForce RTX 4050 Laptop GPU, 144 Hz display):

| Workload | Measured Result |
| --- | --- |
| **1920×1080 headless GPU frame time (all 24 worlds)** | **0.43 – 5.81 ms** (median **~1.4 ms**, well inside the 6.94 ms / 144 Hz budget) |
| **Live Qt 6 Studio (fullscreen 144 Hz)** | **144.0 fps** locked (`p50 6.93–6.96 ms` frame interval) |
| **Live Studio pacing modes (`1280×720`)** | **Silent:** `36 fps` · **Whisper:** `72 fps` · **Ultra:** `144 fps` |
| **Covered X11 live wallpaper** | `paused=True`, `0.0 fps`, `0.0 ms` GPU |
| **Multi-world memory soak** | `228.53 MiB` RSS steady across 3 full cycles (0.00 MiB drift) |
| **Headless 2-layer ambient audio** | `~1.1%` total CPU (20-thread host), `12.4 MiB` RSS, `0` GPU draws |

Reproduce 1080p headless GPU timings locally:

```bash
./engine/bin/lull-stage --clock-mode builtin --headless-capture ferro
```

---

## Architecture & Development

```text
engine/       C11 / OpenGL 4.6 renderer (liblull_engine.so + lull-stage), shared GLSL prelude, Wayland layer-shell protocol
qt_studio/    Qt 6 / C++ / QML Liquid Glass Studio (lull-studio), MPRIS artwork provider, fluid spring UI
worlds/       24 native worlds (world.toml manifests, GLSL fragment/compute shaders, procedural PBR plate builders)
lull_app/     Shared TOML config & IPC layer, CLI orchestration, procedural sound engine, idle watcher, SNI tray
packaging/    Debian (.deb), portable .tar.xz, Arch PKGBUILD, Fedora .spec, and AppStream metadata
docs/         Shader contract, idle-blocker troubleshooting, and release checklist
tests/        Unit, bridge, manifest, and regression tests
```

Build and run the full verification suite:

```bash
make -C engine all
make -C qt_studio
/usr/bin/python3 installer/install_files.py validate
/usr/bin/python3 -m unittest discover -s tests -p 'test_*.py'
```

- Creating or remixing worlds: see [World & Shader Contract](docs/WORLD_CONTRACT.md)
- Contributing guidelines: see [CONTRIBUTING.md](CONTRIBUTING.md)
- KDE idle blocker troubleshooting: see [docs/idle-inhibition.md](docs/idle-inhibition.md)
- Security & privacy policy: see [SECURITY.md](SECURITY.md)

## License

MIT. See [LICENSE](LICENSE).
