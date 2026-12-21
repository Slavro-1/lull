#define _GNU_SOURCE
#include "lull_engine.h"

#include <ctype.h>
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <glib.h>

#include "audio.h"
#include "gl_loader.h"
#include "hud_internal.h"
#include "hud_ui.h"
#include "pipeline.h"
#include "system_info.h"
#include "world.h"

typedef void *(*GenericProcFn)(const char *);

static void *engine_gl_proc_loader(const char *name) {
    static GenericProcFn fn_egl = NULL;
    static GenericProcFn fn_glx = NULL;
    static bool resolved = false;
    if (!resolved) {
        resolved = true;
        void *s = dlsym(RTLD_DEFAULT, "eglGetProcAddress");
        if (s) memcpy(&fn_egl, &s, sizeof(s));
        s = dlsym(RTLD_DEFAULT, "glXGetProcAddressARB");
        if (!s) s = dlsym(RTLD_DEFAULT, "glXGetProcAddress");
        if (s) memcpy(&fn_glx, &s, sizeof(s));
    }
    void *p = NULL;
    if (fn_egl) p = fn_egl(name);
    if (!p && fn_glx) p = fn_glx(name);
    if (!p) p = dlsym(RTLD_DEFAULT, name);
    return p;
}

typedef struct SavedGLState {
    GLint draw_fbo;
    GLint read_fbo;
    GLint viewport[4];
    GLint scissor_box[4];
    GLboolean scissor_enabled;
    GLboolean blend_enabled;
    GLint blend_src_rgb;
    GLint blend_dst_rgb;
    GLint blend_src_a;
    GLint blend_dst_a;
    GLboolean depth_enabled;
    GLboolean cull_enabled;
    GLint current_program;
    GLint current_vao;
    GLint active_tex;
    GLint unpack_align;
    GLint unpack_row_len;
    GLboolean color_mask[4];
} SavedGLState;

static void save_gl_state(SavedGLState *st) {
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &st->draw_fbo);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &st->read_fbo);
    glGetIntegerv(GL_VIEWPORT, st->viewport);
    glGetIntegerv(GL_SCISSOR_BOX, st->scissor_box);
    st->scissor_enabled = glIsEnabled(GL_SCISSOR_TEST);
    st->blend_enabled = glIsEnabled(GL_BLEND);
    glGetIntegerv(GL_BLEND_SRC_RGB, &st->blend_src_rgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &st->blend_dst_rgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &st->blend_src_a);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &st->blend_dst_a);
    st->depth_enabled = glIsEnabled(GL_DEPTH_TEST);
    st->cull_enabled = glIsEnabled(GL_CULL_FACE);
    glGetIntegerv(GL_CURRENT_PROGRAM, &st->current_program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &st->current_vao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &st->active_tex);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &st->unpack_align);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &st->unpack_row_len);
    glGetBooleanv(GL_COLOR_WRITEMASK, st->color_mask);
}

static void restore_gl_state(const SavedGLState *st) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, st->unpack_align);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, st->unpack_row_len);
    glColorMask(st->color_mask[0], st->color_mask[1], st->color_mask[2], st->color_mask[3]);
    if (st->depth_enabled) glEnable(GL_DEPTH_TEST);
    else glDisable(GL_DEPTH_TEST);
    if (st->cull_enabled) glEnable(GL_CULL_FACE);
    else glDisable(GL_CULL_FACE);
    if (st->blend_enabled) glEnable(GL_BLEND);
    else glDisable(GL_BLEND);
    glBlendFuncSeparate((GLenum)st->blend_src_rgb, (GLenum)st->blend_dst_rgb,
                        (GLenum)st->blend_src_a, (GLenum)st->blend_dst_a);
    if (st->scissor_enabled) glEnable(GL_SCISSOR_TEST);
    else glDisable(GL_SCISSOR_TEST);
    glScissor(st->scissor_box[0], st->scissor_box[1], st->scissor_box[2], st->scissor_box[3]);
    fgl_ActiveTexture((GLenum)st->active_tex);
    fgl_BindVertexArray((GLuint)st->current_vao);
    fgl_UseProgram((GLuint)st->current_program);
    fgl_BindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)st->draw_fbo);
    fgl_BindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)st->read_fbo);
    glViewport(st->viewport[0], st->viewport[1], st->viewport[2], st->viewport[3]);
}

static FunClockStyle parse_clock_style(const char *s) {
    if (!s || !*s || strcmp(s, "auto") == 0 || strcmp(s, "signature") == 0) return FUN_CLOCK_STYLE_SIGNATURE;
    if (strcmp(s, "orbital") == 0) return FUN_CLOCK_STYLE_ORBITAL;
    if (strcmp(s, "seal") == 0) return FUN_CLOCK_STYLE_SEAL;
    if (strcmp(s, "split_tile") == 0 || strcmp(s, "split") == 0) return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "ghost") == 0) return FUN_CLOCK_STYLE_MINIMAL;
    if (strcmp(s, "aperture") == 0) return FUN_CLOCK_STYLE_ORBITAL;
    if (strcmp(s, "nixie") == 0) return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "swiss") == 0) return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "horizon") == 0) return FUN_CLOCK_STYLE_MINIMAL;
    if (strcmp(s, "monument") == 0) return FUN_CLOCK_STYLE_EDITORIAL;
    if (strcmp(s, "modern") == 0) return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "chrono") == 0 || strcmp(s, "mono") == 0) return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "minimal") == 0) return FUN_CLOCK_STYLE_MINIMAL;
    if (strcmp(s, "editorial") == 0) return FUN_CLOCK_STYLE_EDITORIAL;
    return FUN_CLOCK_STYLE_SIGNATURE;
}

static FunClockPos parse_clock_pos(const char *s) {
    if (!s || !*s || strcmp(s, "auto") == 0) return FUN_CLOCK_POS_AUTO;
    if (strcmp(s, "top_left") == 0) return FUN_CLOCK_POS_TOP_LEFT;
    if (strcmp(s, "center") == 0) return FUN_CLOCK_POS_CENTER;
    if (strcmp(s, "top_right") == 0) return FUN_CLOCK_POS_TOP_RIGHT;
    if (strcmp(s, "bottom_left") == 0) return FUN_CLOCK_POS_BOTTOM_LEFT;
    return FUN_CLOCK_POS_AUTO;
}

