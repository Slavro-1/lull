# Lull — Tier 1 UX & Desktop Citizenship Handoff (`polish/tier1-ux`)

**Branch:** `polish/tier1-ux` (local-only; no push, no publishing, no system-installed package mutations)  
**Target:** Lull Living Canvas (standalone `lull` repo)

---

## 1. What Shipped in Tier 1

### A. Ruthless Settings Audit & Architecture (Tray-Optional Resilience)
- **Focused Everyday Inspector (`engine/src/hud_inspector.c`):**
  - **Scene:** Streamlined to `Audio mixer` and `Scene` tuning; moved duplicated `4K PNG` / `15s MP4` Export and `Open World Lab (L)` into `Scene → Advanced ▸`.
  - **Look:** `Timepiece`, `Atmosphere & overlays`, and collapsed `Advanced ▸` (`Album art glow`, `Room-light calibration`).
  - **System:** Reorganized around everyday workflows:
    1. **Rotation & playlists** (`Mood playlist`, live world-count + countdown timer, `Rotate every`, `Order: Random | Sequential | Day Arc`, `Rotate now`, `Start saver`).
    2. **Auto-idle & snooze** (`Enable auto-idle`, `Idle delay`, live status, segmented **Snooze** `Off | 30m | 1h | 2h | ∞`).
    3. **Desktop & performance** (`Pacing`, `Live desktop wallpaper`, **`Background ambient audio`** toggle).
    4. **Help & maintenance** (`Welcome tour`, `Shortcuts (?)`, **`Copy Scrubbed Diagnostics`**, and **`Reset preferences`** with safe 5-second two-click inline confirmation).
    5. **Advanced ▸** (tucked cleanly out of everyday view: `Battery auto-eco`, `Quiet fan ceiling`, `Displays`, `Ambilight sync`, `UI micro-clicks`, `Open World Lab (L)`).
- **Zero Tray-Only Features:** Every action previously stranded in `lull-tray` (`Start Screensaver Now`, `Live Desktop Wallpaper`, `Background Ambient Audio`, `Snooze Auto-Idle`, `Pacing`, `Soundscape` + `Layer 2`) is now first-class inside Studio, Command Palette (`/`), CLI, and `.desktop` quick actions—ensuring full functionality on vanilla GNOME without SNI tray extensions.
- **Dead / Broken Controls Cut:** Removed the circular `"Classic Terminal & Diagnostics…"` button, pruned unused legacy KDE Plasma wallpaper helpers in `lull_app/studio.py`, fixed `show_weather`/`weather_enabled` forwarding, aligned C/Python opt-in `idle_enabled = false` defaults, and fixed `config_io.c` to preserve TOML comments/tables and read `favorites` natively.
- **Safe Reset Path:** Inline two-step confirm in Studio (`System → Reset preferences`) plus `lull reset --yes` resets `studio.toml` and clears `world_params.toml` while preserving custom forked worlds in `~/.config/lull/worlds/`.

