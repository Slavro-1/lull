"""Lull (Living Canvas) StatusNotifierItem and its desktop-hosted menu."""
from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import suppress
import fcntl
from functools import partial
import math
import os
from pathlib import Path
import signal
import struct
import subprocess
import sys

from . import config_store, studio
from .paths import COMMANDS


def _autostart_path() -> Path:
    config = Path(os.environ.get('XDG_CONFIG_HOME', ''))
    base = config if config.is_absolute() else Path.home() / '.config'
    return base / 'autostart' / 'lull-tray.desktop'


def _tray_exec_path() -> Path:
    candidate = COMMANDS / 'lull-tray'
    if candidate.is_file():
        return candidate
    return Path(__file__).resolve().parents[1] / 'lull-tray'


def _is_owned_autostart(path: Path) -> bool:
    if path.is_symlink():
        return False
    try:
        lines = path.read_text(encoding='utf-8').splitlines()
    except (FileNotFoundError, UnicodeError, OSError):
        return False
    if '# Managed-By: lull-tray' in lines:
        return True
    known_execs = {
        str(COMMANDS / 'lull-tray'),
        str(Path(__file__).resolve().parents[1] / 'lull-tray'),
        '/usr/bin/lull-tray',
        '/usr/local/bin/lull-tray',
    }
    has_name = any(line in ('Name=Lull Tray', 'Name=Lull — Living Canvas Tray') for line in lines)
    has_exec = any(line.startswith('Exec=') and line[5:].strip() in known_execs for line in lines)
    return has_name and has_exec


def install_autostart() -> Path:
    path = _autostart_path()
    if path.exists() or path.is_symlink():
        if not _is_owned_autostart(path):
            raise RuntimeError(f'Refusing to overwrite unrecognized autostart entry: {path}')
    exec_cmd = str(_tray_exec_path())
    desktop = (
        '[Desktop Entry]\n'
        '# Managed-By: lull-tray\n'
        'Type=Application\n'
        'Name=Lull Tray\n'
        'Comment=Quick controls for Lull Studio, screensaver, and live wallpaper\n'
        f'Exec={exec_cmd}\n'
        'Icon=lull\n'
        'Terminal=false\n'
        'Categories=Utility;Graphics;\n'
        'X-KDE-autostart-phase=2\n'
        'X-GNOME-Autostart-enabled=true\n'
    )
    studio._atomic_write(path, desktop.encode('utf-8'))
    return path


def remove_autostart() -> bool:
    path = _autostart_path()
    if not _is_owned_autostart(path):
        return False
    try:
        path.unlink()
        return True
    except FileNotFoundError:
        return False


def _idle_paused_minutes() -> int:
    try:
        from .idle import session as _idle_session
        from .idle.runtime import Runtime
        kind = _idle_session.session_type()
        display = os.environ.get('WAYLAND_DISPLAY' if kind == 'wayland' else 'DISPLAY', '')
        rt = Runtime('/'.join((kind, display)))
        rem = rt.paused_remaining()
        return int(math.ceil(rem / 60.0)) if rem > 0 else 0
    except Exception:
        return 0


