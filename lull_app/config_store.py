"""Unified studio configuration store and Unix IPC client for Lull."""
from __future__ import annotations

from contextlib import contextmanager, suppress
from dataclasses import dataclass
import fcntl
import json
import math
import os
from pathlib import Path
import re
import socket
import tempfile
import tomllib
from typing import Literal

VALID_PLAYLISTS = ('all', 'favorites', 'day_arc', 'deep_work', 'late_night', 'calm_focus')

SOUND_PRESET_ITEMS = (
    ('vinyl_jazz', 'Vinyl Jazz Trio'),
    ('window_rain', 'Midnight Rain'),
    ('glasshouse', 'Glasshouse Mist'),
    ('zen_ink', 'Zen Brush & Ink'),
    ('snow_temple', 'Snow Temple Bell'),
    ('horology', 'Horology Orrery'),
    ('orbital_rings', 'Saturnian Rings'),
    ('deep_swell', 'Deep Ocean Swell'),
    ('abyssal_tide', 'Abyssal Tide'),
    ('reef_flow', 'Coral Reef Flow'),
    ('orchard_dusk', 'Orchard Dusk'),
    ('courtyard', 'Courtyard Water'),
    ('hearth_alcove', 'Cedar Hearth'),
    ('aurora_choir', 'Aurora Choir'),
    ('stratos_air', 'Stratosphere'),
    ('porcelain', 'Porcelain Chimes'),
    ('crystal_bowl', 'Quartz Singing Bowl'),
    ('magnetic_lab', 'Magnetic Lab Hum'),
    ('optical_atelier', 'Optical Atelier'),
    ('loom_press', 'Loom & Press'),
)
SOUND_PRESETS = tuple(pid for pid, _ in SOUND_PRESET_ITEMS)
SOUND_PRESET_LABELS = dict(SOUND_PRESET_ITEMS)
SOUND_ALIASES = {
    'vinyl': 'vinyl_jazz',
    'jazz': 'vinyl_jazz',
    'rain': 'window_rain',
    'rain_window': 'window_rain',
    'ocean': 'deep_swell',
    'hearth': 'hearth_alcove',
    'wind': 'stratos_air',
    'chimes': 'porcelain',
    'night': 'orchard_dusk',
}
PACING_MODES = ('silent', 'whisper', 'ultra')
_PACING_ALIASES = {'still': 'silent', 'flow': 'ultra'}


def normalize_sound_preset(name, allow_auto=False, allow_none=False):
    """Return a canonical preset, using the caller's default when allowed."""
    key = name.strip().lower() if isinstance(name, str) else ''
    key = SOUND_ALIASES.get(key, key)
    if key in SOUND_PRESETS or (allow_auto and key == 'auto') or (allow_none and key == 'none'):
        return key
    if allow_auto:
        return 'auto'
    if allow_none:
        return 'none'
    raise ValueError(f'Unknown sound preset: {name!r}')


_CLOCK_ALIASES = {'split_tile': 'modern', 'ghost': 'minimal', 'aperture': 'orbital', 'nixie': 'modern', 'swiss': 'modern', 'horizon': 'minimal', 'monument': 'editorial', 'chrono': 'modern'}


def _normalize_clock(settings, source):
    mode = source.get('clock_mode', 'off' if source.get('show_clock') is False else 'builtin')
    settings['clock_mode'] = mode if mode in ('builtin', 'classic', 'off') else 'builtin'
    settings['show_clock'] = settings['clock_mode'] != 'off'


def _normalize_studio_choices(settings):
    style = settings["clock_style"]
    if isinstance(style, str):
        settings["clock_style"] = _CLOCK_ALIASES.get(style, style)
    settings['sound_preset'] = normalize_sound_preset(settings['sound_preset'], allow_auto=True)
    settings['sound_layer2'] = normalize_sound_preset(settings['sound_layer2'], allow_none=True)
    pacing = settings['pacing']
    if isinstance(pacing, str):
        pacing = pacing.strip().lower()
        pacing = _PACING_ALIASES.get(pacing, pacing)
    settings['pacing'] = pacing if pacing in PACING_MODES else DEFAULT_STUDIO_SETTINGS['pacing']


