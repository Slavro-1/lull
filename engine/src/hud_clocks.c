#include "hud_internal.h"

static FunClockStyle canonical_clock_style(FunClockStyle st) {
    switch (st) {
        case FUN_CLOCK_STYLE_EDITORIAL:  return FUN_CLOCK_STYLE_EDITORIAL;
        case FUN_CLOCK_STYLE_MODERN:     return FUN_CLOCK_STYLE_MODERN;
        case FUN_CLOCK_STYLE_ORBITAL:    return FUN_CLOCK_STYLE_ORBITAL;
        case FUN_CLOCK_STYLE_SEAL:       return FUN_CLOCK_STYLE_SEAL;
        case FUN_CLOCK_STYLE_MINIMAL:    return FUN_CLOCK_STYLE_MINIMAL;
        /* Graceful fallback mapping for retired legacy faces */
        case FUN_CLOCK_STYLE_APERTURE:   return FUN_CLOCK_STYLE_ORBITAL;
        case FUN_CLOCK_STYLE_MONUMENT:   return FUN_CLOCK_STYLE_EDITORIAL;
        case FUN_CLOCK_STYLE_GHOST:
        case FUN_CLOCK_STYLE_HORIZON:    return FUN_CLOCK_STYLE_MINIMAL;
        case FUN_CLOCK_STYLE_SPLIT_TILE:
        case FUN_CLOCK_STYLE_NIXIE:
        case FUN_CLOCK_STYLE_SWISS:
        case FUN_CLOCK_STYLE_CHRONO:     return FUN_CLOCK_STYLE_MODERN;
        case FUN_CLOCK_STYLE_SIGNATURE:
        default:                         return FUN_CLOCK_STYLE_SIGNATURE;
    }
}

const char *hud_clock_style_label(FunClockStyle st) {
    switch (canonical_clock_style(st)) {
        case FUN_CLOCK_STYLE_SIGNATURE:  return "Auto (Per World)";
        case FUN_CLOCK_STYLE_EDITORIAL:  return "Editorial";
        case FUN_CLOCK_STYLE_MODERN:     return "Modern";
        case FUN_CLOCK_STYLE_ORBITAL:    return "Orbital";
        case FUN_CLOCK_STYLE_SEAL:       return "Tategaki";
        case FUN_CLOCK_STYLE_MINIMAL:    return "Minimal";
        default:                         return "Auto";
    }
}

/* Resolve Auto (Per-World) bespoke timepiece face, corner anchor, harmonized accent & title.
   Six architectural/horological worlds carry true world-native (diegetic) clocks;
   the remaining 18 abstract, natural, and graphic worlds map to five curated fallback faces. */
