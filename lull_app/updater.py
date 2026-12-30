"""Secure GitHub Releases & git-checkout updater for Lull.

Checks https://api.github.com/repos/Slavro-1/lull for new tagged releases (and
new commits on main), verifies mandatory SHA-256 checksums against SHA256SUMS
before installing any package, honors LULL_OFFLINE=1, and supports Debian (.deb),
portable/user tarballs, RPM/Arch packages, and git source checkouts cleanly.
"""
from __future__ import annotations

from contextlib import suppress
import hashlib
from http.client import HTTPException
import json
import os
from pathlib import Path
import platform
import re
import shlex
import shutil
import subprocess
import tempfile
import time
from typing import Any, Callable
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen

from .paths import COMMANDS, ROOT
from .version import VERSION

GITHUB_OWNER = 'Slavro-1'
GITHUB_REPO = 'lull'
GITHUB_SLUG = f'{GITHUB_OWNER}/{GITHUB_REPO}'
RELEASES_API = f'https://api.github.com/repos/{GITHUB_SLUG}/releases/latest'
COMMITS_API = f'https://api.github.com/repos/{GITHUB_SLUG}/commits/main'
RELEASES_PAGE = f'https://github.com/{GITHUB_SLUG}/releases'
REPO_PAGE = f'https://github.com/{GITHUB_SLUG}'
TRUSTED_URL_PREFIXES = (
    f'https://github.com/{GITHUB_SLUG}/',
    'https://objects.githubusercontent.com/',
    'https://release-assets.githubusercontent.com/',
)

CACHE_TTL_SEC = 6 * 3600
NETWORK_TIMEOUT = 10.0
USER_AGENT = f'Lull/{VERSION} (+{REPO_PAGE})'

ProgressCallback = Callable[[dict[str, Any]], None]


class UpdateError(RuntimeError):
    """Raised when an update check, verification, or installation fails."""


def is_offline() -> bool:
    return os.environ.get('LULL_OFFLINE', '').strip().lower() in ('1', 'true', 'yes', 'on')


def default_cache_dir() -> Path:
    base = Path(os.environ.get('XDG_CACHE_HOME') or '~/.cache').expanduser()
    return (base if base.is_absolute() else Path.home() / '.cache') / 'lull'


def parse_version(raw: str) -> tuple[int, ...]:
    """Parse a SemVer-like string such as 'v1.2.3' into a comparable integer tuple."""
    text = str(raw or '').strip()
    if text.lower().startswith('v'):
        text = text[1:]
    core = text.split('-', 1)[0].split('+', 1)[0]
    parts = [int(m) for m in re.findall(r'\d+', core)]
    return tuple(parts) if parts else (0,)


def is_newer_version(candidate: str, current: str) -> bool:
    a = parse_version(candidate)
    b = parse_version(current)
    width = max(len(a), len(b))
    return a + (0,) * (width - len(a)) > b + (0,) * (width - len(b))


def _first_summary_line(markdown: str) -> str:
    for raw in str(markdown or '').splitlines():
        line = raw.strip()
        if not line or line.startswith('#') or line.startswith('---'):
            continue
        line = re.sub(r'^[-*•]\s+', '', line)
        line = re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', line)
        line = re.sub(r'[*_`]+', '', line).strip()
        if line:
            return line[:140] + ('…' if len(line) > 140 else '')
    return ''


def _is_trusted_download_url(url: str) -> bool:
    return isinstance(url, str) and any(url.startswith(prefix) for prefix in TRUSTED_URL_PREFIXES)


def _git_output(repo: Path, *args: str) -> str:
    try:
        res = subprocess.run(
            ['git', '-C', str(repo), *args],
            capture_output=True, text=True, timeout=4.0, check=False,
        )
        return res.stdout.strip() if res.returncode == 0 else ''
    except (OSError, subprocess.SubprocessError):
        return ''


