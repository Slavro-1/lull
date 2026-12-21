#define _GNU_SOURCE
#include "stage_internal.h"
#include "config_io.h"
#include "headless.h"
#include "ipc.h"
#include "platform_x11.h"
#include "platform_wayland.h"
#include <sysexits.h>
#include <EGL/egl.h>
#include <cairo.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/extensions/shape.h>
#include <X11/extensions/Xrandr.h>
#include <dirent.h>
#include <fcntl.h>
#include <libgen.h>
#include <errno.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "audio.h"
#include "gl_loader.h"
#include "hud_ui.h"
#include "pipeline.h"
#include "png_io.h"
#include "system_info.h"

#ifndef LULL_VERSION
#define LULL_VERSION "1.1.1"
#endif

_Atomic int g_quit = 0;
static void on_sig(int sig) { (void)sig; atomic_store(&g_quit, 1); }

void fill_globals(FunGlobalsUBO *g, int w, int h, float elapsed, float dt,
                         float mx, float my, float px, float py,
                         const FunAudioSnapshot *audio, const FunLiveState *sys,
                         const FunWorldMeta *meta, const FunStudioControls *ctrl) {
    memset(g, 0, sizeof(*g));
    g->res_time[0] = (float)w;
    g->res_time[1] = (float)h;
    g->res_time[2] = elapsed;
    g->res_time[3] = dt;

    g->mouse[0] = mx;
    g->mouse[1] = my;
    g->mouse[2] = px;
    g->mouse[3] = py;

    if (audio) {
        g->audio[0] = audio->bass;
        g->audio[1] = audio->mid;
        g->audio[2] = audio->treble;
        g->audio[3] = audio->beat;
        g->audio_meta[0] = audio->energy;
        g->audio_meta[1] = audio->active;
    }
    g->audio_meta[2] = ctrl ? ctrl->audio_gain : 1.0f;
    g->audio_meta[3] = ctrl ? ctrl->speed : 1.0f;

    g->clock_meta[0] = ctrl && ctrl->clock_mode == FUN_CLOCK_MODE_BUILTIN ? 1.0f
                     : ctrl && ctrl->clock_mode == FUN_CLOCK_MODE_CLASSIC ? 2.0f : 0.0f;

    if (sys) {
        g->date[0] = sys->year;
        g->date[1] = sys->month;
        g->date[2] = sys->day;
        g->date[3] = sys->weekday;
        g->clock_meta[1] = sys->hour >= 12;
        g->clock_meta[2] = ctrl && ctrl->clock_24h;
        g->clock_meta[3] = ctrl && ctrl->clock_subtle;
        int clk_hr = sys->hour;
        if (!ctrl || !ctrl->clock_24h) {
            clk_hr = clk_hr % 12;
            if (clk_hr == 0) clk_hr = 12;
        }
        g->clock[0] = (float)clk_hr;
        g->clock[1] = (float)sys->minute;
        g->clock[2] = (float)sys->second;
        g->clock[3] = sys->day_fraction;
        g->astro[0] = (ctrl && ctrl->sun_override) ? ctrl->sun_override_val : sys->sun_elevation;
        g->astro[1] = sys->moon_phase;
        g->astro[2] = sys->sidereal_rad;
        g->astro[3] = (float)sys->weather_kind;
        g->weather[0] = sys->weather_precip;
        g->weather[1] = fminf(1.0f, sys->weather_wind_kmh / 45.0f);
        g->weather[2] = sys->weather_temp_c;
        g->weather[3] = sys->weather_valid ? 1.0f : 0.0f;
        /* Live ambient dynamics: stillness bloom, astronomical lunar tide, season, night depth */
        float sun_eff = g->astro[0];
        float nd = fmaxf(0.0f, fminf(1.0f, (0.08f - sun_eff) / 0.30f));
        g->life[0] = fmaxf(0.0f, fminf(1.0f, elapsed / 480.0f));
        g->life[1] = sys->lunar_tide;
        g->life[2] = sys->season_frac;
        g->life[3] = nd * nd * (3.0f - 2.0f * nd);
        g->cosmos[0] = sys->kp_norm;
        g->cosmos[1] = sys->solar_bz;
        g->cosmos[2] = sys->iss_prox;
        g->cosmos[3] = sys->meteor_peak;
    }

    if (meta) {
        for (int i = 0; i < meta->param_count && i < 4; ++i) g->param0[i] = meta->params[i].value;
        for (int i = 4; i < meta->param_count && i < 8; ++i) g->param1[i - 4] = meta->params[i].value;
    }
}

double mono_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void resolve_default_dirs(AppArgs *a, const char *argv0) {
    char exe[512] = {0};
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0) snprintf(exe, sizeof(exe), "%s", argv0 ? argv0 : ".");
    char tmp1[512], tmp2[512];
    snprintf(tmp1, sizeof(tmp1), "%s", exe);
    char *bin_dir = dirname(tmp1);             /* .../engine/bin */
    snprintf(tmp2, sizeof(tmp2), "%s", bin_dir);
    char *eng_dir = dirname(tmp2);             /* .../engine */
    char tmp3[512];
    snprintf(tmp3, sizeof(tmp3), "%s", eng_dir);
    char *repo_dir = dirname(tmp3);            /* ... (repo root) */

    snprintf(a->shaders_dir, sizeof(a->shaders_dir), "%s/shaders", eng_dir);
    snprintf(a->theme_path, sizeof(a->theme_path), "%s/ui_theme.toml", eng_dir);
    snprintf(a->worlds_dir, sizeof(a->worlds_dir), "%s/worlds", repo_dir);
}

static void default_args(AppArgs *a) {
    memset(a, 0, sizeof(*a));
    snprintf(a->order, sizeof(a->order), "random");
    strcpy(a->clock_mode, "builtin");
    a->show_clock = true;
    a->show_media = true;
    a->show_weather = false;
    a->weather_enabled = false;
    snprintf(a->clock_style, sizeof(a->clock_style), "auto");
    a->clock_24h = false;
    snprintf(a->clock_pos, sizeof(a->clock_pos), "auto");
    a->clock_subtle = false;
    snprintf(a->media_mode, sizeof(a->media_mode), "playing");
    snprintf(a->amber_mode, sizeof(a->amber_mode), "auto");
    a->vinyl_mood = true;
    a->touch_canvas = true;
    a->day_arc = false;
    a->playlist[0] = '\0';
    snprintf(a->playlist, sizeof(a->playlist), "all");
    a->pair_world[0] = '\0';
    a->wallpaper_active = false;
    a->quiet_rpm_ceiling = 0;
    a->battery_auto_eco = true;
    a->terrarium_memory = true;
    a->ambilight_enabled = false;
    a->room_light_auto = true;
    a->ui_clicks = false;
    a->pair_luma_bal = 1.0f;
    snprintf(a->pacing, sizeof(a->pacing), "whisper");
    snprintf(a->sound_preset, sizeof(a->sound_preset), "auto");
    a->sound_layer2[0] = '\0';
    a->sound_layer2_volume = 0.35f;
    snprintf(a->multi_monitor, sizeof(a->multi_monitor), "mirror");
    a->sound_volume = 0.45f;
    a->bloom_mul = 1.0f;
    a->audio_gain = 1.0f;
    a->fps_cap = 0; /* 0 = auto 144Hz-harmonic Whisper pacing */
    a->eco_fps = 36;
    a->minutes = 10.0f;
    a->export_w = 1920;
    a->export_h = 1080;
    a->export_fps = 60;
    a->export_seconds = 15.0f;
    a->export_time = 6.0f;
}

static bool valid_order(const char *order) {
    return !strcmp(order, "random") || !strcmp(order, "sequential") || !strcmp(order, "day_arc");
}

static bool parse_args(int argc, char **argv, AppArgs *a) {
    default_args(a);
    resolve_default_dirs(a, argv[0]);
    bool help = false, version = false;
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        bool has_value = i + 1 < argc && strncmp(argv[i + 1], "--", 2) != 0
                      && strcmp(argv[i + 1], "-h") != 0 && strcmp(argv[i + 1], "-V") != 0;
        if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
            help = true;
        } else if (strcmp(arg, "-V") == 0 || strcmp(arg, "--version") == 0) {
            version = true;
        } else if (strcmp(arg, "--worlds-dir") == 0 && has_value) {
            snprintf(a->worlds_dir, sizeof(a->worlds_dir), "%s", argv[++i]);
        } else if (strcmp(arg, "--shaders-dir") == 0 && has_value) {
            snprintf(a->shaders_dir, sizeof(a->shaders_dir), "%s", argv[++i]);
        } else if ((strcmp(arg, "--world") == 0 || strcmp(arg, "--scene") == 0) && has_value) {
            snprintf(a->world_id, sizeof(a->world_id), "%s", argv[++i]);
        } else if (strcmp(arg, "--saver") == 0) {
            a->saver_mode = true;
        } else if (strcmp(arg, "--wallpaper") == 0) {
            a->wallpaper_mode = true;
        } else if (strcmp(arg, "--ambient") == 0) {
            a->ambient_mode = true;
        } else if (strcmp(arg, "--studio") == 0 || strcmp(arg, "--gallery") == 0) {
            a->studio_open = true;
            if (strcmp(arg, "--gallery") == 0) a->with_gallery = true;
        } else if (strcmp(arg, "--tour") == 0) {
            a->with_tour = true;
            a->no_tour = false;
        } else if (strcmp(arg, "--no-tour") == 0) {
            a->no_tour = true;
            a->with_tour = false;
        } else if (strcmp(arg, "--windowed") == 0) {
            a->windowed = true;
        } else if (strcmp(arg, "--list") == 0) {
            a->list_only = true;
        } else if (strcmp(arg, "--probe-wallpaper") == 0) {
            a->probe_wallpaper = true;
        } else if (strcmp(arg, "--gen-thumbs") == 0) {
            a->gen_thumbs = true;
        } else if (strcmp(arg, "--force-thumbs") == 0) {
            a->force_thumbs = true;
        } else if (strcmp(arg, "--with-gallery") == 0) {
            a->with_gallery = true;
        } else if (strcmp(arg, "--with-palette") == 0) {
            a->with_palette = true;
        } else if (strcmp(arg, "--with-placard") == 0) {
            a->with_placard = true;
        } else if (strcmp(arg, "--with-lab") == 0) {
            a->with_lab = true;
        } else if (strcmp(arg, "--overlay-tab") == 0 || strcmp(arg, "--look-tab") == 0) {
            a->init_tab = 1;
        } else if (strcmp(arg, "--settings-tab") == 0 || strcmp(arg, "--system-tab") == 0) {
            a->init_tab = 2;
        } else if (strcmp(arg, "--amber-mode") == 0 && has_value) {
            snprintf(a->amber_mode, sizeof(a->amber_mode), "%s", argv[++i]); a->has_amber_mode = true;
        } else if (strcmp(arg, "--no-vinyl-mood") == 0) {
            a->vinyl_mood = false; a->has_vinyl_mood = true;
        } else if (strcmp(arg, "--no-touch-canvas") == 0) {
            a->touch_canvas = false; a->has_touch_canvas = true;
        } else if (strcmp(arg, "--day-arc") == 0) {
            a->day_arc = true; a->has_day_arc = true;
        } else if (strcmp(arg, "--playlist") == 0 && has_value) {
            snprintf(a->playlist, sizeof(a->playlist), "%s", argv[++i]); a->has_playlist = true;
        } else if (strcmp(arg, "--pair-world") == 0 && has_value) {
            snprintf(a->pair_world, sizeof(a->pair_world), "%s", argv[++i]); a->has_pair_world = true;
        } else if (strcmp(arg, "--wallpaper-active") == 0) {
            a->wallpaper_active = true;
        } else if (strcmp(arg, "--quiet-rpm") == 0 && has_value) {
            a->quiet_rpm_ceiling = atoi(argv[++i]); a->has_quiet_rpm = true;
        } else if (strcmp(arg, "--no-battery-eco") == 0) {
            a->battery_auto_eco = false; a->has_battery_eco = true;
        } else if (strcmp(arg, "--no-terrarium") == 0) {
            a->terrarium_memory = false; a->has_terrarium = true;
        } else if (strcmp(arg, "--ambilight") == 0) {
            a->ambilight_enabled = true; a->has_ambilight = true;
        } else if (strcmp(arg, "--no-room-light") == 0) {
            a->room_light_auto = false; a->has_room_light = true;
        } else if (strcmp(arg, "--ui-clicks") == 0) {
            a->ui_clicks = true; a->has_ui_clicks = true;
        } else if (strcmp(arg, "--pair-luma") == 0 && has_value) {
            a->pair_luma_bal = (float)atof(argv[++i]); a->has_pair_luma = true;
        } else if (strcmp(arg, "--clock-mode") == 0 && has_value) {
            const char *mode = argv[++i];
            if (strcmp(mode, fun_clock_mode_name(fun_clock_mode_parse(mode)))) return false;
            strcpy(a->clock_mode, mode);
            a->has_clock_mode = true;
        } else if (strcmp(arg, "--clock") == 0) {
            a->show_clock = true; a->clock_set = true;
        } else if (strcmp(arg, "--no-clock") == 0) {
            a->show_clock = false; a->clock_set = true;
        } else if (strcmp(arg, "--clock-12h") == 0) {
            a->clock_24h = false; a->has_clock_24h = true;
        } else if (strcmp(arg, "--clock-24h") == 0) {
            a->clock_24h = true; a->has_clock_24h = true;
        } else if (strcmp(arg, "--clock-pos") == 0 && has_value) {
            snprintf(a->clock_pos, sizeof(a->clock_pos), "%s", argv[++i]); a->has_clock_pos = true;
        } else if (strcmp(arg, "--clock-subtle") == 0) {
            a->clock_subtle = true; a->has_clock_subtle = true;
        } else if (strcmp(arg, "--media-mode") == 0 && has_value) {
            snprintf(a->media_mode, sizeof(a->media_mode), "%s", argv[++i]);
            a->show_media = (strcmp(a->media_mode, "off") != 0);
            a->has_media_mode = true;
        } else if (strcmp(arg, "--pacing") == 0 && has_value) {
            snprintf(a->pacing, sizeof(a->pacing), "%s", argv[++i]); a->has_pacing = true;
        } else if (strcmp(arg, "--favorites") == 0 && has_value) {
            snprintf(a->favorites, sizeof(a->favorites), "%s", argv[++i]); a->has_favorites = true;
        } else if (strcmp(arg, "--no-media") == 0) {
            a->show_media = false;
            snprintf(a->media_mode, sizeof(a->media_mode), "off");
            a->has_media_mode = true;
        } else if (strcmp(arg, "--no-weather") == 0) {
            a->show_weather = false;
            a->weather_enabled = false;
            a->has_weather = true;
        } else if (strcmp(arg, "--sound") == 0) {
            a->sound_enabled = true; a->has_sound_enabled = true;
        } else if (strcmp(arg, "--no-sound") == 0) {
            a->sound_enabled = false; a->has_sound_enabled = true;
        } else if (strcmp(arg, "--audio-reactive") == 0) {
            a->audio_reactive = true; a->has_audio_reactive = true;
        } else if (strcmp(arg, "--no-audio-reactive") == 0) {
            a->audio_reactive = false; a->has_audio_reactive = true;
        } else if ((strcmp(arg, "--sound-preset") == 0 || strcmp(arg, "--preset") == 0) && has_value) {
            snprintf(a->sound_preset, sizeof(a->sound_preset), "%s", argv[++i]); a->has_sound_preset = true;
        } else if (strcmp(arg, "--layer2") == 0 && has_value) {
            snprintf(a->sound_layer2, sizeof(a->sound_layer2), "%s", argv[++i]); a->has_sound_layer2 = true;
        } else if (strcmp(arg, "--layer2-volume") == 0 && has_value) {
            a->sound_layer2_volume = (float)atof(argv[++i]); a->has_sound_layer2_volume = true;
        } else if ((strcmp(arg, "--sound-volume") == 0 || strcmp(arg, "--volume") == 0) && has_value) {
            a->sound_volume = (float)atof(argv[++i]); a->has_sound_volume = true;
        } else if (strcmp(arg, "--clock-style") == 0 && has_value) {
            snprintf(a->clock_style, sizeof(a->clock_style), "%s", argv[++i]); a->has_clock_style = true;
        } else if (strcmp(arg, "--bloom") == 0 && has_value) {
            a->bloom_mul = (float)atof(argv[++i]); a->has_bloom_mul = true;
        } else if (strcmp(arg, "--audio-gain") == 0 && has_value) {
            a->audio_gain = (float)atof(argv[++i]); a->has_audio_gain = true;
        } else if (strcmp(arg, "--eco-fps") == 0 && has_value) {
            a->eco_fps = atoi(argv[++i]);
        } else if (strcmp(arg, "--sleep-handoff") == 0 && has_value) {
            a->sleep_handoff_minutes = (float)atof(argv[++i]);
        } else if (strcmp(arg, "--multi-monitor") == 0 && has_value) {
            snprintf(a->multi_monitor, sizeof(a->multi_monitor), "%s", argv[++i]); a->has_multi_monitor = true;
        } else if (strcmp(arg, "--fps") == 0 && has_value) {
            a->fps_cap = atoi(argv[++i]);
            a->export_fps = a->fps_cap;
        } else if (strcmp(arg, "--minutes") == 0 && has_value) {
            a->minutes = (float)atof(argv[++i]); a->has_minutes = true;
        } else if (strcmp(arg, "--order") == 0 && has_value) {
            const char *order = argv[++i];
            if (!valid_order(order)) {
                fprintf(stderr, "lull-stage: invalid --order: %s\n", order);
                return false;
            }
            snprintf(a->order, sizeof(a->order), "%s", order);
            a->has_order = true;
        } else if (strcmp(arg, "--focus") == 0 && has_value) {
            a->focus_minutes = atoi(argv[++i]);
        } else if (strcmp(arg, "--sun") == 0 && has_value) {
            a->sun_override = true;
            a->sun_val = (float)atof(argv[++i]);
        } else if (strcmp(arg, "--lat") == 0 && has_value) {
            a->lat = atof(argv[++i]);
        } else if (strcmp(arg, "--lon") == 0 && has_value) {
            a->lon = atof(argv[++i]);
        } else if (strcmp(arg, "--headless-capture") == 0 && has_value) {
            snprintf(a->capture_world, sizeof(a->capture_world), "%s", argv[++i]);
        } else if (strcmp(arg, "--times") == 0 && has_value) {
            snprintf(a->capture_times, sizeof(a->capture_times), "%s", argv[++i]);
        } else if (strcmp(arg, "--out") == 0 && has_value) {
            snprintf(a->capture_out_dir, sizeof(a->capture_out_dir), "%s", argv[++i]);
        } else if (strcmp(arg, "--export-png") == 0 && has_value) {
            snprintf(a->export_png, sizeof(a->export_png), "%s", argv[++i]);
        } else if (strcmp(arg, "--export-mp4") == 0 && has_value) {
            snprintf(a->export_mp4, sizeof(a->export_mp4), "%s", argv[++i]);
        } else if (strcmp(arg, "--width") == 0 && has_value) {
            a->export_w = atoi(argv[++i]);
        } else if (strcmp(arg, "--height") == 0 && has_value) {
            a->export_h = atoi(argv[++i]);
        } else if (strcmp(arg, "--res") == 0 && has_value) {
            int rw = 0, rh = 0;
            if (sscanf(argv[++i], "%dx%d", &rw, &rh) == 2 && rw >= 64 && rh >= 64) {
                a->export_w = rw;
                a->export_h = rh;
            }
        } else if (strcmp(arg, "--seconds") == 0 && has_value) {
            a->export_seconds = (float)atof(argv[++i]);
        } else if (strcmp(arg, "--time") == 0 && has_value) {
            a->export_time = (float)atof(argv[++i]);
        } else if (strncmp(arg, "--", 2) == 0) {
            fprintf(stderr, "lull-stage: unknown option or missing value: %s (see --help)\n", arg);
            return false;
        }
    }
    if (help) {
        puts("Usage: lull-stage [options]\n"
             "  -h, --help                    Show this help\n"
             "  -V, --version                 Show the engine version\n"
             "  --list                        List available worlds\n"
             "  --world ID, --scene ID        Select a world\n"
             "  --windowed | --saver | --wallpaper\n"
             "  --studio, --gallery          Open Lull Studio\n"
             "  --clock-mode builtin|classic|off\n"
             "  --tour | --no-tour           Open or suppress the welcome tour\n"
             "  --order random|sequential|day_arc\n"
             "  --ambient [--preset NAME] [--layer2 NAME] [--sound | --no-sound]\n"
             "  --pacing silent|whisper|ultra  Set the frame pacing mode");
    }
    if (version) puts("lull-stage " LULL_VERSION);
    if (help || version) exit(0);

    if (!a->has_clock_mode && !a->show_clock) strcpy(a->clock_mode, "off");
    a->show_clock = strcmp(a->clock_mode, "off") != 0;
    if (a->fps_cap > 0 && a->fps_cap < 15) a->fps_cap = 60;
    return true;
}

