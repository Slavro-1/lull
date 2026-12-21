#include "hud_internal.h"

static void theme_defaults(FunUITheme *t) {
    *t = (FunUITheme){
        .glass_tint = {0.039f, 0.044f, 0.058f, 0.745f},
        .glass_border = {1.000f, 0.980f, 0.930f, 0.310f},
        .card_tint = {0.045f, 0.050f, 0.070f, 0.820f},
        .pill_tint = {0.040f, 0.045f, 0.060f, 0.670f},
        .accent = {0.985f, 0.842f, 0.640f, 1.000f},
        .text_primary = {0.995f, 0.986f, 0.962f, 0.990f},
        .text_secondary = {0.848f, 0.861f, 0.900f, 0.900f},
        .panel_radius = 32.0f,
        .card_radius = 20.0f,
        .pill_radius = 999.0f,
        .glass_refract = 7.5f,
        .glass_shadow = 0.85f,
        .font_display = "Inter Display",
        .font_serif = "Noto Serif Display",
        .font_mono = "JetBrains Mono",
    };
}

static void parse_vec4(const char *s, float out[4]) {
    float a = out[0], b = out[1], c = out[2], d = out[3];
    if (*s == '[') ++s;
    if (sscanf(s, "%f , %f , %f , %f", &a, &b, &c, &d) == 4) {
        out[0] = a;
        out[1] = b;
        out[2] = c;
        out[3] = d;
    }
}

void fun_hud_mark_dirty(FunHUD *hud) {
    if (hud) hud->dirty = true;
}