DEFAULT_STUDIO_SETTINGS = {
    'version': 3,
    'fps': 60,
    'eco_fps': 30,
    'minutes': 10,
    'order': 'random',
    'world': '',
    'clock_style': 'auto',
    'clock_24h': False,
    'clock_pos': 'auto',
    'clock_subtle': False,
    'clock_mode': 'builtin',
    'show_clock': True,
    'show_media': True,
    'media_mode': 'playing',
    'show_weather': False,
    'sound_enabled': False,
    'audio_reactive': False,
    'sound_preset': 'auto',
    'sound_volume': 0.45,
    'sound_layer2': 'none',
    'sound_layer2_volume': 0.35,
    'bloom': 1.0,
    'audio_gain': 1.0,
    'multi_monitor': 'mirror',
    'pacing': 'whisper',
    'weather_enabled': False,
    'weather_city': '',
    'lat': 0.0,
    'lon': 0.0,
    'sleep_handoff_minutes': 0,
    'favorites': [],
    'amber_mode': 'auto',
    'vinyl_mood': True,
    'touch_canvas': True,
    'day_arc': False,
    'playlist': 'all',
    'pair_world': '',
    'quiet_rpm_ceiling': 0,
    'battery_auto_eco': True,
    'terrarium_memory': True,
    'ambilight_enabled': False,
    'room_light_auto': True,
    'ui_clicks': False,
    'always_show_dock': False,
    'hide_resting_handle': False,
    'reduced_transparency': False,
    'reduced_motion': False,
    'check_updates': True,
    'pair_luma_bal': 1.0,
    'onboarding_completed': False,
    'window_x': -1,
    'window_y': -1,
    'window_w': 1280,
    'window_h': 720,
    'window_maximized': False,
    'window_fullscreen': False,
}

_LIMITS = {
    'fps': (1, 1000),
    'eco_fps': (1, 1000),
    'minutes': (0, 1440),
    'sound_volume': (0.0, 1.0),
    'sound_layer2_volume': (0.0, 1.0),
    'bloom': (0.0, math.inf),
    'audio_gain': (0.0, math.inf),
    'lat': (-90.0, 90.0),
    'lon': (-180.0, 180.0),
    'sleep_handoff_minutes': (0, 1440),
    'quiet_rpm_ceiling': (0, 10000),
    'pair_luma_bal': (0.0, 2.0),
    'window_x': (-32768, 32767),
    'window_y': (-32768, 32767),
    'window_w': (320, 16384),
    'window_h': (240, 16384),
}
_INT_ONLY_KEYS = {
    'fps', 'eco_fps', 'minutes', 'sleep_handoff_minutes', 'quiet_rpm_ceiling',
    'window_x', 'window_y', 'window_w', 'window_h',
}
_TOP_KEY_RE = re.compile(r'^\s*([A-Za-z0-9_-]+)\s*=')
_SECTION_RE = re.compile(r'^\s*\[')


def studio_config_path() -> Path:
    """Return ~/.config/lull/studio.toml honoring XDG_CONFIG_HOME."""
    base = Path(os.environ.get('XDG_CONFIG_HOME', ''))
    cfg = base if base.is_absolute() else Path.home() / '.config'
    return cfg / 'lull' / 'studio.toml'


STUDIO_CONFIG_PATH = studio_config_path()


def atomic_write(path: Path, data: bytes, *, create_only: bool = False) -> None:
    """Atomically write bytes to path via a sibling temp file."""
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(
        dir=path.parent,
        prefix=f'.{path.name}.',
        suffix='.tmp',
        delete=False,
    ) as stream:
        temporary = Path(stream.name)
        try:
            stream.write(data)
            stream.close()
            if create_only:
                with suppress(FileExistsError):
                    os.link(temporary, path)
            else:
                os.replace(temporary, path)
        finally:
            temporary.unlink(missing_ok=True)


