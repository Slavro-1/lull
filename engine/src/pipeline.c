#include "pipeline.h"
#include "png_io.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

static float scale_floor(void) {
    return fun_gl_caps()->gpu_tier == FUN_GPU_SOFTWARE ? .50f : .60f;
}

void fun_pipeline_adapt(FunPipeline *p, double dt, int hz) {
    if (fun_gl_caps()->gpu_tier != FUN_GPU_INTEGRATED || p->last_gpu_ms <= 0) return;
    static const float levels[] = {1.f, .85f, .75f, .65f};
    int i = 0;
    while (i < 3 && p->dynamic_scale < levels[i] - .01f) ++i;
    p->gpu_ema += (p->last_gpu_ms - p->gpu_ema) * (1 - exp(-dt / .35));
    double limit = hz > 0 ? fmin(12., 800. / hz) : 12.;
    p->slow_seconds = p->gpu_ema > limit ? p->slow_seconds + dt : 0;
    p->fast_seconds = p->gpu_ema < fmin(5., limit) ? p->fast_seconds + dt : 0;
    if (p->slow_seconds > 1.5 && i < 3) ++i;
    else if (p->fast_seconds > 5 && i > 0) --i;
    else return;
    p->slow_seconds = p->fast_seconds = 0;
    fun_pipeline_set_dynamic_scale(p, levels[i]);
}


static GLuint make_rgba16f_tex(int w, int h) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    fun_gl_tex_storage_2d(GL_TEXTURE_2D, GL_RGBA16F, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

static GLuint make_rgba8_tex(int w, int h) {
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    fun_gl_tex_storage_2d(GL_TEXTURE_2D, GL_RGBA8, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

static GLuint make_fbo_for_tex(GLuint tex) {
    GLuint fbo = 0;
    fgl_GenFramebuffers(1, &fbo);
    fgl_BindFramebuffer(GL_FRAMEBUFFER, fbo);
    fgl_FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    fgl_BindFramebuffer(GL_FRAMEBUFFER, 0);
    return fbo;
}

static void generate_blue_noise_64(GLuint *out_tex) {
    /* High-frequency interleaved gradient / R2 quasi-random tileable blue-like noise */
    const int N = 64;
    float raw[64 * 64];
    float filt[64 * 64];
    uint8_t bytes[64 * 64];

    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            /* Interleaved gradient noise (Jorge Jimenez) tiled cleanly via periodic sin/cos mix */
            float v = fmodf(52.9829189f * fmodf(0.06711056f * (float)x + 0.00583715f * (float)y, 1.0f), 1.0f);
            raw[y * N + x] = v;
        }
    }
    /* High-pass filter + histogram equalization for smooth blue-noise spectrum */
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            float avg = 0.0f;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    int nx = (x + dx + N) & 63;
                    int ny = (y + dy + N) & 63;
                    avg += raw[ny * N + nx];
                }
            }
            avg /= 9.0f;
            filt[y * N + x] = raw[y * N + x] - avg;
        }
    }
    /* Rank-order to uniform [0, 255] */
    int order[64 * 64];
    for (int i = 0; i < N * N; ++i) order[i] = i;
    /* Simple insertion/comb sort on 4096 floats (runs once at startup in <1ms) */
    int gap = N * N;
    bool swapped = true;
    while (gap > 1 || swapped) {
        gap = (gap * 10) / 13;
        if (gap < 1) gap = 1;
        swapped = false;
        for (int i = 0; i + gap < N * N; ++i) {
            if (filt[order[i]] > filt[order[i + gap]]) {
                int tmp = order[i];
                order[i] = order[i + gap];
                order[i + gap] = tmp;
                swapped = true;
            }
        }
    }
    for (int rank = 0; rank < N * N; ++rank) {
        bytes[order[rank]] = (uint8_t)((rank * 255) / (N * N - 1));
    }

    glGenTextures(1, out_tex);
    glBindTexture(GL_TEXTURE_2D, *out_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, N, N, 0, GL_RED, GL_UNSIGNED_BYTE, bytes);
    glBindTexture(GL_TEXTURE_2D, 0);
}

static GLuint load_internal_prog(const char *shaders_dir, const char *frag_name, GLuint vert) {
    char path[640];
    snprintf(path, sizeof(path), "%s/%s", shaders_dir, frag_name);
    char *src = fun_read_text_file(path, NULL);
    if (!src) {
        fprintf(stderr, "lull-stage: failed to read %s\n", path);
        return 0;
    }
    char err[1024] = {0};
    GLuint frag = fun_compile_shader_source(GL_FRAGMENT_SHADER, src, err, sizeof(err));
    free(src);
    if (!frag) {
        fprintf(stderr, "lull-stage: compile error in %s:\n%s\n", frag_name, err);
        return 0;
    }
    GLuint prog = fun_link_vf_program(vert, frag, err, sizeof(err));
    fgl_DeleteShader(frag);
    if (!prog) {
        fprintf(stderr, "lull-stage: link error in %s:\n%s\n", frag_name, err);
        return 0;
    }
    return prog;
}

static void destroy_targets(FunPipeline *p) {
    for (int i = 0; i < FUN_MAX_PASSES; ++i) {
        for (int j = 0; j < 2; ++j) {
            if (p->sim[i].fbo[j]) fgl_DeleteFramebuffers(1, &p->sim[i].fbo[j]);
            if (p->sim[i].tex[j]) glDeleteTextures(1, &p->sim[i].tex[j]);
            p->sim[i].fbo[j] = 0;
            p->sim[i].tex[j] = 0;
        }
        p->sim[i].w = p->sim[i].h = 0;
    }
    GLuint fbos[4] = { p->hdr_fbo, p->prev_fbo, p->prev_blur_fbo, p->ldr_fbo };
    GLuint texs[4] = { p->hdr_tex, p->prev_tex, p->prev_blur_tex, p->ldr_tex };
    for (int i = 0; i < 4; ++i) {
        if (fbos[i]) fgl_DeleteFramebuffers(1, &fbos[i]);
        if (texs[i]) glDeleteTextures(1, &texs[i]);
    }
    p->hdr_fbo = p->prev_fbo = p->prev_blur_fbo = p->ldr_fbo = 0;
    p->hdr_tex = p->prev_tex = p->prev_blur_tex = p->ldr_tex = 0;
    p->glass_ready = false;

    for (int i = 0; i < FUN_BLOOM_LEVELS; ++i) {
        if (p->bloom_fbo[i]) fgl_DeleteFramebuffers(1, &p->bloom_fbo[i]);
        if (p->bloom_tex[i]) glDeleteTextures(1, &p->bloom_tex[i]);
        p->bloom_fbo[i] = p->bloom_tex[i] = 0;
    }
    for (int i = 0; i < FUN_GLASS_LEVELS; ++i) {
        if (p->glass_fbo[i]) fgl_DeleteFramebuffers(1, &p->glass_fbo[i]);
        if (p->glass_tex[i]) glDeleteTextures(1, &p->glass_tex[i]);
        p->glass_fbo[i] = p->glass_tex[i] = 0;
    }
}