void fun_hud_reload_theme(FunHUD *hud, const char *theme_path) {
    if (!hud) return;
    hud->dirty = true;
    theme_defaults(&hud->theme);
    if (!theme_path || !*theme_path) return;
    char *txt = fun_read_text_file(theme_path, NULL);
    if (!txt) return;
    char *sp = NULL;
    for (char *ln = strtok_r(txt, "\r\n", &sp); ln; ln = strtok_r(NULL, "\r\n", &sp)) {
        char *hash = strchr(ln, '#');
        if (hash) *hash = '\0';
        char *eq = strchr(ln, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k = ln;
        while (*k && isspace((unsigned char)*k))
            k++;
        char *ke = k + strlen(k);
        while (ke > k && isspace((unsigned char)ke[-1]))
            *--ke = '\0';
        char *v = eq + 1;
        while (*v && isspace((unsigned char)*v))
            v++;
        char *ve = v + strlen(v);
        while (ve > v && isspace((unsigned char)ve[-1]))
            *--ve = '\0';
        if (ve - v >= 2 && v[0] == '"' && ve[-1] == '"') {
            v++;
            *--ve = '\0';
        }
        if (strcmp(k, "glass_tint") == 0)
            parse_vec4(v, hud->theme.glass_tint);
        else if (strcmp(k, "glass_border") == 0)
            parse_vec4(v, hud->theme.glass_border);
        else if (strcmp(k, "card_tint") == 0)
            parse_vec4(v, hud->theme.card_tint);
        else if (strcmp(k, "pill_tint") == 0)
            parse_vec4(v, hud->theme.pill_tint);
        else if (strcmp(k, "accent") == 0)
            parse_vec4(v, hud->theme.accent);
        else if (strcmp(k, "text_primary") == 0)
            parse_vec4(v, hud->theme.text_primary);
        else if (strcmp(k, "text_secondary") == 0)
            parse_vec4(v, hud->theme.text_secondary);
        else if (strcmp(k, "panel_radius") == 0)
            hud->theme.panel_radius = (float)atof(v);
        else if (strcmp(k, "card_radius") == 0)
            hud->theme.card_radius = (float)atof(v);
        else if (strcmp(k, "pill_radius") == 0)
            hud->theme.pill_radius = (float)atof(v);
        else if (strcmp(k, "glass_refract") == 0)
            hud->theme.glass_refract = (float)atof(v);
        else if (strcmp(k, "glass_shadow") == 0)
            hud->theme.glass_shadow = (float)atof(v);
        else if (strcmp(k, "font_display") == 0)
            snprintf(hud->theme.font_display, sizeof(hud->theme.font_display), "%s", v);
        else if (strcmp(k, "font_serif") == 0)
            snprintf(hud->theme.font_serif, sizeof(hud->theme.font_serif), "%s", v);
        else if (strcmp(k, "font_mono") == 0)
            snprintf(hud->theme.font_mono, sizeof(hud->theme.font_mono), "%s", v);
    }
    free(txt);
}

static float compute_hud_scale(int width, int height) {
    /* Gentle sqrt scaling prevents text from shrinking below readable pixel grids on
       scaled laptop screens while scaling smoothly down to 0.68 on compact windows (700x400). */
    float hs = sqrtf(fmaxf((float)height, 360.0f) / 1080.0f);
    float ws = sqrtf(fmaxf((float)width, 640.0f) / 1920.0f);
    float s = fminf(hs, ws);
    float floor_s = (width < 960 || height < 560) ? 0.68f : 0.85f;
    if (s < floor_s) s = floor_s;
    if (s > 1.45f) s = 1.45f;
    return s;
}

static void ensure_overlay_surface(FunHUD *hud, int w, int h) {
    if (w < 64) w = 64;
    if (h < 64) h = 64;
    if (hud->surface && hud->surf_w == w && hud->surf_h == h) return;

    if (hud->cr) cairo_destroy(hud->cr);
    if (hud->surface) cairo_surface_destroy(hud->surface);
    if (hud->overlay_tex) glDeleteTextures(1, &hud->overlay_tex);

    hud->surf_w = w;
    hud->surf_h = h;
    hud->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    hud->cr = cairo_create(hud->surface);

    glGenTextures(1, &hud->overlay_tex);
    glBindTexture(GL_TEXTURE_2D, hud->overlay_tex);
    /* Strictly 1:1 fullscreen overlay: GL_NEAREST eliminates sub-texel bilinear text blur! */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glBindTexture(GL_TEXTURE_2D, 0);
    hud->dirty = true;
}

FunHUD *fun_hud_create(const char *theme_path, int width, int height) {
    FunHUD *hud = (FunHUD *)calloc(1, sizeof(FunHUD));
    if (!hud) return NULL;
    hud->width = width;
    hud->height = height;
    hud->scale = compute_hud_scale(width, height);
    hud->last_frame = UINT32_MAX;
    hud->dragging_slider = -1;
    hud->last_sec = -1;
    hud->last_orbital_sec_int = -1;
    hud->first_run_hint_timer = 7.0f;
    hud->focus_zone = ZONE_GRID;
    hud->focused_chip = 0;
    hud->focused_grid_pos = 0;
    hud->compact_pane = 0;
    fun_hud_reload_theme(hud, theme_path);
    ensure_overlay_surface(hud, width, height);
    return hud;
}

void fun_hud_destroy(FunHUD *hud) {
    if (!hud) return;
    if (hud->preview_fbo) fgl_DeleteFramebuffers(1, &hud->preview_fbo);
    if (hud->preview_tex) glDeleteTextures(1, &hud->preview_tex);
    if (hud->cr) cairo_destroy(hud->cr);
    if (hud->surface) cairo_surface_destroy(hud->surface);
    if (hud->overlay_tex) glDeleteTextures(1, &hud->overlay_tex);
    free(hud);
}

void fun_hud_resize(FunHUD *hud, int width, int height) {
    if (!hud) return;
    hud->width = width;
    hud->height = height;
    hud->scale = compute_hud_scale(width, height);
    ensure_overlay_surface(hud, width, height);
}

void fun_hud_set_gallery_open(FunHUD *hud, bool open) {
    if (!hud) return;
    hud->gallery_open = open;
    hud->nav = (Navigation){.focus = -1};
    hud->insp_scroll_y = hud->insp_scroll_target = 0;
    if (open) {
        hud->palette_open = false;
        hud->help_open = false;
        hud->tour_open = false;
        hud->first_run_hint_timer = 0.0f;
        hud->thumb_retry_timer = 0.0f;
        hud->focus_zone = (hud->width < 1020 && hud->compact_pane == 1) ? ZONE_INSPECTOR : ZONE_GRID;
#ifndef LULL_ENGINE_LIB
        SDL_StopTextInput();
#endif
    } else {
        hud->dragging_slider = -1;
        hud->keyboard_active = false;
    }
    hud->dirty = true;
}

bool fun_hud_is_gallery_open(const FunHUD *hud) {
    return hud ? hud->gallery_open : false;
}

void fun_hud_set_palette_open(FunHUD *hud, bool open) {
    if (!hud) return;
    hud->palette_open = open;
    if (open) {
        hud->palette_query[0] = '\0';
        hud->palette_sel = 0;
        hud->help_open = false;
        hud->tour_open = false;
        hud->first_run_hint_timer = 0.0f;
        fun_hud_set_gallery_open(hud, false);
#ifndef LULL_ENGINE_LIB
        SDL_StartTextInput();
#endif
    } else {
#ifndef LULL_ENGINE_LIB
        SDL_StopTextInput();
#endif
    }
    hud->dirty = true;
}

bool fun_hud_is_palette_open(const FunHUD *hud) {
    return hud ? hud->palette_open : false;
}

void fun_hud_set_help_open(FunHUD *hud, bool open) {
    if (!hud) return;
    hud->help_open = open;
    if (open) {
        hud->first_run_hint_timer = 0.0f;
        hud->palette_open = false;
        hud->tour_open = false;
#ifndef LULL_ENGINE_LIB
        SDL_StopTextInput();
#endif
    }
    hud->dirty = true;
}

bool fun_hud_is_help_open(const FunHUD *hud) {
    return hud ? hud->help_open : false;
}

void fun_hud_set_tour_open(FunHUD *hud, bool open) {
    if (!hud) return;
    hud->tour_open = open;
    if (open) {
        hud->tour_step = 0;
        hud->first_run_hint_timer = 0.0f;
        hud->palette_open = false;
        hud->help_open = false;
        hud->gallery_open = false;
        hud->dragging_slider = -1;
#ifndef LULL_ENGINE_LIB
        SDL_StopTextInput();
#endif
    }
    hud->dirty = true;
}

bool fun_hud_is_tour_open(const FunHUD *hud) {
    return hud ? hud->tour_open : false;
}

bool fun_hud_handle_tab(FunHUD *hud, bool shift) {
    if (!hud || !hud->gallery_open) return false;
    hud->keyboard_active = true;
    bool compact = (hud->width < 1020);
    if (compact) {
        if (hud->compact_pane == 0) {
            if (!shift && hud->focus_zone == ZONE_CHIPS) {
                hud->focus_zone = ZONE_GRID;
            } else if (shift && hud->focus_zone == ZONE_GRID) {
                hud->focus_zone = ZONE_CHIPS;
                hud->focused_chip = hud->active_category;
            } else {
                hud->compact_pane = 1;
                hud->focus_zone = ZONE_INSPECTOR;
                if (hud->nav.focus < 0 && hud->nav.count > 0) hud->nav.focus = 0;
            }
        } else {
            hud->compact_pane = 0;
            hud->focus_zone = shift ? ZONE_GRID : ZONE_CHIPS;
            hud->focused_chip = hud->active_category;
            hud->nav.focus = -1;
        }
    } else {
        int dir = shift ? -1 : 1;
        int next = ((int)hud->focus_zone + dir + 3) % 3;
        hud->focus_zone = (FocusZone)next;
        if (hud->focus_zone == ZONE_INSPECTOR) {
            if (hud->nav.focus < 0 && hud->nav.count > 0) hud->nav.focus = 0;
        } else {
            hud->nav.focus = -1;
            if (hud->focus_zone == ZONE_CHIPS) {
                hud->focused_chip = hud->active_category;
            }
        }
    }
    hud->dirty = true;
    return true;
}

void fun_hud_set_inspector_tab(FunHUD *hud, int tab) {
    if (!hud) return;
    if (tab < 0) tab = 0;
    if (tab > 2) tab = 2;
    hud->inspector_tab = tab;
    hud->nav = (Navigation){.focus = -1};
    hud->insp_scroll_y = hud->insp_scroll_target = 0.0f;
    hud->dragging_slider = -1;
    hud->dirty = true;
}

bool fun_hud_needs_glass_blur(const FunHUD *hud, const FunStudioControls *ctrl,
                              const FunLiveState *sys, const FunWorldGPU *gpu) {
    if (!hud || !ctrl) return false;
    if (ctrl->lab_open || ctrl->placard_open) return true;
    if (hud->gallery_open || hud->gallery_anim > 0.01f) return true;
    if (hud->palette_open || hud->palette_anim > 0.01f) return true;
    if (hud->help_open || hud->help_anim > 0.01f) return true;
    if (hud->tour_open || hud->tour_anim > 0.01f) return true;
    if (gpu && gpu->last_error[0] != '\0') return true;
    if (ctrl->zen_mode && hud->zen_anim > 0.99f) return false;
    if (sys && sys->idle_paused_min != 0) return true;
    if (hud->first_run_hint_timer > 0.01f) return true;
    if (hud->toast_timer > 0.0f || hud->toast_anim > 0.01f) return true;
    if (hud->chrome_anim > 0.02f || (!ctrl->zen_mode && hud->chrome_idle_sec < 4.0f)) return true;
    if (ctrl->focus_active) return true;
    bool media_want = (ctrl->media_mode == FUN_MEDIA_ALWAYS && sys && sys->media_active) ||
                      (ctrl->media_mode == FUN_MEDIA_PLAYING && sys && sys->media_active &&
                       (sys->media_playing || hud->media_pause_sec < 5.2f));
    if (media_want || hud->media_vis_anim > 0.02f) return true;
    return false;
}

void hud_rounded_rect_path(cairo_t *cr, double x, double y, double w, double h, double r) {
    r = fmax(0, r);
    if (r > w * 0.5) r = w * 0.5;
    if (r > h * 0.5) r = h * 0.5;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI * 0.5, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0.0, M_PI * 0.5);
    cairo_arc(cr, x + r, y + h - r, r, M_PI * 0.5, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, M_PI * 1.5);
    cairo_close_path(cr);
}

