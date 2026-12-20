#ifndef FUN_AUDIO_H
#define FUN_AUDIO_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FUN_AUDIO_BANDS 64

typedef enum FunAudioSource {
    FUN_AUDIO_SRC_OFF = 0,
    FUN_AUDIO_SRC_AMBIENT = 1,
    FUN_AUDIO_SRC_MONITOR = 2
} FunAudioSource;

typedef struct FunAudioSnapshot {
    float bands[FUN_AUDIO_BANDS]; /* 64 log-spaced perceptual spectrum bands in [0, 1] */
    float bass;                   /* smoothed sub-bass + bass [0, 1] */
    float mid;                    /* smoothed mids [0, 1] */
    float treble;                 /* smoothed highs [0, 1] */
    float energy;                 /* overall RMS energy [0, 1] */
    float beat;                   /* onset beat pulse decaying smoothly [0, 1] */
    float active;                 /* smoothly ramps to 1.0 when real audio is playing, 0.0 on silence */
    bool  external_playing;       /* true when real desktop audio exceeds silence threshold */
    bool  capture_enabled;        /* true when PipeWire system-audio monitor capture is opted in */
    bool  capture_connected;      /* true when PipeWire monitor stream is open and streaming */
    FunAudioSource source;        /* active source feeding bands/energy/beat */
} FunAudioSnapshot;

typedef enum FunSoundPreset {
    FUN_SOUND_NONE = 0,
    FUN_SOUND_VINYL_JAZZ,      /* hifi: midnight Rhodes jazz trio + vinyl warmth (auto-ducks on music) */
    FUN_SOUND_RAIN_WINDOW,     /* rainroom: cozy glass rain + distant night city hush */
    FUN_SOUND_GLASSHOUSE,      /* greenhouse: botanical mist + leaf droplets + morning air */
    FUN_SOUND_ZEN_INK,         /* sumi: bamboo breath + silk brush + tranquil water drop */
    FUN_SOUND_SNOW_TEMPLE,     /* yukimi: hushed winter eaves + distant bronze temple bell */
    FUN_SOUND_HOROLOGY,        /* observatory: muted brass escapement + celestial drone */
    FUN_SOUND_ORBITAL_RINGS,   /* vesper: Saturnian sub-harmonic pad + icy ring glints */
    FUN_SOUND_DEEP_SWELL,      /* pelagic: slow open-ocean swell + underwater warmth */
    FUN_SOUND_ABYSSAL_TIDE,    /* cydippe: deep abyssal current + bioluminescent glass harp */
    FUN_SOUND_REEF_FLOW,       /* coral: shallow reef flow + rising oxygen bubbles */
    FUN_SOUND_ORCHARD_DUSK,    /* calyx: summer twilight breeze + soft musical crickets */
    FUN_SOUND_COURTYARD,       /* cistern: terracotta water ripples + echoing courtyard drops */
    FUN_SOUND_HEARTH_ALCOVE,   /* alcove: warm cedar stillness + soft ember crackle */
    FUN_SOUND_AURORA_CHOIR,    /* aurora: arctic wind whisper + open-fifth geomagnetic pad */
    FUN_SOUND_STRATOS_AIR,     /* stratos: silky stratospheric air stream + sunlit harmonic */
    FUN_SOUND_PORCELAIN,       /* carillon: just-intonation porcelain chimes in sea breeze */
    FUN_SOUND_CRYSTAL_BOWL,    /* prism, chladni: quartz singing bowl + glass overtones */
    FUN_SOUND_MAGNETIC_LAB,    /* ferro, mycelium: warm analog induction purr + pulse */
    FUN_SOUND_OPTICAL_ATELIER, /* iris: hushed darkroom studio air + fine glass/brass shimmer */
    FUN_SOUND_LOOM_PRESS,      /* selvedge, counterform: rhythmic linen loom / paper press hush */
    FUN_SOUND_COUNT
} FunSoundPreset;

/* Legacy aliases for compile-time compatibility */
#define FUN_SOUND_RAIN   FUN_SOUND_RAIN_WINDOW
#define FUN_SOUND_OCEAN  FUN_SOUND_DEEP_SWELL
#define FUN_SOUND_HEARTH FUN_SOUND_HEARTH_ALCOVE
#define FUN_SOUND_VINYL  FUN_SOUND_VINYL_JAZZ
#define FUN_SOUND_WIND   FUN_SOUND_STRATOS_AIR
#define FUN_SOUND_CHIMES FUN_SOUND_PORCELAIN
#define FUN_SOUND_NIGHT  FUN_SOUND_ORCHARD_DUSK

typedef struct FunAudioEngine FunAudioEngine;

FunAudioEngine *fun_audio_create(bool enable_capture, bool enable_synth);
void fun_audio_destroy(FunAudioEngine *eng);

/* Thread-safe non-blocking snapshot of latest FFT & envelope values. */
void fun_audio_get_snapshot(FunAudioEngine *eng, FunAudioSnapshot *out);

/* Set soundscape preset, master volume [0..1], and mute toggle. */
void fun_audio_set_soundscape(FunAudioEngine *eng, FunSoundPreset preset, float volume, bool enabled);
void fun_audio_set_layer2(FunAudioEngine *eng, FunSoundPreset preset, float volume);
/* Independently control PipeWire/PulseAudio system-audio spectrum capture (opt-in). */
void fun_audio_set_capture_enabled(FunAudioEngine *eng, bool enabled);
bool fun_audio_get_capture_enabled(FunAudioEngine *eng);
bool fun_audio_is_ducked(FunAudioEngine *eng);
/* Inform audio engine when MPRIS reports an external media player is actively playing (auto-ducks cleanly). */
void fun_audio_set_external_duck(FunAudioEngine *eng, bool external_media_playing);
/* Feed live local weather precipitation [0..1] and wind [0..1] to modulate rain/wind soundscapes. */
void fun_audio_set_weather(FunAudioEngine *eng, float precip, float wind_norm);

FunSoundPreset fun_audio_preset_from_name(const char *name);
const char *fun_audio_preset_name(FunSoundPreset preset);
const char *fun_audio_preset_label(FunSoundPreset preset);

/* Trigger a soft harmonic chime (e.g. Pomodoro focus completion). */
void fun_audio_trigger_chime(FunAudioEngine *eng);
/* Trigger an ultra-quiet damped tactile wood/glass UI micro-click (optional polish). */
void fun_audio_trigger_click(FunAudioEngine *eng, float hz);

#ifdef __cplusplus
}
#endif

#endif /* FUN_AUDIO_H */
