"""Start Lull after the configured graphical-session idle delay."""
import argparse
from contextlib import contextmanager, ExitStack
import ctypes
import glob
import math
import os
from pathlib import Path
import select
import shlex
import shutil
import signal
import struct
import subprocess
import sys
import time

from .. import settings as _settings
from ..paths import COMMANDS
from ..render_recovery import mesa_software_environment, retryable_renderer_exit
from . import session
from .runtime import Runtime
from .wayland import Wayland

ENTRYPOINT = COMMANDS / 'lull-idle'

_config_stamp = None


def refresh_settings():
    """Pick up GUI changes while the login watcher is already running."""
    global _config_stamp, IDLE_MIN, IDLE_ENABLED, CHARGING_ONLY
    global DISPLAY_MODE, BLOCK_ON_AUDIO, BLOCK_ON_GAMEPAD, MULTI_MONITOR
    try:
        stamp = _settings.FILE.stat().st_mtime_ns
    except FileNotFoundError:
        stamp = 0
    if stamp == _config_stamp:
        return
    data = _settings.load()
    IDLE_MIN = float(os.environ.get('LULL_IDLE_MIN', data['idle_minutes']))
    IDLE_ENABLED = os.environ.get('LULL_IDLE_ENABLED', str(int(data['idle_enabled']))) != '0'
    CHARGING_ONLY = os.environ.get('LULL_IDLE_CHARGING_ONLY', str(int(data['charging_only']))) != '0'
    DISPLAY_MODE = os.environ.get('LULL_DISPLAY_MODE', data['display_mode'])
    BLOCK_ON_AUDIO = os.environ.get('LULL_IDLE_BLOCK_AUDIO', str(int(data['block_on_audio']))) != '0'
    BLOCK_ON_GAMEPAD = os.environ.get('LULL_IDLE_BLOCK_GAMEPAD', str(int(data['block_on_gamepad']))) != '0'
    MULTI_MONITOR = os.environ.get('LULL_IDLE_MULTI_MONITOR', str(int(data['multi_monitor']))) != '0'
    if not math.isfinite(IDLE_MIN) or not 0 < IDLE_MIN * 60000 <= 0xffffffff:
        raise ValueError('LULL_IDLE_MIN must specify a positive Wayland-compatible timeout')
    _config_stamp = stamp


POLL = 2.0
TEST_DWELL_SECONDS = 2.0
SAVER_READY_TIMEOUT = 20.0
SAVER_STARTUP_SECONDS = 0.5
CACHE = os.path.join(os.environ.get("XDG_CACHE_HOME") or os.path.expanduser("~/.cache"), "lull")
LOGF = os.path.join(CACHE, "idle.log")
LULL = os.environ.get("LULL_BIN", str(COMMANDS / "lull"))
EV = struct.Struct("llHHi") if struct.calcsize("l") == 8 else struct.Struct("iiHHi")


def log(msg):
    line = "%s %s" % (time.strftime("%F %T"), msg)
    try:
        os.makedirs(CACHE, exist_ok=True)
        if os.path.exists(LOGF) and os.path.getsize(LOGF) > 200000:
            os.replace(LOGF, LOGF + ".1")
        with open(LOGF, "a") as f:
            f.write(line + "\n")
    except OSError:
        pass
    if sys.stderr.isatty():
        print(line, file=sys.stderr)


# ------------------------------------------------------------------ conditions
def lid_open():
    for p in glob.glob("/proc/acpi/button/lid/*/state"):
        try:
            if "closed" in Path(p).read_text():
                return False
        except OSError:
            pass
    return True                                   # no lid switch found: assume open


def on_ac():
    adapters = False
    batteries = []
    for path in map(Path, glob.glob("/sys/class/power_supply/*")):
        try:
            if (path / 'scope').is_file() and (path / 'scope').read_text().strip() == 'Device':
                continue
            kind = (path / 'type').read_text().strip()
            if kind == 'Battery':
                batteries.append((path / 'status').read_text().strip())
            elif (path / 'online').exists():
                adapters = True
                if (path / 'online').read_text().strip() == '1':
                    return True
        except OSError:
            continue
    if adapters:
        return False
    # Some laptops expose only battery status. An unknown state cannot
    # establish AC power. A desktop without a battery needs no adapter.
    return not batteries or all(state in ('Charging', 'Full') for state in batteries)


