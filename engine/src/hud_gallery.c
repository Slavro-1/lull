#include "hud_internal.h"

#define MAX_CATEGORIES 9
static const char *kCategories[MAX_CATEGORIES] = {
    "All", "Curated", "★ Fav", "Day Arc", "Living Sim", "Atmosphere", "Diorama", "Horology", "Astra"};

static const char *const kSignatureWorlds[] = {
    "rainroom", "hifi", "alcove", "sumi", "aurora", "mycelium"
};
#define SIGNATURE_WORLD_COUNT ((int)(sizeof(kSignatureWorlds) / sizeof(kSignatureWorlds[0])))

static bool is_signature_world(const char *id) {
    if (!id) return false;
    for (int i = 0; i < SIGNATURE_WORLD_COUNT; ++i) {
        if (strcmp(id, kSignatureWorlds[i]) == 0) return true;
    }
    return false;
}

int hud_gallery_category_count(void) {
    return MAX_CATEGORIES;
}

static bool is_day_arc_world_now(const char *id) {
    time_t now = time(NULL);
    struct tm lt;
    localtime_r(&now, &lt);
    int hr = lt.tm_hour;
    if (hr >= 6 && hr < 12) {
        return !strcmp(id, "sumi") || !strcmp(id, "counterform") || !strcmp(id, "cistern") ||
               !strcmp(id, "greenhouse") || !strcmp(id, "carillon") || !strcmp(id, "coral");
    } else if (hr >= 12 && hr < 17) {
        return !strcmp(id, "selvedge") || !strcmp(id, "pelagic") || !strcmp(id, "iris") ||
               !strcmp(id, "prism") || !strcmp(id, "ferro") || !strcmp(id, "chladni");
    } else if (hr >= 17 && hr < 21) {
        return !strcmp(id, "stratos") || !strcmp(id, "aerostat") || !strcmp(id, "alcove") ||
               !strcmp(id, "calyx") || !strcmp(id, "yukimi") || !strcmp(id, "mycelium");
    } else {
        return !strcmp(id, "observatory") || !strcmp(id, "cydippe") || !strcmp(id, "rainroom") ||
               !strcmp(id, "vesper") || !strcmp(id, "aurora") || !strcmp(id, "hifi");
    }
}

static bool world_matches_category(const FunWorldMeta *m, int cat_idx) {
    if (cat_idx <= 0) return true;
    if (cat_idx == 1) return is_signature_world(m->id);
    if (cat_idx == 2) return m->favorite;
    if (cat_idx == 3) return is_day_arc_world_now(m->id);
    if (cat_idx == 4) return strcasecmp(m->category, "Living Sim") == 0;
    if (cat_idx == 5) return strcasecmp(m->category, "Atmosphere") == 0;
    if (cat_idx == 6) return strcasecmp(m->category, "2.5D Diorama") == 0;
    if (cat_idx == 7) return strcasecmp(m->category, "Horology & Space") == 0;
    if (cat_idx == 8) return strcasecmp(m->category, "Astra Original") == 0;
    return true;
}

static bool ensure_thumb_loaded(FunWorldMeta *m) {
    if (m->thumb_tex) return false;
    char cache[384], path[640];
    if (!fun_sys_cache_dir(cache, sizeof(cache))) return false;
    snprintf(path, sizeof(path), "%s/thumbs/%s.png", cache, m->id);
    struct stat st;
    /* Only load true rendered scene thumbnails — never fall back to isolated albedo cutouts! */
    if (stat(path, &st) != 0) return false;
    FunImageRGBA img;
    if (!fun_png_load_rgba(path, &img, true)) return false;
    glGenTextures(1, &m->thumb_tex);
    glBindTexture(GL_TEXTURE_2D, m->thumb_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, img.width, img.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.pixels);
    fgl_GenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    m->thumb_w = img.width;
    m->thumb_h = img.height;
    fun_image_free(&img);
    return true;
}

typedef struct PaletteAction {
    const char *label;
    const char *hint;
    int action_id;
} PaletteAction;

static const PaletteAction kPaletteActions[] = {
    {"Clock: Auto per World",         "Each world displays its own bespoke timepiece", 1},
    {"Toggle Ambient Sound",          "Crossfade world-matched soundscape & Vinyl Jazz", 2},
    {"Soundscape: Auto per World",    "Follow each world's custom acoustic design", 3},
    {"Cycle Amber Watch",             "Off / Auto (23:00–06:00) / On candlelight", 4},
    {"Toggle Vinyl Mood",             "Infuse live album-art colors into scene glow", 5},
    {"Toggle Touch the Canvas",       "Interactive water/light ripples in Studio", 6},
    {"Toggle Circadian Day Arc",      "Curated morning / afternoon / dusk / night worlds", 7},
    {"Display: Pair Mode",            "Complementary calm world on second screen", 8},
    {"Display: Mirror Mode",          "Zero-cost GPU mirror across displays", 9},
    {"Focus Timer: 25 min",           "Start a 25-minute calm Pomodoro ring", 10},
    {"Focus Timer: 50 min",           "Start a 50-minute deep-work session", 11},
    {"Toggle Local Weather",          "Live Open-Meteo precipitation & temperature", 12},
    {"Open Lull Gallery",             "Browse all 24 worlds & studio inspector", 13},
    {"Zen Mode (Hide UI)",            "Hide all overlays cleanly (press H to restore)", 14},
    {"Rotate: Next World",            "Advance to the next world in the active playlist", 15},
    {"Snooze Auto-Idle: 1 hour",      "Pause screensaver watcher for 60 minutes", 16},
    {"Snooze Auto-Idle: Until resumed","Pause screensaver watcher indefinitely", 17},
    {"Resume Auto-Idle",              "Re-arm screensaver watcher immediately", 18},
    {"Start Screensaver Now",         "Launch fullscreen Lull screensaver immediately", 19},
    {"Toggle Background Ambient Audio","Start or stop headless background soundscape", 20},
    {"Replay Welcome Tour",           "Walk through mood playlists, auto-idle & shortcuts", 21},
    {"Copy Scrubbed Diagnostics",     "Copy anonymized system report to clipboard", 22},
    {"Playlist: Deep Work",           "Switch rotation playlist to Deep Work", 23},
    {"Playlist: Late Night",          "Switch rotation playlist to Late Night", 24},
    {"Playlist: Favorites",           "Switch rotation playlist to your starred worlds", 25},
};
#define PALETTE_ACTION_COUNT ((int)(sizeof(kPaletteActions) / sizeof(kPaletteActions[0])))

