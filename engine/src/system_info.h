#ifndef FUN_SYSTEM_INFO_H
#define FUN_SYSTEM_INFO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum FunWeatherKind {
    FUN_WEATHER_CLEAR = 0,
    FUN_WEATHER_CLOUDY = 1,
    FUN_WEATHER_RAIN = 2,
    FUN_WEATHER_SNOW = 3,
    FUN_WEATHER_FOG = 4,
    FUN_WEATHER_STORM = 5
} FunWeatherKind;

typedef struct FunLiveState {
    /* Local wall clock */
    int year, month, day, weekday;
    int   hour;
    int   minute;
    int   second;
    float day_fraction;   /* 0.0 .. 1.0 over 24h */
    float sun_elevation;  /* -1.0 (midnight nadir) .. 0.0 (horizon) .. +1.0 (solar noon) */
    float moon_phase;     /* 0.0 (new) .. 0.5 (full) .. 1.0 (new) */
    float sidereal_rad;   /* local sidereal angle in radians [0, 2*pi) */
    float lunar_tide;     /* -1.0 (low tide) .. +1.0 (high tide), M2 semi-diurnal + spring/neap */
    float season_frac;    /* 0.0 (Jan 1) .. 0.25 (Spring) .. 0.5 (Summer) .. 0.75 (Autumn) .. 1.0 */
    float night_depth;    /* 0.0 (daylight) .. 1.0 (deep night) */

    /* Power / thermal / acoustic fan governor */
    bool  on_battery;
    int   battery_pct;    /* 0..100 or -1 if desktop/unknown */
    float cpu_temp_c;     /* degrees C or 0 if unavailable */
    int   fan_rpm;        /* max active laptop fan RPM from /sys/class/hwmon, 0 if unavailable */
    /* Room-Light Auto-Calibration (Linux IIO ambient light sensor or solar fallback) */
    bool  has_als_sensor;
    float room_lux_norm;  /* 0.0 (dark room) .. 1.0 (bright daylight) */

    /* Weather (populated via ~/.cache/lull/live_state.json when enabled) */
    bool           weather_valid;
    FunWeatherKind weather_kind;
    float          weather_temp_c;
    float          weather_wind_kmh;
    float          weather_precip; /* 0..1 */
    char           weather_label[64];
    char           weather_city[64];

    /* GPU telemetry (populated non-blockingly via live_state.json) */
    float gpu_temp_c;
    float gpu_power_w;

    /* MPRIS2 Now Playing (populated via ~/.cache/lull/live_state.json) */
    bool  media_playing;
    bool  media_active;
    bool  media_can_prev;
    bool  media_can_next;
    float media_progress;     /* 0.0 .. 1.0 */
    float media_accent[3];    /* RGB dominant album color [0..1], 0 if none */
    char  media_title[160];
    char  media_artist[160];
    char  media_player[64];
    char  media_art_path[256];
    uint64_t media_art_mtime;

    /* Auto-idle & background daemon live status (populated via live_state.json) */
    bool  idle_enabled;
    int   idle_minutes;
    bool  idle_charging_only;
    int   idle_paused_min;     /* 0 = active, >0 = remaining minutes, -1 = snoozed until resumed */
    bool  ambient_active;      /* true when background headless lull --ambient daemon is running */
    char  idle_warning[128];

    /* Live Planetary Geospace & Orbital Telemetry (NOAA SWPC + ISS + Meteor showers) */
    bool  cosmos_valid;
    float kp_index;          /* 0.0 .. 9.0 planetary geomagnetic Kp index */
    float kp_norm;           /* 0.0 .. 1.0 normalized geomagnetic activity */
    float solar_bz;          /* -1.0 .. +1.0 IMF Bz polarity */
    float iss_prox;          /* 0.0 .. 1.0 proximity of ISS to user's lat/lon */
    float meteor_peak;       /* 0.0 .. 1.0 live annual meteor shower activity */
    char  cosmos_label[64];  /* e.g. "Kp 2.7 Quiet · ISS 1400 km" */
    char  cosmos_status[16]; /* "live", "cached", or "offline" */
    int64_t cosmos_updated_at;

    /* Subtle anti-burn-in pixel drift for static HUD overlays */
    float burnin_dx;
    float burnin_dy;
} FunLiveState;

/* Initialize & periodically refresh system state (throttled internally). */
void fun_sys_init(FunLiveState *st, double lat_deg, double lon_deg);
void fun_sys_update(FunLiveState *st, double elapsed_sec, double lat_deg, double lon_deg);

/* Non-blocking fire-and-forget MPRIS2 media control: "previous", "play-pause", "next". */
void fun_sys_media_command(const char *action, const char *preferred_player);

/* Non-blocking fire-and-forget helper to run `lull-idle --pause N` or `--resume`. */
void fun_sys_idle_caffeine(int pause_minutes);
void fun_sys_idle_autostart(void);

const char *fun_sys_cache_dir(char *buf, int buflen);
const char *fun_sys_config_dir(char *buf, int buflen);

#ifdef __cplusplus
}
#endif

#endif /* FUN_SYSTEM_INFO_H */