class Evdev:
    name = "evdev (/dev/input)"

    def __init__(self):
        self.fds = {}
        self.last = time.monotonic()
        self.scan_at = 0.0
        self.seen = False
        self.rescan()

    def _devices(self):
        try:
            txt = Path("/proc/bus/input/devices").read_text()
        except OSError:
            return []
        out = []
        for blk in txt.split("\n\n"):
            hs = ""
            for ln in blk.splitlines():
                if ln.startswith("H: Handlers="):
                    hs = ln
            if ("kbd" in hs or "mouse" in hs) and "Lid" not in blk and "Power Button" not in blk:
                for tok in hs.split():
                    if tok.startswith("event"):
                        out.append("/dev/input/" + tok)
        return out

    def rescan(self):
        now = time.monotonic()
        if now < self.scan_at:
            return
        self.scan_at = now + 60
        want = set(self._devices())
        have = set(self.fds.values())
        for p in want - have:
            try:
                fd = os.open(p, os.O_RDONLY | os.O_NONBLOCK)
                self.fds[fd] = p
            except OSError:
                pass
        for fd, p in list(self.fds.items()):
            if p not in want:
                os.close(fd)
                del self.fds[fd]
        if not want or set(self.fds.values()) != want:
            self.close()
            raise OSError("complete readable input-device set unavailable")

    def pump(self, timeout):
        """Wait up to timeout s, record activity. Returns True if there was activity."""
        self.rescan()
        if not self.fds:
            raise OSError("input devices disconnected")
        active = False
        try:
            r, _, _ = select.select(list(self.fds), [], [], timeout)
        except ValueError as exc:
            raise OSError("input devices unavailable") from exc
        for fd in r:
            try:
                data = os.read(fd, EV.size * 64)
            except BlockingIOError:
                continue
            except OSError:
                self.close()
                raise
            if not data:
                self.close()
                raise OSError('input device disconnected')
            for off in range(0, len(data) - EV.size + 1, EV.size):
                typ = EV.unpack_from(data, off)[2]
                if typ in (1, 2, 3):                       # key / rel / abs
                    active = True
        if active:
            self.seen = True
            self.last = time.monotonic()
        return active

    def idle(self):
        return time.monotonic() - self.last if self.seen and self.fds else 0

    @property
    def evidence(self):
        return 'input observed' if self.seen else 'devices opened; awaiting first activity'

    def close(self):
        for fd in self.fds:
            os.close(fd)
        self.fds.clear()


def launch_cmd():
    custom = os.environ.get("LULL_SAVER_CMD")
    if custom:
        return shlex.split(custom)
    return [LULL, '--saver']


class Counter:
    """Track samples between iterations, including input between two sleeps."""
    def __init__(self, name, read):
        self.name = name
        self.read = read
        self.seconds = read()
        self.changed = self.reset = False
        self.last_change = time.monotonic()

    def pump(self, timeout):
        time.sleep(timeout)
        sample = self.read()
        active = sample < self.seconds
        if sample != self.seconds:
            self.changed = True
            self.last_change = time.monotonic()
        elif time.monotonic() - self.last_change >= 10:
            raise OSError('idle counter stopped changing; rechecking backend')
        self.reset |= active
        self.seconds = sample
        return active

    def idle(self):
        return self.seconds if self.changed else 0

    @property
    def evidence(self):
        if self.reset:
            return 'counter movement and activity reset observed'
        return 'counter advancing' if self.changed else 'connected; awaiting counter movement'

    def close(self):
        pass


def x11_time():
    raw = session.output('xprintidle')
    if not raw or not raw.isdecimal():
        raise OSError('install xprintidle or check X11 display access')
    return int(raw) / 1000


class X11Xss:
    """Zero-dependency X11 MIT-SCREEN-SAVER idle counter via libXss.so.1 (works on stock Debian/Ubuntu/Fedora/Arch)."""
    name = 'X11 XScreenSaver'

    def __init__(self):
        if not os.getenv('DISPLAY'):
            raise OSError('DISPLAY is not set')
        import ctypes

        class _XScreenSaverInfo(ctypes.Structure):
            _fields_ = [
                ('window', ctypes.c_ulong),
                ('state', ctypes.c_int),
                ('kind', ctypes.c_int),
                ('til_or_since', ctypes.c_ulong),
                ('idle', ctypes.c_ulong),
                ('event_mask', ctypes.c_ulong),
            ]

        self._ctypes = ctypes
        self._x11 = ctypes.CDLL('libX11.so.6')
        self._xss = ctypes.CDLL('libXss.so.1')
        self._x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
        self._x11.XOpenDisplay.restype = ctypes.c_void_p
        self._x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
        self._x11.XDefaultRootWindow.restype = ctypes.c_ulong
        self._x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
        self._x11.XFree.argtypes = [ctypes.c_void_p]
        self._xss.XScreenSaverAllocInfo.restype = ctypes.POINTER(_XScreenSaverInfo)
        self._xss.XScreenSaverQueryInfo.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.POINTER(_XScreenSaverInfo)]
        self._xss.XScreenSaverQueryInfo.restype = ctypes.c_int

        self._dpy = self._x11.XOpenDisplay(None)
        if not self._dpy:
            raise OSError('cannot open X11 display')
        self._root = self._x11.XDefaultRootWindow(self._dpy)
        self._info = self._xss.XScreenSaverAllocInfo()
        if not self._info:
            self.close()
            raise OSError('XScreenSaverAllocInfo failed')
        if not self._xss.XScreenSaverQueryInfo(self._dpy, self._root, self._info):
            self.close()
            raise OSError('XScreenSaver extension unavailable on X11 server')

    def read(self):
        if not self._dpy or not self._info:
            raise OSError('X11 XScreenSaver closed')
        if not self._xss.XScreenSaverQueryInfo(self._dpy, self._root, self._info):
            raise OSError('XScreenSaverQueryInfo failed')
        return self._info.contents.idle / 1000.0

    def close(self):
        if getattr(self, '_info', None):
            self._x11.XFree(self._info)
            self._info = None
        if getattr(self, '_dpy', None):
            self._x11.XCloseDisplay(self._dpy)
            self._dpy = None


