"""Clean ctypes bridge to native liblull_engine.so (OpenGL 4.6 + audio + bespoke clocks)."""
from __future__ import annotations

import ctypes
import json
from pathlib import Path
from typing import Any

from ..paths import ROOT

GL_DRAW_FRAMEBUFFER_BINDING = 0x8CA6


def find_engine_library(root: Path | None = None) -> Path:
    base = Path(root) if root is not None else ROOT
    candidates = [
        base / 'engine' / 'bin' / 'liblull_engine.so',
        base / 'liblull_engine.so',
        Path('/usr/local/lib/lull/liblull_engine.so'),
        Path('/usr/lib/lull/liblull_engine.so'),
        Path.home() / '.local' / 'lib' / 'lull' / 'liblull_engine.so',
    ]
    for path in candidates:
        if path.is_file():
            return path
    raise FileNotFoundError(
        'liblull_engine.so not found; run `make -C engine all` to build the native engine library.'
    )


def find_engine_assets(root: Path | None = None) -> tuple[Path, Path, Path]:
    base = Path(root) if root is not None else ROOT
    worlds = base / 'worlds'
    shaders = base / 'engine' / 'shaders'
    theme = base / 'engine' / 'ui_theme.toml'
    if not shaders.is_dir():
        shaders = base / 'shaders'
    if not theme.is_file():
        theme = base / 'ui_theme.toml'
    return worlds, shaders, theme