def detect_install_method(root: Path | None = None) -> dict[str, Any]:
    """Detect how Lull is installed so the updater chooses the safest install path."""
    target = Path(root) if root is not None else ROOT
    arch = platform.machine().lower()
    info: dict[str, Any] = {
        'method': 'manual',
        'label': 'Manual install',
        'root': str(target),
        'arch': arch,
        'can_auto_install': False,
        'needs_auth': False,
        'local_commit': '',
        'branch': '',
    }

    if (target / '.git').exists() and shutil.which('git'):
        sha = _git_output(target, 'rev-parse', 'HEAD')
        branch = _git_output(target, 'rev-parse', '--abbrev-ref', 'HEAD')
        info.update({
            'method': 'git',
            'label': 'Git source checkout',
            'can_auto_install': True,
            'needs_auth': False,
            'local_commit': sha,
            'branch': branch,
        })
        return info

    # Check Debian / Ubuntu / Pop!_OS dpkg ownership
    if shutil.which('dpkg-query'):
        with suppress(OSError, subprocess.SubprocessError):
            res = subprocess.run(
                ['dpkg-query', '-W', '-f=${Status}', 'lull'],
                capture_output=True, text=True, timeout=3.0, check=False,
            )
            if res.returncode == 0 and 'install ok installed' in res.stdout:
                info.update({
                    'method': 'deb',
                    'label': 'Debian package (.deb)',
                    'can_auto_install': bool(shutil.which('pkexec') and shutil.which('apt-get')),
                    'needs_auth': True,
                })
                return info

    # Check Fedora / RPM ownership
    if shutil.which('rpm'):
        with suppress(OSError, subprocess.SubprocessError):
            res = subprocess.run(
                ['rpm', '-q', 'lull'],
                capture_output=True, text=True, timeout=3.0, check=False,
            )
            if res.returncode == 0:
                info.update({
                    'method': 'rpm',
                    'label': 'RPM package (.rpm)',
                    'can_auto_install': bool(shutil.which('pkexec') and (shutil.which('dnf') or shutil.which('rpm'))),
                    'needs_auth': True,
                })
                return info

    # Check Arch pacman ownership
    if shutil.which('pacman'):
        with suppress(OSError, subprocess.SubprocessError):
            res = subprocess.run(
                ['pacman', '-Q', 'lull'],
                capture_output=True, text=True, timeout=3.0, check=False,
            )
            if res.returncode == 0:
                info.update({
                    'method': 'pacman',
                    'label': 'Arch package',
                    'can_auto_install': bool(shutil.which('pkexec')),
                    'needs_auth': True,
                })
                return info

    # User-writable portable tarball or ~/.local user install (zero root needed)
    home = Path.home().resolve()
    try:
        resolved = target.resolve()
        in_home = resolved == home or home in resolved.parents
    except OSError:
        in_home = False
    if in_home and os.access(target, os.W_OK):
        is_user_prefix = '.local' in target.parts
        info.update({
            'method': 'tarball_user' if is_user_prefix else 'tarball_portable',
            'label': 'User install (~/.local)' if is_user_prefix else 'Portable tarball',
            'can_auto_install': bool(shutil.which('tar')),
            'needs_auth': False,
        })
        return info

    return info


def _select_release_assets(assets: list[dict[str, Any]], method: str) -> tuple[str, str, str]:
    """Return (asset_name, download_url, checksums_url) matching the install method."""
    checksums_url = ''
    by_name: dict[str, str] = {}
    for asset in assets or []:
        name = str(asset.get('name', ''))
        url = str(asset.get('browser_download_url', ''))
        if not name or not _is_trusted_download_url(url):
            continue
        by_name[name] = url
        if name in ('SHA256SUMS', 'SHA256SUMS.txt'):
            checksums_url = url

    patterns: list[str]
    if method == 'deb':
        patterns = [r'_amd64\.deb$', r'\.deb$']
    elif method == 'rpm':
        patterns = [r'\.x86_64\.rpm$', r'\.rpm$']
    elif method == 'pacman':
        patterns = [r'\.pkg\.tar\.zst$']
    elif method in ('tarball_user', 'tarball_portable'):
        patterns = [r'-linux-x86_64\.tar\.xz$', r'\.tar\.xz$']
    else:
        patterns = [r'-linux-x86_64\.tar\.xz$', r'_amd64\.deb$']

    for pat in patterns:
        for name, url in by_name.items():
            if re.search(pat, name):
                return name, url, checksums_url
    return '', '', checksums_url


