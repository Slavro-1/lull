<div align="center">

<img src="assets/icons/lull.svg" alt="Lull" width="84" height="84">

# Lull

**Living ambient worlds, procedural soundscapes, and live wallpapers for Linux.**

[![License: MIT](https://img.shields.io/badge/License-MIT-e6c088.svg?style=flat-square)](LICENSE)
[![Linux: X11 & Wayland](https://img.shields.io/badge/Linux-X11%20%26%20Wayland-2d333b.svg?style=flat-square)](#x11--wayland-support)
[![OpenGL 4.6](https://img.shields.io/badge/OpenGL-4.6-4b8bbe.svg?style=flat-square)](docs/WORLD_CONTRACT.md)
[![Releases](https://img.shields.io/github/v/release/Slavro-1/lull?style=flat-square&color=8ab4f8)](https://github.com/Slavro-1/lull/releases)

<br>

<img src="assets/gallery/hero_mosaic.jpg" alt="Six Lull worlds — Midnight Studio Window, Analog Listening Room, Ferrofluid, Vesper, Sumi-e Ink Currents, and Carillon" width="100%">

</div>

---

Lull turns an idle monitor—or your desktop wallpaper—into a quiet, real-time scene. It pairs a native C11 / OpenGL 4.6 renderer with a hardware-accelerated Qt 6 Liquid Glass interface, **24 GPU worlds**, **world-native clocks**, an **adaptive Now-Playing card**, and a **2-layer procedural soundscape mixer** that can also run headless with zero GPU usage.

*Lull started inside [fun](https://github.com/Slavro-1/fun) and now lives as its own standalone desktop app so the two can run side by side.*

---

## Gallery

<p align="center">
  <img src="assets/gallery/studio_liquid_glass.jpg" alt="Lull Studio — floating Liquid Glass dock, Classic corner clock, and adaptive Now-Playing card over Sumi-e Ink Currents" width="100%">
  <br><sub><b>Lull Studio</b> (<code>lull --studio</code>) — Floating Liquid Glass dock and adaptive Now-Playing card over <i>Sumi-e Ink Currents</i></sub>
</p>

<p align="center">
  <img src="assets/gallery/clocks_showcase.jpg" alt="World-native built-in clocks across Calyx, Stratos, Yukimi, Carillon, Chladni, Coral, Selvedge, and Mycelium" width="100%">
  <br><sub><b>Built-in Clocks</b> — Each world renders its own timepiece using the scene's own light, ink, or geometry (plus <i>Classic</i> and <i>Off</i> modes)</sub>
</p>

<p align="center">
  <img src="assets/gallery/ferro.jpg" alt="Ferrofluid — magnetic oil sculpture with matching miniature bronze chronometer" width="49%">
  <img src="assets/gallery/vesper.jpg" alt="Vesper — tilted gas giant with planetary rings and starlight orrery clock" width="49%">
  <br><sub>Ferrofluid · Vesper</sub>
</p>

<p align="center">
  <img src="assets/gallery/rainroom.jpg" alt="Midnight Studio Window — 2.5D diorama with rain on glass and brass desk clock" width="49%">
  <img src="assets/gallery/hifi.jpg" alt="Analog Listening Room — 2.5D diorama with live VU meters and phosphor clock" width="49%">
  <br><sub>Midnight Studio Window · Analog Listening Room</sub>
</p>

<p align="center">
  <img src="assets/gallery/sumi.jpg" alt="Sumi-e Ink Currents — fluid ink simulation on washi paper with calligraphic brush clock" width="49%">
  <img src="assets/gallery/mycelium.jpg" alt="Gilded Physarum — 1M-agent GPU compute simulation with lower-right vascular spore dial" width="49%">
  <br><sub>Sumi-e Ink Currents · Gilded Physarum</sub>
</p>

---

## Highlights

- **24 Real-Time Worlds** across *2.5D Diorama*, *Living Sim* (1M-agent Physarum, Chladni brass sand, Gray–Scott coral, fluid ink), *Astra Original*, *Atmosphere*, and *Horology & Space*. Every world responds subtly to pointer parallax and touch ripples on the canvas.
- **Built-in Clocks (`Built-in` · `Classic` · `Off`):** By default, each world integrates a 12-hour clock into its own visual material (with a 24-hour toggle). Switch to `Classic` for a clean corner readout, or `Off` to hide the timepiece overlay (permanent room props like the desk clock in *Midnight Studio Window* stay part of the diorama).
- **Qt 6 Liquid Glass Studio (`lull --studio`):** Floating glass dock, left-anchored **Look & Clocks** and **Sound** sheets, live world previews, and frame pacing (*Silent*, *Whisper*, *Ultra*) matched to your display.
- **Adaptive Now-Playing:** Displays live MPRIS artwork and track info, automatically shifting between dark obsidian glass over night scenes and frosted parchment over bright canvases like *Sumi-e Ink Currents*.
- **2-Layer Procedural Soundscapes:** 20 real-time synthesized soundscapes you can blend with an independent ambient bed (*Midnight Rain*, *Cedar Hearth*, *Snow Temple*, *Orchard Dusk*, *Ocean Swell*, *Stratosphere*, *Courtyard*, or *Vinyl Warmth*). Runs inside Studio or headless with zero GPU draw via `lull --ambient`, with persistent mute and MPRIS auto-ducking.
- **Live Wallpapers, Auto-Idle & Tray:** Native X11 EWMH and Wayland `zwlr_layer_shell_v1` wallpapers that pause when covered by a fullscreen window, an inhibitor-aware idle launcher (`lull-idle`), and a lightweight StatusNotifierItem tray (`lull-tray`).
- **World Lab & Exports:** Press `L` in Studio to view GPU pass timings, tweak per-world shader sliders, compare A/B, fork a world into `~/.config/lull/worlds/`, or export 4K PNG stills and 1080p 60 fps silent H.264 MP4 loops (requires FFmpeg).

---

## Install

### Debian 13+ / Ubuntu 24.04+ / Pop!_OS 24.04+ (`.deb` — Recommended)

Download `lull_1.0.0_amd64.deb` from [GitHub Releases](https://github.com/Slavro-1/lull/releases) and install with `apt`:

```bash
sudo apt install ./lull_1.0.0_amd64.deb
lull --studio
```

Uninstall anytime with `sudo apt remove lull` (your settings in `~/.config/lull` are kept).

### Portable Linux x86_64 Tarball (No `sudo`)

Download and extract `lull-1.0.0-linux-x86_64.tar.xz` (uses your system's OpenGL 4.6, Qt 6, and Python 3.11+ libraries):

```bash
tar -xf lull-1.0.0-linux-x86_64.tar.xz
cd lull-1.0.0-linux-x86_64

# Run directly from the extracted folder:
./bin/lull --studio

# Or install into ~/.local:
./install-user.sh
```

Remove a user install with `./uninstall-user.sh`.

### Arch Linux & Fedora

Packaging recipes are maintained in this repository:

- **Arch Linux:** [`packaging/arch/PKGBUILD`](packaging/arch/PKGBUILD) (`makepkg -si`)
- **Fedora:** [`packaging/fedora/lull.spec`](packaging/fedora/lull.spec) (`rpmbuild -bb`)

### Build from Source

```bash
git clone https://github.com/Slavro-1/lull.git
cd lull
./install.sh          # system install to /usr/local
./install.sh --user   # user install to ~/.local (no sudo)
```

> **Why native packages instead of Flatpak?** Live wallpapers talk directly to Wayland `zwlr_layer_shell_v1` and X11 EWMH window stacking, `lull ctl` uses local Unix sockets in `$XDG_RUNTIME_DIR`, and `lull-idle` queries host session state (`xprintidle`, `ext_idle_notifier_v1`, and `loginctl`). Native packages give you full desktop integration without sandbox workarounds.

---

## Using Lull

### Studio Shortcuts

| Key | Action |
| --- | --- |
| `G` | Worlds |
| `A` | Sound |
| `C` | Look & Clocks |
| `L` | World Lab |
| `/` or `Ctrl+K` | Command palette |
| `S` | Favorite current world |
| `H` | Zen mode (hide chrome) |
| `F` or `F11` | Fullscreen |
| `←` / `→` | Previous / next world |
| `Ctrl+,` | Settings |
| `?` or `F1` | Keyboard shortcuts |
| `Esc` | Dismiss sheets, exit modes, or close |

### CLI Quick Start

```bash
lull                                                    # fullscreen canvas
lull --studio                                           # open Lull Studio (alias: lull-config)
lull --windowed --world hifi                            # windowed Analog Listening Room
lull --clock-mode classic                               # builtin, classic, or off
lull --ambient --preset vinyl_jazz --layer2 window_rain # zero-GPU background soundscape
lull ctl world ferro                                    # switch world in a running instance
lull ctl --ambient sound off                            # mute ambient audio daemon
lull wallpaper diagnose                                 # check X11/Wayland wallpaper support
lull wallpaper apply rainroom                           # start live desktop wallpaper
lull wallpaper restore                                  # stop live wallpaper
lull export --world vesper --res 3840x2160              # save 4K PNG to ~/Pictures/lull/
lull export hifi --mode mp4 --seconds 15 --out hifi.mp4 # 1080p 60 fps silent H.264 MP4 (FFmpeg)
lull-tray                                               # StatusNotifierItem system tray
lull-idle --diagnose                                    # inspect idle detection & blockers
```

---

## X11 & Wayland Support

Run `lull wallpaper diagnose` and `lull-idle --diagnose` to inspect what your current session supports.

| Feature | X11 (KDE Plasma, XFCE, i3, Openbox) | wlroots / Plasma Wayland (Hyprland, Sway, Niri, COSMIC) | GNOME / Mutter (Wayland) |
| --- | --- | --- | --- |
| **Studio & Stage (`lull`, `lull-studio`)** | Supported (Qt 6 / OpenGL 4.6) | Supported (Qt 6 / SDL2 Wayland) | Supported (Qt 6 / SDL2 Wayland) |
| **Live Wallpaper (`lull wallpaper apply`)** | EWMH desktop/below layer + fullscreen cover pause | `zwlr_layer_shell_v1` background layer | Unsupported (Mutter lacks `zwlr_layer_shell_v1`; refuses cleanly) |
| **Auto-Idle (`lull-idle`)** | `xprintidle` + logind & desktop inhibitors | `ext_idle_notifier_v1` + compositor inhibitors | Mutter session idle + inhibitors |
| **System Tray (`lull-tray`)** | StatusNotifierItem (GLib / Gio.DBus) | Supported with SNI host (Plasma, Waybar, etc.) | Requires AppIndicator/SNI extension |

## Privacy & Local-First Defaults

- **No unprompted network lookups:** Local weather is off by default (`weather_enabled = false`) and uses HTTPS only when you turn it on.
- **One-switch offline mode:** Set `LULL_OFFLINE=1` to block every outbound request—weather, NOAA SWPC space weather, ISS proximity, and remote MPRIS cover art.
- **No unprompted audio capture:** System audio reactivity (`audio_reactive`) stays off until enabled, opening zero PipeWire/PulseAudio monitor streams.
- **Respects desktop power policies:** `lull-idle` honors active media, fullscreen, and PowerDevil/logind inhibitors, and local IPC sockets are created with `0600` user-only permissions.

---

## Architecture & Development

Lull requires a **Desktop OpenGL 4.6** driver (GLSL 4.60 with compute shaders) and **Python 3.11+**. Studio uses **Qt 6 Quick** (with a GTK4/libadwaita fallback if Qt Studio is not built).

<details>
<summary><b>Repository layout, frame pacing, and build/test commands</b></summary>

### Layout

```text
engine/       C11 / OpenGL 4.6 renderer (liblull_engine.so + lull-stage), shared GLSL prelude, Wayland layer-shell protocol
qt_studio/    Qt 6 / C++20 / QML Liquid Glass Studio (lull-studio), MPRIS artwork provider, spring physics
worlds/       24 worlds (world.toml manifests, GLSL fragment/compute shaders, procedural PBR plate builders) + _calibration
lull_app/     Shared TOML config & IPC layer, CLI orchestration, procedural sound engine, idle watcher, SNI tray, GTK4 fallback
installer/    Dependency checker and install manifest (program-files.tsv)
packaging/    Debian (.deb), portable .tar.xz, Arch PKGBUILD, Fedora .spec, and AppStream metadata
docs/         World & shader contract, KDE idle-blocker guide, and release checklist
tests/        Unit, bridge, manifest, packaging, and regression tests
```

### Frame Pacing Modes (on a 144 Hz Display)

| Mode | Qt 6 Studio (`lull-studio`) | Standalone Stage (`lull-stage`) |
| --- | --- | --- |
| **Silent** | 48 fps (every 3rd vblank) | 36 fps (+ battery/thermal/idle scaling) |
| **Whisper** *(default)* | 72 fps (every 2nd vblank) | 72 fps (+ battery/thermal/idle scaling) |
| **Ultra** | 144 fps (every vblank) | 144 fps |

### Build, Test & Headless Capture

```bash
make -C engine all
make -C qt_studio
/usr/bin/python3 installer/install_files.py validate
/usr/bin/python3 -m unittest discover -s tests -p 'test_*.py'
```

Inspect shader compilation and headless GPU frame time for any world:

```bash
./engine/bin/lull-stage --clock-mode builtin --headless-capture ferro
```

</details>

- Creating or remixing worlds: [World & Shader Contract](docs/WORLD_CONTRACT.md)
- Contributing & PR checklist: [CONTRIBUTING.md](CONTRIBUTING.md)
- KDE Plasma idle-blocker troubleshooting: [docs/idle-inhibition.md](docs/idle-inhibition.md)
- Security & privacy policy: [SECURITY.md](SECURITY.md)

## License

MIT. See [LICENSE](LICENSE).
