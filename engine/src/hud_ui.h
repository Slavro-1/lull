#ifndef FUN_HUD_UI_H
#define FUN_HUD_UI_H

#include <stdbool.h>
#include <string.h>
#ifndef LULL_ENGINE_LIB
#include <SDL2/SDL.h>
#endif
#include "pipeline.h"
#include "world.h"
#include "audio.h"
#include "system_info.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum FunClockMode {
    FUN_CLOCK_MODE_BUILTIN = 0,
    FUN_CLOCK_MODE_CLASSIC = 1,
    FUN_CLOCK_MODE_OFF = 2
} FunClockMode;

static inline FunClockMode fun_clock_mode_parse(const char *s) {
    if (s && !strcmp(s, "classic")) return FUN_CLOCK_MODE_CLASSIC;
    if (s && !strcmp(s, "off")) return FUN_CLOCK_MODE_OFF;
    return FUN_CLOCK_MODE_BUILTIN;
}

static inline const char *fun_clock_mode_name(FunClockMode mode) {
    if (mode == FUN_CLOCK_MODE_CLASSIC) return "classic";
    if (mode == FUN_CLOCK_MODE_OFF) return "off";
    return "builtin";
}

typedef enum FunClockStyle {
    FUN_CLOCK_STYLE_SIGNATURE = 0, /* Auto: bespoke timepiece + accent + corner matched per world */
    FUN_CLOCK_STYLE_ORBITAL,       /* 280-deg horological arc + sweeping live second dot */
    FUN_CLOCK_STYLE_SEAL,          /* Vertical Japanese Tategaki stack + vermilion/gold rule */
    FUN_CLOCK_STYLE_SPLIT_TILE,    /* Architectural dual plates + ochre hour index */
    FUN_CLOCK_STYLE_GHOST,         /* Sculptural 1.25px outline vector numerals */
    FUN_CLOCK_STYLE_APERTURE,      /* Precision optical f-stop lens ring + calibrated ticks */
    FUN_CLOCK_STYLE_NIXIE,         /* Warm studio analog filament / VU-meter instrument readout */
    FUN_CLOCK_STYLE_SWISS,         /* International Swiss poster grid with hairline frame */
    FUN_CLOCK_STYLE_HORIZON,       /* Astronomical horizon meridian + solar/lunar transit dot */
    FUN_CLOCK_STYLE_EDITORIAL,     /* High-contrast serif + hairline accent rule */
    FUN_CLOCK_STYLE_MONUMENT,      /* Large serene centered gallery timepiece */
    FUN_CLOCK_STYLE_MODERN,        /* Architectural geometric sans */
    FUN_CLOCK_STYLE_CHRONO,        /* Tabular mono + live seconds + day-progress bar */
    FUN_CLOCK_STYLE_MINIMAL,       /* Discreet compact corner whisper */
    FUN_CLOCK_STYLE_COUNT
} FunClockStyle;

typedef enum FunClockPos {
    FUN_CLOCK_POS_AUTO = 0,
    FUN_CLOCK_POS_TOP_LEFT,
    FUN_CLOCK_POS_CENTER,
    FUN_CLOCK_POS_TOP_RIGHT,
    FUN_CLOCK_POS_BOTTOM_LEFT,
    FUN_CLOCK_POS_COUNT
} FunClockPos;

typedef enum FunMediaMode {
    FUN_MEDIA_OFF = 0,
    FUN_MEDIA_PLAYING = 1, /* Shows while playing, auto-fades 5s after pause */
    FUN_MEDIA_ALWAYS = 2,  /* Shows whenever an MPRIS player is active */
    FUN_MEDIA_COUNT
} FunMediaMode;

typedef enum FunAmberMode {
    FUN_AMBER_OFF = 0,
    FUN_AMBER_AUTO = 1,    /* Auto 2400K warm candlelight between 23:00 and 06:00 */
    FUN_AMBER_ON = 2,
    FUN_AMBER_COUNT
} FunAmberMode;

/* Data-driven visual design tokens (overridable via engine/ui_theme.toml by GPT-6.3 Astra). */
typedef struct FunUITheme {
    float glass_tint[4];       /* Main gallery/inspector frosted tint RGBA */
    float glass_border[4];     /* Specular edge highlight RGBA */
    float card_tint[4];        /* Individual card frosted tint RGBA */
    float pill_tint[4];        /* Floating HUD pill tint RGBA */
    float accent[4];           /* Warm amber/champagne or cool accent RGBA */
    float text_primary[4];     /* Main ink RGBA */
    float text_secondary[4];   /* Muted label RGBA */
    float panel_radius;        /* Large glass container radius px */
    float card_radius;         /* World card radius px */
    float pill_radius;         /* Pill/chip radius px */
    float glass_refract;       /* Chromatic edge refraction px */
    float glass_shadow;        /* Ambient shadow strength */
    char  font_display[64];    /* e.g. "Inter Display" */
    char  font_serif[64];      /* e.g. "Noto Serif Display" */
    char  font_mono[64];       /* e.g. "JetBrains Mono" */
} FunUITheme;

