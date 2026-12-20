#include "hud_internal.h"

static const char *const playlists[] = {
    "all", "favorites", "day_arc", "deep_work", "late_night", "calm_focus"
};
static const char *const moods[] = {
    "All worlds", "Favorites", "Day Arc", "Deep Work", "Late Night", "Calm Focus"
};
static const char *const positions[] = {
    "Auto", "Top left", "Center", "Top right", "Bottom left"
};
static const FunSoundPreset layer2_presets[] = {
    FUN_SOUND_NONE,
    FUN_SOUND_RAIN_WINDOW,
    FUN_SOUND_HEARTH_ALCOVE,
    FUN_SOUND_SNOW_TEMPLE,
    FUN_SOUND_ORCHARD_DUSK,
    FUN_SOUND_DEEP_SWELL,
    FUN_SOUND_STRATOS_AIR,
    FUN_SOUND_COURTYARD,
    FUN_SOUND_VINYL_JAZZ
};

void hud_select_playlist(FunStudioControls *ctrl, int index) {
    snprintf(ctrl->playlist, sizeof ctrl->playlist, "%s", playlists[index]);
    ctrl->day_arc = !strcmp(ctrl->playlist, "day_arc");
}

void hud_apply_slider(int id, float t, FunStudioControls *ctrl, FunWorldMeta *wm) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    if (id >= 100 && id < 100 + FUN_MAX_PARAMS) {
        int pi = id - 100;
        if (wm && pi < wm->param_count) {
            wm->params[pi].value = wm->params[pi].min_val + t * (wm->params[pi].max_val - wm->params[pi].min_val);
        }
        return;
    }
    switch (id) {
        case 0:
            ctrl->speed = 0.2f + t * 1.8f;
            break;
        case 1:
            ctrl->bloom_mul = t * 2.0f;
            break;
        case 2:
            ctrl->audio_gain = t * 2.5f;
            break;
        case 3:
            ctrl->sun_override = true;
            ctrl->sun_override_val = -1.0f + t * 2.0f;
            break;
        case 4:
            ctrl->sound_volume = t;
            break;
        case SLIDER_PAIR_LUMA:
            ctrl->pair_luma_bal = 0.75f + t * 0.50f;
            break;
        case SLIDER_LAB_SPLIT:
            ctrl->lab_split_x = 0.10f + t * 0.80f;
            break;
        case SLIDER_LAYER2_VOL:
            ctrl->sound_layer2_volume = t;
            break;
        default:
            break;
    }
}

int hud_target_at(const FunHUD *hud) {
    const Navigation *n = &hud->nav;
    if (hud->mouse_y < n->top || hud->mouse_y >= n->bottom) return -1;
    for (int i = 0; i < n->count; ++i) {
        const Target *t = &n->items[i];
        float pad = t->action == TUNE ? 8 * hud->scale : 0;
        if (hud_hovered(hud, t->x - pad, t->y, t->w + 2*pad, t->h)) return i;
    }
    return -1;
}

void hud_leave_list(FunHUD *hud) {
    Navigation *n = &hud->nav;
    n->list = NO_LIST;
    n->opening_list = false;
    n->focus = n->parent_focus;
    hud->insp_scroll_y = hud->insp_scroll_target = n->parent_scroll;
    n->count = 0;
}

bool hud_activate(FunHUD *hud, Target t, FunStudioControls *c, FunWorldMeta *wm,
                     const FunWorldCatalog *cat) {
    int arg = t.arg;
    Navigation *n = &hud->nav;
    switch (t.action) {
        case OPEN_LIST:
            n->parent_scroll = hud->insp_scroll_y;
            n->parent_focus = n->focus;
            n->list = arg;
            n->opening_list = true;
            n->focus = -1;
            n->count = 0;
            hud->insp_scroll_y = hud->insp_scroll_target = 0;
            return false;
        case RESET:
            if (wm) for (int i = 0; i < wm->param_count; ++i)
                wm->params[i].value = wm->params[i].default_val;
            c->speed = c->bloom_mul = 1;
            c->sun_override = false;
            c->pending_reset_world_params = true;
            break;
        case SUN: c->sun_override = arg; break;
        case TOUCH: c->touch_canvas = !c->touch_canvas; break;
        case WEATHER: c->show_weather = c->weather_enabled = !c->weather_enabled; break;
        case SOUND:
            c->sound_enabled = !c->sound_enabled;
            if (c->sound_auto && wm) c->sound_preset = wm->sound_preset;
            break;
        case AUDIO_REACTIVE:
            c->audio_reactive = !c->audio_reactive;
            break;
        case PICK_SOUND:
            c->sound_auto = arg == 0;
            c->sound_preset = c->sound_auto && wm ? wm->sound_preset : (FunSoundPreset)arg;
            c->sound_enabled = true;
            break;
        case PICK_LAYER2:
            if (arg >= 0 && arg < (int)(sizeof layer2_presets / sizeof layer2_presets[0])) {
                c->sound_layer2 = layer2_presets[arg];
            }
            break;
        case CLOCK: c->clock_mode = (FunClockMode)arg; c->show_clock = arg != FUN_CLOCK_MODE_OFF; break;
        case PICK_FACE: c->clock_style = arg; c->show_clock = true; break;
        case PICK_POSITION: c->clock_pos = arg; break;
        case FORMAT: c->clock_24h = arg; break;
        case SUBTLE: c->clock_subtle = !c->clock_subtle; break;
        case VINYL: c->vinyl_mood = !c->vinyl_mood; break;
        case AMBER: c->amber_mode = arg; break;
        case MEDIA: c->media_mode = arg; c->show_media = arg != FUN_MEDIA_OFF; break;
        case FOCUS:
            c->focus_active = arg > 0;
            c->focus_remaining_sec = c->focus_total_sec = arg * 60.0;
            break;
        case ZEN:
            c->zen_mode = true;
            fun_hud_set_gallery_open(hud, false);
            break;
        case PICK_PLAYLIST: hud_select_playlist(c, arg); break;
        case ROTATE: c->rotate_minutes = arg; break;
        case ORDER: {
            static const char *const kOrders[] = {"random", "sequential", "day_arc"};
            if (arg >= 0 && arg < 3) {
                snprintf(c->order, sizeof c->order, "%s", kOrders[arg]);
            }
            break;
        }
        case ROTATE_NOW: c->pending_rotate_now = true; break;
        case START_SAVER: c->pending_start_saver = true; break;
        case PACING:
            c->pacing_mode = arg;
            c->ultra_fps = arg == FUN_PACING_ULTRA;
            break;
        case DISPLAYS: c->multi_mon_mode = arg; break;
        case PICK_COMPANION:
            if (!cat || arg > cat->count) return false;
            snprintf(c->pair_world, sizeof c->pair_world, "%s", arg ? cat->items[arg - 1].id : "");
            break;
        case TERRARIUM: c->terrarium_memory = !c->terrarium_memory; break;
        case FRESH_SEED: c->pending_fresh_seed = true; break;
        case ROOM_LIGHT: c->room_light_auto = !c->room_light_auto; break;
        case AMBILIGHT: c->ambilight_enabled = !c->ambilight_enabled; break;
        case QUIET_FANS: c->quiet_rpm_ceiling = arg; break;
        case BATTERY_ECO: c->battery_auto_eco = !c->battery_auto_eco; break;
        case UI_CLICKS: c->ui_clicks = !c->ui_clicks; break;
        case LAB_SPLIT: c->lab_split_ab = !c->lab_split_ab; break;
        case FORK_WORLD: c->pending_fork_world = true; break;
        case EXPORT_4K: c->pending_export_4k = true; break;
        case EXPORT_MP4: c->pending_export_mp4 = true; break;
        case WALLPAPER: c->pending_wallpaper_toggle = true; break;
        case CAFFEINE:
            fun_sys_idle_caffeine(arg);
            if (arg == 0) {
                fun_hud_show_notice(hud, "Auto-Idle Resumed", "Screensaver watcher is active again");
            } else if (arg < 0) {
                fun_hud_show_notice(hud, "Auto-Idle Snoozed", "Paused until resumed (settings kept)");
            } else {
                char sub[64];
                snprintf(sub, sizeof sub, "Paused for %d min (settings kept)", arg);
                fun_hud_show_notice(hud, "Auto-Idle Snoozed", sub);
            }
            return false;
        case AMBIENT_BG: c->pending_ambient_toggle = true; break;
        case OPEN_TOUR: c->pending_open_tour = true; break;
        case OPEN_HELP:
            fun_hud_set_help_open(hud, true);
            return false;
        case COPY_DIAGNOSTICS: c->pending_copy_diagnostics = true; break;
        case RESET_ALL_PREFS:
            if (hud->reset_confirm_timer > 0.0f) {
                hud->reset_confirm_timer = 0.0f;
                c->pending_reset_all_prefs = true;
                break;
            }
            hud->reset_confirm_timer = 5.0f;
            return false;
        case OPEN_LAB:
            c->lab_open = true;
            fun_hud_set_gallery_open(hud, false);
            break;
        case BROWSE_FAVS:
            hud->active_category = 0;
            hud->focused_chip = 0;
            hud->compact_pane = 0;
            hud->focus_zone = ZONE_GRID;
            hud->scroll_y = hud->scroll_target = 0.0f;
            return false;
        case IDLE_ENABLE:
            c->idle_enabled = !c->idle_enabled;
            c->pending_idle_save = true;
            break;
        case IDLE_DELAY:
            c->idle_minutes = (float)arg;
            c->idle_enabled = true;
            c->pending_idle_save = true;
            break;
        case ADV_TOGGLE:
            if (arg >= 0 && arg < 3) hud->adv_open[arg] = !hud->adv_open[arg];
            return false;
        default: return false;
    }
    if (n->list) hud_leave_list(hud);
    return true;
}