def _fetch_latest_release_via_redirect(timeout: float = NETWORK_TIMEOUT) -> dict[str, Any]:
    """Resolve latest release tag via github.com redirect (avoids api.github.com 60/hr IP rate limits)."""
    req = Request(f'{RELEASES_PAGE}/latest', headers={'User-Agent': USER_AGENT}, method='HEAD')
    try:
        with urlopen(req, timeout=timeout) as resp:
            final_url = resp.geturl()
    except (HTTPError, URLError, HTTPException, OSError) as exc:
        raise UpdateError(f'Could not reach GitHub releases ({exc})') from exc
    marker = '/releases/tag/'
    if marker not in final_url:
        raise UpdateError('Unexpected GitHub release redirect')
    tag = final_url.split(marker, 1)[1].split('?', 1)[0].strip()
    ver = tag[1:] if tag.lower().startswith('v') else tag
    dl_base = f'{RELEASES_PAGE}/download/{tag}'
    return {
        'tag_name': tag,
        'html_url': final_url,
        'body': '',
        'assets': [
            {'name': f'lull-{ver}-linux-x86_64.tar.xz', 'browser_download_url': f'{dl_base}/lull-{ver}-linux-x86_64.tar.xz'},
            {'name': f'lull_{ver}_amd64.deb', 'browser_download_url': f'{dl_base}/lull_{ver}_amd64.deb'},
            {'name': 'SHA256SUMS.txt', 'browser_download_url': f'{dl_base}/SHA256SUMS.txt'},
        ],
    }


def _fetch_json(url: str, etag: str = '', timeout: float = NETWORK_TIMEOUT) -> tuple[int, Any, str]:
    headers = {
        'Accept': 'application/vnd.github+json',
        'User-Agent': USER_AGENT,
        'X-GitHub-Api-Version': '2022-11-28',
    }
    if etag:
        headers['If-None-Match'] = etag
    req = Request(url, headers=headers)
    try:
        with urlopen(req, timeout=timeout) as resp:
            status = getattr(resp, 'status', 200)
            new_etag = resp.headers.get('ETag', etag)
            data = json.loads(resp.read().decode('utf-8'))
            return status, data, new_etag
    except HTTPError as exc:
        if exc.code == 304:
            return 304, None, etag
        raise UpdateError(f'GitHub API returned HTTP {exc.code}') from exc
    except (URLError, HTTPException, OSError, ValueError) as exc:
        raise UpdateError(f'Network error checking GitHub: {exc}') from exc


def verify_sha256(file_path: Path, checksums_text: str, asset_name: str) -> str:
    """Strictly verify file_path against a SHA256SUMS manifest; raise UpdateError on mismatch."""
    expected = ''
    target_base = Path(asset_name).name
    for raw in str(checksums_text or '').splitlines():
        line = raw.strip()
        if not line or line.startswith('#'):
            continue
        match = re.match(r'^([0-9a-fA-F]{64})\s+\*?(.+)$', line)
        if not match:
            continue
        digest, fname = match.group(1).lower(), Path(match.group(2).strip()).name
        if fname == target_base:
            expected = digest
            break
    if not expected:
        raise UpdateError(f'Missing SHA-256 entry for {target_base} in SHA256SUMS')

    hasher = hashlib.sha256()
    with file_path.open('rb') as handle:
        while True:
            chunk = handle.read(262144)
            if not chunk:
                break
            hasher.update(chunk)
    actual = hasher.hexdigest().lower()
    if actual != expected:
        raise UpdateError(
            f'SHA-256 verification failed for {target_base} (expected {expected[:12]}…, got {actual[:12]}…)'
        )
    return actual


def _load_cache(path: Path) -> dict[str, Any]:
    try:
        data = json.loads(path.read_text(encoding='utf-8'))
        return data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        return {}


