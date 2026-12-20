"""Test dependency preflight using only temporary files and fake package commands."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


HELPER = Path(__file__).resolve().parents[1] / 'installer/dependencies.sh'
PYTHON_WRAPPER = """#!/bin/bash
exec "$TEST_PYTHON" -S "$@"
"""
MANAGER_WRAPPER = """#!/bin/bash
exec "$TEST_PYTHON" "$FAKE_MANAGER" "${0##*/}" "$@"
"""
FAKE_MANAGER = '''import json
import os
from pathlib import Path
import shutil
import sys

state = Path(os.environ['TEST_STATE'])
with (state / 'commands').open('a') as log:
    print(json.dumps(sys.argv[1:]), file=log)
packages = sys.argv[2:]
if os.environ.get('FAIL_PACKAGE') in packages:
    sys.exit(42)
if os.environ.get('NO_INSTALL'):
    sys.exit(0)
if {'python3', 'python'}.intersection(packages):
    shutil.copy2(state / 'python-wrapper', state / 'system-python')
if {'python3-gi', 'python3-gobject', 'python-gobject'}.intersection(packages):
    (state / 'gi').touch()
if {'python3-cairo', 'python-cairo'}.intersection(packages):
    (state / 'cairo').touch()
if {'python3-pil', 'python3-pillow', 'python-pillow'}.intersection(packages):
    (state / 'pillow').touch()
'''


class DependencyTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.state = Path(temp.name)
        self.bin = self.state / 'bin'
        self.bin.mkdir()
        self.python = self.state / 'system-python'
        self.release = self.state / 'os-release'
        self.fake_manager = self.state / 'manager.py'
        self.fake_manager.write_text(FAKE_MANAGER)
        self.write_executable(self.state / 'python-wrapper', PYTHON_WRAPPER)
        self.write_executable(self.python, PYTHON_WRAPPER)
        self.write_executable(self.bin / 'sudo', '#!/bin/bash\nexec "$@"\n')
        for manager in ('apt', 'dnf', 'pacman'):
            self.write_executable(self.bin / manager, MANAGER_WRAPPER)

        modules = self.state / 'modules'
        gi = modules / 'gi'
        pillow = modules / 'PIL'
        gi.mkdir(parents=True)
        pillow.mkdir()
        (gi / '__init__.py').write_text('''
import os
from pathlib import Path

state = Path(os.environ['TEST_STATE'])
if not (state / 'gi').exists():
    raise ImportError('PyGObject unavailable')

''')
        (gi / 'repository.py').write_text('Gio = GLib = object()\n')
        (modules / 'cairo.py').write_text('''
import os
from pathlib import Path
if not (Path(os.environ['TEST_STATE']) / 'cairo').exists():
    raise ImportError('PyCairo unavailable')
''')
        (pillow / '__init__.py').write_text('''
import os
from pathlib import Path
from types import SimpleNamespace

if not (Path(os.environ['TEST_STATE']) / 'pillow').exists():
    raise ImportError('Pillow unavailable')
Image = SimpleNamespace(Resampling=SimpleNamespace(NEAREST=0))
ImageDraw = ImageFont = object()
''')
        self.env = {
            'PATH': str(self.bin),
            'PYTHONPATH': str(modules),
            'PYTHONDONTWRITEBYTECODE': '1',
            'TEST_PYTHON': sys.executable,
            'TEST_STATE': str(self.state),
            'FAKE_MANAGER': str(self.fake_manager),
        }

    @staticmethod
    def write_executable(path, content):
        path.write_text(content)
        path.chmod(0o755)

    def provide(self, *dependencies):
        for name in dependencies:
            (self.state / name).touch()

    def preflight(self, distro='debian', answers='', **env):
        self.release.write_text(f'ID="{distro}"\nID_LIKE=debian\n')
        return subprocess.run(
            ['/bin/bash', '-euo', 'pipefail', '-c',
             'source "$1"; check_dependencies "$2" "$(installer_distro "$3")" sudo',
             'preflight', str(HELPER), str(self.python), str(self.release)],
            input=answers, text=True, capture_output=True, env=self.env | env, timeout=10,
        )

    def commands(self):
        log = self.state / 'commands'
        return [json.loads(line) for line in log.read_text().splitlines()] if log.exists() else []

    def test_distro_package_commands(self):
        apt = ('apt', ['install'], 'python3-pil', ['python3-gi', 'python3-cairo'])
        distros = {
            'debian': apt, 'ubuntu': apt, 'pop': apt,
            'fedora': ('dnf', ['install'], 'python3-pillow', ['python3-gobject', 'python3-cairo']),
            'arch': ('pacman', ['-S', '--needed'], 'python-pillow', ['python-gobject', 'python-cairo']),
        }
        for distro, (manager, flags, pillow, tray) in distros.items():
            with self.subTest(distro=distro):
                for name in ('gi', 'cairo', 'pillow', 'commands'):
                    (self.state / name).unlink(missing_ok=True)
                result = self.preflight(distro, answers='y\ny\n')
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(self.commands(), [
                    [manager, *flags, pillow],
                    [manager, *flags, *tray],
                ])

    def test_declining_required_packages_stops_installation(self):
        for answer in ('', 'n\n'):
            with self.subTest(answer=answer):
                result = self.preflight(answers=answer)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('before copying any Lull files', result.stderr)
                self.assertEqual(self.commands(), [])

    def test_declining_recommended_tray_packages_allows_installation(self):
        self.provide('pillow')
        result = self.preflight(answers='n\n')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.commands(), [])

    def test_missing_python_and_pillow_are_installed_together(self):
        self.python.unlink()
        result = self.preflight('arch', answers='y\nn\n')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.commands(), [['pacman', '-S', '--needed', 'python', 'python-pillow']])

    def test_unusable_python_stops_before_package_prompt(self):
        self.write_executable(self.python, '#!/bin/bash\nexit 1\n')
        result = self.preflight(answers='y\n')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Python 3.11', result.stderr)
        self.assertEqual(self.commands(), [])

    def test_required_imports_are_rechecked(self):
        result = self.preflight(answers='y\n', NO_INSTALL='1')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('import check still fails', result.stderr)

    def test_required_package_manager_failure_stops_installation(self):
        result = self.preflight(answers='y\n', FAIL_PACKAGE='python3-pil')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('exit 42', result.stderr)

    def test_unsupported_distro_can_use_existing_dependencies(self):
        self.provide('pillow')
        result = self.preflight('other')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.commands(), [])

    def test_unsupported_distro_reports_manual_installation(self):
        result = self.preflight('other')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('PyGObject (GLib/Gio), PyCairo, and Pillow', result.stdout)
        self.assertEqual(self.commands(), [])


if __name__ == '__main__':
    unittest.main()