/* Tab and Escape belong to the Studio host; Inspector handles 1-3, arrows, Space, Enter, +/-. */
bool hud_inspector_key(FunHUD *hud, SDL_Keycode key, FunStudioControls *c,
                          FunWorldMeta *wm, const FunWorldCatalog *cat) {
    Navigation *n = &hud->nav;
    if (key >= SDLK_1 && key <= SDLK_3) {
        fun_hud_set_inspector_tab(hud, key - SDLK_1);
        return false;
    }
    if (key == SDLK_BACKSPACE && n->list) {
        hud_leave_list(hud);
        hud->dirty = true;
        return false;
    }
    if (!n->count) return false;
    int i = n->focus;
    if (i < 0) i = 0;
    if (key == SDLK_DOWN || key == SDLK_UP || key == SDLK_HOME || key == SDLK_END) {
        if (key == SDLK_HOME) i = 0;
        if (key == SDLK_END) i = n->count - 1;
        if (key == SDLK_DOWN) i = (n->focus < 0 ? 0 : (n->focus + 1) % n->count);
        if (key == SDLK_UP) i = (n->focus <= 0 ? n->count : n->focus) - 1;
        n->focus = i;
        Target t = n->items[i];
        float shift = fminf(0, t.y - n->top - 4) + fmaxf(0, t.y + t.h - n->bottom + 4);
        hud->insp_scroll_target = fminf(n->extent, fmaxf(0, hud->insp_scroll_y + shift));
        hud->dirty = true;
    } else if (n->focus >= 0 && n->focus < n->count) {
        Target *t = &n->items[n->focus];
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {
            hud->dirty = true;
            return hud_activate(hud, *t, c, wm, cat);
        }
        if (t->action == TUNE) {
            int dir = (key == SDLK_RIGHT || key == SDLK_PLUS || key == SDLK_EQUALS || key == SDLK_KP_PLUS) -
                      (key == SDLK_LEFT || key == SDLK_MINUS || key == SDLK_KP_MINUS);
            if (dir) {
                t->value = fminf(1, fmaxf(0, t->value + dir * 0.04f));
                hud_apply_slider(t->arg, t->value, c, wm);
                hud->dirty = true;
                return true;
            }
        }
    }
    return false;
}

bool hud_drag_lab_slider(FunHUD *hud, FunStudioControls *ctrl, float x) {
    for (int i = 0; i < hud->hit_count; ++i) {
        const RectHit *h = &hud->hits[i];
        if (h->kind == HIT_LAB_SLIDER) {
            hud_apply_slider(SLIDER_LAB_SPLIT, (x - h->x) / fmaxf(h->w, 1), ctrl, NULL);
            hud->dirty = true;
            return true;
        }
    }
    return false;
}

void hud_drag_bar(FunHUD *hud) {
    Navigation *n = &hud->nav;
    float pos = (hud->mouse_y - n->grab - n->top) / fmaxf(1, n->bottom - n->top - n->thumb_h);
    hud->insp_scroll_y = hud->insp_scroll_target = n->extent * fminf(1, fmaxf(0, pos));
    hud->dirty = true;
}

float hud_take(Inspector *p, float height) {
    float center = p->y + height * p->v / 2;
    p->y += height * p->v;
    return roundf(center);
}

void hud_caption(Inspector *p, const char *text, float x, float cy, float w, float size,
                    const char *weight, PangoAlignment align, const float *color) {
    char font[96];
    bool mono = !strcmp(weight, "Mono");
    float px = fmaxf(12, roundf(size * p->s));
    snprintf(font, sizeof font, "%s %s %.0fpx", mono ? p->theme->font_mono : p->theme->font_display,
             mono ? "Regular" : weight, px);
    hud_draw_pango_text(p->cr, font, text, x, cy - px * (mono ? 0.66f : 0.61f), w,
                    align, color, p->alpha, false);
}

void hud_label(Inspector *p, const char *text, float cy, float w) {
    hud_caption(p, text, p->x, cy, w, 16, "Medium", PANGO_ALIGN_LEFT, p->theme->text_primary);
}

void hud_note(Inspector *p, const char *text, float cy, float w) {
    hud_caption(p, text, p->x, cy, w, 14, "Regular", PANGO_ALIGN_LEFT, p->theme->text_secondary);
}

void hud_fill(Inspector *p, float x, float y, float w, float h, float r, const float *color, float opacity) {
    hud_rounded_rect_path(p->cr, roundf(x), roundf(y), roundf(w), roundf(h), r);
    hud_ink(p->cr, color, opacity * p->alpha);
    cairo_fill(p->cr);
}

void hud_rule(Inspector *p, float cy) {
    hud_ink(p->cr, p->theme->text_primary, 0.15 * p->alpha);
    hud_line(p->cr, p->x, floorf(cy) + 0.5, p->x + p->w, floorf(cy) + 0.5, 1);
}