void hud_resolve_signature_spec(const FunWorldMeta *wm, FunClockSpec *out) {
    FunClockSpec sp = {
        .style = FUN_CLOCK_STYLE_MINIMAL,
        .zone = wm ? wm->clock_zone : FUN_CLOCK_TOP_LEFT,
        .accent = {0.965f, 0.808f, 0.569f},
        .label = "Minimal"
    };
    if (wm) {
        const char *id = wm->id;
        /* Built-in / world-native diegetic clocks (overlay suppressed in Auto) */
        if (!strcmp(id, "hifi"))             sp = (FunClockSpec){FUN_CLOCK_STYLE_MODERN,    FUN_CLOCK_DIEGETIC,     {1.00f, 0.66f, 0.28f}, "Built-in Nixie"};
        else if (!strcmp(id, "rainroom"))    sp = (FunClockSpec){FUN_CLOCK_STYLE_EDITORIAL, FUN_CLOCK_DIEGETIC,     {0.98f, 0.76f, 0.44f}, "Built-in Desk Clock"};
        else if (!strcmp(id, "observatory")) sp = (FunClockSpec){FUN_CLOCK_STYLE_ORBITAL,   FUN_CLOCK_DIEGETIC,     {0.95f, 0.78f, 0.42f}, "Built-in Solar Dial"};
        else if (!strcmp(id, "alcove"))      sp = (FunClockSpec){FUN_CLOCK_STYLE_SEAL,      FUN_CLOCK_DIEGETIC,     {0.96f, 0.74f, 0.44f}, "Built-in Wall Clock"};
        else if (!strcmp(id, "cistern"))     sp = (FunClockSpec){FUN_CLOCK_STYLE_EDITORIAL, FUN_CLOCK_DIEGETIC,     {0.94f, 0.62f, 0.40f}, "Built-in Courtyard Dial"};
        else if (!strcmp(id, "greenhouse"))  sp = (FunClockSpec){FUN_CLOCK_STYLE_EDITORIAL, FUN_CLOCK_DIEGETIC,     {0.82f, 0.90f, 0.66f}, "Built-in Conservatory Clock"};
        /* Curated fallback overlays for abstract, natural, optical, and print worlds */
        else if (!strcmp(id, "carillon"))    sp = (FunClockSpec){FUN_CLOCK_STYLE_ORBITAL,   FUN_CLOCK_TOP_RIGHT,    {0.76f, 0.90f, 0.88f}, "Porcelain Orbital"};
        else if (!strcmp(id, "cydippe"))     sp = (FunClockSpec){FUN_CLOCK_STYLE_ORBITAL,   FUN_CLOCK_TOP_LEFT,     {0.58f, 0.92f, 0.98f}, "Abyssal Orbital"};
        else if (!strcmp(id, "iris"))        sp = (FunClockSpec){FUN_CLOCK_STYLE_ORBITAL,   FUN_CLOCK_TOP_LEFT,     {0.68f, 0.92f, 0.78f}, "Optical Orbital"};
        else if (!strcmp(id, "vesper"))      sp = (FunClockSpec){FUN_CLOCK_STYLE_ORBITAL,   FUN_CLOCK_TOP_LEFT,     {0.94f, 0.86f, 0.72f}, "Ring Orbital"};
        else if (!strcmp(id, "sumi"))        sp = (FunClockSpec){FUN_CLOCK_STYLE_SEAL,      FUN_CLOCK_TOP_RIGHT,    {0.78f, 0.22f, 0.17f}, "Vermilion Seal"};
        else if (!strcmp(id, "yukimi"))      sp = (FunClockSpec){FUN_CLOCK_STYLE_SEAL,      FUN_CLOCK_TOP_RIGHT,    {0.94f, 0.74f, 0.44f}, "Yukimi Seal"};
        else if (!strcmp(id, "calyx"))       sp = (FunClockSpec){FUN_CLOCK_STYLE_EDITORIAL, FUN_CLOCK_TOP_LEFT,     {0.98f, 0.76f, 0.40f}, "Orchard Editorial"};
        else if (!strcmp(id, "selvedge"))    sp = (FunClockSpec){FUN_CLOCK_STYLE_EDITORIAL, FUN_CLOCK_BOTTOM_LEFT,  {0.92f, 0.70f, 0.44f}, "Selvedge Editorial"};
        else if (!strcmp(id, "counterform")) sp = (FunClockSpec){FUN_CLOCK_STYLE_MODERN,    FUN_CLOCK_TOP_LEFT,     {0.86f, 0.28f, 0.20f}, "Counterform Modern"};
        else if (!strcmp(id, "coral"))       sp = (FunClockSpec){FUN_CLOCK_STYLE_MODERN,    FUN_CLOCK_TOP_LEFT,     {0.98f, 0.68f, 0.56f}, "Reef Modern"};
        else if (!strcmp(id, "ferro"))       sp = (FunClockSpec){FUN_CLOCK_STYLE_MODERN,    FUN_CLOCK_TOP_LEFT,     {0.95f, 0.74f, 0.46f}, "Bronze Modern"};
        else if (!strcmp(id, "prism"))       sp = (FunClockSpec){FUN_CLOCK_STYLE_MODERN,    FUN_CLOCK_TOP_LEFT,     {0.84f, 0.88f, 1.00f}, "Prismatic Modern"};
        else if (!strcmp(id, "chladni"))     sp = (FunClockSpec){FUN_CLOCK_STYLE_MINIMAL,   FUN_CLOCK_TOP_LEFT,     {0.96f, 0.82f, 0.48f}, "Slate Minimal"};
        else if (!strcmp(id, "mycelium"))    sp = (FunClockSpec){FUN_CLOCK_STYLE_MINIMAL,   FUN_CLOCK_TOP_LEFT,     {0.96f, 0.84f, 0.50f}, "Gilded Minimal"};
        else if (!strcmp(id, "pelagic"))     sp = (FunClockSpec){FUN_CLOCK_STYLE_MINIMAL,   FUN_CLOCK_TOP_LEFT,     {0.76f, 0.88f, 0.96f}, "Oceanic Minimal"};
        else if (!strcmp(id, "stratos"))     sp = (FunClockSpec){FUN_CLOCK_STYLE_MINIMAL,   FUN_CLOCK_TOP_LEFT,     {1.00f, 0.78f, 0.56f}, "Horizon Minimal"};
        else if (!strcmp(id, "aerostat"))    sp = (FunClockSpec){FUN_CLOCK_STYLE_MINIMAL,   FUN_CLOCK_TOP_LEFT,     {0.98f, 0.80f, 0.66f}, "Airlift Minimal"};
        else if (!strcmp(id, "aurora"))      sp = (FunClockSpec){FUN_CLOCK_STYLE_MINIMAL,   FUN_CLOCK_BOTTOM_RIGHT, {0.54f, 0.98f, 0.82f}, "Aurora Minimal"};
    }
    if (out) *out = sp;
}

