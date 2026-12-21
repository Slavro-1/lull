"""Main GTK4 + libadwaita Canvas-First Lull Studio application."""
from __future__ import annotations

from contextlib import suppress
import json
import os
from pathlib import Path
import random
import socket
import subprocess
import sys
import threading
import time
from typing import Any

import gi

gi.require_version('Gtk', '4.0')
gi.require_version('Adw', '1')
gi.require_version('Gdk', '4.0')
from gi.repository import Adw, Gdk, Gio, GLib, Gtk

from ..config_store import (
    atomic_write,
    ipc_socket_path,
    load_studio_settings,
    normalize_sound_preset,
    reset_studio_settings,
    save_studio_settings,
    stage_ipc_detailed,
    studio_config_path,
)
from ..diagnostics import collect_diagnostics, save_diagnostics
from ..idle.runtime import Runtime as IdleRuntime
from ..paths import ROOT
from ..settings import load as load_idle_settings, save as save_idle_settings
from .engine_bridge import LullEngineBridge
from .moods import playlist_world_ids
from .preferences import (
    build_command_palette_dialog,
    build_preferences_dialog,
    build_shortcuts_dialog,
)
from .sheets import LookSheet, SoundSheet, WorldLabSheet, WorldsSheet


def _xdg_cache_dir() -> Path:
    base = Path(os.environ.get('XDG_CACHE_HOME', ''))
    return (base if base.is_absolute() else Path.home() / '.cache') / 'lull'


def _world_params_path() -> Path:
    return studio_config_path().parent / 'world_params.toml'


def _load_world_params_file() -> dict[str, dict[str, float]]:
    path = _world_params_path()
    if not path.is_file():
        return {}
    out: dict[str, dict[str, float]] = {}
    cur = ''
    try:
        for raw in path.read_text(encoding='utf-8').splitlines():
            ln = raw.strip()
            if not ln or ln.startswith('#'):
                continue
            if ln.startswith('[') and ln.endswith(']'):
                cur = ln[1:-1].strip()
                out.setdefault(cur, {})
            elif '=' in ln and cur:
                k, v = ln.split('=', 1)
                with suppress(ValueError):
                    out[cur][k.strip()] = float(v.strip())
    except OSError:
        return {}
    return out


def _save_world_params_file(params_by_world: dict[str, dict[str, float]]) -> None:
    lines: list[str] = []
    for wid, kv in sorted(params_by_world.items()):
        if not kv:
            continue
        lines.append(f'[{wid}]')
        for k, v in kv.items():
            lines.append(f'{k} = {v:.4f}')
    data = ('\n'.join(lines) + ('\n' if lines else '')).encode('utf-8')
    atomic_write(_world_params_path(), data)


class _AsyncIPCServer:
    """Non-blocking Unix domain socket server integrated into GLib MainLoop."""

    def __init__(self, path: Path, handler: Any) -> None:
        self.path = path
        self._handler = handler
        self._sock: socket.socket | None = None
        self._watch_id = 0

    def start(self) -> None:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        with suppress(OSError):
            self.path.unlink()
        s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        s.setblocking(False)
        try:
            s.bind(str(self.path))
            os.chmod(self.path, 0o600)
            s.listen(8)
        except OSError:
            s.close()
            return
        self._sock = s
        self._watch_id = GLib.io_add_watch(s.fileno(), GLib.IO_IN, self._on_accept)

    def _on_accept(self, _fd: int, _cond: GLib.IOCondition) -> bool:
        if self._sock is None:
            return False
        while True:
            try:
                conn, _ = self._sock.accept()
            except BlockingIOError:
                break
            except OSError:
                break
            try:
                conn.settimeout(0.05)
                chunks: list[bytes] = []
                while True:
                    try:
                        data = conn.recv(4096)
                    except socket.timeout:
                        break
                    if not data:
                        break
                    chunks.append(data)
                    if b'\n' in data or sum(len(c) for c in chunks) > 8192:
                        break
                cmd = b''.join(chunks).decode('utf-8', errors='replace').strip()
                reply = self._handler(cmd) if cmd else {'ok': False, 'error': 'empty command'}
                payload = (json.dumps(reply, ensure_ascii=False) + '\n').encode('utf-8')
                conn.sendall(payload)
            except OSError:
                pass
            finally:
                with suppress(OSError):
                    conn.close()
        return True

    def stop(self) -> None:
        if self._watch_id:
            with suppress(Exception):
                GLib.source_remove(self._watch_id)
            self._watch_id = 0
        if self._sock is not None:
            with suppress(OSError):
                self._sock.close()
            self._sock = None
        with suppress(OSError):
            self.path.unlink()