def mutter_time():
    val = session.bus('user', 'org.gnome.Mutter.IdleMonitor', '/org/gnome/Mutter/IdleMonitor/Core',
                      'org.gnome.Mutter.IdleMonitor', 'GetIdletime')
    if type(val) is not int or val < 0:
        raise OSError('Mutter idle counter unavailable on session bus')
    return val / 1000


def pick_backend(threshold, sid, notes, *, allow_hint=True):
    kind = session.session_type()
    candidates = []
    if os.getenv('LULL_IDLE_FILE'):
        candidates.append(('test file', lambda: Counter('test file', lambda: float(Path(os.environ['LULL_IDLE_FILE']).read_text()))))
    if kind == 'wayland':
        candidates.append((Wayland.name, lambda: Wayland(threshold)))
    if kind in ('wayland', 'x11') and ('GNOME' in os.getenv('XDG_CURRENT_DESKTOP', '').upper()
                                       or not os.getenv('XDG_CURRENT_DESKTOP')):
        candidates.append(('Mutter', lambda: Counter('GNOME Mutter', mutter_time)))
    if kind == 'x11':
        candidates.append(('X11', lambda: Counter('X11 xprintidle', x11_time)))
        def _connect_xss():
            xss = X11Xss()
            c = Counter('X11 XScreenSaver', xss.read)
            c.close = xss.close
            return c
        candidates.append(('X11 XScreenSaver', _connect_xss))
        if allow_hint:
            candidates.append((Evdev.name, Evdev))
    if allow_hint and sid and kind in ('wayland', 'x11'):
        candidates.append((session.Hint.name, lambda: session.Hint(sid)))
    for name, connect in candidates:
        try:
            backend = connect()
            if isinstance(backend, Counter) and name != 'test file':
                backend.pump(.15)
                if not backend.changed:
                    raise OSError('counter connected but no movement observed; will retry')
        except (OSError, ValueError) as exc:
            notes.append(f'{name}: {exc}')
            continue
        notes.append(f'{backend.name}: {backend.evidence}')
        return backend
    notes.append('No usable idle source. Check compositor support and graphical login environment.')
    return None


def terminal():
    cmd = launch_cmd()
    if not cmd or not shutil.which(cmd[0]):
        name = os.path.basename(cmd[0]) if cmd else '(empty)'
        raise OSError(f'launcher {name} missing; ensure lull is installed or set LULL_SAVER_CMD')
    return cmd


def terminal_status():
    try:
        return os.path.basename(terminal()[0]) + ' (found)', True
    except (ValueError, OSError) as exc:
        return str(exc), False


class _MultiSaver:
    """Group wrapper when launching fullscreen savers across multiple monitors."""

    def __init__(self, procs):
        self.procs = list(procs)
        self.pid = self.procs[0].pid
        self.returncode = None

    def poll(self):
        for p in self.procs:
            rc = p.poll()
            if rc is not None:
                self.returncode = rc
                return rc
        return None

    def wait(self):
        code = 0
        for p in self.procs:
            rc = p.wait()
            if rc and not code:
                code = rc
        self.returncode = code
        return code


def start_saver(ready_file=None, *, watched=False, software=False):
    cmd = terminal()
    env = dict(os.environ, LULL_IDLE_LAUNCH='1')
    if watched:
        env['LULL_WATCHED_SAVER'] = '1'
    if software:
        env = mesa_software_environment(env)
    if ready_file is not None:
        env['LULL_SAVER_READY_FILE'] = str(ready_file)
    log('launching ' + os.path.basename(cmd[0]))
    os.makedirs(CACHE, exist_ok=True)
    # Also cover hard watcher death outside a systemd cgroup. This CLI is
    # single-threaded. Resolve libc before fork and arm the child before exec.
    parent = os.getpid()
    prctl = ctypes.CDLL(None).prctl

    def tie_to_watcher():
        if prctl(1, signal.SIGTERM, 0, 0, 0) != 0 or os.getppid() != parent:  # PR_SET_PDEATHSIG
            os._exit(1)

    monitors = session.connected_monitors() if (MULTI_MONITOR and os.path.basename(cmd[0]) == 'kitty') else []
    with open(os.path.join(CACHE, 'saver.err'), 'a') as err:
        if len(monitors) > 1:
            procs = []
            for idx, (mw, mh, mx, my) in enumerate(monitors):
                mcmd = list(cmd)
                if idx > 0:
                    mcmd = [mcmd[0], '--position', f'{mx}x{my}', *mcmd[1:]]
                procs.append(subprocess.Popen(
                    mcmd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=err,
                    env=env, start_new_session=True,
                    preexec_fn=tie_to_watcher,
                ))
            return _MultiSaver(procs)
        return subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=err,
                                env=env, start_new_session=True,
                                preexec_fn=tie_to_watcher)


