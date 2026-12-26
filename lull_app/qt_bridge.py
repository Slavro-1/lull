"""Persistent async JSON-lines system/config bridge for the native Qt 6 Quick Studio.

Keeps all TOML locking/migration, MPRIS/weather/hardware live-bridge polling,
auto-idle runtime probing, wallpaper/ambient/export spawning, and diagnostics
off the Qt UI/render thread with zero logic duplication.
"""
from __future__ import annotations

from contextlib import suppress
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import threading
from typing import Any

from .config_store import (
    atomic_write,
    load_studio_settings,
    reset_studio_settings,
    save_studio_settings,
    stage_ipc_detailed,
    studio_config_path,
)
from .diagnostics import collect_diagnostics, save_diagnostics
from .idle.runtime import Runtime as IdleRuntime
from .paths import ROOT
from .settings import load as load_idle_settings, save as save_idle_settings
from .updater import apply_update, check_for_updates, detect_install_method


def _resolve_cli(name: str) -> Path | None:
    found = shutil.which(name)
    if found:
        return Path(found)
    for cand in (
        Path.home() / '.local' / 'bin' / name,
        Path('/usr/bin') / name,
        Path('/usr/local/bin') / name,
        ROOT / name,
    ):
        if cand.is_file() and os.access(cand, os.X_OK):
            return cand
    return None
from .version import VERSION


def _world_params_path() -> Path:
    return studio_config_path().parent / 'world_params.toml'


def load_world_params() -> dict[str, dict[str, float]]:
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


def save_world_params(params_by_world: dict[str, dict[str, float]]) -> None:
    lines: list[str] = []
    for wid, kv in sorted(params_by_world.items()):
        if not kv:
            continue
        lines.append(f'[{wid}]')
        for k, v in sorted(kv.items()):
            lines.append(f'{k} = {float(v):.4f}')
    data = ('\n'.join(lines) + ('\n' if lines else '')).encode('utf-8')
    atomic_write(_world_params_path(), data)


def _idle_runtime() -> IdleRuntime | None:
    disp = os.environ.get('WAYLAND_DISPLAY') or os.environ.get('DISPLAY') or ':0'
    try:
        return IdleRuntime(disp)
    except OSError:
        return None


def _snooze_minutes() -> int:
    rt = _idle_runtime()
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


def probe_desktop_state() -> dict[str, Any]:
    from . import studio

    idle_cfg = load_idle_settings(quiet=True)
    paused_min = _snooze_minutes()
    wp_diag = studio.probe_wallpaper_capabilities()
    wp_running = studio.is_wallpaper_active()
    amb_running = stage_ipc_detailed('status', ambient=True, timeout=0.35, connect_timeout=0.20).status == 'ok'
    session = str(wp_diag.get('session', 'desktop')).upper()
    comp = str(wp_diag.get('compositor', '') or '').strip()
    sup = 'Supported' if wp_diag.get('supported') else 'Unsupported'
    wp_status = f'{session} · {comp} · {sup}' if comp else f'{session} · {sup}'
    return {
        'idle_enabled': bool(idle_cfg.get('idle_enabled', False)),
        'idle_minutes': int(round(float(idle_cfg.get('idle_minutes', 13)))),
        'snooze_minutes': paused_min,
        'wallpaper_supported': bool(wp_diag.get('supported', False)),
        'wallpaper_status': wp_status,
        'wallpaper_active': bool(wp_running),
        'ambient_active': bool(amb_running),
    }


