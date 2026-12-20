"""Unit tests for the B1 GTK4/libadwaita Studio & liblull_engine.so bridge."""
from __future__ import annotations

import os
from pathlib import Path
import tempfile
import unittest

from lull_app import config_store
from lull_app.gtk_studio import ensure_gl_env
from lull_app.gtk_studio.engine_bridge import LullEngineBridge, find_engine_library
from lull_app.gtk_studio.moods import (
    CLOCK_STYLES,
    MOOD_COLLECTIONS,
    SOUND_GROUPS,
    playlist_world_ids,
    world_matches_mood,
)


class TestGtkStudioEngineAndMoods(unittest.TestCase):
    def test_engine_library_loads_catalog_and_controls(self) -> None:
        lib_path = find_engine_library()
        self.assertTrue(lib_path.is_file())
        eng = LullEngineBridge(enable_audio_synth=False)
        try:
            cat = eng.catalog()
            self.assertGreaterEqual(len(cat), 24)
            ids = {w['id'] for w in cat}
            for sig in ('rainroom', 'hifi', 'alcove', 'sumi', 'aurora', 'mycelium'):
                self.assertIn(sig, ids)

            self.assertTrue(eng.select_world('sumi', instant=True))
            self.assertEqual(eng.active_world_id(), 'sumi')
            self.assertFalse(eng.select_world('nonexistent_world_xyz', instant=True))

            eng.set_world_favorite('sumi', True)
            cat2 = {w['id']: w for w in eng.catalog()}
            self.assertTrue(cat2['sumi']['favorite'])

            eng.set_look(
                show_clock=True,
                clock_style='seal',
                clock_pos='top_right',
                clock_24h=True,
                clock_subtle=False,
                amber_mode='auto',
                vinyl_mood=True,
                room_light_auto=True,
                zen_mode=False,
            )
            eng.set_scene_tuning(
                speed=1.1,
                bloom_mul=1.0,
                audio_gain=1.0,
                sun_override=False,
                sun_val=0.0,
                touch_canvas=True,
                terrarium_memory=True,
                weather_enabled=False,
            )
            eng.set_lab(profile_passes=False, split_ab=False, split_x=0.5)
            st = eng.status()
            self.assertEqual(st['world_id'], 'sumi')
            self.assertFalse(st['gl_ready'])
        finally:
            eng.destroy()

    def test_moods_and_sound_groups_cover_product(self) -> None:
        eng = LullEngineBridge(enable_audio_synth=False)
        try:
            cat = eng.catalog()
        finally:
            eng.destroy()

        # Every world belongs to at least one human mood collection besides All/Favorites
        mood_ids = [mid for mid, _, _ in MOOD_COLLECTIONS if mid not in ('all', 'favorites', 'curated')]
        for world in cat:
            matched = [m for m in mood_ids if world_matches_mood(world, m, set())]
            self.assertTrue(matched, f"World {world['id']} not covered by any mood collection")

        # All 20 soundscape presets are grouped cleanly
        grouped = {pid for _g, items in SOUND_GROUPS for pid, _name, _desc in items}
        self.assertEqual(len(grouped), len(config_store.SOUND_PRESETS))
        self.assertEqual(grouped, set(config_store.SOUND_PRESETS))

        # All 14 clock styles present
        self.assertEqual(len(CLOCK_STYLES), 14)

        # Playlist resolution works for favorites and day_arc
        self.assertEqual(playlist_world_ids(cat, 'favorites', {'sumi', 'rainroom'}), ['rainroom', 'sumi'])
        self.assertGreater(len(playlist_world_ids(cat, 'day_arc', set())), 0)

    def test_ensure_gl_env_x11_vs_wayland(self) -> None:
        old_env = os.environ.copy()
        try:
            os.environ.pop('WAYLAND_DISPLAY', None)
            os.environ.pop('GDK_DEBUG', None)
            os.environ['DISPLAY'] = ':0'
            ensure_gl_env()
            self.assertIn('gl-glx', os.environ.get('GDK_DEBUG', ''))

            os.environ.pop('GDK_DEBUG', None)
            os.environ['WAYLAND_DISPLAY'] = 'wayland-0'
            ensure_gl_env()
            self.assertEqual(os.environ.get('GDK_DEBUG', ''), '')
        finally:
            os.environ.clear()
            os.environ.update(old_env)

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


if __name__ == '__main__':
    unittest.main()