static bool str_ci_contains(const char *hay, const char *needle) {
    if (!needle || !*needle) return true;
    if (!hay) return false;
    size_t nlen = strlen(needle);
    for (; *hay; ++hay) {
        size_t i = 0;
        while (i < nlen && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) ++i;
        if (i == nlen) return true;
    }
    return false;
}

int hud_execute_palette_action(FunHUD *hud, int action_id, FunWorldCatalog *cat,
                                  FunStudioControls *ctrl, const FunWorldMeta *wm, bool *changed) {
    (void)cat;
    if (changed) *changed = true;
    switch (action_id) {
        case 1: ctrl->show_clock = true; ctrl->clock_style = FUN_CLOCK_STYLE_SIGNATURE; ctrl->clock_pos = FUN_CLOCK_POS_AUTO; break;
        case 2: ctrl->sound_enabled = !ctrl->sound_enabled; break;
        case 3: ctrl->sound_auto = true; if (wm) ctrl->sound_preset = wm->sound_preset; ctrl->sound_enabled = true; break;
        case 4: ctrl->amber_mode = (FunAmberMode)(((int)ctrl->amber_mode + 1) % FUN_AMBER_COUNT); break;
        case 5: ctrl->vinyl_mood = !ctrl->vinyl_mood; break;
        case 6: ctrl->touch_canvas = !ctrl->touch_canvas; break;
        case 7: hud_select_playlist(ctrl, ctrl->day_arc || !strcmp(ctrl->playlist, "day_arc") ? 0 : 2); break;
        case 8: ctrl->multi_mon_mode = FUN_MULTIMON_PAIR; break;
        case 9: ctrl->multi_mon_mode = FUN_MULTIMON_MIRROR; break;
        case 10: ctrl->focus_active = true; ctrl->focus_total_sec = 25.0 * 60.0; ctrl->focus_remaining_sec = ctrl->focus_total_sec; break;
        case 11: ctrl->focus_active = true; ctrl->focus_total_sec = 50.0 * 60.0; ctrl->focus_remaining_sec = ctrl->focus_total_sec; break;
        case 12: ctrl->weather_enabled = !ctrl->weather_enabled; ctrl->show_weather = ctrl->weather_enabled; break;
        case 13: fun_hud_set_palette_open(hud, false); fun_hud_set_gallery_open(hud, true); if (changed) *changed = false; return -1;
        case 14: fun_hud_set_palette_open(hud, false); ctrl->zen_mode = !ctrl->zen_mode; return -1;
        case 15: ctrl->pending_rotate_now = true; break;
        case 16:
            fun_sys_idle_caffeine(60);
            fun_hud_show_notice(hud, "Auto-Idle Snoozed", "Paused for 1 hour (settings kept)");
            if (changed) *changed = false;
            break;
        case 17:
            fun_sys_idle_caffeine(-1);
            fun_hud_show_notice(hud, "Auto-Idle Snoozed", "Paused until resumed (settings kept)");
            if (changed) *changed = false;
            break;
        case 18:
            fun_sys_idle_caffeine(0);
            fun_hud_show_notice(hud, "Auto-Idle Resumed", "Screensaver watcher is active again");
            if (changed) *changed = false;
            break;
        case 19: ctrl->pending_start_saver = true; break;
        case 20: ctrl->pending_ambient_toggle = true; break;
        case 21: ctrl->pending_open_tour = true; break;
        case 22: ctrl->pending_copy_diagnostics = true; break;
        case 23: hud_select_playlist(ctrl, 3); break;
        case 24: hud_select_playlist(ctrl, 4); break;
        case 25: hud_select_playlist(ctrl, 1); break;
        default: if (changed) *changed = false; break;
    }
    fun_hud_set_palette_open(hud, false);
    return -1;
}

void hud_build_palette_matches(FunHUD *hud, const FunWorldCatalog *cat) {
    hud->palette_match_count = 0;
    const char *q = hud->palette_query;
    if (cat) {
        for (int i = 0; i < cat->count && hud->palette_match_count < 8; ++i) {
            const FunWorldMeta *m = &cat->items[i];
            if (str_ci_contains(m->name, q) || str_ci_contains(m->id, q) ||
                str_ci_contains(m->category, q) || str_ci_contains(m->subtitle, q)) {
                int idx = hud->palette_match_count++;
                hud->palette_match_kind[idx] = 0;
                hud->palette_match_arg[idx] = i;
            }
        }
    }
    for (int i = 0; i < PALETTE_ACTION_COUNT && hud->palette_match_count < 10; ++i) {
        if (str_ci_contains(kPaletteActions[i].label, q) || str_ci_contains(kPaletteActions[i].hint, q)) {
            int idx = hud->palette_match_count++;
            hud->palette_match_kind[idx] = 1;
            hud->palette_match_arg[idx] = kPaletteActions[i].action_id;
        }
    }
    if (hud->palette_sel >= hud->palette_match_count) hud->palette_sel = 0;
    if (hud->palette_sel < 0) hud->palette_sel = 0;
}

/* The scene texture is bottom-up, while the quad renderer expects top-down
   artwork. Downsample and flip on the GPU without reading the scene back. */
