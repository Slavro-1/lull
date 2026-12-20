#ifndef FUN_STAGE_INTERNAL_H
#define FUN_STAGE_INTERNAL_H

#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include "audio.h"
#include "gl_loader.h"
#include "hud_ui.h"
#include "pipeline.h"
#include "png_io.h"
#include "system_info.h"

extern _Atomic int g_quit;
double mono_now(void);

typedef struct AppArgs {
    char worlds_dir[512];
    char shaders_dir[512];
    char theme_path[512];
    char world_id[64];
    char order[32];
    bool saver_mode;
    bool wallpaper_mode;
    bool ambient_mode;
    bool studio_open;
    bool windowed;
    bool list_only;
    bool probe_wallpaper;
    bool gen_thumbs;
    bool force_thumbs;
    bool with_gallery;
    bool with_palette;
    bool with_placard;
    bool with_lab;
    bool with_tour;
    bool no_tour;
    bool onboarding_completed;
    bool has_onboarding_completed;
    bool has_order;
    bool has_window_geom;
    int  window_x;
    int  window_y;
    int  window_w;
    int  window_h;
    bool window_maximized;
    bool window_fullscreen;
    char clock_mode[16];
    bool has_clock_mode;
    bool show_clock;
    bool clock_set;
    bool show_media;
    bool show_weather;
    bool weather_enabled;
    bool sound_enabled;
    bool audio_reactive;
    char sound_preset[32];
    float sound_volume;
    char sound_layer2[32];
    float sound_layer2_volume;
    /* Explicit CLI override markers so studio.toml loads cleanly without clobbering CLI args */
    bool has_sound_enabled;
    bool has_audio_reactive;
    bool has_sound_preset;
    bool has_sound_volume;
    bool has_sound_layer2;
    bool has_sound_layer2_volume;
    bool has_pacing;
    bool has_clock_style;
    bool has_clock_pos;
    bool has_clock_24h;
    bool has_clock_subtle;
    bool has_media_mode;
    bool has_weather;
    bool has_amber_mode;
    bool has_playlist;
    bool has_multi_monitor;
    bool has_minutes;
    bool has_bloom_mul;
    bool has_audio_gain;
    bool has_favorites;
    bool has_pair_world;
    bool has_quiet_rpm;
    bool has_battery_eco;
    bool has_terrarium;
    bool has_ambilight;
    bool has_room_light;
    bool has_ui_clicks;
    bool has_pair_luma;
    bool has_vinyl_mood;
    bool has_touch_canvas;
    bool has_day_arc;
    char clock_style[32];
    bool clock_24h;
    char clock_pos[32];
    bool clock_subtle;
    char media_mode[32];
    char amber_mode[16];
    bool vinyl_mood;
    bool touch_canvas;
    bool day_arc;
    char playlist[32];
    char pair_world[64];
    bool wallpaper_active;
    int  quiet_rpm_ceiling;
    bool battery_auto_eco;
    bool terrarium_memory;
    bool ambilight_enabled;
    bool room_light_auto;
    bool ui_clicks;
    float pair_luma_bal;
    char pacing[32];
    char favorites[1024];
    char multi_monitor[32];
    float bloom_mul;
    float audio_gain;
    bool sun_override;
    float sun_val;
    int  fps_cap;
    int  eco_fps;
    float minutes;
    int  focus_minutes;
    float sleep_handoff_minutes;
    int  init_tab;

    /* Headless capture / export */
    char capture_world[64];
    char capture_times[256];
    char capture_out_dir[512];
    char export_png[512];
    char export_mp4[512];
    int  export_w;
    int  export_h;
    int  export_fps;
    float export_seconds;
    float export_time;
    double lat;
    double lon;
} AppArgs;

void fill_globals(FunGlobalsUBO *g, int w, int h, float elapsed, float dt,
                         float mx, float my, float px, float py,
                         const FunAudioSnapshot *audio, const FunLiveState *sys,
                         const FunWorldMeta *meta, const FunStudioControls *ctrl);

#endif
