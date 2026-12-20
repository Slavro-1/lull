#include "config_io.h"
#include <ctype.h>
#include <limits.h>
#include <fcntl.h>
#include <libgen.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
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
    if (strcmp(s, "split_tile") == 0 || strcmp(s, "split") == 0) return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "ghost") == 0)      return FUN_CLOCK_STYLE_MINIMAL;
    if (strcmp(s, "aperture") == 0)   return FUN_CLOCK_STYLE_ORBITAL;
    if (strcmp(s, "nixie") == 0)      return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "swiss") == 0)      return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "horizon") == 0)    return FUN_CLOCK_STYLE_MINIMAL;
    if (strcmp(s, "monument") == 0)   return FUN_CLOCK_STYLE_EDITORIAL;
    if (strcmp(s, "modern") == 0)     return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "chrono") == 0 || strcmp(s, "mono") == 0) return FUN_CLOCK_STYLE_MODERN;
    if (strcmp(s, "minimal") == 0)    return FUN_CLOCK_STYLE_MINIMAL;
    if (strcmp(s, "editorial") == 0)  return FUN_CLOCK_STYLE_EDITORIAL;
    return FUN_CLOCK_STYLE_SIGNATURE;
}

static const char *clock_style_to_str(FunClockStyle st) {
    switch (st) {
        case FUN_CLOCK_STYLE_SIGNATURE:  return "auto";
        case FUN_CLOCK_STYLE_ORBITAL:    return "orbital";
        case FUN_CLOCK_STYLE_SEAL:       return "seal";
        case FUN_CLOCK_STYLE_SPLIT_TILE: return "modern";
        case FUN_CLOCK_STYLE_GHOST:      return "minimal";
        case FUN_CLOCK_STYLE_APERTURE:   return "orbital";
        case FUN_CLOCK_STYLE_NIXIE:      return "modern";
        case FUN_CLOCK_STYLE_SWISS:      return "modern";
        case FUN_CLOCK_STYLE_HORIZON:    return "minimal";
        case FUN_CLOCK_STYLE_MONUMENT:   return "editorial";
        case FUN_CLOCK_STYLE_MODERN:     return "modern";
        case FUN_CLOCK_STYLE_CHRONO:     return "modern";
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

bool save_world_params_toml(const FunWorldCatalog *cat) {
    char cfg[384], path[512], tmpp[544];
    if (!cat || !fun_sys_config_dir(cfg, sizeof cfg)) return false;
    mkdir_p(cfg);
    snprintf(path, sizeof path, "%s/world_params.toml", cfg);
    snprintf(tmpp, sizeof tmpp, "%s/.world_params.toml.tmp.%d", cfg, (int)getpid());
    FILE *f = fopen(tmpp, "wb");
    if (!f) return false;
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
    bool ok = !ferror(f);
    if (fclose(f) != 0) ok = false;
    if (ok) ok = rename(tmpp, path) == 0;
    if (!ok) unlink(tmpp);
    return ok;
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

/* Find the end of a top-level statement, including multiline values. */
static const char *toml_statement(const char *p, const char **comment, FILE *nested_comments) {
    int depth = 0;
    char quote = 0;
    bool triple = false;
    if (comment) *comment = NULL;
    while (*p) {
        char ch = *p++;
        if (quote) {
            if (quote == '"' && ch == '\\' && *p) ++p;
            else if (ch == quote && (!triple || (p[0] == quote && p[1] == quote))) {
                if (triple) {
                    p += 2;
                    while (*p == quote) ++p;
                }
                quote = 0;
            }
        } else if (ch == '#') {
            const char *hash = p - 1;
            p += strcspn(p, "\n");
            if (!depth && comment) *comment = hash;
            if (depth && nested_comments) {
                fwrite(hash, 1, (size_t)(p - hash), nested_comments);
                fputc('\n', nested_comments);
            }
        } else if (ch == '"' || ch == '\'') {
            quote = ch;
            triple = p[0] == ch && p[1] == ch;
            if (triple) p += 2;
        } else if (ch == '[' || ch == '{') {
            ++depth;
        } else if (depth && (ch == ']' || ch == '}')) {
            --depth;
        } else if (ch == '\n' && !depth) {
            break;
        }
    }
    return p;
}

static const char *toml_value(const char *p, const char *end, char *key, size_t cap) {
    p += strspn(p, " \t");
    const char *name = p;
    char quote = (*p == '"' || *p == '\'') ? *p++ : 0;
    if (quote) name++;
    while (p < end && (quote ? *p != quote : (isalnum((unsigned char)*p) || *p == '_' || *p == '-')))
        ++p;
    size_t len = (size_t)(p - name);
    if (!len || len >= cap) return NULL;
    if (quote && (p == end || *p++ != quote)) return NULL;
    p += strspn(p, " \t");
    if (p >= end || *p++ != '=') return NULL;
    memcpy(key, name, len);
    key[len] = '\0';
    return p + strspn(p, " \t");
}

/* Merge generated assignments before the first table header. Keep inline comments,
   standalone comments and untouched values, and atomically replace the original file. */
static bool update_toml(const char *path, const char *updates, const char *initial) {
    struct Entry { char key[64]; const char *text; size_t len; bool written; } entries[64] = {0};
    size_t count = 0;
    for (const char *p = updates; *p;) {
        const char *end = toml_statement(p, NULL, NULL);
        if (count == sizeof entries / sizeof *entries ||
            !toml_value(p, end, entries[count].key, sizeof entries[count].key)) return false;
        entries[count].text = p;
        entries[count++].len = (size_t)(end - p);
        p = end;
    }

    char parent[512], tmp[576];
    snprintf(parent, sizeof parent, "%s", path);
    int lock = open(dirname(parent), O_RDONLY | O_CLOEXEC);
    if (lock < 0) return false;
    if (flock(lock, LOCK_EX) < 0) { close(lock); return false; }

    struct stat st;
    int stat_result = stat(path, &st);
    bool exists = stat_result == 0;
    char *old = exists ? fun_read_text_file(path, NULL) : NULL;
    if ((exists && !old) || (!exists && errno != ENOENT)) { close(lock); return false; }
    snprintf(tmp, sizeof tmp, "%s.tmp.XXXXXX", path);
    int fd = mkstemp(tmp);
    FILE *f = fd >= 0 ? fdopen(fd, "wb") : NULL;
    if (!f) {
        if (fd >= 0) { close(fd); unlink(tmp); }
        free(old);
        close(lock);
        return false;
    }

    if (!exists && initial) fputs(initial, f);
    const char *p = old ? old : "";
    while (*p && p[strspn(p, " \t")] != '[') {
        const char *comment;
        const char *end = toml_statement(p, &comment, NULL);
        char key[64];
        size_t i = 0;
        if (toml_value(p, end, key, sizeof key)) {
            while (i < count && strcmp(key, entries[i].key)) ++i;
        } else {
            i = count;
        }
        if (i == count) {
            fwrite(p, 1, (size_t)(end - p), f);
            if (end[-1] != '\n') fputc('\n', f);
        } else if (!entries[i].written) {
            fwrite(entries[i].text, 1, entries[i].len - 1, f);
            if (comment) {
                fputc(' ', f);
                fwrite(comment, 1, (size_t)(end - comment), f);
            }
            if (!comment || end[-1] != '\n') fputc('\n', f);
            if (memchr(p, '\n', (size_t)(end - p - 1))) toml_statement(p, NULL, f);
            entries[i].written = true;
        }
        p = end;
    }
    for (size_t i = 0; i < count; ++i)
        if (!entries[i].written) fwrite(entries[i].text, 1, entries[i].len, f);
    fputs(p, f);
    free(old);
    bool ok = !ferror(f);
    if (fclose(f) != 0) ok = false;
    if (ok) ok = rename(tmp, path) == 0;
    if (!ok) unlink(tmp);
    close(lock);
    return ok;
}

static bool studio_path(char *path, size_t cap) {
    char cfg[384];
    if (!fun_sys_config_dir(cfg, sizeof cfg)) return false;
    mkdir_p(cfg);
    return snprintf(path, cap, "%s/studio.toml", cfg) < (int)cap;
}

bool save_studio_geometry_toml(const AppArgs *a, bool onboarding_completed) {
    char path[512], fields[384];
    if (!a->has_window_geom || !studio_path(path, sizeof path)) return false;
    snprintf(fields, sizeof fields,
             "window_x = %d\nwindow_y = %d\nwindow_w = %d\nwindow_h = %d\n"
             "window_maximized = %s\nwindow_fullscreen = %s\nonboarding_completed = %s\n",
             a->window_x, a->window_y, a->window_w, a->window_h,
             a->window_maximized ? "true" : "false", a->window_fullscreen ? "true" : "false",
             onboarding_completed ? "true" : "false");
    return update_toml(path, fields, NULL);
}

bool save_studio_toml(const FunStudioControls *ctrl, const FunWorldCatalog *cat) {
    char path[512], *updates = NULL;
    size_t size = 0;
    if (!studio_path(path, sizeof path)) return false;
    FILE *f = open_memstream(&updates, &size);
    if (!f) return false;

    fprintf(f, "version = 4\n");
    fprintf(f, "clock_style = \"%s\"\n", clock_style_to_str(ctrl->clock_style));
    fprintf(f, "clock_mode = \"%s\"\n", fun_clock_mode_name(ctrl->clock_mode));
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
    fprintf(f, "minutes = %.9g\n", (double)ctrl->rotate_minutes);
    fprintf(f, "order = \"%s\"\n", ctrl->order[0] ? ctrl->order : "random");
    fprintf(f, "onboarding_completed = %s\n", ctrl->onboarding_completed ? "true" : "false");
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

    bool ok = !ferror(f);
    if (fclose(f) != 0) ok = false;
    if (ok) ok = update_toml(path, updates, NULL);
    free(updates);
    return ok;
}

/* Update only the selected audio keys in the shared Studio profile. */
bool save_studio_sound_toml(const AppArgs *a, unsigned changed) {
    char path[512], *updates = NULL;
    size_t size = 0;
    if (!studio_path(path, sizeof path)) return false;
    FILE *f = open_memstream(&updates, &size);
    if (!f) return false;
    if (changed & STUDIO_SOUND_ENABLED)
        fprintf(f, "sound_enabled = %s\n", a->sound_enabled ? "true" : "false");
    if (changed & STUDIO_SOUND_PRESET)
        fprintf(f, "sound_preset = \"%s\"\n", a->sound_preset);
    if (changed & STUDIO_SOUND_VOLUME)
        fprintf(f, "sound_volume = %.9g\n", (double)a->sound_volume);
    if (changed & STUDIO_SOUND_LAYER2)
        fprintf(f, "sound_layer2 = \"%s\"\n", a->sound_layer2);
    if (changed & STUDIO_SOUND_LAYER2_VOLUME)
        fprintf(f, "sound_layer2_volume = %.9g\n", (double)a->sound_layer2_volume);
    bool ok = fclose(f) == 0 && update_toml(path, updates,
                                           "version = 4\nonboarding_completed = false\n");
    free(updates);
    return ok;
}

static void copy_toml_value(const char *src, const char *end, char *dst, size_t cap) {
    while (end > src && isspace((unsigned char)end[-1])) --end;
    if (end - src >= 2 && (*src == '"' || *src == '\'') && end[-1] == *src) {
        ++src;
        --end;
    }
    size_t len = (size_t)(end - src);
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void read_favorites(const char *p, const char *end, char *csv, size_t cap) {
    size_t pos = 0;
    csv[0] = '\0';
    if (*p != '[') return;
    for (++p; p < end && *p != ']'; ++p) {
        if (*p == '#') {
            while (p + 1 < end && p[1] != '\n') ++p;
        } else if (*p == '"' || *p == '\'') {
            const char quote = *p++;
            const char *start = p;
            while (p < end && *p != quote) {
                if (quote == '"' && *p == '\\' && p + 1 < end) ++p;
                ++p;
            }
            if (p == end) break;
            size_t len = (size_t)(p - start);
            if (!len || pos + (pos != 0) + len >= cap) continue;
            if (pos) csv[pos++] = ',';
            memcpy(csv + pos, start, len);
            pos += len;
            csv[pos] = '\0';
        }
    }
}

static int toml_int(const char *s) {
    char *end;
    errno = 0;
    long n = strtol(s, &end, 10);
    return errno || *end || n < INT_MIN || n > INT_MAX ? 0 : (int)n;
}

bool load_studio_toml(AppArgs *a) {
    if (!a) return false;
    a->show_weather = false;
    a->weather_enabled = false;
    a->onboarding_completed = a->has_onboarding_completed = false;
    a->has_clock_mode = false;
    a->has_window_geom = false;
    a->window_x = a->window_y = a->window_w = a->window_h = 0;
    a->window_maximized = a->window_fullscreen = false;
    char cfg[384], path[512];
    if (!fun_sys_config_dir(cfg, sizeof cfg)) return false;
    snprintf(path, sizeof path, "%s/studio.toml", cfg);
    char *txt = fun_read_text_file(path, NULL);
    if (!txt) return false;

    a->onboarding_completed = true; /* Profiles predating onboarding are already set up. */
    for (const char *p = txt; *p;) {
        if (p[strspn(p, " \t")] == '[') break;
        const char *comment, *end = toml_statement(p, &comment, NULL);
        char k[64];
        const char *value = toml_value(p, end, k, sizeof k);
        p = end;
        if (!value) continue;
        if (comment) end = comment;
        if (strcmp(k, "favorites") == 0) {
            read_favorites(value, end, a->favorites, sizeof a->favorites);
            continue;
        }
        char vbuf[512];
        copy_toml_value(value, end, vbuf, sizeof vbuf);
        bool bval = (strcmp(vbuf, "true") == 0);

        if      (strcmp(k, "clock_style") == 0)         snprintf(a->clock_style, sizeof a->clock_style, "%.*s", (int)sizeof a->clock_style - 1, vbuf);
        else if (strcmp(k, "clock_mode") == 0) {
            strcpy(a->clock_mode, fun_clock_mode_name(fun_clock_mode_parse(vbuf)));
            a->has_clock_mode = true;
        }
        else if (strcmp(k, "clock_24h") == 0)           a->clock_24h = bval;
        else if (strcmp(k, "clock_pos") == 0)           snprintf(a->clock_pos, sizeof a->clock_pos, "%.*s", (int)sizeof a->clock_pos - 1, vbuf);
        else if (strcmp(k, "clock_subtle") == 0)        a->clock_subtle = bval;
        else if (strcmp(k, "show_clock") == 0)          a->show_clock = bval;
        else if (strcmp(k, "show_media") == 0)          a->show_media = bval;
        else if (strcmp(k, "media_mode") == 0)          snprintf(a->media_mode, sizeof a->media_mode, "%.*s", (int)sizeof a->media_mode - 1, vbuf);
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
        else if (strcmp(k, "multi_monitor") == 0)       snprintf(a->multi_monitor, sizeof a->multi_monitor, "%.*s", (int)sizeof a->multi_monitor - 1, vbuf);
        else if (strcmp(k, "pacing") == 0)              snprintf(a->pacing, sizeof a->pacing, "%.*s", (int)sizeof a->pacing - 1, vbuf);
        else if (strcmp(k, "minutes") == 0)             a->minutes = (float)atof(vbuf);
        else if (strcmp(k, "amber_mode") == 0)          snprintf(a->amber_mode, sizeof a->amber_mode, "%.*s", (int)sizeof a->amber_mode - 1, vbuf);
        else if (strcmp(k, "vinyl_mood") == 0)          a->vinyl_mood = bval;
        else if (strcmp(k, "touch_canvas") == 0)        a->touch_canvas = bval;
        else if (strcmp(k, "day_arc") == 0)             a->day_arc = bval;
        else if (strcmp(k, "playlist") == 0)            snprintf(a->playlist, sizeof a->playlist, "%.*s", (int)sizeof a->playlist - 1, vbuf);
        else if (strcmp(k, "pair_world") == 0)          snprintf(a->pair_world, sizeof a->pair_world, "%.*s", (int)sizeof a->pair_world - 1, vbuf);
        else if (strcmp(k, "quiet_rpm_ceiling") == 0)   a->quiet_rpm_ceiling = atoi(vbuf);
        else if (strcmp(k, "battery_auto_eco") == 0)    a->battery_auto_eco = bval;
        else if (strcmp(k, "terrarium_memory") == 0)    a->terrarium_memory = bval;
        else if (strcmp(k, "ambilight_enabled") == 0)   a->ambilight_enabled = bval;
        else if (strcmp(k, "room_light_auto") == 0)     a->room_light_auto = bval;
        else if (strcmp(k, "ui_clicks") == 0)           a->ui_clicks = bval;
        else if (strcmp(k, "pair_luma_bal") == 0)       a->pair_luma_bal = (float)atof(vbuf);
        else if (strcmp(k, "order") == 0 &&
                 (!strcmp(vbuf, "random") || !strcmp(vbuf, "sequential") || !strcmp(vbuf, "day_arc")))
            snprintf(a->order, sizeof a->order, "%.*s", (int)sizeof a->order - 1, vbuf);
        else if (strcmp(k, "onboarding_completed") == 0) {
            a->has_onboarding_completed = true;
            a->onboarding_completed = bval;
        }
        else if (strcmp(k, "window_x") == 0)           a->window_x = toml_int(vbuf);
        else if (strcmp(k, "window_y") == 0)           a->window_y = toml_int(vbuf);
        else if (strcmp(k, "window_w") == 0)           a->window_w = toml_int(vbuf);
        else if (strcmp(k, "window_h") == 0)           a->window_h = toml_int(vbuf);
        else if (strcmp(k, "window_maximized") == 0)   a->window_maximized = bval;
        else if (strcmp(k, "window_fullscreen") == 0)  a->window_fullscreen = bval;
    }
    free(txt);
    if (!a->has_clock_mode) strcpy(a->clock_mode, a->show_clock ? "builtin" : "off");
    a->show_clock = strcmp(a->clock_mode, "off") != 0;
    a->has_window_geom = a->window_w >= 640 && a->window_h >= 400;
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
    if (out_enabled) *out_enabled = false;
    if (out_minutes) *out_minutes = 13.0f;
    char path[512];
    if (!idle_settings_path(path, sizeof path)) return false;
    char *txt = fun_read_text_file(path, NULL);
    if (!txt) return false;
    for (const char *p = txt; *p;) {
        if (p[strspn(p, " \t")] == '[') break;
        const char *comment, *end = toml_statement(p, &comment, NULL);
        char k[64];
        const char *value = toml_value(p, end, k, sizeof k);
        p = end;
        if (!value) continue;
        char vbuf[128];
        copy_toml_value(value, comment ? comment : end, vbuf, sizeof vbuf);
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
    minutes = fminf(1440.0f, fmaxf(1.0f, minutes));
    char path[512], dir[512], fields[128];
    if (!idle_settings_path(path, sizeof path)) return false;
    snprintf(dir, sizeof dir, "%s", path);
    mkdir_p(dirname(dir));
    float rounded = roundf(minutes);
    if (fabsf(minutes - rounded) < 0.01f) minutes = rounded;
    snprintf(fields, sizeof fields, "idle_enabled = %s\nidle_minutes = %.6g\n",
             enabled ? "true" : "false", (double)minutes);
    return update_toml(path, fields, NULL);
}