static void ensure_sim_slot(FunPipeline *p, int slot, int w, int h) {
    if (slot < 0 || slot >= FUN_MAX_PASSES) return;
    if (w < 16) w = 16;
    if (h < 16) h = 16;
    FunPingPong *pp = &p->sim[slot];
    if (pp->w == w && pp->h == h && pp->tex[0] && pp->tex[1]) return;

    for (int j = 0; j < 2; ++j) {
        if (pp->fbo[j]) fgl_DeleteFramebuffers(1, &pp->fbo[j]);
        if (pp->tex[j]) glDeleteTextures(1, &pp->tex[j]);
        pp->tex[j] = make_rgba16f_tex(w, h);
        pp->fbo[j] = make_fbo_for_tex(pp->tex[j]);
        fgl_BindFramebuffer(GL_FRAMEBUFFER, pp->fbo[j]);
        glViewport(0, 0, w, h);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    fgl_BindFramebuffer(GL_FRAMEBUFFER, 0);
    pp->w = w;
    pp->h = h;
    pp->read_idx = 0;
}

static void rebuild_scene_targets(FunPipeline *p) {
    float sc = p->dynamic_scale;
    if (sc < scale_floor()) sc = scale_floor();
    if (sc > 1.00f) sc = 1.00f;
    int sw = (int)roundf((float)p->width * sc);
    int sh = (int)roundf((float)p->height * sc);
    if (sw < 64) sw = 64;
    if (sh < 64) sh = 64;
    if (p->hdr_tex && p->scene_w == sw && p->scene_h == sh) return;

    if (p->hdr_fbo) fgl_DeleteFramebuffers(1, &p->hdr_fbo);
    if (p->hdr_tex) glDeleteTextures(1, &p->hdr_tex);
    p->scene_w = sw;
    p->scene_h = sh;
    p->hdr_tex = make_rgba16f_tex(sw, sh);
    p->hdr_fbo = make_fbo_for_tex(p->hdr_tex);
    fgl_BindFramebuffer(GL_FRAMEBUFFER, p->hdr_fbo);
    glViewport(0, 0, sw, sh);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    fgl_BindFramebuffer(GL_FRAMEBUFFER, 0);
}

static void create_targets(FunPipeline *p, int width, int height) {
    if (width < 64) width = 64;
    if (height < 64) height = 64;
    p->width = width;
    p->height = height;
    if (p->dynamic_scale < scale_floor() || p->dynamic_scale > 1.00f) p->dynamic_scale = 1.0f;

    rebuild_scene_targets(p);

    p->prev_tex = make_rgba16f_tex(width, height);
    p->prev_fbo = make_fbo_for_tex(p->prev_tex);
    p->prev_blur_tex = make_rgba16f_tex(width > 8 ? width / 8 : 8, height > 8 ? height / 8 : 8);
    p->prev_blur_fbo = make_fbo_for_tex(p->prev_blur_tex);
    p->ldr_tex  = make_rgba8_tex(width, height);
    p->ldr_fbo  = make_fbo_for_tex(p->ldr_tex);

    int bw = width, bh = height;
    for (int i = 0; i < FUN_BLOOM_LEVELS; ++i) {
        bw = (bw > 2) ? (bw / 2) : 2;
        bh = (bh > 2) ? (bh / 2) : 2;
        p->bloom_w[i] = bw;
        p->bloom_h[i] = bh;
        p->bloom_tex[i] = make_rgba16f_tex(bw, bh);
        p->bloom_fbo[i] = make_fbo_for_tex(p->bloom_tex[i]);
    }

    int gw = width, gh = height;
    for (int i = 0; i < FUN_GLASS_LEVELS; ++i) {
        gw = (gw > 4) ? (gw / 2) : 4;
        gh = (gh > 4) ? (gh / 2) : 4;
        p->glass_w[i] = gw;
        p->glass_h[i] = gh;
        p->glass_tex[i] = make_rgba8_tex(gw, gh);
        p->glass_fbo[i] = make_fbo_for_tex(p->glass_tex[i]);
    }

    GLuint clears[2] = { p->prev_fbo, p->ldr_fbo };
    for (int i = 0; i < 2; ++i) {
        fgl_BindFramebuffer(GL_FRAMEBUFFER, clears[i]);
        glViewport(0, 0, width, height);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    fgl_BindFramebuffer(GL_FRAMEBUFFER, p->prev_blur_fbo);
    glViewport(0, 0, width > 8 ? width / 8 : 8, height > 8 ? height / 8 : 8);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    fgl_BindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool fun_pipeline_init(FunPipeline *p, int width, int height, const char *shaders_dir) {
    memset(p, 0, sizeof(*p));
    fgl_GenVertexArrays(1, &p->empty_vao);
    fgl_GenBuffers(1, &p->ubo);
    fgl_BindBuffer(GL_UNIFORM_BUFFER, p->ubo);
    fgl_BufferData(GL_UNIFORM_BUFFER, sizeof(FunGlobalsUBO), NULL, GL_DYNAMIC_DRAW);
    fgl_BindBuffer(GL_UNIFORM_BUFFER, 0);

    char vpath[640];
    snprintf(vpath, sizeof(vpath), "%s/fullscreen.vert", shaders_dir);
    char *vsrc = fun_read_text_file(vpath, NULL);
    if (!vsrc) {
        fprintf(stderr, "lull-stage: failed to read %s\n", vpath);
        return false;
    }
    char err[1024] = {0};
    p->fullscreen_vert = fun_compile_shader_source(GL_VERTEX_SHADER, vsrc, err, sizeof(err));
    free(vsrc);
    if (!p->fullscreen_vert) {
        fprintf(stderr, "lull-stage: fullscreen.vert error:\n%s\n", err);
        return false;
    }

    p->prog_kawase_down = load_internal_prog(shaders_dir, "kawase_down.frag", p->fullscreen_vert);
    p->prog_kawase_up   = load_internal_prog(shaders_dir, "kawase_up.frag",   p->fullscreen_vert);
    p->prog_composite   = load_internal_prog(shaders_dir, "composite.frag",   p->fullscreen_vert);
    p->prog_glass_panel = load_internal_prog(shaders_dir, "glass_panel.frag", p->fullscreen_vert);
    p->prog_quad_tex    = load_internal_prog(shaders_dir, "quad_tex.frag",    p->fullscreen_vert);
    if (!p->prog_kawase_down || !p->prog_kawase_up || !p->prog_composite ||
        !p->prog_glass_panel || !p->prog_quad_tex) {
        return false;
    }
    /* Cache all internal shader uniform locations once (zero per-frame string lookups) */
    p->loc_kd_hp      = fgl_GetUniformLocation(p->prog_kawase_down, "u_HalfPixel");
    p->loc_kd_off     = fgl_GetUniformLocation(p->prog_kawase_down, "u_Offset");
    p->loc_kd_thr     = fgl_GetUniformLocation(p->prog_kawase_down, "u_Threshold");
    p->loc_ku_hp      = fgl_GetUniformLocation(p->prog_kawase_up,   "u_HalfPixel");
    p->loc_ku_off     = fgl_GetUniformLocation(p->prog_kawase_up,   "u_Offset");
    p->loc_comp_res   = fgl_GetUniformLocation(p->prog_composite,   "u_Resolution");
    p->loc_comp_time  = fgl_GetUniformLocation(p->prog_composite,   "u_Time");
    p->loc_comp_exp   = fgl_GetUniformLocation(p->prog_composite,   "u_Exposure");
    p->loc_comp_bloom = fgl_GetUniformLocation(p->prog_composite,   "u_BloomIntensity");
    p->loc_comp_xfade = fgl_GetUniformLocation(p->prog_composite,   "u_Crossfade");
    p->loc_comp_vig       = fgl_GetUniformLocation(p->prog_composite,   "u_Vignette");
    p->loc_comp_grain     = fgl_GetUniformLocation(p->prog_composite,   "u_Grain");
    p->loc_comp_amber     = fgl_GetUniformLocation(p->prog_composite,   "u_Amber");
    p->loc_comp_mediatint = fgl_GetUniformLocation(p->prog_composite,   "u_MediaTint");
    p->loc_comp_touch     = fgl_GetUniformLocation(p->prog_composite,   "u_Touch");
    p->loc_comp_roomlight = fgl_GetUniformLocation(p->prog_composite,   "u_RoomLight");
    p->loc_comp_lumagain  = fgl_GetUniformLocation(p->prog_composite,   "u_LumaGain");
    p->loc_comp_splitx    = fgl_GetUniformLocation(p->prog_composite,   "u_SplitX");
    p->loc_comp_exitfade  = fgl_GetUniformLocation(p->prog_composite,   "u_ExitFade");
    p->fx_luma_gain = 1.0f;
    p->loc_gp_res     = fgl_GetUniformLocation(p->prog_glass_panel, "u_ScreenRes");
    p->loc_gp_rect    = fgl_GetUniformLocation(p->prog_glass_panel, "u_Rect");
    p->loc_gp_rad     = fgl_GetUniformLocation(p->prog_glass_panel, "u_Radius");
    p->loc_gp_tint    = fgl_GetUniformLocation(p->prog_glass_panel, "u_Tint");
    p->loc_gp_border  = fgl_GetUniformLocation(p->prog_glass_panel, "u_BorderColor");
    p->loc_gp_op      = fgl_GetUniformLocation(p->prog_glass_panel, "u_Opacity");
    p->loc_gp_shad    = fgl_GetUniformLocation(p->prog_glass_panel, "u_Shadow");
    p->loc_gp_refr    = fgl_GetUniformLocation(p->prog_glass_panel, "u_Refract");
    p->loc_qt_res     = fgl_GetUniformLocation(p->prog_quad_tex,    "u_ScreenRes");
    p->loc_qt_rect    = fgl_GetUniformLocation(p->prog_quad_tex,    "u_Rect");
    p->loc_qt_op      = fgl_GetUniformLocation(p->prog_quad_tex,    "u_Opacity");
    p->loc_qt_rad     = fgl_GetUniformLocation(p->prog_quad_tex,    "u_Radius");
    const FunGLCaps *caps = fun_gl_caps();
    p->dynamic_scale = 1.f;
    if (caps->gpu_tier == FUN_GPU_SOFTWARE) p->dynamic_scale = .5f;
    /* Without GPU timings the adaptive scaler cannot lower the scene resolution. */
    else if (caps->gpu_tier == FUN_GPU_INTEGRATED && !caps->has_timer_query) p->dynamic_scale = .65f;

    generate_blue_noise_64(&p->tex_blue_noise);

    /* 64x1 R32F Audio FFT texture */
    float zeros[FUN_AUDIO_BANDS] = {0};
    glGenTextures(1, &p->tex_audio_fft);
    glBindTexture(GL_TEXTURE_2D, p->tex_audio_fft);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, FUN_AUDIO_BANDS, 1, 0, GL_RED, GL_FLOAT, zeros);

    /* 1x1 black fallback texture */
    uint8_t blk[4] = {0, 0, 0, 255};
    glGenTextures(1, &p->tex_black_1x1);
    glBindTexture(GL_TEXTURE_2D, p->tex_black_1x1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, blk);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (fun_gl_caps()->has_timer_query) fgl_GenQueries(FUN_TIMER_SLOTS, p->timer_queries);
    p->timer_last_started = -1;
    create_targets(p, width, height);
    return true;
}

void fun_pipeline_resize(FunPipeline *p, int width, int height) {
    if (width == p->width && height == p->height) return;
    destroy_targets(p);
    create_targets(p, width, height);
}

void fun_pipeline_destroy(FunPipeline *p) {
    if (!p) return;
    destroy_targets(p);
    if (p->prog_kawase_down) fgl_DeleteProgram(p->prog_kawase_down);
    if (p->prog_kawase_up)   fgl_DeleteProgram(p->prog_kawase_up);
    if (p->prog_composite)   fgl_DeleteProgram(p->prog_composite);
    if (p->prog_glass_panel) fgl_DeleteProgram(p->prog_glass_panel);
    if (p->prog_quad_tex)    fgl_DeleteProgram(p->prog_quad_tex);
    if (p->fullscreen_vert)  fgl_DeleteShader(p->fullscreen_vert);
    if (p->ubo)              fgl_DeleteBuffers(1, &p->ubo);
    if (p->empty_vao)        fgl_DeleteVertexArrays(1, &p->empty_vao);
    if (p->tex_blue_noise)   glDeleteTextures(1, &p->tex_blue_noise);
    if (p->tex_audio_fft)    glDeleteTextures(1, &p->tex_audio_fft);
    if (p->tex_black_1x1)    glDeleteTextures(1, &p->tex_black_1x1);
    if (p->tex_album_art)    glDeleteTextures(1, &p->tex_album_art);
    if (fun_gl_caps()->has_timer_query) fgl_DeleteQueries(FUN_TIMER_SLOTS, p->timer_queries);
    memset(p, 0, sizeof(*p));
}

void fun_pipeline_clear_sim(FunPipeline *p) {
    for (int i = 0; i < FUN_MAX_PASSES; ++i) {
        for (int j = 0; j < 2; ++j) {
            if (!p->sim[i].fbo[j]) continue;
            fgl_BindFramebuffer(GL_FRAMEBUFFER, p->sim[i].fbo[j]);
            glViewport(0, 0, p->sim[i].w, p->sim[i].h);
            glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        p->sim[i].read_idx = 0;
    }
    fgl_BindFramebuffer(GL_FRAMEBUFFER, 0);
}

void fun_pipeline_set_dynamic_scale(FunPipeline *p, float scale) {
    if (!p) return;
    if (scale < scale_floor()) scale = scale_floor();
    if (scale > 1.00f) scale = 1.00f;
    if (fabsf(scale - p->dynamic_scale) < 0.02f) return;
    p->dynamic_scale = scale;
    rebuild_scene_targets(p);
}

float fun_pipeline_sample_luma(FunPipeline *p, float norm_x, float norm_y) {
    if (!p) return 0.15f;
    GLuint src_fbo = (p->glass_ready && p->glass_fbo[FUN_GLASS_LEVELS - 1])
                         ? p->glass_fbo[FUN_GLASS_LEVELS - 1]
                         : p->ldr_fbo;
    int gw = (src_fbo == p->ldr_fbo) ? p->width  : p->glass_w[FUN_GLASS_LEVELS - 1];
    int gh = (src_fbo == p->ldr_fbo) ? p->height : p->glass_h[FUN_GLASS_LEVELS - 1];
    if (!src_fbo || gw < 4 || gh < 4) return 0.15f;
    int cx = (int)roundf(fmaxf(0.0f, fminf(1.0f, norm_x)) * (float)(gw - 1));
    int cy = (int)roundf(fmaxf(0.0f, fminf(1.0f, 1.0f - norm_y)) * (float)(gh - 1));
    int x0 = cx > 1 ? cx - 1 : 0;
    int y0 = cy > 1 ? cy - 1 : 0;
    int rw = (x0 + 3 <= gw) ? 3 : (gw - x0);
    int rh = (y0 + 3 <= gh) ? 3 : (gh - y0);
    uint8_t px[9 * 4];
    fgl_BindFramebuffer(GL_FRAMEBUFFER, src_fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(x0, y0, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE, px);
    fgl_BindFramebuffer(GL_FRAMEBUFFER, p->output_fbo);
    float sum = 0.0f;
    int cnt = rw * rh;
    for (int i = 0; i < cnt; ++i) {
        float r = px[i * 4 + 0] / 255.0f;
        float g = px[i * 4 + 1] / 255.0f;
        float b = px[i * 4 + 2] / 255.0f;
        sum += 0.2126f * r + 0.7152f * g + 0.0722f * b;
    }
    return cnt > 0 ? (sum / (float)cnt) : 0.15f;
}

void fun_pipeline_set_postfx(FunPipeline *p, float amber, const float media_tint[4], const float touch[4]) {
    if (!p) return;
    p->fx_amber = amber;
    if (media_tint) memcpy(p->fx_media_tint, media_tint, sizeof(p->fx_media_tint));
    else memset(p->fx_media_tint, 0, sizeof(p->fx_media_tint));
    if (touch) memcpy(p->fx_touch, touch, sizeof(p->fx_touch));
    else memset(p->fx_touch, 0, sizeof(p->fx_touch));
}

void fun_pipeline_set_extra_fx(FunPipeline *p, float room_light, float luma_gain, float split_x, float exit_fade) {
    if (!p) return;
    p->fx_room_light = room_light;
    p->fx_luma_gain  = (luma_gain > 0.05f) ? luma_gain : 1.0f;
    p->fx_split_x    = split_x;
    p->fx_exit_fade  = exit_fade;
}

void fun_pipeline_seed_curtain_rgba(FunPipeline *p, const uint8_t *rgba, int w, int h) {
    if (!p || !rgba || w <= 0 || h <= 0) return;
    GLuint tmp_tex = 0, tmp_fbo = 0;
    glGenTextures(1, &tmp_tex);
    glBindTexture(GL_TEXTURE_2D, tmp_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    fgl_GenFramebuffers(1, &tmp_fbo);
    fgl_BindFramebuffer(GL_FRAMEBUFFER, tmp_fbo);
    fgl_FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tmp_tex, 0);

    fun_gl_blit_fbo(tmp_fbo, p->prev_fbo, 0, h, w, 0,
                           0, 0, p->width, p->height, GL_LINEAR);

    int pbw = p->width > 8 ? p->width / 8 : 8;
    int pbh = p->height > 8 ? p->height / 8 : 8;
    fgl_BindFramebuffer(GL_FRAMEBUFFER, p->prev_blur_fbo);
    glViewport(0, 0, pbw, pbh);
    glDisable(GL_BLEND);
    fgl_UseProgram(p->prog_kawase_down);
    fgl_ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, p->prev_tex);
    fgl_Uniform2f(p->loc_kd_hp, 2.0f / (float)p->width, 2.0f / (float)p->height);
    fgl_Uniform1f(p->loc_kd_off, 2.4f);
    fgl_Uniform1f(p->loc_kd_thr, 0.0f);
    fgl_BindVertexArray(p->empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    fgl_BindFramebuffer(GL_FRAMEBUFFER, 0);
    fgl_DeleteFramebuffers(1, &tmp_fbo);
    glDeleteTextures(1, &tmp_tex);
    p->crossfade = 1.0f;
}

bool fun_pipeline_sample_grid_4x2(FunPipeline *p, float out_rgb[24]) {
    if (!p || !out_rgb) return false;
    int lvl = FUN_GLASS_LEVELS - 1;
    GLuint fbo = p->glass_ready ? p->glass_fbo[lvl] : p->ldr_fbo;
    int gw = p->glass_ready ? p->glass_w[lvl] : p->width;
    int gh = p->glass_ready ? p->glass_h[lvl] : p->height;
    if (!fbo || gw < 8 || gh < 4) return false;
    fgl_BindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    for (int gy = 0; gy < 2; ++gy) {
        int py = (int)((gy == 0 ? 0.72f : 0.28f) * (float)(gh - 1));
        for (int gx = 0; gx < 4; ++gx) {
            int px = (int)(((float)gx + 0.5f) / 4.0f * (float)(gw - 1));
            uint8_t px4[4] = {0};
            glReadPixels(px, py, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px4);
            int idx = (gy * 4 + gx) * 3;
            out_rgb[idx + 0] = (float)px4[0] / 255.0f;
            out_rgb[idx + 1] = (float)px4[1] / 255.0f;
            out_rgb[idx + 2] = (float)px4[2] / 255.0f;
        }
    }
    fgl_BindFramebuffer(GL_READ_FRAMEBUFFER, p->output_fbo);
    return true;
}

static bool terrarium_state_path(const char *world_id, char *out, size_t out_sz) {
    char cache[384], dir[512];
    if (!world_id || !*world_id || !fun_sys_cache_dir(cache, sizeof cache)) return false;
    snprintf(dir, sizeof dir, "%s/world_state", cache);
    mkdir(dir, 0755);
    snprintf(out, out_sz, "%s/%s.fstate", dir, world_id);
    return true;
}

enum { TERRARIUM_SSBO_LIMIT = 64 * 1024 * 1024, TERRARIUM_TOTAL_LIMIT = 256 * 1024 * 1024 };

static uint32_t terrarium_ssbo_size(const FunWorldGPU *gpu) {
    if (!gpu || !gpu->ssbo || gpu->agent_count <= 0 || !gpu->ssbo_bytes ||
        gpu->ssbo_bytes > TERRARIUM_SSBO_LIMIT) return 0;
    return (uint32_t)gpu->ssbo_bytes;
}

static bool transfer_ssbo_save(gzFile gz, FunWorldGPU *gpu, uint32_t bytes) {
    void *data = malloc(bytes);
    if (!data) return false;
    GLint previous = 0;
    glGetIntegerv(GL_SHADER_STORAGE_BUFFER_BINDING, &previous);
    fgl_BindBuffer(GL_SHADER_STORAGE_BUFFER, gpu->ssbo);
    fgl_MemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, bytes, data);
    bool ok = gzwrite(gz, data, bytes) == (int)bytes;
    fgl_BindBuffer(GL_SHADER_STORAGE_BUFFER, (GLuint)previous);
    free(data);
    return ok;
}

bool fun_pipeline_save_sim_state(FunPipeline *p, FunWorldGPU *gpu, const char *world_id) {
    if (!p) return false;
    uint32_t slots = 0, bytes = terrarium_ssbo_size(gpu);
    if (gpu && gpu->needs_init) bytes = 0;
    for (int i = 0; i < FUN_MAX_PASSES; ++i) {
        if (p->sim[i].w >= 16 && p->sim[i].w <= 4096 &&
            p->sim[i].h >= 16 && p->sim[i].h <= 4096 &&
            p->sim[i].fbo[p->sim[i].read_idx]) {
            slots++;
        }
    }
    if (!slots && !bytes) return false;
    char path[600], tmpp[624];
    if (!terrarium_state_path(world_id, path, sizeof path)) return false;
    snprintf(tmpp, sizeof tmpp, "%s.tmp.%d", path, (int)getpid());
    gzFile gz = gzopen(tmpp, "wb1");
    if (!gz) return false;

    uint32_t agents[3] = { bytes, 0, 0 };
    if (bytes) {
        agents[1] = (uint32_t)gpu->agent_count;
        agents[2] = (uint32_t)gpu->agent_stride;
    }
    bool ok = gzwrite(gz, "FNS3", 4) == 4 &&
              gzwrite(gz, &slots, sizeof slots) == sizeof slots &&
              gzwrite(gz, agents, sizeof agents) == sizeof agents;
    GLint old_fbo = 0, old_pack = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &old_fbo);
    glGetIntegerv(GL_PACK_ALIGNMENT, &old_pack);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    for (int i = 0; ok && i < FUN_MAX_PASSES; ++i) {
        FunPingPong *pp = &p->sim[i];
        if (pp->w < 16 || pp->w > 4096 || pp->h < 16 || pp->h > 4096 || !pp->fbo[pp->read_idx]) continue;
        uint32_t hdr[3] = {(uint32_t)i, (uint32_t)pp->w, (uint32_t)pp->h};
        uint64_t size64 = (uint64_t)pp->w * (uint64_t)pp->h * 4ULL * sizeof(uint16_t);
        if (size64 == 0 || size64 > TERRARIUM_TOTAL_LIMIT) { ok = false; break; }
        unsigned size = (unsigned)size64;
        void *buf = malloc(size);
        if (!buf) { ok = false; break; }
        fgl_BindFramebuffer(GL_READ_FRAMEBUFFER, pp->fbo[pp->read_idx]);
        glReadPixels(0, 0, pp->w, pp->h, GL_RGBA, GL_HALF_FLOAT, buf);
        ok = gzwrite(gz, hdr, sizeof hdr) == sizeof hdr && gzwrite(gz, buf, size) == (int)size;
        free(buf);
    }
    glPixelStorei(GL_PACK_ALIGNMENT, old_pack);
    fgl_BindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)old_fbo);
    if (ok && bytes) ok = transfer_ssbo_save(gz, gpu, bytes);
    if (gzclose(gz) != Z_OK) ok = false;
    if (ok && rename(tmpp, path) == 0) return true;
    unlink(tmpp);
    return false;
}

