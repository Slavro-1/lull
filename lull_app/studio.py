"""Build and launch the native stage and provide its desktop live state."""
import argparse
import ast
from contextlib import contextmanager, suppress
from datetime import date
import fcntl
import hashlib
from http.client import HTTPException
import io
import base64
import json
import math
import os
from pathlib import Path
import re
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile
from threading import Event
import time
import tomllib
from urllib.parse import unquote, urlencode, urlsplit
from urllib.request import urlopen

from .config_store import (
    DEFAULT_STUDIO_SETTINGS,
    VALID_PLAYLISTS,
    atomic_write as _atomic_write,
    ensure_studio_settings,
    ipc_socket_path,
    load_studio_settings,
    normalize_sound_preset,
    reset_studio_settings,
    save_studio_settings,
    send_ipc,
    stage_ipc_detailed,
    studio_config_path as _settings_path,
)
from .paths import COMMANDS, ROOT
from .render_recovery import mesa_software_environment, retryable_renderer_exit

DEFAULTS = DEFAULT_STUDIO_SETTINGS
WALLPAPER_ALIASES = {
    'clouds': 'stratos', 'clouddeck': 'stratos',
    'ocean': 'pelagic', 'swell': 'pelagic',
    'caustic': 'prism', 'slate': 'prism',
    'hearth': 'alcove',
    'nebula': 'observatory', 'cosmos': 'observatory', 'stars': 'observatory',
}
WEATHER_DEFAULTS = dict(
    weather_valid=False, weather_kind='clear', weather_temp_c=0.0,
    weather_wind_kmh=0.0, weather_precip=0.0, weather_label='', weather_city='',
)
MEDIA_DEFAULTS = dict(
    media_active=False, media_playing=False, media_can_prev=False, media_can_next=False,
    media_progress=0.0, media_accent_r=0.0, media_accent_g=0.0, media_accent_b=0.0,
    media_title='', media_artist='', media_player='', media_art_path='', media_art_mtime=0,
)
TELEMETRY_DEFAULTS = dict(
    gpu_temp_c=0.0, gpu_power_w=0.0,
    idle_enabled=False, idle_minutes=0, idle_charging_only=True,
    idle_paused_min=0, idle_warning='', ambient_active=False,
)
COSMOS_DEFAULTS = dict(
    cosmos_valid=False, kp_index=0.0, kp_norm=0.0,
    solar_bz=0.0, iss_prox=0.0, meteor_peak=0.0, cosmos_label='',
    cosmos_status='offline', cosmos_updated_at=None,
)
WEATHER_TTL = 3600
COSMOS_TTL = 300
COSMOS_TIMEOUT = 2.5
POLL_SECONDS = 2
NETWORK_TIMEOUT = 3
MAX_ART_BYTES = 16 * 1024 * 1024
MPRIS = 'org.mpris.MediaPlayer2'
VARIANT_STRING = r"""(?:'(?:[^'\\]|\\.)*'|"(?:[^"\\]|\\.)*")"""
MPRIS_PROPERTY = re.compile(
    rf"""'(?P<key>PlaybackStatus|xesam:title|xesam:artist|mpris:artUrl)'\s*:\s*<\s*"""
    rf'(?P<value>{VARIANT_STRING}|\[\s*(?:{VARIANT_STRING}(?:\s*,\s*{VARIANT_STRING})*)?\s*\])'
    rf'\s*>|{VARIANT_STRING}'
)
WEATHER_CODES = {
    'clear': (0, 1), 'cloudy': (2, 3), 'fog': (45, 48),
    'rain': (51, 53, 55, 56, 57, 61, 63, 65, 66, 67, 80, 81, 82),
    'snow': (71, 73, 75, 77, 85, 86), 'storm': (95, 96, 97, 99),
}
WEATHER_KINDS = {code: kind for kind, codes in WEATHER_CODES.items() for code in codes}


def _xdg_path(variable, default):
    directory = Path(os.environ.get(variable, ''))
    return directory if directory.is_absolute() else Path.home() / default


def _cache_dir():
    return _xdg_path('XDG_CACHE_HOME', '.cache') / 'lull'


def _write_json(path, data):
    _atomic_write(path, json.dumps(data, ensure_ascii=False, allow_nan=False).encode('utf-8'))


def _create_settings():
    ensure_studio_settings()


load_settings = load_studio_settings


def save_settings(updates):
    """Atomically update recognized keys in studio.toml while preserving other settings."""
    save_studio_settings(updates)
    return load_studio_settings()