def handle_request(
    req: dict[str, Any],
    *,
    emit_async: Any = None,
    update_cache: dict[str, Any] | None = None,
    update_lock: threading.Lock | None = None,
) -> dict[str, Any]:
    op = str(req.get('op', ''))
    req_id = req.get('id', 0)

    if op == 'init':
        settings = load_studio_settings()
        install = detect_install_method()
        initial_update = {
            'state': 'idle',
            'available': False,
            'busy': False,
            'progress': 0.0,
            'current_version': VERSION,
            'latest_version': VERSION,
            'update_kind': 'none',
            'summary': '',
            'release_url': 'https://github.com/Slavro-1/lull/releases',
            'latest_commit': '',
            'commit_summary': '',
            'local_commit': install.get('local_commit', '')[:7],
            'install_method': install['method'],
            'install_label': install['label'],
            'can_auto_install': bool(install['can_auto_install']),
            'needs_auth': bool(install['needs_auth']),
            'checked_at': 0,
            'message': f'Lull v{VERSION} · {install["label"]}',
            'error': '',
            'relaunching': False,
        }
        if emit_async and settings.get('check_updates', True) and os.environ.get('LULL_QT_BRIDGE_NO_LIVE') != '1':
            def _startup_check() -> None:
                import time
                time.sleep(2.2)
                with suppress(Exception):
                    res = check_for_updates(force=False)
                    if update_cache is not None and update_lock is not None:
                        with update_lock:
                            update_cache.clear()
                            update_cache.update(res)
                    emit_async({'op': 'update_status', 'ok': True, 'manual': False, 'update': res})
            threading.Thread(target=_startup_check, name='lull-update-startup', daemon=True).start()
        return {
            'id': req_id,
            'op': op,
            'ok': True,
            'app_version': VERSION,
            'settings': settings,
            'world_params': load_world_params(),
            'desktop': probe_desktop_state(),
            'update': initial_update,
        }

    if op == 'reload_settings':
        return {
            'id': req_id,
            'op': op,
            'ok': True,
            'settings': load_studio_settings(),
            'world_params': load_world_params(),
        }

    if op == 'save_settings':
        updates = req.get('updates')
        if isinstance(updates, dict) and updates:
            save_studio_settings(updates)
        return {'id': req_id, 'op': op, 'ok': True}

    if op == 'save_world_params':
        params = req.get('world_params')
        if isinstance(params, dict):
            save_world_params(params)
        return {'id': req_id, 'op': op, 'ok': True}

    if op == 'reset_all':
        reset_studio_settings()
        with suppress(OSError):
            _world_params_path().unlink(missing_ok=True)
        return {
            'id': req_id,
            'op': op,
            'ok': True,
            'settings': load_studio_settings(),
            'world_params': {},
        }

    if op == 'probe_desktop':
        return {'id': req_id, 'op': op, 'ok': True, 'desktop': probe_desktop_state()}

    if op == 'set_idle':
        enabled = bool(req.get('enabled', False))
        minutes = int(req.get('minutes', 13))
        cfg = load_idle_settings(quiet=True)
        cfg['idle_enabled'] = enabled
        cfg['idle_minutes'] = minutes
        save_idle_settings(cfg)
        lull_idle = _resolve_cli('lull-idle')
        if lull_idle is not None:
            cmd = [str(lull_idle), '--start' if enabled else '--stop']
            subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return {'id': req_id, 'op': op, 'ok': True, 'desktop': probe_desktop_state()}

    if op == 'snooze':
        mode = str(req.get('mode', 'off'))
        rt = _idle_runtime()
        if rt is not None:
            if mode == 'off':
                rt.resume()
            elif mode == 'forever':
                rt.pause_indefinite()
            else:
                with suppress(ValueError):
                    rt.pause(int(mode))
        return {'id': req_id, 'op': op, 'ok': True, 'desktop': probe_desktop_state()}

    if op == 'toggle_wallpaper':
        enable = bool(req.get('enable', False))
        world = str(req.get('world', ''))
        lull_bin = _resolve_cli('lull')
        if lull_bin is not None:
            args = [str(lull_bin), 'wallpaper', 'apply' if enable else 'stop']
            if enable and world:
                args.append(world)
            subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return {'id': req_id, 'op': op, 'ok': True}

    if op == 'toggle_ambient':
        enable = bool(req.get('enable', False))
        lull_bin = _resolve_cli('lull')
        if lull_bin is not None:
            args = [str(lull_bin), '--ambient'] if enable else [str(lull_bin), '--ambient', '--stop']
            subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return {'id': req_id, 'op': op, 'ok': True}

    if op == 'start_saver':
        lull_bin = _resolve_cli('lull')
        if lull_bin is not None:
            subprocess.Popen([str(lull_bin), '--saver'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return {'id': req_id, 'op': op, 'ok': True}

    if op == 'export':
        mode = str(req.get('mode', 'png'))
        world = str(req.get('world', 'rainroom'))
        lull_bin = _resolve_cli('lull')
        msg = ''
        if lull_bin is not None:
            if mode == 'mp4':
                args = [str(lull_bin), 'export', world, '--mode', 'mp4', '--seconds', '15']
                msg = f'Exporting 15s silent MP4 of {world} to ~/Pictures/lull/…'
            else:
                args = [str(lull_bin), 'export', '--world', world, '--res', '3840x2160']
                msg = f'Exporting 4K PNG of {world} to ~/Pictures/lull/…'
            subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        return {'id': req_id, 'op': op, 'ok': True, 'message': msg}

    if op == 'diagnostics':
        report = collect_diagnostics(as_json=False)
        with suppress(Exception):
            save_diagnostics(report)
        return {'id': req_id, 'op': op, 'ok': True, 'report': report}

    if op == 'check_updates':
        force = bool(req.get('force', True))
        if emit_async:
            def _run_check() -> None:
                try:
                    res = check_for_updates(force=force)
                except Exception as exc:
                    res = {'state': 'error', 'available': False, 'busy': False, 'error': str(exc), 'message': str(exc)}
                if update_cache is not None and update_lock is not None:
                    with update_lock:
                        update_cache.clear()
                        update_cache.update(res)
                emit_async({'op': 'update_status', 'ok': True, 'manual': force, 'update': res})
            threading.Thread(target=_run_check, name='lull-update-check', daemon=True).start()
            return {'id': req_id, 'op': op, 'ok': True, 'queued': True}
        res = check_for_updates(force=force)
        return {'id': req_id, 'op': 'update_status', 'ok': True, 'manual': force, 'update': res}

    if op == 'install_update':
        studio_pid = int(req.get('studio_pid') or 0) or None
        cached_info: dict[str, Any] | None = None
        if update_cache is not None and update_lock is not None:
            with update_lock:
                if update_cache:
                    cached_info = dict(update_cache)
        if emit_async:
            def _run_install() -> None:
                def _on_prog(st: dict[str, Any]) -> None:
                    if update_cache is not None and update_lock is not None:
                        with update_lock:
                            update_cache.clear()
                            update_cache.update(st)
                    emit_async({'op': 'update_status', 'ok': True, 'manual': True, 'update': st})
                try:
                    final = apply_update(cached_info, progress_cb=_on_prog, studio_pid=studio_pid, relaunch_studio=True)
                    _on_prog(final)
                except Exception as exc:
                    _on_prog({'state': 'error', 'available': True, 'busy': False, 'progress': 0.0,
                              'error': str(exc), 'message': str(exc), 'relaunching': False})
            threading.Thread(target=_run_install, name='lull-update-install', daemon=True).start()
            return {'id': req_id, 'op': op, 'ok': True, 'queued': True}
        res = apply_update(cached_info, studio_pid=studio_pid, relaunch_studio=False)
        return {'id': req_id, 'op': 'update_status', 'ok': True, 'manual': True, 'update': res}

    if op == 'quit':
        return {'id': req_id, 'op': op, 'ok': True, 'quit': True}

    return {'id': req_id, 'op': op, 'ok': False, 'error': f'unknown op: {op}'}


def main() -> int:
    # Reserve a clean protocol stream on a dup'd stdout FD and redirect fd 1 -> stderr
    # so child helpers (e.g. make / probe subprocesses) can never corrupt JSON-lines output.
    proto_fd = os.dup(1)
    os.dup2(2, 1)
    proto_out = os.fdopen(proto_fd, 'w', encoding='utf-8', buffering=1)
    proto_lock = threading.Lock()
    update_cache: dict[str, Any] = {}
    update_lock = threading.Lock()

    def emit_json(payload: dict[str, Any]) -> None:
        with proto_lock:
            with suppress(OSError, ValueError):
                proto_out.write(json.dumps(payload, ensure_ascii=False) + '\n')
                proto_out.flush()

    stop_evt = threading.Event()
    bridge_thread: threading.Thread | None = None

    if os.environ.get('LULL_QT_BRIDGE_NO_LIVE') != '1':
        from . import studio

        poll_media = (
            '--no-media' not in sys.argv[1:]
            and os.environ.get('LULL_QT_BRIDGE_NO_MEDIA') != '1'
        )

        def _worker() -> None:
            with suppress(Exception):
                studio.live_bridge_loop(stop_evt, poll_media=poll_media)

        bridge_thread = threading.Thread(target=_worker, name='lull-qt-live-bridge', daemon=True)
        bridge_thread.start()

    try:
        for raw in sys.stdin:
            line = raw.strip()
            if not line:
                continue
            try:
                req = json.loads(line)
                if not isinstance(req, dict):
                    resp = {'ok': False, 'error': 'request must be a JSON object'}
                else:
                    resp = handle_request(
                        req,
                        emit_async=emit_json,
                        update_cache=update_cache,
                        update_lock=update_lock,
                    )
            except Exception as exc:
                resp = {'ok': False, 'error': str(exc)}
            emit_json(resp)
            if resp.get('quit'):
                break
    finally:
        stop_evt.set()
        if bridge_thread is not None:
            bridge_thread.join(timeout=0.4)
        with proto_lock:
            with suppress(OSError):
                proto_out.close()
    return 0


if __name__ == '__main__':
    sys.exit(main())