static bool world_in_playlist(const FunWorldMeta *m, const char *playlist, int hour) {
    if (!m || !playlist || !*playlist || strcmp(playlist, "all") == 0) return true;
    const char *id = m->id;
    if (strcmp(playlist, "favorites") == 0) return m->favorite;
    if (strcmp(playlist, "day_arc") == 0) {
        if (hour >= 6 && hour < 12)
            return !strcmp(id, "sumi") || !strcmp(id, "counterform") || !strcmp(id, "cistern") ||
                   !strcmp(id, "greenhouse") || !strcmp(id, "carillon") || !strcmp(id, "coral");
        if (hour >= 12 && hour < 17)
            return !strcmp(id, "selvedge") || !strcmp(id, "pelagic") || !strcmp(id, "iris") ||
                   !strcmp(id, "prism") || !strcmp(id, "ferro") || !strcmp(id, "chladni");
        if (hour >= 17 && hour < 21)
            return !strcmp(id, "stratos") || !strcmp(id, "aerostat") || !strcmp(id, "alcove") ||
                   !strcmp(id, "calyx") || !strcmp(id, "yukimi") || !strcmp(id, "mycelium");
        return !strcmp(id, "observatory") || !strcmp(id, "cydippe") || !strcmp(id, "rainroom") ||
               !strcmp(id, "vesper") || !strcmp(id, "aurora") || !strcmp(id, "hifi");
    }
    if (strcmp(playlist, "deep_work") == 0)
        return !strcmp(id, "sumi") || !strcmp(id, "counterform") || !strcmp(id, "selvedge") ||
               !strcmp(id, "iris") || !strcmp(id, "cistern") || !strcmp(id, "alcove") || !strcmp(id, "hifi");
    if (strcmp(playlist, "late_night") == 0)
        return !strcmp(id, "rainroom") || !strcmp(id, "hifi") || !strcmp(id, "observatory") ||
               !strcmp(id, "alcove") || !strcmp(id, "vesper") || !strcmp(id, "cydippe") || !strcmp(id, "yukimi");
    if (strcmp(playlist, "calm_focus") == 0)
        return !strcmp(id, "pelagic") || !strcmp(id, "stratos") || !strcmp(id, "carillon") ||
               !strcmp(id, "greenhouse") || !strcmp(id, "aerostat") || !strcmp(id, "calyx") || !strcmp(id, "aurora");
    return true;
}

static const char *active_playlist(const FunStudioControls *ctrl) {
    return ctrl->day_arc ? "day_arc" : ctrl->playlist;
}

static int playlist_count(const FunWorldCatalog *cat, const FunStudioControls *ctrl, int hour) {
    int count = 0;
    const char *playlist = active_playlist(ctrl);
    for (int i = 0; i < cat->count; ++i)
        if (world_in_playlist(&cat->items[i], playlist, hour)) ++count;
    return count;
}

static int pick_next_world(const FunWorldCatalog *cat, int cur_idx,
                           const FunStudioControls *ctrl, int hour) {
    const char *playlist = active_playlist(ctrl);
    int candidates[FUN_MAX_WORLDS], day_candidates[FUN_MAX_WORLDS];
    int count = 0, day_count = 0;
    for (int step = 1; step <= cat->count; ++step) {
        int i = (cur_idx + step) % cat->count;
        if (i == cur_idx || !world_in_playlist(&cat->items[i], playlist, hour)) continue;
        candidates[count++] = i;
        if (world_in_playlist(&cat->items[i], "day_arc", hour)) day_candidates[day_count++] = i;
    }
    if (strcmp(ctrl->order, "day_arc") == 0 && day_count) return day_candidates[0];
    if (!count) return cur_idx;
    return strcmp(ctrl->order, "random") == 0 ? candidates[rand() % count] : candidates[0];
}

static bool set_rotation_minutes(FunStudioControls *ctrl, const char *value) {
    char *end;
    float minutes = strtof(value, &end);
    if (end == value || *end || !isfinite(minutes) || minutes < 0.0f || minutes > 1440.0f) return false;
    ctrl->rotate_minutes = minutes;
    return true;
}

/* Per-world saved slider persistence (~/.config/lull/world_params.toml) */
static void write_ambilight_grid(const float rgb[24], const char *world_id) {
    const char *rdir = getenv("XDG_RUNTIME_DIR");
    char path[384], tmpp[416];
    snprintf(path, sizeof path, "%s/lull-ambilight.json", (rdir && *rdir) ? rdir : "/tmp");
    snprintf(tmpp, sizeof tmpp, "%s.tmp.%d", path, (int)getpid());
    FILE *f = fopen(tmpp, "wb");
    if (!f) return;
    fprintf(f, "{\"world\":\"%s\",\"zones\":[", world_id ? world_id : "");
    for (int i = 0; i < 8; ++i) {
        fprintf(f, "%s[%.3f,%.3f,%.3f]", i ? "," : "", rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]);
    }
    fprintf(f, "]}\n");
    fclose(f);
    if (rename(tmpp, path) != 0) unlink(tmpp);
}

static bool fork_world_to_user_dir(const FunWorldMeta *src, char *out_id, size_t out_sz) {
    if (!src || !src->dir[0]) return false;
    char cfg[384], dst[512];
    if (!fun_sys_config_dir(cfg, sizeof cfg)) return false;
    snprintf(out_id, out_sz, "%s_remix", src->id);
    snprintf(dst, sizeof dst, "%s/worlds/%s", cfg, out_id);
    mkdir_p(dst);
    DIR *d = opendir(src->dir);
    if (!d) return false;
    struct dirent *ent;
    bool copied = false;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char sp[640], dp[640];
        snprintf(sp, sizeof sp, "%s/%s", src->dir, ent->d_name);
        snprintf(dp, sizeof dp, "%s/%s", dst, ent->d_name);
        struct stat st;
        if (stat(sp, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        FILE *in = fopen(sp, "rb");
        FILE *out = in ? fopen(dp, "wb") : NULL;
        if (in && out) {
            char buf[8192];
            size_t r;
            while ((r = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, r, out);
            copied = true;
        }
        if (in) fclose(in);
        if (out) fclose(out);
    }
    closedir(d);
    return copied;
}

/* Non-blocking KDE Plasma Live Wallpaper toggle with tracked PID for reaping */
static pid_t g_wallpaper_child = -1;

static void trigger_wallpaper_toggle(bool enable, const char *world_id) {
    if (g_wallpaper_child > 0) {
        waitpid(g_wallpaper_child, NULL, WNOHANG);
    }
    pid_t pid = fork();
    if (pid != 0) {
        if (pid > 0) g_wallpaper_child = pid;
        return;
    }
    int nullfd = open("/dev/null", O_RDWR);
    if (nullfd >= 0) { dup2(nullfd, 0); dup2(nullfd, 1); dup2(nullfd, 2); close(nullfd); }
    if (enable) {
        execlp("lull", "lull", "wallpaper", "apply", (world_id && *world_id) ? world_id : "aurora", (char *)NULL);
    } else {
        execlp("lull", "lull", "wallpaper", "restore", (char *)NULL);
    }
    _exit(127);
}

typedef struct ExportJob {
    pid_t  pid;
    int    err_fd;
    bool   is_mp4;
    double started_at;
    int    state; /* 0 = idle, 1 = running, 2 = done, 3 = failed */
    char   out_path[640];
    char   err_buf[512];
    size_t err_len;
    char   last_path[640];
    char   last_error[160];
} ExportJob;

static void format_display_path(const char *full, char *out, size_t cap) {
    const char *home = getenv("HOME");
    if (home && *home) {
        size_t hlen = strlen(home);
        if (strncmp(full, home, hlen) == 0 && full[hlen] == '/') {
            snprintf(out, cap, "~%s", full + hlen);
            return;
        }
    }
    snprintf(out, cap, "%s", full);
}

static void json_escape(const char *src, char *dst, size_t cap) {
    size_t j = 0;
    if (!cap) return;
    if (!src) { dst[0] = '\0'; return; }
    for (size_t i = 0; src[i] && j + 2 < cap; ++i) {
        unsigned char c = (unsigned char)src[i];
        if (c == '"' || c == '\\') {
            if (j + 3 >= cap) break;
            dst[j++] = '\\';
            dst[j++] = (char)c;
        } else if (c == '\n' || c == '\r' || c == '\t') {
            dst[j++] = ' ';
        } else if (c >= 32) {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

static void extract_first_error_line(const char *buf, char *out, size_t cap) {
    if (!buf || !*buf) { out[0] = '\0'; return; }
    const char *p = buf;
    while (*p == '\r' || *p == '\n' || *p == ' ' || *p == '\t') p++;
    size_t j = 0;
    while (*p && *p != '\r' && *p != '\n' && j + 1 < cap) out[j++] = *p++;
    out[j] = '\0';
}

static bool start_bg_export(ExportJob *job, const AppArgs *args, const char *world_id, bool is_mp4,
                            char *notice_out, size_t notice_cap) {
    if (!job || !args) return false;
    if (job->state == 1 && job->pid > 0) {
        if (notice_out && notice_cap > 0) {
            snprintf(notice_out, notice_cap, "Export already in progress…");
        }
        return false;
    }

    const char *custom_dir = getenv("LULL_EXPORT_DIR");
    char dir[512];
    if (custom_dir && *custom_dir) {
        snprintf(dir, sizeof dir, "%s", custom_dir);
    } else {
        const char *home = getenv("HOME");
        if (!home || !*home) home = "/tmp";
        snprintf(dir, sizeof dir, "%s/Pictures/lull", home);
    }
    mkdir_p(dir);
    if (access(dir, W_OK | X_OK) != 0) {
        job->state = 3;
        job->last_path[0] = '\0';
        snprintf(job->last_error, sizeof job->last_error, "output dir not writable: %s", strerror(errno));
        if (notice_out && notice_cap > 0) {
            snprintf(notice_out, notice_cap, "Export failed: %s", job->last_error);
        }
        return false;
    }

    char outp[640], ts[32];
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    strftime(ts, sizeof ts, "%Y%m%d_%H%M%S", &tm_now);
    const char *wid = (world_id && *world_id) ? world_id : "mycelium";
    snprintf(outp, sizeof outp, "%s/%s_%s.%s", dir, wid, ts, is_mp4 ? "mp4" : "png");

    char exe[512] = {0};
    ssize_t en = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (en <= 0) {
        job->state = 3;
        snprintf(job->last_error, sizeof job->last_error, "cannot resolve lull-stage binary");
        if (notice_out && notice_cap > 0) snprintf(notice_out, notice_cap, "Export failed: %s", job->last_error);
        return false;
    }
    exe[en] = '\0';

    int pfd[2] = {-1, -1};
    if (pipe(pfd) != 0) {
        job->state = 3;
        snprintf(job->last_error, sizeof job->last_error, "pipe failed: %s", strerror(errno));
        if (notice_out && notice_cap > 0) snprintf(notice_out, notice_cap, "Export failed: %s", job->last_error);
        return false;
    }
    fcntl(pfd[0], F_SETFD, FD_CLOEXEC);
    fcntl(pfd[1], F_SETFD, FD_CLOEXEC);
    int rfl = fcntl(pfd[0], F_GETFL, 0);
    if (rfl >= 0) fcntl(pfd[0], F_SETFL, rfl | O_NONBLOCK);

    pid_t pid = fork();
    if (pid < 0) {
        int e = errno;
        close(pfd[0]);
        close(pfd[1]);
        job->state = 3;
        snprintf(job->last_error, sizeof job->last_error, "fork failed: %s", strerror(e));
        if (notice_out && notice_cap > 0) snprintf(notice_out, notice_cap, "Export failed: %s", job->last_error);
        return false;
    }
    if (pid == 0) {
        close(pfd[0]);
        int nullfd = open("/dev/null", O_RDWR);
        if (nullfd >= 0) {
            dup2(nullfd, 0);
            dup2(nullfd, 1);
            close(nullfd);
        }
        dup2(pfd[1], 2);
        close(pfd[1]);
        if (is_mp4) {
            execl(exe, exe,
                  "--worlds-dir", args->worlds_dir,
                  "--shaders-dir", args->shaders_dir,
                  "--world", wid,
                  "--export-mp4", outp,
                  "--res", "1920x1080",
                  "--seconds", "15",
                  "--fps", "60",
                  (char *)NULL);
        } else {
            execl(exe, exe,
                  "--worlds-dir", args->worlds_dir,
                  "--shaders-dir", args->shaders_dir,
                  "--world", wid,
                  "--export-png", outp,
                  "--res", "3840x2160",
                  (char *)NULL);
        }
        fprintf(stderr, "exec failed: %s\n", strerror(errno));
        _exit(127);
    }

    close(pfd[1]);
    job->pid = pid;
    job->err_fd = pfd[0];
    job->is_mp4 = is_mp4;
    job->started_at = mono_now();
    job->state = 1;
    job->err_len = 0;
    job->err_buf[0] = '\0';
    job->last_error[0] = '\0';
    snprintf(job->out_path, sizeof job->out_path, "%s", outp);

    if (notice_out && notice_cap > 0) {
        char disp[120];
        format_display_path(outp, disp, sizeof disp);
        snprintf(notice_out, notice_cap, "%s %s…",
                 is_mp4 ? "Exporting 15s MP4 (silent) to" : "Exporting 4K PNG to", disp);
    }
    return true;
}

static bool poll_bg_export(ExportJob *job, char *notice_out, size_t notice_cap) {
    if (!job || job->state != 1 || job->pid <= 0) return false;
    if (job->err_fd >= 0) {
        while (job->err_len + 1 < sizeof job->err_buf) {
            ssize_t n = read(job->err_fd, job->err_buf + job->err_len, sizeof(job->err_buf) - 1 - job->err_len);
            if (n > 0) {
                job->err_len += (size_t)n;
                job->err_buf[job->err_len] = '\0';
            } else {
                break;
            }
        }
    }
    int st = 0;
    pid_t wr = waitpid(job->pid, &st, WNOHANG);
    if (wr <= 0) return false;

    /* Drain any trailing stderr bytes */
    if (job->err_fd >= 0) {
        while (job->err_len + 1 < sizeof job->err_buf) {
            ssize_t n = read(job->err_fd, job->err_buf + job->err_len, sizeof(job->err_buf) - 1 - job->err_len);
            if (n > 0) {
                job->err_len += (size_t)n;
                job->err_buf[job->err_len] = '\0';
            } else {
                break;
            }
        }
        close(job->err_fd);
        job->err_fd = -1;
    }
    job->pid = -1;

    struct stat fst;
    bool file_ok = (stat(job->out_path, &fst) == 0 && S_ISREG(fst.st_mode) && fst.st_size > 0);
    if (WIFEXITED(st) && WEXITSTATUS(st) == 0 && file_ok) {
        job->state = 2;
        snprintf(job->last_path, sizeof job->last_path, "%s", job->out_path);
        job->last_error[0] = '\0';
        if (notice_out && notice_cap > 0) {
            char disp[112];
            format_display_path(job->out_path, disp, sizeof disp);
            snprintf(notice_out, notice_cap, "%s %s",
                     job->is_mp4 ? "Saved MP4 (silent):" : "Saved 4K PNG:", disp);
        }
    } else {
        job->state = 3;
        job->last_path[0] = '\0';
        char reason[128] = {0};
        extract_first_error_line(job->err_buf, reason, sizeof reason);
        if (!reason[0]) {
            if (WIFEXITED(st) && WEXITSTATUS(st) != 0)
                snprintf(reason, sizeof reason, "exit status %d", WEXITSTATUS(st));
            else if (WIFSIGNALED(st))
                snprintf(reason, sizeof reason, "terminated by signal %d", WTERMSIG(st));
            else
                snprintf(reason, sizeof reason, "output file missing or empty");
        }
        snprintf(job->last_error, sizeof job->last_error, "%s", reason);
        if (!file_ok) unlink(job->out_path);
        if (notice_out && notice_cap > 0) {
            snprintf(notice_out, notice_cap, "Export failed: %s", job->last_error);
        }
    }
    return true;
}

static void merge_clock_settings(AppArgs *a, const AppArgs *cfg) {
    if (!a->clock_set && !a->has_clock_mode) {
        strcpy(a->clock_mode, cfg->clock_mode);
        a->show_clock = cfg->show_clock;
    }
    if (!a->has_clock_style) snprintf(a->clock_style, sizeof a->clock_style, "%s", cfg->clock_style);
    if (!a->has_clock_24h) a->clock_24h = cfg->clock_24h;
    if (!a->has_clock_pos) snprintf(a->clock_pos, sizeof a->clock_pos, "%s", cfg->clock_pos);
    if (!a->has_clock_subtle) a->clock_subtle = cfg->clock_subtle;
}

static void merge_studio_toml(AppArgs *a) {
    AppArgs cfg = *a;
    if (!load_studio_toml(&cfg)) return;
    merge_clock_settings(a, &cfg);
    if (!a->has_media_mode) {
        a->show_media = cfg.show_media;
        snprintf(a->media_mode, sizeof a->media_mode, "%s", cfg.media_mode);
    }
    if (!a->has_weather) {
        a->show_weather = cfg.show_weather;
        a->weather_enabled = cfg.weather_enabled;
    }
    if (!a->has_sound_enabled) a->sound_enabled = cfg.sound_enabled;
    if (!a->has_audio_reactive) a->audio_reactive = cfg.audio_reactive;
    if (!a->has_sound_preset) snprintf(a->sound_preset, sizeof a->sound_preset, "%s", cfg.sound_preset);
    if (!a->has_sound_volume) a->sound_volume = cfg.sound_volume;
    if (!a->has_sound_layer2) snprintf(a->sound_layer2, sizeof a->sound_layer2, "%s", cfg.sound_layer2);
    if (!a->has_sound_layer2_volume) a->sound_layer2_volume = cfg.sound_layer2_volume;
    if (!a->has_bloom_mul) a->bloom_mul = cfg.bloom_mul;
    if (!a->has_audio_gain) a->audio_gain = cfg.audio_gain;
    if (!a->has_multi_monitor) snprintf(a->multi_monitor, sizeof a->multi_monitor, "%s", cfg.multi_monitor);
    if (!a->has_pacing) snprintf(a->pacing, sizeof a->pacing, "%s", cfg.pacing);
    if (!a->has_minutes) a->minutes = cfg.minutes;
    if (!a->has_order) snprintf(a->order, sizeof a->order, "%s", cfg.order);
    if (!a->has_favorites) snprintf(a->favorites, sizeof a->favorites, "%s", cfg.favorites);
    a->onboarding_completed = cfg.onboarding_completed;
    a->has_onboarding_completed = cfg.has_onboarding_completed;
    a->has_window_geom = cfg.has_window_geom;
    a->window_x = cfg.window_x;
    a->window_y = cfg.window_y;
    a->window_w = cfg.window_w;
    a->window_h = cfg.window_h;
    a->window_maximized = cfg.window_maximized;
    a->window_fullscreen = cfg.window_fullscreen;
    if (!a->has_amber_mode) snprintf(a->amber_mode, sizeof a->amber_mode, "%s", cfg.amber_mode);
    if (!a->has_vinyl_mood) a->vinyl_mood = cfg.vinyl_mood;
    if (!a->has_touch_canvas) a->touch_canvas = cfg.touch_canvas;
    if (!a->has_day_arc) a->day_arc = cfg.day_arc;
    if (!a->has_playlist) snprintf(a->playlist, sizeof a->playlist, "%s", cfg.playlist);
    if (!a->has_pair_world) snprintf(a->pair_world, sizeof a->pair_world, "%s", cfg.pair_world);
    if (!a->has_quiet_rpm) a->quiet_rpm_ceiling = cfg.quiet_rpm_ceiling;
    if (!a->has_battery_eco) a->battery_auto_eco = cfg.battery_auto_eco;
    if (!a->has_terrarium) a->terrarium_memory = cfg.terrarium_memory;
    if (!a->has_ambilight) a->ambilight_enabled = cfg.ambilight_enabled;
    if (!a->has_room_light) a->room_light_auto = cfg.room_light_auto;
    if (!a->has_ui_clicks) a->ui_clicks = cfg.ui_clicks;
    if (!a->has_pair_luma) a->pair_luma_bal = cfg.pair_luma_bal;
}

static void write_saver_ready_file(void) {
    const char *path = getenv("LULL_SAVER_READY_FILE");
    if (!path || !*path) return;
    char tmpp[600];
    snprintf(tmpp, sizeof tmpp, "%s.tmp.%d", path, (int)getpid());
    FILE *f = fopen(tmpp, "wb");
    if (!f) return;
    fprintf(f, "pid=%d\nready=1\n", (int)getpid());
    fclose(f);
    if (rename(tmpp, path) != 0) unlink(tmpp);
}

static int query_window_refresh_hz(SDL_Window *win, int fallback_hz) {
    int disp_idx = win ? SDL_GetWindowDisplayIndex(win) : 0;
    if (disp_idx < 0) disp_idx = 0;
    SDL_DisplayMode dmode;
    if (SDL_GetCurrentDisplayMode(disp_idx, &dmode) == 0 && dmode.refresh_rate >= 30) {
        int hz = dmode.refresh_rate;
        if (hz > 240) hz /= 2;
        return hz;
    }
    return fallback_hz >= 30 ? fallback_hz : 60;
}

/* Transactional world switch: validates & loads incoming GPU world BEFORE mutating cur_idx or sim state. */
static bool switch_world_tx(FunPipeline *pipe, FunWorldGPU *gpu, const FunWorldCatalog *cat,
                            int *cur_idx, int next_idx, const char *shaders_dir,
                            FunStudioControls *ctrl, FunAudioEngine *audio_eng,
                            FunHUD *hud, int history[16], int *history_len, bool push_history,
                            double *world_elapsed, double *world_start, double now,
                            bool show_toast, bool trigger_click, bool crossfade) {
    if (!pipe || !gpu || !cat || !cur_idx || next_idx < 0 || next_idx >= cat->count) return false;
    if (next_idx == *cur_idx) return true;

    FunWorldGPU next_gpu;
    memset(&next_gpu, 0, sizeof next_gpu);
    if (!fun_world_gpu_load(&next_gpu, &cat->items[next_idx], next_idx, shaders_dir, pipe->fullscreen_vert)) {
        snprintf(gpu->last_error, sizeof gpu->last_error, "%s", next_gpu.last_error);
        fun_world_gpu_destroy(&next_gpu);
        return false;
    }

    if (ctrl->terrarium_memory) {
        fun_pipeline_save_sim_state(pipe, gpu, cat->items[*cur_idx].id);
    }
    if (push_history && history && history_len) {
        if (*history_len < 16) history[(*history_len)++] = *cur_idx;
        else { memmove(history, history + 1, 15 * sizeof(int)); history[15] = *cur_idx; }
        ctrl->history_depth = *history_len;
    }
    if (crossfade) fun_pipeline_begin_crossfade(pipe);
    else pipe->crossfade = 0.0f;
    fun_pipeline_clear_sim(pipe);
    fun_world_gpu_destroy(gpu);
    *gpu = next_gpu;
    *cur_idx = next_idx;
    if (world_elapsed) *world_elapsed = 0.0;
    if (world_start) *world_start = now;
    if (ctrl->terrarium_memory) {
        fun_pipeline_load_sim_state(pipe, gpu, cat->items[*cur_idx].id);
    }
    if (ctrl->sound_auto) ctrl->sound_preset = cat->items[*cur_idx].sound_preset;
    if (audio_eng) {
        if (trigger_click && ctrl->ui_clicks) fun_audio_trigger_click(audio_eng, 520.0f);
        fun_audio_set_soundscape(audio_eng, ctrl->sound_preset, ctrl->sound_volume,
                                 ctrl->sound_enabled && (!hud || !fun_hud_is_tour_open(hud)));
    }
    if (show_toast && hud && !ctrl->zen_mode) {
        fun_hud_show_toast(hud, &cat->items[*cur_idx]);
    }
    return true;
}

/* Pick a calm, harmonized complementary partner world for secondary monitor Pair mode */
static int pick_pair_world(const FunWorldCatalog *cat, int primary_idx) {
    if (!cat || cat->count <= 1) return primary_idx;
    const char *id = cat->items[primary_idx].id;
    const char *partner = "counterform";
    if (!strcmp(id, "hifi"))            partner = "rainroom";
    else if (!strcmp(id, "rainroom"))   partner = "hifi";
    else if (!strcmp(id, "observatory")) partner = "vesper";
    else if (!strcmp(id, "vesper"))     partner = "observatory";
    else if (!strcmp(id, "aerostat"))   partner = "yukimi";
    else if (!strcmp(id, "yukimi"))     partner = "alcove";
    else if (!strcmp(id, "alcove"))     partner = "counterform";
    else if (!strcmp(id, "counterform")) partner = "selvedge";
    else if (!strcmp(id, "selvedge"))   partner = "sumi";
    else if (!strcmp(id, "sumi"))       partner = "selvedge";
    else if (!strcmp(id, "cydippe"))    partner = "pelagic";
    else if (!strcmp(id, "pelagic"))    partner = "coral";
    else if (!strcmp(id, "coral"))      partner = "cydippe";
    else if (!strcmp(id, "iris"))       partner = "ferro";
    else if (!strcmp(id, "ferro"))      partner = "prism";
    else if (!strcmp(id, "prism"))      partner = "chladni";
    else if (!strcmp(id, "chladni"))    partner = "carillon";
    else if (!strcmp(id, "carillon"))   partner = "cistern";
    else if (!strcmp(id, "cistern"))    partner = "greenhouse";
    else if (!strcmp(id, "greenhouse")) partner = "calyx";
    else if (!strcmp(id, "calyx"))      partner = "alcove";
    else if (!strcmp(id, "aurora"))     partner = "stratos";
    else if (!strcmp(id, "stratos"))    partner = "aerostat";
    else if (!strcmp(id, "mycelium"))   partner = "sumi";
    int idx = fun_world_find(cat, partner);
    if (idx >= 0 && idx != primary_idx) return idx;
    return (primary_idx + 1) % cat->count;
}

static void sleep_until_mono(double deadline_sec) {
    double rem = deadline_sec - mono_now();
    if (rem <= 0.0002) return;
    struct timespec ts;
    ts.tv_sec = (time_t)deadline_sec;
    ts.tv_nsec = (long)((deadline_sec - (double)ts.tv_sec) * 1e9);
    if (ts.tv_nsec < 0) ts.tv_nsec = 0;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000L;
    }
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) == EINTR) {}
}

static bool is_wayland_session(void) {
    const char *wl = getenv("WAYLAND_DISPLAY");
    if (!wl || !*wl) return false;
    const char *st = getenv("XDG_SESSION_TYPE");
    if (st && strcmp(st, "x11") == 0) {
        const char *dpy = getenv("DISPLAY");
        if (dpy && *dpy) return false;
    }
    return true;
}

static bool detect_x11_wm_direct(char *wm_out, size_t wm_cap, bool *has_shape, int *out_outputs) {
    if (wm_out && wm_cap) snprintf(wm_out, wm_cap, "unknown");
    if (has_shape) *has_shape = false;
    if (out_outputs) *out_outputs = 0;
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) return false;
    int ev_base = 0, err_base = 0;
    if (has_shape) *has_shape = XShapeQueryExtension(dpy, &ev_base, &err_base) != 0;
    if (out_outputs) {
        int active = 0;
        int rr_ev = 0, rr_err = 0;
        if (XRRQueryExtension(dpy, &rr_ev, &rr_err)) {
            XRRScreenResources *res = XRRGetScreenResourcesCurrent(dpy, DefaultRootWindow(dpy));
            if (res) {
                for (int i = 0; i < res->noutput; ++i) {
                    XRROutputInfo *oi = XRRGetOutputInfo(dpy, res, res->outputs[i]);
                    if (oi) {
                        if (oi->connection == RR_Connected && oi->crtc != None) active++;
                        XRRFreeOutputInfo(oi);
                    }
                }
                XRRFreeScreenResources(res);
            }
        }
        *out_outputs = active > 0 ? active : ScreenCount(dpy);
    }
    Atom support = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", False);
    Atom wm_name = XInternAtom(dpy, "_NET_WM_NAME", False);
    Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);
    Atom type = None; int fmt = 0; unsigned long n = 0, after = 0; unsigned char *data = NULL;
    if (XGetWindowProperty(dpy, DefaultRootWindow(dpy), support, 0, 1, False, XA_WINDOW,
                           &type, &fmt, &n, &after, &data) == Success && data &&
        type == XA_WINDOW && fmt == 32 && n == 1) {
        Window check = *(Window *)data;
        XFree(data);
        data = NULL;
        if (XGetWindowProperty(dpy, check, wm_name, 0, 64, False, utf8,
                               &type, &fmt, &n, &after, &data) == Success && data &&
            fmt == 8 && n > 0) {
            if (wm_out && wm_cap) snprintf(wm_out, wm_cap, "%.*s", (int)n, (const char *)data);
            XFree(data);
        } else {
            if (data) XFree(data);
            if (XGetWindowProperty(dpy, check, XA_WM_NAME, 0, 64, False, XA_STRING,
                                   &type, &fmt, &n, &after, &data) == Success && data &&
                fmt == 8 && n > 0) {
                if (wm_out && wm_cap) snprintf(wm_out, wm_cap, "%.*s", (int)n, (const char *)data);
                XFree(data);
            }
        }
    } else if (data) {
        XFree(data);
    }
    XCloseDisplay(dpy);
    return true;
}