GLuint hud_live_preview(FunHUD *hud, FunPipeline *pipe) {
    if (!hud->preview_tex) {
        GLint tex, draw;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
        glGenTextures(1, &hud->preview_tex);
        glBindTexture(GL_TEXTURE_2D, hud->preview_tex);
        fun_gl_tex_storage_2d(GL_TEXTURE_2D, GL_RGBA8, 960, 540);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, tex);
        fgl_GenFramebuffers(1, &hud->preview_fbo);
        fgl_BindFramebuffer(GL_DRAW_FRAMEBUFFER, hud->preview_fbo);
        fgl_FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hud->preview_tex, 0);
        fgl_BindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
    }
    int w = pipe->width, h = pipe->height;
    int dx = (int)fmaxf(0, (w - h * 16.f / 9) / 2), dy = (int)fmaxf(0, (h - w * 9.f / 16) / 2);
    glDisable(GL_SCISSOR_TEST);
    fun_gl_blit_fbo(pipe->ldr_fbo, hud->preview_fbo, dx, h - dy, w - dx, dy, 0, 0, 960, 540, GL_LINEAR);
    glEnable(GL_SCISSOR_TEST);
    return hud->preview_tex;
}

static const char *card_tag(const FunWorldMeta *m) {
    if (m->agent_count || m->init_compute[0]) return "Compute";
    for (int p = 0; p < m->pass_count; p++)
        if (m->passes[p].kind != FUN_PASS_FRAG_PINGPONG) return "Compute";
    if (m->solar_reactive) return "Solar";
    if (m->audio_reactive) return "Audio";
    return NULL;
}

/* Clean, understated dark-slate architectural loading tile while thumbnail generates. */
static void placeholder(cairo_t *cr, const FunUITheme *t, const char *category,
                        float x, float y, float w, float h, float s, float a) {
    cairo_pattern_t *p = cairo_pattern_create_linear(x, y, x, y + h);
    cairo_pattern_add_color_stop_rgba(p, 0.0, 0.082, 0.094, 0.122, a);
    cairo_pattern_add_color_stop_rgba(p, 0.55, 0.056, 0.064, 0.086, a);
    cairo_pattern_add_color_stop_rgba(p, 1.0, 0.038, 0.042, 0.058, a);
    cairo_set_source(cr, p);
    cairo_paint(cr);
    cairo_pattern_destroy(p);

    /* Subtle hairline architectural inner frame */
    float inset = fmaxf(8.0f, 12.0f * s);
    hud_rounded_rect_path(cr, x + inset, y + inset, w - 2.0f * inset, h - 2.0f * inset, fmaxf(6.0f, 10.0f * s));
    cairo_set_source_rgba(cr, 1.0, 0.98, 0.94, 0.045 * a);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    /* Quiet centered loading indicator + subtle category pill */
    float cy = y + h * 0.42f;
    char font[96];
    if (category && category[0]) {
        float pw = fminf(w - 40.0f * s, 128.0f * s), ph = 22.0f * s;
        hud_rounded_rect_path(cr, x + (w - pw) * 0.5f, cy - 20.0f * s, pw, ph, ph * 0.5f);
        cairo_set_source_rgba(cr, 1.0, 0.98, 0.94, 0.06 * a);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 1.0, 0.98, 0.94, 0.12 * a);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_display, fmaxf(10.5f, 11.0f * s));
        hud_draw_pango_text(cr, font, category, x + (w - pw) * 0.5f, cy - 16.5f * s, pw, PANGO_ALIGN_CENTER,
                            t->text_secondary, 0.72f * a, false);
    }
    snprintf(font, sizeof font, "%s Regular %.1fpx", t->font_display, fmaxf(11.0f, 12.0f * s));
    hud_draw_pango_text(cr, font, "Preparing preview…", x + 16.0f * s, cy + 10.0f * s, w - 32.0f * s,
                        PANGO_ALIGN_CENTER, t->text_secondary, 0.78f * a, false);
}