void hud_draw_pango_text(cairo_t *cr, const char *font_desc_str, const char *text, double x, double y,
                            double max_w, PangoAlignment align, const float col[4], double alpha_mul, bool shadow) {
    if (!text || !*text || alpha_mul <= 0.005) return;
    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *desc = pango_font_description_from_string(font_desc_str);
    /* Enforce crisp minimum readable pixel size on compact/scaled laptop displays */
    int fsz = pango_font_description_get_size(desc);
    if (fsz > 0 && fsz < (int)(11.5 * PANGO_SCALE)) {
        pango_font_description_set_absolute_size(desc, 11.5 * PANGO_SCALE);
    }
    pango_layout_set_font_description(layout, desc);
    pango_layout_set_text(layout, text, -1);
    if (max_w > 0) {
        pango_layout_set_width(layout, (int)(max_w * PANGO_SCALE));
        pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
    }
    pango_layout_set_alignment(layout, align);

    double sx = floor(x + 0.5), sy = floor(y + 0.5);
    if (shadow) {
        cairo_save(cr);
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.42 * col[3] * alpha_mul);
        cairo_move_to(cr, sx, sy + 2.0);
        pango_cairo_show_layout(cr, layout);
        cairo_restore(cr);
    }

    cairo_save(cr);
    cairo_set_source_rgba(cr, col[0], col[1], col[2], col[3] * alpha_mul);
    cairo_move_to(cr, sx, sy);
    pango_cairo_show_layout(cr, layout);
    cairo_restore(cr);

    cairo_new_path(cr);
    pango_font_description_free(desc);
    g_object_unref(layout);
}

void hud_draw_pango_wrapped(cairo_t *cr, const char *font_desc_str, const char *text, double x, double y,
                            double max_w, PangoAlignment align, const float col[4], double alpha_mul, bool shadow) {
    if (!text || !*text || alpha_mul <= 0.005) return;
    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *desc = pango_font_description_from_string(font_desc_str);
    int fsz = pango_font_description_get_size(desc);
    if (fsz > 0 && fsz < (int)(11.5 * PANGO_SCALE)) {
        pango_font_description_set_absolute_size(desc, 11.5 * PANGO_SCALE);
    }
    pango_layout_set_font_description(layout, desc);
    pango_layout_set_text(layout, text, -1);
    if (max_w > 0) {
        pango_layout_set_width(layout, (int)(max_w * PANGO_SCALE));
        pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
    }
    pango_layout_set_spacing(layout, (int)(3.0 * PANGO_SCALE));
    pango_layout_set_alignment(layout, align);

    double sx = floor(x + 0.5), sy = floor(y + 0.5);
    if (shadow) {
        cairo_save(cr);
        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.42 * col[3] * alpha_mul);
        cairo_move_to(cr, sx, sy + 2.0);
        pango_cairo_show_layout(cr, layout);
        cairo_restore(cr);
    }

    cairo_save(cr);
    cairo_set_source_rgba(cr, col[0], col[1], col[2], col[3] * alpha_mul);
    cairo_move_to(cr, sx, sy);
    pango_cairo_show_layout(cr, layout);
    cairo_restore(cr);

    cairo_new_path(cr);
    pango_font_description_free(desc);
    g_object_unref(layout);
}