static FunAmberMode parse_amber_mode(const char *s) {
    if (!s || !*s) return FUN_AMBER_AUTO;
    if (strcmp(s, "on") == 0) return FUN_AMBER_ON;
    if (strcmp(s, "off") == 0) return FUN_AMBER_OFF;
    return FUN_AMBER_AUTO;
}

static const char *clock_zone_name(FunClockZone z) {
    switch (z) {
        case FUN_CLOCK_TOP_LEFT:     return "top_left";
        case FUN_CLOCK_TOP_RIGHT:    return "top_right";
        case FUN_CLOCK_BOTTOM_LEFT:  return "bottom_left";
        case FUN_CLOCK_BOTTOM_RIGHT: return "bottom_right";
        case FUN_CLOCK_CENTER_TOP:   return "center";
        case FUN_CLOCK_DIEGETIC:     return "diegetic";
        default:                     return "auto";
    }
}

static void json_append_escaped(GString *out, const char *s) {
    g_string_append_c(out, '"');
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
            switch (*p) {
                case '"':  g_string_append(out, "\\\""); break;
                case '\\': g_string_append(out, "\\\\"); break;
                case '\b': g_string_append(out, "\\b"); break;
                case '\f': g_string_append(out, "\\f"); break;
                case '\n': g_string_append(out, "\\n"); break;
                case '\r': g_string_append(out, "\\r"); break;
                case '\t': g_string_append(out, "\\t"); break;
                default:
                    if (*p < 0x20) g_string_append_printf(out, "\\u%04x", *p);
                    else g_string_append_c(out, (char)*p);
                    break;
            }
        }
    }
    g_string_append_c(out, '"');
}

static double mono_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* The studio has one session-wide player selection shared by its renderers. */
static gint studio_media_playing = -1;
static gint studio_art_revision = 0;

/* Positive revisions identify a PNG already committed by the artwork worker. */
void lull_engine_set_studio_art_revision(int revision) {
    g_atomic_int_set(&studio_art_revision, revision);
}

void lull_engine_set_studio_media_playing(int playing) {
    g_atomic_int_set(&studio_media_playing, playing);
}

struct LullEngine {
    int last_duck;
    uint32_t last_luma_frame;
    float media_luma_bl, media_luma_br;
    char worlds_dir[512];
    char shaders_dir[512];
    char theme_path[512];

    FunWorldCatalog cat;
    FunWorldGPU gpu;
    FunPipeline pipe;
    FunHUD *hud;
    FunAudioEngine *audio;
    FunLiveState sys;
    FunStudioControls ctrl;

    bool gl_ready;
    int cur_idx;
    int pending_idx;
    bool pending_instant;
    bool pending_fresh_seed;
    bool pending_reload_shaders;

    double world_elapsed;
    double last_sys_poll;
    double last_reload_check;
    double last_pointer_move;
    double lat;
    double lon;

    float mouse_u, mouse_v;
    float para_x, para_y;
    float amber_cur;
    float room_light_cur;
    float media_tint_cur[4];
    float touch_u, touch_v, touch_rad, touch_energy;
    bool touch_down;

    char gl_version[128];
    char gl_renderer[160];
    char gl_vendor[128];
    char last_error[1024];

    GString *catalog_json;
    GString *status_json;
};

static void merge_user_worlds(FunWorldCatalog *cat) {
    char cfg[384], user_dir[512];
    if (!fun_sys_config_dir(cfg, sizeof(cfg))) return;
    snprintf(user_dir, sizeof(user_dir), "%s/worlds", cfg);
    FunWorldCatalog extra;
    memset(&extra, 0, sizeof(extra));
    int n = fun_world_scan(&extra, user_dir, false);
    for (int i = 0; i < n; ++i) {
        int existing = fun_world_find(cat, extra.items[i].id);
        if (existing >= 0) {
            cat->items[existing] = extra.items[i];
        } else if (cat->count < FUN_MAX_WORLDS) {
            cat->items[cat->count++] = extra.items[i];
        }
    }
}

LullEngine *lull_engine_create(const char *worlds_dir,
                               const char *shaders_dir,
                               const char *theme_path,
                               bool enable_audio_synth) {
    LullEngine *e = (LullEngine *)calloc(1, sizeof(LullEngine));
    if (!e) return NULL;
    e->last_duck = -1;
    e->media_luma_bl = e->media_luma_br = 0.15f;
    snprintf(e->worlds_dir, sizeof(e->worlds_dir), "%s", worlds_dir ? worlds_dir : "");
    snprintf(e->shaders_dir, sizeof(e->shaders_dir), "%s", shaders_dir ? shaders_dir : "");
    snprintf(e->theme_path, sizeof(e->theme_path), "%s", theme_path ? theme_path : "");

    fun_world_scan(&e->cat, e->worlds_dir, false);
    merge_user_worlds(&e->cat);

    fun_sys_init(&e->sys, 0.0, 0.0);
    fun_sys_update(&e->sys, 0.0, e->lat, e->lon);

    e->ctrl.show_clock = true;
    e->ctrl.clock_style = FUN_CLOCK_STYLE_SIGNATURE;
    e->ctrl.clock_pos = FUN_CLOCK_POS_AUTO;
    e->ctrl.clock_24h = false;
    e->ctrl.amber_mode = FUN_AMBER_AUTO;
    e->ctrl.vinyl_mood = true;
    e->ctrl.touch_canvas = true;
    e->ctrl.room_light_auto = true;
    e->ctrl.terrarium_memory = true;
    e->ctrl.speed = 1.0f;
    e->ctrl.bloom_mul = 1.0f;
    e->ctrl.audio_gain = 1.0f;
    e->ctrl.sound_auto = true;
    e->ctrl.sound_volume = 0.45f;
    e->ctrl.sound_layer2 = FUN_SOUND_NONE;
    e->ctrl.sound_layer2_volume = 0.35f;

    e->cur_idx = fun_world_find(&e->cat, "rainroom");
    if (e->cur_idx < 0) e->cur_idx = 0;
    e->pending_idx = -1;
    e->mouse_u = 0.5f;
    e->mouse_v = 0.5f;
    e->last_pointer_move = mono_sec();

    if (enable_audio_synth) {
        e->audio = fun_audio_create(false, true);
    }

    e->catalog_json = g_string_new("");
    e->status_json = g_string_new("");
    return e;
}