def _save_cache(path: Path, payload: dict[str, Any]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix('.tmp')
    try:
        tmp.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
        os.chmod(tmp, 0o600)
        os.replace(tmp, path)
    finally:
        with suppress(OSError):
            tmp.unlink(missing_ok=True)


def check_for_updates(
    *,
    force: bool = False,
    cache_dir: Path | None = None,
    root: Path | None = None,
    current_version: str = VERSION,
    fetcher: Callable[[str, str, float], tuple[int, Any, str]] | None = None,
) -> dict[str, Any]:
    """Check GitHub for a newer release (and latest main commit) with ETag + 6h caching."""
    install = detect_install_method(root)
    cache_root = Path(cache_dir) if cache_dir is not None else default_cache_dir()
    cache_file = cache_root / 'update_check.json'
    cached = _load_cache(cache_file)
    now = time.time()

    base_state: dict[str, Any] = {
        'state': 'up_to_date',
        'available': False,
        'busy': False,
        'progress': 0.0,
        'current_version': current_version,
        'latest_version': current_version,
        'update_kind': 'none',
        'summary': '',
        'release_url': RELEASES_PAGE,
        'asset_name': '',
        'download_url': '',
        'checksums_url': '',
        'latest_commit': '',
        'commit_summary': '',
        'commit_url': REPO_PAGE,
        'local_commit': install.get('local_commit', '')[:7],
        'install_method': install['method'],
        'install_label': install['label'],
        'can_auto_install': bool(install['can_auto_install']),
        'needs_auth': bool(install['needs_auth']),
        'checked_at': int(cached.get('checked_at', 0) or 0),
        'message': '',
        'error': '',
        'relaunching': False,
    }

    if is_offline():
        base_state['state'] = 'offline'
        base_state['message'] = 'Offline mode (LULL_OFFLINE=1) — update checks are paused.'
        return base_state

    if not force and cached.get('result') and (now - float(cached.get('checked_at', 0) or 0)) < CACHE_TTL_SEC:
        prev = dict(base_state)
        prev.update(cached['result'])
        prev['current_version'] = current_version
        prev['install_method'] = install['method']
        prev['install_label'] = install['label']
        prev['can_auto_install'] = bool(install['can_auto_install'])
        prev['needs_auth'] = bool(install['needs_auth'])
        prev['busy'] = False
        prev['relaunching'] = False
        return prev

    fetch = fetcher or _fetch_json
    rel_etag = str(cached.get('release_etag', ''))
    commit_etag = str(cached.get('commit_etag', ''))
    rel_payload = cached.get('release_payload') if isinstance(cached.get('release_payload'), dict) else {}
    commit_payload = cached.get('commit_payload') if isinstance(cached.get('commit_payload'), dict) else {}

    try:
        r_status, r_data, rel_etag = fetch(RELEASES_API, rel_etag, NETWORK_TIMEOUT)
        if r_status == 200 and isinstance(r_data, dict):
            rel_payload = r_data
    except UpdateError as exc:
        if fetcher is None and 'HTTP 403' in str(exc):
            try:
                rel_payload = _fetch_latest_release_via_redirect(NETWORK_TIMEOUT)
            except UpdateError as fb_exc:
                base_state['state'] = 'error'
                base_state['error'] = str(fb_exc)
                base_state['message'] = str(fb_exc)
                return base_state
        else:
            base_state['state'] = 'error'
            base_state['error'] = str(exc)
            base_state['message'] = str(exc)
            return base_state

    # Also fetch latest commit on main (best-effort; never fails the release check)
    with suppress(UpdateError):
        c_status, c_data, commit_etag = fetch(COMMITS_API, commit_etag, NETWORK_TIMEOUT)
        if c_status == 200 and isinstance(c_data, dict):
            commit_payload = c_data

    tag = str(rel_payload.get('tag_name', '') or '').strip()
    latest_ver = tag[1:] if tag.lower().startswith('v') else (tag or current_version)
    rel_url = str(rel_payload.get('html_url', '') or RELEASES_PAGE)
    rel_summary = _first_summary_line(str(rel_payload.get('body', '') or ''))
    asset_name, download_url, checksums_url = _select_release_assets(
        rel_payload.get('assets') if isinstance(rel_payload.get('assets'), list) else [],
        install['method'],
    )

    remote_sha = str(commit_payload.get('sha', '') or '').strip()
    commit_msg = ''
    if isinstance(commit_payload.get('commit'), dict):
        commit_msg = str(commit_payload['commit'].get('message', '') or '').splitlines()[0].strip()
    commit_url = str(commit_payload.get('html_url', '') or REPO_PAGE)

    result = dict(base_state)
    result.update({
        'latest_version': latest_ver,
        'release_url': rel_url,
        'asset_name': asset_name,
        'download_url': download_url,
        'checksums_url': checksums_url,
        'latest_commit': remote_sha[:7],
        'commit_summary': commit_msg[:110] + ('…' if len(commit_msg) > 110 else ''),
        'commit_url': commit_url,
        'checked_at': int(now),
    })

    if tag and is_newer_version(latest_ver, current_version):
        result['available'] = True
        result['state'] = 'available'
        result['update_kind'] = 'release'
        result['summary'] = rel_summary or f'Lull v{latest_ver} is ready on GitHub Releases.'
        result['message'] = f'Lull v{latest_ver} is available'
        if install['method'] != 'git' and (not download_url or not checksums_url):
            result['can_auto_install'] = False
    elif install['method'] == 'git' and remote_sha and install['local_commit']:
        target = Path(root) if root is not None else ROOT
        local_sha = install['local_commit']
        is_same = local_sha.startswith(remote_sha) or remote_sha.startswith(local_sha)
        # Check if remote commit is already an ancestor of local HEAD (user has local commits ahead)
        already_have = is_same
        if not already_have:
            try:
                anc = subprocess.run(
                    ['git', '-C', str(target), 'merge-base', '--is-ancestor', remote_sha, 'HEAD'],
                    capture_output=True, timeout=3.0, check=False,
                )
                already_have = (anc.returncode == 0)
            except (OSError, subprocess.SubprocessError):
                already_have = False
        if not already_have:
            result['available'] = True
            result['state'] = 'available'
            result['update_kind'] = 'commit'
            result['release_url'] = commit_url
            result['summary'] = result['commit_summary'] or f'New commit {remote_sha[:7]} on main.'
            result['message'] = f'New commit on main ({remote_sha[:7]})'
        else:
            result['state'] = 'up_to_date'
            result['message'] = f'Up to date · v{current_version} ({local_sha[:7]})'
    else:
        result['state'] = 'up_to_date'
        result['message'] = f'Lull v{current_version} is up to date'
        if remote_sha and commit_msg:
            result['summary'] = f'Latest main commit {remote_sha[:7]}: {result["commit_summary"]}'

    with suppress(OSError):
        _save_cache(cache_file, {
            'checked_at': int(now),
            'release_etag': rel_etag,
            'commit_etag': commit_etag,
            'release_payload': rel_payload,
            'commit_payload': commit_payload,
            'result': result,
        })
    return result


def _download_with_progress(
    url: str,
    dest: Path,
    *,
    on_progress: Callable[[float, int, int], None] | None = None,
) -> None:
    if not _is_trusted_download_url(url):
        raise UpdateError(f'Refusing untrusted download URL: {url}')
    dest.parent.mkdir(parents=True, exist_ok=True)
    req = Request(url, headers={'User-Agent': USER_AGENT})
    tmp = dest.with_suffix(dest.suffix + '.part')
    try:
        with urlopen(req, timeout=30.0) as resp, tmp.open('wb') as out:
            total = int(resp.headers.get('Content-Length') or 0)
            done = 0
            last_emit = 0.0
            while True:
                chunk = resp.read(131072)
                if not chunk:
                    break
                out.write(chunk)
                done += len(chunk)
                now = time.monotonic()
                if on_progress and (now - last_emit >= 0.12 or (total > 0 and done >= total)):
                    frac = (done / total) if total > 0 else 0.0
                    on_progress(min(1.0, frac), done, total)
                    last_emit = now
        os.replace(tmp, dest)
    except Exception as exc:
        with suppress(OSError):
            tmp.unlink(missing_ok=True)
        raise UpdateError(f'Download failed: {exc}') from exc


def _spawn_detached_helper(script_text: str, updates_dir: Path) -> Path:
    updates_dir.mkdir(parents=True, exist_ok=True)
    script = updates_dir / 'apply_update.sh'
    script.write_text(script_text, encoding='utf-8')
    os.chmod(script, 0o700)
    subprocess.Popen(
        ['/bin/bash', str(script)],
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        start_new_session=True,
    )
    return script


def apply_update(
    info: dict[str, Any] | None = None,
    *,
    progress_cb: ProgressCallback | None = None,
    studio_pid: int | None = None,
    relaunch_studio: bool = True,
    cache_dir: Path | None = None,
    root: Path | None = None,
) -> dict[str, Any]:
    """Download, verify SHA-256, and apply an available Lull update."""
    state = dict(info) if info else check_for_updates(force=True, cache_dir=cache_dir, root=root)

    def emit(**changes: Any) -> dict[str, Any]:
        state.update(changes)
        if progress_cb:
            progress_cb(dict(state))
        return state

    if is_offline():
        return emit(state='error', busy=False, error='Offline mode (LULL_OFFLINE=1) is enabled.',
                    message='Offline mode (LULL_OFFLINE=1) is enabled.')

    if not state.get('available'):
        return emit(state='up_to_date', busy=False, progress=0.0,
                    message=f'Lull v{state.get("current_version", VERSION)} is already up to date.')

    method = str(state.get('install_method', 'manual'))
    cache_root = Path(cache_dir) if cache_dir is not None else default_cache_dir()
    updates_dir = cache_root / 'updates'
    updates_dir.mkdir(parents=True, exist_ok=True)
    relaunch_bin = str(COMMANDS / 'lull') if (COMMANDS / 'lull').is_file() else (shutil.which('lull') or 'lull')

    # --- Path 1: Git checkout (pull --ff-only + rebuild engine & Qt Studio) ---
    if method == 'git':
        repo = Path(root) if root is not None else ROOT
        emit(state='installing', busy=True, progress=0.15, error='',
             message='Checking git working tree…')
        dirty = _git_output(repo, 'status', '--porcelain')
        if dirty:
            return emit(state='error', busy=False, progress=0.0,
                        error='Local uncommitted changes in repo — commit or stash before auto-updating.',
                        message='Uncommitted local changes prevent automatic git pull.')
        emit(state='downloading', busy=True, progress=0.35, message='Pulling latest changes from origin/main…')
        pull = subprocess.run(
            ['git', '-C', str(repo), 'pull', '--ff-only'],
            capture_output=True, text=True, timeout=60.0, check=False,
        )
        if pull.returncode != 0:
            err = (pull.stderr or pull.stdout or 'git pull --ff-only failed').strip().splitlines()[-1]
            return emit(state='error', busy=False, progress=0.0, error=err, message=err)

        emit(state='installing', busy=True, progress=0.65, message='Rebuilding OpenGL engine…')
        eng = subprocess.run(['make', '-C', str(repo / 'engine'), 'all'],
                             capture_output=True, text=True, timeout=180.0, check=False)
        if eng.returncode != 0:
            return emit(state='error', busy=False, progress=0.0,
                        error='Engine rebuild failed (see terminal/build logs).',
                        message='Engine rebuild failed.')

        if (repo / 'qt_studio' / 'Makefile').is_file():
            emit(state='installing', busy=True, progress=0.85, message='Rebuilding Qt 6 Studio…')
            qt = subprocess.run(['make', '-C', str(repo / 'qt_studio')],
                                capture_output=True, text=True, timeout=180.0, check=False)
            if qt.returncode != 0:
                return emit(state='error', busy=False, progress=0.0,
                            error='Qt Studio rebuild failed.',
                            message='Qt Studio rebuild failed.')

        with suppress(OSError):
            (cache_root / 'update_check.json').unlink(missing_ok=True)

        if relaunch_studio and studio_pid:
            helper = f"""#!/usr/bin/env bash
set -e
PID={int(studio_pid)}
for _ in $(seq 1 40); do
  kill -0 "$PID" 2>/dev/null || break
  sleep 0.25
done
exec {shlex.quote(str(repo / 'lull'))} --studio >/dev/null 2>&1 &
"""
            _spawn_detached_helper(helper, updates_dir)
            return emit(state='relaunching', available=False, busy=False, progress=1.0,
                        relaunching=True, message='Updated! Relaunching Lull Studio…')

        return emit(state='done', available=False, busy=False, progress=1.0,
                    message='Updated successfully! Restart Lull to use the new build.')

    # --- Path 2: Packaged release asset (.deb / .rpm / .pkg.tar.zst / .tar.xz) ---
    asset_name = str(state.get('asset_name', '') or '')
    download_url = str(state.get('download_url', '') or '')
    checksums_url = str(state.get('checksums_url', '') or '')
    if not asset_name or not download_url or not checksums_url:
        return emit(state='error', busy=False, progress=0.0,
                    error='No verified package asset found for this install method; use View Release.',
                    message='Open GitHub Releases to download manually.')

    asset_path = updates_dir / Path(asset_name).name
    sums_path = updates_dir / 'SHA256SUMS'

    try:
        emit(state='downloading', busy=True, progress=0.05, error='',
             message=f'Downloading {asset_name}…')
        _download_with_progress(
            download_url,
            asset_path,
            on_progress=lambda frac, done, total: emit(
                state='downloading',
                busy=True,
                progress=0.05 + 0.65 * frac,
                message=(f'Downloading {asset_name} ({int(frac * 100)}%)…'
                         if total > 0 else f'Downloading {asset_name} ({done // 1024} KB)…'),
            ),
        )
        emit(state='verifying', busy=True, progress=0.75, message='Verifying SHA-256 checksum…')
        _download_with_progress(checksums_url, sums_path)
        verify_sha256(asset_path, sums_path.read_text(encoding='utf-8'), asset_name)
    except UpdateError as exc:
        with suppress(OSError):
            asset_path.unlink(missing_ok=True)
        return emit(state='error', busy=False, progress=0.0, error=str(exc), message=str(exc))

    # Install according to detected package format
    if method in ('deb', 'rpm', 'pacman'):
        if not shutil.which('pkexec'):
            return emit(state='error', busy=False, progress=0.0,
                        error='pkexec is unavailable — install the downloaded package manually.',
                        message=f'Verified package saved to {asset_path}')

        if method == 'deb':
            install_cmd = ['pkexec', 'env', 'DEBIAN_FRONTEND=noninteractive', 'apt-get', 'install', '-y', str(asset_path)]
        elif method == 'rpm':
            mgr = 'dnf' if shutil.which('dnf') else 'rpm'
            install_cmd = (['pkexec', 'dnf', 'install', '-y', str(asset_path)]
                           if mgr == 'dnf' else ['pkexec', 'rpm', '-Uvh', str(asset_path)])
        else:
            install_cmd = ['pkexec', 'pacman', '-U', '--noconfirm', str(asset_path)]

        emit(state='installing', busy=True, progress=0.85,
             message='Waiting for authentication & installing update…')
        res = subprocess.run(install_cmd, capture_output=True, text=True, timeout=300.0, check=False)
        if res.returncode in (126, 127):
            return emit(state='available', busy=False, progress=0.0,
                        error='Authentication cancelled.',
                        message='Update cancelled.')
        if res.returncode != 0:
            err = (res.stderr or res.stdout or f'Installer exited with code {res.returncode}').strip().splitlines()[-1]
            return emit(state='error', busy=False, progress=0.0, error=err, message=err)

        with suppress(OSError):
            asset_path.unlink(missing_ok=True)
            sums_path.unlink(missing_ok=True)
            (cache_root / 'update_check.json').unlink(missing_ok=True)

        if relaunch_studio and studio_pid:
            helper = f"""#!/usr/bin/env bash
set -e
PID={int(studio_pid)}
for _ in $(seq 1 40); do
  kill -0 "$PID" 2>/dev/null || break
  sleep 0.25
done
if command -v lull-idle >/dev/null 2>&1; then
  lull-idle --autostart >/dev/null 2>&1 || true
fi
exec {shlex.quote(relaunch_bin)} --studio >/dev/null 2>&1 &
"""
            _spawn_detached_helper(helper, updates_dir)
            return emit(state='relaunching', available=False, busy=False, progress=1.0,
                        relaunching=True, message=f'Installed Lull v{state["latest_version"]}! Relaunching…')

        return emit(state='done', available=False, busy=False, progress=1.0,
                    message=f'Installed Lull v{state["latest_version"]}!')

    if method in ('tarball_user', 'tarball_portable'):
        stage_dir = Path(tempfile.mkdtemp(prefix='lull-stage-', dir=str(updates_dir)))
        emit(state='installing', busy=True, progress=0.85, message='Extracting verified release tarball…')
        ext = subprocess.run(['tar', '-xf', str(asset_path), '-C', str(stage_dir)],
                             capture_output=True, text=True, timeout=60.0, check=False)
        if ext.returncode != 0:
            shutil.rmtree(stage_dir, ignore_errors=True)
            return emit(state='error', busy=False, progress=0.0,
                        error='Failed to extract release tarball.',
                        message='Failed to extract release tarball.')

        subdirs = [p for p in stage_dir.iterdir() if p.is_dir()]
        extracted = subdirs[0] if len(subdirs) == 1 else stage_dir
        target_root = Path(root) if root is not None else ROOT
        installer_sh = extracted / 'install-user.sh'
        use_user_installer = (method == 'tarball_user' and installer_sh.is_file())

        if not relaunch_studio:
            # Synchronous atomic install (Linux os.replace cleanly swaps running binaries without ETXTBSY)
            if use_user_installer:
                res = subprocess.run(
                    ['/bin/bash', str(installer_sh), '--upgrade'],
                    capture_output=True, text=True, timeout=180.0, check=False,
                )
            else:
                res = subprocess.run(
                    ['cp', '-a', f'{extracted}/.', f'{target_root}/'],
                    capture_output=True, text=True, timeout=180.0, check=False,
                )
            shutil.rmtree(stage_dir, ignore_errors=True)
            if res.returncode != 0:
                err = (res.stderr or res.stdout or f'Tarball installer exited with code {res.returncode}').strip()
                first_err = err.splitlines()[0] if err else 'Tarball install failed'
                return emit(state='error', busy=False, progress=0.0, error=first_err, message=first_err)
            with suppress(OSError):
                asset_path.unlink(missing_ok=True)
                sums_path.unlink(missing_ok=True)
                (cache_root / 'update_check.json').unlink(missing_ok=True)
            return emit(state='done', available=False, busy=False, progress=1.0,
                        message=f'Installed Lull v{state["latest_version"]}!')

        wait_pid = int(studio_pid or 0)
        if use_user_installer:
            swap_cmd = f'{shlex.quote(str(installer_sh))} --upgrade'
        else:
            swap_cmd = f'cp -a {shlex.quote(str(extracted))}/. {shlex.quote(str(target_root))}/'

        log_path = updates_dir / 'last_update.log'
        helper = f"""#!/usr/bin/env bash
set -e
exec >{shlex.quote(str(log_path))} 2>&1
PID={wait_pid}
if [ "$PID" -gt 0 ]; then
  for _ in $(seq 1 40); do
    kill -0 "$PID" 2>/dev/null || break
    sleep 0.25
  done
fi
{swap_cmd}
rm -rf {shlex.quote(str(stage_dir))} {shlex.quote(str(asset_path))} {shlex.quote(str(sums_path))} {shlex.quote(str(cache_root / "update_check.json"))}
exec {shlex.quote(relaunch_bin)} --studio >/dev/null 2>&1 &
"""
        _spawn_detached_helper(helper, updates_dir)
        return emit(state='relaunching',
                    available=False, busy=False, progress=1.0,
                    relaunching=True,
                    message=f'Installing Lull v{state["latest_version"]}…')

    return emit(state='error', busy=False, progress=0.0,
                error=f'Automatic install is not configured for {method}; verified file saved to {asset_path}.',
                message=f'Verified package saved to {asset_path}')


def cli(argv: list[str] | None = None) -> int:
    """CLI entrypoint for `lull update [--check | --apply | --json]`."""
    import argparse

    p = argparse.ArgumentParser(prog='lull update', description='Check for or install Lull updates from GitHub.')
    p.add_argument('--check', action='store_true', help='Force a fresh update check now')
    p.add_argument('--apply', action='store_true', help='Download, verify SHA-256, and install if available')
    p.add_argument('--json', action='store_true', help='Print machine-readable JSON status')
    args = p.parse_args(argv)

    result = check_for_updates(force=True if (args.check or args.apply) else False)
    if args.apply and result.get('available'):
        def _print_progress(st: dict[str, Any]) -> None:
            if not args.json and st.get('message'):
                print(f'lull update: {st["message"]}', flush=True)
        result = apply_update(result, progress_cb=_print_progress, relaunch_studio=False)

    if args.json:
        print(json.dumps(result, ensure_ascii=False, indent=2))
    else:
        print(f'Current version: v{result["current_version"]} ({result["install_label"]})')
        print(f'Latest release:  v{result["latest_version"]}')
        if result.get('latest_commit'):
            print(f'Latest main:     {result["latest_commit"]} — {result.get("commit_summary", "")}')
        print(f'Status:          {result.get("message") or result["state"]}')
        if result.get('available') and not args.apply:
            print('Run `lull update --apply` (or click Download & Install in Settings → Tools) to update.')
    if args.apply:
        return 0 if result.get('state') in ('done', 'relaunching', 'up_to_date') else 1
    return 0 if result.get('state') != 'error' else 1