void hud_draw_lull_emblem(cairo_t *cr, float cx, float cy, float r, const FunUITheme *t, float alpha) {
    if (!cr || !t || r <= 1.0f || alpha <= 0.005f) return;
    cairo_save(cr);
    cairo_translate(cr, cx, cy);

    /* Warm atmospheric moon glow behind the crescent */
    cairo_pattern_t *glow = cairo_pattern_create_radial(0.0, -0.14 * r, 0.0, 0.0, -0.14 * r, 1.08 * r);
    cairo_pattern_add_color_stop_rgba(glow, 0.0, 0.99, 0.89, 0.71, 0.34 * alpha);
    cairo_pattern_add_color_stop_rgba(glow, 0.50, t->accent[0], t->accent[1], t->accent[2], 0.12 * alpha);
    cairo_pattern_add_color_stop_rgba(glow, 1.0, t->accent[0], t->accent[1], t->accent[2], 0.0);
    cairo_set_source(cr, glow);
    cairo_arc(cr, 0.0, -0.14 * r, 1.08 * r, 0.0, 2.0 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(glow);

    /* Delicate astronomical meridian ring */
    cairo_arc(cr, 0.0, -0.16 * r, 0.68 * r, 0.0, 2.0 * M_PI);
    cairo_set_source_rgba(cr, t->accent[0], t->accent[1], t->accent[2], 0.22 * alpha);
    cairo_set_line_width(cr, fmax(1.0, 0.036 * r));
    cairo_stroke(cr);

    /* Luminous golden crescent moon computed from exact circle-circle intersection */
    double c1x = -0.05 * r, c1y = -0.19 * r, r1 = 0.49 * r;
    double c2x =  0.14 * r, c2y = -0.29 * r, r2 = 0.39 * r;
    double dx = c2x - c1x, dy = c2y - c1y;
    double d = hypot(dx, dy);
    double a1 = acos(fmax(-1.0, fmin(1.0, (r1 * r1 + d * d - r2 * r2) / (2.0 * r1 * d))));
    double base = atan2(dy, dx);
    double ang1_start = base + a1;
    double ang1_end = base - a1 + 2.0 * M_PI;
    double tx = c1x + r1 * cos(ang1_end), ty = c1y + r1 * sin(ang1_end);
    double bx = c1x + r1 * cos(ang1_start), by = c1y + r1 * sin(ang1_start);
    double ang2_top = atan2(ty - c2y, tx - c2x);
    double ang2_bot = atan2(by - c2y, bx - c2x);

    cairo_new_path(cr);
    cairo_arc(cr, c1x, c1y, r1, ang1_start, ang1_end);
    cairo_arc_negative(cr, c2x, c2y, r2, ang2_top, ang2_bot);
    cairo_close_path(cr);

    cairo_pattern_t *cgrad = cairo_pattern_create_linear(-0.45 * r, -0.65 * r, 0.45 * r, 0.25 * r);
    cairo_pattern_add_color_stop_rgba(cgrad, 0.0, 1.00, 0.945, 0.824, alpha);
    cairo_pattern_add_color_stop_rgba(cgrad, 0.48, t->accent[0], t->accent[1], t->accent[2], alpha);
    cairo_pattern_add_color_stop_rgba(cgrad, 1.0, 0.788, 0.588, 0.322, alpha);
    cairo_set_source(cr, cgrad);
    cairo_fill(cr);
    cairo_pattern_destroy(cgrad);

    /* Cradled luminous pearl orb */
    double ox = 0.16 * r, oy = -0.18 * r, orad = 0.115 * r;
    cairo_pattern_t *oglow = cairo_pattern_create_radial(ox, oy, 0.0, ox, oy, orad * 2.5);
    cairo_pattern_add_color_stop_rgba(oglow, 0.0, 1.0, 0.957, 0.859, 0.48 * alpha);
    cairo_pattern_add_color_stop_rgba(oglow, 1.0, 1.0, 0.957, 0.859, 0.0);
    cairo_set_source(cr, oglow);
    cairo_arc(cr, ox, oy, orad * 2.5, 0.0, 2.0 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(oglow);

    cairo_arc(cr, ox, oy, orad, 0.0, 2.0 * M_PI);
    cairo_set_source_rgba(cr, 1.0, 0.957, 0.859, alpha);
    cairo_fill(cr);

    /* Serene horizon line + 2 reflection ripples */
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    const double ry[3] = {0.34, 0.54, 0.72};
    const double rw[3] = {0.82, 0.58, 0.35};
    const double rl[3] = {0.080, 0.064, 0.052};
    const double ra[3] = {0.96, 0.76, 0.50};
    for (int i = 0; i < 3; ++i) {
        double hw = rw[i] * r;
        double y = ry[i] * r;
        cairo_pattern_t *rgrad = cairo_pattern_create_linear(-hw, y, hw, y);
        cairo_pattern_add_color_stop_rgba(rgrad, 0.0, t->accent[0], t->accent[1], t->accent[2], 0.18 * ra[i] * alpha);
        cairo_pattern_add_color_stop_rgba(rgrad, 0.30, 0.97, 0.875, 0.69, 0.92 * ra[i] * alpha);
        cairo_pattern_add_color_stop_rgba(rgrad, 0.50, 1.00, 0.949, 0.839, ra[i] * alpha);
        cairo_pattern_add_color_stop_rgba(rgrad, 0.70, 0.97, 0.875, 0.69, 0.92 * ra[i] * alpha);
        cairo_pattern_add_color_stop_rgba(rgrad, 1.0, t->accent[0], t->accent[1], t->accent[2], 0.18 * ra[i] * alpha);
        cairo_set_source(cr, rgrad);
        hud_line(cr, -hw, y, hw, y, fmax(1.0, rl[i] * r));
        cairo_pattern_destroy(rgrad);
    }

    cairo_restore(cr);
}

void hud_upload_cairo_surface(FunHUD *hud) {
    cairo_surface_flush(hud->surface);
    const uint8_t *src = cairo_image_surface_get_data(hud->surface);
    /* Native ARGB32 maps directly to BGRA with reversed 8-bit fields. */
    glBindTexture(GL_TEXTURE_2D, hud->overlay_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, hud->surf_w, hud->surf_h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, src);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void hud_add_hit(FunHUD *hud, float x, float y, float w, float h, int kind, int arg) {
    if (hud->hit_count >= 256) return;
    hud->hits[hud->hit_count++] = (RectHit){x, y, w, h, kind, arg};
}

#ifndef LULL_ENGINE_LIB
int fun_hud_handle_event(FunHUD *hud, const SDL_Event *ev, FunWorldCatalog *cat, int current_world,
                         FunStudioControls *ctrl, bool *out_controls_changed) {
    if (!hud || !ev) return -1;
    if (out_controls_changed) *out_controls_changed = false;
    FunWorldMeta *wm = (cat && current_world >= 0 && current_world < cat->count) ? &cat->items[current_world] : NULL;

    /* Dismiss first-run editorial hint early on any key or click */
    if ((ev->type == SDL_KEYDOWN || ev->type == SDL_MOUSEBUTTONDOWN) && hud->first_run_hint_timer > 0.0f) {
        hud->first_run_hint_timer = 0.0f;
        hud->dirty = true;
    }

    /* Interactive First-Run Welcome Tour */
    if (hud->tour_open && ctrl) {
        if (ev->type == SDL_KEYDOWN) {
            SDL_Keycode sym = ev->key.keysym.sym;
            if (sym == SDLK_ESCAPE) {
                ctrl->onboarding_completed = true;
                ctrl->pending_onboarding_save = true;
                fun_hud_set_tour_open(hud, false);
                if (out_controls_changed) *out_controls_changed = true;
            } else if (sym == SDLK_RIGHT || sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE) {
                if (hud->tour_step < 3) {
                    hud->tour_step++;
                    hud->dirty = true;
                } else {
                    ctrl->onboarding_completed = true;
                    ctrl->pending_onboarding_save = true;
                    fun_hud_set_tour_open(hud, false);
                    fun_hud_set_gallery_open(hud, true);
                    if (out_controls_changed) *out_controls_changed = true;
                }
            } else if (sym == SDLK_LEFT || sym == SDLK_BACKSPACE) {
                if (hud->tour_step > 0) {
                    hud->tour_step--;
                    hud->dirty = true;
                }
            }
            return -1;
        }
        if (ev->type == SDL_MOUSEBUTTONDOWN && ev->button.button == SDL_BUTTON_LEFT) {
            hud->mouse_x = (float)ev->button.x;
            hud->mouse_y = (float)ev->button.y;
            for (int i = hud->hit_count - 1; i >= 0; --i) {
                RectHit *h = &hud->hits[i];
                if (!hud_hovered(hud, h->x, h->y, h->w, h->h)) continue;
                hud->dirty = true;
                switch (h->kind) {
                    case HIT_TOUR_SKIP:
                        ctrl->onboarding_completed = true;
                        ctrl->pending_onboarding_save = true;
                        fun_hud_set_tour_open(hud, false);
                        if (out_controls_changed) *out_controls_changed = true;
                        return -1;
                    case HIT_TOUR_BACK:
                        if (hud->tour_step > 0) hud->tour_step--;
                        return -1;
                    case HIT_TOUR_NEXT:
                        if (hud->tour_step < 3) {
                            hud->tour_step++;
                        } else {
                            ctrl->onboarding_completed = true;
                            ctrl->pending_onboarding_save = true;
                            fun_hud_set_tour_open(hud, false);
                            fun_hud_set_gallery_open(hud, true);
                            if (out_controls_changed) *out_controls_changed = true;
                        }
                        return -1;
                    case HIT_TOUR_DOT:
                        if (h->arg >= 0 && h->arg <= 3) hud->tour_step = h->arg;
                        return -1;
                    case HIT_TOUR_PLAYLIST:
                        hud_select_playlist(ctrl, h->arg);
                        if (out_controls_changed) *out_controls_changed = true;
                        return -1;
                    case HIT_TOUR_ROTATE:
                        ctrl->rotate_minutes = (float)h->arg;
                        if (out_controls_changed) *out_controls_changed = true;
                        return -1;
                    case HIT_TOUR_IDLE_TOGGLE:
                        ctrl->idle_enabled = !ctrl->idle_enabled;
                        ctrl->pending_idle_save = true;
                        if (out_controls_changed) *out_controls_changed = true;
                        return -1;
                    case HIT_TOUR_IDLE_DELAY:
                        ctrl->idle_minutes = (float)h->arg;
                        ctrl->idle_enabled = true;
                        ctrl->pending_idle_save = true;
                        if (out_controls_changed) *out_controls_changed = true;
                        return -1;
                    case HIT_TOUR_SOUND_TOGGLE:
                        ctrl->sound_enabled = !ctrl->sound_enabled;
                        if (ctrl->sound_auto && wm) ctrl->sound_preset = wm->sound_preset;
                        if (out_controls_changed) *out_controls_changed = true;
                        return -1;
                    case HIT_TOUR_BACKDROP:
                        return -1;
                    default:
                        break;
                }
            }
            return -1;
        }
    }

    /* Keyboard Shortcuts Help Overlay ('?' / F1) */
    if (hud->help_open) {
        if (ev->type == SDL_KEYDOWN) {
            SDL_Keycode sym = ev->key.keysym.sym;
            if (sym == SDLK_ESCAPE || sym == SDLK_q || sym == SDLK_F1 ||
                sym == SDLK_QUESTION || (sym == SDLK_SLASH && (ev->key.keysym.mod & KMOD_SHIFT))) {
                fun_hud_set_help_open(hud, false);
            }
            return -1;
        }
        if (ev->type == SDL_MOUSEBUTTONDOWN && ev->button.button == SDL_BUTTON_LEFT) {
            hud->mouse_x = (float)ev->button.x;
            hud->mouse_y = (float)ev->button.y;
            for (int i = hud->hit_count - 1; i >= 0; --i) {
                RectHit *h = &hud->hits[i];
                if (h->kind == HIT_HELP_CLOSE && hud_hovered(hud, h->x, h->y, h->w, h->h)) {
                    fun_hud_set_help_open(hud, false);
                    return -1;
                }
                if (h->kind == HIT_HELP_BACKDROP && hud_hovered(hud, h->x, h->y, h->w, h->h)) {
                    return -1;
                }
            }
            fun_hud_set_help_open(hud, false);
            return -1;
        }
    }

    /* Command Palette keyboard & text input */
    if (hud->palette_open) {
        if (ev->type == SDL_TEXTINPUT) {
            const char *txt = ev->text.text;
            size_t len = strlen(hud->palette_query);
            for (const char *c = txt; *c && len + 1 < sizeof(hud->palette_query); ++c) {
                if ((unsigned char)*c >= 32 && (unsigned char)*c < 127) {
                    if (len == 0 && *c == '/') continue; /* skip initial trigger slash */
                    hud->palette_query[len++] = *c;
                }
            }
            hud->palette_query[len] = '\0';
            hud->palette_sel = 0;
            hud_build_palette_matches(hud, cat);
            hud->dirty = true;
            return -1;
        }
        if (ev->type == SDL_KEYDOWN) {
            SDL_Keycode sym = ev->key.keysym.sym;
            if (sym == SDLK_ESCAPE) {
                fun_hud_set_palette_open(hud, false);
                return -1;
            } else if (sym == SDLK_BACKSPACE) {
                size_t len = strlen(hud->palette_query);
                if (len > 0) {
                    hud->palette_query[len - 1] = '\0';
                    hud->palette_sel = 0;
                    hud_build_palette_matches(hud, cat);
                    hud->dirty = true;
                }
                return -1;
            } else if (sym == SDLK_DOWN) {
                if (hud->palette_match_count > 0) {
                    hud->palette_sel = (hud->palette_sel + 1) % hud->palette_match_count;
                    hud->dirty = true;
                }
                return -1;
            } else if (sym == SDLK_UP) {
                if (hud->palette_match_count > 0) {
                    hud->palette_sel = (hud->palette_sel - 1 + hud->palette_match_count) % hud->palette_match_count;
                    hud->dirty = true;
                }
                return -1;
            } else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER) {
                hud_build_palette_matches(hud, cat);
                if (hud->palette_match_count > 0 && hud->palette_sel < hud->palette_match_count) {
                    int mk = hud->palette_match_kind[hud->palette_sel];
                    int ma = hud->palette_match_arg[hud->palette_sel];
                    if (mk == 0) {
                        fun_hud_set_palette_open(hud, false);
                        return ma;
                    } else {
                        return hud_execute_palette_action(hud, ma, cat, ctrl, wm, out_controls_changed);
                    }
                }
                return -1;
            }
        }
    }

    Navigation *n = &hud->nav;
    if (hud->gallery_open && ev->type == SDL_KEYDOWN) {
        if (n->dragging_bar || hud->dragging_slider >= 0) return -1;
        SDL_Keycode sym = ev->key.keysym.sym;
        bool shift = (ev->key.keysym.mod & KMOD_SHIFT) != 0;
        if (ev->key.repeat && (sym == SDLK_RETURN || sym == SDLK_KP_ENTER || sym == SDLK_SPACE))
            return -1;
        if (sym == SDLK_TAB) {
            fun_hud_handle_tab(hud, shift);
            return -1;
        }
        hud->keyboard_active = true;
        hud->dirty = true;
        if (hud->width < 1020) {
            if (hud->compact_pane == 1) hud->focus_zone = ZONE_INSPECTOR;
            else if (hud->focus_zone == ZONE_INSPECTOR) hud->focus_zone = ZONE_GRID;
        }
        if (hud->focus_zone == ZONE_CHIPS || hud->focus_zone == ZONE_GRID) {
            int picked = hud_gallery_key(hud, sym, cat, out_controls_changed);
            return picked;
        }
        bool changed = hud_inspector_key(hud, sym, ctrl, wm, cat);
        if (out_controls_changed) *out_controls_changed = changed;
        return -1;
    }
    if (ev->type == SDL_MOUSEMOTION) {
        hud->mouse_x = (float)ev->motion.x;
        hud->mouse_y = (float)ev->motion.y;
        hud->chrome_idle_sec = 0.0f;
        if (hud->keyboard_active) {
            hud->keyboard_active = false;
            hud->dirty = true;
        }
        int hover_idx = -1;
        for (int i = 0; i < hud->hit_count; ++i) {
            RectHit *h = &hud->hits[i];
            if (hud->mouse_x >= h->x && hud->mouse_x <= h->x + h->w &&
                hud->mouse_y >= h->y && hud->mouse_y <= h->y + h->h) {
                hover_idx = i;
                break;
            }
        }
        if (hud->gallery_open) {
            int index = hud_target_at(hud);
            if (index >= 0) hover_idx = 256 + index;
            if (n->dragging_bar) hud_drag_bar(hud);
        }
        if (hover_idx != hud->last_hover_idx) {
            hud->last_hover_idx = hover_idx;
            hud->dirty = true;
        }
        if (hud->dragging_slider == SLIDER_LAB_SPLIT) {
            if (ctrl->lab_open && !ctrl->zen_mode && !hud->gallery_open && !hud->palette_open) {
                bool changed = hud_drag_lab_slider(hud, ctrl, hud->mouse_x);
                if (out_controls_changed) *out_controls_changed = changed;
            } else {
                hud->dragging_slider = -1;
            }
        } else if (hud->gallery_open && hud->dragging_slider >= 0) {
            for (int i = 0; i < n->count; ++i) {
                Target *t = &n->items[i];
                if (t->action == TUNE && t->arg == hud->dragging_slider) {
                    hud_apply_slider(t->arg, (hud->mouse_x - t->x) / fmaxf(t->w, 1), ctrl, wm);
                    if (out_controls_changed) *out_controls_changed = true;
                    hud->dirty = true;
                    break;
                }
            }
        }
        return -1;
    }
    if (ev->type == SDL_MOUSEBUTTONUP && ev->button.button == SDL_BUTTON_LEFT) {
        if (hud->dragging_slider >= 0 || n->dragging_bar) hud->dirty = true;
        n->dragging_bar = false;
        hud->dragging_slider = -1;
        return -1;
    }

    if (hud->gallery_open && ev->type == SDL_MOUSEWHEEL) {
        if (hud->dragging_slider >= 0 || n->dragging_bar) return -1;
        float delta = ev->wheel.y;
#if SDL_VERSION_ATLEAST(2, 0, 18)
        if (ev->wheel.preciseY) delta = ev->wheel.preciseY;
#endif
        float step = -delta * 84 * hud->scale * (ev->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
        bool scroll_insp = (hud->width < 1020)
            ? (hud->compact_pane == 1)
            : hud_hovered(hud, hud->insp_box_x, hud->insp_box_y, hud->insp_box_w, hud->insp_box_h);
        if (scroll_insp) {
            n->focus = -1;
            hud->insp_scroll_target = fminf(n->extent, fmaxf(0, hud->insp_scroll_target + step));
        } else {
            hud->scroll_target += step;
            if (hud->scroll_target < 0.0f) hud->scroll_target = 0.0f;
        }
        hud->dirty = true;
        return -1;
    }
    if (ev->type == SDL_MOUSEBUTTONDOWN && ev->button.button == SDL_BUTTON_LEFT) {
        float mx = (float)ev->button.x;
        float my = (float)ev->button.y;
        hud->chrome_idle_sec = 0.0f;

        hud->mouse_x = mx;
        hud->mouse_y = my;
        if (!hud->gallery_open && !hud->palette_open && !ctrl->zen_mode) {
            bool inside_placard = false;
            for (int i = hud->hit_count - 1; i >= 0; --i) {
                const RectHit *h = &hud->hits[i];
                if (!hud_hovered(hud, h->x, h->y, h->w, h->h)) continue;
                if (ctrl->placard_open && h->kind == HIT_PLACARD_CLOSE) break;
                if (ctrl->placard_open && h->kind == HIT_PLACARD) {
                    inside_placard = true;
                    break;
                }
                if (!ctrl->lab_open) continue;
                bool changed = false;
                switch (h->kind) {
                    case HIT_LAB: return -1;
                    case HIT_LAB_CLOSE:
                        ctrl->lab_open = false;
                        hud->dragging_slider = -1;
                        break;
                    case HIT_LAB_ACTION:
                        changed = hud_activate(hud, (Target){.action = h->arg}, ctrl, wm, cat);
                        break;
                    case HIT_LAB_SLIDER:
                        hud->dragging_slider = SLIDER_LAB_SPLIT;
                        changed = hud_drag_lab_slider(hud, ctrl, mx);
                        break;
                    default: continue;
                }
                hud->dirty = true;
                if (out_controls_changed) *out_controls_changed = changed;
                return -1;
            }
            if (ctrl->placard_open) {
                if (!inside_placard) ctrl->placard_open = false;
                hud->dirty = true;
                return -1;
            }
        }

        if (hud->gallery_open) {
            n->focus = -1;
            if (n->extent > 0 && fabsf(mx - n->bar_x) < 10 * hud->scale && my >= n->top && my < n->bottom) {
                n->dragging_bar = true;
                n->grab = my >= n->thumb_y && my < n->thumb_y + n->thumb_h ? my - n->thumb_y : n->thumb_h / 2;
                hud_drag_bar(hud);
                return -1;
            }
            int index = hud_target_at(hud);
            if (index >= 0) {
                Target t = n->items[index];
                bool changed = true;
                if (t.action == TUNE) {
                    hud->dragging_slider = t.arg;
                    hud_apply_slider(t.arg, (mx - t.x) / fmaxf(t.w, 1), ctrl, wm);
                } else {
                    changed = hud_activate(hud, t, ctrl, wm, cat);
                }
                hud->dirty = true;
                if (out_controls_changed) *out_controls_changed = changed;
                return -1;
            }
        }
        for (int i = 0; i < hud->hit_count; ++i) {
            RectHit *h = &hud->hits[i];
            if (mx >= h->x && mx <= h->x + h->w && my >= h->y && my <= h->y + h->h) {
                hud->dirty = true;
                if (h->kind == 0) {
                    hud->active_category = h->arg;
                    hud->focused_chip = h->arg;
                    hud->focused_grid_pos = 0;
                    hud->scroll_y = hud->scroll_target = 0.0f;
                } else if (h->kind == 1) {
                    return h->arg;
                } else if (h->kind == 10) {
                    fun_sys_media_command("previous", hud->last_media_player);
                } else if (h->kind == 11) {
                    fun_sys_media_command("play-pause", hud->last_media_player);
                } else if (h->kind == 12) {
                    fun_sys_media_command("next", hud->last_media_player);
                } else if (h->kind == 13) {
                    ctrl->zen_mode = !ctrl->zen_mode;
                    if (out_controls_changed) *out_controls_changed = true;
                } else if (h->kind == 14) {
                    hud->compact_pane = 0;
                    fun_hud_set_gallery_open(hud, true);
                } else if (h->kind == HIT_OPEN_SETTINGS) {
                    hud->compact_pane = 1;
                    fun_hud_set_inspector_tab(hud, 2);
                    fun_hud_set_gallery_open(hud, true);
                } else if (h->kind == HIT_HELP_OPEN) {
                    fun_hud_set_help_open(hud, !hud->help_open);
                } else if (h->kind == HIT_COMPACT_PANE && hud->gallery_open) {
                    hud->compact_pane = h->arg ? 1 : 0;
                    hud->focus_zone = hud->compact_pane ? ZONE_INSPECTOR : ZONE_GRID;
                    hud->nav.focus = -1;
                    hud->dragging_slider = -1;
                } else if (h->kind == 15 && hud->gallery_open) {
                    fun_hud_set_inspector_tab(hud, h->arg);
                } else if (h->kind == 16 && hud->gallery_open) {
                    fun_hud_set_gallery_open(hud, false);
                } else if (h->kind == 17) {
                    if (cat && h->arg >= 0 && h->arg < cat->count) {
                        cat->items[h->arg].favorite = !cat->items[h->arg].favorite;
                        if (out_controls_changed) *out_controls_changed = true;
                    }
                } else if (h->kind == 18 && hud->gallery_open && n->list) {
                    hud_leave_list(hud);
                } else if (h->kind == 29) {
                    fun_hud_set_palette_open(hud, true);
                } else if (h->kind == 30) {
                    int idx = h->arg;
                    if (idx >= 0 && idx < hud->palette_match_count) {
                        if (hud->palette_match_kind[idx] == 0) {
                            int wi = hud->palette_match_arg[idx];
                            fun_hud_set_palette_open(hud, false);
                            return wi;
                        } else {
                            return hud_execute_palette_action(hud, hud->palette_match_arg[idx], cat, ctrl, wm, out_controls_changed);
                        }
                    }
                } else if (h->kind == HIT_EMPTY_CURATED) {
                    hud->active_category = 1;
                    hud->focused_chip = 1;
                    hud->focused_grid_pos = 0;
                    hud->scroll_y = hud->scroll_target = 0.0f;
                } else if (h->kind == HIT_EMPTY_FAV_CURRENT) {
                    if (cat && h->arg >= 0 && h->arg < cat->count) {
                        cat->items[h->arg].favorite = true;
                        if (out_controls_changed) *out_controls_changed = true;
                    }
                } else if (h->kind == HIT_EMPTY_SHOW_ALL) {
                    hud->active_category = 0;
                    hud->focused_chip = 0;
                    hud->focused_grid_pos = 0;
                    hud->scroll_y = hud->scroll_target = 0.0f;
                } else if (h->kind == HIT_PALETTE_CLEAR) {
                    hud->palette_query[0] = '\0';
                    hud->palette_sel = 0;
                    hud_build_palette_matches(hud, cat);
                } else if (h->kind == HIT_SNOOZE_RESUME) {
                    fun_sys_idle_caffeine(0);
                    fun_hud_show_notice(hud, "Auto-Idle Resumed", "Screensaver watcher is active again");
                }
                return -1;
            }
        }
        /* Click outside Command Palette closes it cleanly */
        if (hud->palette_open) {
            fun_hud_set_palette_open(hud, false);
            return -1;
        }
    }
    return -1;
}
#endif /* LULL_ENGINE_LIB */

void hud_ink(cairo_t *cr, const float col[4], double alpha) {
    cairo_set_source_rgba(cr, col[0], col[1], col[2], col[3] * alpha);
}

void hud_line(cairo_t *cr, double x, double y, double x2, double y2, double width) {
    cairo_set_line_width(cr, width);
    cairo_move_to(cr, x, y);
    cairo_line_to(cr, x2, y2);
    cairo_stroke(cr);
}

void hud_halo(cairo_t *cr, float x, float y, float radius, const float color[4], float alpha) {
    cairo_pattern_t *p = cairo_pattern_create_radial(x, y, 0, x, y, radius);
    cairo_pattern_add_color_stop_rgba(p, 0, color[0], color[1], color[2], alpha * color[3]);
    cairo_pattern_add_color_stop_rgba(p, 1, color[0], color[1], color[2], 0);
    cairo_set_source(cr, p);
    cairo_arc(cr, x, y, radius, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(p);
}

void hud_focus_ring(cairo_t *cr, float x, float y, float w, float h, float r, float s,
                    const float accent[4], float alpha) {
    if (alpha <= 0.01f) return;
    cairo_save(cr);
    /* Subtle champagne-gold outer glow */
    hud_rounded_rect_path(cr, x - 3.0f * s, y - 3.0f * s, w + 6.0f * s, h + 6.0f * s, r + 3.0f * s);
    cairo_set_source_rgba(cr, accent[0], accent[1], accent[2], 0.22 * alpha);
    cairo_set_line_width(cr, 4.5 * s);
    cairo_stroke(cr);
    /* Crisp 2.0px * s focus ring */
    hud_rounded_rect_path(cr, x - 1.5f * s, y - 1.5f * s, w + 3.0f * s, h + 3.0f * s, r + 1.5f * s);
    cairo_set_source_rgba(cr, accent[0], accent[1], accent[2], 0.96 * alpha);
    cairo_set_line_width(cr, fmaxf(1.5f, 2.0f * s));
    cairo_stroke(cr);
    cairo_restore(cr);
}

bool hud_hovered(const FunHUD *hud, float x, float y, float w, float h) {
    return hud->mouse_x >= x && hud->mouse_x < x + w && hud->mouse_y >= y && hud->mouse_y < y + h;
}

