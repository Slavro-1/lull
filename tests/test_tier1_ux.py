"""Tier 1 UX & Desktop Citizenship regression tests."""
from __future__ import annotations

from contextlib import redirect_stdout
import io
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from lull_app import config_store, diagnostics, studio, tray
from lull_app.idle.runtime import Runtime

ROOT = Path(__file__).resolve().parents[1]


class Tier1UXTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        runtime = self.root / 'runtime'
        runtime.mkdir(parents=True, exist_ok=True)
        os.chmod(runtime, 0o700)
        env = patch.dict(
            os.environ,
            XDG_CONFIG_HOME=str(self.root / 'config'),
            XDG_CACHE_HOME=str(self.root / 'cache'),
            XDG_RUNTIME_DIR=str(runtime),
        )
        env.start()
        self.addCleanup(env.stop)

    def test_diagnostics_scrubbing_redacts_pii_and_never_uses_qdbus(self):
        home = str(Path.home())
        sample = (
            f'path = {home}/Documents/secret.txt\n'
            'weather_city = "Reykjavik"\n'
            'lat = 64.1466\n'
            'lon = -21.9426\n'
            'ip = 192.168.1.42 and 2001:db8::1 and 127.0.0.1\n'
            'api_token = supersecret123\n'
        )
        scrubbed = diagnostics.scrub_text(sample)
        self.assertNotIn(home, scrubbed)
        self.assertNotIn('Reykjavik', scrubbed)
        self.assertNotIn('64.1466', scrubbed)
        self.assertNotIn('-21.9426', scrubbed)
        self.assertNotIn('192.168.1.42', scrubbed)
        self.assertNotIn('2001:db8::1', scrubbed)
        self.assertNotIn('supersecret123', scrubbed)
        self.assertIn('127.0.0.1', scrubbed)
        self.assertIn('~/', scrubbed)
        self.assertIn('weather_city = "<redacted>"', scrubbed)

        # Ensure copy_to_clipboard NEVER invokes qdbus/Klipper even when only qdbus exists
        with patch.object(diagnostics.shutil, 'which', side_effect=lambda name: '/usr/bin/qdbus' if 'qdbus' in name else None), \
                patch.object(diagnostics.subprocess, 'run') as mock_run:
            ok, detail = diagnostics.copy_to_clipboard('hello')
            self.assertFalse(ok)
            self.assertIn('no CLI clipboard tool found', detail)
            mock_run.assert_not_called()

        # Save + JSON collection works cleanly
        report_json = diagnostics.collect_diagnostics(as_json=True)
        parsed = json.loads(report_json)
        self.assertIn('lull_version', parsed)
        saved = diagnostics.save_diagnostics(report_json)
        self.assertTrue(saved.is_file())
        self.assertEqual(saved.stat().st_mode & 0o777, 0o600)

    def test_indefinite_and_timed_snooze_runtime(self):
        rt = Runtime('x11/:0')
        rt.pause_indefinite()
        self.assertTrue(rt.is_paused_indefinite())
        self.assertEqual(rt.paused_remaining(), float('inf'))

        rt.resume()
        self.assertFalse(rt.is_paused_indefinite())
        self.assertEqual(rt.paused_remaining(), 0.0)

        rt.pause(0.5)
        rem = rt.paused_remaining()
        self.assertGreater(rem, 20.0)
        self.assertLessEqual(rem, 31.0)
        rt.resume()

    def test_onboarding_migration_and_safe_reset(self):
        # Brand new config starts with onboarding_completed = False
        config_store.ensure_studio_settings()
        cfg = config_store.load_studio_settings()
        self.assertFalse(cfg['onboarding_completed'])

        # Existing v3 config without onboarding_completed defaults to True on load
        cfg_path = config_store.studio_config_path()
        cfg_path.write_text('version = 3\nminutes = 15\norder = "sequential"\n', encoding='utf-8')
        loaded = config_store.load_studio_settings()
        self.assertTrue(loaded['onboarding_completed'])
        self.assertEqual(loaded['minutes'], 15)
        self.assertEqual(loaded['order'], 'sequential')

        # Custom forked world dir must survive safe reset while world_params.toml is cleared
        custom_world = cfg_path.parent / 'worlds' / 'my_remix' / 'world.toml'
        custom_world.parent.mkdir(parents=True, exist_ok=True)
        custom_world.write_text('name = "My Remix"\n', encoding='utf-8')
        world_params = cfg_path.parent / 'world_params.toml'
        world_params.write_text('[rainroom]\nintensity = 0.9\n', encoding='utf-8')

        config_store.reset_studio_settings()
        reset_cfg = config_store.load_studio_settings()
        self.assertTrue(reset_cfg['onboarding_completed'])
        self.assertEqual(reset_cfg['minutes'], config_store.DEFAULT_STUDIO_SETTINGS['minutes'])
        self.assertFalse(world_params.exists())
        self.assertTrue(custom_world.is_file())

    def test_cli_playlist_favorites_rotate_and_reset(self):
        with redirect_stdout(io.StringIO()):
            self.assertEqual(studio.cli(['playlist', 'set', 'deep_work']), 0)
            self.assertEqual(studio.cli(['favorites', 'add', 'rainroom']), 0)
            self.assertEqual(studio.cli(['rotate', '20']), 0)
        cfg = config_store.load_studio_settings()
        self.assertEqual(cfg['playlist'], 'deep_work')
        self.assertEqual(cfg['favorites'], ['rainroom'])
        self.assertEqual(cfg['minutes'], 20)

        with redirect_stdout(io.StringIO()):
            self.assertEqual(studio.cli(['favorites', 'remove', 'rainroom']), 0)
            self.assertEqual(studio.cli(['reset', '--yes']), 0)
        cfg2 = config_store.load_studio_settings()
        self.assertEqual(cfg2['playlist'], 'all')
        self.assertEqual(cfg2['favorites'], [])

    def test_symbolic_monochrome_tray_and_snooze_submenu(self):
        w, h, raw = tray.render_tray_image(64)
        self.assertEqual((w, h), (64, 64))
        self.assertEqual(raw[:4], bytes(4))
        opaque = 0
        for i in range(0, len(raw), 4):
            a, r, g, b = raw[i], raw[i + 1], raw[i + 2], raw[i + 3]
            if a > 0:
                opaque += 1
                self.assertEqual((r, g, b), (r, r, r), 'Symbolic tray icon must be monochrome')
        self.assertGreater(opaque, 100)

        from gi.repository import Gio, GLib
        t = tray.Tray(Gio, GLib, GLib.MainLoop(), (w, h, raw))
        self.assertEqual(t.sni_properties['IconName'].unpack(), 'lull-symbolic')
        snooze_children = [t.items[c]['label'].unpack() for c in t.children[t.snooze]]
        self.assertIn('30 minutes', snooze_children)
        self.assertIn('1 hour', snooze_children)
        self.assertIn('2 hours', snooze_children)
        self.assertIn('Until resumed', snooze_children)
        self.assertIn('Resume Auto-Idle', snooze_children)

    def test_desktop_entry_quick_actions_and_icons_staged(self):
        stage_dir = self.root / 'stage'
        subprocess.run(
            ['/usr/bin/python3', '-I', str(ROOT / 'packaging/stage_install.py'),
             '--destdir', str(stage_dir), '--prefix', '/usr'],
            check=True,
        )
        desktop = (stage_dir / 'usr/share/applications/lull.desktop').read_text(encoding='utf-8')
        self.assertIn('StartupWMClass=lull', desktop)
        self.assertIn('Actions=Studio;Saver;Wallpaper;Ambient;Snooze;', desktop)
        for action in ('Studio', 'Saver', 'Wallpaper', 'Ambient', 'Snooze'):
            self.assertIn(f'[Desktop Action {action}]', desktop)
        self.assertTrue((stage_dir / 'usr/share/icons/hicolor/scalable/apps/lull.svg').is_file())
        self.assertTrue((stage_dir / 'usr/share/icons/hicolor/scalable/apps/lull-symbolic.svg').is_file())
        self.assertTrue((stage_dir / 'usr/share/icons/hicolor/scalable/status/lull-symbolic.svg').is_file())


if __name__ == '__main__':
    unittest.main()