static bool target(Inspector *p, float x, float cy, float w, float h, Control action, int arg, float value) {
    if (p->lab) {
        hud_add_hit(p->hud, x, cy - h/2, w, h, action == TUNE ? HIT_LAB_SLIDER : HIT_LAB_ACTION, action);
        return hud_hovered(p->hud, x, cy - h/2, w, h);
    }
    Navigation *n = &p->hud->nav;
    if (n->count >= (int)(sizeof n->items / sizeof *n->items)) return false;
    float y = cy - h / 2;
    bool focus = p->hud->keyboard_active && p->hud->focus_zone == ZONE_INSPECTOR && n->count == n->focus;
    n->items[n->count++] = (Target){x, y, w, h, action, arg, value};
    if (focus) {
        hud_focus_ring(p->cr, roundf(x) - 2.0f, roundf(y) - 1.5f, roundf(w) + 4.0f, roundf(h) + 3.0f,
                       9 * p->s, p->s, p->theme->accent, p->alpha);
    }
    return focus || (p->hud->mouse_y >= n->top && p->hud->mouse_y < n->bottom &&
                     hud_hovered(p->hud, x, y, w, h));
}

static void chevron(Inspector *p, float cx, float cy, int dir) {
    float d = dir * p->s;
    hud_ink(p->cr, p->theme->text_secondary, p->alpha);
    cairo_move_to(p->cr, cx - 2*d, cy - 5*d);
    cairo_line_to(p->cr, cx + 3*d, cy);
    cairo_line_to(p->cr, cx - 2*d, cy + 5*d);
    cairo_set_line_width(p->cr, 1.8 * p->s);
    cairo_stroke(p->cr);
}

void hud_section(Inspector *p, const char *name, bool first) {
    if (!first) hud_rule(p, hud_take(p, 32));
    float cy = hud_take(p, 42);
    hud_caption(p, name, p->x, cy, p->w, 20, "SemiBold", PANGO_ALIGN_LEFT, p->theme->text_primary);
}

void hud_button(Inspector *p, float cy, const char *text, Control action, int arg) {
    float s = p->s, w = (action == RESET ? 72 : action == FORK_WORLD ? 130 : 98) * s;
    float h = 32 * s;
    float x = p->x + p->w - w;
    bool hot = target(p, x, cy, w, h, action, arg, 0);
    hud_fill(p, x, cy - h/2, w, h, h/2, p->theme->accent, hot ? 0.21 : 0.10);
    hud_caption(p, text, x, cy, w, 14, "Medium", PANGO_ALIGN_CENTER, p->theme->accent);
}

void hud_toggle(Inspector *p, const char *name, const char *sub, Control action, bool on) {
    const FunUITheme *t = p->theme;
    float s = p->s, height = sub ? 60 : 46, cy = hud_take(p, height);
    bool hot = target(p, p->x, cy, p->w, (height - 4)*p->v, action, 0, 0);
    if (hot) hud_fill(p, p->x - 6*s, cy - (height/2 - 1)*p->v, p->w + 12*s, (height - 2)*p->v,
                  10*s, t->text_primary, 0.055);
    hud_label(p, name, cy - (sub ? 10*s : 0), p->w - 58*s);
    if (sub) hud_note(p, sub, cy + 10*s, p->w - 58*s);
    float x = p->x + p->w - 42*s;
    hud_fill(p, x, cy - 12*s, 42*s, 24*s, 12*s, on ? t->accent : t->text_primary, on ? 1 : 0.28);
    float d = (hot ? 20 : 18)*s;
    hud_fill(p, x + (on ? 30 : 12)*s - d/2, cy - d/2, d, d, d/2, on ? t->glass_tint : t->text_primary, on ? 1.4 : 1);
}

void hud_fader(Inspector *p, const char *name, const char *text, float amount, int id) {
    const FunUITheme *t = p->theme;
    float s = p->s, cy = hud_take(p, 64);
    float x = p->x + 7*s, w = p->w - 14*s, y = roundf(cy + 12*p->v);
    amount = fminf(1, fmaxf(0, amount));
    bool hot = target(p, x, y, w, 30*p->v, TUNE, id, amount) || p->hud->dragging_slider == id;
    hud_label(p, name, cy - 13*p->v, p->w - 84*s);
    hud_caption(p, text, p->x, cy - 13*p->v, p->w, 14, "Mono", PANGO_ALIGN_RIGHT, t->accent);
    float handle = roundf(x + w * amount);
    hud_fill(p, x, y - 2*s, w, 4*s, 2*s, t->text_primary, 0.24);
    if (handle > x) hud_fill(p, x, y - 2*s, handle - x, 4*s, 2*s, t->accent, 0.94);
    for (int i = 0; i <= 20; ++i) {
        float tick = floorf(x + i*w/20) + 0.5f;
        hud_ink(p->cr, t->text_secondary, (i % 5 ? 0.28 : 0.62)*p->alpha);
        hud_line(p->cr, tick, y + roundf(6*s), tick, y + roundf((i % 5 ? 8 : 11)*s), 1);
    }
    float d = (hot ? 20 : 16)*s;
    if (hot) hud_halo(p->cr, handle, y, 22*s, t->accent, 0.34*p->alpha);
    hud_fill(p, handle-d/2-2, y-d/2-2, d+4, d+4, d, t->glass_tint, 1.2);
    hud_fill(p, handle-d/2, y-d/2, d, d, d, t->text_primary, 1);
}

typedef struct { const char *name; int value; const char *detail; } Choice;

static void options(Inspector *p, const char *name, Control action, int value,
                    const Choice *choices, int count) {
    const FunUITheme *t = p->theme;
    float s = p->s, h = (choices[0].detail ? 61 : 38) * s;
    float cy = hud_take(p, choices[0].detail ? 78 : 52);
    float side = name ? (count == 2 ? 168 : action == QUIET_FANS ? 138 : 116)*s : 0;
    if (name) hud_label(p, name, cy, side - 6*s);
    float x = p->x + side, w = p->w - side, sw = (w - 4*s) / count;
    hud_fill(p, x, cy-h/2, w, h, 12*s, t->text_primary, 0.075);
    for (int i = 0; i < count; ++i) {
        float left = x + 2*s + sw*i;
        bool on = choices[i].value == value;
        bool hot = target(p, left, cy, sw, h-4*s, action, choices[i].value, 0);
        if (on || hot) hud_fill(p, left+s, cy-h/2+3*s, sw-2*s, h-6*s, 9*s,
                            on ? t->accent : t->text_primary, on ? 0.20 : 0.09);
        const float *color = on ? t->accent : t->text_primary;
        hud_caption(p, choices[i].name, left, cy - (choices[i].detail ? 10*s : 0), sw, 14.5,
                on ? "SemiBold" : "Medium", PANGO_ALIGN_CENTER, color);
        if (choices[i].detail)
            hud_caption(p, choices[i].detail, left, cy+10*s, sw, 13, "Mono", PANGO_ALIGN_CENTER,
                    on ? t->accent : t->text_secondary);
    }
}

