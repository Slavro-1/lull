#ifndef FUN_PIPELINE_H
#define FUN_PIPELINE_H

#include <stdbool.h>
#include <stdint.h>
#include "gl_loader.h"
#include "world.h"
#include "audio.h"
#include "system_info.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FUN_BLOOM_LEVELS 6
#define FUN_GLASS_LEVELS 3
#define FUN_TIMER_SLOTS  4

typedef struct FunGlobalsUBO {
    float res_time[4];   /* w, h, elapsed_sec, dt */
    float mouse[4];      /* mouse_u, mouse_v, parallax_x, parallax_y */
    float audio[4];      /* bass, mid, treble, beat */
    float audio_meta[4]; /* energy, active, gain, speed */
    float clock[4];      /* hour, min, sec, day_frac */
    float astro[4];      /* sun_elev, moon_phase, sidereal_rad, weather_kind */
    float weather[4];    /* precip, wind_norm, temp_c, weather_valid */
    float param0[4];     /* world params 0..3 */
    float param1[4];     /* world params 4..7 */
    float flags[4];      /* frame_index, has_album_art, bloom_scale, pass_index */
    float life[4];       /* stillness, lunar_tide, season_frac, night_depth */
    float touch[4];      /* touch_u, touch_v, touch_radius, touch_energy */
    float cosmos[4];     /* kp_norm, solar_bz, iss_prox, meteor_peak */
    float date[4];
    float clock_meta[4];
} FunGlobalsUBO;

typedef struct FunPassProfile {
    double sim_ms;
    double main_ms;
    double bloom_ms;
    double comp_ms;
    double total_ms;
} FunPassProfile;

typedef struct FunPingPong {
    GLuint tex[2];
    GLuint fbo[2];
    int    w;
    int    h;
    int    read_idx;
} FunPingPong;

typedef struct FunPipeline {
    int width;
    int height;
    int scene_w;
    int scene_h;

    GLuint empty_vao;
    GLuint ubo;
    GLuint fullscreen_vert;

    /* Internal post-processing & UI shaders */
    GLuint prog_kawase_down;
    GLuint prog_kawase_up;
    GLuint prog_composite;
    GLuint prog_glass_panel;
    GLuint prog_quad_tex;

    /* Cached uniform locations (eliminates ~25 glGetUniformLocation lookups/frame) */
    GLint loc_kd_hp, loc_kd_off, loc_kd_thr;
    GLint loc_ku_hp, loc_ku_off;
    GLint loc_comp_res, loc_comp_time, loc_comp_exp, loc_comp_bloom, loc_comp_xfade, loc_comp_vig, loc_comp_grain;
    GLint loc_comp_amber, loc_comp_mediatint, loc_comp_touch;
    GLint loc_comp_roomlight, loc_comp_lumagain, loc_comp_splitx, loc_comp_exitfade;
    float fx_amber;
    float fx_media_tint[4];
    float fx_touch[4];
    float fx_room_light;
    float fx_luma_gain;
    float fx_split_x;
    float fx_exit_fade;
    bool  profile_passes;
    FunPassProfile pass_prof;
    GLint loc_gp_res, loc_gp_rect, loc_gp_rad, loc_gp_tint, loc_gp_border, loc_gp_op, loc_gp_shad, loc_gp_refr;
    GLint loc_qt_res, loc_qt_rect, loc_qt_op, loc_qt_rad;

    /* Shared utility textures */
    GLuint tex_blue_noise;   /* 64x64 R8 tileable blue noise */
    GLuint tex_audio_fft;    /* 64x1 R32F live spectrum */
    GLuint tex_black_1x1;    /* fallback unbound sampler */
    GLuint tex_album_art;    /* live MPRIS cover art */
    uint64_t album_art_mtime;
    bool   has_album_art;

    /* Simulation ping-pong FBOs (slots 0..3) */
    FunPingPong sim[FUN_MAX_PASSES];

    /* Main HDR scene FBO + Previous scene/blur FBOs (crossfade) + Tonemapped LDR FBO */
    GLuint hdr_tex;
    GLuint hdr_fbo;
    float  dynamic_scale;    /* 0.50 .. 1.0 adaptive whisper render scale for world passes */
    bool   glass_ready;      /* true if glass_tex pyramid was generated this frame */

    GLuint prev_tex;
    GLuint prev_fbo;
    GLuint prev_blur_tex;
    GLuint prev_blur_fbo;
    GLuint ldr_tex;
    GLuint ldr_fbo;
    GLuint output_fbo;       /* 0 for window backbuffer, or offscreen/toolkit RGBA8 FBO */
    bool   headless_mode;    /* true ONLY in offscreen headless capture/export (decoupled from output_fbo != 0) */

    /* 6-level Dual-Kawase HDR Bloom pyramid */
    GLuint bloom_tex[FUN_BLOOM_LEVELS];
    GLuint bloom_fbo[FUN_BLOOM_LEVELS];
    int    bloom_w[FUN_BLOOM_LEVELS];
    int    bloom_h[FUN_BLOOM_LEVELS];

    /* 3-level Non-Thresholded Scene Blur pyramid for True Frosted-Glass UI */
    GLuint glass_tex[FUN_GLASS_LEVELS];
    GLuint glass_fbo[FUN_GLASS_LEVELS];
    int    glass_w[FUN_GLASS_LEVELS];
    int    glass_h[FUN_GLASS_LEVELS];

    /* GPU frame timer query ring (keeps queries pending until completed) */
    GLuint timer_queries[FUN_TIMER_SLOTS];
    bool   timer_pending[FUN_TIMER_SLOTS];
    int    timer_idx;
    int    timer_last_started;
    bool   timer_primed;
    double last_gpu_ms, gpu_ema, slow_seconds, fast_seconds;
    FunGlobalsUBO last_globals;

    /* Crossfade state */
    float  crossfade; /* 1.0 -> 0.0 over 1.4s */
    uint32_t frame_index;
} FunPipeline;