def _spawn_detached(cmd: list[str]) -> None:
    try:
        subprocess.Popen(
            cmd,
            start_new_session=True,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
    except OSError as exc:
        print(f'lull-tray: failed to launch {cmd[0]}: {exc}', file=sys.stderr)


def _cmd_path(name: str) -> str:
    candidate = COMMANDS / name
    if candidate.is_file():
        return str(candidate)
    local = Path(__file__).resolve().parents[1] / name
    if local.is_file():
        return str(local)
    return name


def _acquire_instance_lock():
    lock_path = studio._cache_dir() / 'tray.lock'
    lock_path.parent.mkdir(parents=True, exist_ok=True)
    stream = lock_path.open('a')
    try:
        fcntl.flock(stream, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        stream.close()
        return None
    return stream


def render_tray_image(size: int = 64) -> tuple[int, int, bytes]:
    """Paint the triple-orbit emblem and serialize its pixels for SNI."""
    import cairo

    surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size)
    ctx = cairo.Context(surface)
    ctx.scale(size / 64, size / 64)
    ctx.translate(32, 32)
    disc = cairo.RadialGradient(-5, -6, 0, -5, -6, 33)
    disc.add_color_stop_rgb(0, 29 / 255, 35 / 255, 50 / 255)
    disc.add_color_stop_rgb(0.68, 14 / 255, 18 / 255, 26 / 255)
    disc.add_color_stop_rgb(1, 8 / 255, 10 / 255, 15 / 255)
    ctx.arc(0, 0, 28.8, 0, math.tau)
    ctx.set_source(disc)
    ctx.fill_preserve()
    ctx.set_source_rgba(226 / 255, 196 / 255, 141 / 255, 200 / 255)
    ctx.set_line_width(1.6)
    ctx.stroke()

    rx, ry = 21.76, 9.28
    for angle, color, width, node in (
        (-28, (238, 212, 160, 235), 2.1, 0.25),
        (32, (214, 178, 114, 215), 2, 2.35),
        (92, (246, 226, 186, 185), 1.8, 4.45),
    ):
        ctx.save()
        ctx.rotate(math.radians(angle))
        ctx.save()
        ctx.scale(rx, ry)
        ctx.arc(0, 0, 1, 0, math.tau)
        ctx.restore()
        ctx.set_source_rgba(*(channel / 255 for channel in color))
        ctx.set_line_width(width)
        ctx.stroke()
        ctx.arc(rx * math.cos(node), ry * math.sin(node), 2.3, 0, math.tau)
        ctx.set_source_rgb(1, 243 / 255, 214 / 255)
        ctx.fill()
        ctx.restore()

    core = cairo.RadialGradient(0, 0, 0, 0, 0, 9.7)
    core.add_color_stop_rgb(0, 1, 248 / 255, 230 / 255)
    core.add_color_stop_rgb(0.55, 230 / 255, 195 / 255, 126 / 255)
    core.add_color_stop_rgba(1, 230 / 255, 195 / 255, 126 / 255, 0)
    ctx.arc(0, 0, 9.7, 0, math.tau)
    ctx.set_source(core)
    ctx.fill()
    ctx.arc(0, 0, 3.8, 0, math.tau)
    ctx.set_source_rgb(1, 244 / 255, 216 / 255)
    ctx.fill()

    surface.flush()
    data = surface.get_data()
    stride = surface.get_stride()
    pixels = bytearray()
    for row in range(size):
        # Cairo stores premultiplied 0xAARRGGBB words in native byte order.
        for (pixel,) in struct.iter_unpack('=I', data[row * stride:row * stride + size * 4]):
            alpha = pixel >> 24
            pixels.append(alpha)
            for shift in (16, 8, 0):
                channel = (pixel >> shift) & 255
                pixels.append(min(255, (channel * 255 + alpha // 2) // alpha) if alpha else 0)
    return size, size, bytes(pixels)


SOUND_LAYER2_CHOICES = (('none', 'Off'), *config_store.SOUND_PRESET_ITEMS)
SOUND_LAYER2_LABELS = dict(SOUND_LAYER2_CHOICES)
PACING_CHOICES = tuple((mode, mode.title()) for mode in config_store.PACING_MODES)

SNI = 'org.kde.StatusNotifierItem'
SNI_PATH = '/StatusNotifierItem'
WATCHER = 'org.kde.StatusNotifierWatcher'
MENU = 'com.canonical.dbusmenu'
MENU_PATH = '/MenuBar'
IPC_TIMEOUT = 0.25

MENU_XML = f"""
<interface name="{MENU}">
  <property name="Version" type="u" access="read"/>
  <property name="Status" type="s" access="read"/>
  <property name="TextDirection" type="s" access="read"/>
  <property name="IconThemePath" type="as" access="read"/>
  <method name="GetLayout">
    <arg type="i" direction="in"/><arg type="i" direction="in"/><arg type="as" direction="in"/>
    <arg type="u" direction="out"/><arg type="(ia{{sv}}av)" direction="out"/>
  </method>
  <method name="GetGroupProperties">
    <arg type="ai" direction="in"/><arg type="as" direction="in"/><arg type="a(ia{{sv}})" direction="out"/>
  </method>
  <method name="GetProperty">
    <arg type="i" direction="in"/><arg type="s" direction="in"/><arg type="v" direction="out"/>
  </method>
  <method name="Event">
    <arg type="i" direction="in"/><arg type="s" direction="in"/><arg type="v" direction="in"/>
    <arg type="u" direction="in"/>
  </method>
  <method name="EventGroup"><arg type="a(isvu)" direction="in"/><arg type="ai" direction="out"/></method>
  <method name="AboutToShow"><arg type="i" direction="in"/><arg type="b" direction="out"/></method>
  <method name="AboutToShowGroup">
    <arg type="ai" direction="in"/><arg type="ai" direction="out"/><arg type="ai" direction="out"/>
  </method>
  <signal name="LayoutUpdated"><arg type="u"/><arg type="i"/></signal>
  <signal name="ItemsPropertiesUpdated"><arg type="a(ia{{sv}})"/><arg type="a(ias)"/></signal>
</interface>
"""


class Tray:
    def __init__(self, gio, glib, loop, pixmap):
        self.gio, self.glib, self.loop = gio, glib, loop
        self.variant = glib.Variant
        self.bus = None
        self.pending_status = {}
        self.sni_properties = {
            'Category': self.variant('s', 'ApplicationStatus'),
            'Id': self.variant('s', 'lull-living-canvas'),
            'Title': self.variant('s', 'Lull'),
            'Status': self.variant('s', 'Active'),
            'WindowId': self.variant('u', 0),
            'IconName': self.variant('s', 'lull'),
            'IconPixmap': self.variant('a(iiay)', [pixmap]),
            'ToolTip': self.variant('(sa(iiay)ss)', (
                '', [], 'Lull', 'Living Canvas — Ambient Studio, Wallpaper & Soundscapes')),
            'ItemIsMenu': self.variant('b', False),
            'Menu': self.variant('o', MENU_PATH),
        }
        self.menu_properties = {
            'Version': self.variant('u', 3),
            'Status': self.variant('s', 'normal'),
            'TextDirection': self.variant('s', 'ltr'),
            'IconThemePath': self.variant('as', []),
        }
        self.sni_actions = {
            'Activate': self.open_studio,
            'SecondaryActivate': self.toggle_ambient_fresh,
            'ContextMenu': self.refresh,
        }
        sni_xml = f'<interface name="{SNI}">' + ''.join(
            f'<property name="{name}" type="{value.get_type_string()}" access="read"/>'
            for name, value in self.sni_properties.items()
        ) + ''.join(
            f'<method name="{name}"><arg type="i" direction="in"/><arg type="i" direction="in"/></method>'
            for name in self.sni_actions
        ) + '</interface>'
        self.interfaces = gio.DBusNodeInfo.new_for_xml(f'<node>{sni_xml}{MENU_XML}</node>')

        self.items = {0: {'children-display': self.variant('s', 'submenu')}}
        self.children = {0: []}
        self.actions = {}
        self.add_item('Open Lull Studio', self.open_studio)
        self.add_item('Start Screensaver Now', partial(self.launch, 'lull', '--saver'))
        self.add_item()
        self.sound = self.add_item('Soundscape', self.toggle_sound, toggle='checkmark')
        layer = self.add_item('Sound Layer 2 (Bed)', submenu=True)
        self.layer_choices = {
            key: self.add_item(label, partial(self.set_preference, 'sound_layer2', key, f'layer2 {key}', True),
                               parent=layer, toggle='radio')
            for key, label in SOUND_LAYER2_CHOICES
        }
        pacing = self.add_item('Pacing', submenu=True)
        self.pacing_choices = {
            key: self.add_item(label, partial(self.set_preference, 'pacing', key, f'pacing {key}'),
                               parent=pacing, toggle='radio')
            for key, label in PACING_CHOICES
        }
        self.add_item()
        self.wallpaper = self.add_item('Live Desktop Wallpaper: Off', self.toggle_wallpaper)
        self.ambient = self.add_item('Background Ambient Audio: Off', self.toggle_ambient_fresh)
        self.idle = self.add_item('Pause Auto-Idle (1 hour)', self.toggle_idle)
        self.add_item()
        self.add_item('Quit Tray', loop.quit)
        self.refresh_preferences()

    def add_item(self, label=None, action=None, *, parent=0, toggle=None, submenu=False):
        item = len(self.items)
        props = {'type': self.variant('s', 'separator')} if label is None else {
            'label': self.variant('s', label)
        }
        if toggle:
            props.update({'toggle-type': self.variant('s', toggle), 'toggle-state': self.variant('i', 0)})
        if submenu:
            props['children-display'] = self.variant('s', 'submenu')
            self.children[item] = []
        if action:
            self.actions[item] = action
        self.items[item] = props
        self.children[parent].append(item)
        return item

    def properties(self, item, names):
        return {key: value for key, value in self.items[item].items() if not names or key in names}

    def layout(self, item, depth, names):
        children = [
            self.variant('(ia{sv}av)', self.layout(child, depth - 1 if depth > 0 else depth, names))
            for child in self.children.get(item, ()) if depth != 0
        ]
        return item, self.properties(item, names), children

    def set_item_properties(self, updates):
        changed = []
        for item, name, kind, value in updates:
            updated = self.variant(kind, value)
            if self.items[item].get(name) != updated:
                self.items[item][name] = updated
                changed.append((item, {name: updated}))
        if changed and self.bus:
            self.bus.emit_signal(None, MENU_PATH, MENU, 'ItemsPropertiesUpdated',
                                 self.variant('(a(ia{sv})a(ias))', (changed, [])))

    def refresh_preferences(self):
        cfg = config_store.load_studio_settings()
        self.set_item_properties([
            (self.sound, 'toggle-state', 'i', int(cfg['sound_enabled'])),
            *((item, 'toggle-state', 'i', int(key == cfg['sound_layer2']))
              for key, item in self.layer_choices.items()),
            *((item, 'toggle-state', 'i', int(key == cfg['pacing']))
              for key, item in self.pacing_choices.items()),
        ])

    def refresh(self):
        self.refresh_preferences()
        minutes = _idle_paused_minutes()
        idle_label = f'Resume Auto-Idle ({minutes} min left)' if minutes else 'Pause Auto-Idle (1 hour)'
        self.set_item_properties([(self.idle, 'label', 's', idle_label)])
        self.probe_status('wallpaper')
        self.probe_status('ambient')

    def probe_status(self, target, *, toggle=False):
        if target in self.pending_status:
            self.pending_status[target] |= toggle
            return
        self.pending_status[target] = toggle

        def probe():
            active = config_store.stage_ipc_detailed(
                'status', socket_path=config_store.ipc_socket_path(f'lull-{target}.sock'),
                timeout=IPC_TIMEOUT, connect_timeout=IPC_TIMEOUT,
            ).status != 'not_running'
            if target == 'wallpaper' and not active:
                with suppress(OSError, ValueError, OverflowError):
                    pid = int(studio._wallpaper_pidfile().read_text().strip())
                    if pid > 0:
                        os.kill(pid, 0)
                        active = True
            self.glib.idle_add(self.update_status, target, active)

        self.worker.submit(probe)

    def update_status(self, target, active):
        toggle = self.pending_status.pop(target)
        prefix, item = {
            'ambient': ('Background Ambient Audio', self.ambient),
            'wallpaper': ('Live Desktop Wallpaper', self.wallpaper),
        }[target]
        self.set_item_properties([(item, 'label', 's', f'{prefix}: {"On" if active else "Off"}')])
        if toggle:
            if target == 'ambient':
                self.launch('lull', '--ambient', *(['--stop'] if active else []))
            else:
                self.launch('lull', 'wallpaper', 'restore' if active else 'apply')

    def launch(self, *cmd):
        _spawn_detached([_cmd_path(cmd[0]), *cmd[1:]])

    def open_studio(self):
        self.launch('lull', '--studio')

    def toggle_ambient_fresh(self):
        self.probe_status('ambient', toggle=True)

    def toggle_wallpaper(self):
        self.probe_status('wallpaper', toggle=True)

    def toggle_idle(self):
        if _idle_paused_minutes():
            self.launch('lull-idle', '--resume')
        else:
            self.launch('lull-idle', '--pause', '60')

    def toggle_sound(self):
        checked = not config_store.load_studio_settings()['sound_enabled']
        self.set_preference('sound_enabled', checked, f'sound {"on" if checked else "off"}', True)

    def set_preference(self, key, value, command, ambient=False):
        try:
            config_store.save_studio_settings({key: value})
        except OSError as exc:
            print(f'lull-tray: {exc}', file=sys.stderr)

        def send():
            config_store.send_ipc(command, 'lull-stage.sock', timeout=IPC_TIMEOUT)
            if ambient:
                config_store.send_ipc(command, 'lull-ambient.sock', timeout=IPC_TIMEOUT)

        self.control_worker.submit(send)
        self.refresh_preferences()

    def event(self, item, name, _data, _timestamp):
        if item not in self.items:
            return False
        if name == 'clicked' and item in self.actions:
            self.actions[item]()
        return True

    def method_call(self, _bus, _sender, _path, interface, method, params, invocation):
        args = params.unpack()
        reply = None
        try:
            if interface == SNI:
                self.sni_actions[method]()
            elif method == 'GetLayout':
                reply = self.variant('(u(ia{sv}av))', (1, self.layout(*args)))
            elif method == 'GetGroupProperties':
                ids, names = args
                reply = self.variant('(a(ia{sv}))', ([
                    (item, self.properties(item, names)) for item in (ids or self.items) if item in self.items
                ],))
            elif method == 'GetProperty':
                item, name = args
                defaults = {'enabled': ('b', True), 'visible': ('b', True), 'type': ('s', 'standard')}
                value = self.items[item].get(name)
                if value is None:
                    value = self.variant(*defaults[name])
                reply = self.variant('(v)', (value,))
            elif method == 'Event':
                if not self.event(*args):
                    raise KeyError(args[0])
            elif method == 'EventGroup':
                reply = self.variant('(ai)', ([event[0] for event in args[0] if not self.event(*event)],))
            elif method == 'AboutToShow':
                if args[0] not in self.items:
                    raise KeyError(args[0])
                self.refresh()
                reply = self.variant('(b)', (False,))
            elif method == 'AboutToShowGroup':
                errors = [item for item in args[0] if item not in self.items]
                if len(errors) < len(args[0]):
                    self.refresh()
                reply = self.variant('(aiai)', ([], errors))
        except KeyError as exc:
            invocation.return_dbus_error(f'{MENU}.Error.InvalidArgument', str(exc))
            return
        invocation.return_value(reply)

    def get_property(self, _bus, _sender, _path, interface, name):
        return (self.sni_properties if interface == SNI else self.menu_properties)[name]

    def watcher_appeared(self, bus, _name, owner):
        def registered(connection, result):
            try:
                connection.call_finish(result)
            except self.glib.Error as exc:
                print(f'lull-tray: watcher registration failed: {exc.message}', file=sys.stderr)

        bus.call(owner, '/StatusNotifierWatcher', WATCHER, 'RegisterStatusNotifierItem',
                 self.variant('(s)', (SNI_PATH,)), None, self.gio.DBusCallFlags.NONE,
                 1500, None, registered)

    def run(self):
        bus = self.gio.bus_get_sync(self.gio.BusType.SESSION, None)
        self.bus = bus
        exports = []
        watch = None
        try:
            for name, path in ((SNI, SNI_PATH), (MENU, MENU_PATH)):
                exports.append(bus.register_object(path, self.interfaces.lookup_interface(name),
                                                   self.method_call, self.get_property, None))
            watch = self.gio.bus_watch_name(
                self.gio.BusType.SESSION, WATCHER, self.gio.BusNameWatcherFlags.NONE,
                self.watcher_appeared, None)
            with ThreadPoolExecutor(max_workers=2) as self.worker, ThreadPoolExecutor(max_workers=1) as self.control_worker:
                self.refresh()
                self.loop.run()
        finally:
            if watch is not None:
                self.gio.bus_unwatch_name(watch)
            for export in exports:
                bus.unregister_object(export)
            self.bus = None


def main(argv=None) -> int:
    from .version import VERSION

    parser = argparse.ArgumentParser(prog='lull-tray', description='Lull — Living Canvas system tray')
    parser.add_argument('-V', '--version', action='version', version=f'%(prog)s {VERSION}')
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--install-autostart', action='store_true',
                       help='Install XDG autostart desktop entry for the tray icon')
    group.add_argument('--remove-autostart', action='store_true',
                       help='Remove the managed XDG autostart desktop entry')
    group.add_argument('--check', action='store_true', help='Verify the icon and menu without a display')
    args = parser.parse_args(argv)
    if args.install_autostart:
        print(f'lull-tray: installed autostart entry at {install_autostart()}')
        return 0
    if args.remove_autostart:
        print('lull-tray: removed autostart entry' if remove_autostart() else 'lull-tray: no managed autostart entry found')
        return 0

    try:
        from gi.repository import Gio, GLib
        loop = GLib.MainLoop()
        width, height, pixels = render_tray_image()
        tray = Tray(Gio, GLib, loop, (width, height, pixels))
    except ImportError as exc:
        print(f'lull-tray: PyGObject and PyCairo are required ({exc})', file=sys.stderr)
        return 2
    if args.check:
        center = (height // 2 * width + width // 2) * 4
        layout = tray.variant('(ia{sv}av)', tray.layout(0, -1, []))
        if ((width, height) != (64, 64) or len(pixels) != width * height * 4
                or pixels[:4] != bytes(4) or pixels[center:center + 4] != bytes((255, 255, 244, 216))
                or not layout.unpack()[2] or len(tray.interfaces.interfaces) != 2):
            print('lull-tray: icon or menu validation failed', file=sys.stderr)
            return 1
        print(f'lull-tray: OK (backend=gio-sni, icon={width}x{height}, menu_items={len(tray.children[0])})')
        return 0

    lock = _acquire_instance_lock()
    if lock is None:
        print('lull-tray: already running')
        return 0
    with lock:
        def quit_loop():
            loop.quit()
            return GLib.SOURCE_CONTINUE

        signals = [GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, sig, quit_loop)
                   for sig in (signal.SIGINT, signal.SIGTERM)]
        try:
            tray.run()
        except GLib.Error as exc:
            print(f'lull-tray: {exc.message}', file=sys.stderr)
            return 1
        finally:
            for source in signals:
                GLib.source_remove(source)
    return 0


def cli(argv=None) -> int:
    return main(argv)


if __name__ == '__main__':
    raise SystemExit(cli())
