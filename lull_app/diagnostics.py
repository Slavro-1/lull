"""1-click scrubbed diagnostic report generator for Lull (stdlib only)."""
from __future__ import annotations

from contextlib import suppress
import getpass
import json
import os
from pathlib import Path
import platform
import re
import shutil
import socket
import subprocess
import tempfile

from .config_store import ipc_socket_path, stage_ipc_detailed, studio_config_path
from . import settings as _idle_settings
from .version import VERSION

_IPV4_RE = re.compile(r'\b(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)\b')
_IPV6_RE = re.compile(
    r'(?<![0-9A-Fa-f:])'
    r'(?:'
    r'(?:[0-9A-Fa-f]{1,4}:){7}[0-9A-Fa-f]{1,4}'
    r'|(?:[0-9A-Fa-f]{1,4}:){1,7}:'
    r'|(?:[0-9A-Fa-f]{1,4}:){1,6}:[0-9A-Fa-f]{1,4}'
    r'|(?:[0-9A-Fa-f]{1,4}:){1,5}(?::[0-9A-Fa-f]{1,4}){1,2}'
    r'|(?:[0-9A-Fa-f]{1,4}:){1,4}(?::[0-9A-Fa-f]{1,4}){1,3}'
    r'|(?:[0-9A-Fa-f]{1,4}:){1,3}(?::[0-9A-Fa-f]{1,4}){1,4}'
    r'|(?:[0-9A-Fa-f]{1,4}:){1,2}(?::[0-9A-Fa-f]{1,4}){1,5}'
    r'|[0-9A-Fa-f]{1,4}:(?::[0-9A-Fa-f]{1,4}){1,6}'
    r'|:(?:(?::[0-9A-Fa-f]{1,4}){1,7}|:)'
    r')'
    r'(?:%[0-9A-Za-z_.-]+)?'
    r'(?![0-9A-Fa-f:])'
)
_WEATHER_CITY_RE = re.compile(r'(?im)^(\s*weather_city\s*=\s*)(?:"[^"]*"|\'[^\']*\'|[^\r\n#]+)')
_LAT_LON_RE = re.compile(r'(?im)^(\s*(?:lat|lon)\s*=\s*)([^\r\n#]+)')
_SECRET_ASSIGN_RE = re.compile(
    r'(?im)(\b[A-Za-z0-9_.-]*(?:token|api_?key|password|passwd|secret)[A-Za-z0-9_.-]*\s*[:=]\s*)'
    r'(?:"[^"]*"|\'[^\']*\'|[^\s,#;]+)'
)


def _cache_dir() -> Path:
    base = Path(os.environ.get('XDG_CACHE_HOME', ''))
    return (base if base.is_absolute() else Path.home() / '.cache') / 'lull'


def _replace_ipv4(match: re.Match[str]) -> str:
    ip = match.group(0)
    if ip.startswith('127.') or ip == '0.0.0.0':
        return ip
    return '<ip>'


def _replace_ipv6(match: re.Match[str]) -> str:
    ip = match.group(0)
    if ip in ('::1', '::'):
        return ip
    # Avoid redacting simple HH:MM:SS timestamps or version-like fragments without hex colons
    if ip.count(':') < 2:
        return ip
    return '<ip>'


def scrub_text(text: str) -> str:
    """Redact home path, username, hostname, IPs, coordinates, city, and secret assignments."""
    if not text:
        return ''
    out = str(text)

    # 1. Config/secret key-value redaction first (before generic tokens might partially alter values)
    out = _WEATHER_CITY_RE.sub(r'\1"<redacted>"', out)
    out = _LAT_LON_RE.sub(r'\1<redacted>', out)
    out = _SECRET_ASSIGN_RE.sub(r'\1<redacted>', out)

    # 2. Home directory
    home_candidates = {str(Path.home())}
    env_home = os.environ.get('HOME', '')
    if env_home:
        home_candidates.add(env_home)
    for home in sorted((h for h in home_candidates if h and h != '/'), key=len, reverse=True):
        out = out.replace(home, '~')

    # 3. IP addresses (non-loopback)
    out = _IPV4_RE.sub(_replace_ipv4, out)
    out = _IPV6_RE.sub(_replace_ipv6, out)

    # 4. Hostname
    hosts: set[str] = set()
    for getter in (socket.gethostname, platform.node):
        with suppress(OSError):
            name = getter().strip()
            if name and len(name) >= 3 and name.lower() not in ('localhost', 'none', 'unknown'):
                hosts.add(name)
                short = name.split('.', 1)[0]
                if len(short) >= 3 and short.lower() != 'localhost':
                    hosts.add(short)
    for host in sorted(hosts, key=len, reverse=True):
        out = re.sub(rf'(?<![A-Za-z0-9_-]){re.escape(host)}(?![A-Za-z0-9_-])', '<host>', out)

    # 5. Current username
    users: set[str] = set()
    with suppress(OSError, KeyError):
        u = getpass.getuser().strip()
        if u and len(u) >= 2 and u.lower() not in ('root', 'user', 'lull'):
            users.add(u)
    env_user = os.environ.get('USER', '').strip()
    if env_user and len(env_user) >= 2 and env_user.lower() not in ('root', 'user', 'lull'):
        users.add(env_user)
    for user in sorted(users, key=len, reverse=True):
        out = re.sub(rf'(?<![A-Za-z0-9_-]){re.escape(user)}(?![A-Za-z0-9_-])', '<user>', out)

    return out


