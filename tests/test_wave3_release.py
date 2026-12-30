"""Focused regression tests for Wave 3 release readiness fixes."""
from __future__ import annotations

from contextlib import redirect_stderr, redirect_stdout
import io
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import tomllib
import unittest
from unittest.mock import patch
from xml.etree import ElementTree

from lull_app import config_store, settings, studio, tray, version
from lull_app.idle import watcher

ROOT = Path(__file__).resolve().parent.parent


class TestWave3Release(unittest.TestCase):
    def test_canonical_version_file_and_module(self):
        ver_file = ROOT / 'VERSION'
        self.assertTrue(ver_file.is_file())
        self.assertEqual(ver_file.read_text(encoding='utf-8').strip(), '2.0.6')
        self.assertEqual(version.VERSION, '2.0.6')
        self.assertEqual(version._FALLBACK_VERSION, '2.0.6')

    def test_linux_package_identity(self):
        packaging = ROOT / 'packaging'
        deb = (packaging / 'build-deb.sh').read_text()
        self.assertIn('Package: lull', deb.splitlines())
        self.assertIn('bundle_qt_linux.py', deb)
        self.assertIn('libwayland-client0', deb)
        self.assertIn('bundle_qt_linux.py', (packaging / 'build-tarball.sh').read_text())
        cmake = (ROOT / 'CMakeLists.txt').read_text(encoding='utf-8')
        self.assertGreaterEqual(cmake.count('$ORIGIN/../qt6/lib'), 2)
        pages_wf = (ROOT / '.github/workflows/pages.yml').read_text(encoding='utf-8')
        self.assertNotIn('edited', pages_wf)
        arch = (packaging / 'arch/PKGBUILD').read_text().splitlines()
        self.assertIn('pkgname=lull', arch)
        self.assertIn(f'pkgver={version.VERSION}', arch)
        self.assertIn("license=('GPL-3.0-or-later' 'CC-BY-NC-SA-4.0' 'HPND-sell-variant')", arch)
        self.assertIn("  'qt6-wayland'", arch)
        fedora = (packaging / 'fedora/lull.spec').read_text()
        self.assertRegex(fedora, r'(?m)^Name:[ \t]+lull$')
        self.assertRegex(fedora, r'(?m)^Version:[ \t]+' + re.escape(version.VERSION) + r'$')
        self.assertRegex(fedora, r'(?m)^Requires:[ \t]+qt6-qtwayland$')
        self.assertRegex(
            fedora, r'(?m)^License:[ \t]+GPL-3\.0-or-later AND CC-BY-NC-SA-4\.0 AND HPND-sell-variant$',
        )
        app_id = 'io.github.slavro_1.lull'
        appstream = ElementTree.parse(packaging / f'{app_id}.metainfo.xml')
        self.assertEqual(appstream.findtext('id'), app_id)
        self.assertEqual(appstream.findtext('launchable'), 'lull.desktop')
        self.assertEqual(appstream.findtext('metadata_license'), 'CC0-1.0')
        self.assertEqual(appstream.findtext('project_license'), 'GPL-3.0-or-later AND CC-BY-NC-SA-4.0')
        self.assertEqual(appstream.find('releases/release').attrib['version'], version.VERSION)

    def test_idle_audio_blocker_ignores_speech_dispatcher_and_lull(self):
        from lull_app.idle import session as idle_session

        sinks_running = '183\talsa_output.pci\tPipeWire\ts32le 2ch 48000Hz\tRUNNING\n'
        dummy_and_lull = (
            'Sink Input #271\n'
            '\tCorked: no\n'
            '\tMute: no\n'
            '\tProperties:\n'
            '\t\tapplication.name = "speech-dispatcher-dummy"\n'
            '\t\tapplication.process.binary = "sd_dummy"\n'
            'Sink Input #806\n'
            '\tCorked: no\n'
            '\tMute: no\n'
            '\tProperties:\n'
            '\t\tapplication.name = "lull-stage"\n'
            '\t\tapplication.process.binary = "lull-stage"\n'
        )
        with patch.object(idle_session, 'output', side_effect=[sinks_running, dummy_and_lull]):
            self.assertFalse(idle_session.active_audio_stream())

        external_media = dummy_and_lull + (
            'Sink Input #799\n'
            '\tCorked: no\n'
            '\tMute: no\n'
            '\tProperties:\n'
            '\t\tapplication.name = "Firefox"\n'
            '\t\tapplication.process.binary = "firefox-bin"\n'
        )
        with patch.object(idle_session, 'output', side_effect=[sinks_running, external_media]):
            self.assertTrue(idle_session.active_audio_stream())

        with patch.object(watcher, 'CHARGING_ONLY', False, create=True), \
             patch.object(watcher, 'BLOCK_ON_AUDIO', True, create=True), \
             patch.object(watcher, 'BLOCK_ON_GAMEPAD', False, create=True), \
             patch.object(idle_session, 'blockers', side_effect=lambda *_: []), \
             patch.object(watcher, 'lid_open', return_value=True), \
             patch.object(watcher, 'on_ac', return_value=True), \
             patch.object(idle_session, 'fullscreen_window_active', return_value=False), \
             patch.object(watcher, 'gamepad_connected', return_value=False), \
             patch.object(idle_session, 'active_audio_stream', return_value=True):
            self.assertIn('active audio playback', watcher.conditions(None, saver_running=False))
            self.assertNotIn('active audio playback', watcher.conditions(None, saver_running=True))

    def test_release_license_notices(self):
        licenses = ('GPL-3.0-or-later', 'CC-BY-NC-SA-4.0', 'HPND-sell-variant', 'CC0-1.0')
        notice = (ROOT / 'LICENSE').read_text(encoding='utf-8')
        reuse = tomllib.loads((ROOT / 'REUSE.toml').read_text(encoding='utf-8'))
        debian = (ROOT / 'packaging/debian-copyright').read_text(encoding='utf-8')
        self.assertEqual(reuse['version'], 1)
        self.assertTrue(debian.startswith(
            'Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/\n',
        ))
        for license_id in licenses:
            with self.subTest(license=license_id):
                license_path = f'LICENSES/{license_id}.txt'
                self.assertTrue((ROOT / license_path).read_text(encoding='utf-8').strip())
                self.assertIn(license_path, notice)
                self.assertIn(license_id, {a['SPDX-License-Identifier'] for a in reuse['annotations']})
                self.assertIn(f'License: {license_id}\n', debian)

    @unittest.skipUnless(shutil.which('appstreamcli'), 'appstreamcli is unavailable')
    def test_appstream_validation(self):
        metainfo = ROOT / 'packaging/io.github.slavro_1.lull.metainfo.xml'
        proc = subprocess.run(
            ['appstreamcli', 'validate', '--no-net', str(metainfo)], capture_output=True, text=True,
        )
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)

    def test_lull_cli_help_and_version(self):
        for flag in ('-h', '--help'):
            proc = subprocess.run([str(ROOT / 'lull'), flag], capture_output=True, text=True)
            self.assertEqual(proc.returncode, 0, proc.stderr)
            for token in ('--studio', '--world NAME', '--windowed', '--wallpaper',
                          'wallpaper diagnose', '--ambient', 'ctl', 'export',
                          'lull-config',
                          'lull-idle', 'lull-tray'):
                self.assertIn(token, proc.stdout)

        for flag in ('-V', '--version'):
            proc = subprocess.run([str(ROOT / 'lull'), flag], capture_output=True, text=True)
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertEqual(proc.stdout.strip(), f'Lull {version.VERSION}')

    def test_lull_config_help_and_version(self):
        for flag in ('-h', '--help'):
            proc = subprocess.run([str(ROOT / 'lull-config'), flag], capture_output=True, text=True)
            self.assertEqual(proc.returncode, 0, proc.stderr)
            self.assertIn('usage: lull-config [--windowed | ...]', proc.stdout)
            self.assertIn('Lull Studio', proc.stdout)
            self.assertIn('--windowed', proc.stdout)

        proc = subprocess.run([str(ROOT / 'lull-config'), '--version'], capture_output=True, text=True)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(proc.stdout.strip(), f'lull-config {version.VERSION}')

    def test_lull_tray_help_and_version(self):
        proc = subprocess.run([str(ROOT / 'lull-tray'), '--help'], capture_output=True, text=True)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn('--install-autostart', proc.stdout)
        self.assertIn('--remove-autostart', proc.stdout)
        self.assertIn('--version', proc.stdout)
        self.assertIn('autostart desktop entry', proc.stdout)

        ver = subprocess.run([str(ROOT / 'lull-tray'), '--version'], capture_output=True, text=True)
        self.assertEqual(ver.returncode, 0, ver.stderr)
        self.assertEqual(ver.stdout.strip(), f'lull-tray {version.VERSION}')

    def test_weather_defaults_are_opt_in(self):
        self.assertFalse(config_store.DEFAULT_STUDIO_SETTINGS['weather_enabled'])
        self.assertFalse(config_store.DEFAULT_STUDIO_SETTINGS['show_weather'])

    def test_cosmos_and_resolve_coords_never_geolocate_by_default(self):
        cfg = dict(config_store.DEFAULT_STUDIO_SETTINGS)
        with tempfile.TemporaryDirectory() as tmp:
            cache = Path(tmp)
            with patch.object(studio, 'urlopen') as fetch:
                self.assertEqual(studio._resolve_coords(cache, cfg), (0.0, 0.0, ''))
                fetch.assert_not_called()

            with patch.object(studio, '_resolve_coords') as geo, \
                    patch.object(studio, '_fetch_cosmos', return_value={'kp_index': 2.0, 'kp_norm': 2.0 / 9.0}) as cosmos:
                state = studio._cosmos_state(cache, cfg)
                geo.assert_not_called()
                cosmos.assert_called_once_with(0.0, 0.0)
                self.assertTrue(state['cosmos_valid'])

    def test_resolve_coords_uses_https_geojs_when_opted_in(self):
        cfg = dict(config_store.DEFAULT_STUDIO_SETTINGS, weather_enabled=True)
        payload = json.dumps({'latitude': '52.52', 'longitude': '13.405', 'city': 'Berlin'}).encode()
        with tempfile.TemporaryDirectory() as tmp:
            cache = Path(tmp)
            with patch.object(studio, 'urlopen', return_value=io.BytesIO(payload)) as fetch:
                lat, lon, city = studio._resolve_coords(cache, cfg)
            url = fetch.call_args.args[0]
            self.assertTrue(url.startswith('https://get.geojs.io/v1/ip/geo.json'))
            self.assertAlmostEqual(lat, 52.52)
            self.assertAlmostEqual(lon, 13.405)
            self.assertEqual(city, 'Berlin')

    def test_lull_offline_skips_all_external_http(self):
        cfg = dict(config_store.DEFAULT_STUDIO_SETTINGS, weather_enabled=True)
        with tempfile.TemporaryDirectory() as tmp, patch.dict('os.environ', {'LULL_OFFLINE': '1'}):
            cache = Path(tmp)
            with patch.object(studio, 'urlopen') as fetch, \
                    patch.object(studio, '_fetch_weather') as fetch_w, \
                    patch.object(studio, '_fetch_cosmos') as fetch_c:
                self.assertEqual(studio._resolve_coords(cache, cfg), (0.0, 0.0, ''))
                self.assertFalse(studio._weather_state(cache, cfg)['weather_valid'])
                self.assertEqual(studio._cosmos_state(cache, cfg)['cosmos_status'], 'offline')
                fetch.assert_not_called()
                fetch_w.assert_not_called()
                fetch_c.assert_not_called()

    def test_watcher_login_entry_detection_is_prefix_agnostic(self):
        for exec_line in (
            'Exec=/usr/bin/lull-idle --autostart',
            'Exec=/usr/local/bin/lull-idle --autostart',
            f'Exec={Path.home() / ".local/bin/lull-idle"} --autostart',
        ):
            with self.subTest(exec_line=exec_line), tempfile.TemporaryDirectory() as tmp:
                desktop = Path(tmp) / 'lull-idle.desktop'
                desktop.write_text(f'[Desktop Entry]\n{exec_line}\n', encoding='utf-8')
                out = io.StringIO()
                with patch.object(watcher, 'startup_entry', return_value=desktop), \
                        patch.object(watcher, 'IDLE_MIN', 13, create=True), \
                        patch.object(watcher, 'IDLE_ENABLED', True, create=True), \
                        patch.object(watcher, 'CHARGING_ONLY', True, create=True), \
                        patch.object(watcher, 'pick_backend', return_value=None), \
                        patch.object(watcher, 'conditions', return_value=[]), \
                        redirect_stdout(out):
                    watcher.report(None)
                self.assertIn('Login entry: installed', out.getvalue())

        with tempfile.TemporaryDirectory() as tmp:
            desktop = Path(tmp) / 'lull-idle.desktop'
            desktop.write_text('[Desktop Entry]\nExec=/usr/bin/lull-idle --autostart\nHidden=true\n',
                               encoding='utf-8')
            out = io.StringIO()
            with patch.object(watcher, 'startup_entry', return_value=desktop), \
                    patch.object(watcher, 'IDLE_MIN', 13, create=True), \
                    patch.object(watcher, 'IDLE_ENABLED', True, create=True), \
                    patch.object(watcher, 'CHARGING_ONLY', True, create=True), \
                    patch.object(watcher, 'pick_backend', return_value=None), \
                    patch.object(watcher, 'conditions', return_value=[]), \
                    redirect_stdout(out):
                watcher.report(None)
            self.assertIn('enable Auto-Idle in Lull Studio or reinstall', out.getvalue())

    def test_ensure_engine_built_without_makefile(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            binary = root / 'qt_studio' / 'bin' / 'lull-stage'
            with self.assertRaisesRegex(FileNotFoundError, 'package'):
                studio.ensure_engine_built(root)
            binary.parent.mkdir(parents=True, exist_ok=True)
            binary.write_bytes(b'bin')
            with patch.object(studio.subprocess, 'run') as run:
                self.assertEqual(studio.ensure_engine_built(root), binary.resolve())
                run.assert_not_called()

    def test_tray_recognizes_usr_bin_autostart(self):
        with tempfile.TemporaryDirectory() as tmp:
            desktop = Path(tmp) / 'lull-tray.desktop'
            desktop.write_text(
                '[Desktop Entry]\nName=Lull Tray\nExec=/usr/bin/lull-tray\n',
                encoding='utf-8',
            )
            self.assertTrue(tray._is_owned_autostart(desktop))

    def test_idle_telemetry_silences_invalid_setting_warnings(self):
        with tempfile.TemporaryDirectory() as tmp:
            cfg = Path(tmp) / 'settings.toml'
            cfg.write_text('charging_only = 123\nidle_minutes = 15\n', encoding='utf-8')
            err_quiet = io.StringIO()
            err_strict = io.StringIO()
            with patch.object(settings, 'FILE', cfg):
                with redirect_stderr(err_quiet):
                    data = settings.load(quiet=True)
                with redirect_stderr(err_strict):
                    settings.load()
            self.assertEqual(data['idle_minutes'], 15)
            self.assertEqual(err_quiet.getvalue(), '')
            self.assertIn('charging_only', err_strict.getvalue())


if __name__ == '__main__':
    unittest.main()