def stop_saver(proc):
    targets = proc.procs if isinstance(proc, _MultiSaver) else [proc]
    # The leader can exit before another child in its private group.
    for sig in (signal.SIGTERM, signal.SIGKILL):
        alive = False
        for p in targets:
            try:
                os.killpg(p.pid, sig)
                alive = True
            except ProcessLookupError:
                pass
        if not alive:
            break
        deadline = time.monotonic() + (2.5 if sig == signal.SIGTERM else 1.0)
        while time.monotonic() < deadline:
            still = False
            for p in targets:
                p.poll()
                try:
                    os.killpg(p.pid, 0)
                    still = True
                except ProcessLookupError:
                    pass
            if not still:
                break
            time.sleep(.05)
        else:
            continue
        break
    proc.wait()


@contextmanager
def owned_saver(rt, *, watched=False, software=False):
    with rt.claim('window') as lock:
        if lock is None:
            raise OSError('another lull-idle saver is running in this session')
        ready_file = rt.saver_ready_file
        ready_file.unlink(missing_ok=True)
        try:
            proc = start_saver(ready_file, watched=watched, software=software)
            try:
                yield proc
            finally:
                stop_saver(proc)
        finally:
            ready_file.unlink(missing_ok=True)


def saver_reported_ready(ready_file):
    try:
        pid_line, ready_line = ready_file.read_bytes().splitlines()
    except (FileNotFoundError, ValueError):
        # The stage can still be writing the marker.
        return False
    prefix, _, pid = pid_line.partition(b'=')
    return prefix == b'pid' and pid.isdigit() and bool(pid.lstrip(b'0')) and ready_line == b'ready=1'


JS_EV = struct.Struct("IhBB")
JS_EVENT_INIT = 0x80


class GamepadActivity:
    """Non-blocking active joystick event detector (idle plugged-in dongles never block forever)."""

    def __init__(self):
        self.fds = {}
        self.last_active = 0.0
        self.scan_at = 0.0

    def _rescan(self, now):
        if now < self.scan_at:
            return
        self.scan_at = now + 10.0
        want = set(glob.glob('/dev/input/js*'))
        for path in list(self.fds):
            if path not in want:
                try:
                    os.close(self.fds.pop(path))
                except OSError:
                    pass
        for path in want:
            if path not in self.fds:
                try:
                    self.fds[path] = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
                except OSError:
                    pass

    def active_recently(self, window_sec=45.0):
        now = time.monotonic()
        self._rescan(now)
        for path, fd in list(self.fds.items()):
            try:
                while True:
                    raw = os.read(fd, JS_EV.size * 32)
                    if not raw:
                        break
                    for off in range(0, len(raw) - JS_EV.size + 1, JS_EV.size):
                        _, value, ev_type, _ = JS_EV.unpack_from(raw, off)
                        if ev_type & JS_EVENT_INIT:
                            continue
                        # Ignore tiny analog stick drift deadzone (< 6000 / 32767)
                        if (ev_type == 1 and value != 0) or (ev_type == 2 and abs(value) >= 6000):
                            self.last_active = now
            except BlockingIOError:
                pass
            except OSError:
                try:
                    os.close(self.fds.pop(path))
                except OSError:
                    pass
        return self.last_active > 0.0 and (now - self.last_active) < window_sec


_gamepad = GamepadActivity()


def gamepad_connected():
    return _gamepad.active_recently()


def conditions(sid, rt=None, *, ignore_pause=False, saver_running=False):
    reasons = session.blockers(session.properties(sid) if sid else {})
    if rt is not None and not ignore_pause:
        rem = rt.paused_remaining()
        if math.isinf(rem):
            reasons.append('paused (until resumed)')
        elif rem > 0:
            mins = max(1, math.ceil(rem / 60))
            reasons.append(f'paused ({mins}m remaining)')
    if not os.getenv('LULL_IDLE_NO_LID') and not lid_open():
        reasons.append('lid closed')
    if CHARGING_ONLY and not os.getenv('LULL_IDLE_NO_AC') and not on_ac():
        reasons.append('charger unplugged')
    if not os.getenv('LULL_IDLE_NO_FULLSCREEN') and session.fullscreen_window_active():
        reasons.append('fullscreen application active')
    # Only block *launching* on active audio playback; never kill an already-running
    # screensaver over a brief notification chime (which would otherwise stop and
    # immediately relaunch a new random scene a couple seconds later).
    if not saver_running and BLOCK_ON_AUDIO and not os.getenv('LULL_IDLE_NO_AUDIO') and session.active_audio_stream():
        reasons.append('active audio playback')
    if BLOCK_ON_GAMEPAD and not os.getenv('LULL_IDLE_NO_GAMEPAD') and gamepad_connected():
        reasons.append('active gamepad input')
    return reasons


def runtime():
    kind = session.session_type()
    display = os.getenv('WAYLAND_DISPLAY' if kind == 'wayland' else 'DISPLAY', '')
    return Runtime('/'.join((kind, display)))


def startup_entry():
    return _settings.FILE.parent.parent / 'autostart/lull-idle.desktop'


