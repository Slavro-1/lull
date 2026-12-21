#include "headless.h"
#include "config_io.h"
#include "ipc.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <gbm.h>
#include <dirent.h>
#include <fcntl.h>
#include <libgen.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "audio.h"
#include "gl_loader.h"
#include "hud_ui.h"
#include "pipeline.h"
#include "png_io.h"
#include "system_info.h"

/* =========================================================================
   HEADLESS EGL / GBM OPENGL OFFSCREEN CONTEXT (For QA & Video Export)
   ========================================================================= */
typedef struct HeadlessEGL {
    int                drm_fd;
    struct gbm_device *gbm;
    EGLDisplay         dpy;
    EGLContext         ctx;
    EGLSurface         surf;
    GLuint             out_tex;
    GLuint             out_fbo;
} HeadlessEGL;

static void *egl_proc_wrapper(const char *name) {
    return (void *)eglGetProcAddress(name);
}

static void headless_egl_destroy(HeadlessEGL *h);

static bool try_display(HeadlessEGL *h, EGLDisplay d) {
    if (!d || !eglInitialize(d, NULL, NULL)) return false;
    h->dpy = d;
    if (!eglBindAPI(EGL_OPENGL_API)) return false;
    EGLConfig cfg;
    EGLint count;
    EGLint attrs[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
                       EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
    if (!eglChooseConfig(d, attrs, &cfg, 1, &count) || !count) {
        attrs[1] = 0;
        if (!eglChooseConfig(d, attrs, &cfg, 1, &count) || !count) return false;
    }
    const int versions[] = {46, 45, 43, 33};
    for (int i = 0; i < 4 && !h->ctx; ++i) {
        EGLint core[] = { EGL_CONTEXT_MAJOR_VERSION, versions[i]/10,
            EGL_CONTEXT_MINOR_VERSION, versions[i]%10,
            EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE };
        h->ctx = eglCreateContext(d, cfg, EGL_NO_CONTEXT, core);
    }
    if (!h->ctx) return false;
    if (!eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, h->ctx)) {
        EGLint pb[] = {EGL_WIDTH,16,EGL_HEIGHT,16,EGL_NONE};
        h->surf = eglCreatePbufferSurface(d, cfg, pb);
        if (!h->surf || !eglMakeCurrent(d, h->surf, h->surf, h->ctx)) return false;
    }
    return fun_gl_load(egl_proc_wrapper);
}

// The tier override controls workload, never which physical driver gets tested.
static int device_score(void) {
    const FunGLCaps *c = fun_gl_caps();
    const char *r = c->renderer;
    if (strstr(r, "llvmpipe") || strstr(r, "softpipe") || strstr(r, "swrast") ||
        strstr(r, "lavapipe") || strstr(r, "SwiftShader")) return 1;
    return 2 + c->has_compute * 2 + (c->gpu_tier == FUN_GPU_DISCRETE);
}