def _format_toml_value(value) -> str:
    if isinstance(value, bool):
        return 'true' if value else 'false'
    if isinstance(value, int):
        return str(value)
    if isinstance(value, float):
        return f'{value:.4g}' if abs(value) >= 100 or value == 0.0 else f'{round(value, 4)}'
    if isinstance(value, str):
        return json.dumps(value, ensure_ascii=False)
    if isinstance(value, list):
        return '[' + ', '.join(json.dumps(str(v), ensure_ascii=False) for v in value) + ']'
    return json.dumps(value, ensure_ascii=False)


def ensure_studio_settings(path: Path | None = None) -> Path:
    """Create studio.toml with defaults if it does not yet exist."""
    target = Path(path) if path is not None else studio_config_path()
    if not target.exists():
        contents = ''.join(
            f'{key} = {_format_toml_value(value)}\n'
            for key, value in DEFAULT_STUDIO_SETTINGS.items()
        )
        atomic_write(target, contents.encode('utf-8'), create_only=True)
    return target


def load_studio_settings(path: Path | None = None) -> dict:
    """Load studio.toml with per-field validation, defaults, and v2->v3/v4 migration."""
    result = dict(DEFAULT_STUDIO_SETTINGS, favorites=[])
    target = Path(path) if path is not None else studio_config_path()
    try:
        with target.open('rb') as stream:
            data = tomllib.load(stream)
    except (OSError, ValueError, RecursionError):
        return result

    ver = data.get('version')
    if type(ver) is not int or ver not in (2, 3, 4):
        return result

    for key, default in DEFAULT_STUDIO_SETTINGS.items():
        if key == 'version':
            continue
        value = data.get(key, default)
        if key in _LIMITS:
            low, high = _LIMITS[key]
            if isinstance(value, bool):
                continue
            if key in _INT_ONLY_KEYS:
                if type(value) is int and low <= value <= high:
                    result[key] = value
            elif isinstance(value, (int, float)) and math.isfinite(value) and low <= value <= high:
                result[key] = float(value) if isinstance(default, float) else value
        elif key == 'favorites':
            if isinstance(value, list) and all(isinstance(item, str) for item in value):
                result[key] = list(dict.fromkeys(value))
        elif type(value) is type(default):
            result[key] = value

    if ver == 2:
        result['clock_style'] = 'auto'
        result['sound_preset'] = 'auto'

    if 'onboarding_completed' not in data:
        result['onboarding_completed'] = True

    if result['multi_monitor'] == 'primary':
        result['multi_monitor'] = 'primary_only'
    if result['order'] not in ('random', 'sequential', 'day_arc'):
        result['order'] = DEFAULT_STUDIO_SETTINGS['order']
    if result['amber_mode'] not in ('off', 'auto', 'on'):
        result['amber_mode'] = DEFAULT_STUDIO_SETTINGS['amber_mode']
    if result['playlist'] not in VALID_PLAYLISTS:
        result['playlist'] = DEFAULT_STUDIO_SETTINGS['playlist']
    _normalize_clock(result, data)
    _normalize_studio_choices(result)
    return result


@contextmanager
def _config_lock(target: Path):
    """Advisory lock matching engine/src/config_io.c so concurrent writers never clobber edits."""
    target.parent.mkdir(parents=True, exist_ok=True)
    lock_path = target.parent / '.studio.toml.lock'
    with lock_path.open('a') as lock_file:
        fcntl.flock(lock_file.fileno(), fcntl.LOCK_EX)
        try:
            yield
        finally:
            fcntl.flock(lock_file.fileno(), fcntl.LOCK_UN)