static void resolve_signature_clock(const FunWorldMeta *wm, FunClockStyle *out_style, FunClockZone *out_zone) {
    FunClockSpec sp;
    hud_resolve_signature_spec(wm, &sp);
    if (out_style) *out_style = sp.style;
    if (out_zone) *out_zone = sp.zone;
}

FunClockStyle hud_resolve_clock_style(const FunStudioControls *ctrl, const FunWorldMeta *wm) {
    FunClockStyle st = canonical_clock_style(ctrl->clock_style);
    if (st == FUN_CLOCK_STYLE_SIGNATURE) {
        FunClockStyle resolved = FUN_CLOCK_STYLE_MINIMAL;
        resolve_signature_clock(wm, &resolved, NULL);
        return resolved;
    }
    return st;
}

FunClockZone hud_resolve_clock_zone(const FunStudioControls *ctrl, const FunWorldMeta *wm) {
    switch (ctrl->clock_pos) {
        case FUN_CLOCK_POS_TOP_LEFT:    return FUN_CLOCK_TOP_LEFT;
        case FUN_CLOCK_POS_CENTER:      return FUN_CLOCK_CENTER_TOP;
        case FUN_CLOCK_POS_TOP_RIGHT:   return FUN_CLOCK_TOP_RIGHT;
        case FUN_CLOCK_POS_BOTTOM_LEFT: return FUN_CLOCK_BOTTOM_LEFT;
        default: {
            FunClockZone zn = FUN_CLOCK_TOP_LEFT;
            if (ctrl->clock_mode != FUN_CLOCK_MODE_CLASSIC && wm && wm->clock_zone == FUN_CLOCK_DIEGETIC) {
                return FUN_CLOCK_DIEGETIC;
            }
            if (canonical_clock_style(ctrl->clock_style) == FUN_CLOCK_STYLE_SIGNATURE) {
                resolve_signature_clock(wm, NULL, &zn);
            } else if (wm) {
                zn = wm->clock_zone;
            }
            if (zn == FUN_CLOCK_DIEGETIC) zn = FUN_CLOCK_TOP_LEFT;
            return zn;
        }
    }
}

static double snap_rule(double coord, double stroke_px) {
    int iw = (int)fmax(1.0, round(stroke_px));
    return (iw & 1) ? (floor(coord) + 0.5) : round(coord);
}

static float measure_pango_width(cairo_t *cr, const char *font_str, const char *text) {
    if (!text || !*text) return 0.0f;
    PangoLayout *ly = pango_cairo_create_layout(cr);
    PangoFontDescription *fd = pango_font_description_from_string(font_str);
    pango_layout_set_font_description(ly, fd);
    pango_font_description_free(fd);
    pango_layout_set_text(ly, text, -1);
    int pw = 0;
    pango_layout_get_pixel_size(ly, &pw, NULL);
    g_object_unref(ly);
    return (float)pw;
}