/* Two small instrument marks, drawn at device resolution. */
static void instrument(Inspector *p, float cx, float cy, bool record, const FunLiveState *sys) {
    cairo_t *cr = p->cr;
    const float *gold = p->theme->accent;
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_scale(cr, p->s, p->s);
    cairo_arc(cr, 0, 0, 26, 0, 2*M_PI);
    cairo_set_source_rgba(cr, 0.035, 0.036, 0.04, p->alpha);
    cairo_fill_preserve(cr);
    hud_ink(cr, gold, p->alpha * 0.68);
    cairo_set_line_width(cr, 1.2);
    cairo_stroke(cr);
    if (record) {
        for (int i = 11; i < 26; i += 3) {
            hud_ink(cr, gold, 0.24*p->alpha);
            cairo_arc(cr, 0, 0, i, 0, 2*M_PI);
            cairo_stroke(cr);
        }
        for (int j = 0; j < 2; j++) {
            cairo_rotate(cr, M_PI);
            cairo_move_to(cr, 0, 0);
            cairo_arc(cr, 0, 0, 25, -1.13, -0.51);
            hud_ink(cr, gold, p->alpha*0.15);
            cairo_fill(cr);
        }
        hud_ink(cr, gold, p->alpha);
        cairo_arc(cr, 0, 0, 9, 0, 2*M_PI);
        cairo_fill(cr);
        hud_ink(cr, p->theme->glass_tint, p->alpha*1.4);
        cairo_arc(cr, 0, 0, 2, 0, 2*M_PI);
        cairo_fill(cr);
    } else {
        for (int i = 0; i < 60; ++i) {
            cairo_rotate(cr, M_PI/30);
            hud_ink(cr, gold, p->alpha*(i%5 ? 0.48 : 1));
            hud_line(cr, 0, -23, 0, i%5 ? -22 : -19, i%5 ? 0.8 : 1.5);
        }
        double m = sys ? sys->minute : 10, h = sys ? sys->hour : 10;
        hud_ink(cr, p->theme->text_primary, p->alpha);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        double a = (h + m/60)*M_PI/6;
        hud_line(cr, 0, 0, 11*sin(a), -11*cos(a), 2.6);
        hud_line(cr, 0, 0, 17*sin(m*M_PI/30), -17*cos(m*M_PI/30), 1.6);
        hud_ink(cr, gold, p->alpha);
        cairo_arc(cr, 0, 0, 2.4, 0, 2*M_PI);
        cairo_fill(cr);
    }
    cairo_restore(cr);
}

static void picker(Inspector *p, Control list, const char *name, const char *value, const FunLiveState *sys) {
    bool big = list == PICK_SOUND || list == PICK_FACE;
    float s = p->s, cy = hud_take(p, big ? 94 : 50), h = (big ? 78 : 44)*s;
    bool hot = target(p, p->x, cy, p->w, h, OPEN_LIST, list, 0);
    if (big || hot)
        hud_fill(p, p->x, cy-h/2, p->w, h, 15*s, p->theme->accent, hot ? 0.16 : 0.078);
    if (big) {
        instrument(p, p->x+41*s, cy, list == PICK_SOUND, sys);
        hud_caption(p, name, p->x+84*s, cy-12*s, p->w-122*s, 14, "Medium", PANGO_ALIGN_LEFT, p->theme->accent);
        hud_caption(p, value, p->x+84*s, cy+11*s, p->w-122*s, 19, "SemiBold", PANGO_ALIGN_LEFT, p->theme->text_primary);
    } else {
        hud_label(p, name, cy, 125*s);
        hud_caption(p, value, p->x+125*s, cy, p->w-152*s, 16, "Medium", PANGO_ALIGN_RIGHT, p->theme->accent);
    }
    chevron(p, p->x+p->w-(big ? 22 : 10)*s, cy, 1);
}

static int current_choice(Control list, const FunStudioControls *c, const FunWorldCatalog *cat) {
    switch (list) {
        case PICK_SOUND: return c->sound_auto ? 0 : c->sound_preset;
        case PICK_LAYER2:
            for (int i = 0; i < (int)(sizeof layer2_presets / sizeof layer2_presets[0]); ++i) {
                if (c->sound_layer2 == layer2_presets[i]) return i;
            }
            return 0;
        case PICK_FACE: return c->clock_style;
        case PICK_POSITION: return c->clock_pos;
        case PICK_PLAYLIST:
            if (c->day_arc) return 2;
            for (int i = 0; i < 6; ++i) if (!strcmp(c->playlist, playlists[i])) return i;
            break;
        case PICK_COMPANION:
            for (int i = 0; i < cat->count; ++i) if (!strcmp(c->pair_world, cat->items[i].id)) return i+1;
            break;
        default: break;
    }
    return 0;
}

static void choice_list(Inspector *p, const FunStudioControls *c, const FunWorldCatalog *cat,
                        const FunWorldMeta *world) {
    Navigation *n = &p->hud->nav;
    Control list = n->list;
    int count, selected = current_choice(list, c, cat);
    const char *title;
    FunClockSpec spec;
    hud_resolve_signature_spec(world, &spec);
    char automatic[128];
    switch (list) {
        case PICK_SOUND:
            count = FUN_SOUND_COUNT;
            title = "Soundscape";
            snprintf(automatic, sizeof automatic, "Auto  ·  %s", fun_audio_preset_label(world ? world->sound_preset : 0));
            break;
        case PICK_LAYER2:
            count = (int)(sizeof layer2_presets / sizeof layer2_presets[0]);
            title = "Layer 2 (Bed)";
            break;
        case PICK_FACE:
            count = FUN_CLOCK_STYLE_COUNT;
            title = "Clock face";
            snprintf(automatic, sizeof automatic, "Auto  ·  %s", spec.label);
            break;
        case PICK_POSITION: count = FUN_CLOCK_POS_COUNT; title = "Clock position"; break;
        case PICK_COMPANION: count = cat->count + 1; title = "Display 2 companion"; break;
        case PICK_PLAYLIST: count = 6; title = "Mood playlist"; break;
        default: return;
    }
    float s = p->s;
    float cy = hud_take(p, 54);
    bool back = hud_hovered(p->hud, p->x, cy-22*p->v, p->w, 44*p->v);
    hud_add_hit(p->hud, p->x, cy-22*p->v, p->w, 44*p->v, 18, 0);
    chevron(p, p->x+10*s, cy, -1);
    hud_caption(p, title, p->x+32*s, cy, p->w-36*s, 19, "SemiBold", PANGO_ALIGN_LEFT,
            back ? p->theme->accent : p->theme->text_primary);
    hud_rule(p, hud_take(p, 16));
    n->top = roundf(p->y);
    float view = n->bottom - n->top;
    if (n->opening_list) {
        float extent = fmaxf(0, (45 * count + 12) * p->v - view);
        float center = (selected + 0.5f) * 45 * p->v - view / 2;
        p->hud->insp_scroll_target = p->hud->insp_scroll_y = fminf(extent, fmaxf(0, center));
        if (n->parent_focus >= 0) n->focus = selected;
        n->opening_list = false;
    }
    cairo_rectangle(p->cr, p->x-8*s, n->top, p->w+16*s, view);
    cairo_clip(p->cr);
    p->y = n->top - roundf(p->hud->insp_scroll_y);
    for (int i = 0; i < count; ++i) {
        const char *name;
        switch (list) {
            case PICK_SOUND: name = i ? fun_audio_preset_label(i) : automatic; break;
            case PICK_LAYER2: name = layer2_presets[i] == FUN_SOUND_NONE ? "Off" : fun_audio_preset_label(layer2_presets[i]); break;
            case PICK_FACE: name = i ? hud_clock_style_label(i) : automatic; break;
            case PICK_POSITION: name = positions[i]; break;
            case PICK_COMPANION: name = i ? cat->items[i-1].name : "Auto"; break;
            default: name = moods[i]; break;
        }
        cy = hud_take(p, 45);
        bool hot = target(p, p->x, cy, p->w, 42*p->v, list, i, 0);
        if (cy + 23*p->v < n->top || cy - 23*p->v > n->bottom) continue;
        bool on = selected == i;
        if (on || hot) hud_fill(p, p->x, cy-21*p->v, p->w, 42*p->v, 10*s,
                            on ? p->theme->accent : p->theme->text_primary, on ? 0.17 : 0.08);
        hud_caption(p, name, p->x+14*s, cy, p->w-58*s, 16, "Medium", PANGO_ALIGN_LEFT,
                on ? p->theme->accent : p->theme->text_primary);
        if (on) hud_caption(p, "✓", p->x, cy, p->w-16*s, 17, "Medium", PANGO_ALIGN_RIGHT, p->theme->accent);
    }
}