static int run_probe_wallpaper(void) {
    char comp_esc[192], occ_esc[128], det_esc[512];
    if (is_wayland_session()) {
        FunWaylandProbe p;
        bool ok = fun_wayland_probe(&p, true);
        json_escape(p.compositor, comp_esc, sizeof comp_esc);
        json_escape(p.occlusion_mode, occ_esc, sizeof occ_esc);
        json_escape(p.detail, det_esc, sizeof det_esc);
        printf("{\"session\":\"wayland\",\"supported\":%s,\"backend\":\"%s\","
               "\"wayland_available\":%s,\"layer_shell_available\":%s,\"egl_available\":%s,"
               "\"output_count\":%d,\"compositor\":\"%s\",\"occlusion_mode\":\"%s\",\"detail\":\"%s\"}\n",
               ok ? "true" : "false",
               ok ? "wayland_wlr_layer_shell" : "unsupported",
               p.wayland_available ? "true" : "false",
               p.layer_shell_available ? "true" : "false",
               p.egl_available ? "true" : "false",
               p.output_count, comp_esc, occ_esc, det_esc);
        return ok ? 0 : 2;
    }
    const char *dpy = getenv("DISPLAY");
    if (dpy && *dpy) {
        char wm[96] = "unknown";
        bool has_shape = false;
        int outputs = 0;
        bool dpy_ok = detect_x11_wm_direct(wm, sizeof wm, &has_shape, &outputs);
        bool ok = dpy_ok && has_shape && outputs > 0;
        const char *layer_role = (strstr(wm, "KWin") || strstr(wm, "kwin"))
            ? "ewmh_below_clickthrough" : "ewmh_desktop_clickthrough";
        char detail[256];
        snprintf(detail, sizeof detail,
                 ok ? "X11 EWMH wallpaper layer (%s, shape=yes, outputs=%d) with per-output stacking/workarea occlusion"
                    : (!dpy_ok ? "Unable to open X11 display"
                               : (!has_shape ? "X11 server lacks XShape extension for click-through wallpaper"
                                             : "No active X11 outputs detected")),
                 layer_role, outputs);
        json_escape(wm, comp_esc, sizeof comp_esc);
        json_escape(detail, det_esc, sizeof det_esc);
        printf("{\"session\":\"x11\",\"supported\":%s,\"backend\":\"%s\","
               "\"wayland_available\":false,\"layer_shell_available\":false,\"egl_available\":%s,"
               "\"output_count\":%d,\"compositor\":\"%s\",\"layer_role\":\"%s\","
               "\"occlusion_mode\":\"ewmh_stacking_workarea\",\"detail\":\"%s\"}\n",
               ok ? "true" : "false",
               ok ? "x11_ewmh_layer" : "unsupported",
               dpy_ok ? "true" : "false",
               outputs, comp_esc, layer_role, det_esc);
        return ok ? 0 : 2;
    }
    printf("{\"session\":\"headless\",\"supported\":false,\"backend\":\"unsupported\","
           "\"wayland_available\":false,\"layer_shell_available\":false,\"egl_available\":false,"
           "\"output_count\":0,\"compositor\":\"none\",\"occlusion_mode\":\"none\","
           "\"detail\":\"No DISPLAY or WAYLAND_DISPLAY active in this session\"}\n");
    return 2;
}

static void format_wallpaper_status_line(SDL_Window *win, bool active, char *out, size_t cap) {
    if (!out || cap == 0) return;
    if (is_wayland_session()) {
        FunWaylandProbe p;
        // Probing EGL here would replace the current SDL context on this thread.
        if (fun_wayland_probe(&p, false)) {
            snprintf(out, cap, "Wayland · %s · layer-shell · %s",
                     p.compositor[0] ? p.compositor : "wlroots",
                     active ? "Active" : "Ready");
        } else {
            snprintf(out, cap, "Wayland · %s · no layer-shell",
                     p.compositor[0] ? p.compositor : "Compositor");
        }
        return;
    }
    char wm[64] = "X11";
    if (win) x11_detect_wm_name(win, wm, sizeof wm);
    snprintf(out, cap, "X11 · %s · %s", wm[0] ? wm : "WM", active ? "Active" : "Ready");
}

static pid_t g_classic_settings_child = -1;

static void launch_classic_settings_detached(void) {
    if (g_classic_settings_child > 0) {
        waitpid(g_classic_settings_child, NULL, WNOHANG);
    }
    char exe[512] = {0};
    char candidate[640] = {0};
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0) {
        exe[n] = '\0';
        char t1[512], t2[512], t3[512];
        snprintf(t1, sizeof t1, "%s", exe);
        snprintf(t2, sizeof t2, "%s", dirname(t1)); /* .../engine */
        snprintf(t3, sizeof t3, "%s", dirname(t2)); /* .../repo */
        snprintf(candidate, sizeof candidate, "%s/lull-config", dirname(t3));
        /* Also check repo root directly when exe is .../engine/bin/lull-stage */
        struct stat st;
        if (stat(candidate, &st) != 0) {
            snprintf(t1, sizeof t1, "%s", exe);
            char *b = dirname(t1);
            snprintf(t2, sizeof t2, "%s", b);
            char *e = dirname(t2);
            snprintf(t3, sizeof t3, "%s", e);
            char *r = dirname(t3);
            snprintf(candidate, sizeof candidate, "%s/lull-config", r);
            if (stat(candidate, &st) != 0) candidate[0] = '\0';
        }
    }
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        int dn = open("/dev/null", O_RDWR);
        if (dn >= 0) {
            dup2(dn, STDIN_FILENO);
            dup2(dn, STDOUT_FILENO);
            dup2(dn, STDERR_FILENO);
            if (dn > 2) close(dn);
        }
        if (candidate[0]) {
            execl(candidate, "lull-config", (char *)NULL);
        }
        execlp("lull-config", "lull-config", (char *)NULL);
        _exit(127);
    }
    if (pid > 0) g_classic_settings_child = pid;
}

