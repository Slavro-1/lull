"""Unit tests for the Q2 Qt 6 Quick Studio binary, JSON-lines bridge, and launcher."""
from __future__ import annotations

import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from lull_app import config_store, qt_bridge, studio

ROOT = Path(__file__).resolve().parents[1]


class TestQt6Studio(unittest.TestCase):
    def test_qt6_studio_binary_and_baked_shaders_exist(self) -> None:
        bin_path = ROOT / 'qt_studio' / 'bin' / 'lull-studio'
        self.assertTrue(bin_path.is_file(), f'Missing {bin_path}')
        self.assertTrue(os.access(bin_path, os.X_OK))
        for qsb in ('kawase_blur.frag.qsb', 'liquid_glass.frag.qsb', 'rounded_card.frag.qsb'):
            p = ROOT / 'qt_studio' / 'shaders' / qsb
            self.assertTrue(p.is_file(), f'Missing compiled shader {p}')
            self.assertGreater(p.stat().st_size, 256)

    def test_find_qt_studio_binary_and_gtk4_override(self) -> None:
        found = studio._find_qt_studio_binary()
        self.assertIsNotNone(found)
        self.assertEqual(found.name, 'lull-studio')

        old = os.environ.get('LULL_STUDIO_BACKEND')
        try:
            os.environ['LULL_STUDIO_BACKEND'] = 'gtk4'
            self.assertIsNone(studio._try_launch_qt_studio(['--studio']))
        finally:
            if old is None:
                os.environ.pop('LULL_STUDIO_BACKEND', None)
            else:
                os.environ['LULL_STUDIO_BACKEND'] = old

    def test_qt_bridge_json_lines_settings_and_world_params_roundtrip(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            env = os.environ.copy()
            env['XDG_CONFIG_HOME'] = td
            env['LULL_QT_BRIDGE_NO_LIVE'] = '1'
            env['PYTHONPATH'] = str(ROOT)

            proc = subprocess.Popen(
                [sys.executable, '-u', '-m', 'lull_app.qt_bridge'],
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                env=env,
            )
            assert proc.stdin and proc.stdout

            def call(req: dict) -> dict:
                proc.stdin.write(json.dumps(req) + '\n')
                proc.stdin.flush()
                line = proc.stdout.readline()
                self.assertTrue(line, 'Bridge closed unexpectedly')
                return json.loads(line)

            try:
                r_init = call({'id': 1, 'op': 'init'})
                self.assertTrue(r_init['ok'])
                self.assertIn('settings', r_init)
                self.assertIn('desktop', r_init)
                self.assertFalse(r_init['settings']['always_show_dock'])
                self.assertFalse(r_init['settings']['reduced_transparency'])

                r_save = call({
                    'id': 2,
                    'op': 'save_settings',
                    'updates': {
                        'world': 'sumi',
                        'always_show_dock': True,
                        'reduced_motion': True,
                        'pacing': 'ultra',
                    },
                })
                self.assertTrue(r_save['ok'])

                r_wp = call({
                    'id': 3,
                    'op': 'save_world_params',
                    'world_params': {'sumi': {'viscosity': 0.72}},
                })
                self.assertTrue(r_wp['ok'])

                r_rel = call({'id': 4, 'op': 'reload_settings'})
                self.assertTrue(r_rel['ok'])
                self.assertEqual(r_rel['settings']['world'], 'sumi')
                self.assertTrue(r_rel['settings']['always_show_dock'])
                self.assertTrue(r_rel['settings']['reduced_motion'])
                self.assertAlmostEqual(r_rel['world_params']['sumi']['viscosity'], 0.72, places=3)

                r_rst = call({'id': 5, 'op': 'reset_all'})
                self.assertTrue(r_rst['ok'])
                self.assertFalse(r_rst['settings']['always_show_dock'])
                self.assertEqual(r_rst['world_params'], {})

                r_quit = call({'id': 6, 'op': 'quit'})
                self.assertTrue(r_quit['ok'])
            finally:
                proc.stdin.close()
                rc = proc.wait(timeout=5)
                self.assertEqual(rc, 0)

    def test_new_comfort_settings_persist_in_config_store(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            cfg = Path(td) / 'studio.toml'
            config_store.save_studio_settings(
                {
                    'always_show_dock': True,
                    'hide_resting_handle': True,
                    'reduced_transparency': True,
                    'reduced_motion': True,
                },
                cfg,
            )
            loaded = config_store.load_studio_settings(cfg)
            self.assertTrue(loaded['always_show_dock'])
            self.assertTrue(loaded['hide_resting_handle'])
            self.assertTrue(loaded['reduced_transparency'])
            self.assertTrue(loaded['reduced_motion'])

    def test_dock_tooltips_zen_recovery_and_exit_shortcuts_wired(self) -> None:
        qml_dir = ROOT / 'qt_studio' / 'qml'
        main_qml = (qml_dir / 'main.qml').read_text(encoding='utf-8')
        shortcuts_qml = (qml_dir / 'sheets' / 'ShortcutsSheet.qml').read_text(encoding='utf-8')
        tour_qml = (qml_dir / 'sheets' / 'TourSheet.qml').read_text(encoding='utf-8')
        ctrl_h = (ROOT / 'qt_studio' / 'src' / 'StudioController.h').read_text(encoding='utf-8')
        manifest = (ROOT / 'installer' / 'program-files.tsv').read_text(encoding='utf-8')

        # New reusable components exist and are packaged in the install manifest
        for rel in ('qt_studio/qml/components/DockIcon.qml', 'qt_studio/qml/components/GlassTooltip.qml'):
            self.assertTrue((ROOT / rel).is_file(), f'Missing {rel}')
            self.assertIn(rel, manifest)

        # Self-explanatory dock controls with Liquid Glass tooltips and zero cryptic zen glyph
        self.assertNotIn('text: "◌"', main_qml)
        self.assertNotIn('text: "⌕"', main_qml)
        self.assertNotIn('text: "⛶"', main_qml)
        self.assertIn('GlassTooltip {', main_qml)
        self.assertIn('tooltipText: "Quick Jump & Search"', main_qml)
        self.assertIn('tooltipText: studio.fullscreen ? "Exit Fullscreen" : "Enter Fullscreen"', main_qml)
        self.assertIn('tooltipText: "Keyboard Shortcuts"', main_qml)

        # Untrappable Zen mode recovery pill & entry hint
        self.assertIn('id: zenRecoveryPill', main_qml)
        self.assertIn('text: "Show Controls"', main_qml)

        # Intuitive exit shortcuts (Ctrl+Q, bare Q outside TextInput, Esc unwind + double-tap guard)
        self.assertIn('sequence: "Ctrl+Q"', main_qml)
        self.assertIn('event.key === Qt.Key_Q', main_qml)
        self.assertIn('function handleEscape(isAutoRepeat)', main_qml)
        self.assertIn('escExitGuardMs', main_qml)
        self.assertIn('Press Esc again or Q to close', main_qml)

        # Controller exposes required Q_INVOKABLE methods for QML
        for method in ('setActiveSheet', 'setZenMode', 'exitFullscreen', 'quitApp', 'showNotice'):
            self.assertIn(f'Q_INVOKABLE void {method}(', ctrl_h)

        # Shortcuts sheet & welcome tour stay in sync
        self.assertIn('Close Lull Studio', shortcuts_qml)
        self.assertIn('Unwind Sheet / Mode / Close', shortcuts_qml)
        self.assertIn('Hide UI (Pure Canvas)', shortcuts_qml)
        self.assertIn('Close Studio (or Esc)', tour_qml)


if __name__ == '__main__':
    unittest.main()