static void draw_feathered_scrim(cairo_t *cr, float cx, float cy, float rx, float ry,
                                 float dk, float a, bool low_contrast) {
    float strength = low_contrast ? 0.32f : 0.16f;
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_scale(cr, 1.0, fmaxf(0.35f, ry / fmaxf(rx, 1.0f)));
    cairo_pattern_t *hp = cairo_pattern_create_radial(0, 0, 0, 0, 0, rx);
    if (dk > 0.5f) {
        cairo_pattern_add_color_stop_rgba(hp, 0.0, 0.99, 0.975, 0.945, strength * dk * a);
        cairo_pattern_add_color_stop_rgba(hp, 0.55, 0.99, 0.975, 0.945, strength * 0.38f * dk * a);
        cairo_pattern_add_color_stop_rgba(hp, 1.0, 0.99, 0.975, 0.945, 0.0);
    } else {
        cairo_pattern_add_color_stop_rgba(hp, 0.0, 0.010, 0.014, 0.024, strength * (1.0f - dk) * a);
        cairo_pattern_add_color_stop_rgba(hp, 0.55, 0.010, 0.014, 0.024, strength * 0.42f * (1.0f - dk) * a);
        cairo_pattern_add_color_stop_rgba(hp, 1.0, 0.010, 0.014, 0.024, 0.0);
    }
    cairo_set_source(cr, hp);
    cairo_arc(cr, 0, 0, rx, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(hp);
    cairo_restore(cr);
}

static float clamp_f(float v, float lo, float hi) {
    if (hi < lo) return lo;
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Render one of the five curated horological & editorial fallback faces
   (Orbital, Tategaki Seal, Editorial, Modern, Minimal) with crisp tabular
   numerals, device-pixel snapped rules, and luminance-adaptive ink. */
void hud_clock_hud(FunHUD *hud, const FunStudioControls *ctrl, const FunLiveState *sys,
                   const FunWorldMeta *wm, FunClockZone zone, float alpha) {
    cairo_t *cr = hud->cr;
    const FunUITheme *t = &hud->theme;
    float s = hud->scale;
    float ds = fminf((float)hud->width / 1440.0f, (float)hud->height / 810.0f);
    if (ds < 0.78f) ds = 0.78f;
    float pres = ctrl->clock_subtle ? 0.64f : 1.0f;
    float a = alpha * pres;

    FunClockStyle style = hud_resolve_clock_style(ctrl, wm);
    bool right  = (zone == FUN_CLOCK_TOP_RIGHT || zone == FUN_CLOCK_BOTTOM_RIGHT);
    bool bottom = (zone == FUN_CLOCK_BOTTOM_LEFT || zone == FUN_CLOCK_BOTTOM_RIGHT);
    bool center = (zone == FUN_CLOCK_CENTER_TOP);

    int disp_hr = sys->hour;
    const char *ampm = "";
    if (!ctrl->clock_24h) {
        ampm = (disp_hr >= 12) ? " PM" : " AM";
        disp_hr = disp_hr % 12;
        if (disp_hr == 0) disp_hr = 12;
    }

    time_t now = time(NULL);
    struct tm lt;
    localtime_r(&now, &lt);
    char day_short[48], day_long[80], date_line[160], font[96];
    strftime(day_short, sizeof day_short, "%a %d", &lt);
    strftime(day_long, sizeof day_long, (style == FUN_CLOCK_STYLE_MINIMAL || style == FUN_CLOCK_STYLE_SEAL)
             ? "%a, %b %d" : "%A, %B %d", &lt);
    if (ctrl->show_weather && sys->weather_valid) {
        snprintf(date_line, sizeof date_line, "%s  ·  %.0f°C %s", day_long, sys->weather_temp_c, sys->weather_label);
    } else {
        snprintf(date_line, sizeof date_line, "%s", day_long);
    }

    float dk = hud->clock_dark_ink;
    float c_ink[4] = {
        t->text_primary[0] * (1.0f - dk) + 0.082f * dk,
        t->text_primary[1] * (1.0f - dk) + 0.092f * dk,
        t->text_primary[2] * (1.0f - dk) + 0.125f * dk,
        t->text_primary[3],
    };
    FunClockSpec spec;
    hud_resolve_signature_spec(wm, &spec);
    float acc_r = (canonical_clock_style(ctrl->clock_style) == FUN_CLOCK_STYLE_SIGNATURE) ? spec.accent[0] : t->accent[0];
    float acc_g = (canonical_clock_style(ctrl->clock_style) == FUN_CLOCK_STYLE_SIGNATURE) ? spec.accent[1] : t->accent[1];
    float acc_b = (canonical_clock_style(ctrl->clock_style) == FUN_CLOCK_STYLE_SIGNATURE) ? spec.accent[2] : t->accent[2];
    float c_rule[4] = {
        acc_r * (1.0f - dk) + (acc_r * 0.62f) * dk,
        acc_g * (1.0f - dk) + (acc_g * 0.52f) * dk,
        acc_b * (1.0f - dk) + (acc_b * 0.48f) * dk,
        1.0f,
    };
    float safe_margin = fmaxf(28.0f * s, 0.032f * fminf((float)hud->width, (float)hud->height));
    float mx_pad = fmaxf(safe_margin, hud->width * 0.042f);
    float my_pad = fmaxf(safe_margin, hud->height * 0.044f);
    bool lc = hud->clock_low_contrast;

    /* ── 1. ORBITAL (Refined 280° Horological Hairline Arc + Sweeping Second Bead) ── */
    if (style == FUN_CLOCK_STYLE_ORBITAL) {
        float box = 160.0f * ds;
        float bx = (center ? (hud->width - box) * 0.5f : right ? hud->width - mx_pad - box : mx_pad) + sys->burnin_dx;
        float by = (bottom ? hud->height - my_pad - box : my_pad) + sys->burnin_dy;
        bx = clamp_f(bx, safe_margin, (float)hud->width - safe_margin - box);
        by = clamp_f(by, safe_margin, (float)hud->height - safe_margin - box);
        float cx = bx + box * 0.5f, cy = by + box * 0.5f, rad = 68.0f * ds;

        draw_feathered_scrim(cr, cx, cy, rad * 1.36f, rad * 1.36f, dk, a, lc);

        double open_half = 38.0 * (M_PI / 180.0);
        double a0 = M_PI * 0.5 + open_half;
        double a1 = M_PI * 0.5 + 2.0 * M_PI - open_half;
        double sw = fmax(1.0, round(1.1 * ds));
        cairo_set_line_width(cr, sw);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        hud_ink(cr, c_ink, 0.34 * a);
        cairo_arc(cr, cx, cy, rad, a0, a1);
        cairo_stroke(cr);

        /* Crisp 12-o'clock cardinal hairline index */
        hud_ink(cr, c_rule, 0.80 * a);
        hud_line(cr, snap_rule(cx, sw), cy - rad - 3.0 * ds, snap_rule(cx, sw), cy - rad + 4.5 * ds, sw);

        /* Continuous sweeping second bead */
        double sec_ang = -M_PI * 0.5 + (hud->orbital_sec / 60.0) * 2.0 * M_PI;
        double dx = cx + cos(sec_ang) * rad;
        double dy = cy + sin(sec_ang) * rad;
        hud_halo(cr, (float)dx, (float)dy, 8.5f * ds, c_rule, 0.42f * a);
        cairo_arc(cr, dx, dy, 2.55 * ds, 0, 2 * M_PI);
        hud_ink(cr, c_rule, 0.96 * a);
        cairo_fill(cr);

        char tbuf[24];
        snprintf(tbuf, sizeof tbuf, "%02d:%02d", disp_hr, sys->minute);
        snprintf(font, sizeof font, "%s Light %.1fpx", t->font_display, 35.0f * ds);
        PangoLayout *ly = pango_cairo_create_layout(cr);
        PangoFontDescription *fd = pango_font_description_from_string(font);
        pango_layout_set_font_description(ly, fd);
        pango_font_description_free(fd);
        pango_layout_set_text(ly, tbuf, -1);
        PangoAttrList *al = pango_attr_list_new();
        pango_attr_list_insert(al, pango_attr_font_features_new("tnum=1,lnum=1"));
        pango_attr_list_insert(al, pango_attr_letter_spacing_new((int)(PANGO_SCALE * -0.5 * ds)));
        pango_layout_set_attributes(ly, al);
        pango_attr_list_unref(al);
        PangoRectangle ib;
        pango_layout_get_pixel_extents(ly, &ib, NULL);
        double tx = floor(cx - ib.width * 0.5 - ib.x + 0.5);
        double ty = floor(cy - ib.height * 0.5 - ib.y - 3.5 * ds + 0.5);
        hud_ink(cr, c_ink, 0.98 * a);
        cairo_move_to(cr, tx, ty);
        pango_cairo_show_layout(cr, ly);
        g_object_unref(ly);

        char obuf[64];
        if (!ctrl->clock_24h) snprintf(obuf, sizeof obuf, "%s ·%s", day_short, ampm);
        else snprintf(obuf, sizeof obuf, "%s", day_short);
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_mono, fmaxf(11.0f, 11.5f * ds));
        hud_draw_pango_text(cr, font, obuf, bx, cy + rad - 13.0f * ds, box, PANGO_ALIGN_CENTER, c_ink, 0.80 * a, false);
        return;
    }

    /* ── 2. TATEGAKI SEAL (Vertical Japanese Serif Stack + Vermilion/Gold Hanko Rule) ── */
    if (style == FUN_CLOCK_STYLE_SEAL) {
        char date_font[96];
        snprintf(date_font, sizeof date_font, "%s Medium %.1fpx", t->font_display, fmaxf(12.0f, 12.8f * ds));
        float date_w = measure_pango_width(cr, date_font, day_long);
        float bw = 112.0f * ds, bh = 152.0f * ds;
        float total_w = fmaxf(bw, date_w + 8.0f * ds);
        float bx = (center ? (hud->width - bw) * 0.5f : right ? hud->width - mx_pad - bw : mx_pad) + sys->burnin_dx;
        float by = (bottom ? hud->height - my_pad - bh : my_pad) + sys->burnin_dy;
        bx = clamp_f(bx, safe_margin, (float)hud->width - safe_margin - bw);
        by = clamp_f(by, safe_margin, (float)hud->height - safe_margin - bh);

        float c_seal[4] = {
            c_rule[0] * (1.0f - dk) + 0.74f * dk,
            c_rule[1] * (1.0f - dk) + 0.21f * dk,
            c_rule[2] * (1.0f - dk) + 0.16f * dk,
            1.0f,
        };

        draw_feathered_scrim(cr, bx + bw * 0.45f, by + bh * 0.48f, fmaxf(92.0f * ds, total_w * 0.62f),
                             94.0f * ds, dk, a, lc);

        char hh[8], mm[8];
        snprintf(hh, sizeof hh, "%02d", disp_hr);
        snprintf(mm, sizeof mm, "%02d", sys->minute);
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_serif, 54.0f * ds);

        double right_edge = bx + 72.0 * ds;
        for (int row = 0; row < 2; ++row) {
            PangoLayout *ly = pango_cairo_create_layout(cr);
            PangoFontDescription *fd = pango_font_description_from_string(font);
            pango_layout_set_font_description(ly, fd);
            pango_font_description_free(fd);
            pango_layout_set_text(ly, row ? mm : hh, -1);
            PangoAttrList *al = pango_attr_list_new();
            pango_attr_list_insert(al, pango_attr_font_features_new("tnum=1,lnum=1"));
            pango_layout_set_attributes(ly, al);
            pango_attr_list_unref(al);
            PangoRectangle ib;
            pango_layout_get_pixel_extents(ly, &ib, NULL);
            double tx = floor(right_edge - ib.width - ib.x + 0.5);
            double ty = floor(by + (row ? 68.0 : 12.0) * ds - ib.y + 0.5);
            hud_ink(cr, c_ink, (row ? 0.94 : 0.99) * a);
            cairo_move_to(cr, tx, ty);
            pango_cairo_show_layout(cr, ly);
            g_object_unref(ly);
        }

        double sw = fmax(1.0, round(1.2 * ds));
        double rx = snap_rule(bx + 86.0 * ds, sw);
        hud_ink(cr, c_seal, 0.90 * a);
        hud_line(cr, rx, floor(by + 16.0 * ds), rx, floor(by + 116.0 * ds), sw);

        double dot = fmax(3.5, round(4.0 * ds));
        cairo_rectangle(cr, floor(rx - dot * 0.5), floor(by + 122.0 * ds), dot, dot);
        hud_ink(cr, c_seal, 0.94 * a);
        cairo_fill(cr);

        float dx0 = right ? clamp_f(bx + bw - total_w, safe_margin, (float)hud->width - safe_margin - total_w)
                          : clamp_f(bx, safe_margin, (float)hud->width - safe_margin - total_w);
        hud_draw_pango_text(cr, date_font, day_long, dx0, by + 132.0f * ds, total_w,
                            right ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT, c_ink, 0.84 * a, false);
        return;
    }

    /* ── 3..5. CURATED TYPOGRAPHIC FACES (Editorial Serif, Modern Sans, Minimal Whisper) ── */
    bool editorial = (style == FUN_CLOCK_STYLE_EDITORIAL);
    bool minimal   = (style == FUN_CLOCK_STYLE_MINIMAL);

    char time_text[40];
    if (!ctrl->clock_24h) {
        snprintf(time_text, sizeof time_text, "%d:%02d%s", disp_hr, sys->minute, ampm);
    } else {
        snprintf(time_text, sizeof time_text, "%02d:%02d", disp_hr, sys->minute);
    }

    float width = (minimal ? 320.0f : 420.0f) * s;
    float anchor = (center ? hud->width * 0.5f : right ? hud->width - mx_pad : mx_pad) + sys->burnin_dx;
    float top = (bottom ? hud->height - (minimal ? 92.0f : 148.0f) * s : my_pad) + sys->burnin_dy;

    float main_ink_w = 0.0f;
    float main_x = anchor;
    float main_bottom_y = top;

    for (int row = 0; row < 2; row++) {
        const char *family = (editorial && !row) ? t->font_serif : t->font_display;
        const char *weight = row ? "Medium"
                           : minimal ? "Regular"
                           : "Light";
        float size = row ? (minimal ? 12.5f : 14.5f)
                   : minimal ? 38.0f
                   : editorial ? 86.0f : 82.0f;

        snprintf(font, sizeof font, "%s %s %.1fpx", family, weight, fmaxf(12.0f, size * s));
        PangoLayout *layout = pango_cairo_create_layout(cr);
        PangoFontDescription *desc = pango_font_description_from_string(font);
        pango_layout_set_font_description(layout, desc);
        pango_font_description_free(desc);
        pango_layout_set_text(layout, row ? date_line : time_text, -1);
        pango_layout_set_width(layout, (int)(width * PANGO_SCALE));
        pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);

        PangoAttrList *attrs = pango_attr_list_new();
        pango_attr_list_insert(attrs, pango_attr_font_features_new("tnum=1,lnum=1"));
        float spacing = row ? (editorial ? 0.9f : 0.45f)
                      : editorial ? 0.6f : minimal ? -0.4f : -1.6f;
        pango_attr_list_insert(attrs, pango_attr_letter_spacing_new((int)(PANGO_SCALE * spacing * s)));
        if (!row && !ctrl->clock_24h) {
            size_t tlen = strlen(time_text);
            if (tlen >= 3) {
                PangoAttribute *sz = pango_attr_size_new_absolute((int)(size * 0.34f * s * PANGO_SCALE));
                sz->start_index = (guint)(tlen - 3);
                sz->end_index = (guint)tlen;
                pango_attr_list_insert(attrs, sz);
            }
        }
        pango_layout_set_attributes(layout, attrs);
        pango_attr_list_unref(attrs);

        PangoRectangle ink_box;
        pango_layout_get_pixel_extents(layout, &ink_box, NULL);
        float x = anchor - (right ? ink_box.width : center ? ink_box.width * 0.5f : 0);
        x = clamp_f(x, safe_margin, (float)hud->width - safe_margin - (float)ink_box.width);
        float y = row ? (main_bottom_y + (minimal ? 11.0f : editorial ? 20.0f : 16.0f) * s) : top;
        y = clamp_f(y, safe_margin, (float)hud->height - safe_margin - (float)ink_box.height);
        float ox = floorf(x - ink_box.x + 0.5f), oy = floorf(y - ink_box.y + 0.5f);

        if (!row) {
            main_ink_w = (float)ink_box.width;
            main_x = x;
            main_bottom_y = y + (float)ink_box.height;
            float hcx = x + ink_box.width * 0.5f;
            float hcy = y + ink_box.height * 0.58f;
            draw_feathered_scrim(cr, hcx, hcy, fmaxf(ink_box.width * 0.72f, 110.0f * s),
                                 fmaxf(ink_box.height * 0.92f, 64.0f * s), dk, a, lc);
        }

        if (dk > 0.5f) {
            cairo_set_source_rgba(cr, 1.0, 0.985, 0.95, 0.24 * dk * a);
            cairo_move_to(cr, ox, oy + 1.0 * s);
        } else {
            cairo_set_source_rgba(cr, 0, 0, 0, 0.26 * (1.0f - dk) * a);
            cairo_move_to(cr, ox, oy + 1.4 * s);
        }
        pango_cairo_show_layout(cr, layout);

        hud_ink(cr, c_ink, a * (row ? 0.84 : 0.98));
        cairo_move_to(cr, ox, oy);
        pango_cairo_show_layout(cr, layout);
        cairo_new_path(cr);

        if (!row && editorial) {
            double sw = fmax(1.0, round(s));
            double rule = snap_rule(main_bottom_y + 10.0 * s, sw);
            hud_ink(cr, c_rule, a * 0.85);
            hud_line(cr, floor(main_x), rule, floor(main_x + main_ink_w), rule, sw);
        } else if (!row && !minimal) {
            /* Modern: subtle short architectural accent bar aligned to reading edge */
            double sw = fmax(1.5, round(1.8 * s));
            double rule = snap_rule(main_bottom_y + 8.0 * s, sw);
            double bar_w = fmin(36.0 * s, main_ink_w * 0.28);
            double rx0 = right ? (main_x + main_ink_w - bar_w)
                               : center ? (main_x + (main_ink_w - bar_w) * 0.5)
                               : main_x;
            hud_ink(cr, c_rule, a * 0.88);
            hud_line(cr, floor(rx0), rule, floor(rx0 + bar_w), rule, sw);
        }
        g_object_unref(layout);
    }
}