typedef struct StagedSlot {
    int slot, w, h;
    void *buf;
} StagedSlot;

bool fun_pipeline_load_sim_state(FunPipeline *p, FunWorldGPU *gpu, const char *world_id) {
    if (!p) return false;
    char path[600];
    if (!terrarium_state_path(world_id, path, sizeof path)) return false;
    gzFile gz = gzopen(path, "rb");
    if (!gz) return false;

    uint32_t magic = 0, slots = 0, agents[3] = {0};
    bool ok = gzread(gz, &magic, 4) == 4;
    bool modern = memcmp(&magic, "FNS3", 4) == 0;
    bool legacy = magic == 0x46554E34u || memcmp(&magic, "FNS2", 4) == 0;
    ok = ok && (modern || legacy) && gzread(gz, &slots, sizeof slots) == sizeof slots &&
         slots <= FUN_MAX_PASSES &&
         (!modern || gzread(gz, agents, sizeof agents) == sizeof agents) &&
         agents[0] <= TERRARIUM_SSBO_LIMIT;

    /* Stage and validate the complete stream BEFORE mutating any GPU textures or SSBO. */
    StagedSlot staged[FUN_MAX_PASSES];
    memset(staged, 0, sizeof staged);
    bool seen_slot[FUN_MAX_PASSES] = {false};
    uint32_t staged_count = 0;
    uint64_t total_alloc = 0;

    for (uint32_t s = 0; ok && s < slots; ++s) {
        uint32_t hdr[3] = {0};
        ok = gzread(gz, hdr, sizeof hdr) == sizeof hdr && hdr[0] < FUN_MAX_PASSES &&
             !seen_slot[hdr[0]] &&
             hdr[1] >= 16 && hdr[1] <= 4096 && hdr[2] >= 16 && hdr[2] <= 4096;
        if (!ok) break;
        uint64_t bytes64 = (uint64_t)hdr[1] * (uint64_t)hdr[2] * 4ULL * sizeof(uint16_t);
        if (bytes64 == 0 || bytes64 > TERRARIUM_TOTAL_LIMIT ||
            total_alloc + bytes64 > TERRARIUM_TOTAL_LIMIT) {
            ok = false;
            break;
        }
        void *buf = malloc((size_t)bytes64);
        if (!buf) { ok = false; break; }
        ok = gzread(gz, buf, (unsigned)bytes64) == (int)bytes64;
        if (!ok) { free(buf); break; }
        seen_slot[hdr[0]] = true;
        total_alloc += bytes64;
        staged[staged_count].slot = (int)hdr[0];
        staged[staged_count].w = (int)hdr[1];
        staged[staged_count].h = (int)hdr[2];
        staged[staged_count].buf = buf;
        staged_count++;
    }

    void *ssbo_buf = NULL;
    bool load_agents = false;
    if (ok && agents[0] > 0) {
        if (total_alloc + agents[0] > TERRARIUM_TOTAL_LIMIT) {
            ok = false;
        } else {
            ssbo_buf = malloc(agents[0]);
            if (!ssbo_buf) {
                ok = false;
            } else {
                ok = gzread(gz, ssbo_buf, agents[0]) == (int)agents[0];
                if (ok && gpu && agents[0] == terrarium_ssbo_size(gpu) &&
                    agents[1] == (uint32_t)gpu->agent_count &&
                    agents[2] == (uint32_t)gpu->agent_stride) {
                    load_agents = true;
                }
            }
        }
    }

    if (ok) {
        unsigned char trailing = 0;
        if (gzread(gz, &trailing, 1) != 0 || !gzeof(gz)) ok = false;
    }
    if (gzclose(gz) != Z_OK) ok = false;

    if (ok && (staged_count > 0 || load_agents)) {
        GLint old_unpack = 0, old_tex = 0;
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &old_unpack);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &old_tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for (uint32_t i = 0; i < staged_count; ++i) {
            int slot = staged[i].slot, w = staged[i].w, h = staged[i].h;
            ensure_sim_slot(p, slot, w, h);
            for (int k = 0; k < 2; ++k) {
                glBindTexture(GL_TEXTURE_2D, p->sim[slot].tex[k]);
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_HALF_FLOAT, staged[i].buf);
            }
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, old_unpack);
        glBindTexture(GL_TEXTURE_2D, (GLuint)old_tex);

        if (load_agents && ssbo_buf) {
            GLint previous = 0;
            glGetIntegerv(GL_SHADER_STORAGE_BUFFER_BINDING, &previous);
            fgl_BindBuffer(GL_SHADER_STORAGE_BUFFER, gpu->ssbo);
            glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, agents[0], ssbo_buf);
            gpu->needs_init = false;
            fgl_BindBuffer(GL_SHADER_STORAGE_BUFFER, (GLuint)previous);
        }
    }

    for (uint32_t i = 0; i < staged_count; ++i) free(staged[i].buf);
    free(ssbo_buf);
    return ok && (staged_count > 0 || load_agents);
}