static bool adv_row(Inspector *p, int tab_idx) {
    bool open = (tab_idx >= 0 && tab_idx < 3) ? p->hud->adv_open[tab_idx] : false;
    hud_rule(p, hud_take(p, 26));
    float cy = hud_take(p, 40);
    bool hot = target(p, p->x, cy, p->w, 34 * p->v, ADV_TOGGLE, tab_idx, 0);
    if (hot) hud_fill(p, p->x - 6 * p->s, cy - 17 * p->v, p->w + 12 * p->s, 34 * p->v, 9 * p->s,
                      p->theme->text_primary, 0.055f);
    hud_caption(p, open ? "Advanced  ▾" : "Advanced  ▸", p->x, cy, p->w, 15, "SemiBold", PANGO_ALIGN_LEFT,
                (open || hot) ? p->theme->accent : p->theme->text_secondary);
    return open;
}

static void action_pair(Inspector *p, const char *l1, Control a1, int arg1,
                        const char *l2, Control a2, int arg2) {
    const FunUITheme *t = p->theme;
    float s = p->s, gap = 10.0f * s, h = 36.0f * s;
    float cy = hud_take(p, 48);
    float bw = (p->w - gap) * 0.5f;
    const char *labels[2] = {l1, l2};
    const Control acts[2] = {a1, a2};
    const int args[2] = {arg1, arg2};
    for (int i = 0; i < 2; ++i) {
        float bx = p->x + i * (bw + gap);
        bool hot = target(p, bx, cy, bw, h, acts[i], args[i], 0);
        hud_fill(p, bx, cy - h * 0.5f, bw, h, 10.0f * s, hot ? t->accent : t->text_primary,
                 hot ? 0.19f : 0.075f);
        hud_rounded_rect_path(p->cr, roundf(bx) + 0.5f, roundf(cy - h * 0.5f) + 0.5f,
                              roundf(bw) - 1.0f, roundf(h) - 1.0f, 10.0f * s);
        hud_ink(p->cr, hot ? t->accent : t->text_primary, (hot ? 0.45f : 0.14f) * p->alpha);
        cairo_set_line_width(p->cr, 1.0);
        cairo_stroke(p->cr);
        hud_caption(p, labels[i], bx + 4 * s, cy, bw - 8 * s, 14, "Medium", PANGO_ALIGN_CENTER,
                    hot ? t->accent : t->text_primary);
    }
}

static void full_pill_button(Inspector *p, const char *label, const char *sub,
                             Control action, int arg, bool warn) {
    const FunUITheme *t = p->theme;
    static const float kWarnCol[4] = {0.97f, 0.52f, 0.36f, 1.0f};
    const float *accent = warn ? kWarnCol : t->accent;
    float s = p->s;
    float row_h = sub ? 56.0f : 44.0f;
    float h = (sub ? 48.0f : 36.0f) * s;
    float cy = hud_take(p, row_h);
    bool hot = target(p, p->x, cy, p->w, h, action, arg, 0);
    hud_fill(p, p->x, cy - h * 0.5f, p->w, h, 11.0f * s,
             (warn || hot) ? accent : t->text_primary,
             warn ? (hot ? 0.26f : 0.18f) : (hot ? 0.16f : 0.075f));
    hud_rounded_rect_path(p->cr, roundf(p->x) + 0.5f, roundf(cy - h * 0.5f) + 0.5f,
                          roundf(p->w) - 1.0f, roundf(h) - 1.0f, 11.0f * s);
    hud_ink(p->cr, (warn || hot) ? accent : t->text_primary,
            (warn ? 0.65f : (hot ? 0.45f : 0.14f)) * p->alpha);
    cairo_set_line_width(p->cr, 1.0);
    cairo_stroke(p->cr);
    if (sub) {
        hud_caption(p, label, p->x + 14 * s, cy - 9 * s, p->w - 28 * s, 14.5, "SemiBold", PANGO_ALIGN_LEFT,
                    (warn || hot) ? accent : t->text_primary);
        hud_caption(p, sub, p->x + 14 * s, cy + 10 * s, p->w - 28 * s, 12.5, "Regular", PANGO_ALIGN_LEFT,
                    t->text_secondary);
    } else {
        hud_caption(p, label, p->x + 12 * s, cy, p->w - 24 * s, 14.5, warn ? "SemiBold" : "Medium",
                    PANGO_ALIGN_CENTER, (warn || hot) ? accent : t->text_primary);
    }
}