def autostart(rt):
    if not IDLE_ENABLED or rt.holder('watcher') is not None:
        return 0
    if session.output('systemctl', '--user', 'is-active', 'graphical-session.target') == 'active':
        # The desktop entry is the sole login trigger. Keep the desktop's
        # environment, including unset display variables, scoped to this unit.
        keys = ('DISPLAY WAYLAND_DISPLAY XAUTHORITY DBUS_SESSION_BUS_ADDRESS XDG_SESSION_TYPE '
                'XDG_SESSION_ID XDG_CURRENT_DESKTOP XDG_SEAT XDG_VTNR XDG_CONFIG_HOME '
                'XDG_CACHE_HOME XDG_DATA_DIRS XDG_RUNTIME_DIR PATH LIBGL_ALWAYS_SOFTWARE '
                'QT_QPA_PLATFORM QT_PLUGIN_PATH LD_LIBRARY_PATH PULSE_SERVER PIPEWIRE_REMOTE '
                'VK_ICD_FILENAMES __GLX_VENDOR_LIBRARY_NAME LANG LC_ALL').split()
        keys.extend(k for k in os.environ if k.startswith('LULL_'))
        args = ['systemd-run', '--user', '--quiet', '--collect', '--unit=' + rt.unit,
                '-p', 'PartOf=graphical-session.target', '-p', 'Restart=on-failure',
                '-p', 'RestartSec=5s', '-p', 'StartLimitIntervalSec=120s', '-p', 'StartLimitBurst=3']
        present = [k for k in keys if os.getenv(k)]
        absent = [k for k in keys if k not in present]
        args.extend('--setenv=' + k + '=' + os.environ[k] for k in present)
        if absent:
            args.extend(['-p', 'UnsetEnvironment=' + ' '.join(absent)])
        args.append(str(ENTRYPOINT))
        try:
            if subprocess.run(args, timeout=10).returncode == 0:
                return 0
        except (OSError, subprocess.SubprocessError):
            pass
        if session.output('systemctl', '--user', 'is-active', rt.unit) in ('active', 'activating'):
            return 0
        log('user service unavailable; using desktop-owned watcher')
    # Desktop sessions without a graphical systemd target run us directly.
    for attempt in range(3):
        try:
            return watch(rt)
        except Exception as exc:
            log(f'watcher failed ({type(exc).__name__}); attempt {attempt + 1}/3')
            if attempt == 2:
                raise
            time.sleep(5)