bool fun_pipeline_init(FunPipeline *p, int width, int height, const char *shaders_dir);
void fun_pipeline_resize(FunPipeline *p, int width, int height);
void fun_pipeline_destroy(FunPipeline *p);

/* Clear ping-pong simulation buffers and TAA history when loading or resetting a world. */
void fun_pipeline_clear_sim(FunPipeline *p);

/* Dynamically adjust internal world render scale [0.65..1.0] (HUD & glass stay 100% native res). */
void fun_pipeline_adapt(FunPipeline *p, double dt, int hz);
void fun_pipeline_set_dynamic_scale(FunPipeline *p, float scale);

/* Set subtle composite post-effects: Amber Watch [0..1], Vinyl Mood tint RGBA, Touch ripple (u,v,radius,energy). */
void fun_pipeline_set_postfx(FunPipeline *p, float amber, const float media_tint[4], const float touch[4]);
/* Set extended perceptual & lab post-effects: room light [-1..+1], display luma gain, A/B split X [0..1], exit fade [0..1]. */
void fun_pipeline_set_extra_fx(FunPipeline *p, float room_light, float luma_gain, float split_x, float exit_fade);

/* Seamless Desktop Curtain: upload an RGBA8 top-down screenshot into prev_fbo + prev_blur_fbo and trigger crossfade. */
void fun_pipeline_seed_curtain_rgba(FunPipeline *p, const uint8_t *rgba, int w, int h);

/* Sample 4x2 perceptual RGB edge/zone grid (8 RGB floats = 24 floats) from glass_fbo for Ambilight sync. */
bool fun_pipeline_sample_grid_4x2(FunPipeline *p, float out_rgb[24]);

/* Persistent Living Terrarium World Memory: compressed RGBA16F ping-pong state save/load/clear. */
bool fun_pipeline_save_sim_state(FunPipeline *p, FunWorldGPU *gpu, const char *world_id);
bool fun_pipeline_load_sim_state(FunPipeline *p, FunWorldGPU *gpu, const char *world_id);
void fun_pipeline_clear_saved_sim_state(const char *world_id);

/* Sample perceptual luminance [0..1] around normalized screen coords (x: 0..1 left->right, y: 0..1 top->bottom). */
float fun_pipeline_sample_luma(FunPipeline *p, float norm_x, float norm_y);

/* Snapshot current HDR frame into prev_fbo and trigger smooth crossfade. */
void fun_pipeline_begin_crossfade(FunPipeline *p);

/* Update album art GPU texture if ~/.cache/lull/album_art.png changed. */
void fun_pipeline_sync_album_art(FunPipeline *p, const FunLiveState *sys);

/* Execute world compute/sim passes + main HDR pass + Bloom + Composite + optional Glass Blur.
   Leaves final tonemapped frame in output framebuffer (and in ldr_tex/glass_tex for UI overlay). */
void fun_pipeline_render_world(FunPipeline *p, FunWorldGPU *gpu, const FunWorldMeta *meta,
                               const FunGlobalsUBO *globals, const FunAudioSnapshot *audio,
                               float user_bloom_mul, bool draw_to_screen, bool need_glass_blur);

/* Read back final RGBA8 pixels from output framebuffer (bottom-to-top) for headless QA/export. */
bool fun_pipeline_readback_rgba(FunPipeline *p, uint8_t *out_rgba);
bool fun_pipeline_readback_rgba_checked(FunPipeline *p, uint8_t *out_rgba, size_t cap_bytes);
double fun_pipeline_finish_gpu_ms(FunPipeline *p);

/* UI drawing primitives using the live blurred backdrop. */
void fun_pipeline_draw_glass_panel(FunPipeline *p, float x, float y, float w, float h,
                                   float radius, const float tint[4], const float border[4],
                                   float opacity, float shadow, float refract);
void fun_pipeline_draw_quad_tex(FunPipeline *p, GLuint tex, float x, float y, float w, float h,
                                float opacity, float radius);

#ifdef __cplusplus
}
#endif

#endif /* FUN_PIPELINE_H */
