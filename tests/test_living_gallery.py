"""Regression tests for Lull Studio, idle policy, and hardware integrations."""
from pathlib import Path
import tempfile
import unittest


class LivingGalleryTests(unittest.TestCase):
    def test_caffeine_pause_and_resume_in_runtime(self):
        from lull_app.idle.runtime import Runtime

        with tempfile.TemporaryDirectory() as tmp:
            import os
            from unittest.mock import patch
            os.chmod(tmp, 0o700)
            with patch.dict(os.environ, {'XDG_RUNTIME_DIR': tmp}):
                rt = Runtime('x11/:99')
                self.assertEqual(rt.paused_remaining(), 0.0)
                rt.pause(30)
                self.assertGreater(rt.paused_remaining(), 1700.0)
                rt.resume()
                self.assertEqual(rt.paused_remaining(), 0.0)

    def test_audio_stream_parser_and_monitor_parser(self):
        from unittest.mock import patch
        from lull_app.idle import session

        sample_pa = (
            'Sink Input #1\n\tCorked: no\n\tapplication.name = "lull-soundscape"\n'
            'Sink Input #2\n\tCorked: yes\n\tapplication.name = "Firefox"\n'
        )
        with patch.object(session, 'output', return_value=sample_pa):
            self.assertFalse(session.active_audio_stream())

        sample_active = 'Sink Input #3\n\tCorked: no\n\tapplication.name = "Spotify"\n'
        with patch.object(session, 'output', return_value=sample_active):
            self.assertTrue(session.active_audio_stream())

        sample_xr = (
            'eDP-1-1 connected primary 1920x1080+0+0\n'
            'HDMI-1-0 connected 2560x1440+1920+0\n'
            'DP-1 disconnected\n'
        )
        with patch.object(session, 'output', return_value=sample_xr):
            self.assertEqual(session.connected_monitors(), [(1920, 1080, 0, 0), (2560, 1440, 1920, 0)])

    def test_studio_settings_ignore_legacy_settings_and_other_versions(self):
        from unittest.mock import patch
        from lull_app import studio

        with tempfile.TemporaryDirectory() as tmp, patch.dict('os.environ', {'XDG_CONFIG_HOME': tmp}):
            config = Path(tmp) / 'lull'
            config.mkdir()
            (config / 'settings.toml').write_text('idle_minutes = 42\nminutes = 90\n')
            settings_file = config / 'studio.toml'
            studio._create_settings()
            self.assertEqual(studio.load_settings(), studio.DEFAULTS)
            self.assertTrue(settings_file.read_text().startswith('version = 3\n'))
            settings_file.write_text('version = 1\nworld = "retired"\n')
            studio._create_settings()
            self.assertEqual(studio.load_settings()['world'], '')
            self.assertTrue(settings_file.read_text().startswith('version = 1\n'))
            # Legacy v2 configs cleanly preserve user settings while upgrading Auto clock & Auto sound defaults
            settings_file.write_text('version = 2\nworld = "rainroom"\nfps = 30\nclock_style = "seal"\nsound_preset = "chimes"\n')
            migrated = studio.load_settings()
            self.assertEqual(migrated['world'], 'rainroom')
            self.assertEqual(migrated['fps'], 30)
            self.assertEqual(migrated['clock_style'], 'auto')
            self.assertEqual(migrated['sound_preset'], 'auto')
            settings_file.write_text('version = 3\nworld = "hifi"\nclock_style = "nixie"\nsound_preset = "vinyl_jazz"\n')
            v3 = studio.load_settings()
            self.assertEqual(v3['clock_style'], 'modern')
            self.assertEqual(v3['sound_preset'], 'vinyl_jazz')

    def test_world_plates_cache_is_scoped_and_invalidated_by_source(self):
        import hashlib
        from unittest.mock import patch
        from lull_app import studio

        with tempfile.TemporaryDirectory() as tmp, patch.dict('os.environ', {'XDG_CACHE_HOME': tmp}):
            root = Path(tmp)
            worlds = root / 'worlds'
            for name in ('rainroom', 'greenhouse'):
                world = worlds / name
                world.mkdir(parents=True)
                builder = world / 'build_plates.py'
                builder.write_text(
                    'from pathlib import Path\nimport sys\n'
                    'target, width, height = sys.argv[1:]\n'
                    'assert (width, height) == ("1920", "1080")\n'
                    'with Path("runs").open("a") as log: log.write("built\\n")\n'
                    '(Path(target) / "albedo.png").write_bytes(b"plate")\n'
                )

            studio.ensure_world_plates(worlds, 'rainroom')
            studio.ensure_world_plates(worlds, 'rainroom')
            world = worlds / 'rainroom'
            output = root / 'lull' / 'plates' / 'rainroom'
            self.assertFalse((worlds / 'greenhouse' / 'runs').exists())
            self.assertEqual((world / 'runs').read_text(), 'built\n')
            self.assertEqual((output / 'albedo.png').read_bytes(), b'plate')
            builder = world / 'build_plates.py'
            builder.write_text(builder.read_text() + '# changed\n')
            studio.ensure_world_plates(worlds)
            self.assertEqual((world / 'runs').read_text(), 'built\nbuilt\n')
            self.assertEqual((output / '.sha256').read_text().strip(),
                             hashlib.sha256(builder.read_bytes()).hexdigest())
            self.assertTrue((worlds / 'greenhouse' / 'runs').is_file())

    def test_live_bridge_picks_playing_player_and_reuses_art_and_weather(self):
        from io import BytesIO
        import json
        from threading import Event
        from unittest.mock import patch

        from lull_app import studio

        try:
            from PIL import Image
        except ImportError:
            self.skipTest('Pillow unavailable')

        with tempfile.TemporaryDirectory() as tmp, patch.dict('os.environ', {
            'XDG_CACHE_HOME': tmp, 'XDG_CONFIG_HOME': tmp,
        }):
            root = Path(tmp)
            art = root / 'album art.png'
            Image.new('RGB', (640, 320), 'teal').save(art)
            studio._create_settings()
            (root / 'lull' / 'studio.toml').write_text(
                'version = 2\nweather_enabled = true\nweather_city = "Lisbon"\nlat = 38.7\nlon = -9.1\n'
            )
            gdbus_replies = (
                "(['org.mpris.MediaPlayer2.a', 'org.mpris.MediaPlayer2.b'],)",
                "({'PlaybackStatus': <'Paused'>, 'Metadata': {'xesam:title': <'Paused'>}},)",
                f"""({{'PlaybackStatus': <'Playing'>, 'Metadata': <{{'xesam:title': <"It's live">,
                   'xesam:artist': <['First', 'Second']>, 'mpris:artUrl': <'{art.as_uri()}'>}}>}},)""",
            )
            weather_response = dict(current=dict(temperature_2m=19, wind_speed_10m=7,
                                                 precipitation=0.3, weather_code=61))
            snapshot = root / 'lull' / 'live_state.json'

            def tick():
                stop = Event()
                with patch.object(stop, 'wait', side_effect=lambda _: stop.set()), \
                        patch.object(studio, '_gdbus', side_effect=gdbus_replies), \
                        patch.object(studio, '_cosmos_state', return_value=studio.COSMOS_DEFAULTS.copy()), \
                        patch.object(studio, '_gpu_telemetry', return_value=dict(gpu_temp_c=42.0, gpu_power_w=7.5)):
                    studio.live_bridge_loop(stop)
                return json.loads(snapshot.read_text())

            with patch.object(studio, 'urlopen', side_effect=lambda *_args, **_opts:
                              BytesIO(json.dumps(weather_response).encode())) as fetch:
                first = tick()
                art.unlink()
                second = tick()
            fetch.assert_called_once()
            self.assertEqual(fetch.call_args.kwargs['timeout'], 3)
            self.assertEqual(first, second)
            self.assertEqual(
                set(first),
                (studio.WEATHER_DEFAULTS.keys()
                 | studio.COSMOS_DEFAULTS.keys()
                 | studio.MEDIA_DEFAULTS.keys()
                 | studio.TELEMETRY_DEFAULTS.keys()),
            )
            self.assertTrue(first['media_playing'])
            self.assertEqual(first['media_title'], "It's live")
            self.assertEqual(first['media_artist'], 'First, Second')
            self.assertEqual(first['media_player'], 'b')
            with Image.open(first['media_art_path']) as image:
                self.assertEqual(image.size, (320, 320))
            self.assertTrue(first['weather_valid'])
            self.assertEqual(first['weather_kind'], 'rain')
            self.assertEqual(first['weather_temp_c'], 19)
            self.assertEqual(first['weather_city'], 'Lisbon')

    def test_fullscreen_window_guard_blocks_external_and_ignores_self(self):
        from unittest.mock import patch
        from lull_app.idle import session

        def fake_output(*args):
            if args == ('xprop', '-root', '_NET_CLIENT_LIST'):
                return '_NET_CLIENT_LIST(WINDOW): window id # 0x100, 0x200'
            if args[:3] == ('xprop', '-id', '0x100'):
                return '_NET_WM_STATE(ATOM) = _NET_WM_STATE_FULLSCREEN\nWM_CLASS(STRING) = "lull-stage", "lull-stage"\n'
            if args[:3] == ('xprop', '-id', '0x200'):
                return '_NET_WM_STATE(ATOM) = _NET_WM_STATE_FULLSCREEN\nWM_CLASS(STRING) = "firefox", "firefox"\n'
            return ''

        with patch.dict('os.environ', {'XDG_SESSION_TYPE': 'x11', 'DISPLAY': ':0'}), \
                patch.object(session, 'output', side_effect=fake_output):
            self.assertTrue(session.fullscreen_window_active())

        # Minimized fullscreen window should NOT block
        def fake_hidden(*args):
            if args == ('xprop', '-root', '_NET_CLIENT_LIST'):
                return '_NET_CLIENT_LIST(WINDOW): window id # 0x200'
            return '_NET_WM_STATE(ATOM) = _NET_WM_STATE_FULLSCREEN, _NET_WM_STATE_HIDDEN\nWM_CLASS(STRING) = "firefox"'

        with patch.dict('os.environ', {'XDG_SESSION_TYPE': 'x11', 'DISPLAY': ':0'}), \
                patch.object(session, 'output', side_effect=fake_hidden):
            self.assertFalse(session.fullscreen_window_active())

    def test_strict_pipewire_audio_ignores_lull_stage_and_muted_tabs(self):
        from unittest.mock import patch
        from lull_app.idle import session

        ignored_streams = (
            'Sink Input #1\n\tCorked: no\n\tMute: no\n\tapplication.name = "lull-stage"\n'
            'Sink Input #2\n\tCorked: no\n\tMute: yes\n\tapplication.name = "Firefox"\n'
            'Sink Input #3\n\tState: IDLE\n\tCorked: no\n\tMute: no\n\tapplication.name = "Discord"\n'
        )
        with patch.object(session, 'output', return_value=ignored_streams):
            self.assertFalse(session.active_audio_stream())

        live_stream = 'Sink Input #4\n\tState: RUNNING\n\tCorked: no\n\tMute: no\n\tapplication.name = "Firefox"\n'
        with patch.object(session, 'output', return_value=live_stream):
            self.assertTrue(session.active_audio_stream())

    def test_kde_power_advisory_detects_earlier_dpms_without_editing_files(self):
        import tempfile
        from pathlib import Path
        from unittest.mock import patch
        from lull_app.idle import session

        with tempfile.TemporaryDirectory() as tmp:
            cfg = Path(tmp)
            (cfg / 'kscreenlockerrc').write_text('[Daemon]\nAutolock=true\nTimeout=5\n')
            (cfg / 'powermanagementprofilesrc').write_text('[Battery][DPMSControl]\nidleTime=300\n')
            with patch.dict('os.environ', {'XDG_CONFIG_HOME': str(cfg)}):
                msg = session.kde_power_advisory(13.0, charging_only=False)
                self.assertIn('KDE screen lock (5m)', msg)
                self.assertIn('KDE Battery DPMS off (5m)', msg)

    def test_gamepad_activity_ignores_init_events_and_triggers_on_button_press(self):
        import os, struct
        from unittest.mock import patch
        from lull_app.idle import watcher

        r_fd, w_fd = os.pipe()
        try:
            os.set_blocking(r_fd, False)
            gp = watcher.GamepadActivity()
            gp.fds['/dev/input/js0'] = r_fd
            gp.scan_at = float('inf')

            # Synthetic init event + stick noise below deadzone should NOT trigger
            os.write(w_fd, struct.pack('IhBB', 10, 1, 0x81, 0))
            os.write(w_fd, struct.pack('IhBB', 20, 1200, 2, 0))
            self.assertFalse(gp.active_recently())

            # Real button press DOES trigger
            os.write(w_fd, struct.pack('IhBB', 30, 1, 1, 0))
            self.assertTrue(gp.active_recently())
        finally:
            os.close(w_fd)
            for fd in gp.fds.values():
                os.close(fd)

    def test_v3_playlists_pair_world_and_wallpaper_apply_restore(self):
        import json
        from unittest.mock import patch
        from lull_app import studio
        from lull_app.config_store import IpcResult

        with tempfile.TemporaryDirectory() as tmp, patch.dict('os.environ', {
            'XDG_CONFIG_HOME': tmp, 'XDG_CACHE_HOME': tmp,
        }):
            studio._create_settings()
            studio.save_settings(dict(playlist='deep_work', pair_world='counterform', amber_mode='on'))
            loaded = studio.load_settings()
            self.assertEqual(loaded['playlist'], 'deep_work')
            self.assertEqual(loaded['pair_world'], 'counterform')
            self.assertEqual(loaded['amber_mode'], 'on')

            launched = []
            stopped = []
            with patch.dict('os.environ', {'XDG_DATA_HOME': tmp}), \
                    patch.object(studio, '_wallpaper_ipc_status', return_value=IpcResult('not_running')), \
                    patch.object(studio, '_start_native_wallpaper_detached', side_effect=lambda w: launched.append(w) or 0), \
                    patch.object(studio, '_stop_native_wallpaper', side_effect=lambda: stopped.append(True) or 0):
                self.assertEqual(studio.wallpaper_cmd('apply', 'alcove'), 0)
                self.assertEqual(launched, ['alcove'])
                self.assertEqual(studio.wallpaper_cmd('restore'), 0)
                self.assertEqual(len(stopped), 1)

    def test_v4_cosmos_telemetry_offline_and_ttl_cached(self):
        from io import BytesIO
        import json
        from unittest.mock import patch
        from lull_app import studio

        with tempfile.TemporaryDirectory() as tmp:
            cache = Path(tmp)
            settings = dict(studio.DEFAULTS, lat=38.7, lon=-9.1, weather_city='Lisbon')

            def fake_urlopen(url, timeout=0):
                self.assertEqual(timeout, studio.COSMOS_TIMEOUT)
                if 'noaa-planetary-k-index' in url:
                    return BytesIO(json.dumps([['time_tag', 'Kp'], ['2026-08-12 00:00:00', '5.33']]).encode())
                if 'mag-1-minute' in url:
                    return BytesIO(json.dumps([['time_tag', 'bx', 'by', 'bz'], ['2026-08-12 00:00:00', '1.0', '2.0', '-6.5']]).encode())
                if 'wheretheiss.at' in url:
                    return BytesIO(json.dumps({'latitude': 38.7, 'longitude': -9.1}).encode())
                raise AssertionError(f'unexpected url {url}')

            with patch.object(studio, 'urlopen', side_effect=fake_urlopen) as fetch:
                first = studio._cosmos_state(cache, settings)
                second = studio._cosmos_state(cache, settings)

            self.assertEqual(fetch.call_count, 3)
            self.assertEqual(first['cosmos_status'], 'live')
            self.assertEqual(second, dict(first, cosmos_status='cached'))
            self.assertTrue(first['cosmos_valid'])
            self.assertAlmostEqual(first['kp_index'], 5.33)
            self.assertAlmostEqual(first['kp_norm'], 5.33 / 9.0, places=4)
            self.assertAlmostEqual(first['solar_bz'], -6.5)
            self.assertAlmostEqual(first['iss_prox'], 1.0)
            self.assertIn('Kp 5.3', first['cosmos_label'])
            self.assertIn('ISS overhead', first['cosmos_label'])

            peak, name = studio._meteor_shower_peak(224)
            self.assertGreater(peak, 0.95)
            self.assertEqual(name, 'Perseids')

    def test_v4_ambilight_damping_sysfs_and_clients(self):
        import json
        from unittest.mock import patch
        from lull_app import ambilight

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            state_file = root / 'lull-ambilight.json'
            state_file.write_text(json.dumps({'world': 'aurora', 'zones': [[1.0, 0.5, 0.0]]}))
            frame = ambilight.read_ambilight_frame(state_file)
            self.assertIsNotNone(frame)
            world, zones = frame
            self.assertEqual(world, 'aurora')
            self.assertEqual(len(zones), 8)

            damped = ambilight.damp_zones([[0.0, 0.0, 0.0]] * 8, zones, alpha=0.25)
            self.assertAlmostEqual(damped[0][0], 0.25)
            self.assertAlmostEqual(damped[0][1], 0.125)

            led_dir = root / 'asus::kbd_backlight'
            led_dir.mkdir()
            (led_dir / 'max_brightness').write_text('255\n')
            (led_dir / 'brightness').write_text('0\n')
            self.assertEqual(ambilight.update_kbd_sysfs(damped, leds_root=root), 1)
            self.assertGreater(int((led_dir / 'brightness').read_text().strip()), 0)

            client = ambilight.OpenRGBClient('127.0.0.1', 6742)
            with patch('lull_app.ambilight.socket.create_connection', side_effect=OSError('refused')):
                self.assertFalse(client.update(damped, now=100.0))
                self.assertGreater(client._backoff_until, 120.0)

    def test_v4_hardware_brightness_guard_restores_exact_values(self):
        from subprocess import CompletedProcess
        from unittest.mock import patch
        from lull_app.hardware import HardwareBrightnessGuard, shortcuts_cmd

        calls = []

        def fake_run(cmd, timeout=2.0):
            calls.append(cmd)
            if 'brightnessctl' in cmd[0] and '-m' in cmd:
                return CompletedProcess(cmd, 0, 'intel_backlight,backlight,4800,50%,9600\n', '')
            if 'ddcutil' in cmd[0] and 'getvcp' in cmd:
                return CompletedProcess(cmd, 0, 'VCP 10 C 80 100\n', '')
            return CompletedProcess(cmd, 0, '', '')

        def fake_which(name):
            return f'/usr/bin/{name}' if name in ('brightnessctl', 'ddcutil') else None

        with patch('lull_app.hardware.shutil.which', side_effect=fake_which), \
                patch('lull_app.hardware._run_cmd', side_effect=fake_run):
            with HardwareBrightnessGuard() as guard:
                guard.dim_for_night(0.5)
            # Must restore exact 4800 and 80 on exit
            self.assertIn(['/usr/bin/brightnessctl', '-d', 'intel_backlight', 'set', '2400'], calls)
            self.assertIn(['/usr/bin/ddcutil', 'setvcp', '10', '40'], calls)
            self.assertIn(['/usr/bin/brightnessctl', '-d', 'intel_backlight', 'set', '4800'], calls)
            self.assertIn(['/usr/bin/ddcutil', 'setvcp', '10', '80'], calls)

        with tempfile.TemporaryDirectory() as tmp, patch.dict('os.environ', {
            'XDG_CONFIG_HOME': tmp, 'XDG_DATA_HOME': tmp,
        }), patch('lull_app.hardware.shutil.which', return_value=None):
            self.assertEqual(shortcuts_cmd('install'), 0)
            self.assertTrue((Path(tmp) / 'applications' / 'lull-studio.desktop').is_file())
            self.assertIn('Meta+Shift+S', (Path(tmp) / 'kglobalshortcutsrc').read_text())
            self.assertEqual(shortcuts_cmd('remove'), 0)
            self.assertFalse((Path(tmp) / 'applications' / 'lull-studio.desktop').exists())

    def test_v4_lock_sync_preserves_security_policy_and_restores(self):
        from unittest.mock import patch
        from lull_app import lock_sync, studio

        with tempfile.TemporaryDirectory() as tmp, patch.dict('os.environ', {
            'XDG_CONFIG_HOME': tmp, 'XDG_CACHE_HOME': tmp,
        }):
            rc = Path(tmp) / 'kscreenlockerrc'
            rc.write_text(
                '[Daemon]\nAutolock=true\nTimeout=5\n\n'
                '[Greeter][Wallpaper][org.kde.image][General]\nImage=file:///home/user/orig.png\n'
            )

            def fake_export(world_id, out_path, mode='png'):
                Path(out_path).write_bytes(b'PNG')
                return 0

            with patch.object(studio, 'export_world', side_effect=fake_export):
                self.assertEqual(lock_sync.lock_sync_cmd('apply', 'alcove'), 0)
                updated = rc.read_text()
                self.assertIn('Autolock=true\nTimeout=5', updated)
                self.assertIn('lockscreen_world.png', updated)
                self.assertTrue((Path(tmp) / 'lull' / 'prev_lockscreen.json').is_file())

                self.assertEqual(lock_sync.lock_sync_cmd('restore'), 0)
                restored = rc.read_text()
                self.assertIn('Autolock=true\nTimeout=5', restored)
                self.assertIn('Image=file:///home/user/orig.png', restored)
                self.assertFalse((Path(tmp) / 'lull' / 'prev_lockscreen.json').exists())

    def test_v5_config_store_roundtrip_migration_and_subtable_preservation(self):
        import tomllib
        from unittest.mock import patch
        from lull_app import config_store

        with tempfile.TemporaryDirectory() as tmp, patch.dict('os.environ', {'XDG_CONFIG_HOME': tmp}):
            cfg_path = config_store.studio_config_path()
            cfg_path.parent.mkdir(parents=True, exist_ok=True)
            cfg_path.write_text(
                'version = 3\n'
                'world = "alcove"\n'
                'sound_preset = "vinyl_jazz"\n'
                'favorites = ["alcove"]\n\n'
                '[studio]\n'
                'panel_open = true\n\n'
                '[worlds.alcove]\n'
                'exposure = 1.25\n'
                'rain_density = 0.8\n',
                encoding='utf-8',
            )

            loaded = config_store.load_studio_settings()
            self.assertEqual(loaded['world'], 'alcove')
            self.assertEqual(loaded['sound_layer2'], 'none')
            self.assertAlmostEqual(loaded['sound_layer2_volume'], 0.35)

            loaded['sound_layer2'] = 'window_rain'
            loaded['sound_layer2_volume'] = 0.6
            loaded['amber_mode'] = 'on'
            saved_path = config_store.save_studio_settings(loaded)
            self.assertEqual(saved_path, cfg_path)

            reloaded = config_store.load_studio_settings()
            self.assertEqual(reloaded['sound_layer2'], 'window_rain')
            self.assertAlmostEqual(reloaded['sound_layer2_volume'], 0.6)
            self.assertEqual(reloaded['amber_mode'], 'on')

            with cfg_path.open('rb') as stream:
                raw_toml = tomllib.load(stream)
            self.assertEqual(raw_toml['studio'], {'panel_open': True})
            self.assertEqual(raw_toml['worlds']['alcove'], {'exposure': 1.25, 'rain_density': 0.8})

    def test_v5_send_ipc_unix_socket_and_missing_socket(self):
        import json
        import socket
        import threading
        from unittest.mock import patch
        from lull_app import config_store

        with tempfile.TemporaryDirectory() as tmp, patch.dict('os.environ', {'XDG_RUNTIME_DIR': tmp}):
            self.assertIsNone(config_store.send_ipc('status', 'lull-stage.sock', timeout=0.1))

            sock_file = Path(tmp) / 'lull-stage.sock'
            received = []
            ready = threading.Event()

            def server_thread():
                with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as srv:
                    srv.bind(str(sock_file))
                    srv.listen(1)
                    ready.set()
                    conn, _ = srv.accept()
                    with conn:
                        data = conn.recv(1024).decode('utf-8').strip()
                        received.append(data)
                        conn.sendall((json.dumps({'ok': True, 'world': 'alcove', 'cmd': data}) + '\n').encode('utf-8'))

            thread = threading.Thread(target=server_thread, daemon=True)
            thread.start()
            self.assertTrue(ready.wait(timeout=2.0))
            resp = config_store.send_ipc('world alcove', 'lull-stage.sock', timeout=0.5)
            thread.join(timeout=2.0)
            self.assertEqual(received, ['world alcove'])
            self.assertEqual(resp, {'ok': True, 'world': 'alcove', 'cmd': 'world alcove'})

    def test_v5_studio_ctl_and_ambient_cli_routing(self):
        import io
        import json
        from contextlib import redirect_stderr, redirect_stdout
        from unittest.mock import patch
        from lull_app import studio

        from lull_app.config_store import IpcResult

        with patch.object(studio, 'stage_ipc_detailed', return_value=IpcResult(
                'ok', {'ok': True, 'mode': 'studio'})) as mock_ipc:
            out = io.StringIO()
            with redirect_stdout(out):
                rc = studio.main(['ctl', '--json', 'status'])
            self.assertEqual(rc, 0)
            mock_ipc.assert_called_once_with('status', socket_path=None, timeout=3.0, ambient=False)
            self.assertEqual(json.loads(out.getvalue()), {'ok': True, 'mode': 'studio'})

        with patch.object(studio, 'stage_ipc_detailed', return_value=IpcResult('not_running')) as mock_ipc:
            err = io.StringIO()
            with redirect_stderr(err):
                rc = studio.main(['ctl', '--ambient', 'status'])
            self.assertEqual(rc, 3)
            mock_ipc.assert_called_once_with('status', socket_path=None, timeout=3.0, ambient=True)
            self.assertIn('not running', err.getvalue())

        with patch.object(studio, 'stage_ipc_detailed', return_value=IpcResult(
                'ok', {'ok': True, 'sound_preset': 'vinyl_jazz'})) as mock_ipc:
            with redirect_stdout(io.StringIO()):
                rc = studio.main(['--ambient', '--status'])
            self.assertEqual(rc, 0)
            mock_ipc.assert_called_once_with('status', ambient=True)

        with patch.object(studio, 'stage_ipc_detailed', return_value=IpcResult(
                'ok', {'ok': True})) as mock_ipc:
            rc = studio.main(['--ambient', '--stop'])
            self.assertEqual(rc, 0)
            mock_ipc.assert_called_once_with('quit', ambient=True)


if __name__ == '__main__':
    unittest.main()