static void card(FunHUD *hud, FunPipeline *pipe, FunWorldMeta *m, int world_idx, float x, float y, float w, float h,
                 bool active, bool hot, bool focused, bool allow_thumb_retry, bool *any_missing_thumb) {
    cairo_t *cr = hud->cr;
    const FunUITheme *t = &hud->theme;
    float a = hud->gallery_anim, s = hud->scale, r = t->card_radius * s;
    if (!active && !m->thumb_tex) {
        if (allow_thumb_retry) {
            if (ensure_thumb_loaded(m)) hud->dirty = true;
        }
        if (!m->thumb_tex && any_missing_thumb) *any_missing_thumb = true;
    }
    GLuint tex = active ? hud_live_preview(hud, pipe) : m->thumb_tex;
    if (tex && hud->card_quad_count < FUN_MAX_WORLDS) {
        hud->card_quads[hud->card_quad_count++] = (CardQuad){x, y, w, h, r, world_idx, active, tex};
    }
    cairo_save(cr);
    hud_rounded_rect_path(cr, x, y, w, h, r);
    cairo_clip(cr);
    if (!tex) {
        placeholder(cr, t, m->category, x, y, w, h, s, a);
    }
    // Rich multi-stop obsidian bottom scrim ensures razor-sharp legibility even over bright gold/white art.
    cairo_pattern_t *scrim = cairo_pattern_create_linear(x, y + 0.30 * h, x, y + h);
    cairo_pattern_add_color_stop_rgba(scrim, 0.00, 0.025, 0.028, 0.042, 0.0);
    cairo_pattern_add_color_stop_rgba(scrim, 0.42, 0.025, 0.028, 0.042, 0.28 * a);
    cairo_pattern_add_color_stop_rgba(scrim, 0.74, 0.020, 0.022, 0.036, 0.78 * a);
    cairo_pattern_add_color_stop_rgba(scrim, 1.00, 0.016, 0.018, 0.030, 0.92 * a);
    cairo_set_source(cr, scrim);
    cairo_paint(cr);
    cairo_pattern_destroy(scrim);
    if (hot) {
        hud_ink(cr, t->text_primary, 0.055 * a);
        cairo_paint(cr);
    }
    float pad = 20 * s;
    char font[96];
    snprintf(font, sizeof font, "%s SemiBold %.1fpx", t->font_display, 21 * s);
    hud_draw_pango_text(cr, font, m->name, x + pad, y + h - 68 * s, w - 2 * pad, PANGO_ALIGN_LEFT, t->text_primary, a,
                    true);
    snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_display, 14 * s);
    hud_draw_pango_text(cr, font, m->category, x + pad, y + h - 39 * s, w - 2 * pad, PANGO_ALIGN_LEFT, t->text_secondary,
                    a, true);
    const char *tag = active ? "ACTIVE" : card_tag(m);
    if (tag) {
        float bx = x + 16 * s, by = y + 16 * s, bw = (active ? 87 : strlen(tag) > 5 ? 80 : 60) * s;
        hud_rounded_rect_path(cr, bx, by, bw, 27 * s, t->pill_radius * s);
        hud_ink(cr, t->glass_tint, 1.06 * a);
        cairo_fill_preserve(cr);
        hud_ink(cr, active ? t->accent : t->text_primary, 0.26 * a);
        cairo_set_line_width(cr, 1);
        cairo_stroke(cr);
        if (active) {
            hud_halo(cr, bx + 15 * s, by + 13.5 * s, 11 * s, t->accent, 0.53f * a);
            cairo_arc(cr, bx + 15 * s, by + 13.5 * s, 3.5 * s, 0, 2 * M_PI);
            hud_ink(cr, t->accent, a);
            cairo_fill(cr);
        }
        snprintf(font, sizeof font, "%s SemiBold %.1fpx", t->font_display, (active ? 11.5 : 13) * s);
        float inset = active ? 16 * s : 0;
        hud_draw_pango_text(cr, font, tag, bx + inset, by + 6 * s, bw - inset, PANGO_ALIGN_CENTER,
                        active ? t->accent : t->text_primary, a, false);
    }

    /* Top-right Favorite Star Pill (always visible when favorited; reveals smoothly on hover) */
    float fsz = 30 * s;
    float fx = x + w - fsz - 14 * s, fy = y + 14 * s;
    bool hot_fav = hud_hovered(hud, fx, fy, fsz, fsz);
    if (m->favorite || hot || hot_fav) {
        float fa = a * (m->favorite ? 0.98f : hot_fav ? 0.92f : 0.65f);
        hud_rounded_rect_path(cr, fx, fy, fsz, fsz, fsz * 0.5f);
        hud_ink(cr, t->glass_tint, (m->favorite ? 1.08 : 0.90) * fa);
        cairo_fill_preserve(cr);
        hud_ink(cr, m->favorite ? t->accent : t->text_primary, (m->favorite ? 0.45 : 0.22) * fa);
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);
        snprintf(font, sizeof font, "%s SemiBold %.1fpx", t->font_display, 15.0 * s);
        hud_draw_pango_text(cr, font, m->favorite ? "★" : "☆", fx, fy + 5.5f * s, fsz, PANGO_ALIGN_CENTER,
                        m->favorite ? t->accent : t->text_primary, fa, false);
    }

    cairo_restore(cr);
    float stroke = active ? 1.6f * s : fmaxf(1, s);
    hud_rounded_rect_path(cr, x + stroke / 2, y + stroke / 2, w - stroke, h - stroke, r - stroke / 2);
    hud_ink(cr, active ? t->accent : t->glass_border, (active ? 0.91 : hot ? 1.9 : 0.64) * a);
    cairo_set_line_width(cr, stroke);
    cairo_stroke(cr);
    if (focused) {
        hud_focus_ring(cr, x, y, w, h, r, s, t->accent, a);
    }
}

static void scroll_focused_card_into_view(FunHUD *hud) {
    if (hud->last_grid_cols <= 0 || hud->last_grid_count <= 0) return;
    int row = hud->focused_grid_pos / hud->last_grid_cols;
    float card_y0 = row * (hud->last_grid_ch + hud->last_grid_gap);
    float card_y1 = card_y0 + hud->last_grid_ch;
    float view_h = fmaxf(1.0f, hud->last_grid_bottom - hud->last_grid_top);
    if (card_y0 < hud->scroll_target) {
        hud->scroll_target = fmaxf(0.0f, card_y0 - 8.0f * hud->scale);
    } else if (card_y1 > hud->scroll_target + view_h) {
        hud->scroll_target = fmaxf(0.0f, card_y1 - view_h + 8.0f * hud->scale);
    }
}

