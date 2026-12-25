<div align="center">

<img src="assets/icons/lull.svg" alt="Lull" width="76" height="76">

# Lull

Animated scenes, ambient sound, and live wallpapers for Linux.

[![Release](https://img.shields.io/github/v/release/Slavro-1/lull?style=flat-square&color=8ab4f8)](https://github.com/Slavro-1/lull/releases)
[![Linux](https://img.shields.io/badge/Linux-X11%20%26%20Wayland-2d333b.svg?style=flat-square)](#compatibility)
[![License](https://img.shields.io/badge/License-GPLv3%20%2F%20CC%20BY--NC--SA-e6c088.svg?style=flat-square)](#license)

<br>

<a href="https://slavro-1.github.io/lull/">
  <img src="assets/gallery/trailer_poster.jpg" alt="Watch the Lull launch trailer (0:50, 1080p60 with sound)" width="100%">
</a>
<br><sub><a href="https://slavro-1.github.io/lull/">Watch trailer in browser (0:50, sound on)</a> · <a href="https://github.com/Slavro-1/lull/releases/download/v1.1.1/lull-trailer.mp4">Download 1080p60 MP4</a></sub>

</div>

<br>

Most screens just go black when you step away. Lull puts something nicer on them instead: 24 real-time animated scenes, built-in ambient sound, and live wallpapers for Linux desktops.

It runs as an automatic idle screensaver, a desktop wallpaper, a standalone window (`lull --studio`), or just background audio with no GPU usage (`lull --ambient`).


## What it does

- **24 real-time scenes** rendered live on your GPU, from rainy windows and glowing tube amps to fluid ink, sand patterns, clouds, and deep-sea waves. Everything reacts to your mouse and scales up to 144 Hz.
- **Clocks built into every scene.** Each scene has its own clock style, or you can switch to a simple corner clock or hide it completely.
- **Built-in ambient sound.** 20 generated soundscapes (rain, vinyl jazz, ocean waves, cedar fire, snow temple, and more) that you can layer together. Works inside the app or headless in the background via `lull --ambient`, and ducks automatically when your music plays.
- **Live wallpapers and auto-idle.** Sets any scene as your desktop wallpaper on X11 and Wayland (pauses automatically when covered by a window), or kicks in after your idle timer.
- **One window to tweak everything.** Open `lull --studio` to pick scenes, mix audio, adjust per-scene sliders, check live now-playing media, export 4K PNGs / 1080p60 clips, or install updates from GitHub.

## Screenshots

<p align="center">
  <img src="assets/gallery/studio_liquid_glass.jpg" alt="Lull Studio over Sumi-e Ink Currents" width="100%">
  <br><sub>Lull Studio (<code>lull --studio</code>) over <i>Sumi-e Ink Currents</i></sub>
</p>

<p align="center">
  <img src="assets/gallery/clocks_showcase.jpg" alt="Built-in clocks across eight Lull scenes" width="100%">
  <br><sub>Built-in clocks across different scenes (can be switched to Classic or turned off)</sub>
</p>

<p align="center">
  <img src="assets/gallery/rainroom.jpg" alt="Midnight Studio Window" width="49%">
  <img src="assets/gallery/hifi.jpg" alt="Analog Listening Room" width="49%">
  <br><sub>Midnight Studio Window · Analog Listening Room</sub>
</p>

<p align="center">
  <img src="assets/gallery/ferro.jpg" alt="Ferrofluid" width="49%">
  <img src="assets/gallery/vesper.jpg" alt="Vesper" width="49%">
  <br><sub>Ferrofluid · Vesper</sub>
</p>

<p align="center">
  <img src="assets/gallery/sumi.jpg" alt="Sumi-e Ink Currents" width="49%">
  <img src="assets/gallery/mycelium.jpg" alt="Gilded Physarum" width="49%">
  <br><sub>Sumi-e Ink Currents · Gilded Physarum</sub>
</p>

## Install

### Debian 13+, Ubuntu 24.04+, Pop!_OS 24.04+ (`.deb`)

Grab `lull_1.1.1_amd64.deb` from [Releases](https://github.com/Slavro-1/lull/releases):

```bash
sudo apt install ./lull_1.1.1_amd64.deb
lull --studio
```

Uninstall with `sudo apt remove lull` (your config in `~/.config/lull` stays untouched).

### Portable tarball (no `sudo`)

Grab `lull-1.1.1-linux-x86_64.tar.xz` from [Releases](https://github.com/Slavro-1/lull/releases):

```bash
tar -xf lull-1.1.1-linux-x86_64.tar.xz
cd lull-1.1.1-linux-x86_64

./bin/lull --studio   # run directly
./install-user.sh     # or install to ~/.local (remove with ./uninstall-user.sh)
```

### Arch Linux & Fedora

Prebuilt packages are on [Releases](https://github.com/Slavro-1/lull/releases), or build locally from the repo recipes:

- **Arch:** [`packaging/arch/PKGBUILD`](packaging/arch/PKGBUILD) (`makepkg -si`)
- **Fedora:** [`packaging/fedora/lull.spec`](packaging/fedora/lull.spec) (`rpmbuild -bb`)

### From source

```bash
git clone https://github.com/Slavro-1/lull.git
cd lull
./install.sh          # /usr/local
./install.sh --user   # ~/.local (no sudo)
```

*Why no Flatpak?* Live wallpapers, auto-idle detection, and local CLI control need direct access to the compositor and session bus without sandbox workarounds.

## Quick start

```bash
lull --studio                                           # open the UI
lull                                                    # fullscreen screensaver
lull --windowed --world hifi                            # open a single scene in a window
lull wallpaper apply rainroom                           # set as live desktop wallpaper
lull wallpaper stop                                     # stop live wallpaper
lull --ambient --preset vinyl_jazz --layer2 window_rain # background sound only (no GPU)
lull ctl world ferro                                    # switch scene in a running window
lull export --world vesper --res 3840x2160              # save a 4K screenshot
lull update --check                                     # check GitHub for updates
lull-tray                                               # system tray icon
lull-idle --diagnose                                    # check auto-idle setup
```

<details>
<summary><b>Keyboard shortcuts in Studio</b></summary>

| Key | Action |
| --- | --- |
| `G` | Worlds |
| `A` | Sound |
| `C` | Look & Clocks |
| `L` | World Lab (shader reload & exports) |
| `/` or `Ctrl+K` | Command palette |
| `←` / `→` | Previous / next world |
| `S` | Favorite current world |
| `H` | Hide UI (Zen mode) |
| `F` or `F11` | Fullscreen |
| `M` | FPS overlay |
| `Ctrl+,` | Settings & updates |
| `?` | Shortcuts |
| `Esc` | Close panel or exit |

</details>

## Compatibility

- **Desktops:** Works on X11 (KDE, XFCE, i3, Openbox) and Wayland (KDE Plasma, Hyprland, Sway, Niri, COSMIC, GNOME). Live wallpapers work everywhere except GNOME/Mutter on Wayland (Mutter doesn't support the layer-shell protocol, so Lull refuses cleanly).
- **GPUs:** Needs OpenGL 3.3+ (OpenGL 4.3+ for the 3 GPU-compute scenes: *Ferrofluid*, *Chladni*, and *Gilded Physarum*). Older integrated GPUs like Intel HD 3000 run all 21 standard scenes fine. Background audio (`lull --ambient`) needs no GPU at all.
- **Privacy:** Local weather and audio reactivity are off by default. Set `LULL_OFFLINE=1` to disable all network access (including update checks).

<details>
<summary><b>Technical details, session matrix, and building/testing</b></summary>

### Session support

Run `lull wallpaper diagnose` or `lull-idle --diagnose` to inspect your desktop.

If the saver crashes in the renderer or misses its first-frame deadline, Auto-Idle
can try Mesa software rendering once while the session is still eligible. After a
successful recovery, the watcher uses software rendering until it restarts.
The retry selects Mesa for GLX and EGL on systems with proprietary NVIDIA drivers.
Check the watcher's renderer selection with `lull-idle --diagnose` and details in
`${XDG_CACHE_HOME:-~/.cache}/lull/saver.err` and `idle.log`. Software rendering
uses more CPU and Lull caps the native stage at 30 FPS in this mode.
If Qt Studio's renderer fails, it can reopen with a static preview and usable
controls via Qt Quick's software backend.

| Feature | X11 | wlroots / KDE Wayland | GNOME Wayland |
| --- | --- | --- | --- |
| Studio & Screensaver | Yes | Yes | Yes |
| Live Wallpaper | Yes (EWMH) | Yes (`zwlr_layer_shell_v1`) | No (unsupported by Mutter) |
| Auto-Idle (`lull-idle`) | `xprintidle` + logind | `ext_idle_notifier_v1` | Mutter idle |
| Tray (`lull-tray`) | Yes | Yes (with SNI host) | Needs AppIndicator extension |

Hybrid GPU laptops can force the discrete GPU with `__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia lull --studio` (NVIDIA) or `DRI_PRIME=1 lull --studio` (AMD/Mesa).

### Layout & dev commands

```text
engine/       C11 / OpenGL renderer (liblull_engine.so + lull-stage)
qt_studio/    Qt 6 / C++20 / QML Studio UI (lull-studio)
data/         Shared studio metadata (moods, playlists, soundscapes, clocks)
worlds/       24 GLSL scenes + manifests
lull_app/     CLI, config, audio mixer, idle watcher, tray, updater
installer/    Dependency checker and install manifest
packaging/    Debian, tarball, Arch, and Fedora packaging
tests/        Unit and integration tests
```

```bash
make -C engine all
make -C qt_studio
/usr/bin/python3 installer/install_files.py validate
/usr/bin/python3 -m unittest discover -s tests -p 'test_*.py'
```

- Writing or editing scenes: [docs/WORLD_CONTRACT.md](docs/WORLD_CONTRACT.md)
- Contributing: [CONTRIBUTING.md](CONTRIBUTING.md)
- KDE idle troubleshooting: [docs/idle-inhibition.md](docs/idle-inhibition.md)
- Security: [SECURITY.md](SECURITY.md)

</details>

## License

Code is **[GPL-3.0-or-later](LICENSES/GPL-3.0-or-later.txt)**. The 24 original worlds, artwork, and audio assets under `worlds/` and `assets/` are **[CC BY-NC-SA 4.0](LICENSES/CC-BY-NC-SA-4.0.txt)** (free for personal use, desktop ricing, recordings, and non-commercial remixes with credit).

Third-party notices (`wlr-layer-shell-unstable-v1.xml` under [HPND](LICENSES/HPND-sell-variant.txt) and Hipparcos star positions in `worlds/observatory/bright.csv`) and exact file-level rules are in [LICENSE](LICENSE) and [REUSE.toml](REUSE.toml). The older [v1.0.0](https://github.com/Slavro-1/lull/releases/tag/v1.0.0) release stays MIT.
