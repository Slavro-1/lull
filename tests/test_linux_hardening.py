"""Linux GL portability tests. Build engine and Qt Studio before running."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from lull_app import diagnostics, studio

ROOT = Path(__file__).resolve().parents[1]
STAGE = ROOT / 'engine/bin/lull-stage'
STUDIO = ROOT / 'qt_studio/bin/lull-studio'


def mesa(version):
    return dict(__GLX_VENDOR_LIBRARY_NAME='mesa', LIBGL_ALWAYS_SOFTWARE='1',
                MESA_GL_VERSION_OVERRIDE=version,
                MESA_GLSL_VERSION_OVERRIDE=version.replace('.', '') + '0')


class LinuxHardening(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name)
        self.env = dict(os.environ, XDG_CONFIG_HOME=tmp.name, XDG_CACHE_HOME=tmp.name,
                        LULL_STUDIO_NO_AUDIO='1')

    def capture(self, world, version):
        out = self.path / (version or 'native')
        return subprocess.run([STAGE, '--headless-capture', world, '--times', '0',
                               '--width', '320', '--height', '180', '--out', out],
                              cwd=ROOT, env=self.env | (mesa(version) if version else {}),
                              capture_output=True, text=True, timeout=45)

    @unittest.skipUnless(STAGE.exists(), 'build engine first')
    def test_rainroom(self):
        for version in (None, '4.3', '3.3'):
            with self.subTest(version=version):
                result = self.capture('rainroom', version)
                self.assertEqual(result.returncode, 0, result.stderr)
                data = (self.path / (version or 'native') / 'rainroom_t0.png').read_bytes()
                self.assertTrue(data.startswith(b'\x89PNG'))
                self.assertGreater(len(data), 1000)

    @unittest.skipUnless(STAGE.exists(), 'build engine first')
    def test_stratos_fragment_fallback(self):
        for version in ('4.3', '3.3'):
            with self.subTest(version=version):
                result = self.capture('stratos', version)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertGreater((self.path / version / 'stratos_t0.png').stat().st_size, 1000)

    @unittest.skipUnless(STAGE.exists(), 'build engine first')
    def test_compute_rejected(self):
        result = self.capture('mycelium', '3.3')
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn('requires OpenGL 4.3+ compute shaders (detected OpenGL 3.3)', result.stderr)

    @unittest.skipUnless(STUDIO.exists() and shutil.which('xvfb-run'), 'requires Qt Studio and Xvfb')
    def test_studio_core_contexts(self):
        for version in ('4.3', '3.3'):
            with self.subTest(version=version):
                result = subprocess.run(
                    ['xvfb-run', '-a', '-s', '-screen 0 800x600x24', STUDIO,
                     '--world', 'rainroom', '--no-tour', '--windowed', '--bench', '2'],
                    cwd=ROOT, env=self.env | mesa(version) | {'QT_QPA_PLATFORM': 'xcb'},
                    capture_output=True, text=True, timeout=45)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertIn(f'gl="{version}', result.stdout, result.stderr)
                self.assertNotIn('world_fps=0.0 ', result.stdout)
                self.assertNotRegex(result.stderr.lower(), 'compile error|init failed|missing opengl')

    def test_hwmon(self):
        hw = self.path / 'card1/device/hwmon/hwmon3'
        hw.mkdir(parents=True)
        for name, sensor in [('amdgpu', 'power1_average'), ('i915', 'power1_input'), ('xe', 'power1_input')]:
            with self.subTest(name=name):
                (hw / 'name').write_text(name)
                (hw / 'temp1_input').write_text('43500\n')
                (hw / sensor).write_text('12700000\n')
                with patch.object(studio, '_NVML_STATE', [False]), patch.object(
                        studio.subprocess, 'check_output', return_value='0, 0'), patch.object(
                        studio, 'Path', return_value=self.path):
                    self.assertEqual(studio._gpu_telemetry(), {'gpu_temp_c': 43.5, 'gpu_power_w': 12.7})
                (hw / sensor).unlink()

    def test_diagnostics(self):
        outputs = [{'name': 'DP-1', 'current_mode': {'width': 1080, 'height': 1920, 'refresh': 144000}}]
        with patch.object(diagnostics, '_run_probe', side_effect=['', '', '', json.dumps(outputs)]):
            self.assertEqual(diagnostics._display_summary('wayland'), ['DP-1 1080x1920 @144 Hz'])
        with patch.object(diagnostics, '_run_probe', return_value='DP-2 "panel"\n  1920x1080 px, 60 Hz (current)'):
            self.assertEqual(diagnostics._display_summary('wayland'), ['DP-2', '1920x1080 @60 Hz'])
        with patch.object(diagnostics, '_run_probe', side_effect=['', 'Output: 1 DP-1\nModes: 1:1920x1080@144*!']):
            self.assertEqual(diagnostics._display_summary('wayland'), ['DP-1', '1920x1080 @144 Hz'])
        with patch.object(diagnostics, '_run_probe', side_effect=['', '', 'Monitor DP-1 (ID 0):\n  1080x1920@60 at 0x0']):
            self.assertEqual(diagnostics._display_summary('wayland'), ['DP-1', '1080x1920 @60 Hz'])
        with patch.object(diagnostics, '_run_probe', side_effect=[
                '', 'OpenGL renderer string: llvmpipe 10.1.2.3\nOpenGL core profile version string: 4.3\nother']):
            self.assertEqual(diagnostics._gl_summary(), ['OpenGL renderer string: llvmpipe <ip>',
                                                        'OpenGL core profile version string: 4.3'])

    def test_cover_and_tiers(self):
        # Intercept only the GL boundary so the crop is computed by production C.
        source = r"""