int hud_gallery_key(FunHUD *hud, SDL_Keycode key, FunWorldCatalog *cat, bool *out_controls_changed) {
    if (out_controls_changed) *out_controls_changed = false;
    if (!hud || !cat) return -1;

    if (hud->focus_zone == ZONE_CHIPS) {
        if (key == SDLK_LEFT) {
            hud->focused_chip = (hud->focused_chip - 1 + MAX_CATEGORIES) % MAX_CATEGORIES;
            hud->active_category = hud->focused_chip;
            hud->focused_grid_pos = 0;
            hud->scroll_y = hud->scroll_target = 0.0f;
            hud->dirty = true;
        } else if (key == SDLK_RIGHT) {
            hud->focused_chip = (hud->focused_chip + 1) % MAX_CATEGORIES;
            hud->active_category = hud->focused_chip;
            hud->focused_grid_pos = 0;
            hud->scroll_y = hud->scroll_target = 0.0f;
            hud->dirty = true;
        } else if (key == SDLK_DOWN || key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {
            hud->focus_zone = ZONE_GRID;
            hud->focused_grid_pos = 0;
            hud->dirty = true;
        }
        return -1;
    }

    /* ZONE_GRID */
    int n = hud->last_grid_count;
    int cols = hud->last_grid_cols > 0 ? hud->last_grid_cols : 2;
    if (key == SDLK_UP && hud->focused_grid_pos < cols) {
        if (hud->width >= 1020) {
            hud->focus_zone = ZONE_CHIPS;
            hud->focused_chip = hud->active_category;
            hud->dirty = true;
        }
        return -1;
    }
    if (n <= 0) return -1;
    if (hud->focused_grid_pos >= n) hud->focused_grid_pos = n - 1;
    if (hud->focused_grid_pos < 0) hud->focused_grid_pos = 0;

    if (key == SDLK_LEFT) {
        if (hud->focused_grid_pos > 0) hud->focused_grid_pos--;
        scroll_focused_card_into_view(hud);
        hud->dirty = true;
    } else if (key == SDLK_RIGHT) {
        if (hud->focused_grid_pos + 1 < n) hud->focused_grid_pos++;
        scroll_focused_card_into_view(hud);
        hud->dirty = true;
    } else if (key == SDLK_UP) {
        if (hud->focused_grid_pos - cols >= 0) hud->focused_grid_pos -= cols;
        scroll_focused_card_into_view(hud);
        hud->dirty = true;
    } else if (key == SDLK_DOWN) {
        if (hud->focused_grid_pos + cols < n) hud->focused_grid_pos += cols;
        else hud->focused_grid_pos = n - 1;
        scroll_focused_card_into_view(hud);
        hud->dirty = true;
    } else if (key == SDLK_HOME) {
        hud->focused_grid_pos = 0;
        scroll_focused_card_into_view(hud);
        hud->dirty = true;
    } else if (key == SDLK_END) {
        hud->focused_grid_pos = n - 1;
        scroll_focused_card_into_view(hud);
        hud->dirty = true;
    } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {
        return hud->last_grid_visible[hud->focused_grid_pos];
    } else if (key == SDLK_s) {
        int wi = hud->last_grid_visible[hud->focused_grid_pos];
        if (wi >= 0 && wi < cat->count) {
            cat->items[wi].favorite = !cat->items[wi].favorite;
            if (out_controls_changed) *out_controls_changed = true;
            hud->dirty = true;
        }
    }
    return -1;
}

void hud_gallery(FunHUD *hud, FunPipeline *pipe, FunWorldCatalog *cat, int current, float x, float y, float w,
                    float h) {
    /* CRITICAL: Clear card quads BEFORE any early returns so empty Favorites never leaves a stale cutout! */
    hud->card_quad_count = 0;
    cairo_t *cr = hud->cr;
    const FunUITheme *t = &hud->theme;
    float s = hud->scale, a = hud->gallery_anim;
    bool compact = (hud->width < 1020);
    char font[96];

    float header_y = y;
    float py;
    if (!compact) {
        /* Iconic Lull crescent & horizon emblem */
        hud_draw_lull_emblem(cr, x + 22 * s, header_y + 52 * s, 21 * s, t, a);
        snprintf(font, sizeof font, "%s SemiBold %.1fpx", t->font_display, 30 * s);
        hud_draw_pango_text(cr, font, "Lull — Living Canvas", x + 52 * s, header_y + 32 * s, w - 260 * s,
                            PANGO_ALIGN_LEFT, t->text_primary, a, false);
        /* Raycast-style Search Command Palette trigger pill */
        float spw = fminf(196 * s, w * 0.34f), sph = 32 * s, spx = x + w - spw, spy = header_y + 36 * s;
        bool hot_sp = hud_hovered(hud, spx, spy, spw, sph);
        hud_rounded_rect_path(cr, spx + 0.5f, spy + 0.5f, spw - 1.0f, sph - 1.0f, 10 * s);
        hud_ink(cr, t->text_primary, a * (hot_sp ? 0.13 : 0.065));
        cairo_fill_preserve(cr);
        hud_ink(cr, hot_sp ? t->accent : t->text_primary, a * (hot_sp ? 0.45 : 0.18));
        cairo_set_line_width(cr, 1.0);
        cairo_stroke(cr);
        snprintf(font, sizeof font, "%s Regular %.1fpx", t->font_display, 13.0 * s);
        hud_draw_pango_text(cr, font, spw < 130 * s ? "Search" : "Search worlds…", spx + 12 * s, spy + 7 * s,
                            spw - 42 * s, PANGO_ALIGN_LEFT, hot_sp ? t->text_primary : t->text_secondary, a, false);
        hud_rounded_rect_path(cr, spx + spw - 28 * s, spy + 6 * s, 20 * s, 20 * s, 5 * s);
        hud_ink(cr, t->text_primary, 0.10 * a);
        cairo_fill(cr);
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_mono, 12.0 * s);
        hud_draw_pango_text(cr, font, "/", spx + spw - 28 * s, spy + 8 * s, 20 * s, PANGO_ALIGN_CENTER, t->accent, a,
                            false);
        hud_add_hit(hud, spx, spy, spw, sph, 29, 0);
        py = header_y + 88 * s;
    } else {
        /* In compact mode the top segmented mode bar already holds Browse / Settings / Search / Close */
        py = header_y + 10 * s;
    }

    const float widths[] = {48, 76, 68, 78, 92, 104, 82, 82, 62};
    float chip_h = fmaxf(28.0f, 32.0f * s);
    float chip_gap = fmaxf(6.0f, 7.0f * s);
    float px = x;
    float count_reserve = compact ? 0.0f : 86.0f * s;
    snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_display, fmaxf(12.0f, 13.0f * s));
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        bool on = (hud->active_category == i);
        float pw = widths[i] * s;
        if (pw < 42.0f) pw = 42.0f;
        /* Wrap chips gracefully onto a second row instead of clipping awkwardly */
        if (px > x && px + pw > x + w - count_reserve) {
            px = x;
            py += chip_h + chip_gap;
        }
        bool hot = hud_hovered(hud, px, py, pw, chip_h);
        bool chip_focused = hud->keyboard_active && hud->focus_zone == ZONE_CHIPS && hud->focused_chip == i;
        hud_rounded_rect_path(cr, px, py, pw, chip_h, t->pill_radius * s);
        hud_ink(cr, on ? t->accent : t->text_primary, a * (on ? 1 : hot ? 0.13 : 0.055));
        cairo_fill_preserve(cr);
        hud_ink(cr, t->text_primary, 0.12 * a);
        cairo_set_line_width(cr, 1);
        cairo_stroke(cr);
        if (chip_focused) {
            hud_focus_ring(cr, px, py, pw, chip_h, t->pill_radius * s, s, t->accent, a);
        }
        const float dark[] = {0.08, 0.07, 0.055, 1};
        hud_draw_pango_text(cr, font, kCategories[i], px, py + (chip_h - 15.0f * s) * 0.5f, pw, PANGO_ALIGN_CENTER,
                            on ? dark : t->text_primary, a, false);
        hud_add_hit(hud, px, py, pw, chip_h, 0, i);
        px += pw + chip_gap;
    }

    int visible[FUN_MAX_WORLDS], n = 0;
    if (hud->active_category == 0) {
        /* Lead "All" with the 6 Signature worlds first, preserving all 24 worlds */
        for (int sidx = 0; sidx < SIGNATURE_WORLD_COUNT; ++sidx) {
            for (int i = 0; i < cat->count; ++i) {
                if (strcmp(cat->items[i].id, kSignatureWorlds[sidx]) == 0) {
                    visible[n++] = i;
                    break;
                }
            }
        }
        for (int i = 0; i < cat->count; ++i) {
            if (!is_signature_world(cat->items[i].id)) visible[n++] = i;
        }
    } else if (hud->active_category == 1) {
        /* "Curated": the 6 Signature worlds in editorial order */
        for (int sidx = 0; sidx < SIGNATURE_WORLD_COUNT; ++sidx) {
            for (int i = 0; i < cat->count; ++i) {
                if (strcmp(cat->items[i].id, kSignatureWorlds[sidx]) == 0) {
                    visible[n++] = i;
                    break;
                }
            }
        }
    } else {
        for (int i = 0; i < cat->count; i++)
            if (world_matches_category(&cat->items[i], hud->active_category)) visible[n++] = i;
    }

    if (!compact) {
        char count[32];
        snprintf(count, sizeof count, "%d world%s", n, n == 1 ? "" : "s");
        hud_draw_pango_text(cr, font, count, x + w - 90 * s, py + 7 * s, 90 * s, PANGO_ALIGN_RIGHT, t->text_secondary, a,
                            false);
    }

    float top = py + chip_h + 18 * s;
    float bottom = y + h - (compact ? 14 : 28) * s;
    float gap = (compact ? 12 : (hud->width < 1600 ? 16 : 20)) * s;
    /* Responsive columns: 3 when gallery inner width >= 880, else 2 (1 if compact inner width < 440) */
    const int cols = compact ? (w < 440.0f ? 1 : 2) : (w >= 880.0f ? 3 : 2);
    float cw = (w - (cols - 1) * gap) / cols, ch = cw * 9.0f / 16.0f;
    int rows = (n + cols - 1) / cols;
    float extent = fmaxf(0, rows * (ch + gap) - gap - (bottom - top));
    hud->scroll_target = fminf(extent, hud->scroll_target);
    hud->scroll_y = fminf(extent, hud->scroll_y);

    /* Save grid metrics for keyboard navigation */
    hud->last_grid_count = n;
    hud->last_grid_cols = cols;
    hud->last_grid_top = top;
    hud->last_grid_bottom = bottom;
    hud->last_grid_ch = ch;
    hud->last_grid_gap = gap;
    for (int i = 0; i < n && i < FUN_MAX_WORLDS; ++i) hud->last_grid_visible[i] = visible[i];
    if (hud->focused_grid_pos >= n) hud->focused_grid_pos = n > 0 ? n - 1 : 0;

    if (!n) {
        float mid_y = (top + bottom) * 0.5f;
        float btn_h = fmaxf(34.0f, 38.0f * s);
        if (hud->active_category == 2) {
            /* Subtle star emblem medallion */
            float er = 26.0f * s;
            float ecx = x + w * 0.5f, ecy = mid_y - 68.0f * s;
            hud_halo(cr, ecx, ecy, er * 1.9f, t->accent, 0.16f * a);
            cairo_arc(cr, ecx, ecy, er, 0.0, 2.0 * M_PI);
            hud_ink(cr, t->accent, 0.10f * a);
            cairo_fill_preserve(cr);
            hud_ink(cr, t->accent, 0.34f * a);
            cairo_set_line_width(cr, 1.2 * s);
            cairo_stroke(cr);
            snprintf(font, sizeof font, "%s SemiBold %.1fpx", t->font_display, 24.0f * s);
            hud_draw_pango_text(cr, font, "★", ecx - er, ecy - 14.0f * s, er * 2.0f, PANGO_ALIGN_CENTER,
                                t->accent, 0.92f * a, false);

            snprintf(font, sizeof font, "%s SemiBold %.1fpx", t->font_display, fmaxf(16.0f, 21.0f * s));
            hud_draw_pango_text(cr, font, "No favorite worlds yet", x, mid_y - 26.0f * s, w, PANGO_ALIGN_CENTER,
                                t->text_primary, a, false);
            snprintf(font, sizeof font, "%s Regular %.1fpx", t->font_display, fmaxf(12.5f, 14.5f * s));
            hud_draw_pango_text(cr, font, "Star any world to build your personal rotation.", x, mid_y + 4.0f * s, w,
                                PANGO_ALIGN_CENTER, t->text_secondary, 0.88f * a, false);

            float b1w = fminf(164.0f * s, (w - 24.0f * s) * 0.45f);
            float b2w = fminf(216.0f * s, (w - 24.0f * s) * 0.55f);
            float bgap = 12.0f * s;
            float by = mid_y + 38.0f * s;
            bool stack = (b1w + b2w + bgap > w - 16.0f * s);
            float b1x = stack ? (x + (w - b1w) * 0.5f) : (x + (w - (b1w + b2w + bgap)) * 0.5f);
            float b2x = stack ? (x + (w - b2w) * 0.5f) : (b1x + b1w + bgap);
            float b2y = stack ? (by + btn_h + 10.0f * s) : by;

            bool hot1 = hud_hovered(hud, b1x, by, b1w, btn_h);
            hud_rounded_rect_path(cr, b1x, by, b1w, btn_h, btn_h * 0.5f);
            hud_ink(cr, t->text_primary, (hot1 ? 0.16f : 0.08f) * a);
            cairo_fill_preserve(cr);
            hud_ink(cr, hot1 ? t->accent : t->text_primary, (hot1 ? 0.48f : 0.20f) * a);
            cairo_set_line_width(cr, 1.0);
            cairo_stroke(cr);
            snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_display, fmaxf(12.5f, 13.5f * s));
            hud_draw_pango_text(cr, font, "Browse Curated", b1x, by + (btn_h - 16.0f * s) * 0.5f, b1w,
                                PANGO_ALIGN_CENTER, hot1 ? t->accent : t->text_primary, a, false);
            hud_add_hit(hud, b1x, by, b1w, btn_h, HIT_EMPTY_CURATED, 0);

            bool hot2 = hud_hovered(hud, b2x, b2y, b2w, btn_h);
            hud_rounded_rect_path(cr, b2x, b2y, b2w, btn_h, btn_h * 0.5f);
            hud_ink(cr, t->accent, (hot2 ? 0.28f : 0.16f) * a);
            cairo_fill_preserve(cr);
            hud_ink(cr, t->accent, (hot2 ? 0.80f : 0.48f) * a);
            cairo_set_line_width(cr, 1.1);
            cairo_stroke(cr);
            snprintf(font, sizeof font, "%s SemiBold %.1fpx", t->font_display, fmaxf(12.5f, 13.5f * s));
            hud_draw_pango_text(cr, font, "★ Favorite Current World", b2x, b2y + (btn_h - 16.0f * s) * 0.5f, b2w,
                                PANGO_ALIGN_CENTER, t->accent, a, false);
            hud_add_hit(hud, b2x, b2y, b2w, btn_h, HIT_EMPTY_FAV_CURRENT, current);
        } else {
            snprintf(font, sizeof font, "%s SemiBold %.1fpx", t->font_display, fmaxf(15.0f, 19.0f * s));
            hud_draw_pango_text(cr, font, "No worlds in this collection", x, mid_y - 26.0f * s, w, PANGO_ALIGN_CENTER,
                                t->text_primary, 0.92f * a, false);
            float bw = fminf(178.0f * s, w - 32.0f * s);
            float bx = x + (w - bw) * 0.5f, by = mid_y + 12.0f * s;
            bool hot = hud_hovered(hud, bx, by, bw, btn_h);
            hud_rounded_rect_path(cr, bx, by, bw, btn_h, btn_h * 0.5f);
            hud_ink(cr, t->accent, (hot ? 0.26f : 0.14f) * a);
            cairo_fill_preserve(cr);
            hud_ink(cr, t->accent, (hot ? 0.78f : 0.42f) * a);
            cairo_set_line_width(cr, 1.0);
            cairo_stroke(cr);
            snprintf(font, sizeof font, "%s SemiBold %.1fpx", t->font_display, fmaxf(12.5f, 13.5f * s));
            hud_draw_pango_text(cr, font, "Show All Worlds", bx, by + (btn_h - 16.0f * s) * 0.5f, bw,
                                PANGO_ALIGN_CENTER, t->accent, a, false);
            hud_add_hit(hud, bx, by, bw, btn_h, HIT_EMPTY_SHOW_ALL, 0);
        }
        return;
    }
    if (extent > 1) {
        float track = bottom - top, thumb = fmaxf(24.0f * s, track * track / (track + extent));
        hud_rounded_rect_path(cr, x + w + (compact ? 6 : 14) * s, top + (track - thumb) * hud->scroll_y / extent,
                              3 * s, thumb, 1.5 * s);
        hud_ink(cr, t->text_primary, 0.28 * a);
        cairo_fill(cr);
    }
    cairo_save(cr);
    float clip_top = roundf(top - 5 * s), clip_bottom = roundf(bottom);
    hud->card_clip_top = clip_top;
    hud->card_clip_bottom = clip_bottom;
    cairo_rectangle(cr, x - 4, clip_top, w + 8, clip_bottom - clip_top);
    cairo_clip(cr);
    bool allow_retry = (hud->thumb_retry_timer <= 0.0f);
    bool any_missing = false;
    for (int j = 0; j < n; j++) {
        float cx = x + (j % cols) * (cw + gap);
        float cy = top + (j / cols) * (ch + gap) - hud->scroll_y;
        if (cy + ch < clip_top || cy > clip_bottom) continue;
        int i = visible[j];
        bool hot = hud_hovered(hud, cx, cy, cw, ch) && hud->mouse_y >= clip_top && hud->mouse_y < clip_bottom;
        bool focused = hud->keyboard_active && hud->focus_zone == ZONE_GRID && hud->focused_grid_pos == j;
        float start = fmaxf(cy, clip_top), end = fminf(cy + ch, clip_bottom);
        /* Register Favorite Star hitbox BEFORE card hitbox so clicking ★ never switches world */
        float fsz = 30 * s;
        float fx = cx + cw - fsz - 14 * s, fy = cy + 14 * s - (hot ? 4 * s : 0);
        if (fy + fsz > clip_top && fy < clip_bottom) {
            hud_add_hit(hud, fx - 4 * s, fy - 4 * s, fsz + 8 * s, fsz + 8 * s, 17, i);
        }
        hud_add_hit(hud, cx, start, cw, end - start, 1, i);
        card(hud, pipe, &cat->items[i], i, cx, cy - (hot ? 4 * s : 0), cw, ch, i == current, hot, focused,
             allow_retry, &any_missing);
    }
    if (allow_retry && any_missing) hud->thumb_retry_timer = 0.75f;
    cairo_restore(cr);
}