static void scene_page(Inspector *p, const FunWorldMeta *world, const FunStudioControls *c, const FunLiveState *sys) {
    char value[160];

    /* 1. Audio Mixer right at top — always visible so user sees what will play before unmuting */
    hud_section(p, "Audio mixer", true);
    if (c->audio_ducked) {
        float by = hud_take(p, 26);
        hud_fill(p, p->x, by - 11*p->v, 118*p->s, 22*p->v, 11*p->s, p->theme->accent, 0.16);
        hud_caption(p, "Ducked · Playing", p->x, by, 118*p->s, 12, "Medium", PANGO_ALIGN_CENTER, p->theme->accent);
    }
    hud_toggle(p, "Ambient sound", NULL, SOUND, c->sound_enabled);
    FunSoundPreset sound = c->sound_auto && world ? world->sound_preset : c->sound_preset;
    picker(p, PICK_SOUND, c->sound_auto ? "Auto  ·  Follow world" : "Manual", fun_audio_preset_label(sound), sys);
    snprintf(value, sizeof value, "%.0f%%", c->sound_volume*100);
    hud_fader(p, "Volume", value, c->sound_volume, 4);
    picker(p, PICK_LAYER2, "Layer 2 (Bed)",
           c->sound_layer2 == FUN_SOUND_NONE ? "Off" : fun_audio_preset_label(c->sound_layer2), sys);
    snprintf(value, sizeof value, "%.0f%%", c->sound_layer2_volume*100);
    hud_fader(p, "Bed mix", value, c->sound_layer2_volume, SLIDER_LAYER2_VOL);

    /* 2. Scene tuning */
    hud_section(p, "Scene", false);
    hud_button(p, p->y-21*p->v, "Reset", RESET, 0);
    if (world) for (int i = 0; i < world->param_count; ++i) {
        const FunParamDesc *pr = &world->params[i];
        float amount = (pr->value - pr->min_val) / fmaxf(0.0001f, pr->max_val - pr->min_val);
        snprintf(value, sizeof value, "%.0f%%", amount*100);
        hud_fader(p, pr->label[0] ? pr->label : pr->name, value, amount, 100+i);
    }
    snprintf(value, sizeof value, "%.2f×", c->speed);
    hud_fader(p, "Motion speed", value, (c->speed-0.2f)/1.8f, 0);
    if (world && world->pass_count > 0) {
        float sf_cy = hud_take(p, 40);
        hud_label(p, "Simulation", sf_cy, p->w - 110*p->s);
        hud_button(p, sf_cy, "Fresh seed", FRESH_SEED, 0);
    }

    /* 3. Collapsed Advanced drawer (Bloom, Sunlight, Touch, Weather, Terrarium, Audio capture, Export, World Lab) */
    if (adv_row(p, 0)) {
        snprintf(value, sizeof value, "%.0f%%", c->bloom_mul*100);
        hud_fader(p, "Bloom", value, c->bloom_mul/2, 1);
        if (world && world->solar_reactive) {
            options(p, "Sunlight", SUN, c->sun_override, (Choice[]){{"Live",0,NULL},{"Custom",1,NULL}}, 2);
            if (c->sun_override) {
                snprintf(value, sizeof value, "%.0f°", c->sun_override_val*90);
                hud_fader(p, "Sun elevation", value, (c->sun_override_val+1)/2, 3);
            }
        }
        hud_toggle(p, "Touch the canvas", "Drag to make ripples in Studio", TOUCH, c->touch_canvas);
        if (c->weather_enabled && sys && sys->weather_valid)
            snprintf(value, sizeof value, "%.0f°C  %s%s%s", sys->weather_temp_c, sys->weather_label,
                     sys->weather_city[0] ? "  ·  " : "", sys->weather_city);
        else snprintf(value, sizeof value, "%s", c->weather_enabled ? "Waiting for local conditions" : "Open-Meteo live conditions");
        hud_toggle(p, "Local weather", value, WEATHER, c->weather_enabled);
        if (world && world->pass_count > 0) {
            hud_toggle(p, "Terrarium memory", "Persist sim state across sessions", TERRARIUM, c->terrarium_memory);
        }
        hud_toggle(p, "System audio capture", "React to PipeWire desktop audio", AUDIO_REACTIVE, c->audio_reactive);
        snprintf(value, sizeof value, "%.0f%%", c->audio_gain*100);
        hud_fader(p, "Music response", value, c->audio_gain/2.5f, 2);

        hud_rule(p, hud_take(p, 22));
        action_pair(p, "4K PNG", EXPORT_4K, 0, "15s MP4", EXPORT_MP4, 0);
        if (c->lab_notice[0]) {
            hud_caption(p, c->lab_notice, p->x, hud_take(p, 26), p->w, 13.5, "Regular",
                        PANGO_ALIGN_LEFT, p->theme->accent);
        } else {
            hud_note(p, "MP4 export is video-only (silent H.264).", hud_take(p, 24), p->w);
        }
        full_pill_button(p, "Open World Lab (L)", NULL, OPEN_LAB, 0, false);
    }
}

static void look_page(Inspector *p, const FunWorldMeta *world, const FunStudioControls *c, const FunLiveState *sys) {
    FunClockSpec spec;
    hud_resolve_signature_spec(world, &spec);

    /* 1. Timepiece */
    hud_section(p, "Timepiece", true);
    options(p, "Clock", CLOCK, c->clock_mode, (Choice[]){{"Built-in",0,NULL},{"Classic",1,NULL},{"Off",2,NULL}}, 3);
    if (c->clock_mode == FUN_CLOCK_MODE_CLASSIC) {
        bool automatic = c->clock_style == FUN_CLOCK_STYLE_SIGNATURE;
        picker(p, PICK_FACE, automatic ? "Auto  ·  Follow world" : "Manual",
               automatic ? spec.label : hud_clock_style_label(c->clock_style), sys);
        const char *position = c->clock_pos == FUN_CLOCK_POS_AUTO && world && world->clock_zone == FUN_CLOCK_DIEGETIC
                             ? "Auto  ·  Top left" : positions[c->clock_pos];
        picker(p, PICK_POSITION, "Position", position, sys);
    }
    if (c->show_clock) {
        options(p, "Time format", FORMAT, c->clock_24h, (Choice[]){{"12-hour",0,NULL},{"24-hour",1,NULL}}, 2);
        hud_toggle(p, "Subtle clock", "Reduce opacity to 65%", SUBTLE, c->clock_subtle);
    }

    /* 2. Atmosphere & Overlays */
    hud_section(p, "Atmosphere & overlays", false);
    hud_button(p, p->y-21*p->v, "Zen  ·  H", ZEN, 0);
    options(p, "Amber light", AMBER, c->amber_mode, (Choice[]){{"Off",0,NULL},{"Auto",1,NULL},{"On",2,NULL}}, 3);
    options(p, "Media pill", MEDIA, c->media_mode, (Choice[]){{"Off",0,NULL},{"Playing",1,NULL},{"Always",2,NULL}}, 3);
    int minutes = c->focus_active ? (int)round(c->focus_total_sec/60) : 0;
    options(p, "Focus timer", FOCUS, minutes, (Choice[]){{"Off",0,NULL},{"25 min",25,NULL},{"50 min",50,NULL}}, 3);
    if (c->focus_active) {
        char remaining[64];
        int sec = (int)ceil(c->focus_remaining_sec);
        snprintf(remaining, sizeof remaining, "%d:%02d remaining", sec / 60, sec % 60);
        hud_note(p, remaining, hud_take(p, 26), p->w);
    }

    /* 3. Collapsed Advanced drawer */
    if (adv_row(p, 1)) {
        hud_toggle(p, "Album art glow", "Tint the scene with music colors", VINYL, c->vinyl_mood);
        hud_toggle(p, "Room-light calibration", "Adapt contrast to ambient light", ROOM_LIGHT, c->room_light_auto);
    }
}