static void engine_load_active_world(LullEngine *e, int idx, bool instant) {
    if (!e || !e->gl_ready || idx < 0 || idx >= e->cat.count) return;
    if (e->gpu.main_prog && e->cur_idx >= 0 && e->cur_idx < e->cat.count &&
        e->ctrl.terrarium_memory && e->cat.items[e->cur_idx].pass_count > 0) {
        fun_pipeline_save_sim_state(&e->pipe, &e->gpu, e->cat.items[e->cur_idx].id);
    }
    if (!instant && e->gpu.main_prog) {
        fun_pipeline_begin_crossfade(&e->pipe);
    }
    FunWorldGPU next_gpu;
    memset(&next_gpu, 0, sizeof(next_gpu));
    if (fun_world_gpu_load(&next_gpu, &e->cat.items[idx], idx, e->shaders_dir, e->pipe.fullscreen_vert)) {
        fun_world_gpu_destroy(&e->gpu);
        e->gpu = next_gpu;
        e->cur_idx = idx;
        fun_pipeline_clear_sim(&e->pipe);
        if (e->ctrl.terrarium_memory && e->cat.items[idx].pass_count > 0) {
            fun_pipeline_load_sim_state(&e->pipe, &e->gpu, e->cat.items[idx].id);
        }
        e->last_error[0] = '\0';
        e->last_luma_frame = 0;
        if (e->hud) {
            fun_hud_mark_dirty(e->hud);
        }
        if (e->audio && e->ctrl.sound_auto) {
            e->ctrl.sound_preset = e->cat.items[idx].sound_preset;
            fun_audio_set_soundscape(e->audio, e->ctrl.sound_preset, e->ctrl.sound_volume, e->ctrl.sound_enabled);
        }
    } else {
        snprintf(e->last_error, sizeof(e->last_error), "%s",
                 next_gpu.last_error[0] ? next_gpu.last_error : "Failed to compile world shader");
        fun_world_gpu_destroy(&next_gpu);
    }
}

bool lull_engine_gl_init(LullEngine *e, int width, int height) {
    return lull_engine_gl_init_with_loader(e, width, height, engine_gl_proc_loader);
}

bool lull_engine_gl_init_with_loader(LullEngine *e, int width, int height, FunGLProcFn loader) {
    if (!e) return false;
    if (width < 64) width = 64;
    if (height < 64) height = 64;

    if (!fun_gl_load(loader)) {
        snprintf(e->last_error, sizeof(e->last_error), "Missing OpenGL 3.3+ Core entry points");
        return false;
    }

    const char *ver = (const char *)glGetString(GL_VERSION);
    const char *ren = (const char *)glGetString(GL_RENDERER);
    const char *ven = (const char *)glGetString(GL_VENDOR);
    snprintf(e->gl_version, sizeof(e->gl_version), "%s", ver ? ver : "unknown");
    snprintf(e->gl_renderer, sizeof(e->gl_renderer), "%s", ren ? ren : "unknown");
    snprintf(e->gl_vendor, sizeof(e->gl_vendor), "%s", ven ? ven : "unknown");

    SavedGLState saved;
    save_gl_state(&saved);

    if (!fun_pipeline_init(&e->pipe, width, height, e->shaders_dir)) {
        fun_pipeline_destroy(&e->pipe);
        snprintf(e->last_error, sizeof(e->last_error), "Failed to initialize OpenGL 3.3+ pipeline");
        restore_gl_state(&saved);
        return false;
    }
    e->pipe.headless_mode = false;
    e->hud = fun_hud_create(e->theme_path, width, height);
    e->gl_ready = true;

    int start_idx = (e->pending_idx >= 0) ? e->pending_idx : e->cur_idx;
    e->pending_idx = -1;
    engine_load_active_world(e, start_idx, true);
    if (!e->gpu.main_prog && strstr(e->last_error, "requires OpenGL 4.3+ compute")) {
        char notice[sizeof e->last_error];
        snprintf(notice, sizeof notice, "%s", e->last_error);
        engine_load_active_world(e, fun_world_find(&e->cat, "rainroom"), true);
        if (e->gpu.main_prog) snprintf(e->last_error, sizeof e->last_error, "%s", notice);
    }
    if (!e->gpu.main_prog) {
        lull_engine_gl_unrealize(e);
        restore_gl_state(&saved);
        return false;
    }

    restore_gl_state(&saved);
    return true;
}

void lull_engine_gl_resize(LullEngine *e, int width, int height) {
    if (!e || !e->gl_ready) return;
    if (width < 64) width = 64;
    if (height < 64) height = 64;
    if (e->pipe.width == width && e->pipe.height == height) return;

    SavedGLState saved;
    save_gl_state(&saved);
    fun_pipeline_resize(&e->pipe, width, height);
    if (e->hud) fun_hud_resize(e->hud, width, height);
    restore_gl_state(&saved);
}

void lull_engine_gl_unrealize(LullEngine *e) {
    if (!e || !e->gl_ready) return;
    SavedGLState saved;
    save_gl_state(&saved);

    if (e->gpu.main_prog && e->cur_idx >= 0 && e->cur_idx < e->cat.count &&
        e->ctrl.terrarium_memory && e->cat.items[e->cur_idx].pass_count > 0) {
        fun_pipeline_save_sim_state(&e->pipe, &e->gpu, e->cat.items[e->cur_idx].id);
    }
    fun_world_gpu_destroy(&e->gpu);
    if (e->hud) {
        fun_hud_destroy(e->hud);
        e->hud = NULL;
    }
    fun_pipeline_destroy(&e->pipe);
    e->gl_ready = false;

    restore_gl_state(&saved);
}

void lull_engine_destroy(LullEngine *e) {
    if (!e) return;
    if (e->audio) {
        fun_audio_destroy(e->audio);
        e->audio = NULL;
    }
    if (e->catalog_json) g_string_free(e->catalog_json, TRUE);
    if (e->status_json) g_string_free(e->status_json, TRUE);
    free(e);
}

