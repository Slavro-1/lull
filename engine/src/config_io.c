#include "config_io.h"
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

void mkdir_p(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') { *p = '\0'; mkdir(tmp, 0755); *p = '/'; }
    }
    mkdir(tmp, 0755);
}

FunClockStyle parse_clock_style_str(const char *s) {
    if (strcmp(s, "signature") == 0 || strcmp(s, "auto") == 0) return FUN_CLOCK_STYLE_SIGNATURE;
    if (strcmp(s, "orbital") == 0)    return FUN_CLOCK_STYLE_ORBITAL;
    if (strcmp(s, "seal") == 0)       return FUN_CLOCK_STYLE_SEAL;
    if (strcmp(s, "split_tile") == 0 || strcmp(s, "split") == 0) return FUN_CLOCK_STYLE_SPLIT_TILE;
    if (strcmp(s, "ghost") == 0)      return FUN_CLOCK_STYLE_GHOST;
    if (strcmp(s, "aperture") == 0)   return FUN_CLOCK_STYLE_APERTURE;
    if (strcmp(s, "nixie") == 0)      return FUN_CLOCK_STYLE_NIXIE;
    if (strcmp(s, "swiss") == 0)      return FUN_CLOCK_STYLE_SWISS;
    if (strcmp(s, "horizon") == 0)    return FUN_CLOCK_STYLE_HORIZON;
    if (strcmp(s, "monument") == 0)   return FUN_CLOCK_STYLE_MONUMENT;
    if (strcmp(s, "modern") == 0)     return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "chrono") == 0 || strcmp(s, "mono") == 0) return FUN_CLOCK_STYLE_CHRONO;
    if (strcmp(s, "minimal") == 0)    return FUN_CLOCK_STYLE_MINIMAL;
    if (strcmp(s, "editorial") == 0)  return FUN_CLOCK_STYLE_EDITORIAL;
    return FUN_CLOCK_STYLE_SIGNATURE;
}

static const char *clock_style_to_str(FunClockStyle st) {
    switch (st) {
        case FUN_CLOCK_STYLE_SIGNATURE:  return "auto";
        case FUN_CLOCK_STYLE_ORBITAL:    return "orbital";
        case FUN_CLOCK_STYLE_SEAL:       return "seal";
        case FUN_CLOCK_STYLE_SPLIT_TILE: return "split_tile";
        case FUN_CLOCK_STYLE_GHOST:      return "ghost";
        case FUN_CLOCK_STYLE_APERTURE:   return "aperture";
        case FUN_CLOCK_STYLE_NIXIE:      return "nixie";
        case FUN_CLOCK_STYLE_SWISS:      return "swiss";
        case FUN_CLOCK_STYLE_HORIZON:    return "horizon";
        case FUN_CLOCK_STYLE_MONUMENT:   return "monument";
        case FUN_CLOCK_STYLE_MODERN:     return "modern";
        case FUN_CLOCK_STYLE_CHRONO:     return "chrono";
        case FUN_CLOCK_STYLE_MINIMAL:    return "minimal";
        default:                         return "editorial";
    }
}

FunAmberMode parse_amber_mode_str(const char *s) {
    if (strcmp(s, "on") == 0)  return FUN_AMBER_ON;
    if (strcmp(s, "off") == 0) return FUN_AMBER_OFF;
    return FUN_AMBER_AUTO;
}

const char *amber_mode_to_str(FunAmberMode m) {
    switch (m) {
        case FUN_AMBER_ON:  return "on";
        case FUN_AMBER_OFF: return "off";
        default:            return "auto";
    }
}

