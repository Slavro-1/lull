"""Physical room & keyboard Ambilight daemon for Lull (Living Canvas)."""
from __future__ import annotations

import argparse
import colorsys
from contextlib import suppress
import json
import os
from pathlib import Path
import socket
import struct
from threading import Event
import time
import tomllib
from urllib.error import URLError
from urllib.request import Request, urlopen

ZONE_COUNT = 8
DEFAULT_ALPHA = 0.25
TICK_SECONDS = 0.1
BACKOFF_SECONDS = 30.0
OPENRGB_MAGIC = b'ORGB'
OPENRGB_PROTO_VERSION = 3
OPENRGB_PKT_CONTROLLER_COUNT = 0
OPENRGB_PKT_CONTROLLER_DATA = 1
OPENRGB_PKT_SET_CLIENT_NAME = 40
OPENRGB_PKT_PROTO_VERSION = 50
OPENRGB_PKT_UPDATE_LEDS = 1050

DEFAULT_CONFIG = {
    'openrgb_host': '127.0.0.1',
    'openrgb_port': 6742,
    'yeelight_hosts': [],
    'hue_bridge': '',
    'hue_user': '',
    'hue_lights': [],
    'kbd_sysfs': True,
}


def _xdg_config_dir() -> Path:
    base = Path(os.environ.get('XDG_CONFIG_HOME', ''))
    return (base if base.is_absolute() else Path.home() / '.config') / 'lull'


def _runtime_state_path() -> Path:
    runtime = os.environ.get('XDG_RUNTIME_DIR', '')
    base = Path(runtime) if runtime and Path(runtime).is_absolute() else Path('/tmp')
    return base / 'lull-ambilight.json'


def load_config(path: Path | None = None) -> dict:
    """Load optional ~/.config/lull/ambilight.toml with safe defaults."""
    cfg = {
        'openrgb_host': DEFAULT_CONFIG['openrgb_host'],
        'openrgb_port': DEFAULT_CONFIG['openrgb_port'],
        'yeelight_hosts': list(DEFAULT_CONFIG['yeelight_hosts']),
        'hue_bridge': DEFAULT_CONFIG['hue_bridge'],
        'hue_user': DEFAULT_CONFIG['hue_user'],
        'hue_lights': list(DEFAULT_CONFIG['hue_lights']),
        'kbd_sysfs': DEFAULT_CONFIG['kbd_sysfs'],
    }
    target = path or (_xdg_config_dir() / 'ambilight.toml')
    try:
        with target.open('rb') as stream:
            data = tomllib.load(stream)
    except (OSError, ValueError, RecursionError):
        return cfg

    if isinstance(data.get('openrgb_host'), str):
        cfg['openrgb_host'] = data['openrgb_host']
    if type(data.get('openrgb_port')) is int and 1 <= data['openrgb_port'] <= 65535:
        cfg['openrgb_port'] = data['openrgb_port']
    if isinstance(data.get('yeelight_hosts'), list):
        cfg['yeelight_hosts'] = [str(h) for h in data['yeelight_hosts'] if str(h).strip()]
    if isinstance(data.get('hue_bridge'), str):
        cfg['hue_bridge'] = data['hue_bridge'].strip()
    if isinstance(data.get('hue_user'), str):
        cfg['hue_user'] = data['hue_user'].strip()
    if isinstance(data.get('hue_lights'), list):
        cfg['hue_lights'] = [str(l) for l in data['hue_lights'] if str(l).strip()]
    if type(data.get('kbd_sysfs')) is bool:
        cfg['kbd_sysfs'] = data['kbd_sysfs']
    return cfg


def _clamp01(value: float) -> float:
    return 0.0 if value <= 0.0 else (1.0 if value >= 1.0 else float(value))


def normalize_zones(raw_zones) -> list[list[float]]:
    """Normalize arbitrary zone input into 8 [r, g, b] floats in [0, 1]."""
    if not isinstance(raw_zones, list) or not raw_zones:
        return [[0.0, 0.0, 0.0] for _ in range(ZONE_COUNT)]
    parsed: list[list[float]] = []
    for item in raw_zones:
        if isinstance(item, (list, tuple)) and len(item) >= 3:
            try:
                parsed.append([_clamp01(float(item[0])), _clamp01(float(item[1])), _clamp01(float(item[2]))])
            except (TypeError, ValueError):
                parsed.append([0.0, 0.0, 0.0])
    if not parsed:
        return [[0.0, 0.0, 0.0] for _ in range(ZONE_COUNT)]
    return [list(parsed[i % len(parsed)]) for i in range(ZONE_COUNT)]