class Watcher:
    def __init__(self, rt):
        self.rt = rt
        self.window = ExitStack()
        self.backend = self.proc = self.sid = None
        self.launch_at = self.ready_at = self.stable_at = None
        self.native_saver = False
        self.software_saver = self.retry_software = self.prefer_software = False
        self.threshold = None
        self.token = self.finished = None
        self.result = ''
        self.notes = []
        self.reason = 'starting'
        self.latched = False
        self.retry_at = self.policy_at = self.session_at = 0
        self.blocked = []
        self.previous = {}

    def stop(self, reason):
        if self.proc is not None:
            self.window.close()
            self.proc = None
            self.launch_at = self.ready_at = self.stable_at = None
            log('saver stopped: ' + reason)

    def reset(self):
        self.stop('reconfiguring')
        if self.backend:
            self.backend.close()
            self.backend = None
        self.threshold = None
        self.retry_at = 0
        self.latched = self.retry_software = False

    def end_test(self, result):
        if self.token and self.token != self.finished:
            self.result = result
            self.finished = self.token

    def publish(self):
        term, available = terminal_status()
        state = dict(terminal=term, terminal_available=available, charging_only=CHARGING_ONLY,
                     session=self.sid,
                     backend=self.backend.name if self.backend else 'none',
                     evidence=self.backend.evidence if self.backend else 'unavailable',
                     notes=self.notes, reason=self.reason, threshold=self.threshold,
                     renderer='Mesa software' if self.software_saver and self.proc is not None else 'default',
                     enabled=IDLE_ENABLED, minutes=IDLE_MIN, test=self.token, result=self.result)
        if state != self.previous:
            self.rt.publish(state)
            log(f"{state['backend']}: {state['evidence']}; {self.reason}")
            self.previous = state

    def session_ended(self, now):
        if now >= self.session_at:
            self.session_at = now + 15
            if self.sid:
                props = session.properties(self.sid)
                sessions = None if props else session.output(
                    'loginctl', 'show-user', str(os.getuid()), '-p', 'Sessions', '--value')
                if props.get('State') == 'closing' or (sessions is not None and self.sid not in sessions.split()):
                    self.reason = 'graphical session ended'
                    return True
            else:
                self.sid = session.resolve_session()
        return False

    def select_backend(self, threshold, now):
        # If login services were still coming up, promote a higher-priority
        # detector without discarding the hint history on an unsuccessful probe.
        if isinstance(self.backend, (session.Hint, Evdev)) and not self.proc and now >= self.retry_at:
            notes = []
            preferred = pick_backend(threshold, self.sid, notes, allow_hint=False)
            if preferred:
                self.backend.close()
                self.backend, self.notes = preferred, notes
                self.latched = False
            self.retry_at = now + 30
        if self.backend is None and now >= self.retry_at:
            self.notes = []
            self.backend = pick_backend(threshold, self.sid, self.notes)
            log("backend selection: " + " | ".join(self.notes))
            self.retry_at = now + 15

    def step(self):
        refresh_settings()
        if not IDLE_ENABLED:
            self.reason = 'disabled in settings'
            return False
        token = self.rt.holder('test') or None
        testing = bool(token and token != self.finished)
        threshold = 10 if testing else IDLE_MIN * 60
        if self.threshold != threshold or token != self.token:
            self.reset()
            self.threshold = threshold
            if token != self.token:
                self.result = 'Waiting for 10 seconds of idle' if token else ''
            self.token = token
            self.armed = time.monotonic()
        now = time.monotonic()
        if self.session_ended(now):
            return False
        self.select_backend(threshold, now)
        if self.backend is None:
            self.reason = 'waiting for idle backend'
            self.end_test('FAIL: ' + (self.notes[-1] if self.notes else self.reason))
            time.sleep(1)
            return True
        try:
            self.update_saver(threshold, testing)
        except (OSError, ValueError) as exc:
            self.reason = f'backend disconnected: {exc}'
            self.end_test('FAIL: ' + self.reason)
            self.reset()
            self.threshold = threshold
            self.retry_at = time.monotonic() + 3
        return True

    def update_saver(self, threshold, testing):
        active = self.backend.pump(.25 if self.proc else POLL)
        idle = self.backend.idle() >= threshold
        now = time.monotonic()
        if active or not idle:
            self.latched = self.retry_software = False
        if self.proc and self.update_running_saver(now, active, idle, testing):
            return
        if not idle and not self.proc:
            self.reason = 'waiting for idle'
            return
        if self.latched and not self.proc:
            return
        if not self.proc or now >= self.policy_at:
            self.blocked = conditions(
                self.sid, self.rt, ignore_pause=testing, saver_running=self.proc is not None,
            )
            self.policy_at = now + 2
        if self.blocked:
            self.reason = 'blocked: ' + ', '.join(self.blocked)
            if self.proc:
                self.stop(self.reason)
                self.latched = False
                self.end_test('FAIL: ' + self.reason)
            if testing and self.finished != self.token:
                self.result = self.reason
            return
        if not self.proc and (not testing or time.monotonic() - self.armed >= threshold):
            # Recheck input that arrived during the policy queries.
            if self.backend.pump(0) or self.backend.idle() < threshold:
                self.retry_software = False
                return
            self.latched = True
            self.native_saver = not os.getenv('LULL_SAVER_CMD')
            self.software_saver = self.native_saver and (self.retry_software or self.prefer_software)
            self.retry_software = False
            try:
                self.proc = self.window.enter_context(
                    owned_saver(self.rt, watched=True, software=self.software_saver))
            except (OSError, ValueError) as exc:
                self.reason = 'launch failed: ' + str(exc)
                self.end_test('FAIL: ' + self.reason)
            else:
                self.launch_at = time.monotonic()
                self.reason = 'waiting for saver readiness'
                if testing:
                    self.result = 'Saver launched; waiting for readiness'

    def update_running_saver(self, now, active, idle, testing):
        proc = self.proc
        code = proc.poll()
        elapsed = now - self.launch_at
        if active or not idle:
            activity = 'activity observed' if active else 'idle ended without an observed activity event'
            if self.ready_at is None and elapsed < SAVER_STARTUP_SECONDS:
                log('idle reset during saver startup (before readiness)')
        else:
            activity = None

        ready = self.ready_at is not None or (code is None and saver_reported_ready(self.rt.saver_ready_file))
        startup_timeout = (code is None and not ready and self.native_saver
                           and elapsed >= SAVER_READY_TIMEOUT)
        if (not activity and self.native_saver and not self.software_saver
                and 'LIBGL_ALWAYS_SOFTWARE' not in os.environ and not os.getenv('LULL_BIN')
                and (startup_timeout or retryable_renderer_exit(code))):
            detail = 'first frame timed out' if startup_timeout else f'renderer exited ({code})'
            self.stop(detail)
            self.retry_software = True
            self.latched = False
            self.reason = 'retrying with Mesa software rendering'
            log(f'{detail}; {self.reason}')
            # Continue through the normal policy and input checks before retrying.
            return False

        failure = None
        if code is not None and self.ready_at is None:
            failure = 'saver exited before becoming visible'
            if code:
                failure += f' (status {code})'
        elif testing and self.stable_at is None and (code is not None or activity):
            detail = f'saver exited with status {code}' if code is not None else activity
            failure = f'saver dismissed prematurely before stability dwell completed ({detail})'
        elif code is not None and not testing:
            self.stop('saver exited')
            self.reason = (f'launch failed: saver exited ({code}); see saver.err' if code else
                           'saver exited; waiting for fresh activity')
            return True
        elif code is not None and (not active or code != 0):
            failure = f'saver exited with status {code} before clean activity dismissal'
        elif activity:
            self.stop(activity)
            self.reason = activity
            if testing:
                targets = proc.procs if isinstance(proc, _MultiSaver) else [proc]
                if active and all(p.returncode in (0, -signal.SIGTERM, 128 + signal.SIGTERM) for p in targets):
                    self.end_test('PASS: automatic launch, idle dwell, and activity dismissal observed')
                else:
                    codes = ','.join(str(p.returncode) for p in targets)
                    detail = f'saver did not shut down cleanly (rc={codes})' if active else activity
                    self.end_test('FAIL: ' + detail)
            return True
        elif self.ready_at is None:
            if (ready
                    or (not self.native_saver and elapsed >= SAVER_STARTUP_SECONDS)):
                self.ready_at = now
                if self.software_saver:
                    self.prefer_software = True
                self.reason = 'saver running'
                if testing:
                    self.result = 'Saver visible; verifying stability with no input...'
            elif startup_timeout:
                failure = 'saver did not become visible'

        if failure:
            self.stop(failure)
            self.reason = 'launch failed: ' + failure + '; see saver.err'
            self.end_test('FAIL: ' + failure)
            return True
        if (testing and self.ready_at is not None and self.stable_at is None
                and now - self.ready_at >= TEST_DWELL_SECONDS):
            self.stable_at = now
            self.result = 'Saver visible and stable; move mouse or press a key to dismiss'
        return False