void fun_pipeline_clear_saved_sim_state(const char *world_id) {
    char path[600];
    if (terrarium_state_path(world_id, path, sizeof path)) unlink(path);
}

static double pipe_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec * 1e-6;
}

void fun_pipeline_begin_crossfade(FunPipeline *p) {
    /* Hardware fast-copy current HDR frame into prev_fbo */
    fun_gl_blit_fbo(p->hdr_fbo, p->prev_fbo, 0, 0, p->scene_w, p->scene_h,
                           0, 0, p->width, p->height, GL_LINEAR);

    /* Snapshot soft optical blur of previous HDR frame for lens-blur cross-dissolve */
    int pbw = p->width > 8 ? p->width / 8 : 8;
    int pbh = p->height > 8 ? p->height / 8 : 8;
    fgl_BindFramebuffer(GL_FRAMEBUFFER, p->prev_blur_fbo);
    glViewport(0, 0, pbw, pbh);
    glDisable(GL_BLEND);
    fgl_UseProgram(p->prog_kawase_down);
    fgl_ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, p->hdr_tex);
    fgl_Uniform2f(p->loc_kd_hp, 2.0f / (float)p->scene_w, 2.0f / (float)p->scene_h);
    fgl_Uniform1f(p->loc_kd_off, 2.2f);
    fgl_Uniform1f(p->loc_kd_thr, 0.0f);
    fgl_BindVertexArray(p->empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    fgl_BindFramebuffer(GL_FRAMEBUFFER, 0);
    p->crossfade = 1.0f;
}