typedef enum FunPacingMode {
    FUN_PACING_WHISPER = 0, /* 72 Hz on 144Hz (or 60 Hz on 60Hz) — zero judder, quiet fans */
    FUN_PACING_SILENT  = 1, /* 48 Hz on 144Hz (or 30 Hz on 60Hz) — ultra-low power */
    FUN_PACING_ULTRA   = 2, /* 144 Hz native (still thermally guarded) */
    FUN_PACING_COUNT
} FunPacingMode;

typedef enum FunMultiMonMode {
    FUN_MULTIMON_MIRROR = 0,      /* Zero-extra-render GPU blit to secondary screens */
    FUN_MULTIMON_PAIR   = 1,      /* Complementary calm partner world on secondary monitor */
    FUN_MULTIMON_INDEPENDENT = 2, /* Active across all connected monitors */
    FUN_MULTIMON_PRIMARY = 3,     /* Primary only (black cinema curtain on secondary in --saver) */
    FUN_MULTIMON_COUNT
} FunMultiMonMode;

typedef struct FunStudioControls {
    FunClockMode    clock_mode;
    bool            show_clock;
    bool            show_media;
    bool            show_weather;
    bool            weather_enabled;  /* Open-Meteo real local weather infusion */
    bool            zen_mode;         /* H key / Zen icon: hides 100% of HUD overlays cleanly */
    FunClockStyle   clock_style;
    bool            clock_24h;        /* true = 24h, false = 12h AM/PM */
    FunClockPos     clock_pos;        /* Auto or explicit corner/center override */
    bool            clock_subtle;     /* true = 65% calm night presence, false = 100% crisp */
    FunMediaMode    media_mode;       /* Off / Playing only / Always */
    FunAmberMode    amber_mode;       /* Off / Auto (23:00-06:00) / On candlelight filter */
    bool            vinyl_mood;       /* Infuse live album-art RGB accent into scene glow */
    bool            touch_canvas;     /* Studio-only interactive touch refraction ripple */
    bool            day_arc;          /* Circadian time-of-day curated world playlist */
    char            playlist[32];     /* "all", "favorites", "day_arc", "deep_work", "late_night", "calm_focus" */
    char            pair_world[64];   /* "" = auto companion, or explicit Display 2 world ID */
    bool            wallpaper_active; /* true when org.lull.wallpaper is active on KDE Plasma */
    bool            pending_wallpaper_toggle; /* one-shot flag set by HUD, handled by main.c */
    bool            pending_reset_world_params; /* one-shot flag to clear persisted world sliders */
    /* Lull Studio controls */
    int             quiet_rpm_ceiling;  /* 0 = Off, 2600, 2900, 3200 RPM fan quiet cap */
    bool            battery_auto_eco;   /* auto-drop to Silent when unplugged, restore on AC */
    bool            terrarium_memory;   /* persist GPU sim state across sessions */
    bool            ambilight_enabled;  /* stream 4x2 color grid to OpenRGB / Hue / Yeelight */
    bool            room_light_auto;    /* auto-calibrate contrast/blacks to room light */
    bool            ui_clicks;          /* subtle tactile damped wood/glass click on toggles */
    float           pair_luma_bal;      /* 0.75..1.25 secondary monitor perceptual brightness balance */
    bool            lab_open;           /* L key: World Lab & live GPU pass profiler */
    bool            lab_split_ab;       /* A/B split-screen comparison wipe inside World Lab */
    float           lab_split_x;        /* 0.1..0.9 draggable wipe divider X */
    bool            placard_open;       /* I key: Museum wall-placard & telemetry card */
    int             history_depth;      /* Backspace world history count */
    bool            pending_fresh_seed; /* one-shot: clear saved Terrarium sim state & reseed */
    bool            pending_fork_world; /* one-shot: clone active world into ~/.config/lull/worlds/ */
    char            lab_notice[160];    /* feedback toast for Fork / Fresh Seed / Exports */
    float           speed;
    float           bloom_mul;
    float           audio_gain;
    bool            sun_override;
    float           sun_override_val; /* -1..+1 */
    bool            sound_enabled;
    bool            audio_reactive;   /* opt-in PipeWire system-audio spectrum capture */
    bool            sound_auto;       /* true = auto-match each world's custom soundscape */
    FunSoundPreset  sound_preset;
    float           sound_volume;
    FunSoundPreset  sound_layer2;
    float           sound_layer2_volume;
    bool            audio_ducked;
    bool            pending_export_4k;
    bool            pending_export_mp4;
    bool            ultra_fps;        /* legacy mirror of pacing_mode == ULTRA */
    FunPacingMode   pacing_mode;
    FunMultiMonMode multi_mon_mode;
    float           rotate_minutes;   /* 0 = off, 5, 10, 20 */
    int             display_hz;       /* detected physical refresh rate e.g. 144 */
    int             effective_hz;     /* actual target Hz after whisper governor */

    /* Pomodoro focus timer */
    bool            focus_active;
    double          focus_total_sec;
    double          focus_remaining_sec;

    /* Integrated Auto-Idle, Rotation, Diagnostics, Onboarding & Desktop Citizenship */
    bool            idle_enabled;
    float           idle_minutes;
    bool            pending_idle_save;
    bool            pending_open_classic_settings; /* legacy flag kept for struct compat; unused */
    char            wallpaper_status_line[128];

    /* Tier 1 UX: Rotation, Tray-Optional Controls, Safe Reset, Diagnostics & Tour */
    char            order[32];                /* "random", "sequential", "day_arc" */
    double          rotation_remaining_sec;   /* seconds until next auto-rotation (0 if off) */
    int             playlist_world_count;     /* number of worlds matching active playlist */
    bool            ambient_active;           /* live state of headless background ambient daemon */
    bool            onboarding_completed;     /* persisted in studio.toml */
    bool            pending_start_saver;      /* one-shot: launch lull --saver */
    bool            pending_ambient_toggle;   /* one-shot: toggle background lull --ambient */
    bool            pending_copy_diagnostics; /* one-shot: run lull diagnostics --copy --save */
    bool            pending_reset_all_prefs;  /* one-shot: reset all Studio prefs & world params */
    bool            pending_rotate_now;       /* one-shot: advance to next world in playlist now */
    bool            pending_open_tour;        /* one-shot: replay interactive welcome tour */
    bool            pending_onboarding_save;  /* one-shot: persist onboarding_completed change */
    char            status_notice[160];       /* System-tab inline feedback (diagnostics/reset/etc.) */
} FunStudioControls;