void fun_hud_render_secondary_clock(FunHUD *hud, FunPipeline *pipe, const FunWorldMeta *wm,
                                    const FunLiveState *sys, const FunStudioControls *ctrl, double dt) {
    if (!hud || !pipe || !sys || !ctrl || ctrl->zen_mode) return;
    /* Classic Cairo overlay only runs on the 6 original architectural/horological worlds;
       the other 18 worlds render their GPU-baked Classic shader clock natively. */
    if (ctrl->clock_mode != FUN_CLOCK_MODE_CLASSIC) return;
    if (!wm || wm->clock_zone != FUN_CLOCK_DIEGETIC) return;
    FunClockStyle style = hud_resolve_clock_style(ctrl, wm);
    FunClockZone zone = hud_resolve_clock_zone(ctrl, wm);
    if (sys->second != hud->last_orbital_sec_int) {
        hud->orbital_sec = (double)sys->second;
        hud->last_orbital_sec_int = sys->second;
    } else {
        hud->orbital_sec = fmod(hud->orbital_sec + dt, 60.0);
    }
    bool orb_tick = (style == FUN_CLOCK_STYLE_ORBITAL);
    if (orb_tick) {
        hud->orbital_accum += (float)dt;
        if (hud->orbital_accum < 0.08f) orb_tick = false;
        else hud->orbital_accum = 0.0f;
    }
    int ckey = ((int)style | ((int)zone << 4) | (ctrl->clock_24h ? 0x100 : 0) | (ctrl->clock_subtle ? 0x200 : 0));
    if (hud->dirty || ckey != hud->last_clock || sys->minute != hud->last_min || orb_tick) {
        cairo_t *cr = hud->cr;
        cairo_save(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
        cairo_paint(cr);
        cairo_restore(cr);
        cairo_font_options_t *fo = cairo_font_options_create();
        cairo_font_options_set_antialias(fo, CAIRO_ANTIALIAS_GRAY);
        cairo_font_options_set_hint_style(fo, CAIRO_HINT_STYLE_SLIGHT);
        cairo_font_options_set_hint_metrics(fo, CAIRO_HINT_METRICS_ON);
        cairo_set_font_options(cr, fo);
        cairo_font_options_destroy(fo);
        hud_clock_hud(hud, ctrl, sys, wm, zone, 0.92f);
        hud_upload_cairo_surface(hud);
        hud->last_clock = ckey;
        hud->last_min = sys->minute;
        hud->last_sec = sys->second;
        hud->dirty = false;
    }
    fun_pipeline_draw_quad_tex(pipe, hud->overlay_tex, 0.0f, 0.0f, (float)hud->width, (float)hud->height, 1.0f, 0.0f);
}
