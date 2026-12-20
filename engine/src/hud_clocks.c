#include "hud_internal.h"

const char *hud_clock_style_label(FunClockStyle st) {
    switch (st) {
        case FUN_CLOCK_STYLE_SIGNATURE:  return "Auto (Per World)";
        case FUN_CLOCK_STYLE_ORBITAL:    return "Orbital Dial";
        case FUN_CLOCK_STYLE_SEAL:       return "Tategaki Seal";
        case FUN_CLOCK_STYLE_SPLIT_TILE: return "Split Tile";
        case FUN_CLOCK_STYLE_GHOST:      return "Ghost Outline";
        case FUN_CLOCK_STYLE_APERTURE:   return "Aperture Ring";
        case FUN_CLOCK_STYLE_NIXIE:      return "Nixie Studio";
        case FUN_CLOCK_STYLE_SWISS:      return "Swiss Grid";
        case FUN_CLOCK_STYLE_HORIZON:    return "Solar Horizon";
        case FUN_CLOCK_STYLE_EDITORIAL:  return "Editorial Serif";
        case FUN_CLOCK_STYLE_MONUMENT:   return "Monument";
        case FUN_CLOCK_STYLE_MODERN:     return "Modern Sans";
        case FUN_CLOCK_STYLE_CHRONO:     return "Chronograph";
        case FUN_CLOCK_STYLE_MINIMAL:    return "Minimal";
        default:                         return "Auto";
    }
}