static void system_page(Inspector *p, const FunStudioControls *c, const FunWorldCatalog *cat, const FunLiveState *sys) {
    /* 1. Rotation & playlists (first-class everyday workflow) */
    hud_section(p, "Rotation & playlists", true);
    picker(p, PICK_PLAYLIST, "Mood playlist", moods[current_choice(PICK_PLAYLIST, c, cat)], sys);
    bool empty_favs = (!strcmp(c->playlist, "favorites") && c->playlist_world_count == 0);
    if (empty_favs) {
        float fc = hud_take(p, 38);
        hud_note(p, "No favorites yet · star worlds in Browse", fc, p->w - 86 * p->s);
        float bw = 78 * p->s, bh = 28 * p->s, bx = p->x + p->w - bw;
        bool bhot = target(p, bx, fc, bw, bh, BROWSE_FAVS, 0, 0);
        hud_fill(p, bx, fc - bh * 0.5f, bw, bh, bh * 0.5f, p->theme->accent, bhot ? 0.24f : 0.12f);
        hud_caption(p, "Browse", bx, fc, bw, 13, "Medium", PANGO_ALIGN_CENTER, p->theme->accent);
    } else {
        int wc = c->playlist_world_count > 0 ? c->playlist_world_count : (cat ? cat->count : 24);
        char rnote[128];
        if (c->rotate_minutes > 0.5f) {
            int rem = (int)ceil(fmax(0.0, c->rotation_remaining_sec));
            if (rem > 0) {
                int rm = rem / 60, rs = rem % 60;
                if (rm > 0) snprintf(rnote, sizeof rnote, "%d world%s · Next in %dm %02ds", wc, wc == 1 ? "" : "s", rm, rs);
                else snprintf(rnote, sizeof rnote, "%d world%s · Next in %ds", wc, wc == 1 ? "" : "s", rs);
            } else {
                snprintf(rnote, sizeof rnote, "%d world%s · Rotating every %dm", wc, wc == 1 ? "" : "s", (int)roundf(c->rotate_minutes));
            }
        } else {
            snprintf(rnote, sizeof rnote, "%d world%s · Manual switching", wc, wc == 1 ? "" : "s");
        }
        hud_note(p, rnote, hud_take(p, 24), p->w);
    }
    options(p, "Rotate every", ROTATE, (int)roundf(c->rotate_minutes),
            (Choice[]){{"Off",0,NULL},{"5m",5,NULL},{"10m",10,NULL},{"20m",20,NULL},{"30m",30,NULL}}, 5);
    int cur_order = 0;
    if (!strcmp(c->order, "sequential")) cur_order = 1;
    else if (!strcmp(c->order, "day_arc")) cur_order = 2;
    options(p, "Order", ORDER, cur_order,
            (Choice[]){{"Random",0,NULL},{"Sequential",1,NULL},{"Day Arc",2,NULL}}, 3);
    action_pair(p, "Rotate now", ROTATE_NOW, 0, "Start saver", START_SAVER, 0);

    /* 2. Auto-idle & snooze (frictionless caffeine mode — never mutates idle_enabled) */
    hud_section(p, "Auto-idle & snooze", false);
    hud_toggle(p, "Enable auto-idle", "Launch screensaver after inactivity", IDLE_ENABLE, c->idle_enabled);
    int cur_delay = (int)roundf(c->idle_minutes > 0 ? c->idle_minutes : (sys && sys->idle_minutes > 0 ? sys->idle_minutes : 13));
    float saved_alpha = p->alpha;
    if (!c->idle_enabled) p->alpha = saved_alpha * 0.45f;
    options(p, "Idle delay", IDLE_DELAY, cur_delay,
            (Choice[]){{"5m",5,NULL},{"10m",10,NULL},{"13m",13,NULL},{"15m",15,NULL},{"30m",30,NULL}}, 5);
    p->alpha = saved_alpha;

    char status[112];
    bool snoozed = sys && sys->idle_paused_min != 0;
    if (sys && sys->idle_paused_min < 0)
        snprintf(status, sizeof status, "Snoozed · Until resumed (settings kept)");
    else if (sys && sys->idle_paused_min > 0)
        snprintf(status, sizeof status, "Snoozed · %d min left (settings kept)", sys->idle_paused_min);
    else if (c->idle_enabled)
        snprintf(status, sizeof status, "Armed after %d min of inactivity", cur_delay);
    else
        snprintf(status, sizeof status, "Disabled · screensaver stays manual");
    hud_caption(p, status, p->x, hud_take(p, 26), p->w, 13.5, "Regular", PANGO_ALIGN_LEFT,
                snoozed ? p->theme->accent : p->theme->text_secondary);

    int snooze_bucket = 0;
    if (sys && sys->idle_paused_min < 0) snooze_bucket = -1;
    else if (sys && sys->idle_paused_min > 90) snooze_bucket = 120;
    else if (sys && sys->idle_paused_min > 40) snooze_bucket = 60;
    else if (sys && sys->idle_paused_min > 0) snooze_bucket = 30;
    options(p, "Snooze", CAFFEINE, snooze_bucket,
            (Choice[]){{"Off",0,NULL},{"30m",30,NULL},{"1h",60,NULL},{"2h",120,NULL},{"∞",-1,NULL}}, 5);

    /* 3. Desktop & performance (zero features stranded in tray) */
    hud_section(p, "Desktop & performance", false);
    int hz = c->display_hz >= 30 ? c->display_hz : 60;
    char silent[24], whisper[24], ultra[24];
    snprintf(silent, sizeof silent, "%d Hz", hz >= 120 ? hz/3 : 30);
    snprintf(whisper, sizeof whisper, "%d Hz", hz >= 120 ? hz/2 : 60);
    snprintf(ultra, sizeof ultra, "%d Hz", hz >= 100 ? hz : 120);
    options(p, NULL, PACING, c->pacing_mode, (Choice[]){
        {"Silent",FUN_PACING_SILENT,silent}, {"Whisper",FUN_PACING_WHISPER,whisper}, {"Ultra",FUN_PACING_ULTRA,ultra}}, 3);
    const char *wp_note = c->wallpaper_status_line[0]
                        ? c->wallpaper_status_line
                        : (c->wallpaper_active ? "Active on desktop" : "Set this world as desktop background");
    hud_toggle(p, "Live desktop wallpaper", wp_note, WALLPAPER, c->wallpaper_active);
    const char *amb_note = c->ambient_active
                         ? "Playing in background"
                         : "Keep soundscape running after closing Studio";
    hud_toggle(p, "Background ambient audio", amb_note, AMBIENT_BG, c->ambient_active);

    /* 4. Help & maintenance */
    hud_section(p, "Help & maintenance", false);
    action_pair(p, "Welcome tour", OPEN_TOUR, 0, "Shortcuts (?)", OPEN_HELP, 0);
    full_pill_button(p, "Copy Scrubbed Diagnostics", "Anonymized system report for bug reports",
                     COPY_DIAGNOSTICS, 0, false);
    bool confirming_reset = (p->hud->reset_confirm_timer > 0.0f);
    full_pill_button(p, confirming_reset ? "Click again to confirm reset" : "Reset preferences",
                     NULL, RESET_ALL_PREFS, 0, confirming_reset);
    if (c->status_notice[0]) {
        hud_caption(p, c->status_notice, p->x, hud_take(p, 28), p->w, 13.5, "Medium",
                    PANGO_ALIGN_LEFT, p->theme->accent);
    }

    /* 5. Collapsed Advanced drawer */
    if (adv_row(p, 2)) {
        hud_toggle(p, "Battery auto-eco", "Drop to Silent on battery", BATTERY_ECO, c->battery_auto_eco);
        options(p, "Quiet fan ceiling", QUIET_FANS, c->quiet_rpm_ceiling,
                (Choice[]){{"Off",0,NULL},{"2600",2600,NULL},{"2900",2900,NULL},{"3200",3200,NULL}}, 4);
        options(p, "Displays", DISPLAYS, c->multi_mon_mode,
                (Choice[]){{"Mirror",0,NULL},{"Pair",1,NULL},{"Extend",2,NULL},{"Primary",3,NULL}}, 4);
        if (c->multi_mon_mode == FUN_MULTIMON_PAIR) {
            int id = current_choice(PICK_COMPANION, c, cat);
            picker(p, PICK_COMPANION, "Display 2", id ? cat->items[id-1].name : "Auto companion", sys);
            char balance[24];
            snprintf(balance, sizeof balance, "%.2f×", c->pair_luma_bal);
            hud_fader(p, "Pair brightness", balance, (c->pair_luma_bal - 0.75f) / 0.50f, SLIDER_PAIR_LUMA);
        }
        hud_toggle(p, "Ambilight sync", "Stream 4x2 color grid", AMBILIGHT, c->ambilight_enabled);
        hud_toggle(p, "UI micro-clicks", "Subtle tactile toggle sound", UI_CLICKS, c->ui_clicks);
        full_pill_button(p, "Open World Lab (L)", NULL, OPEN_LAB, 0, false);
    }
}

