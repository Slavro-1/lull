"""Load and save Lull idle and display settings in ~/.config/lull/settings.toml."""
from __future__ import annotations

import os
from pathlib import Path
import secrets
import sys
import tomllib

DISPLAY_MODES = ('app',)

DEFAULTS = {
    'minutes': 10,
    'order': 'random',
    'idle_enabled': False,
    'idle_minutes': 13,
    'charging_only': True,
    'display_mode': 'app',
    'block_on_audio': True,
    'block_on_gamepad': True,
    'multi_monitor': False,
}


def _config_file() -> Path:
    base = Path(os.environ.get('XDG_CONFIG_HOME') or '~/.config').expanduser()
    return (base if base.is_absolute() else Path.home() / '.config') / 'lull/settings.toml'


FILE = _config_file()


def _positive_number(value, low, high):
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        return None
    if low <= value <= high:
        return int(value) if float(value).is_integer() else round(float(value), 2)
    return None


def validate(raw):
    data = dict(DEFAULTS)
    warnings = []
    if not isinstance(raw, dict):
        return data, ['Settings file must contain a TOML table.']
    minutes = _positive_number(raw.get('minutes', data['minutes']), 1, 1440)
    if minutes is None:
        warnings.append('minutes must be between 1 and 1440; using default.')
    else:
        data['minutes'] = minutes
    order = raw.get('order', data['order'])
    if order in ('random', 'sequential'):
        data['order'] = order
    else:
        warnings.append('order must be random or sequential; using default.')
    for key in ('idle_enabled', 'charging_only', 'block_on_audio', 'block_on_gamepad', 'multi_monitor'):
        val = raw.get(key, data[key])
        if isinstance(val, bool):
            data[key] = val
        else:
            warnings.append(f'{key} must be true or false; using default.')
    idle_min = _positive_number(raw.get('idle_minutes', data['idle_minutes']), 1, 1440)
    if idle_min is None:
        warnings.append('idle_minutes must be between 1 and 1440; using default.')
    else:
        data['idle_minutes'] = idle_min
    mode = raw.get('display_mode', data['display_mode'])
    if mode in DISPLAY_MODES:
        data['display_mode'] = mode
    else:
        warnings.append('display_mode must be app; using default.')
    return data, warnings


def load(path: Path | None = None, quiet: bool = False) -> dict:
    target = Path(path) if path is not None else FILE
    if not target.is_file():
        return dict(DEFAULTS)
    try:
        raw = tomllib.loads(target.read_text(encoding='utf-8'))
    except (OSError, tomllib.TOMLDecodeError) as exc:
        if not quiet:
            print(f'lull: ignoring unreadable settings {target}: {exc}', file=sys.stderr)
        return dict(DEFAULTS)
    data, warnings = validate(raw)
    if not quiet:
        for msg in warnings:
            print(f'lull: {msg}', file=sys.stderr)
    return data


def _toml_value(val) -> str:
    if isinstance(val, bool):
        return 'true' if val else 'false'
    if isinstance(val, (int, float)):
        return str(val)
    escaped = str(val).replace('\\', '\\\\').replace('"', '\\"')
    return f'"{escaped}"'


def save(values: dict, path: Path | None = None) -> dict:
    target = Path(path) if path is not None else FILE
    data, warnings = validate(values)
    if warnings:
        raise ValueError('; '.join(warnings))
    target.parent.mkdir(parents=True, exist_ok=True)
    lines = [f'{key} = {_toml_value(data[key])}' for key in DEFAULTS]
    payload = '\n'.join(lines) + '\n'
    tmp = target.with_name(f'.settings.toml.{secrets.token_hex(8)}.tmp')
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    try:
        with os.fdopen(fd, 'w', encoding='utf-8') as handle:
            handle.write(payload)
            handle.flush()
            os.fsync(handle.fileno())
        os.replace(tmp, target)
    except BaseException:
        tmp.unlink(missing_ok=True)
        raise
    return data