class LullStudioApp(Adw.Application):
    """Flagship Canvas-First GTK4 + libadwaita Studio hosting liblull_engine.so."""

    def __init__(self, *, initial_world: str = '', show_tour: bool | None = None) -> None:
        super().__init__(
            application_id='io.github.slavro_1.lull',
            flags=Gio.ApplicationFlags.NON_UNIQUE,
        )
        self._initial_world = initial_world
        self._force_tour = show_tour

        self.settings: dict[str, Any] = load_studio_settings()
        self._world_params = _load_world_params_file()
        self.engine: LullEngineBridge | None = None
        self.catalog: list[dict[str, Any]] = []
        self._catalog_by_id: dict[str, dict[str, Any]] = {}

        self.win: Adw.ApplicationWindow | None = None
        self.gl_area: Gtk.GLArea | None = None
        self._dock_revealer: Gtk.Revealer | None = None
        self._whisper_revealer: Gtk.Revealer | None = None
        self._whisper_title: Gtk.Label | None = None
        self._whisper_star: Gtk.Button | None = None
        self._media_box: Gtk.Box | None = None
        self._media_title: Gtk.Label | None = None
        self._media_artist: Gtk.Label | None = None
        self._snooze_btn: Gtk.Button | None = None
        self._focus_btn: Gtk.Button | None = None
        self._welcome_box: Gtk.Box | None = None

        self._worlds_sheet: WorldsSheet | None = None
        self._sound_sheet: SoundSheet | None = None
        self._look_sheet: LookSheet | None = None
        self._lab_sheet: WorldLabSheet | None = None
        self._dock_buttons: dict[str, Gtk.Button] = {}
        self._active_sheet: str = ''  # '', 'worlds', 'sound', 'look', 'lab'

        self._speed = 1.0
        self._zen_mode = False
        self._paused = False
        self._pause_reason = ''
        self._tick_count = 0
        self._last_render_t = time.monotonic()
        self._fps_ema = 60.0
        self._last_activity_t = time.monotonic()
        self._last_rotate_t = time.monotonic()
        self._focus_total_sec = 0.0
        self._focus_end_t = 0.0
        self._pointer_down = False
        self._history: list[str] = []

        self._ipc: _AsyncIPCServer | None = None
        self._bridge_stop = threading.Event()
        self._bridge_thread: threading.Thread | None = None
        self._timers: list[int] = []

    def do_activate(self) -> None:
        if self.win is not None:
            self.win.present()
            return

        Adw.StyleManager.get_default().set_color_scheme(Adw.ColorScheme.FORCE_DARK)
        self._load_css()
        self._start_live_bridge()

        self.engine = LullEngineBridge(enable_audio_synth=True)
        self.catalog = self.engine.catalog()
        self._catalog_by_id = {w['id']: w for w in self.catalog}

        # Apply persisted favorites & per-world params
        favs = set(self.settings.get('favorites', []))
        for w in self.catalog:
            wid = w['id']
            if wid in favs:
                self.engine.set_world_favorite(wid, True)
            if wid in self._world_params:
                for p in w.get('params', []):
                    if p['name'] in self._world_params[wid]:
                        p['value'] = self._world_params[wid][p['name']]

        start_world = (
            self._initial_world
            or str(self.settings.get('world') or '')
            or 'rainroom'
        )
        if start_world not in self._catalog_by_id and self.catalog:
            start_world = 'rainroom' if 'rainroom' in self._catalog_by_id else self.catalog[0]['id']
        self.engine.select_world(start_world, instant=True)
        self._apply_world_params_to_engine(start_world)
        self._push_engine_state()

        self._build_window()
        self._ipc = _AsyncIPCServer(ipc_socket_path('lull-stage.sock'), self._handle_ipc_command)
        self._ipc.start()

        self._timers.append(GLib.timeout_add(350, self._periodic_ui_tick))
        self.win.present()

    def _load_css(self) -> None:
        css_path = Path(__file__).with_name('style.css')
        provider = Gtk.CssProvider()
        provider.load_from_path(str(css_path))
        Gtk.StyleContext.add_provider_for_display(
            Gdk.Display.get_default(),
            provider,
            Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION,
        )

    def _start_live_bridge(self) -> None:
        """Run MPRIS/weather/cosmos/hardware live-state bridge in a daemon thread."""
        from .. import studio as legacy_studio

        def _worker() -> None:
            with suppress(Exception):
                legacy_studio.live_bridge_loop(self._bridge_stop)

        self._bridge_thread = threading.Thread(target=_worker, name='lull-live-bridge', daemon=True)
        self._bridge_thread.start()

    def _build_window(self) -> None:
        win = Adw.ApplicationWindow(application=self, title='Lull')
        win.add_css_class('lull-window')
        win.set_icon_name('lull')

        w = max(640, min(3840, int(self.settings.get('window_w', 1280))))
        h = max(400, min(2160, int(self.settings.get('window_h', 720))))
        win.set_default_size(w, h)
        if self.settings.get('window_maximized', False):
            win.maximize()
        if self.settings.get('window_fullscreen', False):
            win.fullscreen()

        win.connect('close-request', self._on_close_request)
        win.connect('notify::default-width', self._on_window_resized)
        win.connect('notify::default-height', self._on_window_resized)
        win.connect('realize', self._on_window_realize)
        self.win = win

        overlay = Gtk.Overlay()

        # 1. Full-bleed OpenGL 3.3+ Living Canvas
        gl = Gtk.GLArea()
        gl.set_allowed_apis(Gdk.GLAPI.GL)
        gl.set_required_version(3, 3)
        gl.set_auto_render(False)
        gl.set_hexpand(True)
        gl.set_vexpand(True)
        gl.connect('realize', self._on_gl_realize)
        gl.connect('resize', self._on_gl_resize)
        gl.connect('render', self._on_gl_render)
        gl.connect('unrealize', self._on_gl_unrealize)
        gl.add_tick_callback(self._on_frame_tick)
        self.gl_area = gl
        overlay.set_child(gl)
        self._gl_failure = Gtk.Label(wrap=True, visible=False)
        self._gl_failure.set_can_target(False)
        overlay.add_overlay(self._gl_failure)

        # Pointer motion & interactive canvas touch ripples
        motion = Gtk.EventControllerMotion()
        motion.connect('motion', self._on_canvas_motion)
        gl.add_controller(motion)

        click = Gtk.GestureClick()
        click.connect('pressed', self._on_canvas_pressed)
        click.connect('released', self._on_canvas_released)
        gl.add_controller(click)

        # 2. Quiet Top-Left World Whisper (fades completely in resting state!)
        whisper_rev = Gtk.Revealer()
        whisper_rev.set_transition_type(Gtk.RevealerTransitionType.CROSSFADE)
        whisper_rev.set_transition_duration(220)
        whisper_rev.set_halign(Gtk.Align.START)
        whisper_rev.set_valign(Gtk.Align.START)
        whisper_rev.set_margin_top(18)
        whisper_rev.set_margin_start(18)
        whisper = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        whisper.add_css_class('lull-whisper')
        self._whisper_title = Gtk.Label(label='Midnight Studio Window')
        self._whisper_title.add_css_class('lull-whisper-title')
        whisper.append(self._whisper_title)
        self._whisper_star = Gtk.Button(icon_name='non-starred-symbolic')
        self._whisper_star.add_css_class('flat')
        self._whisper_star.add_css_class('lull-dock-icon-btn')
        self._whisper_star.set_tooltip_text('Favorite current world (S)')
        self._whisper_star.connect('clicked', lambda _b: self._toggle_favorite(self._active_world_id()))
        whisper.append(self._whisper_star)
        whisper_rev.set_child(whisper)
        overlay.add_overlay(whisper_rev)
        self._whisper_revealer = whisper_rev

        # 3. Top-Right Status Pills (Snooze / Focus — ONLY shown when active!)
        top_right = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        top_right.set_halign(Gtk.Align.END)
        top_right.set_valign(Gtk.Align.START)
        top_right.set_margin_top(18)
        top_right.set_margin_end(18)

        self._focus_btn = Gtk.Button(label='Focus 25:00')
        self._focus_btn.add_css_class('lull-status-pill')
        self._focus_btn.set_tooltip_text('Click to cancel focus timer')
        self._focus_btn.set_visible(False)
        self._focus_btn.connect('clicked', lambda _b: self._set_focus_timer(0))
        top_right.append(self._focus_btn)

        self._snooze_btn = Gtk.Button(label='Snoozed · Click to resume')
        self._snooze_btn.add_css_class('lull-status-pill')
        self._snooze_btn.set_tooltip_text('Auto-idle screensaver is snoozed. Click to resume.')
        self._snooze_btn.set_visible(False)
        self._snooze_btn.connect('clicked', lambda _b: self._apply_snooze('off'))
        top_right.append(self._snooze_btn)
        overlay.add_overlay(top_right)

        # 4. Guaranteed-Contrast Bottom-Left Media Pill (ONLY when media eligible & no sheet covering)
        media_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2)
        media_box.add_css_class('lull-media-pill')
        media_box.set_halign(Gtk.Align.START)
        media_box.set_valign(Gtk.Align.END)
        media_box.set_margin_start(20)
        media_box.set_margin_bottom(22)
        media_box.set_size_request(250, -1)
        media_box.set_visible(False)
        self._media_title = Gtk.Label(label='', xalign=0.0)
        self._media_title.add_css_class('lull-media-title')
        self._media_title.set_max_width_chars(30)
        self._media_title.set_ellipsize(gi.repository.Pango.EllipsizeMode.END)
        self._media_artist = Gtk.Label(label='', xalign=0.0)
        self._media_artist.add_css_class('lull-media-artist')
        self._media_artist.set_max_width_chars(30)
        self._media_artist.set_ellipsize(gi.repository.Pango.EllipsizeMode.END)
        media_box.append(self._media_title)
        media_box.append(self._media_artist)
        overlay.add_overlay(media_box)
        self._media_box = media_box

        # 5. Transient Floating Sheets (initially hidden; only one open at a time)
        self._worlds_sheet = WorldsSheet(
            catalog=self.catalog,
            cache_dir=_xdg_cache_dir(),
            on_select=self._on_gallery_select,
            on_toggle_favorite=self._toggle_favorite,
            on_close=lambda: self._open_sheet(''),
        )
        self._worlds_sheet.set_visible(False)
        overlay.add_overlay(self._worlds_sheet)

        self._sound_sheet = SoundSheet(
            on_change=self._update_settings,
            on_close=lambda: self._open_sheet(''),
        )
        self._sound_sheet.set_visible(False)
        overlay.add_overlay(self._sound_sheet)

        self._look_sheet = LookSheet(
            on_change=self._update_settings,
            on_world_param=self._on_world_param_changed,
            on_reset_scene=self._reset_active_scene,
            on_fresh_seed=self._fresh_seed,
            on_focus_timer=self._set_focus_timer,
            on_close=lambda: self._open_sheet(''),
        )
        self._look_sheet.set_visible(False)
        overlay.add_overlay(self._look_sheet)

        self._lab_sheet = WorldLabSheet(
            on_lab_change=self._on_lab_change,
            on_fresh_seed=self._fresh_seed,
            on_reload_shaders=self._reload_shaders,
            on_export_4k=lambda: self._spawn_export('png'),
            on_export_mp4=lambda: self._spawn_export('mp4'),
            on_close=lambda: self._open_sheet(''),
        )
        self._lab_sheet.set_visible(False)
        overlay.add_overlay(self._lab_sheet)

        # 6. Non-intrusive First-Run Welcome Whisper (replaces forced 4-step modal wall!)
        want_welcome = (
            self._force_tour is True
            or (self._force_tour is None and not bool(self.settings.get('onboarding_completed', False)))
        )
        welcome = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=12)
        welcome.add_css_class('lull-welcome-pill')
        welcome.set_halign(Gtk.Align.CENTER)
        welcome.set_valign(Gtk.Align.END)
        welcome.set_margin_bottom(84)
        w_txt = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2)
        wt = Gtk.Label(label='Welcome to Lull', xalign=0.0)
        wt.add_css_class('lull-whisper-title')
        ws = Gtk.Label(label='24 living worlds & gentle soundscapes. Move the pointer anytime for controls.', xalign=0.0)
        ws.add_css_class('lull-muted')
        w_txt.append(wt)
        w_txt.append(ws)
        welcome.append(w_txt)

        wb_explore = Gtk.Button(label='Explore Worlds')
        wb_explore.add_css_class('lull-accent-pill')
        wb_explore.set_valign(Gtk.Align.CENTER)
        wb_explore.connect('clicked', lambda _b: (self._dismiss_welcome(), self._open_sheet('worlds')))
        welcome.append(wb_explore)

        wb_sound = Gtk.Button(label='Play Sound')
        wb_sound.add_css_class('lull-mood-chip')
        wb_sound.set_valign(Gtk.Align.CENTER)
        wb_sound.connect(
            'clicked',
            lambda _b: (self._dismiss_welcome(), self._update_settings({'sound_enabled': True})),
        )
        welcome.append(wb_sound)

        wb_close = Gtk.Button(icon_name='window-close-symbolic')
        wb_close.add_css_class('flat')
        wb_close.add_css_class('lull-dock-icon-btn')
        wb_close.connect('clicked', lambda _b: self._dismiss_welcome())
        welcome.append(wb_close)
        welcome.set_visible(want_welcome)
        overlay.add_overlay(welcome)
        self._welcome_box = welcome

        # 7. Auto-Hiding Bottom Floating Dock (4 calm verbs + Search + Fullscreen + Zen)
        dock_rev = Gtk.Revealer()
        dock_rev.set_transition_type(Gtk.RevealerTransitionType.CROSSFADE)
        dock_rev.set_transition_duration(220)
        dock_rev.set_halign(Gtk.Align.CENTER)
        dock_rev.set_valign(Gtk.Align.END)
        dock_rev.set_margin_bottom(22)

        dock = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
        dock.add_css_class('lull-dock')

        for key, label, tip, cb in (
            ('worlds', 'Worlds', 'Browse worlds (G)', lambda: self._toggle_sheet('worlds')),
            ('sound', 'Sound', 'Ambient soundscape mixer (A)', lambda: self._toggle_sheet('sound')),
            ('look', 'Look', 'Timepiece, atmosphere & scene (C)', lambda: self._toggle_sheet('look')),
            ('prefs', 'Preferences', 'Playback, auto-idle & desktop (Ctrl+,)', self._open_preferences),
        ):
            btn = Gtk.Button(label=label)
            btn.add_css_class('flat')
            btn.add_css_class('lull-dock-btn')
            btn.set_tooltip_text(tip)
            btn.connect('clicked', lambda _b, fn=cb: fn())
            dock.append(btn)
            self._dock_buttons[key] = btn

        sep = Gtk.Box()
        sep.add_css_class('lull-dock-sep')
        dock.append(sep)

        for icon, tip, cb in (
            ('system-search-symbolic', 'Quick Jump & Commands (/)', self._open_palette),
            ('view-fullscreen-symbolic', 'Toggle Fullscreen (F)', self._toggle_fullscreen),
            ('view-conceal-symbolic', 'Zen Mode — hide all chrome (H)', self._toggle_zen),
        ):
            ib = Gtk.Button(icon_name=icon)
            ib.add_css_class('flat')
            ib.add_css_class('lull-dock-icon-btn')
            ib.set_tooltip_text(tip)
            ib.connect('clicked', lambda _b, fn=cb: fn())
            dock.append(ib)

        dock_rev.set_child(dock)
        overlay.add_overlay(dock_rev)
        self._dock_revealer = dock_rev

        # Global window keyboard shortcuts (respecting editable text focus!)
        key_ctl = Gtk.EventControllerKey()
        key_ctl.connect('key-pressed', self._on_key_pressed)
        win.add_controller(key_ctl)

        win.set_content(overlay)
        self._sync_whisper()
        self._wake_chrome()

    # -------------------------------------------------------------------------
    # OpenGL Lifecycle & Frame Pacing
    # -------------------------------------------------------------------------
    def _on_window_realize(self, win: Gtk.Window) -> None:
        surf = win.get_surface()
        if surf is not None:
            surf.connect('notify::state', self._on_surface_state)

    def _on_surface_state(self, surf: Gdk.Surface, _pspec: Any) -> None:
        if isinstance(surf, Gdk.Toplevel):
            st = surf.get_state()
            minimized = bool(st & Gdk.ToplevelState.MINIMIZED)
            self._paused = minimized
            self._pause_reason = 'minimized' if minimized else ''

    def _on_window_resized(self, *_args: Any) -> None:
        if self._worlds_sheet is not None and self._worlds_sheet.get_visible():
            self._sync_active_sheet()

    def _on_gl_realize(self, area: Gtk.GLArea) -> None:
        self._gl_failure.set_visible(False)
        area.make_current()
        err = area.get_error()
        if err is not None:
            self._gl_failure.set_label(f'OpenGL context unavailable: {err.message}')
            self._gl_failure.set_visible(True)
            sys.stderr.write(f'lull-studio: GtkGLArea error: {err.message}\n')
            return
        scale = max(1, area.get_scale_factor())
        w = max(64, area.get_width() * scale)
        h = max(64, area.get_height() * scale)
        assert self.engine is not None
        ok = self.engine.gl_init(w, h)
        if not ok:
            st = self.engine.status()
            self._gl_failure.set_label(st.get('last_error') or 'OpenGL initialization failed. Requires OpenGL 3.3+ Core.')
            self._gl_failure.set_visible(True)
            sys.stderr.write(f"lull-studio: OpenGL init failed: {st.get('last_error', 'unknown')}\n")
        self._last_render_t = time.monotonic()

    def _on_gl_resize(self, area: Gtk.GLArea, width: int, height: int) -> None:
        if self.engine is not None and self.engine.gl_initialized:
            self.engine.gl_resize(width, height)

    def _on_gl_render(self, area: Gtk.GLArea, _gl_ctx: Gdk.GLContext) -> bool:
        if self.engine is None or not self.engine.gl_initialized:
            return False
        now = time.monotonic()
        dt = max(0.001, min(0.06, now - self._last_render_t))
        self._last_render_t = now
        self._fps_ema = self._fps_ema * 0.90 + (1.0 / dt) * 0.10
        fbo = self.engine.current_draw_fbo()
        scale = max(1, area.get_scale_factor())
        w = max(64, area.get_width() * scale)
        h = max(64, area.get_height() * scale)
        self.engine.gl_render(fbo, w, h, dt)
        return True

    def _on_gl_unrealize(self, area: Gtk.GLArea) -> None:
        area.make_current()
        if self.engine is not None:
            self.engine.gl_unrealize()

    def _on_frame_tick(self, _widget: Gtk.Widget, _frame_clock: Gdk.FrameClock) -> bool:
        if self._paused or self.win is None or not self.win.is_visible():
            return GLib.SOURCE_CONTINUE
        self._tick_count += 1
        pacing = str(self.settings.get('pacing', 'whisper'))
        if pacing == 'silent' and (self._tick_count % 2) != 0:
            return GLib.SOURCE_CONTINUE
        if self.gl_area is not None:
            self.gl_area.queue_render()
        return GLib.SOURCE_CONTINUE

    # -------------------------------------------------------------------------
    # Pointer, Touch & Keyboard Routing
    # -------------------------------------------------------------------------
    def _wake_chrome(self) -> None:
        self._last_activity_t = time.monotonic()
        if not self._zen_mode and self._dock_revealer is not None:
            show_dock = self._active_sheet != 'worlds'
            self._dock_revealer.set_reveal_child(show_dock)
            if self._whisper_revealer is not None:
                self._whisper_revealer.set_reveal_child(True)

    def _on_canvas_motion(self, _ctl: Gtk.EventControllerMotion, x: float, y: float) -> None:
        self._wake_chrome()
        if self.gl_area is None or self.engine is None:
            return
        w = max(1.0, float(self.gl_area.get_width()))
        h = max(1.0, float(self.gl_area.get_height()))
        u, v = x / w, 1.0 - y / h
        self.engine.set_pointer(u, v)
        if self._pointer_down and not self._active_sheet and self.settings.get('touch_canvas', True):
            self.engine.touch(u, v, 0.55, True)

    def _on_canvas_pressed(self, _g: Gtk.GestureClick, _n: int, x: float, y: float) -> None:
        self._wake_chrome()
        if self._active_sheet:
            # Clicking the live canvas outside a sheet calmly dismisses the sheet!
            self._open_sheet('')
            return
        self._pointer_down = True
        if self.gl_area is not None and self.engine is not None and self.settings.get('touch_canvas', True):
            w = max(1.0, float(self.gl_area.get_width()))
            h = max(1.0, float(self.gl_area.get_height()))
            self.engine.touch(x / w, 1.0 - y / h, 0.95, True)

    def _on_canvas_released(self, _g: Gtk.GestureClick, _n: int, x: float, y: float) -> None:
        self._pointer_down = False
        if self.gl_area is not None and self.engine is not None:
            w = max(1.0, float(self.gl_area.get_width()))
            h = max(1.0, float(self.gl_area.get_height()))
            self.engine.touch(x / w, 1.0 - y / h, 0.0, False)

    def _focus_is_editable(self) -> bool:
        if self.win is None:
            return False
        w = self.win.get_focus()
        return isinstance(w, (Gtk.Editable, Gtk.TextView))

    def _on_key_pressed(
        self, _ctl: Gtk.EventControllerKey, keyval: int, _kc: int, state: Gdk.ModifierType
    ) -> bool:
        ctrl = bool(state & Gdk.ModifierType.CONTROL_MASK)
        if keyval == Gdk.KEY_Escape:
            if self._active_sheet:
                self._open_sheet('')
                return True
            if self._zen_mode:
                self._zen_mode = False
                self._push_engine_state()
                self._wake_chrome()
                return True
            return False

        if ctrl and keyval in (Gdk.KEY_k, Gdk.KEY_K):
            self._open_palette()
            return True
        if ctrl and keyval == Gdk.KEY_comma:
            self._open_preferences()
            return True
        if keyval == Gdk.KEY_F11:
            self._toggle_fullscreen()
            return True
        if keyval == Gdk.KEY_F1:
            self._open_shortcuts()
            return True

        # Never steal plain typing when user is typing in SearchEntry!
        if self._focus_is_editable():
            return False

        if keyval in (Gdk.KEY_g, Gdk.KEY_G):
            self._toggle_sheet('worlds')
            return True
        if keyval == Gdk.KEY_slash:
            self._open_palette()
            return True
        if keyval == Gdk.KEY_question:
            self._open_shortcuts()
            return True
        if keyval in (Gdk.KEY_a, Gdk.KEY_A):
            self._toggle_sheet('sound')
            return True
        if keyval in (Gdk.KEY_c, Gdk.KEY_C):
            self._toggle_sheet('look')
            return True
        if keyval in (Gdk.KEY_l, Gdk.KEY_L):
            self._toggle_sheet('lab')
            return True
        if keyval in (Gdk.KEY_h, Gdk.KEY_H):
            self._toggle_zen()
            return True
        if keyval in (Gdk.KEY_f, Gdk.KEY_F):
            self._toggle_fullscreen()
            return True
        if keyval in (Gdk.KEY_s, Gdk.KEY_S):
            self._toggle_favorite(self._active_world_id())
            return True
        if keyval in (Gdk.KEY_r, Gdk.KEY_R):
            self._reload_shaders()
            return True
        if keyval == Gdk.KEY_Right:
            self._step_world(1)
            return True
        if keyval == Gdk.KEY_Left:
            self._step_world(-1)
            return True
        return False

    # -------------------------------------------------------------------------
    # Sheet & Dialog Coordination
    # -------------------------------------------------------------------------
    def _toggle_sheet(self, name: str) -> None:
        self._open_sheet('' if self._active_sheet == name else name)

    def _open_sheet(self, name: str) -> None:
        if self._zen_mode and name:
            self._zen_mode = False
        self._active_sheet = name
        if self._worlds_sheet is not None:
            self._worlds_sheet.set_visible(name == 'worlds')
        if self._sound_sheet is not None:
            self._sound_sheet.set_visible(name == 'sound')
        if self._look_sheet is not None:
            self._look_sheet.set_visible(name == 'look')
        if self._lab_sheet is not None:
            self._lab_sheet.set_visible(name == 'lab')

        for k, btn in self._dock_buttons.items():
            if k == name:
                btn.add_css_class('active')
            else:
                btn.remove_css_class('active')

        if self.engine is not None:
            self.engine.set_lab(profile_passes=(name == 'lab'), split_ab=False, split_x=0.5)

        if name:
            self._dismiss_welcome()
            self._sync_active_sheet()
        self._wake_chrome()
        self._maybe_click()

    def _sync_active_sheet(self) -> None:
        wid = self._active_world_id()
        world = self._catalog_by_id.get(wid)
        favs = set(self.settings.get('favorites', []))
        compact = self.win is not None and self.win.get_width() < 920
        if self._worlds_sheet is not None and self._worlds_sheet.get_visible():
            self._worlds_sheet.sync_state(active_world=wid, favorites=favs, compact=compact)
        if self._sound_sheet is not None and self._sound_sheet.get_visible():
            st = self.engine.status() if self.engine else {}
            self._sound_sheet.sync_state(
                self.settings,
                world_sound_label=(world or {}).get('sound_label', 'World audio'),
                ducked=bool(st.get('audio_ducked', False)),
            )
        if self._look_sheet is not None and self._look_sheet.get_visible():
            fm = int(round(self._focus_total_sec / 60.0)) if self._focus_end_t > time.monotonic() else 0
            self._look_sheet.sync_state(self.settings, world=world, speed=self._speed, focus_minutes=fm)

    def _open_preferences(self) -> None:
        if self.win is None:
            return
        self._open_sheet('')
        from .. import studio as legacy_studio

        idle_cfg = load_idle_settings()
        paused_min = self._snooze_minutes()
        wp_diag = legacy_studio.probe_wallpaper_capabilities()
        wp_running = legacy_studio.is_wallpaper_active()
        amb_running = stage_ipc_detailed('status', ambient=True).status == 'ok'
        pl_ids = playlist_world_ids(self.catalog, str(self.settings.get('playlist', 'all')), set(self.settings.get('favorites', [])))

        dlg = build_preferences_dialog(
            parent=self.win,
            settings=self.settings,
            idle_state={
                'enabled': bool(idle_cfg.get('idle_enabled', False)),
                'minutes': float(idle_cfg.get('idle_minutes', 13)),
                'paused_min': paused_min,
            },
            wallpaper_status=f"{wp_diag.get('session', 'desktop').upper()} · {wp_diag.get('compositor', '')} · {'Supported' if wp_diag.get('supported') else 'Unsupported'}",
            wallpaper_active=wp_running,
            ambient_active=amb_running,
            playlist_count=len(pl_ids),
            rotation_remaining=self._rotation_remaining_sec(),
            on_setting_change=self._update_settings,
            on_idle_change=self._on_idle_change,
            on_snooze=self._apply_snooze,
            on_rotate_now=lambda: self._rotate_playlist_world(),
            on_start_saver=self._launch_saver,
            on_toggle_wallpaper=self._toggle_wallpaper,
            on_toggle_ambient=self._toggle_ambient,
            on_open_lab=lambda: self._open_sheet('lab'),
            on_export_4k=lambda: self._spawn_export('png'),
            on_export_mp4=lambda: self._spawn_export('mp4'),
            on_copy_diagnostics=self._copy_diagnostics,
            on_reset_all=self._reset_all_preferences,
            on_show_shortcuts=self._open_shortcuts,
        )
        dlg.present(self.win)

    def _open_palette(self) -> None:
        if self.win is None:
            return
        actions = [
            ('Browse Worlds', 'Open the visual mood gallery (G)', lambda: self._open_sheet('worlds')),
            ('Soundscape Mixer', 'Adjust volume, presets, and rain/hearth layer (A)', lambda: self._open_sheet('sound')),
            ('Clock & Look', 'Customize timepiece face, placement, and amber warmth (C)', lambda: self._open_sheet('look')),
            ('Preferences', 'Auto-idle, rotation, wallpaper, and diagnostics (Ctrl+,)', self._open_preferences),
            ('Toggle Ambient Sound', 'Mute or resume procedural soundscape', lambda: self._update_settings({'sound_enabled': not self.settings.get('sound_enabled', False)})),
            ('Toggle Timepiece', 'Show or hide the clock on canvas', lambda: self._update_settings({'show_clock': not self.settings.get('show_clock', True)})),
            ('Next World in Playlist', 'Crossfade to the next world now', self._rotate_playlist_world),
            ('Zen Mode', 'Hide all UI chrome cleanly (H)', self._toggle_zen),
            ('Toggle Fullscreen', 'Fill the entire display (F)', self._toggle_fullscreen),
            ('Focus Timer: 25 min', 'Start a 25-minute calm focus session', lambda: self._set_focus_timer(25)),
            ('Focus Timer: 50 min', 'Start a 50-minute deep-work session', lambda: self._set_focus_timer(50)),
            ('Snooze Auto-Idle: 1 hour', 'Pause screensaver watcher for 60 minutes', lambda: self._apply_snooze('60')),
            ('Snooze Auto-Idle: Until resumed', 'Pause screensaver watcher indefinitely', lambda: self._apply_snooze('forever')),
            ('Resume Auto-Idle', 'Re-arm screensaver watcher', lambda: self._apply_snooze('off')),
            ('Start Screensaver Now', 'Launch fullscreen Lull screensaver', self._launch_saver),
            ('Open World Lab', 'Live GPU pass timings, shader reload & export (L)', lambda: self._open_sheet('lab')),
            ('Keyboard Shortcuts', 'Show all keyboard shortcuts (?)', self._open_shortcuts),
        ]
        dlg = build_command_palette_dialog(
            catalog=self.catalog,
            actions=actions,
            on_select_world=lambda wid: self._select_world(wid),
        )
        dlg.present(self.win)

    def _open_shortcuts(self) -> None:
        if self.win is not None:
            build_shortcuts_dialog(self.win).present()

    def _dismiss_welcome(self) -> None:
        if self._welcome_box is not None and self._welcome_box.get_visible():
            self._welcome_box.set_visible(False)
        if not self.settings.get('onboarding_completed', False):
            self.settings['onboarding_completed'] = True
            save_studio_settings({'onboarding_completed': True})

    # -------------------------------------------------------------------------
    # State Synchronization & Persistence (Single Authoritative Writer)
    # -------------------------------------------------------------------------
    def _active_world_id(self) -> str:
        return self.engine.active_world_id() if self.engine else str(self.settings.get('world', 'rainroom'))

    def _apply_world_params_to_engine(self, wid: str) -> None:
        if self.engine is None:
            return
        saved = self._world_params.get(wid, {})
        for name, val in saved.items():
            self.engine.set_world_param(name, val)

    def _push_engine_state(self) -> None:
        if self.engine is None:
            return
        s = self.settings
        preset = str(s.get('sound_preset', 'auto'))
        self.engine.set_audio(
            enabled=bool(s.get('sound_enabled', False)),
            preset=preset,
            auto_follow=(preset == 'auto'),
            volume=float(s.get('sound_volume', 0.45)),
            layer2=str(s.get('sound_layer2', 'none')),
            layer2_volume=float(s.get('sound_layer2_volume', 0.35)),
            capture_reactive=bool(s.get('audio_reactive', False)),
        )
        self.engine.set_look(
            show_clock=bool(s.get('show_clock', True)),
            clock_style=str(s.get('clock_style', 'auto')),
            clock_pos=str(s.get('clock_pos', 'auto')),
            clock_24h=bool(s.get('clock_24h', False)),
            clock_subtle=bool(s.get('clock_subtle', False)),
            amber_mode=str(s.get('amber_mode', 'auto')),
            vinyl_mood=bool(s.get('vinyl_mood', True)),
            room_light_auto=bool(s.get('room_light_auto', True)),
            zen_mode=self._zen_mode,
        )
        self.engine.set_scene_tuning(
            speed=self._speed,
            bloom_mul=float(s.get('bloom', 1.0)),
            audio_gain=float(s.get('audio_gain', 1.0)),
            sun_override=False,
            sun_val=0.0,
            touch_canvas=bool(s.get('touch_canvas', True)),
            terrarium_memory=bool(s.get('terrarium_memory', True)),
            weather_enabled=bool(s.get('weather_enabled', False)),
        )
        lat = float(s.get('lat', 0.0))
        lon = float(s.get('lon', 0.0))
        if lat or lon:
            self.engine.set_location(lat, lon)

    def _update_settings(self, updates: dict[str, Any]) -> None:
        persist: dict[str, Any] = {}
        for k, v in updates.items():
            if k == 'speed':
                self._speed = float(v)
            else:
                self.settings[k] = v
                persist[k] = v
        if persist:
            save_studio_settings(persist)
        self._push_engine_state()
        self._sync_active_sheet()
        self._maybe_click()

    def _on_gallery_select(self, wid: str, close_after: bool) -> None:
        self._select_world(wid)
        if close_after:
            self._open_sheet('')

    def _select_world(self, wid: str, *, instant: bool = False) -> None:
        if self.engine is None or wid not in self._catalog_by_id:
            return
        prev = self._active_world_id()
        if prev and prev != wid:
            self._history.append(prev)
            if len(self._history) > 24:
                self._history.pop(0)
        self.engine.select_world(wid, instant=instant)
        self._apply_world_params_to_engine(wid)
        self.settings['world'] = wid
        save_studio_settings({'world': wid})
        self._last_rotate_t = time.monotonic()
        self._sync_whisper()
        self._sync_active_sheet()
        self._maybe_click()

    def _step_world(self, delta: int) -> None:
        if not self.catalog:
            return
        ids = [w['id'] for w in self.catalog]
        cur = self._active_world_id()
        idx = ids.index(cur) if cur in ids else 0
        self._select_world(ids[(idx + delta) % len(ids)])

    def _rotate_playlist_world(self) -> None:
        favs = set(self.settings.get('favorites', []))
        pool = playlist_world_ids(self.catalog, str(self.settings.get('playlist', 'all')), favs)
        if not pool:
            return
        cur = self._active_world_id()
        order = str(self.settings.get('order', 'random'))
        if order == 'sequential' or len(pool) <= 1:
            idx = pool.index(cur) if cur in pool else -1
            nxt = pool[(idx + 1) % len(pool)]
        else:
            candidates = [w for w in pool if w != cur] or pool
            nxt = random.choice(candidates)
        self._select_world(nxt)

    def _toggle_favorite(self, wid: str) -> None:
        if not wid:
            return
        favs = list(self.settings.get('favorites', []))
        if wid in favs:
            favs.remove(wid)
            is_fav = False
        else:
            favs.append(wid)
            is_fav = True
        self.settings['favorites'] = favs
        save_studio_settings({'favorites': favs})
        if self.engine is not None:
            self.engine.set_world_favorite(wid, is_fav)
        self._sync_whisper()
        self._sync_active_sheet()
        self._maybe_click()

    def _on_world_param_changed(self, name: str, value: float) -> None:
        wid = self._active_world_id()
        if self.engine is not None:
            self.engine.set_world_param(name, value)
        world = self._catalog_by_id.get(wid)
        if world:
            for p in world.get('params', []):
                if p['name'] == name:
                    p['value'] = value
                    break
        self._world_params.setdefault(wid, {})[name] = value
        _save_world_params_file(self._world_params)

    def _reset_active_scene(self) -> None:
        wid = self._active_world_id()
        self._speed = 1.0
        if self.engine is not None:
            self.engine.reset_world_params()
        world = self._catalog_by_id.get(wid)
        if world:
            for p in world.get('params', []):
                p['value'] = p.get('default', 0.0)
        self._world_params.pop(wid, None)
        _save_world_params_file(self._world_params)
        self._update_settings({'bloom': 1.0})

    def _fresh_seed(self) -> None:
        if self.engine is not None:
            self.engine.fresh_seed()
        if self._lab_sheet is not None:
            self._lab_sheet.set_notice('Simulation reseeded.')

    def _reload_shaders(self) -> None:
        if self.engine is not None:
            self.engine.reload_shaders()
        if self._lab_sheet is not None:
            self._lab_sheet.set_notice('Reloaded active world shaders.')

    def _on_lab_change(self, split_ab: bool, split_x: float) -> None:
        if self.engine is not None:
            self.engine.set_lab(profile_passes=(self._active_sheet == 'lab'), split_ab=split_ab, split_x=split_x)

    def _toggle_zen(self) -> None:
        self._zen_mode = not self._zen_mode
        if self._zen_mode:
            self._open_sheet('')
            if self._dock_revealer is not None:
                self._dock_revealer.set_reveal_child(False)
            if self._whisper_revealer is not None:
                self._whisper_revealer.set_reveal_child(False)
        else:
            self._wake_chrome()
        self._push_engine_state()

    def _toggle_fullscreen(self) -> None:
        if self.win is None:
            return
        if self.win.is_fullscreen():
            self.win.unfullscreen()
        else:
            self.win.fullscreen()

    def _set_focus_timer(self, minutes: int) -> None:
        if minutes <= 0:
            self._focus_total_sec = 0.0
            self._focus_end_t = 0.0
        else:
            self._focus_total_sec = float(minutes * 60)
            self._focus_end_t = time.monotonic() + self._focus_total_sec
        self._sync_active_sheet()

    def _maybe_click(self) -> None:
        if self.engine is not None and self.settings.get('ui_clicks', False):
            self.engine.trigger_click(1100.0)

    def _sync_whisper(self) -> None:
        wid = self._active_world_id()
        world = self._catalog_by_id.get(wid)
        if self._whisper_title is not None:
            self._whisper_title.set_label((world or {}).get('name', wid))
        if self._whisper_revealer is not None:
            cz = (world or {}).get('clock_zone', 'top_left')
            pos = str(self.settings.get('clock_pos', 'auto'))
            eff = cz if pos == 'auto' else pos
            # Never overlap the world's active timepiece!
            self._whisper_revealer.set_halign(
                Gtk.Align.START if eff == 'center' else Gtk.Align.CENTER
            )
            self._whisper_revealer.set_margin_start(18 if eff == 'center' else 0)
        if self._whisper_star is not None:
            is_fav = wid in set(self.settings.get('favorites', []))
            self._whisper_star.set_icon_name('starred-symbolic' if is_fav else 'non-starred-symbolic')
            if is_fav:
                self._whisper_star.add_css_class('starred')
            else:
                self._whisper_star.remove_css_class('starred')

    # -------------------------------------------------------------------------
    # Companion Shell & Periodic Timers
    # -------------------------------------------------------------------------
    def _idle_runtime(self) -> IdleRuntime | None:
        disp = os.environ.get('WAYLAND_DISPLAY') or os.environ.get('DISPLAY') or ':0'
        try:
            return IdleRuntime(disp)
        except OSError:
            return None

    def _snooze_minutes(self) -> int:
        rt = self._idle_runtime()
        if rt is None:
            return 0
        try:
            if rt.is_paused_indefinite():
                return -1
            rem = float(rt.paused_remaining())
            if rem == float('inf'):
                return -1
            return int(max(1, round(rem / 60.0))) if rem > 0 else 0
        except Exception:
            return 0

    def _apply_snooze(self, mode: str) -> None:
        rt = self._idle_runtime()
        if rt is not None:
            if mode == 'off':
                rt.resume()
            elif mode == 'forever':
                rt.pause_indefinite()
            else:
                with suppress(ValueError):
                    rt.pause(int(mode))
        self._update_status_pills()

    def _on_idle_change(self, enabled: bool, minutes: int) -> None:
        cfg = load_idle_settings(quiet=True)
        cfg['idle_enabled'] = bool(enabled)
        cfg['idle_minutes'] = int(minutes)
        save_idle_settings(cfg)
        lull_idle = ROOT / 'lull-idle'
        if lull_idle.is_file():
            cmd = [str(lull_idle), '--start' if enabled else '--stop']
            subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def _launch_saver(self) -> None:
        lull_bin = ROOT / 'lull'
        if lull_bin.is_file():
            subprocess.Popen([str(lull_bin), '--saver'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def _toggle_wallpaper(self, enable: bool) -> None:
        lull_bin = ROOT / 'lull'
        if not lull_bin.is_file():
            return
        action = 'apply' if enable else 'stop'
        args = [str(lull_bin), 'wallpaper', action]
        if enable:
            args.append(self._active_world_id())
        subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def _toggle_ambient(self, enable: bool) -> None:
        lull_bin = ROOT / 'lull'
        if not lull_bin.is_file():
            return
        args = [str(lull_bin), '--ambient'] if enable else [str(lull_bin), '--ambient', '--stop']
        subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def _spawn_export(self, mode: str) -> None:
        lull_bin = ROOT / 'lull'
        if not lull_bin.is_file():
            return
        wid = self._active_world_id()
        if mode == 'png':
            args = [str(lull_bin), 'export', '--world', wid, '--res', '3840x2160']
            msg = f'Exporting 4K PNG of {wid} to ~/Pictures/lull/…'
        else:
            args = [str(lull_bin), 'export', wid, '--mode', 'mp4', '--seconds', '15']
            msg = f'Exporting 15s silent MP4 of {wid} to ~/Pictures/lull/…'
        subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if self._lab_sheet is not None:
            self._lab_sheet.set_notice(msg)

    def _copy_diagnostics(self) -> str:
        report = collect_diagnostics(as_json=False)
        with suppress(Exception):
            save_diagnostics(report)
        return report

    def _reset_all_preferences(self) -> None:
        reset_studio_settings()
        self.settings = load_studio_settings()
        self._world_params = {}
        with suppress(OSError):
            _world_params_path().unlink()
        self._speed = 1.0
        self._push_engine_state()
        self._sync_whisper()
        self._sync_active_sheet()

    def _rotation_remaining_sec(self) -> float:
        mins = float(self.settings.get('minutes', 0))
        if mins <= 0:
            return 0.0
        rem = mins * 60.0 - (time.monotonic() - self._last_rotate_t)
        return max(0.0, rem)

    def _update_status_pills(self) -> None:
        now = time.monotonic()
        if self._snooze_btn is not None:
            sm = self._snooze_minutes()
            if sm == 0 or self._zen_mode:
                self._snooze_btn.set_visible(False)
            elif sm < 0:
                self._snooze_btn.set_label('Snoozed · Until resumed')
                self._snooze_btn.set_visible(True)
            else:
                self._snooze_btn.set_label(f'Snoozed · {sm}m')
                self._snooze_btn.set_visible(True)

        if self._focus_btn is not None:
            if self._focus_end_t > now and not self._zen_mode:
                rem = int(self._focus_end_t - now)
                mm, ss = divmod(rem, 60)
                self._focus_btn.set_label(f'Focus {mm:02d}:{ss:02d}')
                self._focus_btn.set_visible(True)
            else:
                if self._focus_end_t > 0.0 and now >= self._focus_end_t:
                    self._focus_end_t = 0.0
                    self._focus_total_sec = 0.0
                    if self.engine is not None:
                        self.engine.trigger_chime()
                self._focus_btn.set_visible(False)

    def _periodic_ui_tick(self) -> bool:
        now = time.monotonic()

        # Auto-hide dock & whisper when resting on pure canvas
        if not self._active_sheet and not self._zen_mode and (now - self._last_activity_t) > 3.5:
            if self._dock_revealer is not None and self._dock_revealer.get_reveal_child():
                self._dock_revealer.set_reveal_child(False)
            if self._whisper_revealer is not None and self._whisper_revealer.get_reveal_child():
                self._whisper_revealer.set_reveal_child(False)

        # Auto-rotation timer
        mins = float(self.settings.get('minutes', 0))
        if mins > 0 and not self._paused and (now - self._last_rotate_t) >= mins * 60.0:
            self._rotate_playlist_world()

        self._update_status_pills()

        # Live media pill & optional World Lab metrics
        if self.engine is not None:
            st = self.engine.status()
            if self._lab_sheet is not None and self._lab_sheet.get_visible():
                self._lab_sheet.update_metrics(st, self._fps_ema)

            if self._media_box is not None:
                mode = str(self.settings.get('media_mode', 'playing'))
                m_active = bool(st.get('media_active', False))
                m_play = bool(st.get('media_playing', False))
                show_m = (
                    not self._zen_mode
                    and self._active_sheet != 'worlds'
                    and m_active
                    and (mode == 'always' or (mode == 'playing' and m_play))
                )
                self._media_box.set_visible(show_m)
                if show_m and self._media_title is not None and self._media_artist is not None:
                    self._media_title.set_label(str(st.get('media_title', '') or 'Playing'))
                    self._media_artist.set_label(str(st.get('media_artist', '')))
        return GLib.SOURCE_CONTINUE

    # -------------------------------------------------------------------------
    # Async Unix IPC Handler (lull ctl & lull-tray compatibility)
    # -------------------------------------------------------------------------
    def _handle_ipc_command(self, cmd: str) -> dict[str, Any]:
        parts = cmd.split()
        if not parts:
            return {'ok': False, 'error': 'empty'}
        verb = parts[0].lower()
        arg = parts[1] if len(parts) > 1 else ''

        if verb == 'status':
            st = self.engine.status() if self.engine else {}
            wid = self._active_world_id()
            world = self._catalog_by_id.get(wid) or {}
            pl_ids = playlist_world_ids(self.catalog, str(self.settings.get('playlist', 'all')), set(self.settings.get('favorites', [])))
            return {
                'ok': True,
                'mode': 'studio',
                'backend': 'gtk4_gl',
                'wm': 'Wayland' if os.environ.get('WAYLAND_DISPLAY') else 'X11',
                'layer_role': 'window',
                'paused': self._paused,
                'pause_reason': self._pause_reason,
                'world': wid,
                'world_title': world.get('name', wid),
                'sound': bool(self.settings.get('sound_enabled', False)),
                'preset': str(self.settings.get('sound_preset', 'auto')),
                'layer2': str(self.settings.get('sound_layer2', 'none')),
                'layer2_volume': float(self.settings.get('sound_layer2_volume', 0.35)),
                'volume': float(self.settings.get('sound_volume', 0.45)),
                'ducked': bool(st.get('audio_ducked', False)),
                'audio_reactive': bool(self.settings.get('audio_reactive', False)),
                'amber': str(self.settings.get('amber_mode', 'auto')),
                'pacing': str(self.settings.get('pacing', 'whisper')),
                'playlist': str(self.settings.get('playlist', 'all')),
                'order': str(self.settings.get('order', 'random')),
                'rotate_minutes': float(self.settings.get('minutes', 10)),
                'rotation_remaining_sec': round(self._rotation_remaining_sec(), 1),
                'playlist_world_count': len(pl_ids),
                'gallery': self._active_sheet == 'worlds',
                'lab': self._active_sheet == 'lab',
                'zen': self._zen_mode,
                'fps': 0.0 if self._paused else round(self._fps_ema, 1),
                'gpu_ms': round(float(st.get('gpu_ms', 0.0)), 2),
                'gl_version': st.get('gl_version', ''),
            }

        if verb == 'raise':
            self._paused = False
            self._pause_reason = ''
            if self.win is not None:
                self.win.present()
            return {'ok': True}

        if verb == 'quit':
            GLib.idle_add(self.quit)
            return {'ok': True}

        if verb == 'world' and arg:
            if arg in self._catalog_by_id:
                self._select_world(arg)
                return {'ok': True, 'world': arg}
            return {'ok': False, 'error': f'unknown world: {arg}'}

        if verb == 'next':
            self._step_world(1)
            return {'ok': True, 'world': self._active_world_id()}

        if verb == 'prev':
            self._step_world(-1)
            return {'ok': True, 'world': self._active_world_id()}

        if verb == 'rotate':
            self._rotate_playlist_world()
            return {'ok': True, 'world': self._active_world_id()}

        if verb == 'sound':
            if arg in ('on', 'true', '1'):
                self._update_settings({'sound_enabled': True})
            elif arg in ('off', 'false', '0'):
                self._update_settings({'sound_enabled': False})
            elif arg == 'toggle' or not arg:
                self._update_settings({'sound_enabled': not self.settings.get('sound_enabled', False)})
            else:
                try:
                    p = normalize_sound_preset(arg, allow_auto=True)
                    self._update_settings({'sound_preset': p, 'sound_enabled': True})
                except ValueError as exc:
                    return {'ok': False, 'error': str(exc)}
            return {'ok': True}

        if verb == 'volume' and arg:
            try:
                v = max(0.0, min(1.0, float(arg)))
            except ValueError:
                return {'ok': False, 'error': 'invalid volume'}
            self._update_settings({'sound_volume': v})
            return {'ok': True}

        if verb == 'layer2' and arg:
            try:
                p = normalize_sound_preset(arg, allow_none=True)
            except ValueError as exc:
                return {'ok': False, 'error': str(exc)}
            self._update_settings({'sound_layer2': p})
            return {'ok': True}

        if verb == 'layer2_volume' and arg:
            try:
                v = max(0.0, min(1.0, float(arg)))
            except ValueError:
                return {'ok': False, 'error': 'invalid layer2_volume'}
            self._update_settings({'sound_layer2_volume': v})
            return {'ok': True}

        if verb == 'playlist' and arg:
            self._update_settings({'playlist': arg, 'day_arc': arg == 'day_arc'})
            return {'ok': True}

        if verb == 'order' and arg in ('random', 'sequential', 'day_arc'):
            self._update_settings({'order': arg})
            return {'ok': True}

        if verb == 'pacing' and arg in ('silent', 'whisper', 'ultra'):
            self._update_settings({'pacing': arg})
            return {'ok': True}

        if verb == 'gallery':
            if arg in ('on', 'true', '1'):
                self._open_sheet('worlds')
            elif arg in ('off', 'false', '0'):
                self._open_sheet('')
            else:
                self._toggle_sheet('worlds')
            return {'ok': True}

        if verb == 'zen':
            want = (not self._zen_mode) if (not arg or arg == 'toggle') else (arg in ('on', 'true', '1'))
            if want != self._zen_mode:
                self._toggle_zen()
            return {'ok': True}

        if verb == 'reload':
            self.settings = load_studio_settings()
            self._push_engine_state()
            self._sync_whisper()
            self._sync_active_sheet()
            return {'ok': True}

        return {'ok': False, 'error': f'unsupported command: {verb}'}

    def _on_close_request(self, win: Gtk.Window) -> bool:
        updates = {
            'window_w': max(640, int(win.get_width())),
            'window_h': max(400, int(win.get_height())),
            'window_maximized': bool(win.is_maximized()),
            'window_fullscreen': bool(win.is_fullscreen()),
        }
        with suppress(Exception):
            save_studio_settings(updates)
        return False

    def do_shutdown(self) -> None:
        for tid in self._timers:
            with suppress(Exception):
                GLib.source_remove(tid)
        self._timers.clear()
        if self._ipc is not None:
            self._ipc.stop()
            self._ipc = None
        self._bridge_stop.set()
        if self.engine is not None:
            self.engine.destroy()
            self.engine = None
        Adw.Application.do_shutdown(self)


def launch_studio(
    argv: list[str] | None = None,
    *,
    initial_world: str = '',
    show_tour: bool | None = None,
) -> int:
    app = LullStudioApp(initial_world=initial_world, show_tour=show_tour)
    return int(app.run([]))