### B. Effortless First-Run Onboarding & Discoverability
- **Floating 4-Step Welcome Tour (`engine/src/hud_overlays.c`, `hud_core.c`):**
  - Launches calmly over the live world on first run (`onboarding_completed = false` on new installs; existing v3 configs default to `true` so upgrades aren't interrupted). Audio stays quiet unless the user opts in on Step 4.
  - Interactive configuration right inside the tour: Step 1 (*Welcome*), Step 2 (*Mood playlist & Auto-Rotate*), Step 3 (*Auto-Idle enable & delay*), Step 4 (*Keycap orientation + optional gentle soundscape*).
  - Fully keyboard-navigable (`←`/`→`/`Enter`/`Esc`) and replayable anytime via `System → Welcome tour`, Command Palette, or `lull --tour`.
- **Actionable Empty States (`engine/src/hud_gallery.c`):**
  - Empty `★ Fav` collection offers clickable **`Browse Curated`** and **`★ Favorite Current World`** actions.
  - Empty Command Palette search offers clickable **`Clear search`**.
  - Empty `Favorites` playlist in System tab links straight back to `Browse`.
- **Upgraded Keyboard Shortcuts Overlay (`?` / `F1`):**
  - Categorized 3-column sheet (`Navigation`, `Canvas & Mood`, `Overlays & Tools`) with crisp monospace keycaps and a dimmed obsidian modal backdrop that prevents underlying UI bleed-through.

### C. First-Class Rotation, Playlists & Frictionless Snooze (Caffeine)
- **Rotation & Playlists:** Exposed `Order` (`Random | Sequential | Day Arc`), live countdowns, `Rotate now`, and wallpaper-mode rotation across Studio, IPC (`order`, `rotate`), and CLI (`lull playlist`, `lull favorites`, `lull rotate`).
- **Temporary Idle Snooze (Caffeine):** Added timed (`30m`, `1h`, `2h`) and **indefinite (`Until resumed` / `forever`)** snooze without altering `idle_enabled`, across Studio (`System → Snooze` + clickable top-right `Snoozed` status pill), `lull-tray` (`Snooze Auto-Idle` submenu), Command Palette, CLI (`lull snooze`, `lull-idle --pause forever`), and `.desktop` quick action. Fixed `lull-idle` fractional pause clamping and wrapped `lull-idle` in `watcher.cli()` for clean error output.

### D. Flagship Visual Identity & Desktop Citizenship
- **Iconography:** Crafted a distinctive full-color obsidian squircle app icon (`assets/icons/lull.svg` — golden crescent, luminous orb, horizon & calm ripples) plus a strict 16×16 monochrome symbolic tray icon (`assets/icons/lull-symbolic.svg`, `ColorScheme-Text` for Breeze/GNOME auto-recoloring), matched across `hud_gallery.c`, Welcome Tour, `SDL_SetWindowIcon` (`_NET_WM_ICON`), and `lull-tray` (`IconName='lull-symbolic'`).
- **Window Class & `.desktop` Quick Actions:** Unified `SDL_VIDEO_X11_WMCLASS=lull`, `SDL_VIDEO_WAYLAND_WMCLASS=lull`, `StartupWMClass=lull`, and `lull.desktop` with 5 quick actions (`Studio`, `Saver`, `Wallpaper`, `Ambient`, `Snooze`). Updated `installer/`, `packaging/stage_install.py`, `packaging/build-tarball.sh`, `packaging/fedora/lull.spec`, and `lull_app/hardware.py`.
- **Zero-Flash Startup & Remembered Window Geometry:** Studio creates its SDL window hidden (`SDL_WINDOW_HIDDEN`), restores clamped display-safe bounds (`window_x/y/w/h`, `window_maximized`, `window_fullscreen`), renders & swaps frame 1, and only then shows the window.
- **Single-Instance Focusing:** Always polls IPC even when minimized/paused; `raise` clears pause state, calls `SDL_ShowWindow`/`SDL_RestoreWindow`/`SDL_RaiseWindow`, and sends X11 `_NET_ACTIVE_WINDOW` (`platform_x11.c`).
- **GPU Pause on Minimize, Hide, Occlusion & DPMS:** Added `x11_dpms_is_off()` (`DPMSInfo`) and `x11_window_fully_occluded()`, per-window SDL event filtering, 0-draw/0-swap pause with always-on IPC, and `paused`/`pause_reason` reporting in IPC `status`.
- **Click-Free Soft Audio Fades & Capture Safety:** Added smooth fade-in on stream open, Layer 2 tail retention, bounded soft fade-out on mute/layer-removal/shutdown, and prevented `audio_reactive` from ever falling back to a default recording device (microphone) when `.monitor` lookup fails.
- **1-Click Scrubbed Diagnostics:** Added stdlib-only `lull_app/diagnostics.py` (`lull diagnostics [--copy|--save|--json]`) redacting `$HOME`, username, hostname, non-loopback IPs, `weather_city`, `lat`/`lon`, and secret tokens.
  - **Critical live-desktop finding:** Calling `qdbus org.kde.klipper /klipper setClipboardContents` on Pop!_OS / Ubuntu 24.04 (`dbus-broker 35-2ubuntu0.1`) segfaults `dbus-broker` and crashes the Plasma session. We eliminated all `qdbus` clipboard calls: Studio copies diagnostics natively via **`SDL_SetClipboardText()`** (zero D-Bus, zero external clipboard packages), and CLI `--copy` uses only safe display-server tools (`wl-copy`, `xclip`, `xsel`) while always succeeding cleanly when `--save` is used.

---

## 2. Verification Summary

- **Builds:** `make -C engine clean all` and `make -C engine sanitize` (ASan + UBSan) built cleanly with zero warnings (`-Wall -Wextra`).
- **Automated Suite:** `installer/install_files.py validate`, `bash -n` on all shell scripts, `desktop-file-validate`, `appstreamcli validate --no-net`, `lull-tray --check`, and `107` unit/regression tests (`tests/test_*.py`, including new `tests/test_tier1_ux.py`).
- **Live Desktop (Pop!_OS 24.04 LTS, KDE Plasma X11, Intel Iris Xe + NVIDIA RTX 4050):**
  - Visually inspected rasterized `lull.svg` & `lull-symbolic.svg` (via `librsvg`/`GdkPixbuf`) and live X11 captures of Welcome Tour (Steps 1–4), redesigned Gallery/Scene/System tabs, Empty Favorites actionable state, and Keyboard Shortcuts modal.
  - Verified `WM_CLASS = "lull", "lull"` and `_NET_WM_ICON` via `xprop`.
  - Verified remembered window geometry (`1160×680`) restored accurately via `xwininfo`.
  - Verified minimize -> `paused: true, pause_reason: "minimized", fps: 0.0` with live IPC response, followed by second `lull --studio` launch unminimizing, focusing, and resuming to `72.1 fps`.
  - Verified `lull snooze 60 | forever | status | off`, `lull playlist`, `lull favorites`, `lull rotate`, `lull reset --yes`, `lull diagnostics --save --copy` (zero PII leaks, zero D-Bus crash), headless ambient start/stop, and live `lull-tray` D-Bus registration.

---

## 3. Recommended Tier 2 Priorities

1. **Real Wayland Compositor Soak:** Verify live on Plasma Wayland, Hyprland/Sway, and vanilla GNOME/Mutter: `app_id = "lull"` dock matching, `zwlr_layer_shell_v1` wallpaper auto-rotation, `ext_idle_notifier_v1`, `SDL_SetClipboardText()` diagnostics copy, and Wayland fullscreen-app idle inhibition.
2. **Release Packaging & Version Bump:** When ready to ship, bump `VERSION` (and `PKGBUILD` / `lull.spec` / AppStream `<release>`), rebuild `.deb` and portable `.tar.xz` via `packaging/build-deb.sh` and `packaging/build-tarball.sh`, and run full install/uninstall soak tests in clean containers/VMs.
3. **Custom Playlists & World Curation:** Allow users to create/rename custom playlists, reorder Favorites, and filter by audio/solar/compute capability directly inside the Rotation picker.
4. **Single-File Config Convergence:** Consider merging `settings.toml` idle keys cleanly into `studio.toml` (with read fallback for legacy `settings.toml`) to eliminate the remaining two-file split between `lull-idle` and Studio.
5. **Accessibility & Theme Polish:** Add a Reduced Motion / High Contrast Studio preset in `Look → Advanced`, check keyboard focus visibility on every scrollable control at `640×400`, and audit color contrast across all 24 worlds' floating clocks.