static void tab_icon(Inspector *p, float x, float cy, int tab, const float *color) {
    cairo_t *cr = p->cr;
    cairo_save(cr);
    cairo_translate(cr, roundf(x), cy);
    cairo_scale(cr, p->s, p->s);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    hud_ink(cr, color, p->alpha);
    if (tab == 0) {
        for (int i = -1; i <= 1; i++) {
            int k = i ? -3 : 3;
            hud_line(cr, -8, 6*i, k-2, 6*i, 1.5);
            hud_line(cr, k+2, 6*i, 8, 6*i, 1.5);
            cairo_arc(cr, k, 6*i, 2, 0, 2*M_PI);
            cairo_stroke(cr);
        }
    } else if (tab == 1) {
        cairo_set_line_width(cr, 1.6);
        cairo_arc(cr, 0, 0, 8, 0, 2*M_PI);
        cairo_stroke(cr);
        cairo_arc(cr, 0, 0, 5.6, M_PI/2, 3*M_PI/2);
        cairo_fill(cr);
    } else {
        hud_rounded_rect_path(cr, -9, -7, 18, 12, 2);
        cairo_set_line_width(cr, 1.6);
        cairo_stroke(cr);
        hud_line(cr, -4, 8, 4, 8, 1.6);
    }
    cairo_restore(cr);
}

static void inspector_header(Inspector *p, const FunWorldMeta *world) {
    FunHUD *hud = p->hud;
    const FunUITheme *t = p->theme;
    bool compact = (hud->width < 1020);
    float s = p->s, x = p->x, y = p->y, w = p->w;
    if (!compact) {
        float cx = x+w-17*s, cy = roundf(y+49*s);
        bool hot = hud_hovered(hud, cx-18*s, cy-18*s, 36*s, 36*s);
        hud_fill(p, cx-17*s, cy-17*s, 34*s, 34*s, 17*s, t->text_primary, hot ? 0.18 : 0.08);
        hud_ink(p->cr, t->text_primary, p->alpha);
        for (int i = -1; i <= 1; i += 2) hud_line(p->cr, cx-5*s, cy-5*i*s, cx+5*s, cy+5*i*s, 1.6*s);
        hud_add_hit(hud, cx-18*s, cy-18*s, 36*s, 36*s, 16, 0);

        hud_fill(p, x, y+28*s, 7*s, 7*s, 4*s, t->accent, 1);
        hud_caption(p, world ? world->category : "Studio", x+16*s, y+31*s, w-76*s, 14, "Medium", PANGO_ALIGN_LEFT, t->accent);
        hud_caption(p, world ? world->name : "Lull — Living Canvas", x, y+60*s, w-46*s, 25, "SemiBold", PANGO_ALIGN_LEFT, t->text_primary);
    }

    const char *tabs[] = {"Scene", "Look", "System"};
    float sw = w/3;
    float tab_offset = compact ? 22*s : 108*s;
    float rule_offset = compact ? 46*s : 132*s;
    float cy = roundf(y + tab_offset);
    hud_rule(p, y + rule_offset);
    for (int i = 0; i < 3; i++) {
        float left = x+i*sw;
        bool on = hud->inspector_tab == i;
        bool hot = hud_hovered(hud, left, cy-20*s, sw, 40*s);
        const float *col = on ? t->accent : hot ? t->text_primary : t->text_secondary;
        if (hot) hud_fill(p, left+2*s, cy-18*s, sw-4*s, 36*s, 10*s, col, 0.07);
        if (on) hud_fill(p, left, y+rule_offset-1*s, sw, 3*s, 2*s, col, 1);
        tab_icon(p, left+sw/2-(i == 2 ? 31 : i ? 23 : 27)*s, cy, i, col);
        hud_caption(p, tabs[i], left+26*s, cy, sw-26*s, 15.5, "SemiBold", PANGO_ALIGN_CENTER, col);
        hud_add_hit(hud, left, cy-20*s, sw, 40*s, 15, i);
    }
}

void hud_inspector(FunHUD *hud, float x, float y, float w, float h, const FunWorldMeta *world,
                      const FunWorldCatalog *cat, const FunStudioControls *ctrl, const FunLiveState *sys,
                      double fps, double ms) {
    float s = hud->scale;
    bool compact = (hud->width < 1020);
    cairo_t *cr = hud->cr;
    Navigation *n = &hud->nav;
    const FunUITheme *t = &hud->theme;
    hud->insp_box_x = x-28*s;
    hud->insp_box_y = y;
    hud->insp_box_w = w+56*s;
    hud->insp_box_h = h;
    x = roundf(x);
    w = roundf(w);
    Inspector page = {hud, cr, t, x, y, w, s, s, hud->gallery_anim, false};
    inspector_header(&page, world);
    n->top = roundf(y + (compact ? 50*s : 136*s));
    n->bottom = roundf(y+h-(compact ? 42*s : 50*s));
    float view = fmaxf(1, n->bottom-n->top-4*s);
    page.v = fmaxf(0.86f*s, fminf(s, view/764));
    page.y = n->top + 12*page.v;
    if (!n->list) page.y -= roundf(hud->insp_scroll_y);
    cairo_save(cr);
    cairo_rectangle(cr, x-8*s, n->top, w+16*s, view);
    cairo_clip(cr);
    if (n->list) choice_list(&page, ctrl, cat, world);
    else if (hud->inspector_tab == 0) scene_page(&page, world, ctrl, sys);
    else if (hud->inspector_tab == 1) look_page(&page, world, ctrl, sys);
    else system_page(&page, ctrl, cat, sys);
    cairo_restore(cr);

    view = fmaxf(1, n->bottom - n->top);
    n->extent = fmaxf(0, page.y + 12*page.v + roundf(hud->insp_scroll_y) - n->bottom);
    if (n->extent < 0.5f) n->extent = 0;
    hud->insp_scroll_target = fminf(n->extent, hud->insp_scroll_target);
    if (n->extent > 0.5f) {
        n->bar_x = x+w+15*s;
        n->thumb_h = fmaxf(30*s, view*view/(view+n->extent));
        n->thumb_y = n->top + (view-n->thumb_h)*fminf(1, hud->insp_scroll_y/n->extent);
        float d = (n->dragging_bar ? 6 : 4)*s;
        hud_fill(&page, n->bar_x-d/2, n->thumb_y, d, n->thumb_h, d/2, t->text_primary, n->dragging_bar ? 0.7 : 0.35);
    }
    hud_rule(&page, n->bottom);
    char info[160];
    if (n->focus >= 0)
        snprintf(info, sizeof info, "%s", n->list ? "↑ ↓  Browse     Enter  Choose     ⌫  Back"
                                                  : "↑ ↓  Move     ±  Adjust     Enter  Select     1–3  Tabs");
    else {
        int tgt = ctrl->effective_hz > 0 ? ctrl->effective_hz : ctrl->display_hz;
        if (ms > 0) snprintf(info, sizeof info, "%.0f/%d fps · %.1f ms", fps, tgt > 0 ? tgt : 60, ms);
        else snprintf(info, sizeof info, "%.0f/%d fps · — ms", fps, tgt > 0 ? tgt : 60);
        if (sys) {
            float temp = sys->gpu_temp_c > 0 ? sys->gpu_temp_c : sys->cpu_temp_c;
            if (temp > 0) snprintf(info+strlen(info), sizeof info-strlen(info), " · %.0f°C", temp);
            if (sys->gpu_power_w > 0) snprintf(info+strlen(info), sizeof info-strlen(info), " · %.0f W", sys->gpu_power_w);
            if (sys->fan_rpm > 0) snprintf(info+strlen(info), sizeof info-strlen(info), " · %d RPM", sys->fan_rpm);
        }
    }
    hud_caption(&page, info, x, n->bottom+(compact ? 18*s : 24*s), w, 13, n->focus >= 0 ? "Medium" : "Mono", PANGO_ALIGN_CENTER, t->text_secondary);
}