def read_ambilight_frame(path: Path | None = None) -> tuple[str, list[list[float]]] | None:
    """Read ${XDG_RUNTIME_DIR:-/tmp}/lull-ambilight.json if present and valid."""
    target = path or _runtime_state_path()
    try:
        payload = json.loads(target.read_text(encoding='utf-8'))
    except (OSError, ValueError, TypeError):
        return None
    if not isinstance(payload, dict) or 'zones' not in payload:
        return None
    world = str(payload.get('world', ''))
    return world, normalize_zones(payload.get('zones'))


def damp_zones(current: list[list[float]], target: list[list[float]], alpha: float = DEFAULT_ALPHA) -> list[list[float]]:
    """Apply smooth exponential damping across 8 RGB zones."""
    a = _clamp01(alpha)
    out: list[list[float]] = []
    for cur_rgb, tgt_rgb in zip(current, target):
        out.append([
            _clamp01(cur_rgb[0] + a * (tgt_rgb[0] - cur_rgb[0])),
            _clamp01(cur_rgb[1] + a * (tgt_rgb[1] - cur_rgb[1])),
            _clamp01(cur_rgb[2] + a * (tgt_rgb[2] - cur_rgb[2])),
        ])
    return out


def _zones_average_rgb(zones: list[list[float]]) -> tuple[int, int, int]:
    n = max(1, len(zones))
    r = sum(z[0] for z in zones) / n
    g = sum(z[1] for z in zones) / n
    b = sum(z[2] for z in zones) / n
    return (
        max(0, min(255, round(r * 255))),
        max(0, min(255, round(g * 255))),
        max(0, min(255, round(b * 255))),
    )


def _recv_exact(sock: socket.socket, n: int) -> bytes:
    buf = bytearray()
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise EOFError('unexpected EOF from socket')
        buf.extend(chunk)
    return bytes(buf)


def _skip_string(buf: bytes, offset: int) -> int:
    if offset + 2 > len(buf):
        raise ValueError('truncated string length')
    length = struct.unpack_from('<H', buf, offset)[0]
    offset += 2 + length
    if offset > len(buf):
        raise ValueError('truncated string body')
    return offset


def _parse_openrgb_led_count(payload: bytes) -> int:
    """Extract num_colors from OpenRGB SDK v3 ControllerData payload."""
    try:
        offset = 8  # data_size (u32) + controller_type (i32)
        for _ in range(6):  # name, vendor, description, version, serial, location
            offset = _skip_string(payload, offset)
        num_modes = struct.unpack_from('<H', payload, offset)[0]
        offset += 2 + 4  # num_modes (u16) + active_mode (i32)
        for _ in range(num_modes):
            offset = _skip_string(payload, offset)  # mode name
            # value(i32), flags(u32), speed_min(u32), speed_max(u32),
            # brightness_min(u32), brightness_max(u32), colors_min(u32), colors_max(u32),
            # speed(u32), brightness(u32), direction(u32), color_mode(u32) -> 12 * 4 = 48 bytes
            offset += 48
            num_mode_colors = struct.unpack_from('<H', payload, offset)[0]
            offset += 2 + num_mode_colors * 4
        num_zones = struct.unpack_from('<H', payload, offset)[0]
        offset += 2
        for _ in range(num_zones):
            offset = _skip_string(payload, offset)  # zone name
            # type(i32), leds_min(u32), leds_max(u32), leds_count(u32), matrix_len(u16)
            offset += 16
            matrix_len = struct.unpack_from('<H', payload, offset)[0]
            offset += 2 + matrix_len
        num_leds = struct.unpack_from('<H', payload, offset)[0]
        offset += 2
        for _ in range(num_leds):
            offset = _skip_string(payload, offset)  # led name
            offset += 4  # led value (u32)
        num_colors = struct.unpack_from('<H', payload, offset)[0]
        return max(1, min(1024, num_colors))
    except (struct.error, ValueError, IndexError):
        return ZONE_COUNT