static void fill_engine_globals(LullEngine *e, FunGlobalsUBO *g, int w, int h,
                                float dt_scaled, const FunAudioSnapshot *audio,
                                const FunWorldMeta *meta, double now) {
    memset(g, 0, sizeof(*g));
    g->res_time[0] = (float)w;
    g->res_time[1] = (float)h;
    g->res_time[2] = (float)e->world_elapsed;
    g->res_time[3] = dt_scaled;

    g->mouse[0] = e->mouse_u;
    g->mouse[1] = e->mouse_v;
    g->mouse[2] = e->para_x;
    g->mouse[3] = e->para_y;

    if (audio) {
        g->audio[0] = audio->bass;
        g->audio[1] = audio->mid;
        g->audio[2] = audio->treble;
        g->audio[3] = audio->beat;
        g->audio_meta[0] = audio->energy;
        g->audio_meta[1] = audio->active;
    }
    g->audio_meta[2] = e->ctrl.audio_gain;
    g->audio_meta[3] = e->ctrl.speed;

    g->date[0] = e->sys.year;
    g->date[1] = e->sys.month;
    g->date[2] = e->sys.day;
    g->date[3] = e->sys.weekday;
    g->clock_meta[0] = e->ctrl.clock_mode == FUN_CLOCK_MODE_BUILTIN ? 1.0f
                     : e->ctrl.clock_mode == FUN_CLOCK_MODE_CLASSIC ? 2.0f : 0.0f;
    g->clock_meta[1] = e->sys.hour >= 12;
    g->clock_meta[2] = e->ctrl.clock_24h;
    g->clock_meta[3] = e->ctrl.clock_subtle;
    int clk_hr = e->sys.hour;
    if (!e->ctrl.clock_24h) {
        clk_hr = clk_hr % 12;
        if (clk_hr == 0) clk_hr = 12;
    }
    g->clock[0] = (float)clk_hr;
    g->clock[1] = (float)e->sys.minute;
    g->clock[2] = (float)e->sys.second;
    g->clock[3] = e->sys.day_fraction;

    g->astro[0] = e->ctrl.sun_override ? e->ctrl.sun_override_val : e->sys.sun_elevation;
    g->astro[1] = e->sys.moon_phase;
    g->astro[2] = e->sys.sidereal_rad;
    g->astro[3] = (float)e->sys.weather_kind;

    g->weather[0] = e->sys.weather_precip;
    g->weather[1] = fminf(1.0f, e->sys.weather_wind_kmh / 45.0f);
    g->weather[2] = e->sys.weather_temp_c;
    g->weather[3] = (e->ctrl.weather_enabled && e->sys.weather_valid) ? 1.0f : 0.0f;

    double still_sec = fmax(0.0, now - e->last_pointer_move);
    float still_t = fmaxf(0.0f, fminf(1.0f, (float)(still_sec / 480.0)));
    float sun_eff = g->astro[0];
    float nd = fmaxf(0.0f, fminf(1.0f, (0.08f - sun_eff) / 0.30f));
    g->life[0] = still_t * still_t * (3.0f - 2.0f * still_t);
    g->life[1] = e->sys.lunar_tide;
    g->life[2] = e->sys.season_frac;
    g->life[3] = nd * nd * (3.0f - 2.0f * nd);

    g->cosmos[0] = e->sys.kp_norm;
    g->cosmos[1] = e->sys.solar_bz;
    g->cosmos[2] = e->sys.iss_prox;
    g->cosmos[3] = e->sys.meteor_peak;

    if (meta) {
        for (int i = 0; i < meta->param_count && i < 4; ++i) g->param0[i] = meta->params[i].value;
        for (int i = 4; i < meta->param_count && i < 8; ++i) g->param1[i - 4] = meta->params[i].value;
    }
}

static void update_clock_luma(LullEngine *e, const FunWorldMeta *wm) {
    uint32_t interval = (e->pipe.crossfade > 0.01f) ? 8 : 45;
    if (e->last_luma_frame != 0 && (e->pipe.frame_index - e->last_luma_frame) < interval) return;

    float blend = e->last_luma_frame ? 0.35f : 1.0f;
    e->media_luma_bl += blend * (fun_pipeline_sample_luma(&e->pipe, 0.14f, 0.88f) - e->media_luma_bl);
    e->media_luma_br += blend * (fun_pipeline_sample_luma(&e->pipe, 0.86f, 0.88f) - e->media_luma_br);
    e->last_luma_frame = e->pipe.frame_index ? e->pipe.frame_index : 1;
    if (!e->hud || e->ctrl.zen_mode || e->ctrl.clock_mode != FUN_CLOCK_MODE_CLASSIC ||
        !wm || wm->clock_zone != FUN_CLOCK_DIEGETIC) return;
    FunClockStyle style = hud_resolve_clock_style(&e->ctrl, wm);
    FunClockZone zone = hud_resolve_clock_zone(&e->ctrl, wm);
    float lx = (zone == FUN_CLOCK_TOP_RIGHT || zone == FUN_CLOCK_BOTTOM_RIGHT) ? 0.85f
             : (zone == FUN_CLOCK_CENTER_TOP) ? 0.50f : 0.15f;
    float ly = (zone == FUN_CLOCK_BOTTOM_LEFT || zone == FUN_CLOCK_BOTTOM_RIGHT) ? 0.85f
             : (style == FUN_CLOCK_STYLE_MONUMENT && zone == FUN_CLOCK_CENTER_TOP) ? 0.22f : 0.15f;
    float span_x = (style == FUN_CLOCK_STYLE_MONUMENT) ? 0.11f : 0.065f;
    float span_y = (style == FUN_CLOCK_STYLE_MONUMENT) ? 0.07f : 0.050f;

    float samples[5] = {
        fun_pipeline_sample_luma(&e->pipe, lx, ly),
        fun_pipeline_sample_luma(&e->pipe, fmaxf(0.03f, lx - span_x), fmaxf(0.03f, ly - span_y)),
        fun_pipeline_sample_luma(&e->pipe, fminf(0.97f, lx + span_x), fmaxf(0.03f, ly - span_y)),
        fun_pipeline_sample_luma(&e->pipe, fmaxf(0.03f, lx - span_x), fminf(0.97f, ly + span_y)),
        fun_pipeline_sample_luma(&e->pipe, fminf(0.97f, lx + span_x), fminf(0.97f, ly + span_y)),
    };
    float sum = 0.0f, lo = 1.0f, hi = 0.0f;
    for (int i = 0; i < 5; ++i) {
        sum += samples[i];
        if (samples[i] < lo) lo = samples[i];
        if (samples[i] > hi) hi = samples[i];
    }
    float luma = sum / 5.0f;
    /* Binary hysteresis between ivory and charcoal ink — never grey mud. */
    float target_dk = (e->hud->clock_dark_ink >= 0.5f)
                    ? (luma < 0.44f ? 0.0f : 1.0f)
                    : (luma > 0.56f ? 1.0f : 0.0f);
    bool target_lc = ((hi - lo) > 0.26f) || (luma >= 0.32f && luma <= 0.66f);
    if (fabsf(target_dk - e->hud->clock_dark_ink) > 0.01f || target_lc != e->hud->clock_low_contrast) {
        e->hud->clock_dark_ink = target_dk;
        e->hud->clock_low_contrast = target_lc;
        e->hud->dirty = true;
    }

}

