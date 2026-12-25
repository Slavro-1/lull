import io
import json
import os
from contextlib import ExitStack, redirect_stderr, redirect_stdout
from pathlib import Path
import socket
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

from lull_app import config_store, studio, tray


class Wave1TruthTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        env = patch.dict(os.environ, XDG_CONFIG_HOME=folder.name, XDG_RUNTIME_DIR=folder.name)
        env.start()
        self.addCleanup(env.stop)

    def test_audio_roundtrip_and_menu_parity(self):
        store = config_store
        path = store.studio_config_path()
        path.parent.mkdir()
        path.write_text(
            'version = 3\nsound_preset = "night"\nsound_layer2 = "rain_window"\npacing = "flow"\n'
        )
        settings = store.load_studio_settings()
        self.assertEqual(settings['sound_preset'], 'orchard_dusk')
        self.assertEqual(settings['sound_layer2'], 'window_rain')
        self.assertEqual(settings['pacing'], 'ultra')
        self.assertFalse(settings['audio_reactive'])
        store.save_studio_settings(dict(sound_layer2='rain_window', sound_layer2_volume=0.0,
                                        audio_reactive=True, pacing='still'))
        settings = store.load_studio_settings()
        self.assertEqual(settings['sound_layer2'], 'window_rain')
        self.assertEqual(settings['sound_layer2_volume'], 0.0)
        self.assertTrue(settings['audio_reactive'])
        self.assertEqual(settings['pacing'], 'silent')
        self.assertIn('sound_layer2 = "window_rain"', path.read_text())
        self.assertEqual(store.normalize_sound_preset('', allow_none=True), 'none')
        self.assertEqual(store.normalize_sound_preset('', allow_auto=True), 'auto')
        self.assertEqual(tuple(dict(tray.PACING_CHOICES)), store.PACING_MODES)

    def test_ambient_startup_respects_explicit_and_saved_mute(self):
        launch_cases = [
            (None, [], '--sound'),
            (False, [], '--no-sound'),
            (False, ['--preset', 'night', '--layer2', 'rain_window'], '--sound'),
            (True, ['--preset', 'night', '--layer2', 'rain_window', '--no-sound'], '--no-sound'),
        ]
        for saved, args, flag in launch_cases:
            with self.subTest(saved=saved, args=args):
                config_store.studio_config_path().unlink(missing_ok=True)
                if saved is not None:
                    config_store.save_studio_settings(dict(sound_enabled=saved, sound_layer2_volume=0.0))
                with patch.object(studio, 'ensure_engine_built', return_value=Path('lull-stage')), \
                        patch.object(studio.subprocess, 'run') as run:
                    run.return_value.returncode = 0
                    self.assertEqual(studio.ambient_cmd(['--foreground', *args]), 0)
                command = run.call_args.args[0]
                self.assertIn(flag, command)
                self.assertEqual(config_store.load_studio_settings()['sound_enabled'], flag == '--sound')
                if args:
                    self.assertEqual(command[command.index('--sound-preset') + 1], 'orchard_dusk')
                    self.assertEqual(command[command.index('--layer2') + 1], 'window_rain')
                self.assertEqual(command[command.index('--layer2-volume') + 1], '0.35' if saved is None else '0.0')

    def test_stage_forwards_playback_mute_and_capture_independently(self):
        config_store.save_studio_settings(dict(sound_enabled=False, audio_reactive=True,
                                                sound_layer2='night', sound_layer2_volume=0.7))
        with patch.object(studio, 'ensure_engine_built', return_value=Path('lull-stage')), \
                patch.object(studio, 'ensure_world_plates'), \
                patch.object(studio, 'is_wallpaper_active', return_value=False), \
                patch.object(studio.subprocess, 'Popen') as launch:
            launch.return_value.wait.return_value = 0
            self.assertEqual(studio._run_stage([], live=False), 0)
        command = launch.call_args.args[0]
        self.assertIn('--no-sound', command)
        self.assertIn('--audio-reactive', command)
        self.assertEqual(command[command.index('--layer2') + 1], 'orchard_dusk')
        self.assertEqual(command[command.index('--layer2-volume') + 1], '0.7')

    def test_ipc_transport_outcomes_and_ctl_codes(self):
        path = config_store.ipc_socket_path()
        cases = [
            (b'{"ok":true}\n', 'ok', 0),
            (b'{"ok":false,"error":"bad world"}\n', 'rejected', 2),
            (b'bad json\n', 'protocol_error', 5),
            (b'', 'protocol_error', 5),
            (None, 'timeout', 4),
        ]
        absent = config_store.stage_ipc_detailed('status')
        self.assertEqual(absent.status, 'not_running')
        with socket.socket(socket.AF_UNIX) as inactive:
            inactive.bind(str(path))
        refused = config_store.stage_ipc_detailed('status')
        self.assertEqual(refused.status, 'not_running')
        with redirect_stderr(io.StringIO()) as err:
            self.assertEqual(studio.ctl_cmd(['--ambient', 'status']), 3)
        self.assertIn('ambient daemon is not running', err.getvalue())
        for reply, status, code in cases:
            with self.subTest(status=status, reply=reply), socket.socket(socket.AF_UNIX) as server:
                path.unlink(missing_ok=True)
                server.bind(str(path))
                server.listen()
                release = threading.Event()

                def respond():
                    with ExitStack() as clients:
                        for _ in range(2):
                            client, _ = server.accept()
                            clients.enter_context(client)
                            with client.makefile('rb') as reader:
                                reader.readline()
                            if reply is not None:
                                client.sendall(reply)
                                client.shutdown(socket.SHUT_WR)
                        if reply is None:
                            release.wait(2)

                worker = threading.Thread(target=respond, daemon=True)
                worker.start()
                try:
                    result = config_store.stage_ipc_detailed('status', timeout=0.05)
                    self.assertEqual(result.status, status)
                    with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()) as err:
                        self.assertEqual(studio.ctl_cmd(['status', '--timeout', '0.05']), code)
                    if status == 'rejected':
                        self.assertIn('bad world', err.getvalue())
                    if status == 'timeout':
                        self.assertIn('request may still be pending', err.getvalue())
                finally:
                    release.set()
                    worker.join(2)

    def test_busy_stage_ambient_and_wallpaper_do_not_launch(self):
        busy = config_store.IpcResult('timeout')
        with patch.object(studio, 'stage_ipc_detailed', return_value=busy), \
                patch.object(studio, 'launch_stage') as stage, \
                patch.object(studio, 'ensure_engine_built') as build, \
                patch.object(studio, '_start_native_wallpaper_detached') as wallpaper, \
                redirect_stderr(io.StringIO()):
            self.assertEqual(studio.main(['--studio']), 4)
            self.assertEqual(studio.ambient_cmd([]), 4)
            self.assertEqual(studio.wallpaper_cmd('apply', 'alcove'), 4)
        stage.assert_not_called()
        build.assert_not_called()
        wallpaper.assert_not_called()

    def test_export_flags_and_real_output_check(self):
        calls = []

        def render(args, *, live):
            self.assertFalse(live)
            calls.append(args)
            flag = next(arg for arg in args if arg.startswith('--export-'))
            Path(args[args.index(flag) + 1]).write_bytes(b'frame')
            return 0

        png = self.root / 'snapshot.png'
        mp4 = self.root / 'clip.mp4'
        cases = [
            (['--world', 'aerostat', '--res', '3840x2160', '--out', str(png)], png, '3840x2160'),
            (['aerostat', str(mp4), '--size', '640x360', '--seconds', '1'], mp4, '640x360'),
            (['aerostat', '--duration', '2', '--out', str(self.root / 'clip')], self.root / 'clip', None),
            (['--world', 'aerostat', '--out', str(mp4)], mp4, None),
        ]
        with patch.object(studio, '_run_stage', side_effect=render):
            for args, output, resolution in cases:
                with self.subTest(args=args), redirect_stdout(io.StringIO()) as out:
                    self.assertEqual(studio.main(['export', *args]), 0)
                    self.assertTrue(output.is_file())
                    self.assertIn(str(output), out.getvalue())
                    if output != png:
                        self.assertIn('video-only, no audio track', out.getvalue())
                        self.assertIn('--export-mp4', calls[-1])
                    if resolution:
                        self.assertEqual(calls[-1][calls[-1].index('--res') + 1], resolution)
        self.assertEqual(calls[-1][calls[-1].index('--seconds') + 1], '15.0')

        with patch.object(studio, '_run_stage') as run, redirect_stderr(io.StringIO()) as err:
            self.assertEqual(studio.main(['export', 'aerostat', str(png / 'bad.png')]), 1)
            self.assertEqual(studio.main(['export', 'aerostat', '--res', 'bad']), 1)
        run.assert_not_called()
        self.assertIn('WxH', err.getvalue())
        with patch.object(studio.os, 'access', return_value=False), \
                patch.object(studio, '_run_stage') as run, redirect_stderr(io.StringIO()) as err:
            self.assertEqual(studio.export_world('aerostat', png), 1)
        run.assert_not_called()
        self.assertIn('Output directory is not writable', err.getvalue())
        with patch.object(studio, '_run_stage', return_value=0), redirect_stderr(io.StringIO()) as err:
            self.assertEqual(studio.export_world('aerostat', png), 1)
        self.assertIn('no usable output', err.getvalue())
        self.assertEqual(png.read_bytes(), b'frame')

    def test_cosmos_keeps_last_good_feeds_and_uses_utc_calendar(self):
        settings = dict(studio.DEFAULTS, lat=1.0, lon=1.0)
        utc = time.struct_time((2028, 8, 12, 0, 0, 0, 5, 225, 0))
        readings = {'kp_index': 4.5, 'kp_norm': 0.5, 'solar_bz': -5.0}
        with patch.object(studio.time, 'gmtime', return_value=utc), \
                patch.object(studio, '_fetch_cosmos', side_effect=[{}, readings, {}, {'solar_bz': 0.0}]), \
                patch.object(studio.time, 'time') as now:
            now.return_value = 1000
            offline = studio._cosmos_state(self.root, settings)
            self.assertEqual(offline['cosmos_status'], 'offline')
            self.assertIsNone(offline['cosmos_updated_at'])
            self.assertEqual(offline['meteor_peak'], 1.0)
            now.return_value += studio.COSMOS_TTL + 1
            live = studio._cosmos_state(self.root, settings)
            self.assertEqual(live['cosmos_status'], 'live')
            now.return_value += studio.COSMOS_TTL + 1
            cached = studio._cosmos_state(self.root, settings)
            self.assertEqual(cached, dict(live, cosmos_status='cached'))
            now.return_value += studio.COSMOS_TTL + 1
            partial = studio._cosmos_state(self.root, settings)
            self.assertEqual(partial['cosmos_status'], 'cached')
            self.assertEqual(partial['kp_index'], 4.5)
            self.assertEqual(partial['solar_bz'], 0.0)
            cache = json.loads((self.root / 'cosmos.json').read_text())
            self.assertEqual(cache['cosmos']['kp_index'], 4.5)

    def test_sound_presets_match_c_engine(self):
        import re
        src = (Path(__file__).resolve().parent.parent / 'lull_core/src/audio_engine.cpp').read_text()
        m = re.search(r'PresetId parsePreset\(.*?\n(.*?)\n\}', src, re.S)
        self.assertIsNotNone(m)
        c_names = tuple(re.findall(r's == "([^"]+)"', m.group(1)))
        self.assertEqual(set(c_names), set(config_store.SOUND_PRESETS))
        self.assertEqual(len(c_names), len(config_store.SOUND_PRESETS))