/* Resolve Auto (Per-World) bespoke timepiece face, corner anchor, harmonized accent & title. */
void hud_resolve_signature_spec(const FunWorldMeta *wm, FunClockSpec *out) {
    FunClockSpec sp = {
        .style = FUN_CLOCK_STYLE_ORBITAL,
        .zone = wm ? wm->clock_zone : FUN_CLOCK_TOP_LEFT,
        .accent = {0.985f, 0.842f, 0.640f},
        .label = "Orbital Dial"
    };
    if (wm) {
        const char *id = wm->id;
        if (!strcmp(id, "observatory"))      sp = (FunClockSpec){FUN_CLOCK_STYLE_ORBITAL,    FUN_CLOCK_TOP_RIGHT,    {0.95f, 0.78f, 0.42f}, "Astrolabe Orbital"};
        else if (!strcmp(id, "carillon"))    sp = (FunClockSpec){FUN_CLOCK_STYLE_ORBITAL,    FUN_CLOCK_TOP_RIGHT,    {0.76f, 0.90f, 0.88f}, "Porcelain Orbital"};
        else if (!strcmp(id, "pelagic"))     sp = (FunClockSpec){FUN_CLOCK_STYLE_HORIZON,    FUN_CLOCK_TOP_LEFT,     {0.72f, 0.88f, 0.96f}, "Oceanic Horizon"};
        else if (!strcmp(id, "cydippe"))     sp = (FunClockSpec){FUN_CLOCK_STYLE_ORBITAL,    FUN_CLOCK_TOP_LEFT,     {0.58f, 0.92f, 0.98f}, "Abyssal Dial"};
        else if (!strcmp(id, "coral"))       sp = (FunClockSpec){FUN_CLOCK_STYLE_MODERN,     FUN_CLOCK_TOP_LEFT,     {0.98f, 0.68f, 0.56f}, "Reef Modern"};
        else if (!strcmp(id, "iris"))        sp = (FunClockSpec){FUN_CLOCK_STYLE_APERTURE,   FUN_CLOCK_TOP_LEFT,     {0.64f, 0.94f, 0.78f}, "Aperture Ring"};
        else if (!strcmp(id, "ferro"))       sp = (FunClockSpec){FUN_CLOCK_STYLE_APERTURE,   FUN_CLOCK_BOTTOM_LEFT,  {0.96f, 0.74f, 0.46f}, "Magnetic Gauge"};
        else if (!strcmp(id, "hifi"))        sp = (FunClockSpec){FUN_CLOCK_STYLE_NIXIE,      FUN_CLOCK_BOTTOM_LEFT,  {1.00f, 0.66f, 0.28f}, "Nixie Studio"};
        else if (!strcmp(id, "rainroom"))    sp = (FunClockSpec){FUN_CLOCK_STYLE_NIXIE,      FUN_CLOCK_BOTTOM_RIGHT, {0.98f, 0.76f, 0.44f}, "Midnight Desk"};
        else if (!strcmp(id, "counterform")) sp = (FunClockSpec){FUN_CLOCK_STYLE_SWISS,      FUN_CLOCK_TOP_LEFT,     {0.86f, 0.28f, 0.20f}, "Swiss Poster"};
        else if (!strcmp(id, "selvedge"))    sp = (FunClockSpec){FUN_CLOCK_STYLE_SWISS,      FUN_CLOCK_BOTTOM_LEFT,  {0.90f, 0.62f, 0.36f}, "Selvedge Grid"};
        else if (!strcmp(id, "cistern"))     sp = (FunClockSpec){FUN_CLOCK_STYLE_SPLIT_TILE, FUN_CLOCK_BOTTOM_LEFT,  {0.96f, 0.56f, 0.42f}, "Terracotta Tile"};
        else if (!strcmp(id, "prism"))       sp = (FunClockSpec){FUN_CLOCK_STYLE_SPLIT_TILE, FUN_CLOCK_TOP_LEFT,     {0.84f, 0.88f, 1.00f}, "Prismatic Tile"};
        else if (!strcmp(id, "chladni"))     sp = (FunClockSpec){FUN_CLOCK_STYLE_CHRONO,     FUN_CLOCK_TOP_LEFT,     {0.96f, 0.82f, 0.48f}, "Acoustic Chrono"};
        else if (!strcmp(id, "sumi"))        sp = (FunClockSpec){FUN_CLOCK_STYLE_SEAL,       FUN_CLOCK_TOP_RIGHT,    {0.78f, 0.22f, 0.17f}, "Vermilion Seal"};
        else if (!strcmp(id, "yukimi"))      sp = (FunClockSpec){FUN_CLOCK_STYLE_SEAL,       FUN_CLOCK_TOP_RIGHT,    {0.96f, 0.78f, 0.48f}, "Yukimi Seal"};
        else if (!strcmp(id, "alcove"))      sp = (FunClockSpec){FUN_CLOCK_STYLE_SEAL,       FUN_CLOCK_TOP_LEFT,     {0.98f, 0.74f, 0.44f}, "Lantern Seal"};
        else if (!strcmp(id, "calyx"))       sp = (FunClockSpec){FUN_CLOCK_STYLE_EDITORIAL,  FUN_CLOCK_TOP_LEFT,     {0.98f, 0.76f, 0.40f}, "Orchard Serif"};
        else if (!strcmp(id, "greenhouse"))  sp = (FunClockSpec){FUN_CLOCK_STYLE_EDITORIAL,  FUN_CLOCK_TOP_LEFT,     {0.78f, 0.92f, 0.68f}, "Conservatory Serif"};
        else if (!strcmp(id, "mycelium"))    sp = (FunClockSpec){FUN_CLOCK_STYLE_MINIMAL,    FUN_CLOCK_TOP_LEFT,     {0.96f, 0.84f, 0.50f}, "Mycelial Whisper"};
        else if (!strcmp(id, "vesper"))      sp = (FunClockSpec){FUN_CLOCK_STYLE_GHOST,      FUN_CLOCK_TOP_LEFT,     {0.94f, 0.88f, 0.78f}, "Ring Ghost"};
        else if (!strcmp(id, "stratos"))     sp = (FunClockSpec){FUN_CLOCK_STYLE_HORIZON,    FUN_CLOCK_TOP_LEFT,     {1.00f, 0.78f, 0.56f}, "Solar Horizon"};
        else if (!strcmp(id, "aerostat"))    sp = (FunClockSpec){FUN_CLOCK_STYLE_HORIZON,    FUN_CLOCK_TOP_LEFT,     {0.98f, 0.80f, 0.68f}, "Airlift Meridian"};
        else if (!strcmp(id, "aurora"))      sp = (FunClockSpec){FUN_CLOCK_STYLE_GHOST,      FUN_CLOCK_BOTTOM_RIGHT, {0.54f, 0.98f, 0.82f}, "Aurora Ghost"};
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
    if (ctrl->clock_style == FUN_CLOCK_STYLE_SIGNATURE) {
        FunClockStyle st = FUN_CLOCK_STYLE_ORBITAL;
        resolve_signature_clock(wm, &st, NULL);
        return st;
    }
    return ctrl->clock_style;
}

FunClockZone hud_resolve_clock_zone(const FunStudioControls *ctrl, const FunWorldMeta *wm) {
    FunClockStyle eff = hud_resolve_clock_style(ctrl, wm);
    if (eff == FUN_CLOCK_STYLE_MONUMENT && ctrl->clock_pos == FUN_CLOCK_POS_AUTO) {
        return FUN_CLOCK_CENTER_TOP;
    }
    switch (ctrl->clock_pos) {
        case FUN_CLOCK_POS_TOP_LEFT:    return FUN_CLOCK_TOP_LEFT;
        case FUN_CLOCK_POS_CENTER:      return FUN_CLOCK_CENTER_TOP;
        case FUN_CLOCK_POS_TOP_RIGHT:   return FUN_CLOCK_TOP_RIGHT;
        case FUN_CLOCK_POS_BOTTOM_LEFT: return FUN_CLOCK_BOTTOM_LEFT;
        default:
            if (ctrl->clock_style == FUN_CLOCK_STYLE_SIGNATURE) {
                FunClockZone zn = FUN_CLOCK_TOP_LEFT;
                resolve_signature_clock(wm, NULL, &zn);
                return zn;
            }
            return wm ? wm->clock_zone : FUN_CLOCK_TOP_LEFT;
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
    float strength = low_contrast ? 0.38f : 0.22f;
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_scale(cr, 1.0, fmaxf(0.35f, ry / fmaxf(rx, 1.0f)));
    cairo_pattern_t *hp = cairo_pattern_create_radial(0, 0, 0, 0, 0, rx);
    if (dk > 0.5f) {
        cairo_pattern_add_color_stop_rgba(hp, 0.0, 0.99, 0.98, 0.95, strength * dk * a);
        cairo_pattern_add_color_stop_rgba(hp, 0.55, 0.99, 0.98, 0.95, strength * 0.42f * dk * a);
        cairo_pattern_add_color_stop_rgba(hp, 1.0, 0.99, 0.98, 0.95, 0.0);
    } else {
        cairo_pattern_add_color_stop_rgba(hp, 0.0, 0.012, 0.016, 0.026, strength * (1.0f - dk) * a);
        cairo_pattern_add_color_stop_rgba(hp, 0.55, 0.012, 0.016, 0.026, strength * 0.45f * (1.0f - dk) * a);
        cairo_pattern_add_color_stop_rgba(hp, 1.0, 0.012, 0.016, 0.026, 0.0);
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

/* Place the clock by actual ink bounds with 9 curated horological & editorial faces
   (Orbital, Seal, Split Tile, Ghost, Editorial, Monument, Modern, Chrono, Minimal),
   24h/12h formatting, combined Date · Weather, and device-pixel snapped rules. */
void hud_clock_hud(FunHUD *hud, const FunStudioControls *ctrl, const FunLiveState *sys,
                      const FunWorldMeta *wm, FunClockZone zone, float alpha) {
    cairo_t *cr = hud->cr;
    const FunUITheme *t = &hud->theme;
    float s = hud->scale;
    float ds = fminf((float)hud->width / 1440.0f, (float)hud->height / 810.0f);
    if (ds < 0.78f) ds = 0.78f;
    float pres = ctrl->clock_subtle ? 0.66f : 1.0f;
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
        t->text_primary[0] * (1.0f - dk) + 0.085f * dk,
        t->text_primary[1] * (1.0f - dk) + 0.095f * dk,
        t->text_primary[2] * (1.0f - dk) + 0.130f * dk,
        t->text_primary[3],
    };
    FunClockSpec spec;
    hud_resolve_signature_spec(wm, &spec);
    float acc_r = (ctrl->clock_style == FUN_CLOCK_STYLE_SIGNATURE) ? spec.accent[0] : t->accent[0];
    float acc_g = (ctrl->clock_style == FUN_CLOCK_STYLE_SIGNATURE) ? spec.accent[1] : t->accent[1];
    float acc_b = (ctrl->clock_style == FUN_CLOCK_STYLE_SIGNATURE) ? spec.accent[2] : t->accent[2];
    float c_rule[4] = {
        acc_r * (1.0f - dk) + (acc_r * 0.56f) * dk,
        acc_g * (1.0f - dk) + (acc_g * 0.52f) * dk,
        acc_b * (1.0f - dk) + (acc_b * 0.48f) * dk,
        1.0f,
    };
    float safe_margin = fmaxf(28.0f * s, 0.03f * fminf((float)hud->width, (float)hud->height));
    float mx_pad = fmaxf(safe_margin, hud->width * 0.045f);
    float my_pad = fmaxf(safe_margin, hud->height * 0.045f);
    bool lc = hud->clock_low_contrast;

    /* ── 1. ORBITAL (280° Horological Arc + Sweeping Live Second Dot) ── */
    if (style == FUN_CLOCK_STYLE_ORBITAL) {
        float box = 168.0f * ds;
        float bx = (center ? (hud->width - box) * 0.5f : right ? hud->width - mx_pad - box : mx_pad) + sys->burnin_dx;
        float by = (bottom ? hud->height - my_pad - box : my_pad) + sys->burnin_dy;
        bx = clamp_f(bx, safe_margin, (float)hud->width - safe_margin - box);
        by = clamp_f(by, safe_margin, (float)hud->height - safe_margin - box);
        float cx = bx + box * 0.5f, cy = by + box * 0.5f, rad = 73.0f * ds;

        draw_feathered_scrim(cr, cx, cy, rad * 1.38f, rad * 1.38f, dk, a, lc);

        double open_half = 40.0 * (M_PI / 180.0);
        double a0 = M_PI * 0.5 + open_half;
        double a1 = M_PI * 0.5 + 2.0 * M_PI - open_half;
        double sw = fmax(1.0, round(1.0 * ds));
        cairo_set_line_width(cr, sw);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        hud_ink(cr, c_ink, 0.38 * a);
        cairo_arc(cr, cx, cy, rad, a0, a1);
        cairo_stroke(cr);

        hud_ink(cr, c_rule, 0.72 * a);
        hud_line(cr, snap_rule(cx, sw), cy - rad - 3.5 * ds, snap_rule(cx, sw), cy - rad + 4.5 * ds, sw);

        double sec_ang = -M_PI * 0.5 + (hud->orbital_sec / 60.0) * 2.0 * M_PI;
        double dx = cx + cos(sec_ang) * rad;
        double dy = cy + sin(sec_ang) * rad;
        hud_halo(cr, (float)dx, (float)dy, 9.5f * ds, c_rule, 0.45f * a);
        cairo_arc(cr, dx, dy, 2.75 * ds, 0, 2 * M_PI);
        hud_ink(cr, c_rule, 0.96 * a);
        cairo_fill(cr);

        char tbuf[24];
        snprintf(tbuf, sizeof tbuf, "%02d:%02d", disp_hr, sys->minute);
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_display, 36.0f * ds);
        PangoLayout *ly = pango_cairo_create_layout(cr);
        PangoFontDescription *fd = pango_font_description_from_string(font);
        pango_layout_set_font_description(ly, fd);
        pango_font_description_free(fd);
        pango_layout_set_text(ly, tbuf, -1);
        PangoAttrList *al = pango_attr_list_new();
        pango_attr_list_insert(al, pango_attr_font_features_new("tnum=1,lnum=1"));
        pango_layout_set_attributes(ly, al);
        pango_attr_list_unref(al);
        PangoRectangle ib;
        pango_layout_get_pixel_extents(ly, &ib, NULL);
        double tx = floor(cx - ib.width * 0.5 - ib.x + 0.5);
        double ty = floor(cy - ib.height * 0.5 - ib.y - 4.0 * ds + 0.5);
        hud_ink(cr, c_ink, 0.98 * a);
        cairo_move_to(cr, tx, ty);
        pango_cairo_show_layout(cr, ly);
        g_object_unref(ly);

        char obuf[64];
        if (!ctrl->clock_24h) snprintf(obuf, sizeof obuf, "%s ·%s", day_short, ampm);
        else snprintf(obuf, sizeof obuf, "%s", day_short);
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_mono, fmaxf(11.5f, 12.0f * ds));
        hud_draw_pango_text(cr, font, obuf, bx, cy + rad - 13.0f * ds, box, PANGO_ALIGN_CENTER, c_ink, 0.84 * a, false);
        return;
    }

    /* ── 2. SEAL (Vertical Japanese Tategaki Stack + Vermilion/Gold Rule) ── */
    if (style == FUN_CLOCK_STYLE_SEAL) {
        char date_font[96];
        snprintf(date_font, sizeof date_font, "%s Medium %.1fpx", t->font_display, fmaxf(12.0f, 13.0f * ds));
        float date_w = measure_pango_width(cr, date_font, day_long);
        float bw = 114.0f * ds, bh = 152.0f * ds;
        float total_w = fmaxf(bw, date_w + 8.0f * ds);
        float bx = (center ? (hud->width - bw) * 0.5f : right ? hud->width - mx_pad - bw : mx_pad) + sys->burnin_dx;
        float by = (bottom ? hud->height - my_pad - bh : my_pad) + sys->burnin_dy;
        bx = clamp_f(bx, safe_margin, (float)hud->width - safe_margin - bw);
        by = clamp_f(by, safe_margin, (float)hud->height - safe_margin - bh);

        float c_seal[4] = {
            t->accent[0] * (1.0f - dk) + 0.72f * dk,
            t->accent[1] * (1.0f - dk) + 0.22f * dk,
            t->accent[2] * (1.0f - dk) + 0.16f * dk,
            1.0f,
        };

        draw_feathered_scrim(cr, bx + bw * 0.45f, by + bh * 0.48f, fmaxf(96.0f * ds, total_w * 0.65f),
                             98.0f * ds, dk, a, lc);

        char hh[8], mm[8];
        snprintf(hh, sizeof hh, "%02d", disp_hr);
        snprintf(mm, sizeof mm, "%02d", sys->minute);
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_serif, 55.0f * ds);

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
            double ty = floor(by + (row ? 69.0 : 12.0) * ds - ib.y + 0.5);
            hud_ink(cr, c_ink, (row ? 0.94 : 0.99) * a);
            cairo_move_to(cr, tx, ty);
            pango_cairo_show_layout(cr, ly);
            g_object_unref(ly);
        }

        double sw = fmax(1.0, round(1.2 * ds));
        double rx = snap_rule(bx + 86.0 * ds, sw);
        hud_ink(cr, c_seal, 0.90 * a);
        hud_line(cr, rx, floor(by + 16.0 * ds), rx, floor(by + 118.0 * ds), sw);

        double dot = fmax(3.0, round(3.5 * ds));
        cairo_rectangle(cr, floor(rx - dot * 0.5), floor(by + 123.0 * ds), dot, dot);
        hud_ink(cr, c_seal, 0.92 * a);
        cairo_fill(cr);

        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_display, fmaxf(12.0f, 13.0f * ds));
        float dx0 = right ? clamp_f(bx + bw - total_w, safe_margin, (float)hud->width - safe_margin - total_w)
                          : clamp_f(bx, safe_margin, (float)hud->width - safe_margin - total_w);
        hud_draw_pango_text(cr, font, day_long, dx0, by + 132.0f * ds, total_w,
                        right ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT, c_ink, 0.86 * a, false);
        return;
    }

    /* ── 3. SPLIT TILE (Refined Translucent Architectural Glass + Ochre Hour Index) ── */
    if (style == FUN_CLOCK_STYLE_SPLIT_TILE) {
        char date_font[96];
        snprintf(date_font, sizeof date_font, "%s Medium %.1fpx", t->font_display, fmaxf(12.0f, 12.5f * ds));
        float date_w = measure_pango_width(cr, date_font, date_line);
        float tw = 100.0f * ds, th = 80.0f * ds, g = 8.0f * ds;
        float bw = tw * 2.0f + g, bh = th + 28.0f * ds;
        float clamp_w = fmaxf(bw, date_w + 4.0f * ds);
        float bx = (center ? (hud->width - bw) * 0.5f : right ? hud->width - mx_pad - bw : mx_pad) + sys->burnin_dx;
        float by = (bottom ? hud->height - my_pad - bh : my_pad) + sys->burnin_dy;
        bx = clamp_f(bx, safe_margin, (float)hud->width - safe_margin - (right ? bw : clamp_w));
        by = clamp_f(by, safe_margin, (float)hud->height - safe_margin - bh);
        float rad = 8.0f * ds;

        char hh[8], mm[8];
        snprintf(hh, sizeof hh, "%02d", disp_hr);
        snprintf(mm, sizeof mm, "%02d", sys->minute);
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_display, 46.0f * ds);

        /* Softened translucent architectural glass (alpha 0.24) with subtle hairline divider */
        float tile_bg[4] = {
            0.065f * (1.0f - dk) + 0.945f * dk,
            0.072f * (1.0f - dk) + 0.938f * dk,
            0.092f * (1.0f - dk) + 0.920f * dk,
            0.24f,
        };
        float keyline[4] = {
            t->text_primary[0] * (1.0f - dk) + 0.14f * dk,
            t->text_primary[1] * (1.0f - dk) + 0.15f * dk,
            t->text_primary[2] * (1.0f - dk) + 0.18f * dk,
            0.26f,
        };

        draw_feathered_scrim(cr, bx + bw * 0.5f, by + bh * 0.45f, fmaxf(bw, clamp_w) * 0.68f, bh * 0.85f, dk, a, lc);

        for (int p = 0; p < 2; ++p) {
            double px = floor(bx + p * (tw + g) + 0.5);
            double py = floor(by + 0.5);
            hud_rounded_rect_path(cr, px, py, floor(tw), floor(th), rad);
            hud_ink(cr, tile_bg, a);
            cairo_fill_preserve(cr);
            cairo_set_line_width(cr, 1.0);
            hud_ink(cr, keyline, a);
            cairo_stroke(cr);

            /* Subtle architectural hairline divider */
            double hy = snap_rule(py + th * 0.5, 1.0);
            hud_ink(cr, keyline, 0.55 * a);
            hud_line(cr, px + 8 * ds, hy, px + tw - 8 * ds, hy, 1.0);

            PangoLayout *ly = pango_cairo_create_layout(cr);
            PangoFontDescription *fd = pango_font_description_from_string(font);
            pango_layout_set_font_description(ly, fd);
            pango_font_description_free(fd);
            pango_layout_set_text(ly, p ? mm : hh, -1);
            PangoAttrList *al = pango_attr_list_new();
            pango_attr_list_insert(al, pango_attr_font_features_new("tnum=1,lnum=1"));
            pango_layout_set_attributes(ly, al);
            pango_attr_list_unref(al);
            PangoRectangle ib;
            pango_layout_get_pixel_extents(ly, &ib, NULL);
            double tx = floor(px + (tw - ib.width) * 0.5 - ib.x + 0.5);
            double ty = floor(py + (th - ib.height) * 0.5 - ib.y - (p == 0 ? 2.0 * ds : 0.0) + 0.5);
            hud_ink(cr, c_ink, 0.96 * a);
            cairo_move_to(cr, tx, ty);
            pango_cairo_show_layout(cr, ly);
            g_object_unref(ly);

            if (p == 0) {
                double iw = round(14.0 * ds), ih = fmax(2.0, round(2.2 * ds));
                hud_rounded_rect_path(cr, floor(px + (tw - iw) * 0.5), floor(py + th - 10.0 * ds), iw, ih, ih * 0.5);
                hud_ink(cr, c_rule, 0.92 * a);
                cairo_fill(cr);
            }
        }
        float date_x = right ? clamp_f(bx + bw - clamp_w, safe_margin, (float)hud->width - safe_margin - clamp_w)
                             : center ? clamp_f(bx + (bw - clamp_w) * 0.5f, safe_margin, (float)hud->width - safe_margin - clamp_w)
                             : bx;
        hud_draw_pango_text(cr, date_font, date_line, date_x, by + th + 9.0f * ds, clamp_w,
                        right ? PANGO_ALIGN_RIGHT : center ? PANGO_ALIGN_CENTER : PANGO_ALIGN_LEFT,
                        c_ink, 0.88 * a, false);
        return;
    }

    /* ── 4. GHOST (Luminous Sculptural Vector Outline Numerals + Solid Colon Dots) ── */
    if (style == FUN_CLOCK_STYLE_GHOST) {
        char hh[8], mm[8], date_font[96];
        snprintf(hh, sizeof hh, "%02d", disp_hr);
        snprintf(mm, sizeof mm, "%02d", sys->minute);
        snprintf(font, sizeof font, "%s Light %.1fpx", t->font_display, 76.0f * ds);
        snprintf(date_font, sizeof date_font, "%s Medium %.1fpx", t->font_display, fmaxf(12.5f, 13.5f * ds));

        PangoLayout *lyH = pango_cairo_create_layout(cr);
        PangoLayout *lyM = pango_cairo_create_layout(cr);
        PangoFontDescription *fd = pango_font_description_from_string(font);
        PangoAttrList *al = pango_attr_list_new();
        pango_attr_list_insert(al, pango_attr_font_features_new("tnum=1,lnum=1"));
        pango_layout_set_font_description(lyH, fd); pango_layout_set_text(lyH, hh, -1); pango_layout_set_attributes(lyH, al);
        pango_layout_set_font_description(lyM, fd); pango_layout_set_text(lyM, mm, -1); pango_layout_set_attributes(lyM, al);
        pango_font_description_free(fd);
        pango_attr_list_unref(al);

        PangoRectangle ibH, ibM, lgH, lgM;
        pango_layout_get_pixel_extents(lyH, &ibH, &lgH);
        pango_layout_get_pixel_extents(lyM, &ibM, &lgM);
        float date_w = measure_pango_width(cr, date_font, date_line);
        double col_w = 22.0 * ds;
        double total_w = lgH.width + col_w + lgM.width;
        double box_w = fmax(total_w, (double)date_w + 8.0 * ds);
        double box_h = ibH.height + 34.0 * ds;
        double bx = (center ? (hud->width - total_w) * 0.5 : right ? hud->width - mx_pad - total_w : mx_pad) + sys->burnin_dx;
        double by = (bottom ? hud->height - my_pad - box_h : my_pad) + sys->burnin_dy;
        /* Strictly clamp Ghost numerals AND date subline inside safe margins */
        bx = clamp_f((float)bx, safe_margin, (float)hud->width - safe_margin - (float)total_w);
        by = clamp_f((float)by, safe_margin, (float)hud->height - safe_margin - (float)box_h);

        draw_feathered_scrim(cr, (float)(bx + total_w * 0.5), (float)(by + box_h * 0.46),
                             (float)fmax(box_w * 0.64, 128.0 * ds), (float)fmax(box_h * 0.72, 72.0 * ds), dk, a, lc);

        /* Strengthened stroke (>= 1.9*ds, >= 0.86*a) and fill (>= 0.30*a) with subtle drop shadow */
        double sw = fmax(1.85, 1.90 * ds);
        float fill_a = fmaxf(0.30f * a, 0.30f * alpha);
        float stroke_a = fmaxf(0.86f * a, 0.86f * alpha);
        for (int p = 0; p < 2; ++p) {
            PangoLayout *ly = p ? lyM : lyH;
            double ox = floor(bx + (p ? (lgH.width + col_w) : 0.0) + 0.5);
            double oy = floor(by - ibH.y + 0.5);
            /* Subtle drop shadow for dark/aurora/vesper luminosity */
            cairo_save(cr);
            cairo_move_to(cr, ox, oy + 2.0 * ds);
            pango_cairo_layout_path(cr, ly);
            cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.34 * alpha);
            cairo_fill_preserve(cr);
            cairo_set_line_width(cr, sw + 0.8 * ds);
            cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
            cairo_stroke(cr);
            cairo_restore(cr);

            cairo_save(cr);
            cairo_move_to(cr, ox, oy);
            pango_cairo_layout_path(cr, ly);
            hud_ink(cr, c_ink, fill_a);
            cairo_fill_preserve(cr);
            cairo_set_line_width(cr, sw);
            cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
            hud_ink(cr, c_ink, stroke_a);
            cairo_stroke(cr);
            cairo_restore(cr);
        }

        double dot_x = bx + lgH.width + col_w * 0.5;
        double dot_r = fmax(1.9, 2.2 * ds);
        double mid_y = by + ibH.height * 0.50;
        for (int d = -1; d <= 1; d += 2) {
            cairo_arc(cr, dot_x, mid_y + d * 13.0 * ds, dot_r, 0, 2 * M_PI);
            hud_ink(cr, c_ink, fmaxf(0.88f * a, 0.82f * alpha));
            cairo_fill(cr);
        }

        /* Clamp date subline strictly inside [safe_margin, W - safe_margin] */
        float date_draw_w = fminf((float)box_w, (float)hud->width - 2.0f * safe_margin);
        float date_x = right ? clamp_f((float)(bx + total_w - date_draw_w), safe_margin, (float)hud->width - safe_margin - date_draw_w)
                             : center ? clamp_f((float)(bx + (total_w - date_draw_w) * 0.5), safe_margin, (float)hud->width - safe_margin - date_draw_w)
                             : clamp_f((float)bx, safe_margin, (float)hud->width - safe_margin - date_draw_w);
        hud_draw_pango_text(cr, date_font, date_line, date_x, by + ibH.height + 16.0 * ds, date_draw_w,
                        right ? PANGO_ALIGN_RIGHT : center ? PANGO_ALIGN_CENTER : PANGO_ALIGN_LEFT,
                        c_ink, fmaxf(0.86f * a, 0.80f * alpha), true);
        g_object_unref(lyH);
        g_object_unref(lyM);
        return;
    }

    /* ── 5. APERTURE (Precision Optical f-stop Lens Ring + Radial Calibration Ticks) ── */
    if (style == FUN_CLOCK_STYLE_APERTURE) {
        float box = 182.0f * ds;
        float bx = (center ? (hud->width - box) * 0.5f : right ? hud->width - mx_pad - box : mx_pad) + sys->burnin_dx;
        float by = (bottom ? hud->height - my_pad - box : my_pad) + sys->burnin_dy;
        bx = clamp_f(bx, safe_margin, (float)hud->width - safe_margin - box);
        by = clamp_f(by, safe_margin, (float)hud->height - safe_margin - box);
        float cx = bx + box * 0.5f, cy = by + box * 0.5f, rad = 76.0f * ds;

        draw_feathered_scrim(cr, cx, cy, rad * 1.38f, rad * 1.38f, dk, a, lc);

        /* Outer calibrated lens bezel + 60 micro-ticks (12 bold cardinal ticks) */
        double sw = fmax(1.0, round(1.0 * ds));
        cairo_set_line_width(cr, sw);
        hud_ink(cr, c_ink, 0.26 * a);
        cairo_arc(cr, cx, cy, rad, 0, 2 * M_PI);
        cairo_stroke(cr);
        hud_ink(cr, c_ink, 0.16 * a);
        cairo_arc(cr, cx, cy, rad - 12.0 * ds, 0, 2 * M_PI);
        cairo_stroke(cr);

        for (int k = 0; k < 60; ++k) {
            double ang = -M_PI * 0.5 + (k / 60.0) * 2.0 * M_PI;
            bool major = (k % 5 == 0);
            float r0 = rad - (major ? 10.5f : 5.5f) * ds;
            float r1 = rad - 1.5f * ds;
            hud_ink(cr, major ? c_rule : c_ink, (major ? 0.78 : 0.30) * a);
            hud_line(cr, cx + cos(ang) * r0, cy + sin(ang) * r0, cx + cos(ang) * r1, cy + sin(ang) * r1,
                 major ? fmax(1.3, 1.4 * ds) : fmax(1.0, 0.9 * ds));
        }

        /* Live sweeping optical Vernier marker */
        double sang = -M_PI * 0.5 + (hud->orbital_sec / 60.0) * 2.0 * M_PI;
        double mx1 = cx + cos(sang) * (rad + 4.0 * ds), my1 = cy + sin(sang) * (rad + 4.0 * ds);
        hud_halo(cr, (float)mx1, (float)my1, 9.0f * ds, c_rule, 0.55f * a);
        cairo_arc(cr, mx1, my1, 2.6 * ds, 0, 2 * M_PI);
        hud_ink(cr, c_rule, 0.98 * a);
        cairo_fill(cr);

        char tbuf[24];
        snprintf(tbuf, sizeof tbuf, "%02d:%02d", disp_hr, sys->minute);
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_mono, 30.0f * ds);
        hud_draw_pango_text(cr, font, tbuf, bx, cy - 22.0f * ds, box, PANGO_ALIGN_CENTER, c_ink, 0.98 * a, false);
        snprintf(font, sizeof font, "%s Regular %.1fpx", t->font_mono, fmaxf(11.5f, 11.5f * ds));
        hud_draw_pango_text(cr, font, day_short, bx, cy + 14.0f * ds, box, PANGO_ALIGN_CENTER, c_rule, 0.88 * a, false);
        return;
    }

    /* ── 6. NIXIE STUDIO (Warm Vintage Tube / Analog Instrument Readout) ── */
    if (style == FUN_CLOCK_STYLE_NIXIE) {
        char date_font[96];
        snprintf(date_font, sizeof date_font, "%s Medium %.1fpx", t->font_display, fmaxf(12.0f, 12.5f * ds));
        float date_w = measure_pango_width(cr, date_font, date_line);
        float bw = 224.0f * ds, bh = 86.0f * ds;
        float clamp_w = fmaxf(bw, date_w + 4.0f * ds);
        float bx = (center ? (hud->width - bw) * 0.5f : right ? hud->width - mx_pad - bw : mx_pad) + sys->burnin_dx;
        float by = (bottom ? hud->height - my_pad - bh - 24.0f * ds : my_pad) + sys->burnin_dy;
        bx = clamp_f(bx, safe_margin, (float)hud->width - safe_margin - bw);
        by = clamp_f(by, safe_margin, (float)hud->height - safe_margin - bh - 24.0f * ds);

        hud_rounded_rect_path(cr, floor(bx) + 0.5, floor(by) + 0.5, floor(bw) - 1.0, floor(bh) - 1.0, 12.0 * ds);
        cairo_set_source_rgba(cr, 0.045, 0.038, 0.034, 0.78 * a);
        cairo_fill_preserve(cr);
        cairo_set_line_width(cr, 1.0);
        hud_ink(cr, c_rule, 0.34 * a);
        cairo_stroke(cr);

        /* Subtle filament mesh lines inside tube housing */
        hud_ink(cr, c_rule, 0.07 * a);
        for (int r = 1; r <= 3; ++r) {
            double ly = snap_rule(by + bh * (r / 4.0), 1.0);
            hud_line(cr, bx + 10 * ds, ly, bx + bw - 10 * ds, ly, 1.0);
        }

        char tbuf[24];
        snprintf(tbuf, sizeof tbuf, "%02d:%02d", disp_hr, sys->minute);
        hud_halo(cr, bx + bw * 0.5f, by + bh * 0.44f, bw * 0.46f, c_rule, 0.24f * a);
        snprintf(font, sizeof font, "%s Medium %.1fpx", t->font_mono, 46.0f * ds);
        float glow_col[4] = {fminf(1.0f, c_rule[0] * 1.08f), fminf(1.0f, c_rule[1] * 1.04f), c_rule[2] * 0.92f, 1.0f};
        hud_draw_pango_text(cr, font, tbuf, bx, by + 11.0f * ds, bw, PANGO_ALIGN_CENTER, glow_col, 0.98 * a, true);

        /* Micro VU-style minute progress bar + date */
        float bar_x = bx + 18.0f * ds, bar_w = bw - 36.0f * ds, bar_y = by + bh - 12.0f * ds;
        int segs = 12;
        int lit = (int)((sys->second / 60.0f) * segs) + 1;
        float seg_w = (bar_w - (segs - 1) * 3.0f * ds) / segs;
        for (int k = 0; k < segs; ++k) {
            hud_rounded_rect_path(cr, bar_x + k * (seg_w + 3.0f * ds), bar_y, seg_w, 3.0f * ds, 1.5f * ds);
            hud_ink(cr, c_rule, (k < lit ? 0.85 : 0.16) * a);
            cairo_fill(cr);
        }
        float date_draw_w = fminf(clamp_w, (float)hud->width - 2.0f * safe_margin);
        float date_x = right ? clamp_f(bx + bw - date_draw_w, safe_margin, (float)hud->width - safe_margin - date_draw_w)
                             : center ? clamp_f(bx + (bw - date_draw_w) * 0.5f, safe_margin, (float)hud->width - safe_margin - date_draw_w)
                             : clamp_f(bx, safe_margin, (float)hud->width - safe_margin - date_draw_w);
        hud_draw_pango_text(cr, date_font, date_line, date_x, by + bh + 8.0f * ds, date_draw_w,
                        right ? PANGO_ALIGN_RIGHT : center ? PANGO_ALIGN_CENTER : PANGO_ALIGN_LEFT,
                        c_ink, 0.86 * a, false);
        return;
    }

    /* ── 7. SWISS GRID (International Typographic Poster Frame + Geometric Accent) ── */
    if (style == FUN_CLOCK_STYLE_SWISS) {
        char date_font[96];
        snprintf(date_font, sizeof date_font, "%s Medium %.1fpx", t->font_mono, fmaxf(12.0f, 12.2f * ds));
        float date_w = measure_pango_width(cr, date_font, date_line);
        float bw = 196.0f * ds, bh = 122.0f * ds;
        float clamp_w = fmaxf(bw, date_w + 22.0f * ds);
        float bx = (center ? (hud->width - bw) * 0.5f : right ? hud->width - mx_pad - bw : mx_pad) + sys->burnin_dx;
        float by = (bottom ? hud->height - my_pad - bh : my_pad) + sys->burnin_dy;
        bx = clamp_f(bx, safe_margin, (float)hud->width - safe_margin - clamp_w);
        by = clamp_f(by, safe_margin, (float)hud->height - safe_margin - bh);

        draw_feathered_scrim(cr, bx + clamp_w * 0.48f, by + bh * 0.48f, clamp_w * 0.62f, bh * 0.82f, dk, a, lc);

        double sw = fmax(1.0, round(1.5 * ds));
        double top_y = snap_rule(by, sw);
        double mid_y = snap_rule(by + 84.0 * ds, 1.0);
        hud_ink(cr, c_rule, 0.95 * a);
        hud_line(cr, floor(bx), top_y, floor(bx + bw), top_y, sw * 2.0);
        hud_ink(cr, c_ink, 0.28 * a);
        hud_line(cr, floor(bx), mid_y, floor(bx + bw), mid_y, 1.0);

        char tbuf[24];
        snprintf(tbuf, sizeof tbuf, "%02d:%02d", disp_hr, sys->minute);
        snprintf(font, sizeof font, "%s Bold %.1fpx", t->font_display, 58.0f * ds);
        hud_draw_pango_text(cr, font, tbuf, bx, by + 11.0f * ds, bw, PANGO_ALIGN_LEFT, c_ink, 0.98 * a, false);

        /* Geometric Bauhaus index block + crisp mono date */
        cairo_rectangle(cr, floor(bx), floor(by + 95.0 * ds), round(10.0 * ds), round(10.0 * ds));
        hud_ink(cr, c_rule, 0.96 * a);
        cairo_fill(cr);
        float max_dw = fmaxf(bw, (float)hud->width - safe_margin - (bx + 18.0f * ds));
        hud_draw_pango_text(cr, date_font, date_line, bx + 18.0f * ds, by + 92.0f * ds, max_dw,
                        PANGO_ALIGN_LEFT, c_ink, 0.86 * a, false);
        return;
    }

    /* ── 8. HORIZON (Astronomical Meridian Line + Live Solar/Lunar Transit Dot) ── */
    if (style == FUN_CLOCK_STYLE_HORIZON) {
        char tbuf[24], date_font[96];
        snprintf(tbuf, sizeof tbuf, "%02d:%02d%s", disp_hr, sys->minute, !ctrl->clock_24h ? ampm : "");
        snprintf(font, sizeof font, "%s Light %.1fpx", t->font_display, 64.0f * ds);
        snprintf(date_font, sizeof date_font, "%s Medium %.1fpx", t->font_display, fmaxf(12.0f, 13.0f * ds));
        float time_w = measure_pango_width(cr, font, tbuf);
        float date_w = measure_pango_width(cr, date_font, date_line);
        float bw = fmaxf(248.0f * ds, fmaxf(time_w, date_w) + 8.0f * ds);
        float bh = 108.0f * ds;
        float bx = (center ? (hud->width - bw) * 0.5f : right ? hud->width - mx_pad - bw : mx_pad) + sys->burnin_dx;
        float by = (bottom ? hud->height - my_pad - bh : my_pad) + sys->burnin_dy;
        bx = clamp_f(bx, safe_margin, (float)hud->width - safe_margin - bw);
        by = clamp_f(by, safe_margin, (float)hud->height - safe_margin - bh);

        draw_feathered_scrim(cr, bx + bw * 0.5f, by + bh * 0.45f, bw * 0.68f, bh * 0.88f, dk, a, lc);

        hud_draw_pango_text(cr, font, tbuf, bx, by, bw,
                        right ? PANGO_ALIGN_RIGHT : center ? PANGO_ALIGN_CENTER : PANGO_ALIGN_LEFT,
                        c_ink, 0.98 * a, false);

        /* Meridian horizon rule with day-progress solar/lunar dot */
        double hy = snap_rule(by + 74.0 * ds, 1.0);
        hud_ink(cr, c_ink, 0.26 * a);
        hud_line(cr, floor(bx), hy, floor(bx + bw), hy, 1.0);
        float px_dot = bx + bw * fminf(1.0f, fmaxf(0.0f, sys->day_fraction));
        hud_halo(cr, px_dot, (float)hy, 11.0f * ds, c_rule, 0.52f * a);
        cairo_arc(cr, px_dot, hy, 3.6 * ds, 0, 2 * M_PI);
        hud_ink(cr, c_rule, 0.98 * a);
        cairo_fill(cr);

        hud_draw_pango_text(cr, date_font, date_line, bx, by + 84.0f * ds, bw,
                        right ? PANGO_ALIGN_RIGHT : center ? PANGO_ALIGN_CENTER : PANGO_ALIGN_LEFT,
                        c_ink, 0.86 * a, false);
        return;
    }

    /* ── 5..9. CLASSIC TYPOGRAPHIC FACES (Editorial, Monument, Modern, Chrono, Minimal) ── */
    bool editorial = (style == FUN_CLOCK_STYLE_EDITORIAL);
    bool monument  = (style == FUN_CLOCK_STYLE_MONUMENT);
    bool chrono    = (style == FUN_CLOCK_STYLE_CHRONO);
    bool minimal   = (style == FUN_CLOCK_STYLE_MINIMAL);

    char time_text[40];
    if (chrono) {
        snprintf(time_text, sizeof time_text, "%02d:%02d:%02d%s", disp_hr, sys->minute, sys->second, ampm);
    } else if (!ctrl->clock_24h) {
        snprintf(time_text, sizeof time_text, "%d:%02d%s", disp_hr, sys->minute, ampm);
    } else {
        snprintf(time_text, sizeof time_text, "%02d:%02d", disp_hr, sys->minute);
    }

    float width = (monument ? 680.0f : chrono ? 480.0f : minimal ? 320.0f : 420.0f) * s;
    float anchor = (center ? hud->width * 0.5f : right ? hud->width - mx_pad : mx_pad) + sys->burnin_dx;
    float top = (monument && center ? hud->height * 0.14f
                : bottom ? hud->height - (minimal ? 96 : 160) * s
                : my_pad) + sys->burnin_dy;

    float main_ink_w = 0.0f;
    float main_x = anchor;
    for (int row = 0; row < 2; row++) {
        const char *family = chrono ? t->font_mono
                           : (editorial && !row) ? t->font_serif
                           : t->font_display;
        const char *weight = row ? "Medium"
                           : monument ? "ExtraLight"
                           : minimal ? "Regular"
                           : "Light";
        float size = row ? (monument ? 18.0f : minimal ? 13.0f : 15.5f)
                   : monument ? 148.0f
                   : minimal  ? 36.0f
                   : chrono   ? 66.0f
                   : editorial ? 94.0f : 96.0f;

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
        float spacing = row ? (monument ? 1.8f : editorial ? 1.0f : 0.45f)
                      : monument ? 2.5f : editorial ? 1.0f : chrono ? -0.5f : -1.5f;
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
        float row_gap = monument ? 132.0f : minimal ? 44.0f : chrono ? 74.0f : 98.0f;
        float y = top + (row ? row_gap : 0.0f) * s;
        y = clamp_f(y, safe_margin, (float)hud->height - safe_margin - (float)ink_box.height);
        float ox = floorf(x - ink_box.x + 0.5f), oy = floorf(y - ink_box.y + 0.5f);

        if (!row) {
            main_ink_w = (float)ink_box.width;
            main_x = x;
            float hcx = x + ink_box.width * 0.5f;
            float hcy = y + ink_box.height * 0.55f;
            draw_feathered_scrim(cr, hcx, hcy, fmaxf(ink_box.width * 0.72f, 120.0f * s),
                                 fmaxf(ink_box.height * 0.95f, 70.0f * s), dk, a, lc);
        }

        if (dk > 0.5f) {
            cairo_set_source_rgba(cr, 1.0, 0.985, 0.95, 0.28 * dk * a);
            cairo_move_to(cr, ox, oy + 1.0 * s);
        } else {
            cairo_set_source_rgba(cr, 0, 0, 0, 0.28 * (1.0f - dk) * a);
            cairo_move_to(cr, ox, oy + 1.5 * s);
        }
        pango_cairo_show_layout(cr, layout);

        hud_ink(cr, c_ink, a * (row ? 0.88 : (monument ? 0.94 : 0.99)));
        cairo_move_to(cr, ox, oy);
        pango_cairo_show_layout(cr, layout);
        cairo_new_path(cr);

        if (!row && editorial) {
            double sw = fmax(1.0, round(s));
            double rule = snap_rule(top + 83 * s, sw);
            hud_ink(cr, c_rule, a * 0.85);
            hud_line(cr, floor(main_x), rule, floor(main_x + main_ink_w), rule, sw);
        } else if (!row && chrono) {
            double sw = fmax(1.5, round(1.5 * s));
            double rule = snap_rule(top + 61 * s, sw);
            hud_ink(cr, c_ink, a * 0.16);
            hud_line(cr, floor(main_x), rule, floor(main_x + main_ink_w), rule, sw);
            hud_ink(cr, c_rule, a * 0.88);
            hud_line(cr, floor(main_x), rule, floor(main_x + main_ink_w * fminf(1.0f, fmaxf(0.02f, sys->day_fraction))), rule, sw);
        }
        g_object_unref(layout);
    }
}

