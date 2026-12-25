<div align="center">

<img src="assets/icons/lull.svg" alt="Lull" width="76" height="76">

# Lull

Animated screensavers, live desktop wallpapers, and background music for Windows and Linux.

[![Release](https://img.shields.io/github/v/release/Slavro-1/lull?style=flat-square&color=8ab4f8)](https://github.com/Slavro-1/lull/releases)
[![License](https://img.shields.io/badge/License-GPLv3%20%2F%20CC%20BY--NC--SA-e6c088.svg?style=flat-square)](#license)

<br>

<a href="https://slavro-1.github.io/lull/">
  <img src="assets/gallery/trailer_poster.jpg" alt="Watch the Lull trailer" width="100%">
</a>
<br><sub><a href="https://slavro-1.github.io/lull/">Watch trailer (1:03, sound on)</a> · <a href="https://github.com/Slavro-1/lull/releases/download/v2.0.0/lull-trailer-v2.mp4">Download MP4</a></sub>

</div>

<br>

Lull is a free desktop screensaver and live wallpaper app. It comes with 24 animated scenes (rainy windows, glowing stereo amps, flowing ink, shifting sand, clouds, ocean waves, and more) that react gently to your mouse and work across multiple monitors.

You can let it start automatically when you step away from your desk, set any scene as your live desktop wallpaper, or keep it open in a window. Outdoor scenes follow your real time of day and can optionally match your local weather.

There are also 20 built-in ambient music tracks (acoustic guitar, piano in the rain, late-night jazz, koto, cello, harp, kalimba, and nature sounds) that lower their volume automatically whenever your own music or a video starts playing.

Want something personal? Open **Worlds → + Create** to turn any of your own photos or short video clips into a live scene, add falling rain, snow, fireflies, sunbeams, or stars, and pair it with a soundtrack. No editing software needed.

Every scene includes a matching clock that you can switch to a clean corner clock or turn off completely.

## Screenshots

<p align="center">
  <img src="assets/gallery/studio_liquid_glass.jpg" alt="Lull Studio over Sumi-e Ink Currents" width="100%">
  <br><sub>Lull Studio over <i>Sumi-e Ink Currents</i></sub>
</p>

<p align="center">
  <img src="assets/gallery/clocks_showcase.jpg" alt="Built-in clocks across eight Lull scenes" width="100%">
  <br><sub>Built-in clocks across different scenes (switch to Classic or hide anytime)</sub>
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

## Download

Get the latest version from [GitHub Releases](https://github.com/Slavro-1/lull/releases) or [Itch.io](https://slavro2.itch.io/lull).

**Windows 10 & 11**
- Download `Lull-2.0.0-Setup-x64.exe` and run it to install with a Start Menu shortcut.
- Or download `Lull-2.0.0-Windows-x64.zip`, unzip it anywhere, and open `lull-studio.exe`.
- To use Lull as your Windows screensaver, right-click `Lull.scr` and choose **Install**.

**Ubuntu, Pop!_OS & Debian**
- Download `lull_2.0.0_amd64.deb` and double-click it to install (or run `sudo apt install ./lull_2.0.0_amd64.deb`).

**Other Linux distros (portable)**
- Download `lull-2.0.0-linux-x86_64.tar.xz`, extract it, and run `./bin/lull --studio` (or `./install-user.sh` to add it to your app launcher).

**Privacy**
Lull runs locally on your computer with no accounts or tracking. Weather sync is off by default, and any photos or videos you add stay on your device. See [PRIVACY.md](PRIVACY.md) for details.

---

<details>
<summary><b>Keyboard shortcuts</b></summary>

| Key | Action |
| --- | --- |
| `G` | Worlds |
| `A` | Sound |
| `C` | Look & Clocks |
| `L` | Developer Lab |
| `/` or `Ctrl+K` | Quick search |
| `←` / `→` | Previous / next scene |
| `S` | Favorite current scene |
| `H` | Hide menus |
| `F` or `F11` | Fullscreen |
| `M` | Performance overlay |
| `Ctrl+,` | Settings & updates |
| `?` | Shortcuts |
| `Esc` | Close panel or exit |

</details>

<details>
<summary><b>Command-line usage</b></summary>

```bash
lull --studio                                           # open Studio UI
lull                                                    # fullscreen screensaver
lull --windowed --world hifi                            # single scene in a window
lull wallpaper apply rainroom                           # set live desktop wallpaper
lull wallpaper stop                                     # stop live wallpaper
lull --ambient --preset vinyl_jazz --layer2 window_rain # audio only (no GPU)
lull ctl world ferro                                    # switch scene in a running window
lull export --world vesper --res 3840x2160              # save a 4K screenshot
lull update --check                                     # check for updates
lull-tray                                               # system tray icon
lull-idle --diagnose                                    # check auto-idle setup
```

Set `LULL_OFFLINE=1` to disable all network access (including update checks).

</details>

<details>
<summary><b>Technical details, graphics & desktop compatibility</b></summary>

### Graphics & rendering
- Uses Qt 6.8 `QRhi` with native Vulkan on Linux and DirectX 12 on Windows, with automatic OpenGL 3.3+ fallback on older GPUs.
- Three compute-shader scenes (*Ferrofluid*, *Chladni*, and *Gilded Physarum*) require Vulkan, DirectX 12, or OpenGL 4.3+.
- Audio-only mode (`lull --ambient`) uses no GPU.
- Hybrid GPU laptops can force the discrete GPU with `__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia lull --studio` (NVIDIA) or `DRI_PRIME=1 lull --studio` (AMD/Mesa).

### Linux desktop matrix

Run `lull wallpaper diagnose` or `lull-idle --diagnose` to inspect your session.

| Feature | X11 | wlroots / KDE Wayland | GNOME Wayland |
| --- | --- | --- | --- |
| Studio & Screensaver | Yes | Yes | Yes |
| Live Wallpaper | Yes (EWMH) | Yes (`zwlr_layer_shell_v1`) | No (unsupported by Mutter) |
| Auto-Idle (`lull-idle`) | `xprintidle` + logind | `ext_idle_notifier_v1` | Mutter idle |
| Tray (`lull-tray`) | Yes | Yes (with SNI host) | Needs AppIndicator extension |

If the screensaver fails to render or misses its first-frame deadline, `lull-idle` can fall back to Mesa software rendering once (capped at 30 FPS). Check `${XDG_CACHE_HOME:-~/.cache}/lull/saver.err` and `idle.log` for details.

</details>

<details>
<summary><b>Building from source, packaging & project layout</b></summary>

### Arch Linux & Fedora recipes
- **Arch:** [`packaging/arch/PKGBUILD`](packaging/arch/PKGBUILD) (`makepkg -si`)
- **Fedora:** [`packaging/fedora/lull.spec`](packaging/fedora/lull.spec) (`rpmbuild -bb`)

### Build from source
```bash
git clone https://github.com/Slavro-1/lull.git
cd lull
./install.sh          # /usr/local
./install.sh --user   # ~/.local (no sudo)
```

### Dev commands
```bash
cmake -B build-v2 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-v2
./build-v2/test_lull_core_and_shaders .
/usr/bin/python3 installer/install_files.py validate
/usr/bin/python3 -m unittest discover -s tests -p 'test_*.py'
```

### Repository layout
```text
lull_core/     C++20 engine core (world catalog, audio synth, clock, config)
lull_rhi/      Qt 6.8 QRhi multipass renderer (Vulkan, D3D12, Metal, OpenGL)
lull_platform/ OS adapters for Linux (X11/Wayland), Windows (WorkerW/.scr), and macOS
lull_stage/    Standalone screensaver, wallpaper, ambient, and export runner
qt_studio/     Qt 6 / C++20 / QML Studio UI
data/          Shared metadata (moods, playlists, soundscapes, clocks)
worlds/        24 GLSL scenes + manifests
lull_app/      Linux CLI, idle watcher, tray, and desktop helpers
installer/     Dependency checker and install manifest
packaging/     Debian, tarball, Arch, and Fedora packaging
tests/         Unit and integration tests
```

- Scene shader contract: [docs/WORLD_CONTRACT.md](docs/WORLD_CONTRACT.md)
- Contributing: [CONTRIBUTING.md](CONTRIBUTING.md)
- KDE idle troubleshooting: [docs/idle-inhibition.md](docs/idle-inhibition.md)
- Security: [SECURITY.md](SECURITY.md)

</details>

## License

Source code is licensed under [GPL-3.0-or-later](LICENSES/GPL-3.0-or-later.txt). The 24 scenes, artwork, and audio under `worlds/` and `assets/` are [CC BY-NC-SA 4.0](LICENSES/CC-BY-NC-SA-4.0.txt) (free for personal use, screenshots, recordings, and non-commercial remixes with credit).

Third-party notices and per-file rules are in [LICENSE](LICENSE) and [REUSE.toml](REUSE.toml). The older [v1.0.0](https://github.com/Slavro-1/lull/releases/tag/v1.0.0) release remains MIT.
