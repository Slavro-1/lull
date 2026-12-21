"""Linux GL portability tests. Build engine and Qt Studio before running."""
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import tempfile
import time
import unittest
from unittest.mock import patch

from lull_app import diagnostics, render_recovery, studio
from lull_app.render_recovery import GRAPHICS_UNAVAILABLE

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
    def test_coral_with_builtin_clock_animates_on_gl33(self):
        out = self.path / 'coral'
        result = subprocess.run(
            [STAGE, '--headless-capture', 'coral', '--clock-mode', 'builtin', '--times', '0,4',
             '--width', '320', '--height', '180', '--out', out],
            cwd=ROOT, env=self.env | mesa('3.3'), capture_output=True, text=True, timeout=45)
        self.assertEqual(result.returncode, 0, result.stderr)
        first = (out / 'coral_t0.png').read_bytes()
        later = (out / 'coral_t4.png').read_bytes()
        self.assertGreater(len(first), 1000)
        self.assertGreater(len(later), 1000)
        self.assertNotEqual(first, later)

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

    @unittest.skipUnless(STAGE.exists() and shutil.which('xvfb-run'), 'requires stage and Xvfb')
    def test_saver_first_frame_requires_a_loaded_world(self):
        ready = self.path / 'saver.ready'
        env = self.env | mesa('3.3') | {'LULL_SAVER_READY_FILE': str(ready), 'SDL_VIDEODRIVER': 'x11'}
        command = ['xvfb-run', '-a', '-s', '-screen 0 800x600x24', STAGE,
                   '--saver', '--windowed', '--no-sound', '--world']
        result = subprocess.run([*command, 'mycelium'], env=env, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
        self.assertEqual(result.returncode, GRAPHICS_UNAVAILABLE, result.stdout)
        self.assertIn('requires OpenGL 4.3+', result.stdout)
        self.assertFalse(ready.exists())

        with subprocess.Popen([*command, 'rainroom'], env=env, text=True,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              start_new_session=True) as proc:
            try:
                deadline = time.monotonic() + 30
                while not ready.exists() and proc.poll() is None and time.monotonic() < deadline:
                    time.sleep(.05)
                self.assertTrue(ready.exists(), proc.stdout.read() if proc.poll() is not None else 'no first frame')
                pid_line, ready_line = ready.read_text().splitlines()
                self.assertEqual(ready_line, 'ready=1')
                os.kill(int(pid_line.removeprefix('pid=')), signal.SIGTERM)
                self.assertEqual(proc.wait(timeout=5), 0)
            finally:
                if proc.poll() is None:
                    os.killpg(proc.pid, signal.SIGTERM)
                    try:
                        proc.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        os.killpg(proc.pid, signal.SIGKILL)
                        proc.wait()

    @unittest.skipUnless(STAGE.exists() and shutil.which('weston'), 'requires stage and Weston')
    def test_wayland_status_probe_keeps_the_saver_gl_context(self):
        runtime = self.path / 'runtime'
        runtime.mkdir(mode=0o700)
        env = (self.env | mesa('3.3') | {'XDG_RUNTIME_DIR': str(runtime),
               'XDG_SESSION_TYPE': 'wayland', 'WAYLAND_DISPLAY': 'lull-test',
               'LIBGL_DEBUG': 'quiet', 'SDL_VIDEODRIVER': 'wayland'})
        env.pop('DISPLAY', None)
        ready = runtime / 'saver.ready'
        env['LULL_SAVER_READY_FILE'] = str(ready)
        socket = runtime / env['WAYLAND_DISPLAY']

        with (runtime / 'weston.log').open('w+') as server_log:
            with subprocess.Popen(['weston', '--backend=headless-backend.so', '--use-pixman',
                                   '--socket=lull-test', '--idle-time=0'],
                                  env=env, stdout=server_log, stderr=subprocess.STDOUT) as server:
                try:
                    deadline = time.monotonic() + 10
                    while not socket.is_socket() and server.poll() is None and time.monotonic() < deadline:
                        time.sleep(.05)
                    server_log.seek(0)
                    self.assertTrue(socket.is_socket(), server_log.read())
                    with (runtime / 'saver.log').open('w+') as saver_log, subprocess.Popen(
                            [STAGE, '--saver', '--windowed', '--no-sound', '--world', 'rainroom'],
                            env=env, stdout=saver_log, stderr=subprocess.STDOUT) as saver:
                        try:
                            deadline = time.monotonic() + 30
                            while not ready.exists() and saver.poll() is None and time.monotonic() < deadline:
                                time.sleep(.05)
                            saver_log.seek(0)
                            self.assertTrue(ready.exists(), saver_log.read())
                            self.assertIn('ready=1', ready.read_text())
                        finally:
                            if saver.poll() is None:
                                saver.terminate()
                                try:
                                    saver.wait(timeout=5)
                                except subprocess.TimeoutExpired:
                                    saver.kill()
                finally:
                    if server.poll() is None:
                        server.terminate()
                        try:
                            server.wait(timeout=5)
                        except subprocess.TimeoutExpired:
                            server.kill()

    def test_software_retry_routes_both_glx_and_egl_to_mesa(self):
        mesa_manifest = self.path / '50_mesa.json'
        mesa_manifest.touch()
        env = {
            '__GLX_VENDOR_LIBRARY_NAME': 'nvidia',
            '__EGL_VENDOR_LIBRARY_FILENAMES': '/etc/10_nvidia.json',
            '__NV_PRIME_RENDER_OFFLOAD': '1',
            '__NV_PRIME_RENDER_OFFLOAD_PROVIDER': 'NVIDIA-G0',
            'WAYLAND_DISPLAY': 'wayland-0',
        }
        with patch.object(render_recovery, 'MESA_EGL_MANIFESTS', (self.path / 'missing', mesa_manifest)):
            retry = render_recovery.mesa_software_environment(env)
        self.assertEqual(retry['LIBGL_ALWAYS_SOFTWARE'], '1')
        self.assertEqual(retry['__GLX_VENDOR_LIBRARY_NAME'], 'mesa')
        self.assertEqual(retry['__EGL_VENDOR_LIBRARY_FILENAMES'], str(mesa_manifest))
        self.assertEqual(retry['WAYLAND_DISPLAY'], 'wayland-0')
        self.assertNotIn('__NV_PRIME_RENDER_OFFLOAD', retry)
        self.assertNotIn('__NV_PRIME_RENDER_OFFLOAD_PROVIDER', retry)
        self.assertEqual(env['__GLX_VENDOR_LIBRARY_NAME'], 'nvidia')

    def test_stage_restarts_once_and_passes_the_second_renderer_status(self):
        with patch.dict(os.environ, {}, clear=True), \
                patch.object(studio, 'ensure_engine_built', return_value=STAGE), \
                patch.object(studio, '_create_settings'), \
                patch.object(studio, 'ensure_world_plates'), \
                patch.object(studio, 'is_wallpaper_active', return_value=False), \
                patch.object(studio, '_wait_renderer', side_effect=[-signal.SIGABRT, -signal.SIGSEGV]) as run, \
                patch.object(studio.time, 'localtime', return_value=time.struct_time((2026, 12, 22, 12, 0, 0, 0, 0, 0))), \
                patch.object(studio.subprocess, 'Popen'):
            self.assertEqual(studio._run_stage(['--saver'], live=True), 128 + signal.SIGSEGV)
        self.assertEqual(run.call_count, 2)
        self.assertEqual(run.call_args.kwargs['env']['LIBGL_ALWAYS_SOFTWARE'], '1')
        self.assertEqual(run.call_args.kwargs['env']['__GLX_VENDOR_LIBRARY_NAME'], 'mesa')
        self.assertEqual(run.call_args_list[0].args, run.call_args_list[1].args)

    def test_qt_studio_retry_uses_software_scene_graph(self):
        with patch.dict(os.environ, {}, clear=True), \
                patch.object(studio, '_find_qt_studio_binary', return_value=STUDIO), \
                patch.object(studio, 'ensure_studio_settings'), \
                patch.object(studio, 'ensure_world_plates'), \
                patch.object(studio, '_spawn_cache_warmer'), \
                patch.object(studio, '_wait_renderer', side_effect=[GRAPHICS_UNAVAILABLE, 0]) as run:
            self.assertEqual(studio._try_launch_qt_studio(['--studio', '--world', 'rainroom']), 0)
        self.assertEqual(run.call_count, 2)
        self.assertEqual(run.call_args.kwargs['env']['QT_QUICK_BACKEND'], 'software')
        self.assertEqual(run.call_args_list[0].args, run.call_args_list[1].args)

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
static const GLubyte *renderer = (const GLubyte *)"Mesa Intel(R) HD Graphics 3000 (SNB GT2)";
static const GLubyte *version = (const GLubyte *)"3.3 (Core Profile) Mesa 25.0.7";
const GLubyte *glGetString(GLenum k) {
    if (k == GL_RENDERER) return renderer;
    if (k == GL_VERSION) return version;
    return (const GLubyte *)"Intel";
}
void glGetIntegerv(GLenum k, GLint *v) {
    if (k == GL_MAJOR_VERSION || k == GL_MINOR_VERSION) *v = 3;
    else *v = k == GL_READ_FRAMEBUFFER_BINDING ? read_id : draw_id;
}
static void *load_symbol(const char *name) { return (void *)glGetIntegerv; }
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
    assert(fun_gl_load(load_symbol) && !fun_gl_caps()->has_timer_query);
    assert(fun_gl_caps()->gpu_tier == FUN_GPU_INTEGRATED);
    renderer = (const GLubyte *)"Mesa Intel(R) HD Graphics 4000 (IVB GT2)";
    assert(fun_gl_load(load_symbol) && fun_gl_caps()->has_timer_query);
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