void lull_engine_set_target_hz(LullEngine *e, int hz) {
    if (e && hz > 0) e->ctrl.effective_hz = hz;
}

bool lull_engine_gl_render(LullEngine *e,
                           unsigned int target_fbo,
                           int width,
                           int height,
                           double dt) {
    if (!e || !e->gl_ready) return false;
    if (dt < 0.0001) dt = 0.016;
    if (dt > 0.1) dt = 0.1;

    SavedGLState saved;
    save_gl_state(&saved);

    if (width >= 64 && height >= 64 && (e->pipe.width != width || e->pipe.height != height)) {
        fun_pipeline_resize(&e->pipe, width, height);
        if (e->hud) fun_hud_resize(e->hud, width, height);
    }

    if (e->pending_idx >= 0) {
        int idx = e->pending_idx;
        bool inst = e->pending_instant;
        e->pending_idx = -1;
        e->pending_instant = false;
        engine_load_active_world(e, idx, inst);
    }

    if (e->pending_fresh_seed) {
        e->pending_fresh_seed = false;
        if (e->cur_idx >= 0 && e->cur_idx < e->cat.count) {
            fun_pipeline_clear_saved_sim_state(e->cat.items[e->cur_idx].id);
            fun_pipeline_clear_sim(&e->pipe);
            e->gpu.needs_init = true;
        }
    }

    if (e->pending_reload_shaders) {
        e->pending_reload_shaders = false;
        engine_load_active_world(e, e->cur_idx, true);
    }

    double now = mono_sec();
    if (now - e->last_sys_poll > 0.45) {
        e->last_sys_poll = now;
        fun_sys_update(&e->sys, e->world_elapsed, e->lat, e->lon);
        if (e->audio) {
            if (e->ctrl.weather_enabled && e->sys.weather_valid) {
                fun_audio_set_weather(e->audio, e->sys.weather_precip,
                                      fminf(1.0f, e->sys.weather_wind_kmh / 45.0f));
            } else {
                fun_audio_set_weather(e->audio, 0.0f, 0.0f);
            }
        }
    }
    int duck = g_atomic_int_get(&studio_media_playing);
    if (duck < 0) duck = e->sys.media_playing;
    if (e->audio && e->last_duck != duck) {
        lull_engine_set_external_duck(e, duck);
        e->last_duck = duck;
    }

    if (e->cur_idx >= 0 && e->cur_idx < e->cat.count && (now - e->last_reload_check > 0.75)) {
        e->last_reload_check = now;
        uint64_t new_mt = 0;
        if (fun_world_check_hot_reload(&e->cat.items[e->cur_idx], e->gpu.latest_mtime, &new_mt)) {
            if (fun_world_gpu_load(&e->gpu, &e->cat.items[e->cur_idx], e->cur_idx,
                                   e->shaders_dir, e->pipe.fullscreen_vert)) {
                fun_pipeline_clear_sim(&e->pipe);
                e->last_error[0] = '\0';
            } else {
                e->gpu.latest_mtime = new_mt;
                snprintf(e->last_error, sizeof(e->last_error), "%s", e->gpu.last_error);
            }
        }
    }

    e->world_elapsed += dt * e->ctrl.speed;

    float tx_p = e->mouse_u * 2.0f - 1.0f;
    float ty_p = e->mouse_v * 2.0f - 1.0f;
    e->para_x += (tx_p - e->para_x) * fminf(1.0f, (float)dt * 4.5f);
    e->para_y += (ty_p - e->para_y) * fminf(1.0f, (float)dt * 4.5f);

    if (g_atomic_int_get(&studio_media_playing) < 0) {
        fun_pipeline_sync_album_art(&e->pipe, &e->sys);
    } else {
        int revision = g_atomic_int_get(&studio_art_revision);
        if (revision == 0) {
            e->pipe.has_album_art = false;
        } else if (!e->pipe.has_album_art || e->pipe.album_art_mtime != (uint64_t)revision) {
            FunLiveState art = {0};
            art.media_active = true;
            art.media_art_mtime = (uint64_t)revision;
            g_snprintf(art.media_art_path, sizeof art.media_art_path, "%s/lull/album_art.png", g_get_user_cache_dir());
            fun_pipeline_sync_album_art(&e->pipe, &art);
        }
    }

    bool want_amber = (e->ctrl.amber_mode == FUN_AMBER_ON) ||
                      (e->ctrl.amber_mode == FUN_AMBER_AUTO && (e->sys.hour >= 23 || e->sys.hour < 6));
    e->amber_cur += ((want_amber ? 1.0f : 0.0f) - e->amber_cur) * fminf(1.0f, (float)dt * 2.5f);

    float rl_target = 0.0f;
    if (e->ctrl.room_light_auto) {
        float lux = e->sys.has_als_sensor
                  ? e->sys.room_lux_norm
                  : fmaxf(0.0f, fminf(1.0f, (e->sys.sun_elevation + 0.4f) / 1.15f));
        rl_target = (lux - 0.5f) * 1.4f;
    }
    e->room_light_cur += (rl_target - e->room_light_cur) * fminf(1.0f, (float)dt * 1.5f);

    bool want_vinyl = e->ctrl.vinyl_mood && e->sys.media_playing &&
                      (e->sys.media_accent[0] + e->sys.media_accent[1] + e->sys.media_accent[2] > 0.1f);
    if (want_vinyl) {
        for (int c = 0; c < 3; ++c) {
            e->media_tint_cur[c] += (e->sys.media_accent[c] - e->media_tint_cur[c]) * fminf(1.0f, (float)dt * 3.0f);
        }
    }
    e->media_tint_cur[3] += ((want_vinyl ? 1.0f : 0.0f) - e->media_tint_cur[3]) * fminf(1.0f, (float)dt * 2.2f);

    if (e->touch_energy > 0.001f) {
        e->touch_rad += (float)dt * 0.34f;
        e->touch_energy *= expf(-(float)dt * (e->touch_down ? 1.4f : 2.6f));
        if (e->touch_energy < 0.002f) e->touch_energy = 0.0f;
    }
    float touch_vec[4] = {
        e->touch_u, e->touch_v, e->touch_rad,
        e->ctrl.touch_canvas ? e->touch_energy : 0.0f
    };

    fun_pipeline_set_postfx(&e->pipe, e->amber_cur, e->media_tint_cur, touch_vec);
    fun_pipeline_set_extra_fx(&e->pipe, e->room_light_cur, 1.0f,
                              (e->ctrl.lab_open && e->ctrl.lab_split_ab) ? e->ctrl.lab_split_x : 0.0f,
                              0.0f);

    FunAudioSnapshot audio;
    if (e->audio) fun_audio_get_snapshot(e->audio, &audio);
    else memset(&audio, 0, sizeof(audio));

    const FunWorldMeta *wm = (e->cur_idx >= 0 && e->cur_idx < e->cat.count) ? &e->cat.items[e->cur_idx] : NULL;
    FunGlobalsUBO globals;
    fill_engine_globals(e, &globals, e->pipe.width, e->pipe.height,
                        (float)(dt * e->ctrl.speed), &audio, wm, now);
    globals.touch[0] = touch_vec[0];
    globals.touch[1] = touch_vec[1];
    globals.touch[2] = touch_vec[2];
    globals.touch[3] = touch_vec[3];

    fun_pipeline_adapt(&e->pipe, dt, e->ctrl.effective_hz);
    e->pipe.output_fbo = (GLuint)target_fbo;
    e->pipe.headless_mode = false;
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    if (wm && e->gpu.main_prog) {
        fun_pipeline_render_world(&e->pipe, &e->gpu, wm, &globals, &audio,
                                  e->ctrl.bloom_mul, true, false);
        update_clock_luma(e, wm);
        if (e->hud && e->ctrl.clock_mode == FUN_CLOCK_MODE_CLASSIC) {
            fun_hud_render_secondary_clock(e->hud, &e->pipe, wm, &e->sys, &e->ctrl, dt);
        }
    }

    restore_gl_state(&saved);
    return true;
}

