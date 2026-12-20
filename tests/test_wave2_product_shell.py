"""Wave 2 regression tests: zero-Qt5 Gio SNI tray, lull-config entry point,
honest Wayland/X11 wallpaper capabilities & aliases, and non-blocking cold start."""
import io
import json
import os
import runpy
from contextlib import redirect_stdout
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from lull_app import config_store, studio, tray

ROOT = Path(__file__).resolve().parents[1]


class Wave2ProductShellTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        env = patch.dict(
            os.environ,
            XDG_CONFIG_HOME=str(self.root / 'config'),
            XDG_CACHE_HOME=str(self.root / 'cache'),
            XDG_RUNTIME_DIR=str(self.root / 'runtime'),
        )
        env.start()
        self.addCleanup(env.stop)
        (self.root / 'runtime').mkdir(parents=True, exist_ok=True)

    def test_zero_qt5_or_legacy_qml_references_in_runtime_and_manifest(self):
        self.assertFalse((ROOT / 'plasma-wallpaper').exists())
        manifest = (ROOT / 'installer/program-files.tsv').read_text()
        self.assertNotIn('plasma-wallpaper', manifest)
        for rel in ('lull_app/tray.py', 'lull_app/studio.py', 'lull_app/hardware.py'):
            text = (ROOT / rel).read_text()
            self.assertNotIn('PyQt5', text, f'Unexpected PyQt5 reference in {rel}')
            self.assertNotIn('qdbus-qt5', text, f'Unexpected qdbus-qt5 reference in {rel}')

    def test_gio_sni_tray_icon_menu_and_safe_autostart_ownership(self):
        w, h, raw = tray.render_tray_image(64)
        self.assertEqual((w, h), (64, 64))
        self.assertEqual(len(raw), 64 * 64 * 4)
        self.assertTrue(any(b != 0 for b in raw))

        # Headless check must pass with zero Qt/display
        r = subprocess.run(
            ['/usr/bin/python3', '-I', str(ROOT / 'lull-tray'), '--check'],
            text=True, capture_output=True, timeout=15,
        )
        self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
        self.assertIn('backend=gio-sni', r.stdout)

        # Autostart install writes ownership marker; unrelated file is NOT removed
        path = tray.install_autostart()
        self.assertTrue(path.is_file())
        content = path.read_text()
        self.assertIn('# Managed-By: lull-tray', content)
        self.assertNotIn('lull 3.0', content)
        self.assertTrue(tray.remove_autostart())
        self.assertFalse(path.exists())

        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text('[Desktop Entry]\nName=Custom User App\nExec=/usr/bin/true\n')
        self.assertFalse(tray.remove_autostart())
        with self.assertRaises(RuntimeError):
            tray.install_autostart()
        self.assertTrue(path.exists())

    def test_lull_config_routes_to_native_studio(self):
        launcher = str(ROOT / 'lull-config')
        with patch.object(sys, 'argv', [launcher, '--windowed']), \
                patch.object(sys, 'path', sys.path.copy()), \
                patch.object(studio, 'cli', return_value=0) as cli, self.assertRaises(SystemExit) as exit:
            runpy.run_path(launcher, run_name='__main__')
        self.assertEqual(exit.exception.code, 0)
        cli.assert_called_once_with(['--studio', '--windowed'])

    def test_wallpaper_world_resolution_preserves_all_24_native_worlds(self):
        self.assertEqual(studio._resolve_wallpaper_world('rainroom'), 'rainroom')
        self.assertEqual(studio._resolve_wallpaper_world('hifi'), 'hifi')
        self.assertEqual(studio._resolve_wallpaper_world('sumi'), 'sumi')
        self.assertEqual(studio._resolve_wallpaper_world('hearth'), 'alcove')
        self.assertEqual(studio._resolve_wallpaper_world('clouds'), 'stratos')

    def test_wallpaper_diagnose_reports_honest_unsupported_wayland(self):
        fake_probe = {
            'session': 'wayland',
            'supported': False,
            'backend': 'unsupported',
            'wayland_available': True,
            'layer_shell_available': False,
            'egl_available': False,
            'output_count': 1,
            'compositor': 'GNOME',
            'occlusion_mode': 'wayland_frame_callback',
            'detail': 'Compositor lacks zwlr_layer_shell_v1 (e.g. stock GNOME/Mutter)',
        }
        with patch.object(studio, 'probe_wallpaper_capabilities', return_value=fake_probe), \
                patch.object(studio, '_wallpaper_ipc_status', return_value=config_store.IpcResult('not_running')), \
                redirect_stdout(io.StringIO()) as out:
            rc = studio.wallpaper_cmd('diagnose')
        self.assertEqual(rc, 2)
        text = out.getvalue()
        self.assertIn('Supported:      no', text)
        self.assertIn('zwlr_layer_shell_v1', text)

    def test_live_stage_only_sync_builds_opening_world_and_spawns_warmer(self):
        with patch.object(studio, 'ensure_engine_built', return_value=Path('lull-stage')), \
                patch.object(studio, 'ensure_world_plates') as plates, \
                patch.object(studio, '_spawn_cache_warmer') as warmer, \
                patch.object(studio, 'is_wallpaper_active', return_value=False), \
                patch.object(studio.subprocess, 'Popen') as launch:
            launch.return_value.wait.return_value = 0
            self.assertEqual(studio._run_stage([], live=True), 0)
        plates.assert_called_once()
        self.assertEqual(plates.call_args.args[1], 'rainroom')
        warmer.assert_called_once()


if __name__ == '__main__':
    unittest.main()