def _read_os_pretty_name() -> str:
    try:
        for line in Path('/etc/os-release').read_text(encoding='utf-8', errors='replace').splitlines():
            if line.startswith('PRETTY_NAME='):
                return line.split('=', 1)[1].strip().strip('"').strip("'")
    except OSError:
        pass
    return f'{platform.system()} {platform.release()}'


def _run_probe(cmd: list[str], timeout: float = 2.0) -> str:
    exe = shutil.which(cmd[0])
    if not exe:
        return ''
    try:
        proc = subprocess.run(
            [exe, *cmd[1:]],
            capture_output=True,
            text=True,
            encoding='utf-8',
            errors='replace',
            timeout=timeout,
            check=False,
        )
        return proc.stdout if proc.returncode == 0 else ''
    except (OSError, subprocess.SubprocessError):
        return ''


def _gl_summary() -> list[str]:
    for tool in ('glxinfo', 'eglinfo'):
        raw = _run_probe([tool, '-B'])
        lines = [scrub_text(line.strip()) for line in raw.splitlines()
                 if re.search(r'(OpenGL|EGL).*(renderer|version|driver name)', line, re.I)]
        if lines:
            return list(dict.fromkeys(lines))[:16]
    return []


def _display_summary(session_type: str) -> list[str]:
    if session_type.lower() == 'wayland' or os.environ.get('WAYLAND_DISPLAY'):
        for cmd in (['wlr-randr'], ['kscreen-doctor', '-o'], ['hyprctl', 'monitors'],
                    ['swaymsg', '-t', 'get_outputs']):
            raw = _run_probe(cmd)
            if not raw:
                continue
            if cmd[0] == 'swaymsg':
                try:
                    lines = []
                    for output in json.loads(raw):
                        mode = output.get('current_mode') or {}
                        if output.get('active', True):
                            lines.append(f"{output['name']} {mode.get('width', '?')}x{mode.get('height', '?')} "
                                         f"@{mode.get('refresh', 0) / 1000:g} Hz")
                except (KeyError, ValueError, TypeError, AttributeError):
                    continue
            else:
                # Exclude EDID serials, descriptions and inactive mode lists.
                lines = []
                for line in raw.splitlines():
                    line = re.sub(r'\x1b\[[0-9;]*m', '', line)
                    name = re.match(r'^(?:Monitor |Output:\s*\d+\s+)?([\w.-]+-\d+)\b', line)
                    if name:
                        lines.append(name[1])
                    if cmd[0] == 'wlr-randr' and 'current' in line:
                        mode = re.search(r'(\d+x\d+)(?: px,? ?| )([\d.]+) Hz', line)
                    elif cmd[0] == 'kscreen-doctor':
                        mode = re.search(r'(\d+x\d+)@([\d.]+)\*', line)
                    elif cmd[0] == 'hyprctl':
                        mode = re.match(r'\s*(\d+x\d+)@([\d.]+) at ', line)
                    else:
                        mode = None
                    if mode:
                        lines.append(f'{mode[1]} @{mode[2]} Hz')
            if lines:
                return [scrub_text(line) for line in lines]
        lines = []
        for status in sorted(Path('/sys/class/drm').glob('card*-*/status')):
            with suppress(OSError):
                if status.read_text().strip() == 'connected':
                    lines.append(status.parent.name + ' connected')
        if lines:
            return lines
    if session_type.lower() == 'x11' or os.environ.get('DISPLAY'):
        raw = _run_probe(['xrandr', '--current'], timeout=2.0)
        if raw:
            lines = [line.strip() for line in raw.splitlines() if ' connected' in line]
            if lines:
                return lines
    return []