void fun_pipeline_sync_album_art(FunPipeline *p, const FunLiveState *sys) {
    if (!sys || !sys->media_active || !sys->media_art_path[0]) {
        p->has_album_art = false;
        return;
    }
    if (sys->media_art_mtime == p->album_art_mtime && p->tex_album_art) {
        p->has_album_art = true;
        return;
    }
    FunImageRGBA img;
    if (!fun_png_load_rgba(sys->media_art_path, &img, false)) {
        p->has_album_art = false;
        return;
    }
    if (!p->tex_album_art) glGenTextures(1, &p->tex_album_art);
    glBindTexture(GL_TEXTURE_2D, p->tex_album_art);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, img.width, img.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.pixels);
    fgl_GenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    fun_image_free(&img);
    p->album_art_mtime = sys->media_art_mtime;
    p->has_album_art = true;
}

static void bind_world_samplers(FunPipeline *p, const FunWorldGPU *gpu) {
    for (int i = 0; i < FUN_MAX_PASSES; ++i) {
        fgl_ActiveTexture(GL_TEXTURE0 + i);
        GLuint t = p->sim[i].tex[p->sim[i].read_idx];
        glBindTexture(GL_TEXTURE_2D, t ? t : p->tex_black_1x1);
    }
    fgl_ActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, p->tex_audio_fft);
    fgl_ActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, p->tex_blue_noise);
    fgl_ActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, gpu->plate_albedo   ? gpu->plate_albedo   : p->tex_black_1x1);
    fgl_ActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, gpu->plate_normal   ? gpu->plate_normal   : p->tex_black_1x1);
    fgl_ActiveTexture(GL_TEXTURE8);
    glBindTexture(GL_TEXTURE_2D, gpu->plate_depth    ? gpu->plate_depth    : p->tex_black_1x1);
    fgl_ActiveTexture(GL_TEXTURE9);
    glBindTexture(GL_TEXTURE_2D, gpu->plate_emissive ? gpu->plate_emissive : p->tex_black_1x1);
    fgl_ActiveTexture(GL_TEXTURE10);
    glBindTexture(GL_TEXTURE_2D, (p->has_album_art && p->tex_album_art) ? p->tex_album_art : p->tex_black_1x1);
}