static int run_wayland_wallpaper(AppArgs args) {
    merge_studio_toml(&args);

    FunWorldCatalog cat;
    bool inc_hidden = (args.world_id[0] == '_');
    fun_world_scan(&cat, args.worlds_dir, inc_hidden);
    if (cat.count == 0) fun_world_scan(&cat, args.worlds_dir, true);
    if (cat.count == 0) {
        fprintf(stderr, "lull-stage: no worlds found in %s\n", args.worlds_dir);
        return 1;
    }

    bool primary_only = (strcmp(args.multi_monitor, "primary_only") == 0 ||
                         strcmp(args.multi_monitor, "primary") == 0);
    char err_buf[256] = {0};
    FunWaylandApp *wl = fun_wayland_wallpaper_create(primary_only, err_buf, sizeof err_buf);
    if (!wl) {
        fprintf(stderr, "lull-stage: Wayland wallpaper unavailable: %s\n",
                err_buf[0] ? err_buf : "compositor does not support zwlr_layer_shell_v1 or OpenGL 3.3+ EGL");
        return 1;
    }

    if (!fun_wayland_wallpaper_make_current(wl, -1)) {
        fprintf(stderr, "lull-stage: failed to bind Wayland EGL context\n");
        fun_wayland_wallpaper_destroy(wl);
        return 1;
    }
    if (!fun_gl_load((FunGLProcFn)eglGetProcAddress)) {
        fprintf(stderr, "lull-stage: OpenGL 3.3+ loader failed on Wayland EGL\n");
        fun_wayland_wallpaper_destroy(wl);
        return 1;
    }

    int init_w = 1920, init_h = 1080;
    int oc = fun_wayland_wallpaper_output_count(wl);
    for (int i = 0; i < oc; ++i) {
        FunWaylandOutput *o = fun_wayland_wallpaper_output(wl, i);
        if (o && o->configured && o->pixel_w > 0 && o->pixel_h > 0) {
            if (o->pixel_w * o->pixel_h >= init_w * init_h || i == 0) {
                init_w = o->pixel_w;
                init_h = o->pixel_h;
            }
        }
    }

    FunPipeline pipe;
    if (!fun_pipeline_init(&pipe, init_w, init_h, args.shaders_dir)) {
        fprintf(stderr, "lull-stage: pipeline init failed on Wayland wallpaper\n");
        fun_wayland_wallpaper_destroy(wl);
        return 1;
    }

    apply_favorites_csv(&cat, args.favorites);
    load_world_params_toml(&cat);

    FunLiveState sys;
    fun_sys_init(&sys, args.lat, args.lon);

    int cur_idx = 0;
    if (args.world_id[0]) {
        int found = fun_world_find(&cat, args.world_id);
        if (found >= 0) cur_idx = found;
    }

    FunPacingMode init_pacing = FUN_PACING_WHISPER;
    if (strcmp(args.pacing, "ultra") == 0) init_pacing = FUN_PACING_ULTRA;
    else if (strcmp(args.pacing, "silent") == 0) init_pacing = FUN_PACING_SILENT;

    FunStudioControls ctrl;
    memset(&ctrl, 0, sizeof ctrl);
    ctrl.clock_mode = fun_clock_mode_parse(args.clock_mode);
    ctrl.clock_24h = args.clock_24h;
    ctrl.clock_subtle = args.clock_subtle;
    ctrl.show_clock = args.show_clock;
    ctrl.weather_enabled = args.weather_enabled;
    ctrl.show_weather = args.show_weather;
    ctrl.amber_mode = parse_amber_mode_str(args.amber_mode);
    ctrl.terrarium_memory = args.terrarium_memory;
    ctrl.room_light_auto = args.room_light_auto;
    ctrl.speed = 1.0f;
    ctrl.bloom_mul = args.bloom_mul;
    ctrl.audio_gain = args.audio_gain;
    ctrl.sun_override = args.sun_override;
    ctrl.sun_override_val = args.sun_val;
    ctrl.pacing_mode = init_pacing;
    ctrl.rotate_minutes = isfinite(args.minutes) ? fminf(1440.0f, fmaxf(0.0f, args.minutes)) : 0.0f;
    ctrl.display_hz = 60;
    ctrl.effective_hz = 30;
    snprintf(ctrl.playlist, sizeof ctrl.playlist, "%s", args.playlist[0] ? args.playlist : "all");
    ctrl.day_arc = args.day_arc;
    snprintf(ctrl.order, sizeof ctrl.order, "%s", args.order);
    if (!args.world_id[0]) {
        int next = pick_next_world(&cat, -1, &ctrl, sys.hour);
        if (next >= 0) cur_idx = next;
    }

    FunWorldGPU gpu;
    memset(&gpu, 0, sizeof gpu);
    if (!fun_world_gpu_load(&gpu, &cat.items[cur_idx], cur_idx, args.shaders_dir, pipe.fullscreen_vert)) {
        fprintf(stderr, "lull-stage: failed loading %s: %s\n", cat.items[cur_idx].id, gpu.last_error);
        fun_pipeline_destroy(&pipe);
        fun_wayland_wallpaper_destroy(wl);
        return 1;
    }
    if (ctrl.terrarium_memory) fun_pipeline_load_sim_state(&pipe, &gpu, cat.items[cur_idx].id);

    FunIPCServer *ipc = fun_ipc_create("lull-wallpaper.sock");
    char wm_name[96] = "Wayland", occ_mode[64] = "wayland_frame_callback";
    fun_wayland_wallpaper_info(wl, wm_name, sizeof wm_name, occ_mode, sizeof occ_mode);

    double t_start = mono_now();
    double t_prev = t_start;
    double world_start = t_start;
    double next_occ = 0.0;
    double last_present = t_start;
    double world_elapsed = 0.0;
    double fps_smooth = 30.0;
    float amber_cur = 0.0f;
    float room_light_cur = 0.0f;
    float media_tint_cur[4] = {0.95f, 0.82f, 0.62f, 0.0f};
    bool comp_occluded = false;
    bool prev_paused = false;
    bool prev_out_occ[16] = {0};
    bool backend_failed = false;
    char pause_reason[128] = "visible";

    while (!atomic_load(&g_quit)) {
        if (!fun_wayland_wallpaper_dispatch(wl)) {
            backend_failed = true;
            break;
        }

        double now = mono_now();
        if (now >= next_occ) {
            comp_occluded = fun_wayland_wallpaper_check_compositor_occluded(wl, pause_reason, sizeof pause_reason);
            fun_wayland_wallpaper_info(wl, wm_name, sizeof wm_name, occ_mode, sizeof occ_mode);
            int nout_chk = fun_wayland_wallpaper_output_count(wl);
            for (int i = 0; i < nout_chk && i < 16; ++i) {
                FunWaylandOutput *o = fun_wayland_wallpaper_output(wl, i);
                bool now_occ = !o || o->occluded || comp_occluded;
                if (prev_out_occ[i] && !now_occ) {
                    fun_wayland_wallpaper_kick_frame(wl, i);
                }
                prev_out_occ[i] = now_occ;
            }
            next_occ = now + 0.25;
        }

        /* Service IPC immediately */
        if (ipc) {
            char cmd[256];
            int cfd = -1;
            while (fun_ipc_poll(ipc, cmd, sizeof cmd, &cfd)) {
                char a1[64] = {0};
                bool world_switch = false;
                int next_wi = cur_idx;

                if (strcmp(cmd, "status") == 0) {
                    /* handled below */
                } else if (strcmp(cmd, "quit") == 0) {
                    atomic_store(&g_quit, 1);
                    fun_ipc_reply(cfd, "{\"ok\":true,\"quit\":true}");
                    continue;
                } else if (strcmp(cmd, "reload") == 0) {
                    AppArgs rel = args;
                    if (load_studio_toml(&rel)) {
                        ctrl.amber_mode = parse_amber_mode_str(rel.amber_mode);
                        snprintf(ctrl.playlist, sizeof ctrl.playlist, "%s", rel.playlist[0] ? rel.playlist : "all");
                        ctrl.day_arc = rel.day_arc;
                        snprintf(ctrl.order, sizeof ctrl.order, "%s", rel.order);
                        if (isfinite(rel.minutes) && rel.minutes >= 0.0f && rel.minutes <= 1440.0f &&
                            rel.minutes != ctrl.rotate_minutes) {
                            ctrl.rotate_minutes = rel.minutes;
                            world_start = now;
                        }
                        for (int i = 0; i < cat.count; ++i) cat.items[i].favorite = false;
                        apply_favorites_csv(&cat, rel.favorites);
                    }
                } else if (sscanf(cmd, "order %63s", a1) == 1) {
                    if (!valid_order(a1)) {
                        fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"invalid order\"}");
                        continue;
                    }
                    snprintf(ctrl.order, sizeof ctrl.order, "%.*s", (int)sizeof ctrl.order - 1, a1);
                } else if (sscanf(cmd, "rotate %63s", a1) == 1 ||
                           sscanf(cmd, "minutes %63s", a1) == 1) {
                    if (!strcmp(a1, "now")) {
                        next_wi = pick_next_world(&cat, cur_idx, &ctrl, sys.hour);
                        world_switch = (next_wi != cur_idx);
                    } else if (!set_rotation_minutes(&ctrl, a1)) {
                        fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"invalid rotation interval\"}");
                        continue;
                    }
                    world_start = now;
                } else if (strcmp(cmd, "next") == 0 && cat.count > 1) {
                    next_wi = pick_next_world(&cat, cur_idx, &ctrl, sys.hour);
                    world_switch = (next_wi != cur_idx);
                } else if (strcmp(cmd, "prev") == 0 && cat.count > 1) {
                    next_wi = (cur_idx + cat.count - 1) % cat.count;
                    world_switch = (next_wi != cur_idx);
                } else if (sscanf(cmd, "world %63s", a1) == 1) {
                    int idx = fun_world_find(&cat, a1);
                    if (idx < 0) { fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown world\"}"); continue; }
                    next_wi = idx;
                    world_switch = (next_wi != cur_idx);
                } else if (sscanf(cmd, "amber %63s", a1) == 1) {
                    if (strcmp(a1, "toggle") == 0) ctrl.amber_mode = (FunAmberMode)(((int)ctrl.amber_mode + 1) % FUN_AMBER_COUNT);
                    else ctrl.amber_mode = parse_amber_mode_str(a1);
                } else if (sscanf(cmd, "pacing %63s", a1) == 1) {
                    if (strcmp(a1, "silent") == 0) ctrl.pacing_mode = FUN_PACING_SILENT;
                    else if (strcmp(a1, "ultra") == 0) ctrl.pacing_mode = FUN_PACING_ULTRA;
                    else if (strcmp(a1, "whisper") == 0) ctrl.pacing_mode = FUN_PACING_WHISPER;
                    else { fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown pacing\"}"); continue; }
                } else if (!strcmp(cmd, "favorites") || !strncmp(cmd, "favorites ", 10)) {
                    for (int i = 0; i < cat.count; ++i) cat.items[i].favorite = false;
                    if (cmd[9] == ' ') apply_favorites_csv(&cat, cmd + 10);
                } else if (sscanf(cmd, "playlist %63s", a1) == 1) {
                    snprintf(ctrl.playlist, sizeof ctrl.playlist, "%.*s", (int)sizeof ctrl.playlist - 1, a1);
                    ctrl.day_arc = (strcmp(ctrl.playlist, "day_arc") == 0);
                } else {
                    fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown command\"}");
                    continue;
                }

                if (world_switch && next_wi >= 0 && next_wi < cat.count) {
                    fun_wayland_wallpaper_make_current(wl, -1);
                    bool switched = switch_world_tx(&pipe, &gpu, &cat, &cur_idx, next_wi, args.shaders_dir,
                                                    &ctrl, NULL, NULL, NULL, NULL, false,
                                                    &world_elapsed, &world_start, now, false, false, !comp_occluded);
                    if (!switched) {
                        char err_esc[256], err_resp[384];
                        json_escape(gpu.last_error[0] ? gpu.last_error : "world load failed", err_esc, sizeof err_esc);
                        snprintf(err_resp, sizeof err_resp, "{\"ok\":false,\"error\":\"world_load_failed\",\"detail\":\"%s\"}", err_esc);
                        fun_ipc_reply(cfd, err_resp);
                        continue;
                    }
                    if (comp_occluded) pipe.crossfade = 0.0f;
                    int nout = fun_wayland_wallpaper_output_count(wl);
                    for (int i = 0; i < nout; ++i) fun_wayland_wallpaper_kick_frame(wl, i);
                }

                int nout = fun_wayland_wallpaper_output_count(wl);
                int live_outs = 0, ready_outs = 0;
                for (int i = 0; i < nout; ++i) {
                    FunWaylandOutput *o = fun_wayland_wallpaper_output(wl, i);
                    if (o && o->configured && !o->closed) {
                        live_outs++;
                        if (o->frame_ready || o->needs_redraw) ready_outs++;
                    }
                }
                bool paused_now = !live_outs || comp_occluded || (ready_outs == 0 && (now - last_present) > 0.45);
                const char *pr = !live_outs ? "no_outputs" : comp_occluded ? pause_reason : (paused_now ? "frame_callback_withheld" : "visible");
                char wm_esc[192], occ_esc[128], pr_esc[192];
                json_escape(wm_name, wm_esc, sizeof wm_esc);
                json_escape(occ_mode, occ_esc, sizeof occ_esc);
                json_escape(pr, pr_esc, sizeof pr_esc);
                const char *pc_s = ctrl.pacing_mode == FUN_PACING_SILENT ? "silent"
                                 : ctrl.pacing_mode == FUN_PACING_ULTRA ? "ultra" : "whisper";
                char world_esc[128], title_esc[192], playlist_esc[64];
                json_escape(cat.items[cur_idx].id, world_esc, sizeof world_esc);
                json_escape(cat.items[cur_idx].name, title_esc, sizeof title_esc);
                json_escape(ctrl.playlist[0] ? ctrl.playlist : "all", playlist_esc, sizeof playlist_esc);
                char resp[1536];
                snprintf(resp, sizeof resp,
                         "{\"ok\":true,\"mode\":\"wallpaper\",\"backend\":\"wayland_wlr_layer_shell\","
                         "\"wm\":\"%s\",\"layer_role\":\"zwlr_layer_shell_v1:background\","
                         "\"occlusion_mode\":\"%s\",\"paused\":%s,\"pause_reason\":\"%s\",\"outputs\":%d,"
                         "\"world\":\"%s\",\"world_title\":\"%s\",\"amber\":\"%s\",\"pacing\":\"%s\","
                         "\"playlist\":\"%s\",\"order\":\"%s\",\"rotate_minutes\":%.9g,"
                         "\"fps\":%.1f,\"target_fps\":%d,\"gpu_ms\":%.2f}",
                         wm_esc, occ_esc, paused_now ? "true" : "false", pr_esc, live_outs,
                         world_esc, title_esc,
                         amber_mode_to_str(ctrl.amber_mode), pc_s,
                         playlist_esc, ctrl.order, (double)ctrl.rotate_minutes,
                         paused_now ? 0.0 : fps_smooth, ctrl.effective_hz, pipe.last_gpu_ms);
                fun_ipc_reply(cfd, resp);
            }
        }
        if (atomic_load(&g_quit)) break;

        /* Auto-cycle worlds on interval */
        if (cat.count > 1 && ctrl.rotate_minutes > 0.0f &&
            (now - world_start) >= (double)ctrl.rotate_minutes * 60.0) {
            int nxt = pick_next_world(&cat, cur_idx, &ctrl, sys.hour);
            world_start = now;
            fun_wayland_wallpaper_make_current(wl, -1);
            if (switch_world_tx(&pipe, &gpu, &cat, &cur_idx, nxt, args.shaders_dir,
                                &ctrl, NULL, NULL, NULL, NULL, false,
                                &world_elapsed, &world_start, now, false, false, !comp_occluded)) {
                if (comp_occluded) pipe.crossfade = 0.0f;
            }
        }

        int nout = fun_wayland_wallpaper_output_count(wl);
        if (comp_occluded && pipe.crossfade > 0.001f) {
            /* Cancel covered crossfade cleanly so uncover displays 100% new world without stalling */
            pipe.crossfade = 0.0f;
        }
        bool want_pause = nout == 0 || comp_occluded;
        if (!want_pause && prev_paused) {
            /* Process resume transition BEFORE readiness check so outputs rearm after occlusion */
            prev_paused = false;
            t_prev = now;
            for (int i = 0; i < nout; ++i) {
                FunWaylandOutput *o = fun_wayland_wallpaper_output(wl, i);
                if (o && o->configured && !o->closed && !o->occluded) {
                    fun_wayland_wallpaper_kick_frame(wl, i);
                }
            }
        }

        int max_w = 0, max_h = 0, ready_count = 0;
        for (int i = 0; i < nout; ++i) {
            FunWaylandOutput *o = fun_wayland_wallpaper_output(wl, i);
            if (!o || !o->configured || o->closed || o->occluded) continue;
            if ((int64_t)o->pixel_w * o->pixel_h > (int64_t)max_w * max_h) {
                max_w = o->pixel_w;
                max_h = o->pixel_h;
            }
            if (o->frame_ready || o->needs_redraw) ready_count++;
        }

        if (want_pause || ready_count == 0) {
            if (want_pause && !prev_paused) {
                if (fun_wayland_wallpaper_make_current(wl, -1)) glFinish();
                prev_paused = true;
            }
            struct pollfd pfds[2];
            int np = 0;
            int wfd = fun_wayland_wallpaper_fd(wl);
            if (wfd >= 0) { pfds[np].fd = wfd; pfds[np].events = POLLIN; pfds[np].revents = 0; np++; }
            int ifd = fun_ipc_fd(ipc);
            if (ifd >= 0) { pfds[np].fd = ifd; pfds[np].events = POLLIN; pfds[np].revents = 0; np++; }
            if (np > 0) (void)poll(pfds, (nfds_t)np, 80);
            t_prev = mono_now();
            continue;
        }

        int target_fps = (ctrl.pacing_mode == FUN_PACING_SILENT) ? 24 : 30;
        ctrl.effective_hz = target_fps;
        double min_interval = 1.0 / (double)target_fps;
        if ((now - last_present) < min_interval && pipe.crossfade <= 0.001f) {
            int wait_ms = (int)((min_interval - (now - last_present)) * 1000.0);
            if (wait_ms < 1) wait_ms = 1;
            if (wait_ms > 40) wait_ms = 40;
            struct pollfd pfds[2];
            int np = 0;
            int wfd = fun_wayland_wallpaper_fd(wl);
            if (wfd >= 0) { pfds[np].fd = wfd; pfds[np].events = POLLIN; pfds[np].revents = 0; np++; }
            int ifd = fun_ipc_fd(ipc);
            if (ifd >= 0) { pfds[np].fd = ifd; pfds[np].events = POLLIN; pfds[np].revents = 0; np++; }
            if (np > 0) (void)poll(pfds, (nfds_t)np, wait_ms);
            continue;
        }

        double real_dt = now - t_prev;
        if (real_dt < 0.0005) real_dt = 0.0005;
        double dt = real_dt > 0.1 ? 0.1 : real_dt;
        t_prev = now;
        if (real_dt < 1.0) fps_smooth = fps_smooth * 0.80 + (1.0 / real_dt) * 0.20;
        world_elapsed += dt * ctrl.speed;

        fun_sys_update(&sys, now - t_start, args.lat, args.lon);
        bool want_amber = (ctrl.amber_mode == FUN_AMBER_ON) ||
                          (ctrl.amber_mode == FUN_AMBER_AUTO && (sys.hour >= 23 || sys.hour < 6));
        amber_cur += ((want_amber ? 1.0f : 0.0f) - amber_cur) * fminf(1.0f, (float)dt * 2.5f);
        float rl_target = ctrl.room_light_auto
            ? ((sys.has_als_sensor ? sys.room_lux_norm : fmaxf(0.0f, fminf(1.0f, (sys.sun_elevation + 0.4f) / 1.15f))) - 0.5f) * 1.4f
            : 0.0f;
        room_light_cur += (rl_target - room_light_cur) * fminf(1.0f, (float)dt * 1.5f);

        if (max_w > 0 && max_h > 0 && (max_w != pipe.width || max_h != pipe.height)) {
            if (fun_wayland_wallpaper_make_current(wl, -1)) fun_pipeline_resize(&pipe, max_w, max_h);
        }

        FunAudioSnapshot audio;
        memset(&audio, 0, sizeof audio);
        FunGlobalsUBO globals;
        fill_globals(&globals, pipe.width, pipe.height, (float)world_elapsed, (float)(dt * ctrl.speed),
                     0.5f, 0.5f, 0.0f, 0.0f, &audio, &sys, &cat.items[cur_idx], &ctrl);
        fun_pipeline_set_postfx(&pipe, amber_cur, media_tint_cur, NULL);
        fun_pipeline_set_extra_fx(&pipe, room_light_cur, 1.0f, 0.0f, 0.0f);

        if (fun_wayland_wallpaper_make_current(wl, -1)) {
            fun_pipeline_adapt(&pipe, dt, ctrl.effective_hz);
            fun_pipeline_render_world(&pipe, &gpu, &cat.items[cur_idx], &globals, &audio, ctrl.bloom_mul, true, false);
            for (int i = 0; i < nout; ++i) {
                FunWaylandOutput *o = fun_wayland_wallpaper_output(wl, i);
                if (!o || !o->configured || o->closed || o->occluded || (!o->frame_ready && !o->needs_redraw)) continue;
                if (!fun_wayland_wallpaper_make_current(wl, i)) continue;
                fgl_BindFramebuffer(GL_FRAMEBUFFER, 0);
                glViewport(0, 0, o->pixel_w, o->pixel_h);
                fun_gl_blit_fbo_cover(pipe.ldr_fbo, pipe.width, pipe.height, 0, o->pixel_w, o->pixel_h);
                fun_wayland_wallpaper_present(wl, i, true);
            }
            last_present = mono_now();
        }
    }

    if (ctrl.terrarium_memory && fun_wayland_wallpaper_make_current(wl, -1)) {
        fun_pipeline_save_sim_state(&pipe, &gpu, cat.items[cur_idx].id);
    }
    if (ipc) fun_ipc_destroy(ipc);
    if (fun_wayland_wallpaper_make_current(wl, -1)) {
        fun_world_gpu_destroy(&gpu);
        fun_pipeline_destroy(&pipe);
    }
    fun_wayland_wallpaper_destroy(wl);
    return backend_failed ? 1 : 0;
}

static FunMultiMonMode multi_monitor_mode(const char *mode) {
    if (!strcmp(mode, "pair")) return FUN_MULTIMON_PAIR;
    if (!strcmp(mode, "independent")) return FUN_MULTIMON_INDEPENDENT;
    if (!strcmp(mode, "primary_only") || !strcmp(mode, "primary")) return FUN_MULTIMON_PRIMARY;
    return FUN_MULTIMON_MIRROR;
}

static FunStudioControls studio_controls(AppArgs args, const FunWorldMeta *meta, int display_hz) {
    FunPacingMode init_pacing = FUN_PACING_WHISPER;
    if (strcmp(args.pacing, "ultra") == 0 || args.fps_cap >= 100) init_pacing = FUN_PACING_ULTRA;
    else if (strcmp(args.pacing, "silent") == 0 || (args.fps_cap > 0 && args.fps_cap <= 50)) init_pacing = FUN_PACING_SILENT;

    bool init_sound_auto = (strcmp(args.sound_preset, "auto") == 0 || !args.sound_preset[0]);
    FunStudioControls ctrl = {
        .clock_mode = fun_clock_mode_parse(args.clock_mode),
        .show_clock = args.show_clock,
        .show_media = args.show_media,
        .show_weather = args.show_weather,
        .weather_enabled = args.weather_enabled,
        .zen_mode = false,
        .clock_style = parse_clock_style_str(args.clock_style),
        .clock_24h = args.clock_24h,
        .clock_pos = parse_clock_pos_str(args.clock_pos),
        .clock_subtle = args.clock_subtle,
        .media_mode = parse_media_mode_str(args.media_mode, args.show_media),
        .amber_mode = parse_amber_mode_str(args.amber_mode),
        .vinyl_mood = args.vinyl_mood,
        .touch_canvas = args.touch_canvas,
        .day_arc = args.day_arc,
        .wallpaper_active = args.wallpaper_active,
        .quiet_rpm_ceiling = args.quiet_rpm_ceiling,
        .battery_auto_eco = args.battery_auto_eco,
        .terrarium_memory = args.terrarium_memory,
        .ambilight_enabled = args.ambilight_enabled,
        .room_light_auto = args.room_light_auto,
        .ui_clicks = args.ui_clicks,
        .pair_luma_bal = args.pair_luma_bal > 0.1f ? args.pair_luma_bal : 1.0f,
        .lab_open = args.with_lab,
        .lab_split_x = 0.50f,
        .placard_open = args.with_placard,
        .speed = 1.0f,
        .bloom_mul = args.bloom_mul,
        .audio_gain = args.audio_gain,
        .sun_override = args.sun_override,
        .sun_override_val = args.sun_val,
        .sound_enabled = args.sound_enabled,
        .audio_reactive = args.audio_reactive,
        .sound_auto = init_sound_auto,
        .sound_preset = init_sound_auto
                        ? meta->sound_preset
                        : fun_audio_preset_from_name(args.sound_preset),
        .sound_volume = args.sound_volume,
        .sound_layer2 = fun_audio_preset_from_name(args.sound_layer2),
        .sound_layer2_volume = args.sound_layer2_volume,
        .audio_ducked = false,
        .pending_export_4k = false,
        .pending_export_mp4 = false,
        .ultra_fps = (init_pacing == FUN_PACING_ULTRA),
        .pacing_mode = init_pacing,
        .multi_mon_mode = multi_monitor_mode(args.multi_monitor),
        .rotate_minutes = isfinite(args.minutes) ? fminf(1440.0f, fmaxf(0.0f, args.minutes)) : 0.0f,
        .onboarding_completed = args.onboarding_completed,
        .display_hz = display_hz,
        .effective_hz = (display_hz >= 120) ? (display_hz / 2) : 60,
        .focus_active = (args.focus_minutes > 0),
        .focus_total_sec = (double)args.focus_minutes * 60.0,
        .focus_remaining_sec = (double)args.focus_minutes * 60.0,
        .idle_enabled = true,
        .idle_minutes = 13.0f,
    };
    snprintf(ctrl.order, sizeof ctrl.order, "%s", args.order);
    snprintf(ctrl.playlist, sizeof ctrl.playlist, "%s", args.playlist);
    snprintf(ctrl.pair_world, sizeof ctrl.pair_world, "%s", args.pair_world);
    return ctrl;
}

static void set_window_icon(SDL_Window *win) {
    enum { SIZE = 64 };
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, SIZE, SIZE);
    cairo_t *cr = cairo_create(surface);
    cairo_move_to(cr, 32, 3);
    cairo_curve_to(cr, 57, 3, 61, 7, 61, 32);
    cairo_curve_to(cr, 61, 57, 57, 61, 32, 61);
    cairo_curve_to(cr, 7, 61, 3, 57, 3, 32);
    cairo_curve_to(cr, 3, 7, 7, 3, 32, 3);
    cairo_close_path(cr);
    cairo_pattern_t *obsidian = cairo_pattern_create_linear(8, 6, 52, 59);
    cairo_pattern_add_color_stop_rgb(obsidian, 0, .15, .18, .27);
    cairo_pattern_add_color_stop_rgb(obsidian, 1, .035, .043, .071);
    cairo_set_source(cr, obsidian);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(obsidian);
    cairo_set_source_rgba(cr, .93, .77, .51, .32);
    cairo_set_line_width(cr, 1);
    cairo_stroke(cr);

    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    /* Clip the cutout to the larger disc so only the crescent is painted. */
    cairo_arc(cr, 31, 24, 11.5, 0, 6.283185307);
    cairo_save(cr);
    cairo_clip_preserve(cr);
    cairo_new_sub_path(cr);
    cairo_arc(cr, 35, 20.5, 9, 0, 6.283185307);
    cairo_set_source_rgb(cr, .97, .79, .49);
    cairo_fill(cr);
    cairo_restore(cr);

    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    static const double widths[] = {38, 27, 15, 7};
    for (size_t i = 0; i < sizeof widths / sizeof *widths; ++i) {
        double y = 38.5 + i * 4.1;
        cairo_move_to(cr, 32 - widths[i] / 2, y);
        cairo_line_to(cr, 32 + widths[i] / 2, y);
        cairo_set_source_rgba(cr, 1, .84, .59, 1.0 - i * .17);
        cairo_set_line_width(cr, 1.8 - i * .22);
        cairo_stroke(cr);
    }
    if (cairo_status(cr) == CAIRO_STATUS_SUCCESS) {
        cairo_surface_flush(surface);
        unsigned char *pixels = cairo_image_surface_get_data(surface);
        int stride = cairo_image_surface_get_stride(surface);
        uint32_t rgba[SIZE * SIZE];
        for (int y = 0; y < SIZE; ++y) {
            for (int x = 0; x < SIZE; ++x) {
                uint32_t argb;
                memcpy(&argb, pixels + y * stride + x * 4, sizeof argb);
                unsigned a = argb >> 24;
                unsigned r = (argb >> 16) & 255, g = (argb >> 8) & 255, b = argb & 255;
                if (a) {
                    r = (r * 255 + a / 2) / a;
                    g = (g * 255 + a / 2) / a;
                    b = (b * 255 + a / 2) / a;
                }
                rgba[y * SIZE + x] = (a << 24) | (r << 16) | (g << 8) | b;
            }
        }
        SDL_Surface *icon = SDL_CreateRGBSurfaceWithFormatFrom(rgba, SIZE, SIZE, 32, SIZE * 4,
                                                              SDL_PIXELFORMAT_ARGB8888);
        if (icon) {
            SDL_SetWindowIcon(win, icon);
            SDL_FreeSurface(icon);
        }
    }
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
}