def _gpu_lines() -> list[str]:
    raw = _run_probe(['lspci'], timeout=2.0)
    if not raw:
        return []
    out = []
    for line in raw.splitlines():
        if re.search(r'\b(VGA|3D|Display)\b', line):
            out.append(line.strip())
    return out


def _ipc_summary() -> dict[str, dict]:
    summary: dict[str, dict] = {}
    for name in ('lull-stage', 'lull-wallpaper', 'lull-ambient'):
        res = stage_ipc_detailed('status', socket_path=ipc_socket_path(f'{name}.sock'), timeout=0.35)
        entry: dict = {'status': res.status}
        if res.status == 'ok' and isinstance(res.data, dict):
            entry['data'] = res.data
        elif res.error:
            entry['error'] = res.error
        summary[name] = entry
    return summary


def _idle_summary() -> dict:
    info: dict = {}
    try:
        from .idle import session as _idle_session
        from .idle.runtime import Runtime
        cfg = _idle_settings.load(quiet=True)
        kind = _idle_session.session_type()
        display = os.environ.get('WAYLAND_DISPLAY' if kind == 'wayland' else 'DISPLAY', '')
        rt = Runtime('/'.join((kind, display)))
        running = rt.holder('watcher') is not None
        indef = rt.is_paused_indefinite() if hasattr(rt, 'is_paused_indefinite') else False
        rem = rt.paused_remaining()
        state = rt.state() if running else {}
        info = {
            'enabled': bool(cfg.get('idle_enabled', False)),
            'minutes': cfg.get('idle_minutes'),
            'charging_only': bool(cfg.get('charging_only', True)),
            'watcher_running': running,
            'paused': 'indefinite' if indef else (f'{rem:.0f}s' if rem > 0 else 'no'),
            'backend': state.get('backend', 'none') if state else 'none',
            'reason': state.get('reason', '') if state else '',
        }
    except Exception as exc:
        info['error'] = str(exc)
    return info


def _read_file_text(path: Path) -> str:
    try:
        return path.read_text(encoding='utf-8', errors='replace')
    except OSError:
        return ''


def _tail_lines(path: Path, count: int = 40) -> list[str]:
    text = _read_file_text(path)
    if not text:
        return []
    return text.splitlines()[-count:]


def _scrub_data(value):
    if isinstance(value, str):
        return scrub_text(value)
    if isinstance(value, list):
        return [_scrub_data(item) for item in value]
    if isinstance(value, dict):
        return {str(k): _scrub_data(v) for k, v in value.items()}
    return value