const char *lull_engine_get_catalog_json(LullEngine *e) {
    if (!e) return "[]";
    g_string_truncate(e->catalog_json, 0);
    g_string_append_c(e->catalog_json, '[');
    for (int i = 0; i < e->cat.count; ++i) {
        const FunWorldMeta *m = &e->cat.items[i];
        if (i > 0) g_string_append_c(e->catalog_json, ',');
        FunClockSpec sp;
        hud_resolve_signature_spec(m, &sp);
        bool has_compute = (m->agent_count > 0 || m->init_compute[0] != '\0');
        for (int p = 0; p < m->pass_count; ++p) {
            if (m->passes[p].kind != FUN_PASS_FRAG_PINGPONG) has_compute = true;
        }
        g_string_append(e->catalog_json, "{\"id\":");
        json_append_escaped(e->catalog_json, m->id);
        g_string_append(e->catalog_json, ",\"name\":");
        json_append_escaped(e->catalog_json, m->name);
        g_string_append(e->catalog_json, ",\"subtitle\":");
        json_append_escaped(e->catalog_json, m->subtitle);
        g_string_append(e->catalog_json, ",\"category\":");
        json_append_escaped(e->catalog_json, m->category);
        g_string_append(e->catalog_json, ",\"tags\":");
        json_append_escaped(e->catalog_json, m->tags);
        g_string_append(e->catalog_json, ",\"sound_preset\":");
        json_append_escaped(e->catalog_json, fun_audio_preset_name(m->sound_preset));
        g_string_append(e->catalog_json, ",\"sound_label\":");
        json_append_escaped(e->catalog_json, fun_audio_preset_label(m->sound_preset));
        g_string_append(e->catalog_json, ",\"clock_zone\":");
        json_append_escaped(e->catalog_json, clock_zone_name(m->clock_zone == FUN_CLOCK_DIEGETIC ? FUN_CLOCK_DIEGETIC : sp.zone));
        g_string_append(e->catalog_json, ",\"clock_label\":");
        json_append_escaped(e->catalog_json, m->clock_zone == FUN_CLOCK_DIEGETIC ? "Built-in timepiece" : sp.label);
        g_string_append_printf(e->catalog_json,
                               ",\"audio_reactive\":%s,\"solar_reactive\":%s,\"has_compute\":%s,\"supported\":%s,\"has_passes\":%s,\"favorite\":%s,\"params\":[",
                               m->audio_reactive ? "true" : "false",
                               m->solar_reactive ? "true" : "false",
                               has_compute ? "true" : "false",
                               (!has_compute || !e->gl_ready || fun_gl_caps()->has_compute) ? "true" : "false",
                               m->pass_count > 0 ? "true" : "false",
                               m->favorite ? "true" : "false");
        for (int pi = 0; pi < m->param_count; ++pi) {
            const FunParamDesc *p = &m->params[pi];
            if (pi > 0) g_string_append_c(e->catalog_json, ',');
            g_string_append(e->catalog_json, "{\"name\":");
            json_append_escaped(e->catalog_json, p->name);
            g_string_append(e->catalog_json, ",\"label\":");
            json_append_escaped(e->catalog_json, p->label);
            g_string_append_printf(e->catalog_json, ",\"min\":%.6g,\"max\":%.6g,\"default\":%.6g,\"value\":%.6g}",
                                   p->min_val, p->max_val, p->default_val, p->value);
        }
        g_string_append(e->catalog_json, "]}");
    }
    g_string_append_c(e->catalog_json, ']');
    return e->catalog_json->str;
}

