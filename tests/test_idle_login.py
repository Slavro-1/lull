"""Exercise installer upgrades and the command-line watcher in private temp dirs."""
import os
import select
from pathlib import Path
import json
import shutil
import signal
import subprocess
import tempfile
import time
import unittest

from installer.install_files import STARTUP

ROOT = Path(__file__).resolve().parents[1]


def script(path, body):
    path.write_text('#!/bin/sh\n' + body + '\n')
    path.chmod(0o755)


class LoginTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.bin = self.root / 'commands'
        self.bin.mkdir()
        self.env = dict(HOME=str(self.root), PATH=f'{self.bin}:/usr/bin:/bin',
                        XDG_RUNTIME_DIR=str(self.root), XDG_CONFIG_HOME=str(self.root / 'config'),
                        XDG_CACHE_HOME=str(self.root / 'cache'), XDG_DATA_HOME=str(self.root / 'data'),
                        XDG_SESSION_TYPE='x11', XDG_SESSION_ID='3', DISPLAY=':777')
        self.cfg = self.root / 'config/lull/settings.toml'
        self.cfg.parent.mkdir(parents=True)
        self.cfg.write_text('idle_minutes = 5\nidle_enabled = true\ncharging_only = false\n')

    def run_ok(self, *args):
        r = subprocess.run(args, capture_output=True, text=True, env=self.env, timeout=30, stdin=subprocess.DEVNULL)
        self.assertEqual(r.returncode, 0, r.stderr + r.stdout)
        return r.stdout

    def test_incomplete_checkout_stops_before_dependency_checks(self):
        src = self.root / 'incomplete'
        src.mkdir()
        for name in ('install.sh', 'lull', 'lull-idle', 'lull-config', 'lull-tray', 'VERSION'):
            shutil.copy2(ROOT / name, src)
        shutil.copytree(ROOT / 'installer', src / 'installer', ignore=shutil.ignore_patterns('__pycache__'))
        (src / 'installer/dependencies.sh').write_text(
            'installer_distro() { :; }; check_dependencies() { echo "dependency check ran"; }')
        script(self.bin / 'sudo', 'exit 99')
        result = subprocess.run([src / 'install.sh'], capture_output=True, text=True,
                                env=self.env, timeout=30, stdin=subprocess.DEVNULL)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertIn('Missing lull_app/__init__.py.', result.stderr)
        self.assertNotIn('dependency check ran', result.stdout)

    def test_upgrade_install_again_and_uninstall(self):
        src = self.root / 'src'
        src.mkdir()
        prefix = str(self.root / 'stage')
        for name in ('install.sh', 'uninstall.sh', 'lull-idle', 'lull-config', 'lull-tray', 'lull', 'VERSION'):
            shutil.copy2(ROOT / name, src)
        for name in ('lull_app', 'installer', 'engine', 'qt_studio', 'worlds', 'assets', 'packaging'):
            shutil.copytree(ROOT / name, src / name, ignore=shutil.ignore_patterns('__pycache__', 'build', 'bin'))
        # Supply ELF fixtures without requiring a native build in this test.
        stage = src / 'engine/bin/lull-stage'
        stage.parent.mkdir(exist_ok=True)
        stage.write_bytes(b'\x7fELFfixture')
        stage.chmod(0o755)
        eng_lib = src / 'engine/bin/liblull_engine.so'
        eng_lib.write_bytes(b'\x7fELFfixture')
        eng_lib.chmod(0o755)
        qt_bin = src / 'qt_studio/bin/lull-studio'
        qt_bin.parent.mkdir(exist_ok=True)
        qt_bin.write_bytes(b'\x7fELFfixture')
        qt_bin.chmod(0o755)
        script(self.bin / 'make', 'exit 0')
        (src / 'installer/dependencies.sh').write_text('installer_distro() { :; }; check_dependencies() { :; }')
        helper = (ROOT / 'installer/install_files.py').read_text().replace('/usr/local', prefix)
        (src / 'installer/install_files.py').write_text(helper)
        script(self.bin / 'sudo', '[ "$1" = /usr/bin/python3 ] || exit 99; exec "$@"')
        script(self.bin / 'systemctl', 'exit 1')
        legacy = self.root / '.config/autostart/lull-idle.desktop'
        legacy.parent.mkdir(parents=True)
        legacy.write_text(STARTUP.format(prefix=prefix))
        entry = self.root / 'config/autostart/lull-idle.desktop'
        settings = self.cfg.read_bytes()
        self.run_ok(src / 'install.sh')
        self.assertFalse(legacy.exists())
        self.assertIn(f'Exec={prefix}/bin/lull-idle --autostart', entry.read_text())
        stamp = entry.stat().st_mtime_ns
        self.run_ok(src / 'install.sh')
        self.assertEqual(entry.stat().st_mtime_ns, stamp)
        self.assertEqual(list(entry.parent.glob('*.desktop')), [entry])
        self.assertIn('Configured delay 5 min', self.run_ok(prefix + '/bin/lull-idle', '--help'))
        self.run_ok(src / 'uninstall.sh')
        self.assertFalse(entry.exists())
        self.assertFalse(Path(prefix, 'bin/lull-idle').exists())
        self.assertFalse(Path(prefix, 'lib/lull/lull_app/idle/wayland.py').exists())
        self.assertFalse(Path(prefix, 'lib/lull/lull_app/studio.py').exists())
        self.assertEqual(self.cfg.read_bytes(), settings)

    def test_manual_window_singleton_and_watcher_death(self):
        # A sudden parent death cannot run Python finally blocks.
        script(self.bin / 'custom-saver', 'echo "$$" > "$HOME/saver.pid"; exec sleep 120')
        script(self.bin / 'loginctl', 'exit 1')
        self.env['LULL_SAVER_CMD'] = 'custom-saver'
        cli = str(ROOT / 'lull-idle')
        with subprocess.Popen([cli, '--now'], env=self.env) as watcher:
            try:
                pidfile = self.root / 'saver.pid'
                deadline = time.monotonic() + 4
                while not pidfile.exists() and time.monotonic() < deadline:
                    time.sleep(.05)
                pid = int(pidfile.read_text())
                duplicate = subprocess.run([cli, '--now'], env=self.env, capture_output=True, timeout=3)
                self.assertNotEqual(duplicate.returncode, 0)
                self.assertIn(b'another lull-idle saver', duplicate.stderr)
                # A pidfd becomes readable on exit, including before reaping.
                # Reading /proc/<pid>/stat races with the process disappearing.
                fd = os.pidfd_open(pid)
                try:
                    watcher.kill()
                    watcher.wait(timeout=2)
                    self.assertTrue(select.select([fd], [], [], 2)[0])
                finally:
                    os.close(fd)
            finally:
                if watcher.poll() is None:
                    watcher.terminate()

    def test_live_cli_test_then_normal_delay_and_no_duplicate(self):
        self.exercise_cli_test(startup_reset=False)

    def test_live_cli_startup_xprintidle_reset_fails_and_restores_delay(self):
        self.exercise_cli_test(startup_reset=True)

    def exercise_cli_test(self, *, startup_reset):
        script(self.bin / 'loginctl', '''cat <<EOF
Id=3
User=$(id -u)
Type=x11
Class=user
Remote=no
Active=yes
State=active
LockedHint=no
EOF''')
        script(self.bin / 'busctl', """echo '{"type":"a(ssssuu)","data":[[]]}'""")
        startup = ('touch "$INPUT"' if startup_reset else
                   'printf "pid=%s\\nready=1\\n" "$$" > "$LULL_SAVER_READY_FILE"')
        script(self.bin / 'native-saver',
               f'echo "$$" > "$HOME/saver.pid"; {startup}; exec sleep 120')
        script(self.bin / 'systemctl', 'exit 1')
        activity = self.root / 'last-input'
        activity.touch()
        counter = self.bin / 'xprintidle'
        counter.write_text('#!/usr/bin/python3\nimport os,time\n'
                           'print((time.time_ns() - os.stat(os.environ["INPUT"]).st_mtime_ns) // 1000000)\n')
        counter.chmod(0o755)
        self.env.update(INPUT=str(activity), LULL_BIN=str(self.bin / 'native-saver'),
                        XDG_CURRENT_DESKTOP='XFCE', LULL_IDLE_NO_LID='1')
        cli = str(ROOT / 'lull-idle')
        settings = self.cfg.read_bytes()
        with subprocess.Popen([cli, '--autostart'], env=self.env) as watcher:
            try:
                deadline = time.monotonic() + 6
                while time.monotonic() < deadline:
                    states = list(self.root.glob('lull-idle-*/state'))
                    if states and json.loads(states[0].read_text()).get('backend') == 'X11 xprintidle':
                        break
                    time.sleep(.05)
                self.assertIn('Watcher: running', self.run_ok(cli, '--status'))
                self.assertEqual(len(states), 1)
                self.run_ok(cli, '--autostart')  # exits while the first watcher still owns its lock
                with subprocess.Popen([cli, '--test'], env=self.env, stdout=subprocess.PIPE, text=True) as test:
                    try:
                        self.assertTrue(select.select([test.stdout], [], [], 6)[0],
                                        'lull-idle --test did not acknowledge the request')
                        intro = test.stdout.readline()
                        self.assertTrue(intro)
                        activity.touch()
                        pidfile = self.root / 'saver.pid'
                        deadline = time.monotonic() + 20
                        while not pidfile.exists() and time.monotonic() < deadline:
                            time.sleep(.05)
                        self.assertTrue(pidfile.exists())
                        pid = int(pidfile.read_text())
                        if not startup_reset:
                            deadline = time.monotonic() + 6
                            while time.monotonic() < deadline:
                                state = json.loads(states[0].read_text())
                                if 'visible and stable' in state['result']:
                                    break
                                time.sleep(.05)
                            self.assertIn('visible and stable', state['result'])
                            activity.touch()
                        output = intro + test.communicate(timeout=6)[0]
                        if startup_reset:
                            self.assertEqual(test.returncode, 1, output)
                            self.assertIn('FAIL: saver dismissed prematurely before stability dwell completed', output)
                            self.assertNotIn('PASS:', output)
                        else:
                            self.assertEqual(test.returncode, 0, output)
                            self.assertIn('verifying stability with no input', output)
                            self.assertIn('PASS: automatic launch, idle dwell, and activity dismissal observed', output)
                        with self.assertRaises(ProcessLookupError):
                            os.kill(pid, 0)
                    finally:
                        if test.poll() is None:
                            test.terminate()
                deadline = time.monotonic() + 6
                while time.monotonic() < deadline:
                    report = self.run_ok(cli, '--status')
                    if 'Active notification delay: 300' in report:
                        break
                self.assertIn('Active notification delay: 300', report)
                self.assertEqual(settings, self.cfg.read_bytes())
            finally:
                watcher.send_signal(signal.SIGTERM)
                watcher.wait(timeout=6)


if __name__ == '__main__':
    unittest.main()