void fun_pipeline_render_world(FunPipeline *p, FunWorldGPU *gpu, const FunWorldMeta *meta,
                               const FunGlobalsUBO *globals, const FunAudioSnapshot *audio,
                               float user_bloom_mul, bool draw_to_screen, bool need_glass_blur) {
    if (!gpu || !gpu->main_prog || !meta) return;

    /* Collect any completed GPU timer queries without blocking */
    for (int qi = 0; fun_gl_caps()->has_timer_query && qi < FUN_TIMER_SLOTS; ++qi) {
        if (!p->timer_pending[qi]) continue;
        GLint avail = 0;
        fgl_GetQueryObjectiv(p->timer_queries[qi], GL_QUERY_RESULT_AVAILABLE, &avail);
        if (avail) {
            GLuint64 ns = 0;
            fgl_GetQueryObjectui64v(p->timer_queries[qi], GL_QUERY_RESULT, &ns);
            p->last_gpu_ms = (double)ns / 1e6;
            p->timer_pending[qi] = false;
        }
    }
    int active_q = -1;
    for (int step = 0; fun_gl_caps()->has_timer_query && step < FUN_TIMER_SLOTS; ++step) {
        int cand = (p->timer_idx + step) % FUN_TIMER_SLOTS;
        if (!p->timer_pending[cand]) { active_q = cand; break; }
    }
    if (fun_gl_caps()->has_timer_query && active_q >= 0) {
        fgl_BeginQuery(GL_TIME_ELAPSED, p->timer_queries[active_q]);
        p->timer_last_started = active_q;
    }

    /* Upload live 64-band FFT spectrum */
    if (audio) {
        glBindTexture(GL_TEXTURE_2D, p->tex_audio_fft);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, FUN_AUDIO_BANDS, 1, GL_RED, GL_FLOAT, audio->bands);
    }

    FunGlobalsUBO ubo = *globals;
    ubo.flags[0] = (float)p->frame_index;
    ubo.flags[1] = p->has_album_art ? 1.0f : 0.0f;
    ubo.flags[2] = meta->bloom_intensity * user_bloom_mul;
    p->last_globals = ubo;

    fgl_BindBufferBase(GL_UNIFORM_BUFFER, 0, p->ubo);
    fgl_BindBuffer(GL_UNIFORM_BUFFER, p->ubo);
    fgl_BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(ubo), &ubo);

    fgl_BindVertexArray(p->empty_vao);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    /* Ensure all needed ping-pong simulation buffers exist */
    for (int i = 0; i < meta->pass_count; ++i) {
        const FunPassDesc *pd = &meta->passes[i];
        if (pd->target_slot >= 0 && pd->target_slot < FUN_MAX_PASSES) {
            float sc = (pd->scale > 0.05f && pd->scale <= 1.0f) ? pd->scale : 1.0f;
            int sw = (int)roundf((float)p->width * sc);
            int sh = (int)roundf((float)p->height * sc);
            ensure_sim_slot(p, pd->target_slot, sw, sh);
        }
    }

    /* One-shot compute initialization pass (e.g. spawn 1.5M Physarum or 500k Chladni agents) */
    if (gpu->needs_init && gpu->init_prog && gpu->ssbo && gpu->agent_count > 0) {
        fgl_UseProgram(gpu->init_prog);
        fgl_BindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, gpu->ssbo);
        if (p->sim[0].tex[0]) {
            fgl_BindImageTexture(0, p->sim[0].tex[p->sim[0].read_idx], 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
        }
        GLuint groups = (GLuint)(((uint64_t)gpu->agent_count + 255ULL) / 256ULL);
        fgl_DispatchCompute(groups, 1, 1);
        fgl_MemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
        gpu->needs_init = false;
    }

    /* 1. Execute ordered compute & ping-pong simulation passes */
    double t_p0 = 0, t_p1 = 0, t_p2 = 0, t_p3 = 0, t_p4 = 0;
    if (p->profile_passes) { glFinish(); t_p0 = pipe_now_ms(); }
    for (int i = 0; i < meta->pass_count; ++i) {
        const FunPassDesc *pd = &meta->passes[i];
        GLuint prog = gpu->pass_progs[i];
        if (!prog) continue;
        int iters = pd->iterations > 0 ? pd->iterations : 1;
        int slot = pd->target_slot;

        for (int it = 0; it < iters; ++it) {
            ubo.flags[3] = (float)i;
            if (slot >= 0 && slot < FUN_MAX_PASSES && p->sim[slot].w > 0) {
                ubo.res_time[0] = (float)p->sim[slot].w;
                ubo.res_time[1] = (float)p->sim[slot].h;
            }
            fgl_BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(ubo), &ubo);

            if (pd->kind == FUN_PASS_FRAG_PINGPONG && slot >= 0 && slot < FUN_MAX_PASSES) {
                FunPingPong *pp = &p->sim[slot];
                int write_idx = pp->read_idx ^ 1;
                fgl_BindFramebuffer(GL_FRAMEBUFFER, pp->fbo[write_idx]);
                glViewport(0, 0, pp->w, pp->h);
                fgl_UseProgram(prog);
                bind_world_samplers(p, gpu);
                glDrawArrays(GL_TRIANGLES, 0, 3);
                pp->read_idx = write_idx;
            } else if (pd->kind == FUN_PASS_COMPUTE_AGENTS && gpu->ssbo && gpu->agent_count > 0) {
                fgl_UseProgram(prog);
                fgl_BindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, gpu->ssbo);
                bind_world_samplers(p, gpu);
                if (slot >= 0 && slot < FUN_MAX_PASSES) {
                    FunPingPong *pp = &p->sim[slot];
                    fgl_BindImageTexture(0, pp->tex[pp->read_idx], 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
                    fgl_BindImageTexture(1, pp->tex[pp->read_idx ^ 1], 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
                }
                int wgx = pd->workgroup_x > 0 ? pd->workgroup_x : 256;
                GLuint groups = (GLuint)(((uint64_t)gpu->agent_count + (uint64_t)wgx - 1ULL) / (uint64_t)wgx);
                fgl_DispatchCompute(groups, 1, 1);
                fgl_MemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
            } else if (pd->kind == FUN_PASS_COMPUTE_IMAGE && slot >= 0 && slot < FUN_MAX_PASSES) {
                FunPingPong *pp = &p->sim[slot];
                int write_idx = pp->read_idx ^ 1;
                fgl_UseProgram(prog);
                bind_world_samplers(p, gpu);
                fgl_BindImageTexture(0, pp->tex[pp->read_idx], 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
                fgl_BindImageTexture(1, pp->tex[write_idx], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
                int wgx = pd->workgroup_x > 0 ? pd->workgroup_x : 16;
                int wgy = pd->workgroup_y > 0 ? pd->workgroup_y : 16;
                GLuint gx = (GLuint)(((uint64_t)pp->w + (uint64_t)wgx - 1ULL) / (uint64_t)wgx);
                GLuint gy = (GLuint)(((uint64_t)pp->h + (uint64_t)wgy - 1ULL) / (uint64_t)wgy);
                fgl_DispatchCompute(gx, gy, 1);
                fgl_MemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
                pp->read_idx = write_idx;
            }
        }
    }

    /* 2. Main HDR World Pass (rendered at adaptive scene_w x scene_h; UI stays 100% native!) */
    if (p->profile_passes) { glFinish(); t_p1 = pipe_now_ms(); }
    ubo.res_time[0] = (float)p->scene_w;
    ubo.res_time[1] = (float)p->scene_h;
    ubo.flags[3] = 0.0f;
    fgl_BufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(ubo), &ubo);

    fgl_BindFramebuffer(GL_FRAMEBUFFER, p->hdr_fbo);
    glViewport(0, 0, p->scene_w, p->scene_h);
    fgl_UseProgram(gpu->main_prog);
    bind_world_samplers(p, gpu);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    /* 2b. Native pixel-sharp HDR output */
    GLuint resolved_hdr = p->hdr_tex;

    /* 3. 6-Level Dual-Kawase HDR Bloom Pyramid (cached uniform locations) */
    if (p->profile_passes) { glFinish(); t_p2 = pipe_now_ms(); }
    float bloom_amt = meta->bloom_intensity * user_bloom_mul;
    if (bloom_amt > 0.001f) {
        fgl_UseProgram(p->prog_kawase_down);
        GLuint src = resolved_hdr;
        int sw = p->scene_w, sh = p->scene_h;
        for (int i = 0; i < FUN_BLOOM_LEVELS; ++i) {
            fgl_BindFramebuffer(GL_FRAMEBUFFER, p->bloom_fbo[i]);
            glViewport(0, 0, p->bloom_w[i], p->bloom_h[i]);
            fgl_ActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, src);
            fgl_Uniform2f(p->loc_kd_hp, 0.5f / (float)sw, 0.5f / (float)sh);
            fgl_Uniform1f(p->loc_kd_off, 1.0f);
            fgl_Uniform1f(p->loc_kd_thr, (i == 0) ? meta->bloom_threshold : 0.0f);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            src = p->bloom_tex[i];
            sw = p->bloom_w[i];
            sh = p->bloom_h[i];
        }

        fgl_UseProgram(p->prog_kawase_up);
        for (int i = FUN_BLOOM_LEVELS - 1; i > 0; --i) {
            fgl_BindFramebuffer(GL_FRAMEBUFFER, p->bloom_fbo[i - 1]);
            glViewport(0, 0, p->bloom_w[i - 1], p->bloom_h[i - 1]);
            fgl_ActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, p->bloom_tex[i]);
            fgl_Uniform2f(p->loc_ku_hp, 0.5f / (float)p->bloom_w[i], 0.5f / (float)p->bloom_h[i]);
            fgl_Uniform1f(p->loc_ku_off, 1.15f);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
    }

    /* 4. Final Composite (HDR + Bloom + Optical Crossfade + ACES + Blue-Noise Dithering) into ldr_fbo */
    if (p->profile_passes) { glFinish(); t_p3 = pipe_now_ms(); }
    fgl_BindFramebuffer(GL_FRAMEBUFFER, p->ldr_fbo);
    glViewport(0, 0, p->width, p->height);
    fgl_UseProgram(p->prog_composite);
    fgl_ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, resolved_hdr);
    fgl_ActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, p->bloom_tex[0]);
    fgl_ActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, p->prev_tex);
    fgl_ActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, p->tex_blue_noise);
    fgl_ActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, p->prev_blur_tex);

    fgl_Uniform2f(p->loc_comp_res, (float)p->width, (float)p->height);
    fgl_Uniform1f(p->loc_comp_time, globals->res_time[2]);
    fgl_Uniform1f(p->loc_comp_exp, meta->exposure);
    fgl_Uniform1f(p->loc_comp_bloom, bloom_amt);
    fgl_Uniform1f(p->loc_comp_xfade, p->crossfade);
    fgl_Uniform1f(p->loc_comp_vig, meta->vignette);
    fgl_Uniform1f(p->loc_comp_grain, meta->grain);
    if (p->loc_comp_amber >= 0) fgl_Uniform1f(p->loc_comp_amber, p->fx_amber);
    if (p->loc_comp_mediatint >= 0) {
        fgl_Uniform4f(p->loc_comp_mediatint, p->fx_media_tint[0], p->fx_media_tint[1],
                      p->fx_media_tint[2], p->fx_media_tint[3]);
    }
    if (p->loc_comp_touch >= 0) {
        fgl_Uniform4f(p->loc_comp_touch, p->fx_touch[0], p->fx_touch[1],
                      p->fx_touch[2], p->fx_touch[3]);
    }
    if (p->loc_comp_roomlight >= 0) fgl_Uniform1f(p->loc_comp_roomlight, p->fx_room_light);
    if (p->loc_comp_lumagain >= 0)  fgl_Uniform1f(p->loc_comp_lumagain,  p->fx_luma_gain);
    if (p->loc_comp_splitx >= 0)    fgl_Uniform1f(p->loc_comp_splitx,    p->fx_split_x);
    if (p->loc_comp_exitfade >= 0)  fgl_Uniform1f(p->loc_comp_exitfade,  p->fx_exit_fade);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (p->profile_passes) {
        glFinish();
        t_p4 = pipe_now_ms();
        p->pass_prof.sim_ms   = p->pass_prof.sim_ms   * 0.8 + (t_p1 - t_p0) * 0.2;
        p->pass_prof.main_ms  = p->pass_prof.main_ms  * 0.8 + (t_p2 - t_p1) * 0.2;
        p->pass_prof.bloom_ms = p->pass_prof.bloom_ms * 0.8 + (t_p3 - t_p2) * 0.2;
        p->pass_prof.comp_ms  = p->pass_prof.comp_ms  * 0.8 + (t_p4 - t_p3) * 0.2;
        p->pass_prof.total_ms = p->pass_prof.sim_ms + p->pass_prof.main_ms + p->pass_prof.bloom_ms + p->pass_prof.comp_ms;
    }

    /* 5. Generate live 3-level Kawase Frosted-Glass Backdrop Blur ONLY when glass UI is visible! */
    if (need_glass_blur) {
        fgl_UseProgram(p->prog_kawase_down);
        GLuint src = p->ldr_tex;
        int sw = p->width, sh = p->height;
        for (int i = 0; i < FUN_GLASS_LEVELS; ++i) {
            fgl_BindFramebuffer(GL_FRAMEBUFFER, p->glass_fbo[i]);
            glViewport(0, 0, p->glass_w[i], p->glass_h[i]);
            fgl_ActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, src);
            fgl_Uniform2f(p->loc_kd_hp, 0.5f / (float)sw, 0.5f / (float)sh);
            fgl_Uniform1f(p->loc_kd_off, 1.85f);
            fgl_Uniform1f(p->loc_kd_thr, 0.0f);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            src = p->glass_tex[i];
            sw = p->glass_w[i];
            sh = p->glass_h[i];
        }
        p->glass_ready = true;
    } else {
        p->glass_ready = false;
    }

    /* 6. Present ldr_tex to output framebuffer via single-pass hardware blit (no 5-tap shader waste) */
    if (draw_to_screen) {
        fun_gl_blit_fbo(p->ldr_fbo, p->output_fbo, 0, 0, p->width, p->height,
                               0, 0, p->width, p->height, GL_NEAREST);
        fgl_BindFramebuffer(GL_FRAMEBUFFER, p->output_fbo);
    }

    /* Advance crossfade & timer query */
    if (p->crossfade > 0.0f) {
        p->crossfade -= globals->res_time[3] * 0.85f;
        if (p->crossfade < 0.0f) p->crossfade = 0.0f;
    }

    if (fun_gl_caps()->has_timer_query && active_q >= 0) {
        fgl_EndQuery(GL_TIME_ELAPSED);
        p->timer_pending[active_q] = true;
        p->timer_idx = (active_q + 1) % FUN_TIMER_SLOTS;
        p->timer_primed = true;
        GLint avail = 0;
        fgl_GetQueryObjectiv(p->timer_queries[active_q], GL_QUERY_RESULT_AVAILABLE, &avail);
        if (avail) {
            GLuint64 ns = 0;
            fgl_GetQueryObjectui64v(p->timer_queries[active_q], GL_QUERY_RESULT, &ns);
            p->last_gpu_ms = (double)ns / 1e6;
            p->timer_pending[active_q] = false;
        }
    }
    p->frame_index++;
}