static bool headless_egl_init(HeadlessEGL *h, int w, int h_px) {
    *h = (HeadlessEGL){.drm_fd = -1};
    PFNEGLGETPLATFORMDISPLAYEXTPROC platform =
        (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    PFNEGLQUERYDEVICESEXTPROC query =
        (PFNEGLQUERYDEVICESEXTPROC)eglGetProcAddress("eglQueryDevicesEXT");
    EGLint n = 0;
    EGLDeviceEXT *devices = NULL;
    if (platform && query && query(0, NULL, &n) && n > 0) {
        devices = calloc(n, sizeof *devices);
        if (!devices || !query(n, devices, &n)) n = 0;
    }
    const char *force = getenv("LIBGL_ALWAYS_SOFTWARE");
    bool software = force && !strcmp(force, "1");
    PFNEGLQUERYDEVICESTRINGEXTPROC device_string =
        (PFNEGLQUERYDEVICESTRINGEXTPROC)eglGetProcAddress("eglQueryDeviceStringEXT");
    int best = 0;
    // Verify actual contexts on every EGL device. Only keep the best one alive.
    for (int i = 0; i < n; ++i) {
        if (software && device_string) {
            const char *ext = device_string(devices[i], EGL_EXTENSIONS);
            if (ext && !strstr(ext, "EGL_MESA_device_software")) continue;
        }
        HeadlessEGL candidate = {.drm_fd = -1};
        EGLDisplay d = platform(EGL_PLATFORM_DEVICE_EXT, devices[i], NULL);
        if (d == h->dpy) continue;
        int score = try_display(&candidate, d) ? device_score() : 0;
        if (score > best && (!software || score == 1)) {
            headless_egl_destroy(h);
            *h = candidate;
            best = score;
        } else headless_egl_destroy(&candidate);
    }
    free(devices);
    for (int node = 128; platform && !software && best < 2 && node <= 135; ++node) {
        char path[64];
        snprintf(path, sizeof path, "/dev/dri/renderD%d", node);
        HeadlessEGL candidate = {.drm_fd = open(path, O_RDWR | O_CLOEXEC)};
        if (candidate.drm_fd < 0) continue;
        candidate.gbm = gbm_create_device(candidate.drm_fd);
        if (candidate.gbm && try_display(&candidate, platform(EGL_PLATFORM_GBM_MESA, candidate.gbm, NULL))
            && device_score() > best) {
            best = device_score();
            headless_egl_destroy(h);
            *h = candidate;
        } else headless_egl_destroy(&candidate);
    }
    if (!best && try_display(h, eglGetDisplay(EGL_DEFAULT_DISPLAY))) best = device_score();
    if (!best || (software && best != 1) ||
        !eglMakeCurrent(h->dpy, h->surf, h->surf, h->ctx) || !fun_gl_load(egl_proc_wrapper)) {
        headless_egl_destroy(h);
        fprintf(stderr, "lull-stage: EGL could not create an OpenGL 3.3+ Core context\n");
        return false;
    }

    /* Create dedicated offscreen RGBA8 FBO at exact WxH */
    glGenTextures(1, &h->out_tex);
    glBindTexture(GL_TEXTURE_2D, h->out_tex);
    fun_gl_tex_storage_2d(GL_TEXTURE_2D, GL_RGBA8, w, h_px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    fgl_GenFramebuffers(1, &h->out_fbo);
    fgl_BindFramebuffer(GL_FRAMEBUFFER, h->out_fbo);
    fgl_FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, h->out_tex, 0);
    if (fgl_CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "lull-stage: headless output FBO incomplete\n");
        headless_egl_destroy(h);
        return false;
    }
    return true;
}