class OpenRGBClient:
    """Lightweight pure-socket OpenRGB SDK v3 client with silent 30s backoff."""

    def __init__(self, host: str = '127.0.0.1', port: int = 6742):
        self.host = host
        self.port = port
        self._sock: socket.socket | None = None
        self._led_counts: list[int] = []
        self._backoff_until = 0.0

    def close(self) -> None:
        if self._sock is not None:
            with suppress(OSError):
                self._sock.close()
            self._sock = None
        self._led_counts = []

    def _send_packet(self, dev_idx: int, pkt_id: int, data: bytes = b'') -> None:
        assert self._sock is not None
        header = struct.pack('<4sIII', OPENRGB_MAGIC, dev_idx, pkt_id, len(data))
        self._sock.sendall(header + data)

    def _recv_packet(self) -> tuple[int, int, bytes]:
        assert self._sock is not None
        header = _recv_exact(self._sock, 16)
        magic, dev_idx, pkt_id, size = struct.unpack('<4sIII', header)
        if magic != OPENRGB_MAGIC:
            raise ValueError('invalid OpenRGB magic')
        payload = _recv_exact(self._sock, size) if size else b''
        return dev_idx, pkt_id, payload

    def _ensure_connected(self, now: float) -> bool:
        if self._sock is not None:
            return True
        if now < self._backoff_until or not self.host:
            return False
        try:
            sock = socket.create_connection((self.host, self.port), timeout=0.8)
            sock.settimeout(0.8)
            self._sock = sock
            self._send_packet(0, OPENRGB_PKT_PROTO_VERSION, struct.pack('<I', OPENRGB_PROTO_VERSION))
            with suppress(OSError, EOFError, ValueError):
                self._recv_packet()
            self._send_packet(0, OPENRGB_PKT_SET_CLIENT_NAME, b'lull-ambilight\x00')
            self._send_packet(0, OPENRGB_PKT_CONTROLLER_COUNT)
            _, _, count_payload = self._recv_packet()
            count = struct.unpack('<I', count_payload[:4])[0] if len(count_payload) >= 4 else 0
            self._led_counts = []
            for dev_idx in range(min(count, 32)):
                self._send_packet(dev_idx, OPENRGB_PKT_CONTROLLER_DATA, struct.pack('<I', OPENRGB_PROTO_VERSION))
                _, _, data_payload = self._recv_packet()
                self._led_counts.append(_parse_openrgb_led_count(data_payload))
            return True
        except (OSError, EOFError, ValueError, struct.error):
            self.close()
            self._backoff_until = now + BACKOFF_SECONDS
            return False

    def update(self, zones: list[list[float]], now: float | None = None) -> bool:
        ts = time.monotonic() if now is None else now
        if not self._ensure_connected(ts):
            return False
        try:
            for dev_idx, led_count in enumerate(self._led_counts):
                body = bytearray(struct.pack('<IH', 2 + 4 * led_count, led_count))
                for i in range(led_count):
                    zr, zg, zb = zones[(i * len(zones)) // led_count]
                    body.extend(struct.pack(
                        '<BBBB',
                        max(0, min(255, round(zr * 255))),
                        max(0, min(255, round(zg * 255))),
                        max(0, min(255, round(zb * 255))),
                        0,
                    ))
                self._send_packet(dev_idx, OPENRGB_PKT_UPDATE_LEDS, bytes(body))
            return True
        except (OSError, ValueError):
            self.close()
            self._backoff_until = ts + BACKOFF_SECONDS
            return False


class YeelightClient:
    """Lightweight Yeelight LAN TCP set_rgb sender."""

    def __init__(self, hosts: list[str]):
        self.hosts = list(hosts)
        self._backoff_until: dict[str, float] = {}

    def update(self, zones: list[list[float]], now: float | None = None) -> int:
        if not self.hosts:
            return 0
        ts = time.monotonic() if now is None else now
        r, g, b = _zones_average_rgb(zones)
        rgb_int = max(1, (r << 16) | (g << 8) | b)
        cmd = (json.dumps({'id': 1, 'method': 'set_rgb', 'params': [rgb_int, 'smooth', 150]}) + '\r\n').encode('ascii')
        sent = 0
        for entry in self.hosts:
            if ts < self._backoff_until.get(entry, 0.0):
                continue
            host, _, port_str = entry.partition(':')
            port = int(port_str) if port_str.isdigit() else 55443
            try:
                with socket.create_connection((host, port), timeout=0.5) as sock:
                    sock.sendall(cmd)
                sent += 1
            except OSError:
                self._backoff_until[entry] = ts + BACKOFF_SECONDS
        return sent


class HueClient:
    """Lightweight Philips Hue LAN HTTP PUT sender."""

    def __init__(self, bridge: str, user: str, lights: list[str]):
        self.bridge = bridge.strip()
        self.user = user.strip()
        self.lights = list(lights)
        self._backoff_until = 0.0

    def update(self, zones: list[list[float]], now: float | None = None) -> int:
        if not (self.bridge and self.user and self.lights):
            return 0
        ts = time.monotonic() if now is None else now
        if ts < self._backoff_until:
            return 0
        r, g, b = _zones_average_rgb(zones)
        h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
        payload = json.dumps({
            'on': True,
            'bri': max(1, min(254, round(v * 254))),
            'hue': max(0, min(65535, round(h * 65535))),
            'sat': max(0, min(254, round(s * 254))),
            'transitiontime': 2,
        }).encode('utf-8')
        sent = 0
        for light_id in self.lights:
            url = f'http://{self.bridge}/api/{self.user}/lights/{light_id}/state'
            req = Request(url, data=payload, method='PUT', headers={'Content-Type': 'application/json'})
            try:
                with urlopen(req, timeout=0.5):
                    pass
                sent += 1
            except (OSError, URLError):
                self._backoff_until = ts + BACKOFF_SECONDS
                break
        return sent


def update_kbd_sysfs(zones: list[list[float]], leds_root: Path | None = None) -> int:
    """Update writable /sys/class/leds/*kbd_backlight* sysfs nodes."""
    root = leds_root or Path('/sys/class/leds')
    if not root.is_dir():
        return 0
    r, g, b = _zones_average_rgb(zones)
    luma = (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255.0
    updated = 0
    for led_dir in sorted(root.glob('*kbd_backlight*')):
        brightness_path = led_dir / 'brightness'
        max_path = led_dir / 'max_brightness'
        multi_path = led_dir / 'multi_intensity'
        try:
            max_val = int(max_path.read_text().strip()) if max_path.is_file() else 255
        except (OSError, ValueError):
            max_val = 255
        if multi_path.is_file() and os.access(multi_path, os.W_OK):
            with suppress(OSError):
                scale = max(1, max_val) / 255.0
                multi_path.write_text(f'{round(r * scale)} {round(g * scale)} {round(b * scale)}\n')
                updated += 1
        elif brightness_path.is_file() and os.access(brightness_path, os.W_OK):
            with suppress(OSError):
                brightness_path.write_text(f'{max(0, min(max_val, round(luma * max_val)))}\n')
                updated += 1
    return updated


def run_ambilight_loop(stop_event: Event | None = None, config_path: Path | None = None,
                       state_path: Path | None = None) -> None:
    """Poll lull-ambilight.json at ~10 Hz, damp zones (alpha=0.25), and drive configured backends."""
    stop = stop_event if stop_event is not None else Event()
    cfg = load_config(config_path)
    openrgb = OpenRGBClient(cfg['openrgb_host'], cfg['openrgb_port'])
    yeelight = YeelightClient(cfg['yeelight_hosts'])
    hue = HueClient(cfg['hue_bridge'], cfg['hue_user'], cfg['hue_lights'])
    current = [[0.0, 0.0, 0.0] for _ in range(ZONE_COUNT)]

    try:
        while not stop.is_set():
            frame = read_ambilight_frame(state_path)
            if frame is not None:
                _, target = frame
                current = damp_zones(current, target, alpha=DEFAULT_ALPHA)
                now = time.monotonic()
                openrgb.update(current, now=now)
                yeelight.update(current, now=now)
                hue.update(current, now=now)
                if cfg['kbd_sysfs']:
                    update_kbd_sysfs(current)
            stop.wait(TICK_SECONDS)
    finally:
        openrgb.close()


def cli(argv=None) -> int:
    parser = argparse.ArgumentParser(
        prog='lull ambilight',
        description='Physical room & keyboard Ambilight daemon for Lull (Living Canvas).',
    )
    parser.add_argument('--once', action='store_true', help='Process one frame and exit')
    parser.parse_args(argv)
    if '--once' in (argv or []):
        frame = read_ambilight_frame()
        if frame is None:
            return 0
        cfg = load_config()
        _, zones = frame
        openrgb = OpenRGBClient(cfg['openrgb_host'], cfg['openrgb_port'])
        try:
            openrgb.update(zones)
        finally:
            openrgb.close()
        YeelightClient(cfg['yeelight_hosts']).update(zones)
        HueClient(cfg['hue_bridge'], cfg['hue_user'], cfg['hue_lights']).update(zones)
        if cfg['kbd_sysfs']:
            update_kbd_sysfs(zones)
        return 0
    try:
        run_ambilight_loop()
    except KeyboardInterrupt:
        return 0
    return 0


if __name__ == '__main__':
    raise SystemExit(cli())