double fun_pipeline_finish_gpu_ms(FunPipeline *p) {
    if (!p) return 0.0;
    glFinish();
    if (fun_gl_caps()->has_timer_query && p->timer_last_started >= 0 && p->timer_last_started < FUN_TIMER_SLOTS &&
        p->timer_pending[p->timer_last_started]) {
        GLuint64 ns = 0;
        fgl_GetQueryObjectui64v(p->timer_queries[p->timer_last_started], GL_QUERY_RESULT, &ns);
        p->last_gpu_ms = (double)ns / 1e6;
        p->timer_pending[p->timer_last_started] = false;
    }
    return p->last_gpu_ms;
}

bool fun_pipeline_readback_rgba_checked(FunPipeline *p, uint8_t *out_rgba, size_t cap_bytes) {
    if (!p || !out_rgba || p->width <= 0 || p->height <= 0) return false;
    size_t need = (size_t)p->width * (size_t)p->height * 4U;
    if (cap_bytes < need) return false;
    fgl_BindFramebuffer(GL_FRAMEBUFFER, p->output_fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, p->width, p->height, GL_RGBA, GL_UNSIGNED_BYTE, out_rgba);
    return true;
}

bool fun_pipeline_readback_rgba(FunPipeline *p, uint8_t *out_rgba) {
    if (!p || !out_rgba || p->width <= 0 || p->height <= 0) return false;
    return fun_pipeline_readback_rgba_checked(p, out_rgba, (size_t)p->width * (size_t)p->height * 4U);
}

