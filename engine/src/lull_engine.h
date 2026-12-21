#ifndef LULL_ENGINE_H
#define LULL_ENGINE_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct LullEngine LullEngine;

/* Create/destroy engine instance (no GL context required yet). */
LullEngine *lull_engine_create(const char *worlds_dir,
                               const char *shaders_dir,
                               const char *theme_path,
                               bool enable_audio_synth);
void        lull_engine_destroy(LullEngine *eng);

/* Host-owned OpenGL 3.3+ Core context lifecycle (e.g. GtkGLArea realize/resize/render/unrealize). */
bool        lull_engine_gl_init_with_loader(LullEngine *eng, int width, int height, void *(*loader)(const char *));
bool        lull_engine_gl_init(LullEngine *eng, int width, int height);
void        lull_engine_gl_resize(LullEngine *eng, int width, int height);
void        lull_engine_gl_unrealize(LullEngine *eng);
void        lull_engine_set_target_hz(LullEngine *eng, int hz);
bool        lull_engine_gl_render(LullEngine *eng,
                                  unsigned int target_fbo,
                                  int width,
                                  int height,
                                  double dt);

/* World catalog & selection (JSON strings owned by engine, valid until next call on same getter). */
const char *lull_engine_get_catalog_json(LullEngine *eng);
bool        lull_engine_select_world(LullEngine *eng, const char *world_id, bool instant);
const char *lull_engine_get_active_world_id(LullEngine *eng);
void        lull_engine_set_world_param(LullEngine *eng, const char *param_name, float value);
void        lull_engine_reset_world_params(LullEngine *eng);
void        lull_engine_fresh_seed(LullEngine *eng);
void        lull_engine_reload_shaders(LullEngine *eng);
void        lull_engine_set_world_favorite(LullEngine *eng, const char *world_id, bool favorite);

/* Live Audio, Look, Scene, Lab & Interaction controls. */
void        lull_engine_set_audio(LullEngine *eng,
                                  bool enabled,
                                  const char *preset_name,
                                  bool auto_follow,
                                  float volume,
                                  const char *layer2_name,
                                  float layer2_volume,
                                  bool capture_reactive);
void        lull_engine_set_clock_mode(LullEngine *eng, const char *clock_mode);
void        lull_engine_set_look(LullEngine *eng,
                                 bool show_clock,
                                 const char *clock_style,
                                 const char *clock_pos,
                                 bool clock_24h,
                                 bool clock_subtle,
                                 const char *amber_mode,
                                 bool vinyl_mood,
                                 bool room_light_auto,
                                 bool zen_mode);
void        lull_engine_set_scene_tuning(LullEngine *eng,
                                         float speed,
                                         float bloom_mul,
                                         float audio_gain,
                                         bool sun_override,
                                         float sun_val,
                                         bool touch_canvas,
                                         bool terrarium_memory,
                                         bool weather_enabled);
void        lull_engine_set_lab(LullEngine *eng,
                                bool profile_passes,
                                bool split_ab,
                                float split_x);
void        lull_engine_set_pointer(LullEngine *eng, float u, float v);
void        lull_engine_touch(LullEngine *eng, float u, float v, float strength, bool down);
void        lull_engine_set_location(LullEngine *eng, double lat, double lon);
void        lull_engine_set_external_duck(LullEngine *eng, bool playing);
void        lull_engine_trigger_click(LullEngine *eng, float hz);
void        lull_engine_trigger_chime(LullEngine *eng);

/* Diagnostics & live state JSON (queried on demand; never forced onto resting canvas). */
const char *lull_engine_get_status_json(LullEngine *eng);

#ifdef __cplusplus
}
#endif

#endif /* LULL_ENGINE_H */