def collect_diagnostics(as_json: bool = False) -> str:
    """Gather a privacy-scrubbed diagnostic snapshot of Lull and the host session."""
    from . import studio

    session_type = os.environ.get('XDG_SESSION_TYPE', '').strip() or (
        'wayland' if os.environ.get('WAYLAND_DISPLAY') else ('x11' if os.environ.get('DISPLAY') else 'unknown')
    )
    desktop = os.environ.get('XDG_CURRENT_DESKTOP', '').strip() or 'unknown'
    desktop_session = os.environ.get('DESKTOP_SESSION', '').strip() or 'unknown'

    cache = _cache_dir()
    studio_toml = _read_file_text(studio_config_path())
    settings_toml = _read_file_text(_idle_settings.FILE)

    logs: dict[str, list[str]] = {}
    for log_name in ('saver.err', 'idle.log'):
        tail = _tail_lines(cache / log_name, 40)
        if tail:
            logs[log_name] = tail

    report = {
        'lull_version': VERSION,
        'python_version': platform.python_version(),
        'os': _read_os_pretty_name(),
        'kernel': platform.release(),
        'session': {
            'type': session_type,
            'desktop': desktop,
            'desktop_session': desktop_session,
        },
        'displays': _display_summary(session_type),
        'opengl': _gl_summary(),
        'gpu': _gpu_lines(),
        'wallpaper_capabilities': studio.probe_wallpaper_capabilities(),
        'ipc': _ipc_summary(),
        'idle': _idle_summary(),
        'configs': {
            'studio.toml': studio_toml,
            'settings.toml': settings_toml,
        },
        'logs': logs,
    }

    if as_json:
        return scrub_text(json.dumps(_scrub_data(report), indent=2, ensure_ascii=False) + '\n')

    lines = [
        f'Lull Diagnostics (v{report["lull_version"]})',
        '=' * 48,
        f'Python:   {report["python_version"]}',
        f'OS:       {report["os"]}',
        f'Kernel:   {report["kernel"]}',
        f'Session:  type={session_type} desktop={desktop} session={desktop_session}',
        '',
        'Displays:',
    ]
    if report['displays']:
        lines.extend(f'  {d}' for d in report['displays'])
    else:
        lines.append('  (unavailable)')

    lines.append('')
    lines.append('OpenGL:')
    lines.extend(f'  {g}' for g in report['opengl'] or ['(unavailable)'])
    lines.append('')
    lines.append('GPU:')
    if report['gpu']:
        lines.extend(f'  {g}' for g in report['gpu'])
    else:
        lines.append('  (lspci unavailable or no GPU lines)')

    lines.append('')
    lines.append('Wallpaper Capabilities:')
    caps = report['wallpaper_capabilities']
    for key in ('session', 'compositor', 'supported', 'backend', 'occlusion_mode', 'detail'):
        if key in caps:
            lines.append(f'  {key}: {caps[key]}')

    lines.append('')
    lines.append('Live IPC:')
    for name, info in report['ipc'].items():
        if info['status'] == 'ok':
            summary = json.dumps(info.get('data', {}), ensure_ascii=False)
            lines.append(f'  {name}: running ({summary})')
        else:
            lines.append(f'  {name}: {info["status"]}')

    lines.append('')
    lines.append('Auto-Idle:')
    for k, v in report['idle'].items():
        lines.append(f'  {k}: {v}')

    lines.append('')
    lines.append('--- studio.toml ---')
    lines.append(studio_toml.rstrip() if studio_toml.strip() else '(not found)')

    lines.append('')
    lines.append('--- settings.toml ---')
    lines.append(settings_toml.rstrip() if settings_toml.strip() else '(not found)')

    for log_name, tail in report['logs'].items():
        lines.append('')
        lines.append(f'--- {log_name} (last {len(tail)} lines) ---')
        lines.extend(tail)

    return scrub_text('\n'.join(lines).rstrip() + '\n')


def copy_to_clipboard(text: str) -> tuple[bool, str]:
    """Copy text to the system clipboard using safe display-server utilities.

    Note: Never invokes `qdbus ... org.kde.klipper`, as certain dbus-broker builds
    on Ubuntu/Pop!_OS 24.04 segfault on large Qt5 qdbus clipboard payloads.
    Lull Studio copies diagnostics natively via SDL_SetClipboardText().
    """
    session_type = os.environ.get('XDG_SESSION_TYPE', '').strip().lower()
    is_wayland = session_type == 'wayland' or bool(os.environ.get('WAYLAND_DISPLAY'))

    candidates: list[tuple[str, list[str]]] = []
    if is_wayland:
        candidates.append(('wl-copy', ['wl-copy']))
    candidates.extend([
        ('xclip', ['xclip', '-selection', 'clipboard']),
        ('xsel', ['xsel', '-b']),
    ])

    attempted = []
    for label, cmd in candidates:
        exe = shutil.which(cmd[0])
        if not exe:
            continue
        attempted.append(label)
        try:
            proc = subprocess.run(
                [exe, *cmd[1:]],
                input=text,
                text=True,
                capture_output=True,
                timeout=3.0,
                check=False,
            )
            if proc.returncode == 0:
                return True, label
        except (OSError, subprocess.SubprocessError):
            continue

    if not attempted:
        return False, 'no CLI clipboard tool found (install wl-copy, xclip, or xsel; Studio copies natively)'
    return False, f'clipboard copy failed using: {", ".join(attempted)}'


def save_diagnostics(text: str) -> Path:
    """Atomically write the scrubbed diagnostic report to ~/.cache/lull/lull-diagnostics.txt (0600)."""
    target = _cache_dir() / 'lull-diagnostics.txt'
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(
        dir=target.parent,
        prefix='.lull-diagnostics.',
        suffix='.tmp',
        delete=False,
    ) as stream:
        temp = Path(stream.name)
        try:
            stream.write(text.encode('utf-8'))
            stream.flush()
            os.fchmod(stream.fileno(), 0o600)
            os.fsync(stream.fileno())
        except BaseException:
            temp.unlink(missing_ok=True)
            raise
    os.replace(temp, target)
    return target
