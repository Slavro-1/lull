#ifndef FUN_CONFIG_IO_H
#define FUN_CONFIG_IO_H

#include "stage_internal.h"

void mkdir_p(const char *path);
FunClockStyle parse_clock_style_str(const char *s);
FunAmberMode parse_amber_mode_str(const char *s);
const char *amber_mode_to_str(FunAmberMode m);
void load_world_params_toml(FunWorldCatalog *cat);
bool save_world_params_toml(const FunWorldCatalog *cat);
FunClockPos parse_clock_pos_str(const char *s);
FunMediaMode parse_media_mode_str(const char *s, bool show_media);
void apply_favorites_csv(FunWorldCatalog *cat, const char *csv);
bool load_studio_toml(AppArgs *a);
bool save_studio_toml(const FunStudioControls *ctrl, const FunWorldCatalog *cat);
bool save_studio_geometry_toml(const AppArgs *a, bool onboarding_completed);
enum {
    STUDIO_SOUND_ENABLED       = 1u << 0,
    STUDIO_SOUND_PRESET        = 1u << 1,
    STUDIO_SOUND_VOLUME        = 1u << 2,
    STUDIO_SOUND_LAYER2        = 1u << 3,
    STUDIO_SOUND_LAYER2_VOLUME = 1u << 4,
};
bool save_studio_sound_toml(const AppArgs *a, unsigned changed);
bool load_idle_settings_toml(bool *out_enabled, float *out_minutes);
bool save_idle_settings_toml(bool enabled, float minutes);

#endif