void fun_pipeline_draw_glass_panel(FunPipeline *p, float x, float y, float w, float h,
                                   float radius, const float tint[4], const float border[4],
                                   float opacity, float shadow, float refract) {
    if (opacity <= 0.001f || w <= 1.0f || h <= 1.0f) return;
    fgl_BindFramebuffer(GL_FRAMEBUFFER, p->output_fbo);
    glViewport(0, 0, p->width, p->height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    fgl_UseProgram(p->prog_glass_panel);
    fgl_ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, p->glass_tex[FUN_GLASS_LEVELS - 1]);
    fgl_ActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, p->tex_blue_noise);

    fgl_Uniform2f(p->loc_gp_res, (float)p->width, (float)p->height);
    fgl_Uniform4f(p->loc_gp_rect, x, y, w, h);
    fgl_Uniform1f(p->loc_gp_rad, radius);
    fgl_Uniform4f(p->loc_gp_tint, tint[0], tint[1], tint[2], tint[3]);
    fgl_Uniform4f(p->loc_gp_border, border[0], border[1], border[2], border[3]);
    fgl_Uniform1f(p->loc_gp_op, opacity);
    fgl_Uniform1f(p->loc_gp_shad, shadow);
    fgl_Uniform1f(p->loc_gp_refr, refract);

    fgl_BindVertexArray(p->empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
}

void fun_pipeline_draw_quad_tex(FunPipeline *p, GLuint tex, float x, float y, float w, float h,
                                float opacity, float radius) {
    if (!tex || opacity <= 0.001f || w <= 1.0f || h <= 1.0f) return;
    fgl_BindFramebuffer(GL_FRAMEBUFFER, p->output_fbo);
    glViewport(0, 0, p->width, p->height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    fgl_UseProgram(p->prog_quad_tex);
    fgl_ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    fgl_Uniform2f(p->loc_qt_res, (float)p->width, (float)p->height);
    fgl_Uniform4f(p->loc_qt_rect, x, y, w, h);
    fgl_Uniform1f(p->loc_qt_op, opacity);
    fgl_Uniform1f(p->loc_qt_rad, radius);
    fgl_BindVertexArray(p->empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
}