def save_studio_settings(cfg: dict, path: Path | None = None) -> Path:
    """Atomically save recognized studio settings while preserving [studio] and [worlds.*] tables."""
    target = Path(path) if path is not None else studio_config_path()
    with _config_lock(target):
        current = load_studio_settings(target)
        for key, value in cfg.items():
            if key in DEFAULT_STUDIO_SETTINGS and key != 'version':
                current[key] = value
        current['version'] = DEFAULT_STUDIO_SETTINGS['version']
        if 'clock_mode' in cfg or 'show_clock' in cfg:
            _normalize_clock(current, cfg)
        _normalize_studio_choices(current)

        preserved_top = []
        preserved_sections = []
        if target.is_file():
            try:
                in_section = False
                for line in target.read_text(encoding='utf-8').splitlines():
                    if not in_section and _SECTION_RE.match(line):
                        in_section = True
                    if in_section:
                        preserved_sections.append(line)
                        continue
                    match = _TOP_KEY_RE.match(line)
                    if match and match.group(1) in DEFAULT_STUDIO_SETTINGS:
                        continue
                    preserved_top.append(line)
            except OSError:
                preserved_top = []
                preserved_sections = []

        out_lines = [f'{key} = {_format_toml_value(current[key])}' for key in DEFAULT_STUDIO_SETTINGS]
        out_lines.extend(preserved_top)
        if preserved_sections:
            if out_lines and out_lines[-1] != '':
                out_lines.append('')
            out_lines.extend(preserved_sections)

        payload = ('\n'.join(out_lines).rstrip() + '\n').encode('utf-8')
        atomic_write(target, payload)
    return target


def reset_studio_settings(path: Path | None = None) -> Path:
    """Atomically reset studio.toml (onboarding_completed=True) and clear world_params.toml.

    Never touches ~/.config/lull/worlds/.
    """
    target = Path(path) if path is not None else studio_config_path()
    with _config_lock(target):
        defaults = dict(DEFAULT_STUDIO_SETTINGS, onboarding_completed=True)
        payload = ''.join(
            f'{key} = {_format_toml_value(value)}\n'
            for key, value in defaults.items()
        ).encode('utf-8')
        atomic_write(target, payload)
        world_params = target.parent / 'world_params.toml'
        with suppress(OSError):
            world_params.unlink(missing_ok=True)
    return target


def ipc_socket_path(sock_name: str = 'lull-stage.sock') -> Path:
    """Return the Unix domain socket path in XDG_RUNTIME_DIR or /tmp."""
    runtime = os.environ.get('XDG_RUNTIME_DIR') or '/tmp'
    return Path(runtime) / sock_name


@dataclass(frozen=True)
class IpcResult:
    status: Literal['ok', 'rejected', 'not_running', 'timeout', 'protocol_error']
    data: dict | None = None
    error: str = ''


def stage_ipc_detailed(
    command: str, *, socket_path=None, timeout=3.0, connect_timeout=0.35, ambient=False,
) -> IpcResult:
    """Send a command and distinguish transport failures from engine rejections."""
    path = socket_path if socket_path is not None else ipc_socket_path(
        'lull-ambient.sock' if ambient else 'lull-stage.sock'
    )
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
            client.settimeout(connect_timeout)
            try:
                client.connect(str(path))
            except (FileNotFoundError, ConnectionRefusedError) as exc:
                return IpcResult('not_running', error=str(exc))
            except TimeoutError as exc:
                return IpcResult('timeout', error=str(exc))
            client.settimeout(timeout)
            try:
                client.sendall((command.strip() + '\n').encode('utf-8'))
                with client.makefile('r', encoding='utf-8') as reader:
                    line = reader.readline()
            except TimeoutError as exc:
                return IpcResult('timeout', error=str(exc))
        if not line:
            return IpcResult('protocol_error', error='empty reply')
        data = json.loads(line)
    except (OSError, ValueError, OverflowError, RecursionError) as exc:
        return IpcResult('protocol_error', error=str(exc))
    if not isinstance(data, dict):
        return IpcResult('protocol_error', error='reply is not a JSON object')
    if data.get('ok') is False:
        return IpcResult('rejected', data, str(data.get('error', 'command rejected')))
    return IpcResult('ok', data)


def stage_ipc(command: str, *, socket_path=None, timeout=3.0, connect_timeout=0.35,
              ambient=False) -> dict | None:
    result = stage_ipc_detailed(command, socket_path=socket_path, timeout=timeout,
                                connect_timeout=connect_timeout, ambient=ambient)
    return result.data if result.status in ('ok', 'rejected') else None


def send_ipc(command: str, sock_name: str = 'lull-stage.sock', timeout: float = 0.35) -> dict | None:
    """Keep the short timeout used by the desktop settings and tray."""
    return stage_ipc(command, socket_path=ipc_socket_path(sock_name),
                     timeout=timeout, connect_timeout=timeout)