static void headless_egl_destroy(HeadlessEGL *h) {
    if (!h) return;
    if (h->out_fbo && fgl_DeleteFramebuffers) fgl_DeleteFramebuffers(1, &h->out_fbo);
    if (h->out_tex) glDeleteTextures(1, &h->out_tex);
    if (h->dpy != EGL_NO_DISPLAY) {
        eglMakeCurrent(h->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (h->ctx != EGL_NO_CONTEXT) eglDestroyContext(h->dpy, h->ctx);
        if (h->surf != EGL_NO_SURFACE) eglDestroySurface(h->dpy, h->surf);
        eglTerminate(h->dpy);
    }
    if (h->gbm) gbm_device_destroy(h->gbm);
    if (h->drm_fd >= 0) close(h->drm_fd);
}

int run_headless(const AppArgs *a) {
    int W = a->gen_thumbs ? 640 : a->export_w;
    int H = a->gen_thumbs ? 360 : a->export_h;
    if (W < 64) W = 64;
    if (H < 64) H = 64;
    if (W > 8192) W = 8192;
    if (H > 8192) H = 8192;
    HeadlessEGL egl;
    if (!headless_egl_init(&egl, W, H)) return 1;

    FunWorldCatalog cat;
    bool inc_hidden = (a->capture_world[0] == '_' || a->world_id[0] == '_');
    fun_world_scan(&cat, a->worlds_dir, inc_hidden);
    if (cat.count == 0) {
        fprintf(stderr, "lull-stage: no worlds found in %s\n", a->worlds_dir);
        headless_egl_destroy(&egl);
        return 1;
    }

    FunPipeline pipe;
    if (!fun_pipeline_init(&pipe, W, H, a->shaders_dir)) {
        headless_egl_destroy(&egl);
        return 1;
    }
    pipe.output_fbo = egl.out_fbo;
    pipe.headless_mode = true;

    FunHUD *hud = (a->with_gallery || a->with_palette || a->with_placard || a->with_lab || a->clock_set)
                ? fun_hud_create(a->theme_path, W, H) : NULL;
    if (hud) {
        fun_hud_set_gallery_open(hud, a->with_gallery);
        if (a->with_palette) fun_hud_set_palette_open(hud, true);
        if (a->init_tab > 0) fun_hud_set_inspector_tab(hud, a->init_tab);
    }

    FunLiveState sys;
    fun_sys_init(&sys, a->lat, a->lon);
    FunAudioSnapshot audio;
    memset(&audio, 0, sizeof(audio));
    FunStudioControls ctrl = {
        .clock_mode = fun_clock_mode_parse(a->clock_mode),
        .show_clock = a->show_clock,
        .show_media = a->show_media,
        .show_weather = a->show_weather,
        .weather_enabled = a->weather_enabled,
        .clock_style = parse_clock_style_str(a->clock_style),
        .clock_24h = a->clock_24h,
        .clock_pos = parse_clock_pos_str(a->clock_pos),
        .clock_subtle = a->clock_subtle,
        .media_mode = parse_media_mode_str(a->media_mode, a->show_media),
        .amber_mode = parse_amber_mode_str(a->amber_mode),
        .vinyl_mood = a->vinyl_mood,
        .touch_canvas = a->touch_canvas,
        .day_arc = a->day_arc,
        .quiet_rpm_ceiling = a->quiet_rpm_ceiling,
        .battery_auto_eco = a->battery_auto_eco,
        .terrarium_memory = a->terrarium_memory,
        .ambilight_enabled = a->ambilight_enabled,
        .room_light_auto = a->room_light_auto,
        .ui_clicks = a->ui_clicks,
        .pair_luma_bal = a->pair_luma_bal,
        .lab_open = a->with_lab,
        .lab_split_ab = a->with_lab,
        .lab_split_x = 0.50f,
        .placard_open = a->with_placard,
        .speed = 1.0f,
        .bloom_mul = a->bloom_mul,
        .audio_gain = a->audio_gain,
        .sun_override = a->sun_override,
        .sun_override_val = a->sun_val,
        .sound_enabled = true,
        .sound_auto = true,
        .sound_preset = FUN_SOUND_VINYL_JAZZ,
        .sound_layer2 = a->sound_layer2[0] ? fun_audio_preset_from_name(a->sound_layer2) : FUN_SOUND_NONE,
        .sound_layer2_volume = a->sound_layer2_volume,
        .sound_volume = a->sound_volume,
        .rotate_minutes = a->minutes,
    };
    pipe.profile_passes = a->with_lab;
    if (a->with_lab) fun_pipeline_set_extra_fx(&pipe, 0.0f, 1.0f, 0.50f, 0.0f);
    if (ctrl.amber_mode == FUN_AMBER_ON) {
        fun_pipeline_set_postfx(&pipe, 1.0f, NULL, NULL);
    }

    size_t rgba_cap = (size_t)W * (size_t)H * 4U;
    uint8_t *rgba = (uint8_t *)malloc(rgba_cap);
    if (!rgba) {
        fprintf(stderr, "lull-stage: failed to allocate %zu byte readback buffer\n", rgba_cap);
        if (hud) fun_hud_destroy(hud);
        fun_pipeline_destroy(&pipe);
        headless_egl_destroy(&egl);
        return 1;
    }
    int rc = 0;

    if (a->gen_thumbs) {
        char cache[384], tdir[512];
        fun_sys_cache_dir(cache, sizeof(cache));
        snprintf(tdir, sizeof(tdir), "%s/thumbs", cache);
        mkdir_p(tdir);
        for (int i = 0; i < cat.count; ++i) {
            if (a->world_id[0] && strcmp(cat.items[i].id, a->world_id) != 0) continue;
            char outp[640], tmpp[704];
            snprintf(outp, sizeof(outp), "%s/%s.png", tdir, cat.items[i].id);
            struct stat st;
            if (!a->force_thumbs && stat(outp, &st) == 0 && st.st_size > 256) {
                FILE *cf = fopen(outp, "rb");
                uint8_t sig[8] = {0};
                bool valid_png = cf && fread(sig, 1, 8, cf) == 8 &&
                    memcmp(sig, "\x89PNG\r\n\x1a\n", 8) == 0;
                if (cf) fclose(cf);
                if (valid_png) continue;
            }
            FunWorldGPU gpu;
            memset(&gpu, 0, sizeof(gpu));
            if (!fun_world_gpu_load(&gpu, &cat.items[i], i, a->shaders_dir, pipe.fullscreen_vert)) {
                fprintf(stderr, "thumb skip %s: %s\n", cat.items[i].id, gpu.last_error);
                rc = 1;
                continue;
            }
            fun_pipeline_clear_sim(&pipe);
            /* Warm up compute/fluid worlds to blossom nicely */
            int warm = (cat.items[i].pass_count > 0 || cat.items[i].agent_count > 0) ? 90 : 3;
            for (int f = 0; f < warm; ++f) {
                FunGlobalsUBO g;
                fill_globals(&g, W, H, 4.0f + f * (1.0f / 60.0f), 1.0f / 60.0f,
                             0.5f, 0.5f, 0.0f, 0.0f, &audio, &sys, &cat.items[i], &ctrl);
                fun_pipeline_render_world(&pipe, &gpu, &cat.items[i], &g, &audio, 1.0f, true, false);
            }
            fun_pipeline_finish_gpu_ms(&pipe);
            if (!fun_pipeline_readback_rgba_checked(&pipe, rgba, rgba_cap)) {
                rc = 1;
                fun_world_gpu_destroy(&gpu);
                continue;
            }
            snprintf(tmpp, sizeof(tmpp), "%s/.%s.png.tmp.%d", tdir, cat.items[i].id, (int)getpid());
            if (fun_png_write_rgba(tmpp, W, H, rgba, true) && rename(tmpp, outp) == 0) {
                printf("thumb %s -> %s (%.2f ms GPU)\n", cat.items[i].id, outp, pipe.last_gpu_ms);
            } else {
                unlink(tmpp);
                rc = 1;
            }
            fun_world_gpu_destroy(&gpu);
        }
    } else if (a->export_mp4[0]) {
        const char *wid = a->world_id[0] ? a->world_id : cat.items[0].id;
        int wi = fun_world_find(&cat, wid);
        if (wi < 0) { fprintf(stderr, "lull-stage: unknown world '%s'\n", wid); rc = 1; goto done; }
        int efps = a->export_fps;
        if (efps < 1 || efps > 240) efps = 60;
        double esec = isfinite(a->export_seconds) ? (double)a->export_seconds : 15.0;
        if (esec < 0.05) esec = 0.05;
        if (esec > 3600.0) esec = 3600.0;
        int total_frames = (int)llround(esec * (double)efps);
        if (total_frames < 1) total_frames = 1;
        FunWorldGPU gpu;
        memset(&gpu, 0, sizeof(gpu));
        if (!fun_world_gpu_load(&gpu, &cat.items[wi], wi, a->shaders_dir, pipe.fullscreen_vert)) {
            fprintf(stderr, "lull-stage: load error: %s\n", gpu.last_error);
            rc = 1; goto done;
        }
        fun_pipeline_clear_sim(&pipe);
        FunVideoPipe *vp = fun_video_pipe_open(a->export_mp4, W, H, efps);
        if (!vp) { fprintf(stderr, "lull-stage: failed to open ffmpeg pipe for %s\n", a->export_mp4); rc = 1; fun_world_gpu_destroy(&gpu); goto done; }
        float dt = 1.0f / (float)efps;
        for (int f = 0; f < total_frames; ++f) {
            FunGlobalsUBO g;
            fill_globals(&g, W, H, f * dt, dt, 0.5f, 0.5f, 0.0f, 0.0f, &audio, &sys, &cat.items[wi], &ctrl);
            fun_pipeline_render_world(&pipe, &gpu, &cat.items[wi], &g, &audio, 1.0f, true, false);
            fun_pipeline_finish_gpu_ms(&pipe);
            if (!fun_pipeline_readback_rgba_checked(&pipe, rgba, rgba_cap) ||
                !fun_video_pipe_write_frame(vp, rgba)) {
                rc = 1;
                break;
            }
        }
        if (!fun_video_pipe_close(vp)) rc = 1;
        fun_world_gpu_destroy(&gpu);
        if (rc != 0) {
            unlink(a->export_mp4);
            fprintf(stderr, "lull-stage: mp4 export failed for %s\n", a->export_mp4);
        } else {
            printf("exported %s (%dx%d @ %dfps, %d frames, video-only/silent, %.2f ms GPU)\n",
                   a->export_mp4, W, H, efps, total_frames, pipe.last_gpu_ms);
        }
    } else if (a->export_png[0]) {
        const char *wid = a->world_id[0] ? a->world_id : cat.items[0].id;
        int wi = fun_world_find(&cat, wid);
        if (wi < 0) { fprintf(stderr, "lull-stage: unknown world '%s'\n", wid); rc = 1; goto done; }
        FunWorldGPU gpu;
        memset(&gpu, 0, sizeof(gpu));
        if (!fun_world_gpu_load(&gpu, &cat.items[wi], wi, a->shaders_dir, pipe.fullscreen_vert)) {
            fprintf(stderr, "lull-stage: load error: %s\n", gpu.last_error);
            rc = 1; goto done;
        }
        fun_pipeline_clear_sim(&pipe);
        int warm = (cat.items[wi].pass_count > 0 || cat.items[wi].agent_count > 0) ? 120 : 4;
        float dt = 1.0f / 60.0f;
        for (int f = 0; f < warm; ++f) {
            float t = a->export_time - (warm - 1 - f) * dt;
            if (t < 0.0f) t = f * dt;
            FunGlobalsUBO g;
            fill_globals(&g, W, H, t, dt, 0.5f, 0.5f, 0.0f, 0.0f, &audio, &sys, &cat.items[wi], &ctrl);
            fun_pipeline_render_world(&pipe, &gpu, &cat.items[wi], &g, &audio, 1.0f, true, hud != NULL);
        }
        if (hud) {
            for (int k = 0; k < 20; ++k) {
                fun_hud_render(hud, &pipe, &cat, wi, &gpu, &sys, &audio, &ctrl, 0.1, 60.0);
            }
        }
        fun_pipeline_finish_gpu_ms(&pipe);
        if (!fun_pipeline_readback_rgba_checked(&pipe, rgba, rgba_cap) ||
            !fun_png_write_rgba(a->export_png, W, H, rgba, true)) {
            unlink(a->export_png);
            fprintf(stderr, "lull-stage: png export failed for %s\n", a->export_png);
            rc = 1;
        } else {
            printf("exported %s (%dx%d, %.2f ms GPU)\n", a->export_png, W, H, pipe.last_gpu_ms);
        }
        fun_world_gpu_destroy(&gpu);
    } else if (a->capture_world[0]) {
        int wi = fun_world_find(&cat, a->capture_world);
        if (wi < 0) { fprintf(stderr, "lull-stage: unknown world '%s'\n", a->capture_world); rc = 1; goto done; }
        mkdir_p(a->capture_out_dir[0] ? a->capture_out_dir : ".");
        FunWorldGPU gpu;
        memset(&gpu, 0, sizeof(gpu));
        if (!fun_world_gpu_load(&gpu, &cat.items[wi], wi, a->shaders_dir, pipe.fullscreen_vert)) {
            fprintf(stderr, "lull-stage: load error: %s\n", gpu.last_error);
            rc = 1; goto done;
        }
        fun_pipeline_clear_sim(&pipe);
        float times[16];
        int ntimes = 0;
        char tcopy[256];
        snprintf(tcopy, sizeof(tcopy), "%s", a->capture_times[0] ? a->capture_times : "2,10");
        char *sp = NULL;
        for (char *tok = strtok_r(tcopy, ",", &sp); tok && ntimes < 16; tok = strtok_r(NULL, ",", &sp)) {
            double tv = strtod(tok, NULL);
            if (!isfinite(tv) || tv < 0.0) tv = 0.0;
            if (tv > 3600.0) tv = 3600.0;
            times[ntimes++] = (float)tv;
        }
        float cur_t = 0.0f;
        float dt = 1.0f / 60.0f;
        bool is_sim = (cat.items[wi].pass_count > 0 || cat.items[wi].agent_count > 0);
        for (int ti = 0; ti < ntimes; ++ti) {
            float target_t = times[ti];
            if (is_sim) {
                double raw_steps = round((double)(target_t - cur_t) * 60.0);
                if (!isfinite(raw_steps) || raw_steps < 1.0) raw_steps = 1.0;
                if (raw_steps > 900.0) raw_steps = 900.0;
                int steps = (int)raw_steps;
                for (int s = 0; s < steps; ++s) {
                    cur_t += dt;
                    FunGlobalsUBO g;
                    fill_globals(&g, W, H, cur_t, dt, 0.5f, 0.5f, 0.0f, 0.0f, &audio, &sys, &cat.items[wi], &ctrl);
                    fun_pipeline_render_world(&pipe, &gpu, &cat.items[wi], &g, &audio, 1.0f, true, hud != NULL);
                }
            } else {
                for (int s = 0; s < 3; ++s) {
                    FunGlobalsUBO g;
                    fill_globals(&g, W, H, target_t + s * dt, dt, 0.5f, 0.5f, 0.0f, 0.0f, &audio, &sys, &cat.items[wi], &ctrl);
                    fun_pipeline_render_world(&pipe, &gpu, &cat.items[wi], &g, &audio, 1.0f, true, hud != NULL);
                }
                cur_t = target_t;
            }
            if (hud) {
                for (int k = 0; k < 25; ++k) {
                    fun_hud_render(hud, &pipe, &cat, wi, &gpu, &sys, &audio, &ctrl, 0.1, 60.0);
                }
            }
            fun_pipeline_finish_gpu_ms(&pipe);
            fun_pipeline_readback_rgba_checked(&pipe, rgba, rgba_cap);
            char outp[640];
            snprintf(outp, sizeof(outp), "%s/%s_t%.0f.png",
                     a->capture_out_dir[0] ? a->capture_out_dir : ".",
                     cat.items[wi].id, target_t);
            fun_png_write_rgba(outp, W, H, rgba, true);
            printf("captured %s (%dx%d, %.2f ms GPU)\n", outp, W, H, pipe.last_gpu_ms);
        }
        fun_world_gpu_destroy(&gpu);
    }

done:
    free(rgba);
    if (hud) fun_hud_destroy(hud);
    fun_pipeline_destroy(&pipe);
    headless_egl_destroy(&egl);
    return rc;
}

static void ambient_sig_handler(int sig) {
    (void)sig;
    atomic_store(&g_quit, 1);
}

static void reply_ambient_status(int cfd, bool ok, FunAudioEngine *audio,
                                 bool enabled, FunSoundPreset preset, float vol,
                                 FunSoundPreset layer2, float layer2_vol) {
    char buf[512];
    snprintf(buf, sizeof buf,
             "{\"ok\":%s,\"mode\":\"ambient\",\"sound\":%s,\"preset\":\"%s\","
             "\"layer2\":\"%s\",\"layer2_volume\":%.2f,\"volume\":%.2f,\"ducked\":%s}",
             ok ? "true" : "false",
             enabled ? "true" : "false",
             fun_audio_preset_name(preset),
             layer2 == FUN_SOUND_NONE ? "none" : fun_audio_preset_name(layer2),
             layer2_vol,
             vol,
             (audio && fun_audio_is_ducked(audio)) ? "true" : "false");
    fun_ipc_reply(cfd, buf);
}

int run_ambient_daemon(const AppArgs *a) {
    signal(SIGINT, ambient_sig_handler);
    signal(SIGTERM, ambient_sig_handler);
    signal(SIGPIPE, SIG_IGN);

    AppArgs cfg = *a;
    cfg.sound_enabled = true; /* Ambient playback is on for a fresh profile. */
    load_studio_toml(&cfg);

    unsigned startup_changes = 0;
    if (a->has_sound_enabled || a->has_sound_preset || a->has_sound_layer2) {
        cfg.sound_enabled = !a->has_sound_enabled || a->sound_enabled;
        startup_changes |= STUDIO_SOUND_ENABLED;
    }
    bool sound_on = cfg.sound_enabled;

    const char *preset_name = a->has_sound_preset ? a->sound_preset : cfg.sound_preset;
    FunSoundPreset preset = fun_audio_preset_from_name(preset_name);
    if (preset == FUN_SOUND_NONE) preset = FUN_SOUND_VINYL_JAZZ;
    if (a->has_sound_preset) {
        snprintf(cfg.sound_preset, sizeof cfg.sound_preset, "%s",
                 strcmp(preset_name, "auto") == 0 ? "auto" : fun_audio_preset_name(preset));
        startup_changes |= STUDIO_SOUND_PRESET;
    }

    float vol = a->has_sound_volume ? a->sound_volume : cfg.sound_volume;
    if (!isfinite(vol) || vol < 0.0f) vol = 0.45f;
    if (vol > 1.0f) vol = 1.0f;
    cfg.sound_volume = vol;
    if (a->has_sound_volume) startup_changes |= STUDIO_SOUND_VOLUME;

    FunSoundPreset layer2 = fun_audio_preset_from_name(
        a->has_sound_layer2 ? a->sound_layer2 : cfg.sound_layer2);
    if (a->has_sound_layer2) {
        snprintf(cfg.sound_layer2, sizeof cfg.sound_layer2, "%s", fun_audio_preset_name(layer2));
        startup_changes |= STUDIO_SOUND_LAYER2;
    }
    float layer2_vol = a->has_sound_layer2_volume ? a->sound_layer2_volume : cfg.sound_layer2_volume;
    if (!isfinite(layer2_vol) || layer2_vol < 0.0f) layer2_vol = 0.35f;
    if (layer2_vol > 1.0f) layer2_vol = 1.0f;
    cfg.sound_layer2_volume = layer2_vol;
    if (a->has_sound_layer2_volume) startup_changes |= STUDIO_SOUND_LAYER2_VOLUME;

    FunAudioEngine *audio = fun_audio_create(false, true);
    if (!audio) {
        fprintf(stderr, "lull-stage --ambient: failed to initialize audio engine\n");
        return 1;
    }
    fun_audio_set_soundscape(audio, preset, vol, sound_on);
    fun_audio_set_layer2(audio, layer2, layer2_vol);

    FunLiveState sys;
    fun_sys_init(&sys, cfg.lat, cfg.lon);

    FunIPCServer *ipc = fun_ipc_create("lull-ambient.sock");
    if (!ipc) {
        fprintf(stderr, "lull-stage --ambient: failed to bind lull-ambient.sock\n");
        fun_audio_destroy(audio);
        return 1;
    }

    if (startup_changes && !save_studio_sound_toml(&cfg, startup_changes))
        fprintf(stderr, "lull-stage --ambient: failed to save studio.toml\n");

    double t0 = mono_now();
    struct timespec ts = { .tv_sec = 0, .tv_nsec = 50000000L }; /* 50 ms */
    while (!atomic_load(&g_quit)) {
        double elapsed = mono_now() - t0;
        fun_sys_update(&sys, elapsed, cfg.lat, cfg.lon);
        fun_audio_set_external_duck(audio, sys.media_playing);
        fun_audio_set_weather(audio,
                              sys.weather_valid ? sys.weather_precip : 0.0f,
                              sys.weather_valid ? fminf(1.0f, sys.weather_wind_kmh / 50.0f) : 0.0f);

        char cmd[256];
        int cfd = -1;
        while (fun_ipc_poll(ipc, cmd, sizeof cmd, &cfd)) {
            char arg1[64] = {0}, arg2[64] = {0};
            unsigned changed = 0;
            if (strcmp(cmd, "status") == 0) {
                reply_ambient_status(cfd, true, audio, sound_on, preset, vol, layer2, layer2_vol);
                continue;
            }
            if (strcmp(cmd, "quit") == 0) {
                atomic_store(&g_quit, 1);
                fun_ipc_reply(cfd, "{\"ok\":true,\"quit\":true}");
                continue;
            }
            AppArgs next = cfg;
            if (strcmp(cmd, "reload") == 0) {
                load_studio_toml(&next);
            } else if (sscanf(cmd, "sound %63s", arg1) == 1) {
                if (strcmp(arg1, "on") == 0) next.sound_enabled = true;
                else if (strcmp(arg1, "off") == 0) next.sound_enabled = false;
                else if (strcmp(arg1, "toggle") == 0) next.sound_enabled = !sound_on;
                else { fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"invalid sound mode\"}"); continue; }
                changed = STUDIO_SOUND_ENABLED;
            } else if (sscanf(cmd, "preset %63s", arg1) == 1) {
                FunSoundPreset p = fun_audio_preset_from_name(arg1);
                bool auto_preset = strcmp(arg1, "auto") == 0;
                if (!auto_preset && p == FUN_SOUND_NONE) {
                    fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown preset\"}");
                    continue;
                }
                snprintf(next.sound_preset, sizeof next.sound_preset, "%s",
                         auto_preset ? "auto" : fun_audio_preset_name(p));
                changed = STUDIO_SOUND_PRESET;
            } else if (sscanf(cmd, "layer2_volume %63s", arg1) == 1) {
                next.sound_layer2_volume = fminf(1.0f, fmaxf(0.0f, (float)atof(arg1)));
                changed = STUDIO_SOUND_LAYER2_VOLUME;
            } else if (sscanf(cmd, "layer2 %63s %63s", arg1, arg2) >= 1) {
                FunSoundPreset p = fun_audio_preset_from_name(arg1);
                if (p == FUN_SOUND_NONE && strcmp(arg1, "off") != 0 && strcmp(arg1, "none") != 0) {
                    fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown layer2 preset\"}");
                    continue;
                }
                snprintf(next.sound_layer2, sizeof next.sound_layer2, "%s", fun_audio_preset_name(p));
                changed = STUDIO_SOUND_LAYER2;
                if (arg2[0]) {
                    next.sound_layer2_volume = fminf(1.0f, fmaxf(0.0f, (float)atof(arg2)));
                    changed |= STUDIO_SOUND_LAYER2_VOLUME;
                }
            } else if (sscanf(cmd, "volume %63s", arg1) == 1) {
                next.sound_volume = fminf(1.0f, fmaxf(0.0f, (float)atof(arg1)));
                changed = STUDIO_SOUND_VOLUME;
            } else {
                fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown command\"}");
                continue;
            }

            if (changed && !save_studio_sound_toml(&next, changed)) {
                fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"failed to save studio.toml\"}");
                continue;
            }
            cfg = next;
            sound_on = cfg.sound_enabled;
            preset = fun_audio_preset_from_name(cfg.sound_preset);
            if (preset == FUN_SOUND_NONE) preset = FUN_SOUND_VINYL_JAZZ;
            vol = cfg.sound_volume;
            layer2 = fun_audio_preset_from_name(cfg.sound_layer2);
            layer2_vol = cfg.sound_layer2_volume;
            fun_audio_set_soundscape(audio, preset, vol, sound_on);
            fun_audio_set_layer2(audio, layer2, layer2_vol);
            reply_ambient_status(cfd, true, audio, sound_on, preset, vol, layer2, layer2_vol);
        }
        nanosleep(&ts, NULL);
    }

    fun_ipc_destroy(ipc);
    fun_audio_destroy(audio);
    return 0;
}

/* =========================================================================
   LIVE INTERACTIVE / SCREENSAVER SDL2 + OPENGL LOOP
   ========================================================================= */