class LullEngineBridge:
    """Host-agnostic Python handle around a native LullEngine instance."""

    def __init__(self, *, root: Path | None = None, enable_audio_synth: bool = True) -> None:
        self.lib_path = find_engine_library(root)
        self.worlds_dir, self.shaders_dir, self.theme_path = find_engine_assets(root)
        self._lib = ctypes.CDLL(str(self.lib_path))
        self._gl = ctypes.CDLL('libGL.so.1')
        self._bind_signatures()
        self._ptr = self._lib.lull_engine_create(
            str(self.worlds_dir).encode('utf-8'),
            str(self.shaders_dir).encode('utf-8'),
            str(self.theme_path).encode('utf-8'),
            bool(enable_audio_synth),
        )
        if not self._ptr:
            raise RuntimeError('lull_engine_create() returned NULL')
        self.gl_initialized = False

    def _bind_signatures(self) -> None:
        L = self._lib
        L.lull_engine_create.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_bool]
        L.lull_engine_create.restype = ctypes.c_void_p
        L.lull_engine_destroy.argtypes = [ctypes.c_void_p]

        L.lull_engine_gl_init.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
        L.lull_engine_gl_init.restype = ctypes.c_bool
        L.lull_engine_gl_resize.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
        L.lull_engine_gl_unrealize.argtypes = [ctypes.c_void_p]
        L.lull_engine_gl_render.argtypes = [
            ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_int, ctypes.c_double,
        ]
        L.lull_engine_gl_render.restype = ctypes.c_bool

        L.lull_engine_get_catalog_json.argtypes = [ctypes.c_void_p]
        L.lull_engine_get_catalog_json.restype = ctypes.c_char_p
        L.lull_engine_select_world.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_bool]
        L.lull_engine_select_world.restype = ctypes.c_bool
        L.lull_engine_get_active_world_id.argtypes = [ctypes.c_void_p]
        L.lull_engine_get_active_world_id.restype = ctypes.c_char_p
        L.lull_engine_set_world_param.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_float]
        L.lull_engine_reset_world_params.argtypes = [ctypes.c_void_p]
        L.lull_engine_fresh_seed.argtypes = [ctypes.c_void_p]
        L.lull_engine_reload_shaders.argtypes = [ctypes.c_void_p]
        L.lull_engine_set_world_favorite.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_bool]

        L.lull_engine_set_audio.argtypes = [
            ctypes.c_void_p, ctypes.c_bool, ctypes.c_char_p, ctypes.c_bool,
            ctypes.c_float, ctypes.c_char_p, ctypes.c_float, ctypes.c_bool,
        ]
        L.lull_engine_set_look.argtypes = [
            ctypes.c_void_p, ctypes.c_bool, ctypes.c_char_p, ctypes.c_char_p,
            ctypes.c_bool, ctypes.c_bool, ctypes.c_char_p, ctypes.c_bool, ctypes.c_bool, ctypes.c_bool,
        ]
        L.lull_engine_set_scene_tuning.argtypes = [
            ctypes.c_void_p, ctypes.c_float, ctypes.c_float, ctypes.c_float,
            ctypes.c_bool, ctypes.c_float, ctypes.c_bool, ctypes.c_bool, ctypes.c_bool,
        ]
        L.lull_engine_set_lab.argtypes = [ctypes.c_void_p, ctypes.c_bool, ctypes.c_bool, ctypes.c_float]
        L.lull_engine_set_pointer.argtypes = [ctypes.c_void_p, ctypes.c_float, ctypes.c_float]
        L.lull_engine_touch.argtypes = [ctypes.c_void_p, ctypes.c_float, ctypes.c_float, ctypes.c_float, ctypes.c_bool]
        L.lull_engine_set_location.argtypes = [ctypes.c_void_p, ctypes.c_double, ctypes.c_double]
        L.lull_engine_set_external_duck.argtypes = [ctypes.c_void_p, ctypes.c_bool]
        L.lull_engine_trigger_click.argtypes = [ctypes.c_void_p, ctypes.c_float]
        L.lull_engine_trigger_chime.argtypes = [ctypes.c_void_p]

        L.lull_engine_get_status_json.argtypes = [ctypes.c_void_p]
        L.lull_engine_get_status_json.restype = ctypes.c_char_p

        self._gl.glGetIntegerv.argtypes = [ctypes.c_uint, ctypes.POINTER(ctypes.c_int)]

    def current_draw_fbo(self) -> int:
        val = ctypes.c_int(0)
        self._gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, ctypes.byref(val))
        return max(0, int(val.value))

    def gl_init(self, width: int, height: int) -> bool:
        if not self._ptr:
            return False
        ok = bool(self._lib.lull_engine_gl_init(self._ptr, int(width), int(height)))
        self.gl_initialized = ok
        return ok

    def gl_resize(self, width: int, height: int) -> None:
        if self._ptr and self.gl_initialized:
            self._lib.lull_engine_gl_resize(self._ptr, int(width), int(height))

    def gl_render(self, target_fbo: int, width: int, height: int, dt: float) -> bool:
        if not self._ptr or not self.gl_initialized:
            return False
        return bool(
            self._lib.lull_engine_gl_render(
                self._ptr, ctypes.c_uint(target_fbo), int(width), int(height), float(dt)
            )
        )

    def gl_unrealize(self) -> None:
        if self._ptr and self.gl_initialized:
            self._lib.lull_engine_gl_unrealize(self._ptr)
            self.gl_initialized = False

    def destroy(self) -> None:
        if self._ptr:
            self._lib.lull_engine_destroy(self._ptr)
            self._ptr = None
            self.gl_initialized = False

    def catalog(self) -> list[dict[str, Any]]:
        if not self._ptr:
            return []
        raw = self._lib.lull_engine_get_catalog_json(self._ptr)
        return json.loads(raw.decode('utf-8')) if raw else []

    def select_world(self, world_id: str, *, instant: bool = False) -> bool:
        if not self._ptr or not world_id:
            return False
        return bool(self._lib.lull_engine_select_world(self._ptr, world_id.encode('utf-8'), bool(instant)))

    def active_world_id(self) -> str:
        if not self._ptr:
            return ''
        raw = self._lib.lull_engine_get_active_world_id(self._ptr)
        return raw.decode('utf-8') if raw else ''

    def set_world_param(self, name: str, value: float) -> None:
        if self._ptr:
            self._lib.lull_engine_set_world_param(self._ptr, name.encode('utf-8'), float(value))

    def reset_world_params(self) -> None:
        if self._ptr:
            self._lib.lull_engine_reset_world_params(self._ptr)

    def fresh_seed(self) -> None:
        if self._ptr:
            self._lib.lull_engine_fresh_seed(self._ptr)

    def reload_shaders(self) -> None:
        if self._ptr:
            self._lib.lull_engine_reload_shaders(self._ptr)

    def set_world_favorite(self, world_id: str, favorite: bool) -> None:
        if self._ptr:
            self._lib.lull_engine_set_world_favorite(self._ptr, world_id.encode('utf-8'), bool(favorite))

    def set_audio(
        self,
        *,
        enabled: bool,
        preset: str,
        auto_follow: bool,
        volume: float,
        layer2: str,
        layer2_volume: float,
        capture_reactive: bool,
    ) -> None:
        if not self._ptr:
            return
        self._lib.lull_engine_set_audio(
            self._ptr,
            bool(enabled),
            (preset or 'auto').encode('utf-8'),
            bool(auto_follow),
            float(volume),
            (layer2 or 'none').encode('utf-8'),
            float(layer2_volume),
            bool(capture_reactive),
        )

    def set_look(
        self,
        *,
        show_clock: bool,
        clock_style: str,
        clock_pos: str,
        clock_24h: bool,
        clock_subtle: bool,
        amber_mode: str,
        vinyl_mood: bool,
        room_light_auto: bool,
        zen_mode: bool,
    ) -> None:
        if not self._ptr:
            return
        self._lib.lull_engine_set_look(
            self._ptr,
            bool(show_clock),
            (clock_style or 'auto').encode('utf-8'),
            (clock_pos or 'auto').encode('utf-8'),
            bool(clock_24h),
            bool(clock_subtle),
            (amber_mode or 'auto').encode('utf-8'),
            bool(vinyl_mood),
            bool(room_light_auto),
            bool(zen_mode),
        )

    def set_scene_tuning(
        self,
        *,
        speed: float,
        bloom_mul: float,
        audio_gain: float,
        sun_override: bool,
        sun_val: float,
        touch_canvas: bool,
        terrarium_memory: bool,
        weather_enabled: bool,
    ) -> None:
        if not self._ptr:
            return
        self._lib.lull_engine_set_scene_tuning(
            self._ptr,
            float(speed),
            float(bloom_mul),
            float(audio_gain),
            bool(sun_override),
            float(sun_val),
            bool(touch_canvas),
            bool(terrarium_memory),
            bool(weather_enabled),
        )

    def set_lab(self, *, profile_passes: bool, split_ab: bool, split_x: float) -> None:
        if self._ptr:
            self._lib.lull_engine_set_lab(self._ptr, bool(profile_passes), bool(split_ab), float(split_x))

    def set_pointer(self, u: float, v: float) -> None:
        if self._ptr:
            self._lib.lull_engine_set_pointer(self._ptr, float(u), float(v))

    def touch(self, u: float, v: float, strength: float, down: bool) -> None:
        if self._ptr:
            self._lib.lull_engine_touch(self._ptr, float(u), float(v), float(strength), bool(down))

    def set_location(self, lat: float, lon: float) -> None:
        if self._ptr:
            self._lib.lull_engine_set_location(self._ptr, float(lat), float(lon))

    def trigger_click(self, hz: float = 1100.0) -> None:
        if self._ptr:
            self._lib.lull_engine_trigger_click(self._ptr, float(hz))

    def trigger_chime(self) -> None:
        if self._ptr:
            self._lib.lull_engine_trigger_chime(self._ptr)

    def status(self) -> dict[str, Any]:
        if not self._ptr:
            return {}
        raw = self._lib.lull_engine_get_status_json(self._ptr)
        return json.loads(raw.decode('utf-8')) if raw else {}