void hud_draw_command_palette(FunHUD *hud, const FunWorldCatalog *cat, int current_world,
                                 float px, float py, float pw, float ph) {
    cairo_t *cr = hud->cr;
    const FunUITheme *t = &hud->theme;
    float s = hud->scale, a = hud->palette_anim;
    char font[96];

    hud_build_palette_matches(hud, cat);

    /* Top search input bar */
    float in_x = px + 20 * s, in_y = py + 18 * s, in_w = pw - 40 * s, in_h = 42 * s;
    hud_rounded_rect_path(cr, in_x + 0.5f, in_y + 0.5f, in_w - 1.0f, in_h - 1.0f, 12 * s);
    hud_ink(cr, t->text_primary, 0.07 * a);
    cairo_fill_preserve(cr);
    hud_ink(cr, t->accent, 0.42 * a);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_display, 16.0 * s);
    if (hud->palette_query[0]) {
        char qbuf[80];
        snprintf(qbuf, sizeof qbuf, "%s|", hud->palette_query);
        hud_draw_pango_text(cr, font, qbuf, in_x + 14 * s, in_y + 10 * s, in_w - 72 * s, PANGO_ALIGN_LEFT,
                        t->text_primary, a, false);
    } else {
        hud_draw_pango_text(cr, font, "Jump to any world or command…", in_x + 14 * s, in_y + 10 * s, in_w - 72 * s,
                        PANGO_ALIGN_LEFT, t->text_secondary, a * 0.72f, false);
    }
    snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_mono, 11.5 * s);
    hud_draw_pango_text(cr, font, "ESC", in_x + in_w - 46 * s, in_y + 13 * s, 36 * s, PANGO_ALIGN_RIGHT,
                    t->text_secondary, a * 0.75f, false);

    float ry = in_y + in_h + 12 * s;
    float row_h = 36 * s;
    int max_rows = (int)floorf((ph - (ry - py) - 18 * s) / row_h);
    if (max_rows > hud->palette_match_count) max_rows = hud->palette_match_count;
    if (max_rows == 0) {
        char msg[112];
        if (hud->palette_query[0]) snprintf(msg, sizeof msg, "No matches for \"%s\"", hud->palette_query);
        else snprintf(msg, sizeof msg, "No matching worlds or commands");
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_display, 14.5 * s);
        hud_draw_pango_text(cr, font, msg, in_x, ry + 26 * s, in_w, PANGO_ALIGN_CENTER,
                            t->text_secondary, a * 0.88f, false);
        if (hud->palette_query[0]) {
            float cw = 128.0f * s, ch = 32.0f * s;
            float cx = in_x + (in_w - cw) * 0.5f, cy = ry + 60.0f * s;
            bool hot_c = hud_hovered(hud, cx, cy, cw, ch);
            hud_rounded_rect_path(cr, cx, cy, cw, ch, ch * 0.5f);
            hud_ink(cr, t->accent, (hot_c ? 0.25f : 0.13f) * a);
            cairo_fill_preserve(cr);
            hud_ink(cr, t->accent, (hot_c ? 0.72f : 0.42f) * a);
            cairo_set_line_width(cr, 1.0);
            cairo_stroke(cr);
            snprintf(font, sizeof font, "%s SemiBold %.1fpx", t->font_display, 12.5 * s);
            hud_draw_pango_text(cr, font, "Clear search", cx, cy + (ch - 14.5f * s) * 0.5f, cw,
                                PANGO_ALIGN_CENTER, t->accent, a, false);
            hud_add_hit(hud, cx, cy, cw, ch, HIT_PALETTE_CLEAR, 0);
        }
        return;
    }

    for (int i = 0; i < max_rows; ++i) {
        float y0 = ry + i * row_h;
        bool sel = (i == hud->palette_sel);
        bool hot = hud_hovered(hud, in_x, y0, in_w, row_h - 3 * s);
        if (sel || hot) {
            hud_rounded_rect_path(cr, in_x, y0, in_w, row_h - 3 * s, 10 * s);
            hud_ink(cr, sel ? t->accent : t->text_primary, a * (sel ? 0.20 : 0.08));
            cairo_fill_preserve(cr);
            if (sel) {
                hud_ink(cr, t->accent, 0.50 * a);
                cairo_set_line_width(cr, 1.0);
                cairo_stroke(cr);
            } else {
                cairo_new_path(cr);
            }
        }
        int mk = hud->palette_match_kind[i];
        int ma = hud->palette_match_arg[i];
        const char *title = "", *tag = "";
        bool is_cur = false;
        if (mk == 0 && cat && ma >= 0 && ma < cat->count) {
            title = cat->items[ma].name;
            tag = cat->items[ma].category;
            is_cur = (ma == current_world);
        } else if (mk == 1) {
            for (int k = 0; k < PALETTE_ACTION_COUNT; ++k) {
                if (kPaletteActions[k].action_id == ma) {
                    title = kPaletteActions[k].label;
                    tag = "Action";
                    break;
                }
            }
        }
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_display, 14.0 * s);
        hud_draw_pango_text(cr, font, title, in_x + 14 * s, y0 + 7 * s, in_w - 150 * s, PANGO_ALIGN_LEFT,
                        sel ? t->accent : t->text_primary, a, false);
        snprintf(font, sizeof font, "%s Regular %.1fpx", t->font_mono, 11.5 * s);
        hud_draw_pango_text(cr, font, is_cur ? "ACTIVE" : tag, in_x + in_w - 140 * s, y0 + 9 * s, 126 * s,
                        PANGO_ALIGN_RIGHT, is_cur ? t->accent : t->text_secondary, a * 0.85f, false);
        hud_add_hit(hud, in_x, y0, in_w, row_h - 3 * s, 30, i);
    }
}