static SDL_Rect studio_window_rect(const AppArgs *args, int primary, SDL_Rect bounds) {
    if (SDL_GetDisplayUsableBounds(primary, &bounds) != 0)
        SDL_GetDisplayBounds(primary, &bounds);
    SDL_Rect saved = {args->window_x, args->window_y, args->window_w, args->window_h};
    int64_t best = 0;
    if (args->has_window_geom) {
        for (int i = 0; i < SDL_GetNumVideoDisplays(); ++i) {
            SDL_Rect area;
            if (SDL_GetDisplayUsableBounds(i, &area) != 0) continue;
            int64_t right = SDL_min((int64_t)saved.x + saved.w, (int64_t)area.x + area.w);
            int64_t bottom = SDL_min((int64_t)saved.y + saved.h, (int64_t)area.y + area.h);
            int64_t w = right - SDL_max(saved.x, area.x), h = bottom - SDL_max(saved.y, area.y);
            if (w > 0 && h > 0 && w * h > best) {
                best = w * h;
                bounds = area;
            }
        }
    }
    int w = SDL_min(args->has_window_geom ? saved.w : 1280, bounds.w);
    int h = SDL_min(args->has_window_geom ? saved.h : 720, bounds.h);
    int x = best ? SDL_clamp(saved.x, bounds.x, bounds.x + bounds.w - w) : bounds.x + (bounds.w - w) / 2;
    int y = best ? SDL_clamp(saved.y, bounds.y, bounds.y + bounds.h - h) : bounds.y + (bounds.h - h) / 2;
    return (SDL_Rect){x, y, w, h};
}

static bool track_window_geometry(SDL_Window *win, AppArgs *geom) {
    Uint32 flags = SDL_GetWindowFlags(win);
    if (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) return false;
    bool fullscreen = (flags & SDL_WINDOW_FULLSCREEN) != 0;
    bool maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
    bool changed = fullscreen != geom->window_fullscreen;
    geom->window_fullscreen = fullscreen;
    /* Preserve the restore state when fullscreen was entered from maximized. */
    if (fullscreen) return changed;
    changed |= maximized != geom->window_maximized;
    geom->window_maximized = maximized;
    if (maximized) return changed;
    int x, y, w, h;
    SDL_GetWindowPosition(win, &x, &y);
    SDL_GetWindowSize(win, &w, &h);
    if (w < 640 || h < 400) return changed;
    changed |= !geom->has_window_geom || x != geom->window_x || y != geom->window_y ||
               w != geom->window_w || h != geom->window_h;
    geom->window_x = x;
    geom->window_y = y;
    geom->window_w = w;
    geom->window_h = h;
    geom->has_window_geom = true;
    return changed;
}

static bool send_stage_command(const char *command) {
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    if (!runtime || !*runtime) runtime = "/tmp";
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    if (snprintf(addr.sun_path, sizeof addr.sun_path, "%s/lull-stage.sock", runtime) >= (int)sizeof addr.sun_path)
        return false;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) return false;
    size_t len = strlen(command);
    bool sent = connect(fd, (struct sockaddr *)&addr, sizeof addr) == 0 &&
                send(fd, command, len, MSG_NOSIGNAL) == (ssize_t)len;
    close(fd);
    return sent;
}

static bool forward_studio_launch(const AppArgs *args) {
    if (!send_stage_command("raise\n")) return false;
    if (args->world_id[0]) {
        char cmd[80];
        snprintf(cmd, sizeof cmd, "world %s\n", args->world_id);
        send_stage_command(cmd);
    }
    if (args->with_tour) send_stage_command("tour open\n");
    else if (args->studio_open || args->with_gallery) send_stage_command("gallery open\n");
    return true;
}

static FunIPCServer *open_studio_ipc(void) {
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    if (!runtime || !*runtime) runtime = "/tmp";
    int fd = open(runtime, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return NULL;
    /* Serialize the bind/listen sequence with other direct Studio launches. */
    FunIPCServer *ipc = flock(fd, LOCK_EX) == 0 ? fun_ipc_create("lull-stage.sock") : NULL;
    close(fd);
    return ipc;
}

static pid_t spawn_lull(char *const argv[]) {
    char exe[512], local[sizeof exe + sizeof "/lull"] = {0};
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0) {
        exe[n] = 0;
        char *suffix = strstr(exe, "/engine/bin/lull-stage");
        if (suffix) {
            *suffix = 0;
            snprintf(local, sizeof local, "%s/lull", exe);
        }
    }

    posix_spawnattr_t attrs;
    if (posix_spawnattr_init(&attrs) != 0) return -1;
    posix_spawn_file_actions_t files;
    if (posix_spawn_file_actions_init(&files) != 0) {
        posix_spawnattr_destroy(&attrs);
        return -1;
    }
    int err = posix_spawnattr_setflags(&attrs, POSIX_SPAWN_SETSID);
    if (!err) err = posix_spawn_file_actions_addopen(&files, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    pid_t child = -1;
    if (!err) {
        err = local[0] ? posix_spawn(&child, local, &files, &attrs, argv, environ) : ENOENT;
        if (err == ENOENT) err = posix_spawnp(&child, "lull", &files, &attrs, argv, environ);
    }
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&attrs);
    return err ? -1 : child;
}

static void sync_studio_audio(FunAudioEngine *audio, const FunStudioControls *ctrl, const FunHUD *hud) {
    bool quiet = hud && fun_hud_is_tour_open(hud);
    fun_audio_set_capture_enabled(audio, ctrl->audio_reactive && !quiet);
    fun_audio_set_soundscape(audio, ctrl->sound_preset, ctrl->sound_volume, ctrl->sound_enabled && !quiet);
    fun_audio_set_layer2(audio, ctrl->sound_layer2, ctrl->sound_layer2_volume);
}

static void set_studio_tour(FunHUD *hud, FunStudioControls *ctrl, bool open) {
    if (open) {
        ctrl->zen_mode = ctrl->lab_open = ctrl->placard_open = false;
        fun_hud_set_gallery_open(hud, false);
        fun_hud_set_palette_open(hud, false);
        fun_hud_set_help_open(hud, false);
    }
    fun_hud_set_tour_open(hud, open);
    fun_hud_mark_dirty(hud);
}