/* Curated Circadian Day Arc + Mood Playlist world picker */
void load_world_params_toml(FunWorldCatalog *cat) {
    char cfg[384], path[512];
    if (!cat || !fun_sys_config_dir(cfg, sizeof cfg)) return;
    snprintf(path, sizeof path, "%s/world_params.toml", cfg);
    char *txt = fun_read_text_file(path, NULL);
    if (!txt) return;
    int cur_wi = -1;
    char *sp = NULL;
    for (char *ln = strtok_r(txt, "\r\n", &sp); ln; ln = strtok_r(NULL, "\r\n", &sp)) {
        while (*ln == ' ' || *ln == '\t') ln++;
        if (!*ln || *ln == '#') continue;
        if (ln[0] == '[') {
            char *end = strchr(ln, ']');
            if (end) {
                *end = '\0';
                cur_wi = fun_world_find(cat, ln + 1);
            }
            continue;
        }
        if (cur_wi < 0) continue;
        char *eq = strchr(ln, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = ln;
        char *ke = eq;
        while (ke > k && (ke[-1] == ' ' || ke[-1] == '\t')) *--ke = '\0';
        float v = (float)atof(eq + 1);
        FunWorldMeta *m = &cat->items[cur_wi];
        for (int pi = 0; pi < m->param_count; ++pi) {
            if (strcmp(m->params[pi].name, k) == 0) {
                if (v < m->params[pi].min_val) v = m->params[pi].min_val;
                if (v > m->params[pi].max_val) v = m->params[pi].max_val;
                m->params[pi].value = v;
                break;
            }
        }
    }
    free(txt);
}

void save_world_params_toml(const FunWorldCatalog *cat) {
    char cfg[384], path[512], tmpp[544];
    if (!cat || !fun_sys_config_dir(cfg, sizeof cfg)) return;
    mkdir_p(cfg);
    snprintf(path, sizeof path, "%s/world_params.toml", cfg);
    snprintf(tmpp, sizeof tmpp, "%s/.world_params.toml.tmp.%d", cfg, (int)getpid());
    FILE *f = fopen(tmpp, "wb");
    if (!f) return;
    for (int i = 0; i < cat->count; ++i) {
        const FunWorldMeta *m = &cat->items[i];
        bool any_custom = false;
        for (int pi = 0; pi < m->param_count; ++pi) {
            if (fabsf(m->params[pi].value - m->params[pi].default_val) > 0.002f) {
                any_custom = true; break;
            }
        }
        if (!any_custom) continue;
        fprintf(f, "[%s]\n", m->id);
        for (int pi = 0; pi < m->param_count; ++pi) {
            fprintf(f, "%s = %.4f\n", m->params[pi].name, m->params[pi].value);
        }
    }
    fclose(f);
    if (rename(tmpp, path) != 0) unlink(tmpp);
}

/* Seamless Desktop Curtain: grab a 1-frame RGBA8 snapshot of the X11 desktop bounds before window creation */
FunClockPos parse_clock_pos_str(const char *s) {
    if (strcmp(s, "top_left") == 0)    return FUN_CLOCK_POS_TOP_LEFT;
    if (strcmp(s, "center") == 0)      return FUN_CLOCK_POS_CENTER;
    if (strcmp(s, "top_right") == 0)   return FUN_CLOCK_POS_TOP_RIGHT;
    if (strcmp(s, "bottom_left") == 0) return FUN_CLOCK_POS_BOTTOM_LEFT;
    return FUN_CLOCK_POS_AUTO;
}

static const char *clock_pos_to_str(FunClockPos p) {
    switch (p) {
        case FUN_CLOCK_POS_TOP_LEFT:    return "top_left";
        case FUN_CLOCK_POS_CENTER:      return "center";
        case FUN_CLOCK_POS_TOP_RIGHT:   return "top_right";
        case FUN_CLOCK_POS_BOTTOM_LEFT: return "bottom_left";
        default:                        return "auto";
    }
}

FunMediaMode parse_media_mode_str(const char *s, bool show_media) {
    if (!show_media || strcmp(s, "off") == 0) return FUN_MEDIA_OFF;
    if (strcmp(s, "always") == 0) return FUN_MEDIA_ALWAYS;
    return FUN_MEDIA_PLAYING;
}

static const char *media_mode_to_str(FunMediaMode m) {
    switch (m) {
        case FUN_MEDIA_OFF:    return "off";
        case FUN_MEDIA_ALWAYS: return "always";
        default:               return "playing";
    }
}

void apply_favorites_csv(FunWorldCatalog *cat, const char *csv) {
    if (!cat || !csv || !*csv) return;
    char buf[1024];
    snprintf(buf, sizeof buf, "%s", csv);
    char *sp = NULL;
    for (char *tok = strtok_r(buf, ",", &sp); tok; tok = strtok_r(NULL, ",", &sp)) {
        int idx = fun_world_find(cat, tok);
        if (idx >= 0) cat->items[idx].favorite = true;
    }
}

/* Atomically persist live Studio GUI preferences back to ~/.config/lull/studio.toml,
   preserving any unmanaged keys (weather_*, lat, lon, sleep_handoff_minutes, etc.). */
void save_studio_toml(const FunStudioControls *ctrl, const FunWorldCatalog *cat) {
    char cfg[384], path[512], tmpp[544];
    if (!fun_sys_config_dir(cfg, sizeof cfg)) return;
    mkdir_p(cfg);
    snprintf(path, sizeof path, "%s/studio.toml", cfg);
    snprintf(tmpp, sizeof tmpp, "%s/.studio.toml.tmp.%d", cfg, (int)getpid());

    static const char *managed[] = {
        "version", "clock_style", "clock_24h", "clock_pos", "clock_subtle",
        "show_clock", "show_media", "media_mode", "show_weather", "weather_enabled",
        "sound_enabled", "audio_reactive", "sound_preset", "sound_volume", "sound_layer2", "sound_layer2_volume",
        "bloom", "audio_gain",
        "multi_monitor", "pacing", "minutes", "favorites",
        "amber_mode", "vinyl_mood", "touch_canvas", "day_arc",
        "playlist", "pair_world",
        "quiet_rpm_ceiling", "battery_auto_eco", "terrarium_memory",
        "ambilight_enabled", "room_light_auto", "ui_clicks", "pair_luma_bal", NULL
    };

    char *old = fun_read_text_file(path, NULL);
    FILE *f = fopen(tmpp, "wb");
    if (!f) { free(old); return; }

    fprintf(f, "version = 3\n");
    fprintf(f, "clock_style = \"%s\"\n", clock_style_to_str(ctrl->clock_style));
    fprintf(f, "clock_24h = %s\n", ctrl->clock_24h ? "true" : "false");
    fprintf(f, "clock_pos = \"%s\"\n", clock_pos_to_str(ctrl->clock_pos));
    fprintf(f, "clock_subtle = %s\n", ctrl->clock_subtle ? "true" : "false");
    fprintf(f, "show_clock = %s\n", ctrl->show_clock ? "true" : "false");
    fprintf(f, "show_media = %s\n", ctrl->media_mode != FUN_MEDIA_OFF ? "true" : "false");
    fprintf(f, "media_mode = \"%s\"\n", media_mode_to_str(ctrl->media_mode));
    fprintf(f, "show_weather = %s\n", ctrl->show_weather ? "true" : "false");
    fprintf(f, "weather_enabled = %s\n", ctrl->weather_enabled ? "true" : "false");
    fprintf(f, "sound_enabled = %s\n", ctrl->sound_enabled ? "true" : "false");
    fprintf(f, "audio_reactive = %s\n", ctrl->audio_reactive ? "true" : "false");
    fprintf(f, "sound_preset = \"%s\"\n", ctrl->sound_auto ? "auto" : fun_audio_preset_name(ctrl->sound_preset));
    fprintf(f, "sound_volume = %.2f\n", ctrl->sound_volume);
    fprintf(f, "sound_layer2 = \"%s\"\n", ctrl->sound_layer2 == FUN_SOUND_NONE ? "none" : fun_audio_preset_name(ctrl->sound_layer2));
    fprintf(f, "sound_layer2_volume = %.2f\n", ctrl->sound_layer2_volume);
    fprintf(f, "bloom = %.2f\n", ctrl->bloom_mul);
    fprintf(f, "audio_gain = %.2f\n", ctrl->audio_gain);
    const char *mm_s = ctrl->multi_mon_mode == FUN_MULTIMON_PRIMARY ? "primary_only"
                     : ctrl->multi_mon_mode == FUN_MULTIMON_PAIR ? "pair"
                     : ctrl->multi_mon_mode == FUN_MULTIMON_INDEPENDENT ? "independent" : "mirror";
    fprintf(f, "multi_monitor = \"%s\"\n", mm_s);
    const char *pc_s = ctrl->pacing_mode == FUN_PACING_SILENT ? "silent"
                     : ctrl->pacing_mode == FUN_PACING_ULTRA ? "ultra" : "whisper";
    fprintf(f, "pacing = \"%s\"\n", pc_s);
    fprintf(f, "minutes = %.0f\n", ctrl->rotate_minutes);
    fprintf(f, "amber_mode = \"%s\"\n", amber_mode_to_str(ctrl->amber_mode));
    fprintf(f, "vinyl_mood = %s\n", ctrl->vinyl_mood ? "true" : "false");
    fprintf(f, "touch_canvas = %s\n", ctrl->touch_canvas ? "true" : "false");
    fprintf(f, "day_arc = %s\n", ctrl->day_arc ? "true" : "false");
    fprintf(f, "playlist = \"%s\"\n", ctrl->playlist[0] ? ctrl->playlist : "all");
    fprintf(f, "pair_world = \"%s\"\n", ctrl->pair_world);
    fprintf(f, "quiet_rpm_ceiling = %d\n", ctrl->quiet_rpm_ceiling);
    fprintf(f, "battery_auto_eco = %s\n", ctrl->battery_auto_eco ? "true" : "false");
    fprintf(f, "terrarium_memory = %s\n", ctrl->terrarium_memory ? "true" : "false");
    fprintf(f, "ambilight_enabled = %s\n", ctrl->ambilight_enabled ? "true" : "false");
    fprintf(f, "room_light_auto = %s\n", ctrl->room_light_auto ? "true" : "false");
    fprintf(f, "ui_clicks = %s\n", ctrl->ui_clicks ? "true" : "false");
    fprintf(f, "pair_luma_bal = %.2f\n", ctrl->pair_luma_bal > 0.1f ? ctrl->pair_luma_bal : 1.0f);
    fprintf(f, "favorites = [");
    bool first = true;
    for (int i = 0; cat && i < cat->count; ++i) {
        if (!cat->items[i].favorite) continue;
        fprintf(f, "%s\"%s\"", first ? "" : ", ", cat->items[i].id);
        first = false;
    }
    fprintf(f, "]\n");

    if (old) {
        char *sp = NULL;
        for (char *line = strtok_r(old, "\r\n", &sp); line; line = strtok_r(NULL, "\r\n", &sp)) {
            char *eq = strchr(line, '=');
            if (!eq) continue;
            char key[64] = {0};
            size_t klen = (size_t)(eq - line);
            while (klen > 0 && (line[klen - 1] == ' ' || line[klen - 1] == '\t')) klen--;
            const char *ks = line;
            while (*ks == ' ' || *ks == '\t') { ks++; if (klen > 0) klen--; }
            if (klen == 0 || klen >= sizeof key) continue;
            memcpy(key, ks, klen);
            key[klen] = '\0';
            bool is_m = false;
            for (int m = 0; managed[m]; ++m) {
                if (strcmp(key, managed[m]) == 0) { is_m = true; break; }
            }
            if (!is_m) fprintf(f, "%s\n", line);
        }
        free(old);
    }
    fclose(f);
    if (rename(tmpp, path) != 0) unlink(tmpp);
}

/* Update only the selected audio keys in the shared Studio profile. */
bool save_studio_sound_toml(const AppArgs *a, unsigned changed) {
    char cfg[384], path[512], tmpp[544];
    if (!fun_sys_config_dir(cfg, sizeof cfg)) return false;
    mkdir_p(cfg);
    snprintf(path, sizeof path, "%s/studio.toml", cfg);
    snprintf(tmpp, sizeof tmpp, "%s.tmp.XXXXXX", path);

    FILE *old = fopen(path, "r");
    if (!old && errno != ENOENT) return false;

    int fd = mkstemp(tmpp);
    FILE *f = fd >= 0 ? fdopen(fd, "w") : NULL;
    if (!f) {
        if (fd >= 0) { close(fd); unlink(tmpp); }
        if (old) fclose(old);
        return false;
    }
    if (!old) {
        fprintf(f, "version = 4\n");
    }

    char volume[32], layer2_volume[32];
    snprintf(volume, sizeof volume, "%.9g", (double)a->sound_volume);
    snprintf(layer2_volume, sizeof layer2_volume, "%.9g", (double)a->sound_layer2_volume);
    const struct {
        unsigned bit;
        const char *key;
        const char *value;
        const char *quote;
    } fields[] = {
        { STUDIO_SOUND_ENABLED, "sound_enabled", a->sound_enabled ? "true" : "false", "" },
        { STUDIO_SOUND_PRESET, "sound_preset", a->sound_preset, "\"" },
        { STUDIO_SOUND_VOLUME, "sound_volume", volume, "" },
        { STUDIO_SOUND_LAYER2, "sound_layer2", a->sound_layer2, "\"" },
        { STUDIO_SOUND_LAYER2_VOLUME, "sound_layer2_volume", layer2_volume, "" },
    };
    size_t count = sizeof fields / sizeof fields[0];
    for (size_t i = 0; i < count; ++i) {
        if (changed & fields[i].bit)
            fprintf(f, "%s = %s%s%s\n", fields[i].key, fields[i].quote, fields[i].value, fields[i].quote);
    }

    char *line = NULL;
    size_t cap = 0;
    ssize_t len;
    bool top_level = true;
    while (old && (len = getline(&line, &cap, old)) >= 0) {
        const char *key = line + strspn(line, " \t");
        if (*key == '[') top_level = false;
        const char *end = key + strcspn(key, " \t=");
        bool replace = false;
        if (top_level && end[strspn(end, " \t")] == '=') {
            for (size_t i = 0; i < count; ++i) {
                if ((changed & fields[i].bit) && strlen(fields[i].key) == (size_t)(end - key)
                    && strncmp(key, fields[i].key, (size_t)(end - key)) == 0) {
                    replace = true;
                    break;
                }
            }
        }
        if (!replace) fwrite(line, 1, (size_t)len, f);
    }
    free(line);
    bool ok = !ferror(f) && (!old || feof(old));
    if (old) fclose(old);
    if (fclose(f) != 0) ok = false;
    if (ok && rename(tmpp, path) == 0) return true;
    unlink(tmpp);
    return false;
}

static void strip_quotes(const char *src, char *dst, size_t cap) {
    while (*src == ' ' || *src == '\t') src++;
    size_t len = strlen(src);
    while (len > 0 && (src[len - 1] == ' ' || src[len - 1] == '\t')) len--;
    if (len >= 2 && src[0] == '"' && src[len - 1] == '"') {
        src++;
        len -= 2;
    }
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

bool load_studio_toml(AppArgs *a) {
    if (!a) return false;
    a->show_weather = false;
    a->weather_enabled = false;
    char cfg[384], path[512];
    if (!fun_sys_config_dir(cfg, sizeof cfg)) return false;
    snprintf(path, sizeof path, "%s/studio.toml", cfg);
    char *txt = fun_read_text_file(path, NULL);
    if (!txt) return false;

    char *sp = NULL;
    for (char *ln = strtok_r(txt, "\r\n", &sp); ln; ln = strtok_r(NULL, "\r\n", &sp)) {
        while (*ln == ' ' || *ln == '\t') ln++;
        if (!*ln || *ln == '#') continue;
        char *eq = strchr(ln, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = ln, *ke = eq;
        while (ke > k && (ke[-1] == ' ' || ke[-1] == '\t')) *--ke = '\0';
        char vbuf[512];
        strip_quotes(eq + 1, vbuf, sizeof vbuf);
        bool bval = (strcmp(vbuf, "true") == 0);

        if      (strcmp(k, "clock_style") == 0)         snprintf(a->clock_style, sizeof a->clock_style, "%s", vbuf);
        else if (strcmp(k, "clock_24h") == 0)           a->clock_24h = bval;
        else if (strcmp(k, "clock_pos") == 0)           snprintf(a->clock_pos, sizeof a->clock_pos, "%s", vbuf);
        else if (strcmp(k, "clock_subtle") == 0)        a->clock_subtle = bval;
        else if (strcmp(k, "show_clock") == 0)          a->show_clock = bval;
        else if (strcmp(k, "show_media") == 0)          a->show_media = bval;
        else if (strcmp(k, "media_mode") == 0)          snprintf(a->media_mode, sizeof a->media_mode, "%s", vbuf);
        else if (strcmp(k, "show_weather") == 0)        a->show_weather = bval;
        else if (strcmp(k, "weather_enabled") == 0)     a->weather_enabled = bval;
        else if (strcmp(k, "sound_enabled") == 0)       a->sound_enabled = bval;
        else if (strcmp(k, "audio_reactive") == 0)      a->audio_reactive = bval;
        else if (strcmp(k, "sound_preset") == 0) {
            if (strcmp(vbuf, "auto") == 0 || !vbuf[0]) snprintf(a->sound_preset, sizeof a->sound_preset, "auto");
            else {
                FunSoundPreset p = fun_audio_preset_from_name(vbuf);
                snprintf(a->sound_preset, sizeof a->sound_preset, "%s",
                         p == FUN_SOUND_NONE ? "auto" : fun_audio_preset_name(p));
            }
        }
        else if (strcmp(k, "sound_volume") == 0)        a->sound_volume = (float)atof(vbuf);
        else if (strcmp(k, "sound_layer2") == 0) {
            FunSoundPreset p2 = fun_audio_preset_from_name(vbuf);
            snprintf(a->sound_layer2, sizeof a->sound_layer2, "%s",
                     p2 == FUN_SOUND_NONE ? "none" : fun_audio_preset_name(p2));
        }
        else if (strcmp(k, "sound_layer2_volume") == 0) a->sound_layer2_volume = (float)atof(vbuf);
        else if (strcmp(k, "bloom") == 0)               a->bloom_mul = (float)atof(vbuf);
        else if (strcmp(k, "audio_gain") == 0)          a->audio_gain = (float)atof(vbuf);
        else if (strcmp(k, "multi_monitor") == 0)       snprintf(a->multi_monitor, sizeof a->multi_monitor, "%s", vbuf);
        else if (strcmp(k, "pacing") == 0)              snprintf(a->pacing, sizeof a->pacing, "%s", vbuf);
        else if (strcmp(k, "minutes") == 0)             a->minutes = (float)atof(vbuf);
        else if (strcmp(k, "amber_mode") == 0)          snprintf(a->amber_mode, sizeof a->amber_mode, "%s", vbuf);
        else if (strcmp(k, "vinyl_mood") == 0)          a->vinyl_mood = bval;
        else if (strcmp(k, "touch_canvas") == 0)        a->touch_canvas = bval;
        else if (strcmp(k, "day_arc") == 0)             a->day_arc = bval;
        else if (strcmp(k, "playlist") == 0)            snprintf(a->playlist, sizeof a->playlist, "%s", vbuf);
        else if (strcmp(k, "pair_world") == 0)          snprintf(a->pair_world, sizeof a->pair_world, "%s", vbuf);
        else if (strcmp(k, "quiet_rpm_ceiling") == 0)   a->quiet_rpm_ceiling = atoi(vbuf);
        else if (strcmp(k, "battery_auto_eco") == 0)    a->battery_auto_eco = bval;
        else if (strcmp(k, "terrarium_memory") == 0)    a->terrarium_memory = bval;
        else if (strcmp(k, "ambilight_enabled") == 0)   a->ambilight_enabled = bval;
        else if (strcmp(k, "room_light_auto") == 0)     a->room_light_auto = bval;
        else if (strcmp(k, "ui_clicks") == 0)           a->ui_clicks = bval;
        else if (strcmp(k, "pair_luma_bal") == 0)       a->pair_luma_bal = (float)atof(vbuf);
    }
    free(txt);
    return true;
}

static bool idle_settings_path(char *out, size_t cap) {
    char cfg[384];
    if (fun_sys_config_dir(cfg, sizeof cfg)) {
        snprintf(out, cap, "%s/settings.toml", cfg);
        return true;
    }
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) {
        snprintf(out, cap, "%s/lull/settings.toml", xdg);
        return true;
    }
    const char *home = getenv("HOME");
    if (home && *home) {
        snprintf(out, cap, "%s/.config/lull/settings.toml", home);
        return true;
    }
    return false;
}

bool load_idle_settings_toml(bool *out_enabled, float *out_minutes) {
    if (out_enabled) *out_enabled = true;
    if (out_minutes) *out_minutes = 13.0f;
    char path[512];
    if (!idle_settings_path(path, sizeof path)) return false;
    char *txt = fun_read_text_file(path, NULL);
    if (!txt) return false;
    char *sp = NULL;
    for (char *ln = strtok_r(txt, "\r\n", &sp); ln; ln = strtok_r(NULL, "\r\n", &sp)) {
        while (*ln == ' ' || *ln == '\t') ln++;
        if (!*ln || *ln == '#') continue;
        char *eq = strchr(ln, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = ln, *ke = eq;
        while (ke > k && (ke[-1] == ' ' || ke[-1] == '\t')) *--ke = '\0';
        char vbuf[128];
        strip_quotes(eq + 1, vbuf, sizeof vbuf);
        if (strcmp(k, "idle_enabled") == 0 && out_enabled) {
            if (strcmp(vbuf, "true") == 0) *out_enabled = true;
            else if (strcmp(vbuf, "false") == 0) *out_enabled = false;
        } else if (strcmp(k, "idle_minutes") == 0 && out_minutes) {
            float m = (float)atof(vbuf);
            if (m >= 1.0f && m <= 1440.0f) *out_minutes = m;
        }
    }
    free(txt);
    return true;
}

bool save_idle_settings_toml(bool enabled, float minutes) {
    if (minutes < 1.0f) minutes = 1.0f;
    if (minutes > 1440.0f) minutes = 1440.0f;
    char path[512], dir[512], tmpp[576];
    if (!idle_settings_path(path, sizeof path)) return false;
    snprintf(dir, sizeof dir, "%s", path);
    char *slash = strrchr(dir, '/');
    if (slash) {
        *slash = '\0';
        mkdir_p(dir);
    }
    snprintf(tmpp, sizeof tmpp, "%s.tmp.XXXXXX", path);

    char *old = NULL;
    struct stat st_existing;
    if (stat(path, &st_existing) == 0) {
        old = fun_read_text_file(path, NULL);
        if (!old) return false; /* Never clobber an unreadable existing settings.toml */
    }
    int fd = mkstemp(tmpp);
    if (fd < 0) { free(old); return false; }
    (void)fchmod(fd, 0600);
    FILE *f = fdopen(fd, "wb");
    if (!f) { close(fd); unlink(tmpp); free(old); return false; }

    char min_line[64];
    float rounded = floorf(minutes + 0.5f);
    if (fabsf(minutes - rounded) < 0.01f)
        snprintf(min_line, sizeof min_line, "idle_minutes = %d\n", (int)rounded);
    else
        snprintf(min_line, sizeof min_line, "idle_minutes = %.1f\n", minutes);

    bool wrote_enabled = false;
    bool wrote_minutes = false;
    if (old) {
        const char *p = old;
        while (*p) {
            const char *nl = strchr(p, '\n');
            size_t len = nl ? (size_t)(nl - p) : strlen(p);
            size_t trimmed_len = (len > 0 && p[len - 1] == '\r') ? len - 1 : len;

            /* Identify key if this is a top-level key = value line */
            const char *ks = p;
            while (ks < p + trimmed_len && (*ks == ' ' || *ks == '\t')) ks++;
            const char *eq = memchr(ks, '=', (size_t)((p + trimmed_len) - ks));
            bool matched_enabled = false, matched_minutes = false;
            if (eq && *ks != '#') {
                const char *ke = eq;
                while (ke > ks && (ke[-1] == ' ' || ke[-1] == '\t')) ke--;
                size_t klen = (size_t)(ke - ks);
                if (klen == 12 && memcmp(ks, "idle_enabled", 12) == 0) matched_enabled = true;
                else if (klen == 12 && memcmp(ks, "idle_minutes", 12) == 0) matched_minutes = true;
            }
            if (matched_enabled) {
                fprintf(f, "idle_enabled = %s\n", enabled ? "true" : "false");
                wrote_enabled = true;
            } else if (matched_minutes) {
                fputs(min_line, f);
                wrote_minutes = true;
            } else {
                fwrite(p, 1, trimmed_len, f);
                fputc('\n', f);
            }
            p = nl ? nl + 1 : p + len;
        }
        free(old);
    }
    if (!wrote_enabled) fprintf(f, "idle_enabled = %s\n", enabled ? "true" : "false");
    if (!wrote_minutes) fputs(min_line, f);

    bool ok = (fflush(f) == 0);
    if (fclose(f) != 0) ok = false;
    if (!ok || rename(tmpp, path) != 0) {
        unlink(tmpp);
        return false;
    }
    return true;
}