def watch(rt):
    with rt.claim('watcher') as lock:
        if lock is None:
            return 0
        lock.truncate(0)
        lock.write(str(os.getpid()))
        lock.flush()
        done = []
        for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
            signal.signal(sig, lambda *_: done.append(True))
        w = Watcher(rt)
        w.publish()
        log('watcher started')
        try:
            while not done and ENTRYPOINT.exists() and Path(__file__).exists() and w.step():
                w.publish()
        finally:
            w.reset()
            log('watcher stopped')
    return 0


def report(rt):
    sid = session.resolve_session()
    state = rt.state() if rt else {}
    running = rt is not None and rt.holder('watcher') is not None
    notes = []
    be = pick_backend(IDLE_MIN * 60, sid, notes)
    evidence = 'none'
    seconds = None
    if be:
        try:
            be.pump(.12)
            evidence = be.evidence
            if isinstance(be, Counter):
                seconds = be.seconds
        except (OSError, ValueError) as exc:
            evidence = 'disconnected during probe: ' + str(exc)
        finally:
            be.close()
    term, available = terminal_status()
    try:
        entry = startup_entry().read_text().splitlines()
    except OSError:
        entry = []
    known_execs = {
        f'Exec={ENTRYPOINT} --autostart',
        'Exec=/usr/bin/lull-idle --autostart',
        'Exec=/usr/local/bin/lull-idle --autostart',
        f'Exec={Path.home() / ".local/bin/lull-idle"} --autostart',
    }
    hidden = any(line.strip().lower() == 'hidden=true' for line in entry)
    installed = not hidden and any(line.strip() in known_execs for line in entry)
    print('Desktop / session:', os.getenv('XDG_CURRENT_DESKTOP', 'unknown'), '/', session.session_type())
    print('Session identified:', bool(state.get('session', sid)), ' | display set:', bool(os.getenv('WAYLAND_DISPLAY' if session.session_type() == 'wayland' else 'DISPLAY')))
    print('Watcher:', 'running' if running else 'stopped', '| enabled:', state.get('enabled', IDLE_ENABLED))
    print('Configured delay:', state.get('minutes', IDLE_MIN), f"min (factory default {_settings.DEFAULTS['idle_minutes']} min)")
    print('Login entry:', 'installed' if installed else 'missing, disabled or obsolete; enable Auto-Idle in Lull Studio or reinstall')
    service = session.output('systemctl', '--user', 'is-active', rt.unit) if rt else None
    print('Transient user service:', service or 'inactive/unavailable')
    print('Launcher:', state.get('terminal', term), '| lid open:', lid_open(), '| on charger:', on_ac(),
          '| charger-only:', state.get('charging_only', CHARGING_ONLY))
    reasons = conditions(sid, rt)
    if rt is not None:
        rem = rt.paused_remaining()
        if math.isinf(rem):
            print('Paused: until resumed')
        elif rem > 0:
            print(f'Paused: {max(1, math.ceil(rem / 60))}m remaining')
    print('Session / inhibitor checks:', ', '.join(reasons) or 'clear')
    advisory = session.kde_power_advisory(state.get('minutes', IDLE_MIN), state.get('charging_only', CHARGING_ONLY))
    if advisory:
        print('Desktop power timer advisory:', advisory)
    print('Backend selection (in session preference order):', ' | '.join(state.get('notes') or notes))
    print('Backend:', state.get('backend', be.name if be else 'none'), '|', state.get('evidence', evidence))
    print('Idle state:', state.get('reason', 'watcher has no live observations'))
    print('Saver renderer:', state.get('renderer', 'default'))
    if seconds is not None:
        print('Counter sample in this session:', round(seconds, 1), 'idle seconds')
    if state.get('threshold') is not None:
        print('Active notification delay:', state['threshold'], 'seconds')
    if not running and IDLE_ENABLED:
        print('Log out and back in, or run lull-idle --autostart from this graphical session.')
    if not sid:
        print('Check loginctl list-sessions and the graphical login environment.')
    if running:
        print('Use lull-idle --test to observe one idle/resume cycle.')
    limited = state.get('backend') == 'none' or 'unverified' in state.get('evidence', evidence)
    failed = state.get('reason', '').startswith('launch failed')
    if failed:
        print('Check the saver command and the saver.err log; use lull-idle --now.')
    policy_unknown = any(reason.startswith(('cannot check', 'cannot read')) for reason in reasons)
    available = state.get('terminal_available', available)
    return int(state.get('enabled', IDLE_ENABLED) and
               (not running or not be or not sid or not available or limited or failed or policy_unknown))