@contextmanager
def _cache_lock(path, *, blocking=True):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('a') as stream:
        try:
            fcntl.flock(stream, fcntl.LOCK_EX if blocking else fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            yield False
        else:
            yield True


def _is_offline() -> bool:
    return os.environ.get('LULL_OFFLINE', '').strip().lower() in ('1', 'true', 'yes')


def ensure_engine_built(root: Path) -> Path:
    root = root.resolve()
    engine = root / 'engine'
    binary = engine / 'bin/lull-stage'
    makefile = engine / 'Makefile'
    if not makefile.is_file():
        if binary.is_file():
            return binary
        raise FileNotFoundError(
            f'Prebuilt engine binary not found at {binary} and no Makefile is present; '
            'reinstall the Lull package.'
        )
    checkout = hashlib.sha256(os.fsencode(root)).hexdigest()
    with _cache_lock(_cache_dir() / f'engine-{checkout}.lock'):
        mtime = binary.stat().st_mtime_ns if binary.is_file() else -1
        sources = [*engine.glob('src/*.c'), *engine.glob('src/*.h')]
        if mtime < 0 or any(source.stat().st_mtime_ns > mtime for source in sources):
            subprocess.run(['make', '-C', str(engine)], check=True)
        if not binary.is_file():
            raise FileNotFoundError(f'Engine build did not produce {binary}')
    return binary


def ensure_world_plates(worlds_dir: Path, world_id: str | None = None, *, progress: bool = False):
    """Run each plate generator with OUTPUT_DIR WIDTH HEIGHT from its world directory."""
    worlds_dir = worlds_dir.resolve()
    if world_id and (world_id in ('.', '..') or Path(world_id).name != world_id):
        raise ValueError(f'Invalid world ID: {world_id}')
    if not worlds_dir.is_dir():
        return
    worlds = [worlds_dir / world_id] if world_id else sorted(worlds_dir.iterdir())
    cache = _cache_dir() / 'plates'
    for world in worlds:
        if not world.is_dir():
            continue
        generator = world / 'build_plates.py'
        if not generator.is_file():
            generator = world / 'build_plates.c'
            if not generator.is_file():
                continue
        output = cache / world.name
        stamp = output / '.sha256'
        with _cache_lock(cache / f'.{world.name}.lock'):
            digest = hashlib.sha256(generator.read_bytes()).hexdigest()
            if stamp.is_file() and stamp.read_text().strip() == digest and any(output.glob('*.png')):
                continue
            if progress:
                print(f'Lull: preparing visual plates for {world.name}…',
                      file=sys.stderr, flush=True)
            _build_plates(generator, output)
            _atomic_write(stamp, f'{digest}\n'.encode('ascii'))


def warm_cache_sync(worlds_dir: Path, *, binary: Path | None = None) -> int:
    """Build any remaining world plates and missing Gallery thumbnails in one locked pass."""
    cache = _cache_dir()
    with _cache_lock(cache / '.warm-cache.lock', blocking=False) as acquired:
        if not acquired:
            return 0
        ensure_world_plates(worlds_dir, None, progress=False)
        stage = binary if (binary and binary.is_file()) else ensure_engine_built(ROOT)
        subprocess.run(
            [str(stage), '--worlds-dir', str(worlds_dir.resolve()), '--gen-thumbs'],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            check=False,
        )
    return 0


def _spawn_cache_warmer(worlds_dir: Path) -> None:
    """Fire-and-forget background plate + thumbnail warmer so cold startup opens immediately."""
    cache = _cache_dir()
    thumbs_dir = cache / 'thumbs'
    # Fast-path skip if thumbs for all non-hidden worlds already exist and plates are present.
    try:
        world_dirs = [d for d in worlds_dir.iterdir() if d.is_dir() and not d.name.startswith('_') and (d / 'world.toml').is_file()]
        plates_ok = all(
            (cache / 'plates' / d.name / '.sha256').is_file()
            for d in world_dirs
            if (d / 'build_plates.py').is_file() or (d / 'build_plates.c').is_file()
        )
        thumbs_ok = all((thumbs_dir / f'{d.name}.png').is_file() for d in world_dirs)
        if plates_ok and thumbs_ok:
            return
    except OSError:
        pass
    try:
        env = dict(os.environ)
        existing_pp = env.get('PYTHONPATH', '')
        env['PYTHONPATH'] = f'{ROOT}{os.pathsep}{existing_pp}' if existing_pp else str(ROOT)
        subprocess.Popen(
            [sys.executable, '-m', 'lull_app.studio', '--warm-cache', '--worlds-dir', str(worlds_dir)],
            cwd=str(ROOT),
            env=env,
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            start_new_session=True,
        )
    except OSError:
        pass


def _build_plates(generator, output):
    with tempfile.TemporaryDirectory(prefix=f'.{output.name}-', dir=output.parent) as temp:
        staging = Path(temp)
        plates = staging / 'plates'
        plates.mkdir()
        if generator.suffix == '.py':
            command = [sys.executable, '-B', str(generator)]
        else:
            executable = staging / 'build_plates'
            subprocess.run([*shlex.split(os.environ.get('CC', 'cc')), '-O2',
                            str(generator), '-o', str(executable), '-lpng', '-lm'],
                           cwd=generator.parent, check=True)
            command = [str(executable)]
        subprocess.run([*command, str(plates), '1920', '1080'], cwd=generator.parent, check=True)
        generated = {plate.name for plate in plates.glob('*.png') if plate.is_file()}
        if not generated:
            raise RuntimeError(f'{generator} produced no PNG plates')
        output.mkdir(exist_ok=True)
        for name in generated:
            os.replace(plates / name, output / name)
        for old in output.glob('*.png'):
            if old.name not in generated:
                old.unlink()


def _gdbus(destination, path, method, *arguments):
    try:
        return subprocess.check_output(
            ['gdbus', 'call', '--session', '--timeout', '1', '--dest', destination,
             '--object-path', path, '--method', method, *arguments],
            text=True, encoding='utf-8', errors='replace', stderr=subprocess.DEVNULL, timeout=2,
        )
    except (OSError, subprocess.SubprocessError):
        return ''


def _poll_media():
    names = _gdbus('org.freedesktop.DBus', '/org/freedesktop/DBus',
                   'org.freedesktop.DBus.ListNames')
    players = sorted(set(re.findall(rf"'({re.escape(MPRIS)}\.[\w.-]+)'", names)))
    paused = None
    for player in players:
        reply = _gdbus(player, '/org/mpris/MediaPlayer2',
                       'org.freedesktop.DBus.Properties.GetAll', f'{MPRIS}.Player')
        properties = {}
        for match in MPRIS_PROPERTY.finditer(reply):
            key, value = match.group('key', 'value')
            if key:
                with suppress(ValueError, SyntaxError):
                    parsed = ast.literal_eval(value)
                    expected = list if key == 'xesam:artist' else str
                    if isinstance(parsed, expected):
                        properties[key] = parsed
        status = properties.get('PlaybackStatus')
        if status not in ('Playing', 'Paused'):
            continue
        artists = ', '.join(properties.get('xesam:artist', []))
        progress = 0.0
        len_m = re.search(r"'mpris:length'\s*:\s*<\s*(?:int64|uint64)?\s*(\d+)\s*>", reply)
        pos_m = re.search(r"'Position'\s*:\s*<\s*(?:int64|uint64)?\s*(\d+)\s*>", reply)
        if len_m and pos_m:
            total_us = int(len_m.group(1))
            pos_us = int(pos_m.group(1))
            if total_us > 0:
                progress = max(0.0, min(1.0, pos_us / total_us))
        media = dict(
            MEDIA_DEFAULTS, media_active=True, media_playing=status == 'Playing',
            media_can_prev=True, media_can_next=True, media_progress=round(progress, 4),
            media_title=properties.get('xesam:title', ''), media_artist=artists,
            media_player=player.removeprefix(f'{MPRIS}.'),
        )
        candidate = media, properties.get('mpris:artUrl', '')
        if status == 'Playing':
            return candidate
        if paused is None:
            paused = candidate
    return paused or (MEDIA_DEFAULTS.copy(), '')


def _fetch_art(url, target):
    try:
        from PIL import Image, ImageOps
    except ImportError:
        return
    try:
        parsed = urlsplit(url)
        if parsed.scheme == 'data':
            header, sep, payload = url.partition(',')
            if not (sep and header.lower().startswith('data:image/') and header.lower().endswith(';base64')):
                return
            if len(payload) > 4 * ((MAX_ART_BYTES + 2) // 3):
                return
            source = io.BytesIO(base64.b64decode(payload, validate=True))
        elif parsed.scheme == 'file' and parsed.netloc in ('', 'localhost'):
            local = Path(unquote(parsed.path))
            if not local.is_absolute() or not local.is_file():
                return
            source = local.open('rb')
        elif parsed.scheme in ('http', 'https'):
            if _is_offline():
                return
            source = urlopen(url, timeout=NETWORK_TIMEOUT)
        else:
            return
        with source:
            data = source.read(MAX_ART_BYTES + 1)
        if len(data) > MAX_ART_BYTES:
            return
        with Image.open(io.BytesIO(data)) as original:
            image = ImageOps.fit(ImageOps.exif_transpose(original).convert('RGBA'),
                                 (320, 320), Image.Resampling.LANCZOS)
            buffer = io.BytesIO()
            image.save(buffer, format='PNG')
        _atomic_write(target, buffer.getvalue())
    except (OSError, ValueError, HTTPException, Image.DecompressionBombError):
        pass


def _album_art(cache, url, failed):
    if not isinstance(url, str) or not url:
        return {}
    digest = hashlib.sha256(url.encode('utf-8')).hexdigest()
    cached = cache / 'album-art' / f'{digest}.png'
    if not cached.is_file() and time.monotonic() >= failed.get(digest, 0):
        _fetch_art(url, cached)
        if not cached.is_file():
            failed[digest] = time.monotonic() + 60
    if not cached.is_file():
        return {}
    failed.pop(digest, None)
    target = cache / 'album_art.png'
    if not target.is_file() or not target.samefile(cached):
        # Both paths are on the cache filesystem. Replace the public name
        # atomically and keep the cached copy's modification time.
        with tempfile.TemporaryDirectory(dir=cache) as temp:
            link = Path(temp) / 'album_art.png.tmp'
            os.link(cached, link)
            os.replace(link, target)
    accent = _art_accent(target)
    return dict(media_art_path=str(target), media_art_mtime=target.stat().st_mtime_ns, **accent)


def _art_accent(path):
    """Extract a subtle vibrant accent RGB from album cover art."""
    try:
        from PIL import Image
        import colorsys
        with Image.open(path) as img:
            small = img.convert('RGB').resize((24, 24), Image.Resampling.BILINEAR)
            best = (0.0, 0.94, 0.78, 0.56)
            pixels = getattr(small, 'get_flattened_data', small.getdata)()
            for r, g, b in pixels:
                rf, gf, bf = r / 255.0, g / 255.0, b / 255.0
                h, s, v = colorsys.rgb_to_hsv(rf, gf, bf)
                if v < 0.25 or v > 0.96:
                    continue
                score = s * (0.4 + 0.6 * v)
                if score > best[0]:
                    # Lift slightly so dark album covers stay luminous on dark glass
                    rr, gg, bb = colorsys.hsv_to_rgb(h, min(0.75, max(0.28, s)), max(0.76, v))
                    best = (score, rr, gg, bb)
            return dict(
                media_accent_r=round(best[1], 3),
                media_accent_g=round(best[2], 3),
                media_accent_b=round(best[3], 3),
            )
    except Exception:
        return {}


_NVML_STATE = [None]  # None=uninit, False=unavailable, (lib, handle)=ready


def _drm_telemetry(root: Path) -> dict:
    def reading(path, divisor):
        try:
            return max(0, int(path.read_text().strip())) / divisor
        except (OSError, ValueError):
            return 0.0

    for hwmon in sorted(root.glob('card[0-9]*/device/hwmon/hwmon*')):
        temp = reading(hwmon / 'temp1_input', 1000)
        power = (reading(hwmon / 'power1_average', 1_000_000)
                 or reading(hwmon / 'power1_input', 1_000_000))
        if temp or power:
            return dict(gpu_temp_c=round(temp, 1), gpu_power_w=round(power, 1))
    return dict(gpu_temp_c=0.0, gpu_power_w=0.0)


def _gpu_telemetry():
    """Read live NVIDIA GPU temperature (C) and wattage (W) via direct NVML (zero fork overhead)."""
    if _NVML_STATE[0] is None:
        try:
            import ctypes
            lib = ctypes.CDLL('libnvidia-ml.so.1')
            if lib.nvmlInit_v2() == 0:
                handle = ctypes.c_void_p()
                if lib.nvmlDeviceGetHandleByIndex_v2(0, ctypes.byref(handle)) == 0:
                    _NVML_STATE[0] = (lib, handle, ctypes)
                else:
                    _NVML_STATE[0] = False
            else:
                _NVML_STATE[0] = False
        except Exception:
            _NVML_STATE[0] = False

    if _NVML_STATE[0]:
        try:
            lib, handle, ctypes = _NVML_STATE[0]
            temp = ctypes.c_uint(0)
            mw = ctypes.c_uint(0)
            t_ok = (lib.nvmlDeviceGetTemperature(handle, 0, ctypes.byref(temp)) == 0)
            p_ok = (lib.nvmlDeviceGetPowerUsage(handle, ctypes.byref(mw)) == 0)
            metrics = dict(
                gpu_temp_c=round(float(temp.value), 1) if t_ok else 0.0,
                gpu_power_w=round(float(mw.value) / 1000.0, 1) if p_ok else 0.0,
            )
            if any(metrics.values()):
                return metrics
        except Exception:
            pass

    try:
        raw = subprocess.check_output(
            ['nvidia-smi', '--query-gpu=temperature.gpu,power.draw', '--format=csv,noheader,nounits'],
            text=True, stderr=subprocess.DEVNULL, timeout=1.5,
        ).strip().splitlines()[0]
        parts = [p.strip() for p in raw.split(',')]
        temp = float(parts[0]) if len(parts) >= 1 and parts[0] not in ('', 'N/A', '[N/A]') else 0.0
        watts = float(parts[1]) if len(parts) >= 2 and parts[1] not in ('', 'N/A', '[N/A]') else 0.0
        if temp or watts:
            return dict(gpu_temp_c=round(temp, 1), gpu_power_w=round(watts, 1))
    except Exception:
        pass
    return _drm_telemetry(Path('/sys/class/drm'))


def _idle_telemetry():
    """Read current auto-idle settings & caffeine pause status for the Frosted-Glass Inspector."""
    try:
        from . import settings as _idle_settings
        from .idle.runtime import Runtime
        from .idle import session as _idle_session
        data = _idle_settings.load(quiet=True)
        kind = _idle_session.session_type()
        display = os.environ.get('WAYLAND_DISPLAY' if kind == 'wayland' else 'DISPLAY', '')
        rt = Runtime('/'.join((kind, display)))
        rem = rt.paused_remaining()
        if math.isinf(rem):
            paused_min = -1
        elif rem > 0:
            paused_min = int(math.ceil(rem / 60))
        else:
            paused_min = 0
        advisory = _idle_session.kde_power_advisory(
            float(data['idle_minutes']), bool(data['charging_only'])
        ) if hasattr(_idle_session, 'kde_power_advisory') else ''
        return dict(
            idle_enabled=bool(data['idle_enabled']),
            idle_minutes=int(round(float(data['idle_minutes']))),
            idle_charging_only=bool(data['charging_only']),
            idle_paused_min=paused_min,
            idle_warning=advisory[:120],
        )
    except Exception:
        return dict(idle_enabled=False, idle_minutes=0, idle_charging_only=True,
                    idle_paused_min=0, idle_warning='')


def _fetch_weather(lat, lon):
    params = urlencode(dict(
        latitude=lat, longitude=lon,
        current='temperature_2m,wind_speed_10m,precipitation,weather_code',
        temperature_unit='celsius', wind_speed_unit='kmh', precipitation_unit='mm',
    ))
    with urlopen(f'https://api.open-meteo.com/v1/forecast?{params}', timeout=NETWORK_TIMEOUT) as response:
        current = json.load(response)['current']
    kind = WEATHER_KINDS[current['weather_code']]
    temp, wind, precip = (float(current[key]) for key in ('temperature_2m', 'wind_speed_10m', 'precipitation'))
    if not all(map(math.isfinite, (temp, wind, precip))):
        raise ValueError('Invalid weather reading')
    # The stage consumes precipitation as a 0–1 intensity.
    return dict(weather_valid=True, weather_kind=kind, weather_temp_c=temp,
                weather_wind_kmh=wind, weather_precip=max(0.0, min(1.0, precip)),
                weather_label=kind.title())


def _resolve_coords(cache, settings):
    """Return configured lat/lon/city or auto-resolve via HTTPS IP geolocation when weather is opted in."""
    lat, lon, city = float(settings['lat']), float(settings['lon']), str(settings['weather_city'])
    if abs(lat) > 0.001 or abs(lon) > 0.001:
        return lat, lon, city
    if not settings.get('weather_enabled'):
        return 0.0, 0.0, city
    geo_path = cache / 'geo.json'
    try:
        disk = json.loads(geo_path.read_text())
        if 0 <= time.time() - disk.get('checked', 0) < 86400:
            return float(disk.get('lat', 0.0)), float(disk.get('lon', 0.0)), str(disk.get('city', ''))
    except (OSError, ValueError, TypeError, AttributeError):
        pass
    if _is_offline():
        return 0.0, 0.0, city
    resolved = dict(lat=0.0, lon=0.0, city='', checked=time.time())
    try:
        with urlopen('https://get.geojs.io/v1/ip/geo.json', timeout=NETWORK_TIMEOUT) as resp:
            payload = json.load(resp)
        glat, glon = float(payload['latitude']), float(payload['longitude'])
        if math.isfinite(glat) and math.isfinite(glon):
            resolved = dict(lat=glat, lon=glon, city=str(payload.get('city', '')), checked=time.time())
    except (OSError, HTTPException, KeyError, TypeError, ValueError):
        pass
    with suppress(OSError):
        _write_json(geo_path, resolved)
    return resolved['lat'], resolved['lon'], resolved['city']


def _weather_state(cache, settings):
    state = WEATHER_DEFAULTS.copy()
    if not settings['weather_enabled'] or _is_offline():
        return state
    lat, lon, city = _resolve_coords(cache, settings)
    state['weather_city'] = city
    if abs(lat) < 0.001 and abs(lon) < 0.001:
        return state
    coords = [round(lat, 3), round(lon, 3)]
    path = cache / 'weather.json'
    try:
        disk = json.loads(path.read_text())
        if disk['coords'] == coords and 0 <= time.time() - disk['checked'] < WEATHER_TTL:
            weather = disk['weather']
            return state | {key: weather[key] for key in state.keys() & weather.keys()
                            if key != 'weather_city'}
    except (OSError, AttributeError, KeyError, TypeError, ValueError):
        pass
    try:
        weather = _fetch_weather(*coords)
    except (OSError, HTTPException, KeyError, TypeError, ValueError):
        weather = {}
    # Cache failed requests too, so an offline session keeps polling media
    # without making a network request on every iteration.
    with suppress(OSError):
        _write_json(path, dict(coords=coords, checked=time.time(), weather=weather))
    return state | weather


METEOR_SHOWERS = (
    ('Quadrantids', 3, 2.0),
    ('Lyrids', 112, 2.5),
    ('Eta Aquariids', 126, 3.0),
    ('Perseids', 224, 3.5),
    ('Orionids', 294, 3.0),
    ('Leonids', 321, 2.5),
    ('Geminids', 348, 3.5),
    ('Ursids', 356, 2.0),
)


def _meteor_shower_peak(yday=None):
    """Return (peak_0_to_1, shower_name) from the UTC meteor shower calendar."""
    if yday is None:
        utc = time.gmtime()
        # Use a common-year calendar so peak dates stay fixed in leap years.
        day_of_month = 28 if (utc.tm_mon, utc.tm_mday) == (2, 29) else utc.tm_mday
        yday = date(2001, utc.tm_mon, day_of_month).timetuple().tm_yday
    day = int(yday)
    best_val = 0.0
    best_name = ''
    for name, peak_day, sigma in METEOR_SHOWERS:
        diff = min(abs(day - peak_day), 365 - abs(day - peak_day))
        val = math.exp(-0.5 * (diff / sigma) ** 2)
        if val > best_val:
            best_val = val
            best_name = name
    return round(best_val, 3), (best_name if best_val >= 0.4 else '')


def _haversine_km(lat1, lon1, lat2, lon2):
    r = 6371.0
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dp = math.radians(lat2 - lat1)
    dl = math.radians(lon2 - lon1)
    a = math.sin(dp * 0.5) ** 2 + math.cos(p1) * math.cos(p2) * math.sin(dl * 0.5) ** 2
    return 2.0 * r * math.atan2(math.sqrt(a), math.sqrt(max(0.0, 1.0 - a)))


def _fetch_cosmos(lat, lon):
    readings = {}

    with suppress(OSError, HTTPException, KeyError, IndexError, TypeError, ValueError):
        with urlopen('https://services.swpc.noaa.gov/products/noaa-planetary-k-index.json',
                     timeout=COSMOS_TIMEOUT) as resp:
            rows = json.load(resp)
        if isinstance(rows, list) and len(rows) > 1:
            kp_val = float(rows[-1][1])
            if math.isfinite(kp_val):
                readings['kp_index'] = max(0.0, min(9.0, kp_val))
                readings['kp_norm'] = readings['kp_index'] / 9.0

    with suppress(OSError, HTTPException, KeyError, IndexError, TypeError, ValueError):
        with urlopen('https://services.swpc.noaa.gov/products/solar-wind/mag-1-minute.json',
                     timeout=COSMOS_TIMEOUT) as resp:
            rows = json.load(resp)
        if isinstance(rows, list) and len(rows) > 1:
            for row in reversed(rows[1:]):
                with suppress(TypeError, ValueError, IndexError):
                    bz = float(row[3])
                    if math.isfinite(bz):
                        readings['solar_bz'] = bz
                        break

    if abs(lat) > 0.001 or abs(lon) > 0.001:
        with suppress(OSError, HTTPException, KeyError, TypeError, ValueError):
            with urlopen('https://api.wheretheiss.at/v1/satellites/25544',
                         timeout=COSMOS_TIMEOUT) as resp:
                iss = json.load(resp)
            ilat, ilon = float(iss['latitude']), float(iss['longitude'])
            if math.isfinite(ilat) and math.isfinite(ilon):
                dist_km = _haversine_km(lat, lon, ilat, ilon)
                readings['iss_prox'] = round(max(0.0, min(1.0, 1.0 - dist_km / 2500.0)), 3)

    return readings


def _cosmos_state(cache, settings):
    state = COSMOS_DEFAULTS.copy()
    state['meteor_peak'], shower_name = _meteor_shower_peak()

    lat, lon = float(settings['lat']), float(settings['lon'])
    if abs(lat) <= 0.001 and abs(lon) <= 0.001 and settings.get('weather_enabled'):
        with suppress(OSError, ValueError, TypeError, AttributeError):
            disk_geo = json.loads((cache / 'geo.json').read_text())
            if 0 <= time.time() - disk_geo.get('checked', 0) < 86400:
                glat, glon = float(disk_geo.get('lat', 0.0)), float(disk_geo.get('lon', 0.0))
                if math.isfinite(glat) and math.isfinite(glon):
                    lat, lon = glat, glon
    coords = [lat, lon]
    path = cache / 'cosmos.json'
    readings = {}
    checked = 0
    updated = None
    try:
        disk = json.loads(path.read_text())
        checked = disk['checked']
        fields = ('kp_index', 'kp_norm', 'solar_bz', 'iss_prox')
        for key in fields:
            value = disk['cosmos'].get(key)
            if isinstance(value, (int, float)) and math.isfinite(value):
                readings[key] = value
        if disk.get('coords') != coords:
            readings.pop('iss_prox', None)
            checked = 0
        updated = disk.get('updated_at', disk['checked'])
    except (OSError, AttributeError, KeyError, TypeError, ValueError):
        pass

    status = 'cached' if readings else 'offline'
    if not _is_offline() and (not isinstance(checked, (int, float)) or not 0 <= time.time() - checked < COSMOS_TTL):
        fresh = _fetch_cosmos(lat, lon)
        checked = time.time()
        if fresh:
            status = 'cached' if readings.keys() - fresh.keys() else 'live'
            updated = checked
            readings.update(fresh)
        with suppress(OSError):
            _write_json(path, dict(checked=checked, updated_at=updated, coords=coords, cosmos=readings))

    state.update(readings, cosmos_valid=bool(readings), cosmos_status=status,
                 cosmos_updated_at=updated if readings else None)
    parts = []
    if 'kp_index' in readings:
        parts.append(f"Kp {state['kp_index']:.1f}")
    if 'solar_bz' in readings:
        parts.append(f"Bz {state['solar_bz']:+.1f} nT")
    if state['iss_prox'] >= 0.2:
        parts.append('ISS overhead')
    if shower_name:
        parts.append(shower_name)
    state['cosmos_label'] = ' · '.join(parts)
    return state


def live_bridge_loop(stop_event=None):
    """Publish one flat snapshot every two seconds, until stopped."""
    stop = stop_event if stop_event is not None else Event()
    cache = _cache_dir().resolve()
    failed_art = {}
    while not stop.is_set():
        # If two stages overlap, keep one writer and let the other take over
        # within one polling interval if the first stage closes.
        with _cache_lock(cache / '.live-bridge.lock', blocking=False) as acquired:
            while acquired and not stop.is_set():
                media, url = _poll_media()
                with suppress(OSError):
                    media.update(_album_art(cache, url, failed_art))
                settings = load_settings()
                state = (
                    _weather_state(cache, settings)
                    | _cosmos_state(cache, settings)
                    | media
                    | _gpu_telemetry()
                    | _idle_telemetry()
                    | {'ambient_active': stage_ipc_detailed('status', ambient=True, timeout=0.2, connect_timeout=0.2).status == 'ok'}
                )
                with suppress(OSError):
                    _write_json(cache / 'live_state.json', state)
                stop.wait(POLL_SECONDS)
        if not acquired:
            stop.wait(POLL_SECONDS)


def _stop_child(child):
    if child.poll() is not None:
        return
    with suppress(ProcessLookupError):
        child.terminate()
    try:
        child.wait(timeout=0.5)
    except subprocess.TimeoutExpired:
        with suppress(ProcessLookupError):
            child.kill()
        child.wait()


def _wait_renderer(command, *, env=None):
    child = subprocess.Popen(command) if env is None else subprocess.Popen(command, env=env)
    try:
        return child.wait()
    finally:
        _stop_child(child)


def _run_stage(args, *, live):
    _create_settings()
    binary = ensure_engine_built(ROOT)
    # Consume the directories and aliases Python needs for plate preparation.
    parser = argparse.ArgumentParser(add_help=False, allow_abbrev=False)
    parser.add_argument('--world', '--scene')
    parser.add_argument('--worlds-dir', type=Path, default=ROOT / 'worlds')
    parser.add_argument('--studio', '--gallery', action='store_true')
    parser.add_argument('--app', action='store_true')
    parser.add_argument('--order')
    parser.add_argument('--tour', dest='tour', action='store_true', default=None)
    parser.add_argument('--no-tour', dest='tour', action='store_false')
    options, passthrough = parser.parse_known_args(args)
    worlds = options.worlds_dir.resolve()
    settings = load_settings()
    world = options.world if options.world is not None else settings['world']
    order = options.order if options.order is not None else settings['order']
    if live:
        opening_world = world or 'rainroom'
        world = opening_world
        ensure_world_plates(worlds, opening_world, progress=True)
    else:
        ensure_world_plates(worlds, world or None)
    command = [
        str(binary), '--worlds-dir', str(worlds),
        '--fps', str(settings['fps']), '--eco-fps', str(settings['eco_fps']),
        '--minutes', str(settings['minutes']),
        '--order', order, '--lat', str(settings['lat']), '--lon', str(settings['lon']),
        '--clock-style', str(settings['clock_style']),
        '--clock-mode', settings['clock_mode'],
        '--clock-pos', str(settings['clock_pos']),
        '--media-mode', str(settings['media_mode']),
        '--pacing', str(settings['pacing']),
        '--bloom', str(settings['bloom']),
        '--audio-gain', str(settings['audio_gain']),
        *_sound_args(settings),
        '--audio-reactive' if settings['audio_reactive'] else '--no-audio-reactive',
        '--multi-monitor', str(settings['multi_monitor']),
        '--amber-mode', str(settings['amber_mode']),
        '--sleep-handoff', str(settings['sleep_handoff_minutes']),
        '--playlist', str(settings['playlist']),
        '--clock' if settings['show_clock'] else '--no-clock',
    ]
    if settings['pair_world']:
        command.extend(('--pair-world', str(settings['pair_world'])))
    if is_wallpaper_active():
        command.append('--wallpaper-active')
    if settings['clock_24h']:
        command.append('--clock-24h')
    else:
        command.append('--clock-12h')
    if settings['clock_subtle']:
        command.append('--clock-subtle')
    if not settings['vinyl_mood']:
        command.append('--no-vinyl-mood')
    if not settings['touch_canvas']:
        command.append('--no-touch-canvas')
    if settings['day_arc']:
        command.append('--day-arc')
    if not settings['weather_enabled']:
        command.append('--no-weather')
    if settings['favorites']:
        command.extend(('--favorites', ','.join(settings['favorites'])))
    if not settings['show_media']:
        command.append('--no-media')
    if not settings['show_weather'] and '--no-weather' not in command:
        command.append('--no-weather')
    if options.tour is True:
        command.append('--tour')
    elif options.tour is False:
        command.append('--no-tour')
    if settings['quiet_rpm_ceiling'] > 0:
        command.extend(('--quiet-rpm', str(settings['quiet_rpm_ceiling'])))
    if not settings['battery_auto_eco']:
        command.append('--no-battery-eco')
    if not settings['terrarium_memory']:
        command.append('--no-terrarium')
    if settings['ambilight_enabled']:
        command.append('--ambilight')
    if not settings['room_light_auto']:
        command.append('--no-room-light')
    if settings['ui_clicks']:
        command.append('--ui-clicks')
    if abs(float(settings['pair_luma_bal']) - 1.0) > 1e-4:
        command.extend(('--pair-luma', str(settings['pair_luma_bal'])))
    if world:
        command.extend(('--world', world))
    if options.studio:
        command.append('--studio')
    command.extend(passthrough)
    bridge = None
    ambilight = None
    brightness_guard = None
    try:
        if live:
            if '--saver' not in passthrough:
                _spawn_cache_warmer(worlds)
            bridge = subprocess.Popen(
                [sys.executable, '-m', 'lull_app.studio', '--live-bridge'],
                cwd=ROOT, stdin=subprocess.DEVNULL,
            )
            if settings['ambilight_enabled']:
                ambilight = subprocess.Popen(
                    [sys.executable, '-m', 'lull_app.ambilight'],
                    cwd=ROOT, stdin=subprocess.DEVNULL,
                )
        hour = time.localtime().tm_hour
        if '--saver' in passthrough and settings['amber_mode'] != 'off' and (hour >= 23 or hour < 6):
            from .hardware import HardwareBrightnessGuard
            brightness_guard = HardwareBrightnessGuard()
            brightness_guard.dim_for_night(0.55)
        status = _wait_renderer(command)
        # The idle watcher owns recovery while it can still check for user
        # activity, a locked session, or a new inhibitor.
        interactive = live and not any(flag in passthrough for flag in (
            '--headless-capture', '--export-png', '--export-mp4', '--gen-thumbs',
            '--ambient', '--list', '--probe-wallpaper',
        ))
        if (interactive and not os.getenv('LULL_WATCHED_SAVER')
                and 'LIBGL_ALWAYS_SOFTWARE' not in os.environ and retryable_renderer_exit(status)):
            print(f'lull: renderer failed ({status}); retrying with Mesa software rendering', file=sys.stderr)
            status = _wait_renderer(command, env=mesa_software_environment(os.environ))
        return status if status >= 0 else 128 - status
    finally:
        if brightness_guard is not None:
            brightness_guard.restore()
        if ambilight is not None:
            _stop_child(ambilight)
        if bridge is not None:
            _stop_child(bridge)


def _find_qt_studio_binary() -> Path | None:
    """Locate the native Qt 6 Quick Studio binary (qt_studio/bin/lull-studio)."""
    candidates = (
        ROOT / 'qt_studio' / 'bin' / 'lull-studio',
        Path('/usr/lib/lull/qt_studio/bin/lull-studio'),
        Path('/usr/local/lib/lull/qt_studio/bin/lull-studio'),
    )
    for cand in candidates:
        if cand.is_file() and os.access(cand, os.X_OK):
            return cand
    return None


def _try_launch_qt_studio(args: list[str]) -> int | None:
    """Launch the native 144 Hz Qt 6 Quick / Liquid Glass Studio when built."""
    if os.environ.get('LULL_STUDIO_BACKEND', '').strip().lower() == 'gtk4':
        return None
    studio_bin = _find_qt_studio_binary()
    if studio_bin is None:
        return None

    initial_world = ''
    qt_args: list[str] = []
    i = 0
    while i < len(args):
        tok = args[i]
        if tok == '--world' and i + 1 < len(args):
            initial_world = args[i + 1]
            qt_args.extend(['--world', initial_world])
            i += 2
            continue
        if tok.startswith('--world='):
            initial_world = tok.split('=', 1)[1]
            qt_args.extend(['--world', initial_world])
        elif tok in ('--tour', '--no-tour', '--windowed', '--fullscreen', '--metrics'):
            qt_args.append(tok)
        elif tok == '--bench' and i + 1 < len(args):
            qt_args.extend(['--bench', args[i + 1]])
            i += 2
            continue
        i += 1

    worlds_dir = ROOT / 'worlds'
    ensure_studio_settings()
    ensure_world_plates(worlds_dir, initial_world or 'rainroom', progress=False)
    _spawn_cache_warmer(worlds_dir)

    command = [str(studio_bin), *qt_args]
    status = _wait_renderer(command)
    if 'QT_QUICK_BACKEND' not in os.environ and retryable_renderer_exit(status):
        print(f'lull: Studio renderer failed ({status}); retrying with Qt Quick software rendering',
              file=sys.stderr)
        status = _wait_renderer(command, env=os.environ | {'QT_QUICK_BACKEND': 'software'})
    return status if status >= 0 else 128 - status


def _try_launch_gtk_studio(args: list[str]) -> int | None:
    """Launch the Canvas-First GTK4 + libadwaita Studio when runtime bindings & liblull_engine.so exist."""
    try:
        from .gtk_studio import ensure_gl_env, run_studio
        from .gtk_studio.engine_bridge import find_engine_library

        find_engine_library(ROOT)
        ensure_gl_env()
        import gi

        gi.require_version('Gtk', '4.0')
        gi.require_version('Adw', '1')
    except Exception as exc:
        print(f'Lull: GTK4 Studio unavailable ({exc}); falling back to legacy SDL2 stage.', file=sys.stderr)
        return None

    initial_world = ''
    show_tour: bool | None = None
    i = 0
    while i < len(args):
        tok = args[i]
        if tok == '--world' and i + 1 < len(args):
            initial_world = args[i + 1]
            i += 2
            continue
        if tok.startswith('--world='):
            initial_world = tok.split('=', 1)[1]
        elif tok == '--tour':
            show_tour = True
        elif tok == '--no-tour':
            show_tour = False
        i += 1

    worlds_dir = ROOT / 'worlds'
    ensure_studio_settings()
    ensure_world_plates(worlds_dir, initial_world or 'rainroom', progress=False)
    _spawn_cache_warmer(worlds_dir)
    return run_studio(args, initial_world=initial_world, show_tour=show_tour)


def launch_stage(args):
    """Launch the stage with a live bridge for the lifetime of this session."""
    return _run_stage(list(args), live=True)


def _sound_args(settings):
    return [
        '--sound' if settings['sound_enabled'] else '--no-sound',
        '--sound-preset', settings['sound_preset'],
        '--sound-volume', str(settings['sound_volume']),
        '--layer2', settings['sound_layer2'],
        '--layer2-volume', str(settings['sound_layer2_volume']),
    ]


def _export_resolution(value):
    match = re.fullmatch(r'([0-9]{1,10})[xX]([0-9]{1,10})', value)
    if match:
        width, height = map(int, match.groups())
        if 0 < width <= 2147483647 and 0 < height <= 2147483647:
            return f'{width}x{height}'
    raise ValueError('Export resolution must be WxH with positive integer dimensions')


def export_world(world_id, out_path, mode='png', seconds=15.0, fps=60, *, resolution=None):
    if mode not in ('png', '4k', 'mp4'):
        raise ValueError(f'Unknown export mode: {mode}')
    if mode == 'mp4' and (not math.isfinite(seconds) or seconds <= 0 or fps <= 0):
        raise ValueError('Export duration and frame rate must be positive')
    if resolution is not None:
        resolution = _export_resolution(resolution)
        if mode == 'mp4' and any(int(dim) % 2 for dim in resolution.split('x')):
            raise ValueError('MP4 export needs even width and height')
    elif mode == '4k':
        resolution = '3840x2160'

    target = Path(out_path).expanduser().resolve()
    suffix = 'mp4' if mode == 'mp4' else 'png'
    try:
        target.parent.mkdir(parents=True, exist_ok=True)
        if not os.access(target.parent, os.W_OK | os.X_OK):
            raise PermissionError(f'Output directory is not writable: {target.parent}')
        if target.exists() and (not target.is_file() or not os.access(target, os.W_OK)):
            raise OSError(f'Output path is not a writable file: {target}')
        with tempfile.TemporaryDirectory(prefix='.lull-export-', dir=target.parent) as directory:
            staged = Path(directory) / f'export.{suffix}'
            args = ['--world', world_id, f'--export-{suffix}', str(staged),
                    '--no-sound', '--no-audio-reactive']
            if resolution:
                args.extend(('--res', resolution))
            if mode == 'mp4':
                args.extend(('--seconds', str(seconds), '--fps', str(fps)))
            status = _run_stage(args, live=False)
            if status:
                print(f'lull export: lull-stage exited with code {status} while exporting {target}', file=sys.stderr)
                return status
            if not staged.is_file() or staged.stat().st_size == 0:
                raise OSError(f'lull-stage produced no usable output for {target}')
            staged.replace(target)
    except OSError as exc:
        print(f'lull export: {exc}', file=sys.stderr)
        return 1
    label = 'MP4 (video-only, no audio track)' if mode == 'mp4' else 'PNG'
    print(f'Exported {label}: {target}')
    return 0


def probe_wallpaper_capabilities() -> dict:
    """Query lull-stage --probe-wallpaper for honest Wayland/X11 wallpaper capabilities."""
    session = os.environ.get('XDG_SESSION_TYPE', '').strip().lower()
    if not session:
        if os.environ.get('WAYLAND_DISPLAY'):
            session = 'wayland'
        elif os.environ.get('DISPLAY'):
            session = 'x11'
        else:
            session = 'headless'
    try:
        stage = ensure_engine_built(ROOT)
        proc = subprocess.run(
            [str(stage), '--probe-wallpaper'],
            text=True, capture_output=True, timeout=5,
        )
        raw = (proc.stdout or '').strip().splitlines()
        if raw:
            data = json.loads(raw[-1])
            if isinstance(data, dict):
                return data
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        return {
            'session': session,
            'supported': False,
            'backend': 'unavailable',
            'compositor': os.environ.get('XDG_CURRENT_DESKTOP', 'unknown'),
            'occlusion_mode': 'none',
            'detail': str(exc),
        }
    return {
        'session': session,
        'supported': False,
        'backend': 'unsupported',
        'compositor': os.environ.get('XDG_CURRENT_DESKTOP', 'unknown'),
        'occlusion_mode': 'none',
        'detail': 'Wallpaper capability probe returned no output',
    }


def _wallpaper_ipc_status():
    return stage_ipc_detailed('status', socket_path=ipc_socket_path('lull-wallpaper.sock'), timeout=0.25)


def is_wallpaper_active():
    """Return True if the real OpenGL 4.6 live wallpaper engine is running."""
    if _wallpaper_ipc_status().status != 'not_running':
        return True
    pidfile = _wallpaper_pidfile()
    if pidfile.is_file():
        with suppress(OSError, ValueError):
            pid = int(pidfile.read_text().strip())
            os.kill(pid, 0)
            return True
        with suppress(OSError):
            pidfile.unlink(missing_ok=True)
    return False


def _resolve_wallpaper_world(world):
    if world:
        key = str(world).strip().lower()
        user_worlds = _xdg_path('XDG_CONFIG_HOME', '.config') / 'lull' / 'worlds'
        if (ROOT / 'worlds' / key / 'world.toml').is_file() or (user_worlds / key / 'world.toml').is_file():
            return key
        key = WALLPAPER_ALIASES.get(key, key)
        if (ROOT / 'worlds' / key / 'world.toml').is_file() or (user_worlds / key / 'world.toml').is_file():
            return key
    settings = load_settings()
    favs = settings.get('favorites') or []
    if favs:
        return str(favs[0])
    return 'aurora'


def _stop_native_wallpaper():
    send_ipc('quit', sock_name='lull-wallpaper.sock', timeout=0.25)
    pidfile = _wallpaper_pidfile()
    if pidfile.is_file():
        with suppress(OSError, ValueError):
            pid = int(pidfile.read_text().strip())
            for _ in range(15):
                try:
                    os.kill(pid, 0)
                except OSError:
                    break
                time.sleep(0.05)
            else:
                with suppress(OSError):
                    os.kill(pid, signal.SIGTERM)
        with suppress(OSError):
            pidfile.unlink(missing_ok=True)
    return 0


def _start_native_wallpaper_detached(world):
    stage = ensure_engine_built(ROOT)
    worlds = (ROOT / 'worlds').resolve()
    ensure_world_plates(worlds, world)
    settings = load_settings()
    args = [
        '--worlds-dir', str(worlds),
        '--wallpaper',
        '--world', world,
        '--lat', str(settings['lat']),
        '--lon', str(settings['lon']),
        '--amber-mode', str(settings['amber_mode']),
        '--bloom', str(settings['bloom']),
        '--minutes', str(settings['minutes']),
        '--pacing', str(settings['pacing']),
    ]
    if not settings['weather_enabled']:
        args.append('--no-weather')
    if not settings['terrarium_memory']:
        args.append('--no-terrarium')
    pidfile = _wallpaper_pidfile()
    pidfile.parent.mkdir(parents=True, exist_ok=True)
    err_log = pidfile.with_suffix('.stderr.log')
    with err_log.open('wb') as err_fh:
        proc = subprocess.Popen(
            [str(stage), *args],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=err_fh,
            start_new_session=True,
        )
    pidfile.write_text(f'{proc.pid}\n')
    for _ in range(60):
        st = _wallpaper_ipc_status()
        if st.status == 'ok':
            with suppress(OSError):
                err_log.unlink(missing_ok=True)
            return 0
        if proc.poll() is not None:
            detail = ''
            with suppress(OSError):
                detail = err_log.read_text(errors='replace').strip()
                err_log.unlink(missing_ok=True)
            with suppress(OSError):
                pidfile.unlink(missing_ok=True)
            msg = detail or f'lull-stage --wallpaper exited early (code {proc.returncode})'
            raise RuntimeError(msg)
        time.sleep(0.05)
    detail = ''
    with suppress(OSError):
        detail = err_log.read_text(errors='replace').strip()
        err_log.unlink(missing_ok=True)
    _stop_native_wallpaper()
    raise RuntimeError(detail or 'lull-stage --wallpaper did not become ready within 3s')


def wallpaper_cmd(action='status', world=None):
    if action not in ('install', 'remove', 'status', 'diagnose', 'apply', 'start', 'restore', 'stop', 'toggle'):
        raise ValueError(f'Unknown wallpaper action: {action}')
    if action == 'toggle':
        if is_wallpaper_active():
            _stop_native_wallpaper()
            print('lull wallpaper: stopped')
            return 0
        target = _resolve_wallpaper_world(world)
        _start_native_wallpaper_detached(target)
        print(f'lull wallpaper: active (world={target})')
        return 0
    if action == 'diagnose':
        caps = probe_wallpaper_capabilities()
        st = _wallpaper_ipc_status()
        print(f"Session:        {caps.get('session', 'unknown')}")
        print(f"Compositor/WM:  {caps.get('compositor', 'unknown')}")
        print(f"Supported:      {'yes' if caps.get('supported') else 'no'}")
        print(f"Backend:        {caps.get('backend', 'unknown')}")
        print(f"Occlusion mode: {caps.get('occlusion_mode', 'none')}")
        print(f"Detail:         {caps.get('detail', '')}")
        if st.status == 'ok':
            d = st.data or {}
            print(
                f"Live daemon:    active (world={d.get('world', 'unknown')}, "
                f"backend={d.get('backend', 'unknown')}, paused={d.get('paused', False)}, "
                f"reason={d.get('pause_reason', 'visible')}, outputs={d.get('outputs', 1)})"
            )
        else:
            print('Live daemon:    inactive')
        return 0 if caps.get('supported') else 2
    if action == 'status':
        st = _wallpaper_ipc_status()
        if st.status == 'ok':
            d = st.data or {}
            wid = d.get('world', 'unknown')
            backend = d.get('backend', '')
            paused = d.get('paused', False)
            reason = d.get('pause_reason', '')
            extra = []
            if backend:
                extra.append(f'backend={backend}')
            if paused:
                extra.append(f'paused={reason or "occluded"}')
            suffix = f" ({', '.join(['world=' + str(wid), *extra])})"
            print(f'lull wallpaper: active{suffix}')
        elif st.status != 'not_running':
            return _report_ipc(st, 'wallpaper', prefix='lull wallpaper')
        elif is_wallpaper_active():
            print('lull wallpaper: active')
        else:
            print('lull wallpaper: inactive')
        return 0
    if action in ('restore', 'stop'):
        _stop_native_wallpaper()
        print('lull wallpaper: stopped')
        return 0
    if action == 'remove':
        _stop_native_wallpaper()
        return 0
    if action == 'install':
        ensure_engine_built(ROOT)
        return 0
    # apply / start -> always run the real OpenGL 4.6 lull-stage --wallpaper engine (all 24 worlds)
    target = _resolve_wallpaper_world(world)
    if is_wallpaper_active():
        result = stage_ipc_detailed(f'world {target}', socket_path=ipc_socket_path('lull-wallpaper.sock'))
        if result.status != 'ok':
            return _report_ipc(result, 'wallpaper', prefix='lull wallpaper')
        print(f'lull wallpaper: active (world={target})')
        return 0
    _start_native_wallpaper_detached(target)
    print(f'lull wallpaper: active (world={target})')
    return 0


def _exit_on_signal(signum, _frame):
    raise SystemExit(128 + signum)


def _wallpaper_pidfile():
    runtime = os.environ.get('XDG_RUNTIME_DIR', '')
    base = Path(runtime) if runtime and Path(runtime).is_absolute() else Path('/tmp')
    return base / 'lull-wallpaper.pid'


def _run_native_wallpaper(args):
    if '--stop' in args:
        return wallpaper_cmd('stop')
    world = None
    for i, tok in enumerate(args):
        if tok in ('--world', '--scene') and i + 1 < len(args):
            world = args[i + 1]
            break
    if '--foreground' in args:
        pidfile = _wallpaper_pidfile()
        pidfile.parent.mkdir(parents=True, exist_ok=True)
        pidfile.write_text(f'{os.getpid()}\n')
        try:
            return launch_stage([a for a in args if a != '--foreground'])
        finally:
            with suppress(OSError):
                pidfile.unlink(missing_ok=True)
    return wallpaper_cmd('apply', world)


def _format_ipc_response(resp: dict) -> str:
    return ' '.join(f'{key}={value}' for key, value in resp.items())


def _report_ipc(result, target, *, raw=False, prefix='lull ctl'):
    if result.status == 'ok':
        print(json.dumps(result.data, ensure_ascii=False) if raw else _format_ipc_response(result.data))
        return 0
    if result.status == 'rejected':
        detail = json.dumps(result.data, ensure_ascii=False) if raw else f'{prefix}: {result.error}'
        print(detail, file=sys.stderr)
        return 2
    if result.status == 'not_running':
        print(f'{prefix}: {target} is not running', file=sys.stderr)
        return 3
    if result.status == 'timeout':
        print(f'{prefix}: IPC timed out while {target} was busy (request may still be pending)', file=sys.stderr)
        return 4
    print(f'{prefix}: IPC protocol error: {result.error}', file=sys.stderr)
    return 5


def ctl_cmd(args) -> int:
    parser = argparse.ArgumentParser(prog='lull ctl')
    target_grp = parser.add_mutually_exclusive_group()
    target_grp.add_argument('--ambient', action='store_true', help='Target lull-ambient.sock instead of lull-stage.sock')
    target_grp.add_argument('--wallpaper', action='store_true', help='Target lull-wallpaper.sock instead of lull-stage.sock')
    parser.add_argument('--json', action='store_true', help='Print raw JSON response')
    parser.add_argument('--timeout', type=float, default=3.0, help='Reply timeout in seconds')
    parser.add_argument('command', nargs='+', help='IPC command to send')
    options = parser.parse_intermixed_args(args)
    if not math.isfinite(options.timeout) or options.timeout <= 0:
        parser.error('--timeout must be a positive finite number')
    path = ipc_socket_path('lull-wallpaper.sock') if options.wallpaper else None
    target = 'ambient daemon' if options.ambient else ('wallpaper' if options.wallpaper else 'stage')
    result = stage_ipc_detailed(' '.join(options.command), socket_path=path,
                                timeout=options.timeout, ambient=options.ambient)
    return _report_ipc(result, target, raw=options.json)


def ambient_cmd(args) -> int:
    parser = argparse.ArgumentParser(prog='lull --ambient')
    parser.add_argument('--preset', help='Primary ambient soundscape preset')
    parser.add_argument('--layer2', help='Secondary ambient sound bed')
    parser.add_argument('--volume', type=float, help='Master ambient volume (0.0-1.0)')
    parser.add_argument('--muted', '--no-sound', action='store_true', help='Mute ambient playback')
    parser.add_argument('--foreground', action='store_true', help='Run in the foreground instead of detaching')
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--stop', action='store_true', help='Stop running ambient audio daemon')
    group.add_argument('--status', action='store_true', help='Query ambient audio daemon status')
    group.add_argument('--toggle', action='store_true', help='Toggle ambient audio daemon on or off')
    options = parser.parse_args(args)

    if options.toggle:
        result = stage_ipc_detailed('status', ambient=True)
        if result.status == 'ok':
            stopped = stage_ipc_detailed('quit', ambient=True)
            if stopped.status in ('ok', 'not_running'):
                print('lull ambient: stopped')
                return 0
            return _report_ipc(stopped, 'ambient daemon', prefix='lull ambient')
        if result.status != 'not_running':
            return _report_ipc(result, 'ambient daemon', prefix='lull ambient')
        # Fall through to start ambient daemon

    if options.stop or options.status:
        result = stage_ipc_detailed('quit' if options.stop else 'status', ambient=True)
        if options.stop and result.status in ('ok', 'not_running'):
            return 0
        return _report_ipc(result, 'ambient daemon', prefix='lull ambient')

    config = _settings_path()
    updates = {}
    commands = {}
    if options.preset is not None:
        updates['sound_preset'] = normalize_sound_preset(options.preset, allow_auto=True)
        commands['sound_preset'] = f"preset {updates['sound_preset']}"
    if options.layer2 is not None:
        updates['sound_layer2'] = normalize_sound_preset(options.layer2, allow_none=True)
        commands['sound_layer2'] = f"layer2 {updates['sound_layer2']}"
    if options.volume is not None:
        if not math.isfinite(options.volume):
            parser.error('--volume must be finite')
        updates['sound_volume'] = max(0.0, min(1.0, options.volume))
        commands['sound_volume'] = f"volume {updates['sound_volume']}"
    if options.muted or options.preset is not None or options.layer2 is not None or not config.exists():
        updates['sound_enabled'] = not options.muted
        commands['sound_enabled'] = 'sound off' if options.muted else 'sound on'

    result = stage_ipc_detailed('status', ambient=True)
    if result.status == 'ok':
        for key, command in commands.items():
            changed = stage_ipc_detailed(command, ambient=True)
            if changed.status != 'ok':
                return _report_ipc(changed, 'ambient daemon', prefix='lull ambient')
            save_studio_settings({key: updates[key]})
        return 0
    if result.status != 'not_running':
        return _report_ipc(result, 'ambient daemon', prefix='lull ambient')

    if updates:
        save_studio_settings(updates)
    settings = load_studio_settings()
    binary = ensure_engine_built(ROOT)
    command = [str(binary), '--ambient', '--worlds-dir', str((ROOT / 'worlds').resolve()),
               *_sound_args(settings)]
    if options.foreground:
        return subprocess.run(command).returncode
    subprocess.Popen(
        command,
        start_new_session=True,
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    return 0


def _try_single_instance(args) -> int | None:
    disallowed = ('--saver', '--wallpaper', '--headless', '--new', '--windowed', '--export-png', '--export-mp4')
    if any(flag in args for flag in disallowed):
        return None
    parser = argparse.ArgumentParser(add_help=False, allow_abbrev=False)
    parser.add_argument('--world', '--scene')
    parser.add_argument('--studio', '--gallery', action='store_true')
    parser.add_argument('--tour', action='store_true')
    options, _ = parser.parse_known_args(args)
    if not options.world and not options.studio and not options.tour and args:
        return None
    result = stage_ipc_detailed('status')
    if result.status == 'not_running':
        return None
    if result.status != 'ok':
        return _report_ipc(result, 'stage', prefix='lull')
    if result.data.get('mode') != 'studio':
        return None
    commands = ['raise']
    if options.world:
        commands.append(f'world {options.world}')
    if options.studio:
        commands.append('gallery open')
    if options.tour:
        commands.append('tour open')
    for command in commands:
        result = stage_ipc_detailed(command)
        if result.status != 'ok':
            return _report_ipc(result, 'stage', prefix='lull')
    return 0


def diagnostics_cmd(args) -> int:
    from .diagnostics import collect_diagnostics, copy_to_clipboard, save_diagnostics

    parser = argparse.ArgumentParser(prog='lull diagnostics')
    parser.add_argument('--copy', action='store_true', help='Copy report to system clipboard')
    parser.add_argument('--save', action='store_true', help='Save report to ~/.cache/lull/lull-diagnostics.txt')
    parser.add_argument('--json', action='store_true', help='Format report as JSON')
    options = parser.parse_args(args)

    report = collect_diagnostics(as_json=options.json)
    print(report, end='' if report.endswith('\n') else '\n')
    if options.save:
        saved = save_diagnostics(report)
        print(f'Saved diagnostics to {saved}', file=sys.stderr)
    if options.copy:
        ok, detail = copy_to_clipboard(report)
        if ok:
            print(f'Copied diagnostics to clipboard ({detail})', file=sys.stderr)
        else:
            print(f'Could not copy diagnostics to clipboard: {detail}', file=sys.stderr)
            if not options.save:
                return 1
    return 0


def playlist_cmd(args) -> int:
    parser = argparse.ArgumentParser(prog='lull playlist')
    parser.add_argument('action', choices=('list', 'show', 'set'), nargs='?', default='show')
    parser.add_argument('name', nargs='?', default=None)
    options = parser.parse_args(args)

    if options.action == 'list':
        current = load_settings()['playlist']
        for name in VALID_PLAYLISTS:
            marker = '*' if name == current else ' '
            print(f'{marker} {name}')
        return 0
    if options.action == 'show':
        print(load_settings()['playlist'])
        return 0
    if not options.name or options.name not in VALID_PLAYLISTS:
        raise ValueError(f'Unknown playlist {options.name!r}; valid: {", ".join(VALID_PLAYLISTS)}')
    save_studio_settings({'playlist': options.name})
    send_ipc(f'playlist {options.name}', 'lull-stage.sock')
    send_ipc(f'playlist {options.name}', 'lull-wallpaper.sock')
    print(f'lull playlist: {options.name}')
    return 0


def favorites_cmd(args) -> int:
    parser = argparse.ArgumentParser(prog='lull favorites')
    parser.add_argument('action', choices=('list', 'add', 'remove'), nargs='?', default='list')
    parser.add_argument('world', nargs='?', default=None)
    options = parser.parse_args(args)

    settings = load_settings()
    favs = list(settings.get('favorites') or [])
    if options.action == 'list':
        for wid in favs:
            print(wid)
        return 0
    if not options.world:
        parser.error(f'{options.action} requires a world ID')
    wid = options.world.strip()
    if options.action == 'add':
        if wid not in favs:
            favs.append(wid)
            save_studio_settings({'favorites': favs})
            send_ipc(f'favorites {",".join(favs)}', 'lull-stage.sock')
        print(f'lull favorites: added {wid} ({len(favs)} total)')
        return 0
    # remove
    if wid in favs:
        favs = [item for item in favs if item != wid]
        save_studio_settings({'favorites': favs})
        send_ipc(f'favorites {",".join(favs)}', 'lull-stage.sock')
    print(f'lull favorites: removed {wid} ({len(favs)} total)')
    return 0


def rotate_cmd(args) -> int:
    parser = argparse.ArgumentParser(prog='lull rotate')
    parser.add_argument('value', choices=('off', '5', '10', '20', '30', 'now'), nargs='?', default='now')
    options = parser.parse_args(args)

    if options.value == 'now':
        res = stage_ipc_detailed('next')
        if res.status == 'ok':
            print('lull rotate: advanced to next world')
            return 0
        return _report_ipc(res, 'stage', prefix='lull rotate')
    minutes = 0 if options.value == 'off' else int(options.value)
    save_studio_settings({'minutes': minutes})
    send_ipc(f'minutes {minutes}', 'lull-stage.sock')
    send_ipc(f'minutes {minutes}', 'lull-wallpaper.sock')
    label = 'off' if minutes == 0 else f'every {minutes}m'
    print(f'lull rotate: {label}')
    return 0


def _lull_idle_bin() -> str:
    candidate = COMMANDS / 'lull-idle'
    if candidate.is_file():
        return str(candidate)
    local = ROOT / 'lull-idle'
    if local.is_file():
        return str(local)
    return 'lull-idle'


def snooze_cmd(args) -> int:
    parser = argparse.ArgumentParser(prog='lull snooze')
    parser.add_argument('value', choices=('30', '60', '120', 'forever', 'off', 'status'), nargs='?', default='60')
    options = parser.parse_args(args)

    cmd = [_lull_idle_bin()]
    if options.value == 'status':
        cmd.append('--status')
    elif options.value == 'off':
        cmd.append('--resume')
    elif options.value == 'forever':
        cmd.extend(('--pause', 'forever'))
    else:
        cmd.extend(('--pause', options.value))
    return subprocess.run(cmd, check=False).returncode


def reset_cmd(args) -> int:
    parser = argparse.ArgumentParser(prog='lull reset')
    parser.add_argument('--yes', '-y', action='store_true', help='Confirm resetting preferences without prompting')
    options = parser.parse_args(args)

    if not options.yes:
        if sys.stdin.isatty():
            try:
                reply = input('Reset Lull studio.toml and clear world_params.toml? [y/N] ').strip().lower()
            except EOFError:
                reply = ''
            if reply not in ('y', 'yes'):
                print('lull reset: cancelled')
                return 0
        else:
            print('lull reset: re-run with --yes to confirm resetting preferences', file=sys.stderr)
            return 1

    target = reset_studio_settings()
    send_ipc('reload', 'lull-stage.sock')
    print(f'lull reset: restored defaults in {target} (custom worlds preserved)')
    return 0


def main(argv=None):
    args = list(sys.argv[1:] if argv is None else argv)
    parser = argparse.ArgumentParser(
        prog='lull', usage='%(prog)s [--studio | --saver | --windowed] [--world NAME] [options]',
        description='Lull — Living Canvas: launch the native OpenGL 4.6 ambient stage and studio.',
        epilog=('Stage options include --focus MINUTES, --clock, --sound, --fps FPS, '
                '--minutes MINUTES and --order ORDER. See also lull export --help, '
                'lull wallpaper --help, lull lock-sync --help, lull ctl --help, '
                'lull --ambient --help, and lull shortcuts --help.'),
    )
    action = args[0] if args else ''
    try:
        if action == '--live-bridge':
            parser.parse_args(args[1:])
            live_bridge_loop()
            return 0
        if action == '--warm-cache':
            warm = argparse.ArgumentParser(prog='lull --warm-cache')
            warm.add_argument('--worlds-dir', type=Path, default=ROOT / 'worlds')
            wopts = warm.parse_args(args[1:])
            return warm_cache_sync(wopts.worlds_dir)
        if action == 'ctl':
            return ctl_cmd(args[1:])
        if action in ('--ambient', 'ambient'):
            return ambient_cmd(args[1:])
        if action == 'export':
            export = argparse.ArgumentParser(prog='lull export')
            export.add_argument('world', nargs='?')
            export.add_argument('output', type=Path, nargs='?')
            export.add_argument('--world', dest='named_world')
            export.add_argument('--out', type=Path)
            export.add_argument('--res', '--size', dest='resolution', metavar='WxH')
            export.add_argument('--mode', choices=('png', '4k', 'mp4'))
            export.add_argument('--seconds', '--duration', type=float)
            export.add_argument('--fps', type=int, default=60)
            options = export.parse_intermixed_args(args[1:])
            if options.named_world and options.world and options.output:
                export.error('Too many positional arguments with --world')
            world = options.named_world or options.world
            if not world or world in ('.', '..') or Path(world).name != world:
                export.error('Provide a valid world ID as a positional argument or with --world')
            out_path = options.out or options.output
            if out_path is None and options.named_world and options.world:
                out_path = Path(options.world)
            wants_video = options.seconds is not None or (out_path and out_path.suffix.lower() == '.mp4')
            mode = options.mode or ('mp4' if wants_video else 'png')
            if out_path is None:
                ts = time.strftime('%Y%m%d_%H%M%S')
                suffix = 'mp4' if mode == 'mp4' else 'png'
                out_path = Path.home() / 'Pictures' / 'lull' / f'{world}_{ts}.{suffix}'
            seconds = 15.0 if options.seconds is None else options.seconds
            return export_world(world, out_path, mode, seconds, options.fps,
                                resolution=options.resolution)
        if action == 'wallpaper':
            wallpaper = argparse.ArgumentParser(prog='lull wallpaper')
            wallpaper.add_argument(
                'action',
                choices=('install', 'remove', 'status', 'diagnose', 'apply', 'start', 'restore', 'stop', 'toggle'),
                nargs='?',
                default='status',
            )
            wallpaper.add_argument('world', nargs='?', default=None)
            options = wallpaper.parse_args(args[1:])
            return wallpaper_cmd(options.action, options.world)
        if action == 'diagnostics':
            return diagnostics_cmd(args[1:])
        if action == 'update':
            from .updater import cli as updater_cli
            return updater_cli(args[1:])
        if action == 'playlist':
            return playlist_cmd(args[1:])
        if action == 'favorites':
            return favorites_cmd(args[1:])
        if action == 'rotate':
            return rotate_cmd(args[1:])
        if action == 'snooze':
            return snooze_cmd(args[1:])
        if action == 'reset':
            return reset_cmd(args[1:])
        if action == 'lock-sync':
            from .lock_sync import lock_sync_cmd
            ls = argparse.ArgumentParser(prog='lull lock-sync')
            ls.add_argument('action', choices=('apply', 'restore', 'status'), nargs='?', default='status')
            ls.add_argument('world', nargs='?', default=None)
            options = ls.parse_args(args[1:])
            return lock_sync_cmd(options.action, options.world)
        if action == 'shortcuts':
            from .hardware import shortcuts_cmd
            sc = argparse.ArgumentParser(prog='lull shortcuts')
            sc.add_argument('action', choices=('install', 'remove', 'status'), nargs='?', default='status')
            options = sc.parse_args(args[1:])
            return shortcuts_cmd(options.action)
        if action == 'ambilight':
            from .ambilight import cli as ambilight_cli
            return ambilight_cli(args[1:])
        if '--wallpaper' in args:
            return _run_native_wallpaper(args)
        if '-h' in args or '--help' in args:
            parser.print_help()
            return 0
        existing = _try_single_instance(args)
        if existing is not None:
            return existing
        if (
            '--studio' in args
            and '--legacy-studio' not in args
            and '--saver' not in args
            and '--headless-capture' not in args
            and '--gen-thumbs' not in args
        ):
            rc = _try_launch_qt_studio(args)
            if rc is not None:
                return rc
            rc = _try_launch_gtk_studio(args)
            if rc is not None:
                return rc
        return launch_stage([a for a in args if a != '--legacy-studio'])
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f'lull: {exc}', file=sys.stderr)
        return 1


def cli(argv=None):
    watched = (signal.SIGHUP, signal.SIGINT, signal.SIGTERM)
    previous = {sig: signal.signal(sig, _exit_on_signal) for sig in watched}
    try:
        return main(argv)
    finally:
        for sig, handler in previous.items():
            signal.signal(sig, handler)


if __name__ == '__main__':
    raise SystemExit(cli())