bool lull_engine_select_world(LullEngine *e, const char *world_id, bool instant) {
    if (!e || !world_id || !*world_id) return false;
    int idx = fun_world_find(&e->cat, world_id);
    if (idx < 0) return false;
    if (e->gl_ready && idx == e->cur_idx && e->gpu.main_prog) return true;
    e->pending_idx = idx;
    e->pending_instant = instant;
    if (!e->gl_ready) e->cur_idx = idx;
    return true;
}

const char *lull_engine_get_active_world_id(LullEngine *e) {
    if (!e) return "";
    int idx = (e->pending_idx >= 0) ? e->pending_idx : e->cur_idx;
    if (idx < 0 || idx >= e->cat.count) return "";
    return e->cat.items[idx].id;
}

void lull_engine_set_world_param(LullEngine *e, const char *param_name, float value) {
    if (!e || !param_name || !*param_name) return;
    int idx = (e->pending_idx >= 0) ? e->pending_idx : e->cur_idx;
    if (idx < 0 || idx >= e->cat.count) return;
    FunWorldMeta *m = &e->cat.items[idx];
    for (int i = 0; i < m->param_count; ++i) {
        if (strcmp(m->params[i].name, param_name) == 0) {
            if (value < m->params[i].min_val) value = m->params[i].min_val;
            if (value > m->params[i].max_val) value = m->params[i].max_val;
            m->params[i].value = value;
            return;
        }
    }
}

void lull_engine_reset_world_params(LullEngine *e) {
    if (!e) return;
    int idx = (e->pending_idx >= 0) ? e->pending_idx : e->cur_idx;
    if (idx < 0 || idx >= e->cat.count) return;
    FunWorldMeta *m = &e->cat.items[idx];
    for (int i = 0; i < m->param_count; ++i) {
        m->params[i].value = m->params[i].default_val;
    }
}

void lull_engine_fresh_seed(LullEngine *e) {
    if (e) e->pending_fresh_seed = true;
}

void lull_engine_reload_shaders(LullEngine *e) {
    if (e) e->pending_reload_shaders = true;
}

void lull_engine_set_world_favorite(LullEngine *e, const char *world_id, bool favorite) {
    if (!e || !world_id) return;
    int idx = fun_world_find(&e->cat, world_id);
    if (idx >= 0) e->cat.items[idx].favorite = favorite;
}

void lull_engine_set_audio(LullEngine *e,
                           bool enabled,
                           const char *preset_name,
                           bool auto_follow,
                           float volume,
                           const char *layer2_name,
                           float layer2_volume,
                           bool capture_reactive) {
    if (!e) return;
    e->ctrl.sound_enabled = enabled;
    e->ctrl.sound_auto = auto_follow;
    e->ctrl.sound_volume = fmaxf(0.0f, fminf(1.0f, volume));
    e->ctrl.sound_layer2_volume = fmaxf(0.0f, fminf(1.0f, layer2_volume));
    e->ctrl.audio_reactive = capture_reactive;

    int idx = (e->pending_idx >= 0) ? e->pending_idx : e->cur_idx;
    if (auto_follow && idx >= 0 && idx < e->cat.count) {
        e->ctrl.sound_preset = e->cat.items[idx].sound_preset;
    } else if (preset_name && *preset_name && strcmp(preset_name, "auto") != 0) {
        e->ctrl.sound_preset = fun_audio_preset_from_name(preset_name);
    }
    if (!layer2_name || !*layer2_name || strcmp(layer2_name, "none") == 0) {
        e->ctrl.sound_layer2 = FUN_SOUND_NONE;
    } else {
        e->ctrl.sound_layer2 = fun_audio_preset_from_name(layer2_name);
    }

    if (e->audio) {
        fun_audio_set_capture_enabled(e->audio, capture_reactive);
        fun_audio_set_soundscape(e->audio, e->ctrl.sound_preset, e->ctrl.sound_volume, e->ctrl.sound_enabled);
        fun_audio_set_layer2(e->audio, e->ctrl.sound_layer2, e->ctrl.sound_layer2_volume);
    }
}

void lull_engine_set_clock_mode(LullEngine *e, const char *clock_mode) {
    if (!e) return;
    FunClockMode mode = fun_clock_mode_parse(clock_mode);
    if (e->ctrl.clock_mode == mode) return;
    e->ctrl.clock_mode = mode;
    e->ctrl.show_clock = mode != FUN_CLOCK_MODE_OFF;
    e->last_luma_frame = 0;
    if (e->hud) fun_hud_mark_dirty(e->hud);
}

void lull_engine_set_look(LullEngine *e,
                          bool show_clock,
                          const char *clock_style,
                          const char *clock_pos,
                          bool clock_24h,
                          bool clock_subtle,
                          const char *amber_mode,
                          bool vinyl_mood,
                          bool room_light_auto,
                          bool zen_mode) {
    if (!e) return;
    FunClockStyle style = parse_clock_style(clock_style);
    FunClockPos pos = parse_clock_pos(clock_pos);
    if (e->ctrl.show_clock != show_clock || e->ctrl.clock_style != style ||
        e->ctrl.clock_pos != pos || e->ctrl.zen_mode != zen_mode)
        e->last_luma_frame = 0;
    if (!show_clock) e->ctrl.clock_mode = FUN_CLOCK_MODE_OFF;
    else if (e->ctrl.clock_mode == FUN_CLOCK_MODE_OFF) e->ctrl.clock_mode = FUN_CLOCK_MODE_BUILTIN;
    e->ctrl.show_clock = show_clock;
    e->ctrl.clock_style = style;
    e->ctrl.clock_pos = pos;
    e->ctrl.clock_24h = clock_24h;
    e->ctrl.clock_subtle = clock_subtle;
    e->ctrl.amber_mode = parse_amber_mode(amber_mode);
    e->ctrl.vinyl_mood = vinyl_mood;
    e->ctrl.room_light_auto = room_light_auto;
    e->ctrl.zen_mode = zen_mode;
    if (e->hud) {
        fun_hud_mark_dirty(e->hud);
    }
}