#include "gl_loader.h"
#include <assert.h>
#include <stdlib.h>
static GLint read_id = 7, draw_id = 8;
void glGetIntegerv(GLenum k, GLint *v) { *v = k == GL_READ_FRAMEBUFFER_BINDING ? read_id : draw_id; }
static void bind(GLenum k, GLuint v) {
    if (k == GL_READ_FRAMEBUFFER) read_id = v; else draw_id = v;
}
static void blit(GLint x, GLint y, GLint r, GLint b, GLint u, GLint v, GLint w, GLint h,
                 GLbitfield mask, GLenum filter) {
    assert(read_id == 1 && draw_id == 2 && u == 0 && v == 0);
    assert(abs(x+r-1920) <= 1 && abs(y+b-1080) <= 1);
    assert((x == 0 || y == 0) && abs((r-x)*h-(b-y)*w) <= (w+h)/2);
}
int main(void) {
    fgl_BlitFramebuffer = blit;
    fgl_BindFramebuffer = bind;
    fun_gl_blit_fbo_cover(1,1920,1080,2,1080,1920);
    fun_gl_blit_fbo_cover(1,1920,1080,2,2520,1080);
    assert(read_id == 7 && draw_id == 8);
    unsetenv("LULL_GPU_TIER");
    assert(fun_gpu_classify("GeForce RTX 4050","NVIDIA") == FUN_GPU_DISCRETE);
    assert(fun_gpu_classify("Arc A770","Intel") == FUN_GPU_DISCRETE);
    assert(fun_gpu_classify("Radeon RX 6600","AMD") == FUN_GPU_DISCRETE);
    assert(fun_gpu_classify("Radeon Graphics","AMD") == FUN_GPU_INTEGRATED);
    assert(fun_gpu_classify("llvmpipe","Mesa") == FUN_GPU_SOFTWARE);
    setenv("LULL_GPU_TIER","integrated",1);
    assert(fun_gpu_classify("llvmpipe","Mesa") == FUN_GPU_INTEGRATED);
}
"""
        exe = self.path / 'check'
        subprocess.run(['cc', '-Iengine/src', '-x', 'c', '-', 'engine/src/gl_loader.c', '-lGL',
                        '-o', exe], cwd=ROOT, input=source, text=True, check=True)
        subprocess.run([exe], cwd=self.path, check=True)