static int run_interactive(AppArgs args) {
    if (args.wallpaper_mode && is_wayland_session()) {
        return run_wayland_wallpaper(args);
    }
    merge_studio_toml(&args);
    const char *software_env = getenv("LIBGL_ALWAYS_SOFTWARE");
    const bool software_rendering = software_env &&
                                    (!strcmp(software_env, "1") || !strcasecmp(software_env, "true"));
    const bool studio = !args.saver_mode && !args.wallpaper_mode;
    if (studio && (args.studio_open || args.with_gallery || args.with_tour)) args.windowed = true;
    const bool startup_fullscreen = studio && (args.has_window_geom ? args.window_fullscreen : !args.windowed);
    if (studio && forward_studio_launch(&args)) return 0;

    FunWorldCatalog cat;
    bool inc_hidden = (args.world_id[0] == '_');
    fun_world_scan(&cat, args.worlds_dir, inc_hidden);
    if (cat.count == 0) {
        /* Fallback: allow _calibration if no curated worlds exist yet */
        fun_world_scan(&cat, args.worlds_dir, true);
    }
    if (cat.count == 0) {
        fprintf(stderr, "lull-stage: no worlds found in %s\n", args.worlds_dir);
        return 1;
    }

    FunIPCServer *ipc = NULL;
    if (studio) {
        ipc = open_studio_ipc();
        if (!ipc) {
            if (forward_studio_launch(&args)) return 0;
            fprintf(stderr, "lull-stage: could not open Studio IPC socket\n");
            return 1;
        }
    }

    /* Set the window identity before SDL2 initializes either video backend. */
    SDL_setenv("SDL_VIDEO_X11_WMCLASS", "lull", 1);
    SDL_setenv("SDL_VIDEO_WAYLAND_WMCLASS", "lull", 1);
    /* Never let SDL2 kill KWin's desktop compositor (critical for Live Wallpaper & Plasma panel blur!) */
    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
    /* Critical for saver & wallpaper: prevent SDL2's X11 event pump from calling XResetScreenSaver()
       which resets Xorg's idle timer (xprintidle) with zero user input and triggers false dismissal! */
    if (args.saver_mode || args.wallpaper_mode) {
        SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "lull-stage: SDL_Init failed: %s\n", SDL_GetError());
        fun_ipc_destroy(ipc);
        return 1;
    }
    if (args.saver_mode || args.wallpaper_mode) {
        SDL_EnableScreenSaver();
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);

    Uint32 wflags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI;
    if (args.wallpaper_mode) {
        wflags |= SDL_WINDOW_BORDERLESS | SDL_WINDOW_HIDDEN;
    } else {
        wflags |= SDL_WINDOW_RESIZABLE;
        if (studio) wflags |= SDL_WINDOW_HIDDEN;
        else if (!args.windowed) wflags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
        if (args.saver_mode) wflags |= SDL_WINDOW_ALWAYS_ON_TOP | SDL_WINDOW_BORDERLESS;
    }

    /* Pick the highest-resolution connected display as primary so FBOs always render at native 1080p+
       instead of upscaling a 1440x810 scaled laptop screen onto a 1920x1080 external monitor! */
    SDL_Rect primary_bounds;
    int primary_disp = find_primary_display(&primary_bounds);
    SDL_Rect opening = studio ? studio_window_rect(&args, primary_disp, primary_bounds) : primary_bounds;
    if (!studio && !args.wallpaper_mode) {
        opening = (SDL_Rect){(int)SDL_WINDOWPOS_CENTERED_DISPLAY(primary_disp),
                             (int)SDL_WINDOWPOS_CENTERED_DISPLAY(primary_disp), 1280, 720};
    }
    AppArgs geometry = args;
    geometry.window_x = opening.x;
    geometry.window_y = opening.y;
    geometry.window_w = opening.w;
    geometry.window_h = opening.h;
    geometry.has_window_geom = opening.w >= 640 && opening.h >= 400;

    /* Seamless Desktop Curtain: grab a 1-frame desktop snapshot before window covers screen */
    uint8_t *curtain_rgba = NULL;
    int curtain_w = 0, curtain_h = 0;
    if (args.saver_mode && !args.windowed) {
        curtain_rgba = capture_x11_curtain(primary_bounds.x, primary_bounds.y, primary_bounds.w, primary_bounds.h);
        if (curtain_rgba) { curtain_w = primary_bounds.w; curtain_h = primary_bounds.h; }
    }

    SDL_Window *win = NULL;
    SDL_GLContext glctx = NULL;
    const int versions[] = {46, 45, 43, 33};
    for (size_t i = 0; i < sizeof versions / sizeof versions[0]; ++i) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, versions[i] / 10);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, versions[i] % 10);
        win = SDL_CreateWindow("Lull — Living Canvas",
                               opening.x, opening.y, opening.w, opening.h,
                               wflags | SDL_WINDOW_HIDDEN);
        if (win) {
            glctx = SDL_GL_CreateContext(win);
            if (glctx && SDL_GL_MakeCurrent(win, glctx) == 0) break;
            if (glctx) SDL_GL_DeleteContext(glctx);
            SDL_DestroyWindow(win);
            win = NULL;
        }
        fprintf(stderr, "lull-stage: OpenGL %d.%d window/context failed: %s\n",
                versions[i] / 10, versions[i] % 10, SDL_GetError());
    }
    if (!win) {
        free(curtain_rgba);
        fprintf(stderr, "lull-stage: could not create an OpenGL 3.3+ Core window (4.3+ required for compute worlds).\n");
        SDL_Quit();
        fun_ipc_destroy(ipc);
        return EX_CONFIG;
    }
    const Uint32 primary_win_id = SDL_GetWindowID(win);
    if (!args.wallpaper_mode) set_window_icon(win);
    x11_subscribe_root_events(win);
    if (args.wallpaper_mode) {
        attach_x11_wallpaper_layer(win, primary_bounds.x, primary_bounds.y, primary_bounds.w, primary_bounds.h);
        SDL_ShowWindow(win);
        finalize_x11_wallpaper_layer(win, primary_bounds.x, primary_bounds.y, primary_bounds.w, primary_bounds.h);
    } else if (studio || args.windowed) {
        SDL_SetWindowMinimumSize(win, SDL_min(640, opening.w), SDL_min(400, opening.h));
    }

    if ((wflags & SDL_WINDOW_HIDDEN) == 0) SDL_ShowWindow(win);

    /* Use nanosecond monotonic pacing instead of blocking SwapInterval(1), which on X11/KWin
       multi-monitor setups locks FPS to 60 Hz or half-rate across dual swaps. */
    SDL_GL_SetSwapInterval(0);

    if (!fun_gl_load((FunGLProcFn)SDL_GL_GetProcAddress)) {
        free(curtain_rgba);
        SDL_GL_DeleteContext(glctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        fun_ipc_destroy(ipc);
        return EX_CONFIG;
    }

    int dw = 1920, dh = 1080;
    SDL_GL_GetDrawableSize(win, &dw, &dh);

    FunPipeline pipe;
    if (!fun_pipeline_init(&pipe, dw, dh, args.shaders_dir)) {
        free(curtain_rgba);
        SDL_GL_DeleteContext(glctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        fun_ipc_destroy(ipc);
        return EX_CONFIG;
    }
    if (curtain_rgba) {
        fun_pipeline_seed_curtain_rgba(&pipe, curtain_rgba, curtain_w, curtain_h);
        free(curtain_rgba);
        curtain_rgba = NULL;
    }

    FunHUD *hud = fun_hud_create(args.theme_path, dw, dh);
    if (!hud) {
        fun_pipeline_destroy(&pipe);
        SDL_GL_DeleteContext(glctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        fun_ipc_destroy(ipc);
        return 1;
    }
    if (args.init_tab > 0) fun_hud_set_inspector_tab(hud, args.init_tab);
    apply_favorites_csv(&cat, args.favorites);
    load_world_params_toml(&cat);

    FunAudioEngine *audio_eng = fun_audio_create(!args.wallpaper_mode, true);
    FunLiveState sys;
    fun_sys_init(&sys, args.lat, args.lon);

    int cur_idx = 0;
    if (args.world_id[0]) {
        int found = fun_world_find(&cat, args.world_id);
        if (found >= 0) cur_idx = found;
    }

    int disp_idx = SDL_GetWindowDisplayIndex(win);
    if (disp_idx < 0) disp_idx = 0;
    int display_hz = query_window_refresh_hz(win, 60);

    FunMultiMonMode init_mm = multi_monitor_mode(args.multi_monitor);

    FunStudioControls ctrl = studio_controls(args, &cat.items[cur_idx], display_hz);
    if (!args.world_id[0]) {
        int next = pick_next_world(&cat, -1, &ctrl, sys.hour);
        if (next >= 0) cur_idx = next;
        if (ctrl.sound_auto) ctrl.sound_preset = cat.items[cur_idx].sound_preset;
    }
    ctrl.ambient_active = sys.ambient_active;
    ctrl.playlist_world_count = playlist_count(&cat, &ctrl, sys.hour);
    ctrl.rotation_remaining_sec = fmax(0.0, ctrl.rotate_minutes * 60.0);
    bool open_tour = studio && (args.with_tour ||
        (!ctrl.onboarding_completed && !args.no_tour && !args.with_gallery &&
         !args.with_palette && !args.with_lab && !args.with_placard));
    fun_hud_set_gallery_open(hud, studio && !open_tour && (args.studio_open || args.with_gallery));
    if (studio) fun_hud_set_palette_open(hud, args.with_palette && !open_tour);
    if (open_tour) fun_hud_set_tour_open(hud, true);
    load_idle_settings_toml(&ctrl.idle_enabled, &ctrl.idle_minutes);
    format_wallpaper_status_line(win, ctrl.wallpaper_active, ctrl.wallpaper_status_line, sizeof ctrl.wallpaper_status_line);
    SDL_GL_MakeCurrent(win, glctx);

    char wp_wm_name[96] = "X11";
    if (args.wallpaper_mode) x11_detect_wm_name(win, wp_wm_name, sizeof wp_wm_name);
    const char *wp_layer_role = (strstr(wp_wm_name, "KWin") || strstr(wp_wm_name, "kwin"))
        ? "ewmh_below_clickthrough" : "ewmh_desktop_clickthrough";
    bool wp_sec_occluded[4] = {0};
    bool gpu_paused = false;

    FunWorldGPU gpu;
    memset(&gpu, 0, sizeof(gpu));
    if (!fun_world_gpu_load(&gpu, &cat.items[cur_idx], cur_idx, args.shaders_dir, pipe.fullscreen_vert)) {
        fprintf(stderr, "lull-stage: failed loading %s: %s\n", cat.items[cur_idx].id, gpu.last_error);
        fun_world_gpu_destroy(&gpu);
        if (audio_eng) fun_audio_destroy(audio_eng);
        fun_hud_destroy(hud);
        fun_pipeline_destroy(&pipe);
        SDL_GL_DeleteContext(glctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        fun_ipc_destroy(ipc);
        return EX_CONFIG;
    }
    if (ctrl.terrarium_memory) fun_pipeline_load_sim_state(&pipe, &gpu, cat.items[cur_idx].id);

    /* Secondary monitor windows (shared GL context for zero-cost mirror blit or saver curtain) */
    SDL_Window *sec_wins[4] = {0};
    bool sec_visible[4] = {0};
    int sec_count = 0;
    int num_displays = SDL_GetNumVideoDisplays();
    if ((studio ? (startup_fullscreen || !args.windowed) : !args.windowed) && num_displays > 1 && !(args.wallpaper_mode && init_mm == FUN_MULTIMON_PRIMARY)) {
        for (int di = 0; di < num_displays && sec_count < 4; ++di) {
            if (di == disp_idx) continue;
            SDL_Rect bounds;
            if (SDL_GetDisplayBounds(di, &bounds) != 0) continue;
            Uint32 sflags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_BORDERLESS;
            if (args.wallpaper_mode) {
                sflags |= SDL_WINDOW_HIDDEN;
            } else {
                sflags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
                if (args.saver_mode) sflags |= SDL_WINDOW_ALWAYS_ON_TOP;
            }
            bool show_now = args.wallpaper_mode || (init_mm != FUN_MULTIMON_PRIMARY || args.saver_mode);
            if (studio) show_now = false;
            if (!show_now) sflags |= SDL_WINDOW_HIDDEN;
            SDL_Window *sw = SDL_CreateWindow("Lull — Living Canvas",
                                              bounds.x, bounds.y, bounds.w, bounds.h, sflags);
            if (sw) {
                if (!args.wallpaper_mode) set_window_icon(sw);
                if (args.wallpaper_mode) {
                    attach_x11_wallpaper_layer(sw, bounds.x, bounds.y, bounds.w, bounds.h);
                    SDL_ShowWindow(sw);
                    finalize_x11_wallpaper_layer(sw, bounds.x, bounds.y, bounds.w, bounds.h);
                }
                /* GLX swap interval is per-drawable; disable VSync on secondary window too so dual-swap never halves FPS */
                SDL_GL_MakeCurrent(sw, glctx);
                SDL_GL_SetSwapInterval(0);
                sec_visible[sec_count] = show_now;
                sec_wins[sec_count++] = sw;
            }
        }
        SDL_GL_MakeCurrent(win, glctx);
        SDL_GL_SetSwapInterval(0);
        if (args.saver_mode) SDL_RaiseWindow(win);
    }

    /* World visit history ring buffer (Backspace to revisit previous worlds) */
    int history[16];
    int history_len = 0;

    /* Optional lazy companion pipeline + world + secondary clock HUD for Display 2 Pair mode */
    FunPipeline pair_pipe;
    FunHUD *pair_hud = NULL;
    bool pair_pipe_ready = false;
    FunWorldGPU pair_gpu;
    memset(&pair_gpu, 0, sizeof(pair_gpu));
    int pair_idx = -1;

    float amber_cur = 0.0f;
    float room_light_cur = 0.0f;
    float media_tint_cur[4] = {0.95f, 0.82f, 0.62f, 0.0f};
    float touch_u = 0.5f, touch_v = 0.5f, touch_rad = 0.0f, touch_energy = 0.0f;
    bool  touch_down = false;
    bool  exiting_curtain = false;
    float exit_fade = 0.0f;
    bool  prev_on_battery = sys.on_battery;
    FunPacingMode ac_pacing_saved = ctrl.pacing_mode;
    double next_ambilight = 0.0;
    double next_occlude = 0.0;
    bool   wp_occluded = false;
    if (studio && !args.studio_open && !args.with_gallery && !open_tour) {
        fun_hud_show_toast(hud, &cat.items[cur_idx]);
    }
    sync_studio_audio(audio_eng, &ctrl, hud);

    if (!studio)
        ipc = fun_ipc_create(args.wallpaper_mode ? "lull-wallpaper.sock" : "lull-saver.sock");
    ExportJob export_job;
    memset(&export_job, 0, sizeof export_job);
    export_job.pid = -1;
    export_job.err_fd = -1;

    static const Uint8 blank_cursor_bits[8] = {0};
    SDL_Cursor *blank_sdl_cursor = SDL_CreateCursor(blank_cursor_bits, blank_cursor_bits, 8, 8, 0, 0);
    SDL_Cursor *default_sdl_cursor = SDL_GetDefaultCursor();

    #define APPLY_STAGE_CURSOR(HIDE) do { \
        bool _h = (HIDE); \
        if (_h && blank_sdl_cursor) SDL_SetCursor(blank_sdl_cursor); \
        else if (!_h && default_sdl_cursor) SDL_SetCursor(default_sdl_cursor); \
        SDL_ShowCursor(_h ? SDL_DISABLE : SDL_ENABLE); \
        x11_set_window_cursor_hidden(win, _h); \
        for (int _si = 0; _si < sec_count; ++_si) { \
            if (sec_wins[_si]) x11_set_window_cursor_hidden(sec_wins[_si], _h); \
        } \
    } while (0)

    if (args.saver_mode) {
        SDL_PumpEvents();
        APPLY_STAGE_CURSOR(true);
    }

    double t_start = mono_now();
    double t_prev = t_start;
    double next_frame_deadline = t_start;
    double world_start = t_start;
    double reload_check = t_start;
    double thermal_check = t_start;
    double cool_since = t_start;
    double last_mouse_move = t_start;
    double save_pending_at = 0.0;
    bool   save_pending = false;
    double world_elapsed = 0.0;
    double fps_smooth = (double)ctrl.effective_hz;
    FunPacingMode prev_pacing = ctrl.pacing_mode;
    float  mouse_u = 0.5f, mouse_v = 0.5f;
    float  para_x = 0.0f, para_y = 0.0f;
    bool   saver_ready = false;
    double saver_ready_at = 0.0;
    int    saver_gx0 = 0, saver_gy0 = 0;
    bool first_frame_pending = studio;
    bool raise_after_show = false;
    bool minimized = false, hidden = false, occluded = false, dpms_off = false;
    bool is_fullscreen = !studio && !args.windowed && !args.wallpaper_mode;
    bool geometry_pending = studio;
    double geometry_save_at = t_start + 0.55;
    double rotation_interval = ctrl.rotate_minutes;
    bool tour_was_open = open_tour;
    pid_t saver_child = -1, ambient_child = -1, diagnostics_child = -1;
    double ambient_optimistic_until = 0.0;
    bool   cursor_hidden = args.saver_mode;
    int    thermal_tier = 0; /* 0 = full res, 1 = 0.85x scale + step down, 2 = 0.75x scale + silent divisor */

    while (!atomic_load(&g_quit)) {
        if (g_wallpaper_child > 0 && waitpid(g_wallpaper_child, NULL, WNOHANG) > 0) {
            g_wallpaper_child = -1;
        }
        if (g_classic_settings_child > 0 && waitpid(g_classic_settings_child, NULL, WNOHANG) > 0) {
            g_classic_settings_child = -1;
        }
        if (poll_bg_export(&export_job, ctrl.lab_notice, sizeof ctrl.lab_notice)) {
            fun_hud_mark_dirty(hud);
        }

        if (saver_child > 0 && waitpid(saver_child, NULL, WNOHANG) != 0) saver_child = -1;
        if (ambient_child > 0 && waitpid(ambient_child, NULL, WNOHANG) != 0) ambient_child = -1;
        if (diagnostics_child > 0) {
            int status;
            pid_t done = waitpid(diagnostics_child, &status, WNOHANG);
            if (done > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0) {
                bool copied = false;
                char cache_dir[384], diag_path[512];
                if (fun_sys_cache_dir(cache_dir, sizeof cache_dir)) {
                    snprintf(diag_path, sizeof diag_path, "%s/lull-diagnostics.txt", cache_dir);
                    char *diag_txt = fun_read_text_file(diag_path, NULL);
                    if (diag_txt) {
                        copied = (SDL_SetClipboardText(diag_txt) == 0);
                        free(diag_txt);
                    }
                }
                snprintf(ctrl.status_notice, sizeof ctrl.status_notice, "%s",
                         copied ? "Diagnostics copied & saved" : "Diagnostics saved to cache");
                fun_hud_show_notice(hud, "Diagnostics ready",
                                    copied ? "Copied to clipboard & saved to ~/.cache/lull/lull-diagnostics.txt"
                                           : "Saved to ~/.cache/lull/lull-diagnostics.txt");
            } else if (done != 0) {
                snprintf(ctrl.status_notice, sizeof ctrl.status_notice, "Diagnostics command failed");
                fun_hud_mark_dirty(hud);
            }
            if (done != 0) diagnostics_child = -1;
        }

        int ww = dw, wh = dh;
        SDL_GetWindowSize(win, &ww, &wh);
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        float sx = (ww > 0) ? ((float)dw / (float)ww) : 1.0f;
        float sy = (wh > 0) ? ((float)dh / (float)wh) : 1.0f;
        int cur_disp = SDL_GetWindowDisplayIndex(win);
        if (cur_disp >= 0 && cur_disp != disp_idx) {
            disp_idx = cur_disp;
            display_hz = query_window_refresh_hz(win, display_hz);
            ctrl.display_hz = display_hz;
        }

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) { atomic_store(&g_quit, 1); break; }
            if (ev.type == SDL_WINDOWEVENT) {
                /* A compositor (especially KWin/XWayland) can assign or restore the pointer
                   when the window maps, gains focus, or the pointer enters any output.
                   Re-apply both SDL and X11 blank cursors whenever cursor_hidden is active. */
                if (cursor_hidden && (ev.window.event == SDL_WINDOWEVENT_ENTER ||
                                      ev.window.event == SDL_WINDOWEVENT_SHOWN ||
                                      ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED ||
                                      ev.window.event == SDL_WINDOWEVENT_EXPOSED)) {
                    APPLY_STAGE_CURSOR(true);
                }
                if (ev.window.windowID != primary_win_id) continue;
                switch (ev.window.event) {
                case SDL_WINDOWEVENT_CLOSE:
                    atomic_store(&g_quit, 1);
                    break;
                case SDL_WINDOWEVENT_MINIMIZED:
                    minimized = true;
                    break;
                case SDL_WINDOWEVENT_RESTORED:
                    minimized = false;
                    next_occlude = 0.0;
                    break;
                case SDL_WINDOWEVENT_HIDDEN:
                    hidden = !first_frame_pending;
                    break;
                case SDL_WINDOWEVENT_SHOWN:
                    hidden = false;
                    next_occlude = 0.0;
                    break;
                case SDL_WINDOWEVENT_EXPOSED:
                    next_occlude = 0.0;
                    fun_hud_mark_dirty(hud);
                    break;
                case SDL_WINDOWEVENT_DISPLAY_CHANGED:
                case SDL_WINDOWEVENT_MOVED:
                case SDL_WINDOWEVENT_RESIZED:
                    display_hz = query_window_refresh_hz(win, display_hz);
                    ctrl.display_hz = display_hz;
                    break;
                default:
                    break;
                }
            }
            if (args.saver_mode) {
                /* Wait until first presented frame + brief settle so X11 map/crossing noise never self-dismisses */
                if (!saver_ready || (mono_now() - saver_ready_at) < 0.45) {
                    continue;
                }
                if (ev.type == SDL_KEYDOWN || ev.type == SDL_MOUSEBUTTONDOWN) {
                    exiting_curtain = true; break;
                }
                if (ev.type == SDL_MOUSEMOTION) {
                    int gx = 0, gy = 0;
                    SDL_GetGlobalMouseState(&gx, &gy);
                    if (abs(gx - saver_gx0) > 12 || abs(gy - saver_gy0) > 12) {
                        exiting_curtain = true; break;
                    }
                }
                continue;
            }
            if (args.wallpaper_mode) continue;

            /* Scale logical window mouse coordinates to physical drawable pixels */
            SDL_Event scaled = ev;
            if (ev.type == SDL_MOUSEMOTION) {
                last_mouse_move = mono_now();
                if (cursor_hidden && !ctrl.zen_mode) {
                    APPLY_STAGE_CURSOR(false);
                    cursor_hidden = false;
                }
                scaled.motion.x = (Sint32)roundf((float)ev.motion.x * sx);
                scaled.motion.y = (Sint32)roundf((float)ev.motion.y * sy);
                mouse_u = fmaxf(0.0f, fminf(1.0f, (float)scaled.motion.x / fmaxf((float)dw, 1.0f)));
                mouse_v = fmaxf(0.0f, fminf(1.0f, 1.0f - (float)scaled.motion.y / fmaxf((float)dh, 1.0f)));
                if (touch_down && ctrl.touch_canvas && !fun_hud_is_gallery_open(hud) && !fun_hud_is_palette_open(hud)) {
                    touch_u = mouse_u;
                    touch_v = mouse_v;
                    touch_energy = fminf(1.0f, touch_energy + 0.35f);
                    if (touch_rad > 0.22f) touch_rad = 0.02f;
                }
            } else if (ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEBUTTONUP) {
                last_mouse_move = mono_now();
                scaled.button.x = (Sint32)roundf((float)ev.button.x * sx);
                scaled.button.y = (Sint32)roundf((float)ev.button.y * sy);
                if (ev.button.button == SDL_BUTTON_LEFT) {
                    touch_down = (ev.type == SDL_MOUSEBUTTONDOWN);
                    if (touch_down && ctrl.touch_canvas && !fun_hud_is_gallery_open(hud) && !fun_hud_is_palette_open(hud)) {
                        touch_u = fmaxf(0.0f, fminf(1.0f, (float)scaled.button.x / fmaxf((float)dw, 1.0f)));
                        touch_v = fmaxf(0.0f, fminf(1.0f, 1.0f - (float)scaled.button.y / fmaxf((float)dh, 1.0f)));
                        touch_rad = 0.01f;
                        touch_energy = 1.0f;
                    }
                }
            }

            bool was_palette = fun_hud_is_palette_open(hud);
            bool was_help = fun_hud_is_help_open(hud);
            bool was_tour = fun_hud_is_tour_open(hud);
            bool ctrl_changed = false;
            int picked = fun_hud_handle_event(hud, &scaled, &cat, cur_idx, &ctrl, &ctrl_changed);
            if (ctrl_changed) {
                if (ctrl.ui_clicks && audio_eng) fun_audio_trigger_click(audio_eng, 640.0f);
                if (ctrl.pending_wallpaper_toggle) {
                    ctrl.pending_wallpaper_toggle = false;
                    ctrl.wallpaper_active = !ctrl.wallpaper_active;
                    trigger_wallpaper_toggle(ctrl.wallpaper_active, cat.items[cur_idx].id);
                    format_wallpaper_status_line(win, ctrl.wallpaper_active, ctrl.wallpaper_status_line, sizeof ctrl.wallpaper_status_line);
                    SDL_GL_MakeCurrent(win, glctx);
                }
                if (ctrl.pending_idle_save) {
                    ctrl.pending_idle_save = false;
                    save_idle_settings_toml(ctrl.idle_enabled, ctrl.idle_minutes);
                    if (ctrl.idle_enabled) fun_sys_idle_autostart();
                }
                if (ctrl.pending_open_classic_settings) {
                    ctrl.pending_open_classic_settings = false;
                    launch_classic_settings_detached();
                }
                if (ctrl.pending_reset_world_params) {
                    ctrl.pending_reset_world_params = false;
                    save_world_params_toml(&cat);
                }
                if (ctrl.pending_fresh_seed) {
                    ctrl.pending_fresh_seed = false;
                    fun_pipeline_clear_saved_sim_state(cat.items[cur_idx].id);
                    fun_pipeline_clear_sim(&pipe);
                    world_elapsed = 0.0;
                    fun_world_gpu_load(&gpu, &cat.items[cur_idx], cur_idx, args.shaders_dir, pipe.fullscreen_vert);
                    snprintf(ctrl.lab_notice, sizeof ctrl.lab_notice, "Fresh simulation seed initialized");
                }
                if (ctrl.pending_fork_world) {
                    ctrl.pending_fork_world = false;
                    char new_id[96] = {0};
                    if (fork_world_to_user_dir(&cat.items[cur_idx], new_id, sizeof new_id)) {
                        snprintf(ctrl.lab_notice, sizeof ctrl.lab_notice, "Cloned to ~/.config/lull/worlds/%s", new_id);
                    } else {
                        snprintf(ctrl.lab_notice, sizeof ctrl.lab_notice, "Clone failed");
                    }
                }
                if (ctrl.pending_export_4k) {
                    ctrl.pending_export_4k = false;
                    start_bg_export(&export_job, &args, cat.items[cur_idx].id, false, ctrl.lab_notice, sizeof ctrl.lab_notice);
                    fun_hud_mark_dirty(hud);
                }
                if (ctrl.pending_export_mp4) {
                    ctrl.pending_export_mp4 = false;
                    start_bg_export(&export_job, &args, cat.items[cur_idx].id, true, ctrl.lab_notice, sizeof ctrl.lab_notice);
                    fun_hud_mark_dirty(hud);
                }
                if (ctrl.sound_auto) ctrl.sound_preset = cat.items[cur_idx].sound_preset;
                sync_studio_audio(audio_eng, &ctrl, hud);
                if (!args.saver_mode) {
                    save_pending = true;
                    save_pending_at = mono_now() + 0.55;
                }
            }
            bool can_crossfade = !first_frame_pending && !gpu_paused && !minimized && !hidden && !occluded && !dpms_off;
            if (picked >= 0 && picked != cur_idx && picked < cat.count) {
                switch_world_tx(&pipe, &gpu, &cat, &cur_idx, picked, args.shaders_dir,
                                &ctrl, audio_eng, hud, history, &history_len, true,
                                &world_elapsed, &world_start, mono_now(), true, true, can_crossfade);
            }

            if (was_palette || was_help || was_tour) continue; /* Overlay consumes its own keys. */

            if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                SDL_Keycode sym = ev.key.keysym.sym;
                SDL_Keymod mods = (SDL_Keymod)ev.key.keysym.mod;
                bool gallery_open = fun_hud_is_gallery_open(hud);
                bool help_open = fun_hud_is_help_open(hud);
                if (sym == SDLK_QUESTION || sym == SDLK_F1 || ((mods & KMOD_SHIFT) && sym == SDLK_SLASH)) {
                    ctrl.zen_mode = false;
                    fun_hud_set_help_open(hud, !help_open);
                } else if (sym == SDLK_SLASH || ((mods & KMOD_CTRL) && sym == SDLK_k)) {
                    ctrl.zen_mode = false;
                    fun_hud_set_help_open(hud, false);
                    fun_hud_set_palette_open(hud, !fun_hud_is_palette_open(hud));
                } else if (sym == SDLK_ESCAPE) {
                    if (help_open) fun_hud_set_help_open(hud, false);
                    else if (fun_hud_is_palette_open(hud)) fun_hud_set_palette_open(hud, false);
                    else if (ctrl.lab_open) ctrl.lab_open = false;
                    else if (ctrl.placard_open) ctrl.placard_open = false;
                    else if (gallery_open) fun_hud_set_gallery_open(hud, false);
                    else if (ctrl.zen_mode) ctrl.zen_mode = false;
                    else { atomic_store(&g_quit, 1); break; }
                } else if (help_open) {
                    if (sym == SDLK_q) fun_hud_set_help_open(hud, false);
                } else if (sym == SDLK_n && !gallery_open) {
                    ctrl.amber_mode = (FunAmberMode)(((int)ctrl.amber_mode + 1) % FUN_AMBER_COUNT);
                    save_pending = true; save_pending_at = mono_now() + 0.55;
                } else if (sym == SDLK_i && !gallery_open) {
                    ctrl.zen_mode = false;
                    ctrl.placard_open = !ctrl.placard_open;
                    if (ctrl.placard_open) { ctrl.lab_open = false; fun_hud_set_gallery_open(hud, false); }
                } else if (sym == SDLK_l && !gallery_open) {
                    ctrl.zen_mode = false;
                    ctrl.lab_open = !ctrl.lab_open;
                    if (ctrl.lab_open) { ctrl.placard_open = false; fun_hud_set_gallery_open(hud, false); }
                } else if (sym == SDLK_BACKSPACE && !gallery_open && history_len > 0) {
                    int prev_idx = history[history_len - 1];
                    if (prev_idx >= 0 && prev_idx < cat.count && prev_idx != cur_idx) {
                        if (switch_world_tx(&pipe, &gpu, &cat, &cur_idx, prev_idx, args.shaders_dir,
                                            &ctrl, audio_eng, hud, history, &history_len, false,
                                            &world_elapsed, &world_start, mono_now(), true, false, can_crossfade)) {
                            history_len--;
                            ctrl.history_depth = history_len;
                        }
                    }
                } else if (sym == SDLK_q && !gallery_open) {
                    atomic_store(&g_quit, 1); break;
                } else if (sym == SDLK_g) {
                    ctrl.zen_mode = false;
                    fun_hud_set_gallery_open(hud, !gallery_open);
                } else if (sym == SDLK_TAB && !gallery_open) {
                    /* Tab opens Gallery when closed; when Gallery is open, Tab navigates panes/focus */
                    ctrl.zen_mode = false;
                    fun_hud_set_gallery_open(hud, true);
                } else if (sym == SDLK_h && !gallery_open) {
                    ctrl.zen_mode = !ctrl.zen_mode;
                    if (ctrl.zen_mode) {
                        fun_hud_set_gallery_open(hud, false);
                        fun_hud_set_palette_open(hud, false);
                        fun_hud_set_help_open(hud, false);
                    }
                } else if (sym == SDLK_AUDIOPLAY || (!gallery_open && sym == SDLK_p)) {
                    fun_sys_media_command("play-pause", sys.media_player);
                } else if (sym == SDLK_AUDIOPREV || (!gallery_open && sym == SDLK_COMMA)) {
                    fun_sys_media_command("previous", sys.media_player);
                } else if (sym == SDLK_AUDIONEXT || (!gallery_open && sym == SDLK_PERIOD)) {
                    fun_sys_media_command("next", sys.media_player);
                } else if (!gallery_open && (sym == SDLK_SPACE || sym == SDLK_RIGHT)) {
                    if (cat.count > 1) {
                        int nxt = (ctrl.day_arc || (ctrl.playlist[0] && strcmp(ctrl.playlist, "all") != 0))
                                ? pick_next_world(&cat, cur_idx, &ctrl, sys.hour)
                                : (cur_idx + 1) % cat.count;
                        switch_world_tx(&pipe, &gpu, &cat, &cur_idx, nxt, args.shaders_dir,
                                        &ctrl, audio_eng, hud, history, &history_len, true,
                                        &world_elapsed, &world_start, mono_now(), true, false, can_crossfade);
                    }
                } else if (!gallery_open && sym == SDLK_LEFT) {
                    if (cat.count > 1) {
                        int nxt = (cur_idx - 1 + cat.count) % cat.count;
                        switch_world_tx(&pipe, &gpu, &cat, &cur_idx, nxt, args.shaders_dir,
                                        &ctrl, audio_eng, hud, history, &history_len, true,
                                        &world_elapsed, &world_start, mono_now(), true, false, can_crossfade);
                    }
                } else if (sym == SDLK_c && !gallery_open) {
                    ctrl.zen_mode = false;
                    ctrl.clock_mode = (FunClockMode)((ctrl.clock_mode + 1) % 3);
                    ctrl.show_clock = ctrl.clock_mode != FUN_CLOCK_MODE_OFF;
                    save_pending = true; save_pending_at = mono_now() + 0.55;
                } else if (sym == SDLK_m && !gallery_open) {
                    ctrl.media_mode = (FunMediaMode)(((int)ctrl.media_mode + 1) % FUN_MEDIA_COUNT);
                    ctrl.show_media = (ctrl.media_mode != FUN_MEDIA_OFF);
                    save_pending = true; save_pending_at = mono_now() + 0.55;
                } else if (sym == SDLK_a && !gallery_open) {
                    ctrl.sound_enabled = !ctrl.sound_enabled;
                    sync_studio_audio(audio_eng, &ctrl, hud);
                    save_pending = true; save_pending_at = mono_now() + 0.55;
                } else if (sym == SDLK_t && !gallery_open) {
                    ctrl.focus_active = !ctrl.focus_active;
                    if (ctrl.focus_active) {
                        ctrl.focus_total_sec = 25.0 * 60.0;
                        ctrl.focus_remaining_sec = ctrl.focus_total_sec;
                    }
                } else if (sym == SDLK_f && !gallery_open) {
                    if (studio && !first_frame_pending) track_window_geometry(win, &geometry);
                    SDL_SetWindowFullscreen(win, is_fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                } else if (sym == SDLK_r && !gallery_open) {
                    fun_pipeline_clear_sim(&pipe);
                    world_elapsed = 0.0;
                    fun_world_gpu_load(&gpu, &cat.items[cur_idx], cur_idx, args.shaders_dir, pipe.fullscreen_vert);
                    fun_hud_reload_theme(hud, args.theme_path);
                }
            }
        }

        double now = mono_now();
        Uint32 flags = SDL_GetWindowFlags(win);
        if (!first_frame_pending) {
            minimized = (flags & SDL_WINDOW_MINIMIZED) != 0;
            hidden = (flags & SDL_WINDOW_HIDDEN) != 0;
        }
        is_fullscreen = (flags & SDL_WINDOW_FULLSCREEN) != 0;
        if (studio && !first_frame_pending && track_window_geometry(win, &geometry)) {
            geometry_pending = true;
            geometry_save_at = now + 0.55;
        }

        bool stack_changed = x11_poll_root_stack_changed(win);
        if (stack_changed || now >= next_occlude) {
            dpms_off = x11_dpms_is_off(win);
            if (args.wallpaper_mode) {
                const SDL_Window *all_wp[5] = {win};
                for (int si = 0; si < sec_count; ++si) all_wp[si + 1] = sec_wins[si];
                wp_occluded = x11_output_occluded(win, all_wp, sec_count + 1, NULL);
                for (int si = 0; si < sec_count; ++si)
                    wp_sec_occluded[si] = !sec_visible[si] || x11_output_occluded(sec_wins[si], all_wp, sec_count + 1, NULL);
            } else if (studio) {
                occluded = !first_frame_pending && !minimized && !hidden && x11_window_fully_occluded(win);
            }
            next_occlude = now + 0.5;
        }
        if (args.wallpaper_mode) {
            occluded = wp_occluded;
            for (int si = 0; si < sec_count; ++si)
                if (sec_visible[si] && !wp_sec_occluded[si]) occluded = false;
        }
        const char *pause_reason = minimized ? "minimized" : hidden ? "hidden" :
                                   dpms_off ? "dpms" : occluded ? "occluded" : "";

        fun_sys_update(&sys, now - t_start, args.lat, args.lon);
        if (now >= ambient_optimistic_until) ctrl.ambient_active = sys.ambient_active;
        if (audio_eng) {
            fun_audio_set_external_duck(audio_eng, sys.media_playing);
            if (sys.weather_valid)
                fun_audio_set_weather(audio_eng, sys.weather_precip, fminf(1.0f, sys.weather_wind_kmh / 45.0f));
        }
        if (ctrl.pending_start_saver) {
            ctrl.pending_start_saver = false;
            char *command[] = {"lull", "--saver", NULL};
            if (saver_child <= 0) saver_child = spawn_lull(command);
        }
        if (ctrl.pending_ambient_toggle) {
            ctrl.pending_ambient_toggle = false;
            char *command[] = {"lull", "--ambient", "--toggle", NULL};
            if (ambient_child <= 0 && (ambient_child = spawn_lull(command)) > 0) {
                ctrl.ambient_active = !ctrl.ambient_active;
                ambient_optimistic_until = now + 2.0;
            }
        }
        if (ctrl.pending_copy_diagnostics) {
            ctrl.pending_copy_diagnostics = false;
            char *command[] = {"lull", "diagnostics", "--save", NULL};
            if (diagnostics_child <= 0) diagnostics_child = spawn_lull(command);
            snprintf(ctrl.status_notice, sizeof ctrl.status_notice, "%s",
                     diagnostics_child > 0 ? "Preparing diagnostics…" : "Could not start diagnostics");
            fun_hud_mark_dirty(hud);
        }
        if (ctrl.pending_reset_all_prefs) {
            AppArgs defaults;
            default_args(&defaults);
            defaults.onboarding_completed = true;
            defaults.wallpaper_active = ctrl.wallpaper_active;
            ctrl = studio_controls(defaults, &cat.items[cur_idx], display_hz);
            ctrl.ambient_active = sys.ambient_active;
            prev_on_battery = false;
            ac_pacing_saved = ctrl.pacing_mode;
            for (int i = 0; i < cat.count; ++i) {
                FunWorldMeta *meta = &cat.items[i];
                meta->favorite = false;
                for (int j = 0; j < meta->param_count; ++j)
                    meta->params[j].value = meta->params[j].default_val;
            }
            bool saved_studio = save_studio_toml(&ctrl, &cat);
            bool saved_worlds = save_world_params_toml(&cat);
            bool saved_idle = save_idle_settings_toml(ctrl.idle_enabled, ctrl.idle_minutes);
            save_pending = !saved_studio || !saved_worlds;
            if (save_pending) save_pending_at = now + 0.55;
            world_start = now;
            sync_studio_audio(audio_eng, &ctrl, hud);
            bool saved = !save_pending && saved_idle;
            snprintf(ctrl.status_notice, sizeof ctrl.status_notice, "%s",
                     saved ? "Preferences reset" : "Could not save all default settings");
            fun_hud_show_notice(hud, saved ? "Preferences reset" : "Could not save all settings",
                                saved ? "Restored default Studio settings" : "Defaults applied for this session");
        }
        if (ctrl.pending_open_tour) {
            ctrl.pending_open_tour = false;
            set_studio_tour(hud, &ctrl, true);
        }
        if (ctrl.pending_onboarding_save) {
            ctrl.pending_onboarding_save = false;
            save_studio_toml(&ctrl, &cat);
        }
        if (tour_was_open != fun_hud_is_tour_open(hud)) {
            tour_was_open = fun_hud_is_tour_open(hud);
            sync_studio_audio(audio_eng, &ctrl, hud);
        }
        if (rotation_interval != ctrl.rotate_minutes) {
            rotation_interval = ctrl.rotate_minutes;
            world_start = now;
        }
        ctrl.playlist_world_count = playlist_count(&cat, &ctrl, sys.hour);
        ctrl.rotation_remaining_sec = fmax(0.0, ctrl.rotate_minutes * 60.0 - (now - world_start));

        /* Auto-hide cursor in --saver, Zen mode, or once fullscreen UI fades (4.0s stillness) */
        bool win_is_fs = is_fullscreen ||
                         ((SDL_GetWindowFlags(win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP)) != 0);
        bool want_hide_cursor = args.saver_mode ||
                                (!fun_hud_is_gallery_open(hud) && (ctrl.zen_mode || (win_is_fs && (now - last_mouse_move) >= 4.0)));
        if (want_hide_cursor != cursor_hidden) {
            APPLY_STAGE_CURSOR(want_hide_cursor);
            cursor_hidden = want_hide_cursor;
        }

        if (args.saver_mode && args.sleep_handoff_minutes > 0.0f &&
            (now - t_start) >= (double)args.sleep_handoff_minutes * 60.0) {
            atomic_store(&g_quit, 1);
            break;
        }
        double real_dt = now - t_prev;
        if (real_dt < 0.0005) real_dt = 0.0005;
        double dt = real_dt > 0.1 ? 0.1 : real_dt;
        t_prev = now;
        if (real_dt < 1.0) {
            fps_smooth = fps_smooth * 0.80 + (1.0 / real_dt) * 0.20;
        }
        /* Update focus countdown even if rendering is suspended. */
        if (ctrl.focus_active) {
            ctrl.focus_remaining_sec -= real_dt;
            if (ctrl.focus_remaining_sec <= 0.0) {
                ctrl.focus_remaining_sec = 0.0;
                ctrl.focus_active = false;
                if (audio_eng) fun_audio_trigger_chime(audio_eng);
            }
        }

        /* Debounced atomic persistence to studio.toml + world_params.toml */
        if (studio && save_pending && now >= save_pending_at) {
            bool saved_studio = save_studio_toml(&ctrl, &cat);
            bool saved_worlds = save_world_params_toml(&cat);
            save_pending = !saved_studio || !saved_worlds;
            save_pending_at = now + 0.55;
        }

        if (geometry_pending && !first_frame_pending && now >= geometry_save_at) {
            if (save_studio_geometry_toml(&geometry, ctrl.onboarding_completed)) geometry_pending = false;
            geometry_save_at = now + 0.55;
        }

        ctrl.audio_ducked = audio_eng ? fun_audio_is_ducked(audio_eng) : false;

        /* Non-blocking Unix domain socket IPC (<0.05 ms per frame) */
        if (ipc) {
            char cmd[256];
            int cfd = -1;
            while (fun_ipc_poll(ipc, cmd, sizeof cmd, &cfd)) {
                char a1[64] = {0}, a2[64] = {0};
                bool mutated = false;
                bool world_switch = false;
                int next_wi = cur_idx;

                if (strcmp(cmd, "status") == 0) {
                    /* handled below in reply */
                } else if (strcmp(cmd, "quit") == 0) {
                    atomic_store(&g_quit, 1);
                    fun_ipc_reply(cfd, "{\"ok\":true,\"quit\":true}");
                    continue;
                } else if (strcmp(cmd, "raise") == 0 && !args.wallpaper_mode) {
                    minimized = hidden = occluded = false;
                    next_occlude = now + 0.5;
                    pause_reason = dpms_off ? "dpms" : "";
                    if (first_frame_pending) raise_after_show = true;
                    else {
                        SDL_ShowWindow(win);
                        SDL_RestoreWindow(win);
                        SDL_RaiseWindow(win);
                        x11_activate_window(win);
                    }
                    fun_hud_mark_dirty(hud);
                } else if (sscanf(cmd, "tour %63s", a1) == 1 && studio &&
                           (!strcmp(a1, "open") || !strcmp(a1, "close"))) {
                    bool open = strcmp(a1, "open") == 0;
                    set_studio_tour(hud, &ctrl, open);
                    tour_was_open = open;
                    sync_studio_audio(audio_eng, &ctrl, hud);
                } else if (sscanf(cmd, "order %63s", a1) == 1) {
                    if (!valid_order(a1)) {
                        fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"invalid order\"}");
                        continue;
                    }
                    snprintf(ctrl.order, sizeof ctrl.order, "%.*s", (int)sizeof ctrl.order - 1, a1);
                    mutated = true;
                } else if (sscanf(cmd, "rotate %63s", a1) == 1 ||
                           sscanf(cmd, "minutes %63s", a1) == 1) {
                    if (!strcmp(a1, "now")) {
                        next_wi = pick_next_world(&cat, cur_idx, &ctrl, sys.hour);
                        world_switch = next_wi != cur_idx;
                    } else if (set_rotation_minutes(&ctrl, a1)) {
                        rotation_interval = ctrl.rotate_minutes;
                        mutated = true;
                    } else {
                        fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"invalid rotation interval\"}");
                        continue;
                    }
                    world_start = now;
                } else if (strcmp(cmd, "reload") == 0) {
                    AppArgs rel = args;
                    if (load_studio_toml(&rel)) {
                        ctrl.sound_enabled = rel.sound_enabled;
                        ctrl.audio_reactive = rel.audio_reactive;
                        ctrl.sound_auto = (strcmp(rel.sound_preset, "auto") == 0 || !rel.sound_preset[0]);
                        ctrl.sound_preset = ctrl.sound_auto ? cat.items[cur_idx].sound_preset : fun_audio_preset_from_name(rel.sound_preset);
                        ctrl.sound_volume = rel.sound_volume;
                        ctrl.sound_layer2 = fun_audio_preset_from_name(rel.sound_layer2);
                        ctrl.sound_layer2_volume = rel.sound_layer2_volume;
                        ctrl.amber_mode = parse_amber_mode_str(rel.amber_mode);
                        snprintf(ctrl.playlist, sizeof ctrl.playlist, "%s", rel.playlist[0] ? rel.playlist : "all");
                        ctrl.day_arc = rel.day_arc;
                        snprintf(ctrl.order, sizeof ctrl.order, "%s", rel.order);
                        if (isfinite(rel.minutes) && rel.minutes >= 0.0f && rel.minutes <= 1440.0f &&
                            rel.minutes != ctrl.rotate_minutes) {
                            ctrl.rotate_minutes = rel.minutes;
                            rotation_interval = rel.minutes;
                            world_start = now;
                        }
                        for (int i = 0; i < cat.count; ++i) cat.items[i].favorite = false;
                        apply_favorites_csv(&cat, rel.favorites);
                        sync_studio_audio(audio_eng, &ctrl, hud);
                    }
                } else if (strcmp(cmd, "export4k") == 0) {
                    if (!start_bg_export(&export_job, &args, cat.items[cur_idx].id, false, ctrl.lab_notice, sizeof ctrl.lab_notice)) {
                        char ej[256];
                        json_escape(export_job.state == 1 ? "export already running" : export_job.last_error, ej, sizeof ej);
                        char err_resp[384];
                        snprintf(err_resp, sizeof err_resp, "{\"ok\":false,\"error\":\"%s\"}", ej);
                        fun_hud_mark_dirty(hud);
                        fun_ipc_reply(cfd, err_resp);
                        continue;
                    }
                    fun_hud_mark_dirty(hud);
                } else if (strcmp(cmd, "exportmp4") == 0) {
                    if (!start_bg_export(&export_job, &args, cat.items[cur_idx].id, true, ctrl.lab_notice, sizeof ctrl.lab_notice)) {
                        char ej[256];
                        json_escape(export_job.state == 1 ? "export already running" : export_job.last_error, ej, sizeof ej);
                        char err_resp[384];
                        snprintf(err_resp, sizeof err_resp, "{\"ok\":false,\"error\":\"%s\"}", ej);
                        fun_hud_mark_dirty(hud);
                        fun_ipc_reply(cfd, err_resp);
                        continue;
                    }
                    fun_hud_mark_dirty(hud);
                } else if (strcmp(cmd, "next") == 0 && cat.count > 1) {
                    next_wi = pick_next_world(&cat, cur_idx, &ctrl, sys.hour);
                    world_switch = (next_wi != cur_idx);
                } else if (strcmp(cmd, "prev") == 0 && cat.count > 1) {
                    next_wi = (cur_idx + cat.count - 1) % cat.count;
                    world_switch = (next_wi != cur_idx);
                } else if (sscanf(cmd, "world %63s", a1) == 1) {
                    int idx = fun_world_find(&cat, a1);
                    if (idx < 0) { fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown world\"}"); continue; }
                    next_wi = idx;
                    world_switch = (next_wi != cur_idx);
                } else if (sscanf(cmd, "amber %63s", a1) == 1) {
                    if (strcmp(a1, "toggle") == 0) ctrl.amber_mode = (FunAmberMode)(((int)ctrl.amber_mode + 1) % FUN_AMBER_COUNT);
                    else ctrl.amber_mode = parse_amber_mode_str(a1);
                    mutated = true;
                } else if (sscanf(cmd, "sound %63s", a1) == 1) {
                    if (strcmp(a1, "on") == 0) ctrl.sound_enabled = true;
                    else if (strcmp(a1, "off") == 0) ctrl.sound_enabled = false;
                    else if (strcmp(a1, "toggle") == 0) ctrl.sound_enabled = !ctrl.sound_enabled;
                    else { fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"invalid sound mode\"}"); continue; }
                    sync_studio_audio(audio_eng, &ctrl, hud);
                    mutated = true;
                } else if (sscanf(cmd, "audio_reactive %63s", a1) == 1) {
                    if (strcmp(a1, "on") == 0) ctrl.audio_reactive = true;
                    else if (strcmp(a1, "off") == 0) ctrl.audio_reactive = false;
                    else if (strcmp(a1, "toggle") == 0) ctrl.audio_reactive = !ctrl.audio_reactive;
                    else { fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"invalid audio_reactive mode\"}"); continue; }
                    sync_studio_audio(audio_eng, &ctrl, hud);
                    mutated = true;
                } else if (sscanf(cmd, "preset %63s", a1) == 1) {
                    if (strcmp(a1, "auto") == 0) {
                        ctrl.sound_auto = true;
                        ctrl.sound_preset = cat.items[cur_idx].sound_preset;
                    } else {
                        FunSoundPreset p = fun_audio_preset_from_name(a1);
                        if (p == FUN_SOUND_NONE) { fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown preset\"}"); continue; }
                        ctrl.sound_auto = false;
                        ctrl.sound_preset = p;
                    }
                    sync_studio_audio(audio_eng, &ctrl, hud);
                    mutated = true;
                } else if (sscanf(cmd, "layer2_volume %63s", a1) == 1) {
                    float v2 = (float)atof(a1);
                    ctrl.sound_layer2_volume = v2 < 0.0f ? 0.0f : (v2 > 1.0f ? 1.0f : v2);
                    if (audio_eng) fun_audio_set_layer2(audio_eng, ctrl.sound_layer2, ctrl.sound_layer2_volume);
                    mutated = true;
                } else if (sscanf(cmd, "layer2 %63s %63s", a1, a2) >= 1) {
                    if (strcmp(a1, "off") == 0 || strcmp(a1, "none") == 0) {
                        ctrl.sound_layer2 = FUN_SOUND_NONE;
                    } else {
                        FunSoundPreset p2 = fun_audio_preset_from_name(a1);
                        if (p2 == FUN_SOUND_NONE) { fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown layer2\"}"); continue; }
                        ctrl.sound_layer2 = p2;
                    }
                    if (a2[0]) {
                        float v2 = (float)atof(a2);
                        ctrl.sound_layer2_volume = v2 < 0.0f ? 0.0f : (v2 > 1.0f ? 1.0f : v2);
                    }
                    if (audio_eng) fun_audio_set_layer2(audio_eng, ctrl.sound_layer2, ctrl.sound_layer2_volume);
                    mutated = true;
                } else if (sscanf(cmd, "volume %63s", a1) == 1) {
                    float v = (float)atof(a1);
                    ctrl.sound_volume = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
                    sync_studio_audio(audio_eng, &ctrl, hud);
                    mutated = true;
                } else if (sscanf(cmd, "pacing %63s", a1) == 1) {
                    if (strcmp(a1, "silent") == 0) ctrl.pacing_mode = FUN_PACING_SILENT;
                    else if (strcmp(a1, "ultra") == 0) ctrl.pacing_mode = FUN_PACING_ULTRA;
                    else if (strcmp(a1, "whisper") == 0) ctrl.pacing_mode = FUN_PACING_WHISPER;
                    else { fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown pacing\"}"); continue; }
                    ctrl.ultra_fps = (ctrl.pacing_mode == FUN_PACING_ULTRA);
                    mutated = true;
                } else if (!strcmp(cmd, "favorites") || !strncmp(cmd, "favorites ", 10)) {
                    for (int i = 0; i < cat.count; ++i) cat.items[i].favorite = false;
                    if (cmd[9] == ' ') apply_favorites_csv(&cat, cmd + 10);
                    mutated = true;
                } else if (sscanf(cmd, "playlist %63s", a1) == 1) {
                    snprintf(ctrl.playlist, sizeof ctrl.playlist, "%.*s", (int)sizeof ctrl.playlist - 1, a1);
                    ctrl.day_arc = (strcmp(ctrl.playlist, "day_arc") == 0);
                    mutated = true;
                } else if (sscanf(cmd, "gallery %63s", a1) == 1) {
                    bool open = strcmp(a1, "open") == 0 ? true : (strcmp(a1, "close") == 0 ? false : !fun_hud_is_gallery_open(hud));
                    ctrl.zen_mode = false;
                    fun_hud_set_gallery_open(hud, open);
                } else if (sscanf(cmd, "placard %63s", a1) == 1) {
                    bool open = strcmp(a1, "open") == 0 ? true : (strcmp(a1, "close") == 0 ? false : !ctrl.placard_open);
                    ctrl.zen_mode = false;
                    ctrl.placard_open = open;
                    if (open) { ctrl.lab_open = false; fun_hud_set_gallery_open(hud, false); }
                } else if (sscanf(cmd, "lab %63s", a1) == 1) {
                    bool open = strcmp(a1, "open") == 0 ? true : (strcmp(a1, "close") == 0 ? false : !ctrl.lab_open);
                    ctrl.zen_mode = false;
                    ctrl.lab_open = open;
                    if (open) { ctrl.placard_open = false; fun_hud_set_gallery_open(hud, false); }
                } else if (sscanf(cmd, "zen %63s", a1) == 1) {
                    ctrl.zen_mode = strcmp(a1, "on") == 0 ? true : (strcmp(a1, "off") == 0 ? false : !ctrl.zen_mode);
                    if (ctrl.zen_mode) { fun_hud_set_gallery_open(hud, false); ctrl.placard_open = false; ctrl.lab_open = false; }
                } else if (sscanf(cmd, "focus %63s", a1) == 1) {
                    bool start = strcmp(a1, "start") == 0 ? true : (strcmp(a1, "stop") == 0 ? false : !ctrl.focus_active);
                    ctrl.focus_active = start;
                    if (start) { ctrl.focus_total_sec = 25.0 * 60.0; ctrl.focus_remaining_sec = ctrl.focus_total_sec; }
                } else {
                    fun_ipc_reply(cfd, "{\"ok\":false,\"error\":\"unknown command\"}");
                    continue;
                }

                if (world_switch && next_wi >= 0 && next_wi < cat.count) {
                    bool switched = switch_world_tx(&pipe, &gpu, &cat, &cur_idx, next_wi, args.shaders_dir,
                                                    &ctrl, audio_eng, hud, history, &history_len, true,
                                                    &world_elapsed, &world_start, now,
                                                    studio, false, !*pause_reason && !first_frame_pending);
                    if (!switched) {
                        char err_esc[256], err_resp[384];
                        json_escape(gpu.last_error[0] ? gpu.last_error : "world load failed", err_esc, sizeof err_esc);
                        snprintf(err_resp, sizeof err_resp, "{\"ok\":false,\"error\":\"world_load_failed\",\"detail\":\"%s\"}", err_esc);
                        fun_ipc_reply(cfd, err_resp);
                        continue;
                    }
                }
                if (mutated && studio) {
                    save_studio_toml(&ctrl, &cat);
                    fun_hud_mark_dirty(hud);
                }

                FunAudioSnapshot asn = {0};
                if (audio_eng) fun_audio_get_snapshot(audio_eng, &asn);
                const char *mode_s = args.wallpaper_mode ? "wallpaper" : (args.saver_mode ? "saver" : "studio");
                const char *pc_s = ctrl.pacing_mode == FUN_PACING_SILENT ? "silent"
                                 : ctrl.pacing_mode == FUN_PACING_ULTRA ? "ultra" : "whisper";
                const char *asrc_s = asn.source == FUN_AUDIO_SRC_MONITOR ? "monitor"
                                   : asn.source == FUN_AUDIO_SRC_AMBIENT ? "ambient" : "off";
                const char *acap_s = !ctrl.audio_reactive ? "off"
                                   : (asn.capture_connected ? "active" : "unavailable");
                const char *ex_s = export_job.state == 1 ? "running"
                                 : export_job.state == 2 ? "done"
                                 : export_job.state == 3 ? "failed" : "idle";
                char ex_path_esc[700], ex_err_esc[256], wm_esc[192];
                json_escape(export_job.state == 1 ? export_job.out_path : export_job.last_path, ex_path_esc, sizeof ex_path_esc);
                json_escape(export_job.last_error, ex_err_esc, sizeof ex_err_esc);
                json_escape(wp_wm_name, wm_esc, sizeof wm_esc);
                char world_esc[128], title_esc[192], playlist_esc[64];
                json_escape(cat.items[cur_idx].id, world_esc, sizeof world_esc);
                json_escape(cat.items[cur_idx].name, title_esc, sizeof title_esc);
                json_escape(ctrl.playlist[0] ? ctrl.playlist : "all", playlist_esc, sizeof playlist_esc);
                char resp[2560];
                snprintf(resp, sizeof resp,
                         "{\"ok\":true,\"mode\":\"%s\",\"backend\":\"%s\",\"wm\":\"%s\","
                         "\"layer_role\":\"%s\",\"occlusion_mode\":\"%s\",\"paused\":%s,"
                         "\"pause_reason\":\"%s\",\"outputs\":%d,"
                         "\"world\":\"%s\",\"world_title\":\"%s\","
                         "\"sound\":%s,\"preset\":\"%s\",\"layer2\":\"%s\",\"layer2_volume\":%.2f,"
                         "\"volume\":%.2f,\"ducked\":%s,\"audio_reactive\":%s,\"audio_source\":\"%s\","
                         "\"audio_capture\":\"%s\",\"amber\":\"%s\",\"pacing\":\"%s\","
                         "\"playlist\":\"%s\",\"order\":\"%s\",\"rotate_minutes\":%.9g,"
                         "\"rotation_remaining_sec\":%.1f,\"playlist_world_count\":%d,"
                         "\"tour\":%s,\"gallery\":%s,\"placard\":%s,\"lab\":%s,\"zen\":%s,"
                         "\"fps\":%.1f,\"target_fps\":%d,\"display_hz\":%d,\"gpu_ms\":%.2f,"
                         "\"room_light\":%.2f,\"cosmos_status\":\"%s\","
                         "\"export_state\":\"%s\",\"export_path\":\"%s\",\"export_error\":\"%s\"}",
                         mode_s,
                         args.wallpaper_mode ? "x11_ewmh_layer" : "sdl_gl",
                         wm_esc,
                         args.wallpaper_mode ? wp_layer_role : "window",
                         args.wallpaper_mode ? "ewmh_stacking_workarea" : "window_visibility",
                         *pause_reason ? "true" : "false",
                         pause_reason,
                         1 + sec_count,
                         world_esc,
                         title_esc,
                         ctrl.sound_enabled ? "true" : "false",
                         ctrl.sound_auto ? "auto" : fun_audio_preset_name(ctrl.sound_preset),
                         ctrl.sound_layer2 == FUN_SOUND_NONE ? "none" : fun_audio_preset_name(ctrl.sound_layer2),
                         ctrl.sound_layer2_volume,
                         ctrl.sound_volume,
                         ctrl.audio_ducked ? "true" : "false",
                         ctrl.audio_reactive ? "true" : "false",
                         asrc_s,
                         acap_s,
                         amber_mode_to_str(ctrl.amber_mode),
                         pc_s,
                         playlist_esc, ctrl.order, (double)ctrl.rotate_minutes,
                         fmax(0.0, ctrl.rotate_minutes * 60.0 - (now - world_start)),
                         playlist_count(&cat, &ctrl, sys.hour),
                         fun_hud_is_tour_open(hud) ? "true" : "false",
                         fun_hud_is_gallery_open(hud) ? "true" : "false",
                         ctrl.placard_open ? "true" : "false",
                         ctrl.lab_open ? "true" : "false",
                         ctrl.zen_mode ? "true" : "false",
                         *pause_reason ? 0.0 : fps_smooth,
                         ctrl.effective_hz,
                         ctrl.display_hz,
                         pipe.last_gpu_ms,
                         sys.room_lux_norm,
                         sys.cosmos_status[0] ? sys.cosmos_status : (sys.cosmos_valid ? "live" : "offline"),
                         ex_s,
                         ex_path_esc,
                         ex_err_esc);
                fun_ipc_reply(cfd, resp);
            }
        }

        if (atomic_load(&g_quit)) break;

        bool rotation_due = ctrl.rotate_minutes > 0.0f &&
            now - world_start >= ctrl.rotate_minutes * 60.0 &&
            !fun_hud_is_gallery_open(hud) && !fun_hud_is_palette_open(hud) && !fun_hud_is_tour_open(hud);
        if (ctrl.pending_rotate_now || rotation_due) {
            ctrl.pending_rotate_now = false;
            int next = pick_next_world(&cat, cur_idx, &ctrl, sys.hour);
            world_start = now;
            switch_world_tx(&pipe, &gpu, &cat, &cur_idx, next, args.shaders_dir,
                            &ctrl, audio_eng, hud, history, &history_len, true,
                            &world_elapsed, &world_start, now, studio, false, !*pause_reason && !first_frame_pending);
        }
        ctrl.rotation_remaining_sec = fmax(0.0, ctrl.rotate_minutes * 60.0 - (now - world_start));

        if (*pause_reason) {
            if (!gpu_paused) {
                SDL_GL_MakeCurrent(win, glctx);
                glFinish();
                gpu_paused = true;
            }
            if (args.saver_mode && exiting_curtain) break;
            SDL_Delay(80);
            continue;
        }
        if (gpu_paused) {
            gpu_paused = false;
            next_frame_deadline = now;
            dt = 0.0;
            fun_hud_mark_dirty(hud);
        }
        if (dw <= 0 || dh <= 0) {
            SDL_Delay(80);
            continue;
        }
        if (dw != pipe.width || dh != pipe.height) {
            fun_pipeline_resize(&pipe, dw, dh);
            fun_hud_resize(hud, dw, dh);
        }
        world_elapsed += dt * ctrl.speed;

        /* Hot-reload shader check every 0.45s */
        if (now - reload_check > 0.45) {
            reload_check = now;
            uint64_t new_mt = 0;
            if (fun_world_check_hot_reload(&cat.items[cur_idx], gpu.latest_mtime, &new_mt)) {
                if (fun_world_gpu_load(&gpu, &cat.items[cur_idx], cur_idx, args.shaders_dir, pipe.fullscreen_vert)) {
                    fun_pipeline_clear_sim(&pipe);
                } else {
                    gpu.latest_mtime = new_mt;
                }
            }
        }

        /* Smooth cursor parallax */
        float tx_p = (mouse_u * 2.0f - 1.0f);
        float ty_p = (mouse_v * 2.0f - 1.0f);
        para_x += (tx_p - para_x) * fminf(1.0f, (float)dt * 4.5f);
        para_y += (ty_p - para_y) * fminf(1.0f, (float)dt * 4.5f);

        fun_pipeline_sync_album_art(&pipe, &sys);

        if (exiting_curtain) {
            exit_fade += (float)dt * 4.6f; /* crisp ~0.22s silky fade-out on saver dismissal */
            if (exit_fade >= 1.0f) { atomic_store(&g_quit, 1); break; }
        }

        /* Auto-Plugged / Battery Acoustic Profile switch */
        if (ctrl.battery_auto_eco && sys.on_battery != prev_on_battery) {
            if (sys.on_battery) {
                ac_pacing_saved = ctrl.pacing_mode;
                ctrl.pacing_mode = FUN_PACING_SILENT;
                ctrl.ultra_fps = false;
            } else {
                ctrl.pacing_mode = ac_pacing_saved;
                ctrl.ultra_fps = (ctrl.pacing_mode == FUN_PACING_ULTRA);
            }
            prev_on_battery = sys.on_battery;
        }

        /* Smooth Amber Watch, Room-Light Auto-Calibration, Vinyl Mood & Touch PostFX */
        bool want_amber = (ctrl.amber_mode == FUN_AMBER_ON) ||
                          (ctrl.amber_mode == FUN_AMBER_AUTO && (sys.hour >= 23 || sys.hour < 6));
        amber_cur += ((want_amber ? 1.0f : 0.0f) - amber_cur) * fminf(1.0f, (float)dt * 2.5f);
        float rl_target = 0.0f;
        if (ctrl.room_light_auto) {
            float lux = sys.has_als_sensor ? sys.room_lux_norm : fmaxf(0.0f, fminf(1.0f, (sys.sun_elevation + 0.4f) / 1.15f));
            rl_target = (lux - 0.5f) * 1.4f;
        }
        room_light_cur += (rl_target - room_light_cur) * fminf(1.0f, (float)dt * 1.5f);
        bool want_vinyl = ctrl.vinyl_mood && sys.media_playing &&
                          (sys.media_accent[0] + sys.media_accent[1] + sys.media_accent[2] > 0.1f);
        if (want_vinyl) {
            for (int c = 0; c < 3; ++c) media_tint_cur[c] += (sys.media_accent[c] - media_tint_cur[c]) * fminf(1.0f, (float)dt * 3.0f);
        }
        media_tint_cur[3] += ((want_vinyl ? 1.0f : 0.0f) - media_tint_cur[3]) * fminf(1.0f, (float)dt * 2.2f);
        if (touch_energy > 0.001f) {
            touch_rad += (float)dt * 0.34f;
            touch_energy *= expf(-(float)dt * (touch_down ? 1.4f : 2.6f));
            if (touch_energy < 0.002f) touch_energy = 0.0f;
        }
        float touch_vec[4] = {touch_u, touch_v, touch_rad, (ctrl.touch_canvas && !args.saver_mode && !args.wallpaper_mode) ? touch_energy : 0.0f};
        pipe.profile_passes = ctrl.lab_open;
        float eff_bloom = (ctrl.battery_auto_eco && sys.on_battery) ? (ctrl.bloom_mul * 0.78f) : ctrl.bloom_mul;
        fun_pipeline_set_postfx(&pipe, amber_cur, media_tint_cur, touch_vec);
        fun_pipeline_set_extra_fx(&pipe, room_light_cur, 1.0f, (ctrl.lab_open && ctrl.lab_split_ab) ? ctrl.lab_split_x : 0.0f, exit_fade);

        /* Thermal Protection Governor (checked every 2.0s):
           ALWAYS preserves 100% native 1:1 sharpness on AC power; only steps down FPS if GPU gets genuinely hot. */
        if (now - thermal_check > 2.0) {
            thermal_check = now;
            bool hot  = (sys.gpu_temp_c >= 68.0f) || (sys.fan_rpm >= 3600) || (sys.gpu_power_w >= 34.0f);
            bool cool = (sys.gpu_temp_c <= 58.0f) && (sys.fan_rpm == 0 || sys.fan_rpm <= 3000) && (sys.gpu_power_w <= 24.0f);
            if (hot) {
                if (thermal_tier < 2) thermal_tier++;
                cool_since = now;
            } else if (cool && thermal_tier > 0 && (now - cool_since) > 8.0) {
                thermal_tier--;
                cool_since = now;
            }
        }

        FunAudioSnapshot audio;
        if (audio_eng) fun_audio_get_snapshot(audio_eng, &audio);
        else memset(&audio, 0, sizeof(audio));

        FunGlobalsUBO globals;
        fill_globals(&globals, dw, dh, (float)world_elapsed, (float)(dt * ctrl.speed),
                     mouse_u, mouse_v, para_x, para_y, &audio, &sys, &cat.items[cur_idx], &ctrl);
        /* True screensaver Stillness Bloom: ramps smoothly 0..1 over 8m of untouched stillness */
        double still_sec = args.saver_mode ? (now - t_start) : (now - last_mouse_move);
        float still_t = fmaxf(0.0f, fminf(1.0f, (float)(still_sec / 480.0)));
        globals.life[0] = still_t * still_t * (3.0f - 2.0f * still_t);
        globals.touch[0] = touch_vec[0];
        globals.touch[1] = touch_vec[1];
        globals.touch[2] = touch_vec[2];
        globals.touch[3] = touch_vec[3];

        SDL_GL_MakeCurrent(win, glctx);
        bool need_glass = !args.wallpaper_mode &&
                          (fun_hud_needs_glass_blur(hud, &ctrl, &sys, &gpu) || ctrl.ambilight_enabled || ctrl.lab_open || ctrl.placard_open);
        fun_pipeline_adapt(&pipe, dt, ctrl.effective_hz);
        fun_pipeline_render_world(&pipe, &gpu, &cat.items[cur_idx], &globals, &audio, eff_bloom, true, need_glass);
        if (!args.wallpaper_mode) {
            fun_hud_render(hud, &pipe, &cat, cur_idx, &gpu, &sys, &audio, &ctrl, dt, fps_smooth);
        }
        if (ctrl.ambilight_enabled && now >= next_ambilight) {
            float grid[24];
            if (fun_pipeline_sample_grid_4x2(&pipe, grid)) write_ambilight_grid(grid, cat.items[cur_idx].id);
            next_ambilight = now + 0.10; /* 10 Hz damped Ambilight stream */
        }
        if (!args.wallpaper_mode || !wp_occluded || pipe.crossfade > 0.001f) {
            SDL_GL_SwapWindow(win);
        }
        if (first_frame_pending) {
            first_frame_pending = false;
            SDL_ShowWindow(win);
            if (raise_after_show) {
                SDL_RestoreWindow(win);
                SDL_RaiseWindow(win);
                x11_activate_window(win);
            }
            if (startup_fullscreen) SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
            else if (args.has_window_geom && args.window_maximized) SDL_MaximizeWindow(win);
            next_occlude = 0.0;
        }
        if (args.saver_mode && !saver_ready) {
            saver_ready = true;
            saver_ready_at = mono_now();
            SDL_GetGlobalMouseState(&saver_gx0, &saver_gy0);
            APPLY_STAGE_CURSOR(true);
            write_saver_ready_file();
        }

        /* Secondary monitor sync: hide when Primary-only (non-saver), Pair companion world, or zero-cost GPU mirror blit */
        bool want_sec = args.wallpaper_mode || ((ctrl.multi_mon_mode != FUN_MULTIMON_PRIMARY || args.saver_mode) && is_fullscreen);
        for (int si = 0; si < sec_count; ++si) {
            if (!sec_wins[si]) continue;
            if (want_sec != sec_visible[si]) {
                if (want_sec) SDL_ShowWindow(sec_wins[si]);
                else SDL_HideWindow(sec_wins[si]);
                sec_visible[si] = want_sec;
            }
            if (!sec_visible[si]) continue;
            if (args.wallpaper_mode && wp_sec_occluded[si] && pipe.crossfade <= 0.001f) continue;
            SDL_GL_MakeCurrent(sec_wins[si], glctx);
            int sw = 0, sh = 0;
            SDL_GL_GetDrawableSize(sec_wins[si], &sw, &sh);
            fgl_BindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, sw, sh);
            if (ctrl.multi_mon_mode == FUN_MULTIMON_PRIMARY) {
                glClearColor(0.02f, 0.024f, 0.032f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
            } else if (ctrl.multi_mon_mode == FUN_MULTIMON_PAIR && si == 0 && cat.count > 1) {
                int pinned = ctrl.pair_world[0] ? fun_world_find(&cat, ctrl.pair_world) : -1;
                int want_pair = (pinned >= 0) ? pinned : pick_pair_world(&cat, cur_idx);
                if (!pair_pipe_ready) {
                    pair_pipe_ready = fun_pipeline_init(&pair_pipe, sw, sh, args.shaders_dir);
                    if (pair_pipe_ready) pair_hud = fun_hud_create(args.theme_path, sw, sh);
                } else if (pair_pipe.width != sw || pair_pipe.height != sh) {
                    fun_pipeline_resize(&pair_pipe, sw, sh);
                    if (pair_hud) fun_hud_resize(pair_hud, sw, sh);
                }
                if (pair_pipe_ready) {
                    if (pair_idx != want_pair) {
                        pair_idx = want_pair;
                        fun_pipeline_clear_sim(&pair_pipe);
                        if (!fun_world_gpu_load(&pair_gpu, &cat.items[pair_idx], pair_idx,
                                                args.shaders_dir, pair_pipe.fullscreen_vert)) {
                            fprintf(stderr, "lull-stage: %s\n", pair_gpu.last_error);
                            fun_world_gpu_destroy(&pair_gpu);
                        }
                    }
                    if (!pair_gpu.main_prog) {
                        fun_gl_blit_fbo_cover(pipe.ldr_fbo, pipe.width, pipe.height, 0, sw, sh);
                        SDL_GL_SwapWindow(sec_wins[si]);
                        continue;
                    }
                    FunGlobalsUBO pg;
                    fill_globals(&pg, sw, sh, (float)world_elapsed, (float)(dt * ctrl.speed),
                                 0.5f, 0.5f, 0.0f, 0.0f, &audio, &sys, &cat.items[pair_idx], &ctrl);
                    pg.life[0] = globals.life[0];
                    fun_pipeline_set_postfx(&pair_pipe, amber_cur, media_tint_cur, NULL);
                    fun_pipeline_set_extra_fx(&pair_pipe, room_light_cur, ctrl.pair_luma_bal, 0.0f, exit_fade);
                    fun_pipeline_adapt(&pair_pipe, dt, ctrl.effective_hz);
                    fun_pipeline_render_world(&pair_pipe, &pair_gpu, &cat.items[pair_idx], &pg, &audio,
                                              eff_bloom, true, false);
                    if (pair_hud && ctrl.clock_mode == FUN_CLOCK_MODE_CLASSIC) {
                        fun_hud_render_secondary_clock(pair_hud, &pair_pipe, &cat.items[pair_idx], &sys, &ctrl, dt);
                    }
                }
            } else {
                fun_gl_blit_fbo_cover(pipe.ldr_fbo, pipe.width, pipe.height, 0, sw, sh);
            }
            SDL_GL_SwapWindow(sec_wins[si]);
        }
        if (sec_count > 0) SDL_GL_MakeCurrent(win, glctx);

        /* 144Hz-Exact Harmonic Frame Pacing Governor + Deep Idle Breath in --saver */
        bool deep_idle_breath = args.saver_mode && ((now - t_start) >= 300.0);
        bool battery_eco = sys.on_battery && ctrl.battery_auto_eco;
        bool high_refresh = display_hz >= 120;
        int silent_fps = battery_eco ? 24 : (high_refresh ? display_hz / 4 : 30);
        int whisper_fps;
        if (battery_eco) {
            whisper_fps = high_refresh ? display_hz / 4 : args.eco_fps;
        } else if (deep_idle_breath || thermal_tier >= 2) {
            whisper_fps = high_refresh ? display_hz / 3 : 36;
        } else {
            whisper_fps = high_refresh ? display_hz / 2 : 60;
        }

        int ultra_fps = display_hz >= 100 ? display_hz : 120;
        if (sys.gpu_temp_c >= 72.0f) {
            ultra_fps = high_refresh ? display_hz / 2 : 60;
            if (whisper_fps > ultra_fps) whisper_fps = ultra_fps;
        }
        if (whisper_fps < silent_fps) whisper_fps = silent_fps;
        if (ultra_fps < whisper_fps) ultra_fps = whisper_fps;

        int target_fps = whisper_fps;
        if (ctrl.pacing_mode == FUN_PACING_SILENT) target_fps = silent_fps;
        else if (ctrl.pacing_mode == FUN_PACING_ULTRA) target_fps = ultra_fps;
        if (args.wallpaper_mode) target_fps = high_refresh ? 36 : 30;

        /* Apply the same fan-speed ceiling to every pacing mode. */
        if (ctrl.quiet_rpm_ceiling > 0 && sys.fan_rpm >= ctrl.quiet_rpm_ceiling) {
            int quiet_fps = high_refresh ? display_hz / 3 : 36;
            if (sys.fan_rpm - ctrl.quiet_rpm_ceiling >= 250 && quiet_fps > 36) quiet_fps = 36;
            if (target_fps > quiet_fps) target_fps = quiet_fps;
        }
        if (target_fps < 24) target_fps = 24;
        if (software_rendering && target_fps > 30) target_fps = 30;
        ctrl.effective_hz = target_fps;

        if (ctrl.pacing_mode != prev_pacing) {
            prev_pacing = ctrl.pacing_mode;
            next_frame_deadline = mono_now();
        }
        double frame_budget = 1.0 / (double)target_fps;
        next_frame_deadline += frame_budget;
        double after_swap = mono_now();
        if (next_frame_deadline < after_swap - frame_budget) {
            next_frame_deadline = after_swap;
        } else if (next_frame_deadline > after_swap) {
            sleep_until_mono(next_frame_deadline);
        }
    }

    if (export_job.err_fd >= 0) close(export_job.err_fd);
    if (export_job.pid > 0) waitpid(export_job.pid, NULL, WNOHANG);
    if (g_wallpaper_child > 0) waitpid(g_wallpaper_child, NULL, WNOHANG);
    if (g_classic_settings_child > 0) waitpid(g_classic_settings_child, NULL, WNOHANG);
    if (ctrl.terrarium_memory) {
        fun_pipeline_save_sim_state(&pipe, &gpu, cat.items[cur_idx].id);
    }
    if (studio && save_pending) {
        save_studio_toml(&ctrl, &cat);
        save_world_params_toml(&cat);
    }
    if (studio && !first_frame_pending) {
        track_window_geometry(win, &geometry);
        if (!save_studio_geometry_toml(&geometry, ctrl.onboarding_completed))
            fprintf(stderr, "lull-stage: could not save Studio window geometry\n");
    }
    if (cursor_hidden) APPLY_STAGE_CURSOR(false);
    #undef APPLY_STAGE_CURSOR
    if (blank_sdl_cursor) SDL_FreeCursor(blank_sdl_cursor);
    for (int si = 0; si < sec_count; ++si) {
        if (sec_wins[si]) SDL_DestroyWindow(sec_wins[si]);
    }
    if (pair_hud) fun_hud_destroy(pair_hud);
    if (pair_pipe_ready) {
        fun_world_gpu_destroy(&pair_gpu);
        fun_pipeline_destroy(&pair_pipe);
    }
    if (ipc) fun_ipc_destroy(ipc);
    fun_world_gpu_destroy(&gpu);
    if (audio_eng) fun_audio_destroy(audio_eng);
    fun_hud_destroy(hud);
    fun_pipeline_destroy(&pipe);
    SDL_GL_DeleteContext(glctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}

int main(int argc, char **argv) {
    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
    srand((unsigned)time(NULL) ^ (unsigned)getpid());
    AppArgs args;
    if (!parse_args(argc, argv, &args)) return 2;

    if (args.probe_wallpaper) {
        return run_probe_wallpaper();
    }

    if (args.ambient_mode) {
        return run_ambient_daemon(&args);
    }

    if (args.list_only) {
        FunWorldCatalog cat;
        fun_world_scan(&cat, args.worlds_dir, false);
        for (int i = 0; i < cat.count; ++i) {
            printf("%-16s  %-26s  [%s]\n", cat.items[i].id, cat.items[i].name, cat.items[i].category);
        }
        return 0;
    }

    if (args.capture_world[0] || args.export_png[0] || args.export_mp4[0] || args.gen_thumbs) {
        AppArgs cfg = args;
        if (load_studio_toml(&cfg)) merge_clock_settings(&args, &cfg);
        return run_headless(&args);
    }

    return run_interactive(args);
}
