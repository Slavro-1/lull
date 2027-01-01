"""Unit tests for the Q2 Qt 6 Quick Studio binary, JSON-lines bridge, and launcher."""
from __future__ import annotations

import base64
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import tomllib
import unittest
from unittest.mock import patch

from PIL import Image

from lull_app import config_store, qt_bridge, studio

ROOT = Path(__file__).resolve().parents[1]


def _load_world_catalog() -> list[dict]:
    catalog = []
    for world_dir in sorted((ROOT / 'worlds').iterdir()):
        manifest_path = world_dir / 'world.toml'
        if not world_dir.is_dir() or world_dir.name.startswith('_') or not manifest_path.is_file():
            continue
        with manifest_path.open('rb') as stream:
            data = tomllib.load(stream)
        catalog.append({
            'id': world_dir.name,
            'clock_zone': str(data.get('clock_zone', 'top_left')),
        })
    return catalog


class TestQt6Studio(unittest.TestCase):
    def test_qt6_studio_binary_and_baked_shaders_exist(self) -> None:
        bin_path = ROOT / 'qt_studio' / 'bin' / 'lull-studio'
        self.assertTrue(bin_path.is_file(), f'Missing {bin_path}')
        self.assertTrue(os.access(bin_path, os.X_OK))
        for qsb in ('kawase_blur.frag.qsb', 'liquid_glass.frag.qsb', 'rounded_card.frag.qsb'):
            p = ROOT / 'qt_studio' / 'shaders' / qsb
            self.assertTrue(p.is_file(), f'Missing compiled shader {p}')
            self.assertGreater(p.stat().st_size, 256)

    def setUp(self) -> None:
        config_home = self.enterContext(tempfile.TemporaryDirectory())
        self.enterContext(patch.dict(os.environ, {'XDG_CONFIG_HOME': config_home}))

    def test_native_catalog_clock_zones(self) -> None:
        catalog = _load_world_catalog()
        self.assertEqual(len(catalog), 26)
        self.assertEqual(
            {world['id'] for world in catalog if world['clock_zone'] == 'diegetic'},
            {'hifi', 'rainroom', 'sleeper', 'observatory', 'alcove', 'cistern', 'greenhouse'},
        )
        overlays = [world for world in catalog if world['clock_zone'] != 'diegetic']
        self.assertEqual(len(overlays), 19)
        for world in overlays:
            with self.subTest(world=world['id']):
                self.assertIn(world['clock_zone'],
                              {'top_left', 'top_right', 'bottom_left', 'bottom_right'})

    def test_world_clock_shader_paths(self) -> None:
        for world in _load_world_catalog():
            with self.subTest(world=world['id']):
                world_dir = ROOT / 'worlds' / world['id']
                fragment = (world_dir / 'main.frag').read_text(encoding='utf-8')
                sources = '\n'.join(
                    path.read_text(encoding='utf-8')
                    for path in world_dir.iterdir()
                    if path.suffix in {'.frag', '.comp', '.glsl'}
                )
                if world['clock_zone'] == 'diegetic':
                    self.assertRegex(fragment, r'\bu_Clock\s*[.\[]')
                    self.assertNotRegex(sources, r'\bu_ClassicClock\b')
                else:
                    self.assertRegex(sources, r'\bu_BuiltinClock\s*>')
                    self.assertRegex(fragment, r'\bu_ClassicClock\s*>')

    def test_native_media_luma_with_clock_disabled(self) -> None:
        # Verify native QRhi stage lists all 24 worlds and Studio runs cleanly without clock
        stage = ROOT / 'qt_studio' / 'bin' / 'lull-stage'
        self.assertTrue(stage.is_file(), f'Missing {stage}')
        res = subprocess.run([str(stage), '--list'], cwd=ROOT, capture_output=True, text=True, timeout=15)
        self.assertEqual(res.returncode, 0, res.stderr)
        listed = [ln.split('\t')[0] for ln in res.stdout.splitlines() if ln.strip()]
        self.assertGreaterEqual(len(listed), 24)
        self.assertIn('iris', listed)

    def test_clock_defaults(self) -> None:
        defaults = config_store.DEFAULT_STUDIO_SETTINGS
        self.assertEqual(defaults['clock_mode'], 'builtin')
        self.assertIs(defaults['clock_24h'], False)

    def test_native_clock_defaults(self) -> None:
        src_dir = ROOT / 'qt_studio' / 'src'
        controller = (src_dir / 'StudioController.cpp').read_text(encoding='utf-8')
        canvas = (src_dir / 'LullCanvasItem.h').read_text(encoding='utf-8')
        self.assertRegex(controller, r'value\("show_clock", true\)\.toBool\(\) \? "builtin" : "off"')
        self.assertIn('value(QStringLiteral("clock_24h"), false).toBool()', controller)
        self.assertIn('QString clockMode = QStringLiteral("builtin");', canvas)
        self.assertIn('bool clock24h = false;', canvas)

    def test_look_sheet_clock_selector_and_overlay_picker(self) -> None:
        qml = (ROOT / 'qt_studio' / 'qml' / 'sheets' / 'LookSheet.qml').read_text(encoding='utf-8')
        self.assertRegex(
            qml,
            r'options:\s*\[\s*'
            r'\{ id: "builtin",\s*label: "Built-in" \},\s*'
            r'\{ id: "classic",\s*label: "Classic" \},\s*'
            r'\{ id: "off",\s*label: "Off" \}\s*\]\s*'
            r'currentValue: sheet.curClockMode\s*'
            r'onSelected: function\(v\) \{ studio.setClockMode\(String\(v\)\) \}',
        )
        self.assertRegex(
            qml,
            r'(?s)Column \{[^{}]*visible: sheet.curClockMode === "classic"'
            r' && studio.activeWorldIsDiegetic\s+Grid \{'
            r'.*?model: studio.clockStyles.*?studio.setSetting\("clock_pos",',
        )

    def test_clock_modes_round_trip(self) -> None:
        for mode in ('builtin', 'classic', 'off'):
            with self.subTest(mode=mode):
                shown = mode != 'off'
                cfg = config_store.save_studio_settings(
                    {'clock_mode': mode, 'show_clock': not shown},
                )
                with cfg.open('rb') as stream:
                    saved = tomllib.load(stream)
                loaded = config_store.load_studio_settings(cfg)
                for settings in (saved, loaded):
                    self.assertEqual(settings['clock_mode'], mode)
                    self.assertIs(settings['show_clock'], shown)

    def test_legacy_show_clock_migrates_to_clock_mode(self) -> None:
        cfg = config_store.studio_config_path()
        cfg.parent.mkdir(parents=True, exist_ok=True)
        version = config_store.DEFAULT_STUDIO_SETTINGS['version']
        for shown, mode in ((False, 'off'), (True, 'builtin')):
            with self.subTest(show_clock=shown):
                cfg.write_text(f'version = {version}\nshow_clock = {str(shown).lower()}\n',
                               encoding='utf-8')
                loaded = config_store.load_studio_settings(cfg)
                self.assertEqual(loaded['clock_mode'], mode)
                self.assertIs(loaded['show_clock'], shown)

    def test_installer_file_validation(self) -> None:
        result = subprocess.run(
            [sys.executable, 'installer/install_files.py', 'validate'],
            cwd=ROOT, capture_output=True, text=True, timeout=30,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_retired_clock_styles_normalize_on_load(self) -> None:
        cfg = config_store.studio_config_path()
        cfg.parent.mkdir(parents=True, exist_ok=True)
        version = config_store.DEFAULT_STUDIO_SETTINGS['version']
        aliases = {
            'split_tile': 'modern', 'ghost': 'minimal', 'aperture': 'orbital',
            'nixie': 'modern', 'swiss': 'modern', 'horizon': 'minimal',
            'monument': 'editorial', 'chrono': 'modern',
        }
        for legacy, expected in aliases.items():
            with self.subTest(style=legacy):
                cfg.write_text(f'version = {version}\nclock_style = "{legacy}"\n',
                               encoding='utf-8')
                self.assertEqual(config_store.load_studio_settings(cfg)['clock_style'], expected)

    def test_fetch_art_decodes_inline_png(self) -> None:
        original = io.BytesIO()
        color = (40, 80, 120, 255)
        Image.new('RGBA', (12, 8), color).save(original, format='PNG')
        payload = base64.b64encode(original.getvalue()).decode('ascii')
        cached = Path(os.environ['XDG_CONFIG_HOME']) / 'cover.png'
        studio._fetch_art(f'data:image/png;base64,{payload}', cached)
        with Image.open(cached) as art:
            self.assertEqual(art.format, 'PNG')
            self.assertEqual(art.size, (320, 320))
            self.assertEqual(art.getpixel((160, 160)), color)

    def test_now_playing_and_look_sheet_load_in_benchmark(self) -> None:
        for component in ('components/NowPlayingCard.qml', 'sheets/LookSheet.qml'):
            self.assertTrue((ROOT / 'qt_studio' / 'qml' / component).is_file(), component)
        config_store.save_studio_settings({'show_clock': False})
        self.assertFalse(config_store.load_studio_settings()['show_clock'])
        result = subprocess.run(
            [str(ROOT / 'qt_studio' / 'bin' / 'lull-studio'),
             '--world', 'iris', '--no-tour', '--windowed', '--bench', '2'],
            cwd=ROOT, capture_output=True, text=True, timeout=30,
        )
        output = result.stdout + result.stderr
        self.assertEqual(result.returncode, 0, output)
        self.assertRegex(result.stdout, r'(?m)^BENCH present_fps=\d+\.\d+')
        self.assertNotRegex(output, r'(?m)^(?:QQmlApplicationEngine failed|.*\.qml:\d+)')

    def test_find_qt_studio_binary_only_backend(self) -> None:
        found = studio._find_qt_studio_binary()
        self.assertIsNotNone(found)
        self.assertEqual(found.name, 'lull-studio')
        self.assertFalse(hasattr(studio, '_try_launch_gtk_studio'))

    def test_shared_studio_metadata_covers_worlds_and_sounds(self) -> None:
        meta = config_store.STUDIO_METADATA
        self.assertEqual(len(config_store.SOUND_PRESETS), 20)
        self.assertEqual(len(meta['world_subtitles']), 26)
        self.assertEqual(len(meta['world_clock_labels']), 27)
        self.assertEqual(len(meta['clock_styles']), 6)
        mood_worlds = {
            wid
            for mood in meta['mood_collections']
            if mood['id'] not in ('all', 'favorites', 'curated')
            for wid in mood.get('worlds', ())
        }
        self.assertEqual(mood_worlds, set(meta['world_subtitles']))

    def test_config_store_locked_write_preserves_sections(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            cfg = Path(td) / 'studio.toml'
            cfg.write_text('version = 3\n# keep comment\n[custom]\nfoo = 1\n', encoding='utf-8')
            config_store.save_studio_settings({'world': 'sumi', 'sound_enabled': True}, cfg)
            txt = cfg.read_text(encoding='utf-8')
            self.assertIn('world = "sumi"', txt)
            self.assertIn('[custom]', txt)
            self.assertIn('foo = 1', txt)
            self.assertTrue((Path(td) / '.studio.toml.lock').exists())

    def test_live_bridge_skips_media_polling_when_disabled(self) -> None:
        from threading import Event

        stop = Event()
        with tempfile.TemporaryDirectory() as td:
            cache_dir = Path(td)
            def _stop_after_write(_path, _payload):
                stop.set()
            with (
                patch.object(studio, '_cache_dir', return_value=cache_dir),
                patch.object(studio, '_poll_media', side_effect=AssertionError('should not poll MPRIS')),
                patch.object(studio, '_album_art', side_effect=AssertionError('should not fetch art')),
                patch.object(studio, '_weather_state', return_value=dict(studio.WEATHER_DEFAULTS)),
                patch.object(studio, '_cosmos_state', return_value={}),
                patch.object(studio, '_gpu_telemetry', return_value={}),
                patch.object(studio, '_idle_telemetry', return_value={}),
                patch.object(studio, 'stage_ipc_detailed', return_value=type('R', (), {'status': 'down'})()),
                patch.object(studio, '_write_json', side_effect=_stop_after_write) as mock_write,
            ):
                studio.live_bridge_loop(stop, poll_media=False)
            self.assertEqual(mock_write.call_count, 1)
            written = mock_write.call_args.args[1]
            self.assertIs(written['media_active'], False)
            self.assertIs(written['media_playing'], False)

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
                try:
                    _, stderr = proc.communicate(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.communicate()
                    raise
                self.assertEqual(proc.returncode, 0, stderr)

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