def ensure_autostart_entry():
    """Create ~/.config/autostart/lull-idle.desktop if absent (never overwrites existing files)."""
    target = startup_entry()
    if target.exists() or target.is_symlink():
        return False
    target.parent.mkdir(parents=True, exist_ok=True)
    exec_path = str(ENTRYPOINT)
    if any(ch in exec_path for ch in ' \t\n"\'\\'):
        quoted = '"' + exec_path.replace('\\', '\\\\').replace('"', '\\"') + '"'
    else:
        quoted = exec_path
    content = (
        '[Desktop Entry]\n'
        'Type=Application\n'
        'Name=Lull idle screensaver\n'
        'Comment=Start Lull (Living Canvas) using saved idle settings\n'
        f'Exec={quoted} --autostart\n'
        f'TryExec={exec_path}\n'
        'Terminal=false\n'
        'NoDisplay=true\n'
    )
    tmp = target.with_name(f'.{target.name}.tmp.{os.getpid()}')
    tmp.write_text(content, encoding='utf-8')
    os.chmod(tmp, 0o644)
    os.replace(tmp, target)
    return True


def main():
    refresh_settings()
    p = argparse.ArgumentParser(description=__doc__, epilog=f"Configured delay {IDLE_MIN:g} min; factory default {_settings.DEFAULTS['idle_minutes']} min. Environment overrides saved settings.")
    group = p.add_mutually_exclusive_group()
    for flag, desc in [('status', 'show watcher and session status'), ('diagnose', 'explain backend selection and blockers'),
                       ('test', 'test 10-second idle and activity dismissal on the login watcher'),
                       ('now', 'test a Lull screensaver launch immediately'), ('autostart', 'start the enabled login watcher'),
                       ('start', 'ensure autostart entry and start the idle watcher in the background'),
                       ('stop', 'stop any running idle watcher for this session'),
                       ('resume', 'clear any active caffeine pause'),
                       ('trace', 'follow timestamped watcher and backend transitions')]:
        group.add_argument('--' + flag, action='store_true', help=desc)
    group.add_argument('--pause', nargs='?', const='60', metavar='MINUTES|forever',
                       help='temporarily pause idle activation (default 60 minutes, or forever/indefinite)')
    args = p.parse_args()
    if args.trace:
        os.makedirs(CACHE, exist_ok=True)
        os.execlp('tail', 'tail', '-n', '30', '-F', LOGF)
    if args.pause is not None:
        raw_pause = str(args.pause).strip().lower()
        rt = runtime()
        if raw_pause in ('forever', 'indefinite'):
            rt.pause_indefinite()
            print('lull-idle: paused until resumed (use lull-idle --resume to cancel)')
            return 0
        try:
            pause_min = float(raw_pause)
        except ValueError as exc:
            raise ValueError('--pause must be minutes (0.1 to 1440) or "forever"/"indefinite"') from exc
        if not math.isfinite(pause_min) or pause_min < 0.1 or pause_min > 1440:
            raise ValueError('--pause minutes must be between 0.1 and 1440 (or "forever"/"indefinite")')
        rt.pause(pause_min)
        print(f'lull-idle: paused for {pause_min:g} minutes (use lull-idle --resume to cancel)')
        return 0
    if args.resume:
        rt = runtime()
        rt.resume()
        print('lull-idle: resumed')
        return 0
    if args.now:
        def interrupt(*_):
            raise KeyboardInterrupt
        for sig in (signal.SIGTERM, signal.SIGHUP):
            signal.signal(sig, interrupt)
        with owned_saver(runtime()) as proc:
            return proc.wait()
    if args.status or args.diagnose:
        try:
            rt = runtime()
        except OSError as exc:
            print('Runtime directory unavailable:', exc)
            rt = None
        return report(rt)
    if args.stop:
        rt = runtime()
        subprocess.run(['systemctl', '--user', 'stop', rt.unit],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)
        pid = rt.holder('watcher')
        if pid and pid != os.getpid():
            try:
                os.kill(pid, signal.SIGTERM)
            except OSError:
                pass
        return 0
    if args.start:
        if not IDLE_ENABLED:
            return 0
        try:
            ensure_autostart_entry()
        except OSError:
            pass
        rt = runtime()
        if rt.holder('watcher') is not None:
            return 0
        if session.output('systemctl', '--user', 'is-active', 'graphical-session.target') == 'active':
            return autostart(rt)
        subprocess.Popen([str(ENTRYPOINT)], stdin=subprocess.DEVNULL,
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                         start_new_session=True)
        return 0
    if args.autostart:
        if not IDLE_ENABLED:
            return 0
        try:
            ensure_autostart_entry()
        except OSError:
            pass
        log('desktop startup invoked')
        session.recover_login_display()
        kind = session.session_type()
        if kind not in ('x11', 'wayland') or not os.getenv('WAYLAND_DISPLAY' if kind == 'wayland' else 'DISPLAY'):
            raise OSError('desktop entry has no graphical display; check login environment and run lull-idle --autostart inside the desktop')
    rt = runtime()
    if args.test:
        return rt.test()
    return autostart(rt) if args.autostart else watch(rt)


def cli():
    try:
        return main()
    except KeyboardInterrupt:
        return 130
    except (ValueError, OSError) as exc:
        log(str(exc))
        print('lull-idle:', exc, file=sys.stderr)
        return 1