void lull_engine_set_scene_tuning(LullEngine *e,
                                  float speed,
                                  float bloom_mul,
                                  float audio_gain,
                                  bool sun_override,
                                  float sun_val,
                                  bool touch_canvas,
                                  bool terrarium_memory,
                                  bool weather_enabled) {
    if (!e) return;
    e->ctrl.speed = fmaxf(0.2f, fminf(2.0f, speed));
    e->ctrl.bloom_mul = fmaxf(0.0f, fminf(2.0f, bloom_mul));
    e->ctrl.audio_gain = fmaxf(0.0f, fminf(2.5f, audio_gain));
    e->ctrl.sun_override = sun_override;
    e->ctrl.sun_override_val = fmaxf(-1.0f, fminf(1.0f, sun_val));
    e->ctrl.touch_canvas = touch_canvas;
    e->ctrl.terrarium_memory = terrarium_memory;
    e->ctrl.weather_enabled = weather_enabled;
    e->ctrl.show_weather = weather_enabled;
}

void lull_engine_set_lab(LullEngine *e, bool profile_passes, bool split_ab, float split_x) {
    if (!e) return;
    e->ctrl.lab_open = profile_passes;
    e->ctrl.lab_split_ab = split_ab;
    e->ctrl.lab_split_x = fmaxf(0.1f, fminf(0.9f, split_x));
    e->pipe.profile_passes = profile_passes;
}

void lull_engine_set_pointer(LullEngine *e, float u, float v) {
    if (!e) return;
    e->mouse_u = fmaxf(0.0f, fminf(1.0f, u));
    e->mouse_v = fmaxf(0.0f, fminf(1.0f, v));
    e->last_pointer_move = mono_sec();
}

void lull_engine_touch(LullEngine *e, float u, float v, float strength, bool down) {
    if (!e) return;
    e->touch_u = fmaxf(0.0f, fminf(1.0f, u));
    e->touch_v = fmaxf(0.0f, fminf(1.0f, v));
    if (strength > 0.0f) {
        e->touch_energy = fmaxf(e->touch_energy, fminf(1.2f, strength));
        if (!e->touch_down && down) e->touch_rad = 0.02f;
        else if (down && e->touch_rad > 0.22f) e->touch_rad = 0.02f;
    }
    e->touch_down = down;
    e->last_pointer_move = mono_sec();
}

void lull_engine_set_location(LullEngine *e, double lat, double lon) {
    if (!e) return;
    e->lat = lat;
    e->lon = lon;
    fun_sys_update(&e->sys, e->world_elapsed, e->lat, e->lon);
}

void lull_engine_set_external_duck(LullEngine *e, bool playing) {
    if (e && e->audio) fun_audio_set_external_duck(e->audio, playing);
}

void lull_engine_trigger_click(LullEngine *e, float hz) {
    if (e && e->audio) fun_audio_trigger_click(e->audio, hz);
}

void lull_engine_trigger_chime(LullEngine *e) {
    if (e && e->audio) fun_audio_trigger_chime(e->audio);
}

const char *lull_engine_get_status_json(LullEngine *e) {
    if (!e) return "{}";
    FunAudioSnapshot snap;
    if (e->audio) fun_audio_get_snapshot(e->audio, &snap);
    else memset(&snap, 0, sizeof(snap));

    const char *wid = lull_engine_get_active_world_id(e);
    g_string_truncate(e->status_json, 0);
    g_string_append(e->status_json, "{\"gl_ready\":");
    g_string_append(e->status_json, e->gl_ready ? "true" : "false");
    const FunGLCaps *caps = fun_gl_caps();
    g_string_append_printf(e->status_json,
        ",\"gl_major\":%d,\"gl_minor\":%d,\"gpu_tier\":\"%s\",\"has_compute\":%s,\"dynamic_scale\":%.2f",
        caps->major, caps->minor, fun_gpu_tier_name(caps->gpu_tier),
        caps->has_compute ? "true" : "false", e->gl_ready ? e->pipe.dynamic_scale : 1.f);
    g_string_append(e->status_json, ",\"gl_version\":");
    json_append_escaped(e->status_json, e->gl_version);
    g_string_append(e->status_json, ",\"gl_renderer\":");
    json_append_escaped(e->status_json, e->gl_renderer);
    g_string_append(e->status_json, ",\"world_id\":");
    json_append_escaped(e->status_json, wid);
    if (e->cur_idx >= 0 && e->cur_idx < e->cat.count) {
        const FunWorldMeta *world = &e->cat.items[e->cur_idx];
        FunClockSpec spec;
        hud_resolve_signature_spec(world, &spec);
        g_string_append(e->status_json, ",\"clock_label\":");
        json_append_escaped(e->status_json, world->clock_zone == FUN_CLOCK_DIEGETIC ? "Built-in timepiece" : spec.label);
    }
    g_string_append_printf(e->status_json,
                           ",\"width\":%d,\"height\":%d,\"gpu_ms\":%.3f,\"sim_ms\":%.3f,\"main_ms\":%.3f,\"bloom_ms\":%.3f,\"comp_ms\":%.3f",
                           e->pipe.width, e->pipe.height,
                           e->pipe.last_gpu_ms,
                           e->pipe.pass_prof.sim_ms,
                           e->pipe.pass_prof.main_ms,
                           e->pipe.pass_prof.bloom_ms,
                           e->pipe.pass_prof.comp_ms);
    g_string_append_printf(e->status_json,
                           ",\"audio_ducked\":%s,\"audio_capture_connected\":%s,\"gpu_temp_c\":%.1f,\"gpu_power_w\":%.1f,\"fan_rpm\":%d,\"on_battery\":%s",
                           (e->audio && fun_audio_is_ducked(e->audio)) ? "true" : "false",
                           snap.capture_connected ? "true" : "false",
                           e->sys.gpu_temp_c,
                           e->sys.gpu_power_w,
                           e->sys.fan_rpm,
                           e->sys.on_battery ? "true" : "false");
    g_string_append_printf(e->status_json,
                           ",\"media_luma_bl\":%.3f,\"media_luma_br\":%.3f,\"media_active\":%s,\"media_playing\":%s,\"media_progress\":%.3f,\"media_title\":",
                           e->media_luma_bl, e->media_luma_br, e->sys.media_active ? "true" : "false",
                           e->sys.media_playing ? "true" : "false",
                           e->sys.media_progress);
    json_append_escaped(e->status_json, e->sys.media_title);
    g_string_append(e->status_json, ",\"media_artist\":");
    json_append_escaped(e->status_json, e->sys.media_artist);
    g_string_append(e->status_json, ",\"last_error\":");
    json_append_escaped(e->status_json, e->last_error);
    g_string_append_c(e->status_json, '}');
    return e->status_json->str;
}