typedef struct FunHUD FunHUD;

FunHUD *fun_hud_create(const char *theme_path, int width, int height);
void    fun_hud_destroy(FunHUD *hud);
void    fun_hud_resize(FunHUD *hud, int width, int height);
void    fun_hud_reload_theme(FunHUD *hud, const char *theme_path);

void fun_hud_set_gallery_open(FunHUD *hud, bool open);
bool fun_hud_is_gallery_open(const FunHUD *hud);
void fun_hud_set_palette_open(FunHUD *hud, bool open);
bool fun_hud_is_palette_open(const FunHUD *hud);
void fun_hud_set_help_open(FunHUD *hud, bool open);
bool fun_hud_is_help_open(const FunHUD *hud);
void fun_hud_set_tour_open(FunHUD *hud, bool open);
bool fun_hud_is_tour_open(const FunHUD *hud);
bool fun_hud_handle_tab(FunHUD *hud, bool shift);
void fun_hud_set_inspector_tab(FunHUD *hud, int tab); /* 0 = Scene, 1 = Look, 2 = System */
void fun_hud_show_toast(FunHUD *hud, const FunWorldMeta *meta);
void fun_hud_show_notice(FunHUD *hud, const char *title, const char *subtitle);
void fun_hud_mark_dirty(FunHUD *hud);
bool fun_hud_needs_glass_blur(const FunHUD *hud, const FunStudioControls *ctrl,
                              const FunLiveState *sys, const FunWorldGPU *gpu);

#ifndef LULL_ENGINE_LIB
/* Handle SDL mouse/wheel/keyboard events when gallery, command palette, or HUD is interactive.
   Returns selected world index >= 0 if user picked a world, or -1 otherwise. */
int  fun_hud_handle_event(FunHUD *hud, const SDL_Event *ev, FunWorldCatalog *cat,
                          int current_world, FunStudioControls *ctrl,
                          bool *out_controls_changed);
#endif

/* Update animations & render calm HUD + frosted-glass Gallery/Inspector/Command Palette onto framebuffer 0. */
void fun_hud_render(FunHUD *hud, FunPipeline *pipe, FunWorldCatalog *cat,
                    int current_world, const FunWorldGPU *gpu,
                    const FunLiveState *sys, const FunAudioSnapshot *audio,
                    const FunStudioControls *ctrl, double dt, double fps_actual);

/* Render a clean secondary-monitor clock overlay (for Pair mode on Display 2). */
void fun_hud_render_secondary_clock(FunHUD *hud, FunPipeline *pipe, const FunWorldMeta *wm,
                                    const FunLiveState *sys, const FunStudioControls *ctrl, double dt);

#ifdef __cplusplus
}
#endif

#endif /* FUN_HUD_UI_H */