void fun_hud_render_secondary_clock(FunHUD *hud, FunPipeline *pipe, const FunWorldMeta *wm,
                                    const FunLiveState *sys, const FunStudioControls *ctrl, double dt) {
    if (!hud || !pipe || !sys || !ctrl || !ctrl->show_clock || ctrl->zen_mode) return;
    if (ctrl->clock_pos == FUN_CLOCK_POS_AUTO && wm && wm->clock_zone == FUN_CLOCK_DIEGETIC) return;
    FunClockStyle style = hud_resolve_clock_style(ctrl, wm);
    FunClockZone zone = hud_resolve_clock_zone(ctrl, wm);
    if (sys->second != hud->last_orbital_sec_int) {
        hud->orbital_sec = (double)sys->second;
        hud->last_orbital_sec_int = sys->second;
    } else {
        hud->orbital_sec = fmod(hud->orbital_sec + dt, 60.0);
    }
    bool need_sec = (style == FUN_CLOCK_STYLE_CHRONO || style == FUN_CLOCK_STYLE_NIXIE);
    bool orb_tick = (style == FUN_CLOCK_STYLE_ORBITAL || style == FUN_CLOCK_STYLE_APERTURE);
    if (orb_tick) {
        hud->orbital_accum += (float)dt;
        if (hud->orbital_accum < 0.08f) orb_tick = false;
        else hud->orbital_accum = 0.0f;
    }
    int ckey = ((int)style | ((int)zone << 4) | (ctrl->clock_24h ? 0x100 : 0) | (ctrl->clock_subtle ? 0x200 : 0));
    if (hud->dirty || ckey != hud->last_clock || sys->minute != hud->last_min ||
        (need_sec && sys->second != hud->last_sec) || orb_tick) {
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
