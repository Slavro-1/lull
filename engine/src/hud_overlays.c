#include "hud_internal.h"

static float toast_width(FunHUD *hud) {
    PangoLayout *layout = pango_cairo_create_layout(hud->cr);
    const char *caption = hud->toast_sub[0] ? hud->toast_sub : hud->toast_cat;
    float width = 264 * hud->scale;
    for (int row = 0; row < 2; row++) {
        PangoFontDescription *font = pango_font_description_new();
        pango_font_description_set_family(font, hud->theme.font_display);
        pango_font_description_set_weight(font, row ? PANGO_WEIGHT_NORMAL : PANGO_WEIGHT_SEMIBOLD);
        pango_font_description_set_absolute_size(font, (row ? 13 : 18) * hud->scale * PANGO_SCALE);
        pango_layout_set_font_description(layout, font);
        pango_font_description_free(font);
        pango_layout_set_text(layout, row ? caption : hud->toast_title, -1);
        int w;
        pango_layout_get_pixel_size(layout, &w, NULL);
        width = fmaxf(width, w + 64 * hud->scale);
    }
    g_object_unref(layout);
    return fminf(width, fminf(620 * hud->scale, fmaxf(300.0f, (float)hud->width - 48.0f * hud->scale)));
}

void fun_hud_show_toast(FunHUD *hud, const FunWorldMeta *meta) {
    if (!hud || !meta) return;
    snprintf(hud->toast_title, sizeof(hud->toast_title), "%s", meta->name);
    snprintf(hud->toast_sub, sizeof(hud->toast_sub), "%s", meta->subtitle);
    snprintf(hud->toast_cat, sizeof(hud->toast_cat), "%s", meta->category);
    hud->toast_width = toast_width(hud) / fmaxf(hud->scale, 0.001f);
    hud->toast_timer = 3.4f;
    if (hud->gallery_open) fun_hud_set_inspector_tab(hud, hud->inspector_tab);
    hud->dirty = true;
}

static void draw_media_controls(FunHUD *hud, float x, float cy, float s, float ma, bool playing,
                                const float accent[4], const float fg[4]) {
    cairo_t *cr = hud->cr;
    const float btn = 30.0f * s;
    const float gap = 6.0f * s;
    for (int b = 0; b < 3; ++b) {
        float bx = x + b * (btn + gap);
        float by = cy - btn * 0.5f;
        bool hot = hud_hovered(hud, bx, by, btn, btn);
        float cx = bx + btn * 0.5f;
        if (b == 1) {
            cairo_arc(cr, cx, cy, btn * 0.48f, 0, 2 * M_PI);
            hud_ink(cr, hot ? accent : fg, ma * (hot ? 0.28 : 0.13));
            cairo_fill_preserve(cr);
            hud_ink(cr, hot ? accent : fg, ma * (hot ? 0.68 : 0.24));
            cairo_set_line_width(cr, 1.0 * s);
            cairo_stroke(cr);
        } else if (hot) {
            cairo_arc(cr, cx, cy, btn * 0.44f, 0, 2 * M_PI);
            hud_ink(cr, fg, ma * 0.14);
            cairo_fill(cr);
        }

        hud_ink(cr, (b == 1 && hot) ? accent : fg, ma * (hot ? 1.0 : 0.90));
        if (b == 0) {
            hud_rounded_rect_path(cr, cx - 6.0f * s, cy - 5.2f * s, 2.0f * s, 10.4f * s, 1.0f * s);
            cairo_fill(cr);
            cairo_move_to(cr, cx - 3.2f * s, cy);
            cairo_line_to(cr, cx + 5.2f * s, cy - 5.4f * s);
            cairo_line_to(cr, cx + 5.2f * s, cy + 5.4f * s);
            cairo_close_path(cr);
            cairo_fill(cr);
            hud_add_hit(hud, bx, by, btn, btn, 10, 0);
        } else if (b == 1) {
            if (playing) {
                hud_rounded_rect_path(cr, cx - 4.4f * s, cy - 5.6f * s, 3.0f * s, 11.2f * s, 1.2f * s);
                cairo_fill(cr);
                hud_rounded_rect_path(cr, cx + 1.4f * s, cy - 5.6f * s, 3.0f * s, 11.2f * s, 1.2f * s);
                cairo_fill(cr);
            } else {
                cairo_move_to(cr, cx - 3.6f * s, cy - 6.0f * s);
                cairo_line_to(cr, cx + 6.0f * s, cy);
                cairo_line_to(cr, cx - 3.6f * s, cy + 6.0f * s);
                cairo_close_path(cr);
                cairo_fill(cr);
            }
            hud_add_hit(hud, bx, by, btn, btn, 11, 0);
        } else {
            cairo_move_to(cr, cx - 5.2f * s, cy - 5.4f * s);
            cairo_line_to(cr, cx + 3.2f * s, cy);
            cairo_line_to(cr, cx - 5.2f * s, cy + 5.4f * s);
            cairo_close_path(cr);
            cairo_fill(cr);
            hud_rounded_rect_path(cr, cx + 4.0f * s, cy - 5.2f * s, 2.0f * s, 10.4f * s, 1.0f * s);
            cairo_fill(cr);
            hud_add_hit(hud, bx, by, btn, btn, 12, 0);
        }
    }
}

static void overlay_close(Inspector *p, float cy, int kind) {
    float w = 32*p->s, x = p->x + p->w - w;
    bool hot = hud_hovered(p->hud, x, cy - w/2, w, w);
    hud_add_hit(p->hud, x, cy - w/2, w, w, kind, 0);
    if (hot) hud_fill(p, x, cy - w/2, w, w, w/2, p->theme->text_primary, 0.10);
    hud_caption(p, "×", x, cy, w, 24, "Regular", PANGO_ALIGN_CENTER, p->theme->text_primary);
}

static void overlay_metric(Inspector *p, const char *name, const char *value, float height,
                           float label_w, bool mono) {
    float cy = hud_take(p, height);
    hud_note(p, name, cy, label_w - 8*p->s);
    hud_caption(p, value, p->x + label_w, cy, p->w - label_w, 14, mono ? "Mono" : "Medium",
            PANGO_ALIGN_RIGHT, p->theme->text_primary);
}

static void museum_placard(Inspector *p, const FunWorldMeta *world, const FunStudioControls *ctrl) {
    const FunUITheme *t = p->theme;
    float cy = hud_take(p, 30), label_w = 116*p->s;
    hud_caption(p, world->category, p->x, cy, p->w - 40*p->s, 14, "Medium", PANGO_ALIGN_LEFT, t->accent);
    overlay_close(p, cy, HIT_PLACARD_CLOSE);
    char font[96];
    snprintf(font, sizeof font, "%s %.1fpx", t->font_serif, 34*p->s);
    cy = hud_take(p, 48);
    hud_draw_pango_text(p->cr, font, world->name, p->x, cy - 23*p->s, p->w, PANGO_ALIGN_LEFT,
                    t->text_primary, p->alpha, false);
    if (world->subtitle[0]) hud_note(p, world->subtitle, hud_take(p, 26), p->w);
    hud_rule(p, hud_take(p, 24));

    FunClockSpec clock;
    hud_resolve_signature_spec(world, &clock);
    overlay_metric(p, "Timepiece", ctrl->clock_style == FUN_CLOCK_STYLE_SIGNATURE ? clock.label
                   : hud_clock_style_label(ctrl->clock_style), 28, label_w, false);
    FunSoundPreset sound = ctrl->sound_auto ? world->sound_preset : ctrl->sound_preset;
    overlay_metric(p, "Soundscape", ctrl->sound_enabled ? fun_audio_preset_label(sound) : "Off", 28, label_w, false);
    hud_rule(p, hud_take(p, 24));
    hud_caption(p, "I  Close   ·   L  World Lab", p->x, hud_take(p, 24), p->w, 13, "Medium",
                PANGO_ALIGN_LEFT, t->accent);
}

static void draw_help_overlay(FunHUD *hud, float px, float py, float pw, float ph) {
    cairo_t *cr = hud->cr;
    const FunUITheme *t = &hud->theme;
    float s = hud->scale, a = hud->help_anim;
    float pad = fmaxf(18.0f, 26.0f * s);
    Inspector p = {hud, cr, t, px + pad, py + pad, pw - 2 * pad, s, s, a, false};

    hud_add_hit(hud, px, py, pw, ph, HIT_HELP_BACKDROP, 0);
    float cy = hud_take(&p, 36);
    hud_caption(&p, "Keyboard Shortcuts", p.x, cy, p.w - 40 * s, 22, "SemiBold", PANGO_ALIGN_LEFT, t->text_primary);
    overlay_close(&p, cy, HIT_HELP_CLOSE);
    hud_rule(&p, hud_take(&p, 20));

    static const char *const kLeft[][2] = {
        {"G", "Browse Gallery"},
        {"/", "Command Palette"},
        {"←  →  Space", "Prev / Next world"},
        {"Tab / Arrows", "Navigate & select"},
        {"C", "Toggle Clock"},
        {"A", "Toggle Sound"},
    };
    static const char *const kRight[][2] = {
        {"I", "Museum Placard"},
        {"L", "World Lab"},
        {"H", "Hide UI (Zen)"},
        {"F", "Fullscreen"},
        {"?  /  F1", "Shortcuts"},
        {"Esc  /  Q", "Close / Quit"},
    };
    float col_gap = 28 * s;
    float col_w = (p.w - col_gap) * 0.5f;
    float row_h = fmaxf(28.0f, 32.0f * s);
    float base_y = p.y + 4 * s;
    float key_w = fminf(col_w * 0.50f, 128 * s);
    for (int i = 0; i < 6; ++i) {
        float ry = roundf(base_y + i * row_h + row_h * 0.5f);
        for (int col = 0; col < 2; ++col) {
            float cx = p.x + col * (col_w + col_gap);
            const char *k = col ? kRight[i][0] : kLeft[i][0];
            const char *v = col ? kRight[i][1] : kLeft[i][1];
            hud_caption(&p, k, cx, ry, key_w, 12.5, "Mono", PANGO_ALIGN_LEFT, t->accent);
            hud_caption(&p, v, cx + key_w + 6 * s, ry, col_w - key_w - 6 * s, 13.5, "Medium",
                        PANGO_ALIGN_LEFT, t->text_primary);
        }
    }
    float foot_y = py + ph - pad - 10 * s;
    hud_rule(&p, foot_y - 18 * s);
    hud_caption(&p, "Press Esc or click outside to close", p.x, foot_y, p.w, 12.5, "Regular",
                PANGO_ALIGN_CENTER, t->text_secondary);
}

static void gpu_flamebar(Inspector *p, const FunPassProfile *profile) {
    const float colors[][4] = {
        {0.56f, 0.72f, 0.62f, 1}, {0.90f, 0.72f, 0.46f, 1},
        {0.68f, 0.57f, 0.75f, 1}, {0.49f, 0.67f, 0.82f, 1},
    };
    const char *names[] = {"Simulation", "Main", "Bloom", "Composite"};
    const double times[] = {profile->sim_ms, profile->main_ms, profile->bloom_ms, profile->comp_ms};
    const FunUITheme *t = p->theme;
    char value[48];
    float cy = hud_take(p, 36), s = p->s;
    hud_label(p, "GPU passes", cy, p->w - 122*s);
    snprintf(value, sizeof value, "%.2f ms total", profile->total_ms);
    hud_caption(p, value, p->x, cy, p->w, 14, "Mono", PANGO_ALIGN_RIGHT, t->accent);

    float y = hud_take(p, 23) - 5*s;
    cairo_save(p->cr);
    hud_rounded_rect_path(p->cr, p->x, y, p->w, 10*s, 5*s);
    cairo_clip(p->cr);
    hud_ink(p->cr, t->text_primary, 0.12);
    cairo_paint(p->cr);
    float x = p->x;
    for (int i = 0; i < 4 && profile->total_ms > 0; ++i) {
        float width = p->w*(float)(times[i]/profile->total_ms);
        hud_ink(p->cr, colors[i], 1);
        cairo_rectangle(p->cr, x, y, width, 10*s);
        cairo_fill(p->cr);
        x += width;
    }
    cairo_restore(p->cr);
    for (int i = 0; i < 4; ++i) {
        cy = hud_take(p, 24);
        hud_fill(p, p->x, cy - 3*s, 6*s, 6*s, 3*s, colors[i], 1);
        hud_caption(p, names[i], p->x + 17*s, cy, p->w/2, 14, "Medium", PANGO_ALIGN_LEFT, t->text_secondary);
        snprintf(value, sizeof value, "%.2f ms", times[i]);
        hud_caption(p, value, p->x, cy, p->w, 14, "Mono", PANGO_ALIGN_RIGHT, t->text_primary);
    }
}

static void world_lab(Inspector *p, const FunStudioControls *ctrl, const FunLiveState *sys,
                      const FunAudioSnapshot *audio,
                      const FunGlobalsUBO *globals, const FunPassProfile *profile) {
    const FunUITheme *t = p->theme;
    char value[160];
    float cy = hud_take(p, 43), label_w = 88*p->s;
    hud_caption(p, "World Lab", p->x, cy, p->w - 40*p->s, 24, "SemiBold", PANGO_ALIGN_LEFT, t->text_primary);
    overlay_close(p, cy, HIT_LAB_CLOSE);
    hud_rule(p, hud_take(p, 20));
    gpu_flamebar(p, profile);

    hud_section(p, "Live uniforms", false);
    const char *asrc = "Off";
    if (audio) {
        if (audio->source == FUN_AUDIO_SRC_MONITOR) asrc = audio->capture_connected ? "Monitor" : "Monitor err";
        else if (audio->source == FUN_AUDIO_SRC_AMBIENT) asrc = "Ambient";
    }
    snprintf(value, sizeof value, "%.2f  beat %.2f  ·  %s", globals->audio_meta[0], globals->audio[3], asrc);
    overlay_metric(p, "u_Audio", value, 24, label_w, true);
    snprintf(value, sizeof value, "still %.2f   tide %+.2f   night %.2f", globals->life[0], globals->life[1], globals->life[3]);
    overlay_metric(p, "u_Life", value, 24, label_w, true);
    const char *cstatus = (sys && sys->cosmos_status[0]) ? sys->cosmos_status : ((sys && sys->cosmos_valid) ? "live" : "offline");
    snprintf(value, sizeof value, "Kp %.2f   Bz %+.2f  ·  %s", globals->cosmos[0], globals->cosmos[1], cstatus);
    overlay_metric(p, "u_Cosmos", value, 24, label_w, true);
    snprintf(value, sizeof value, "ISS %.2f   meteor %.2f", globals->cosmos[2], globals->cosmos[3]);
    overlay_metric(p, "", value, 24, label_w, true);
    if (!ctrl->room_light_auto) snprintf(value, sizeof value, "Off");
    else if (sys) snprintf(value, sizeof value, "%.2f  ·  %s", sys->room_lux_norm, sys->has_als_sensor ? "ALS" : "Solar");
    else snprintf(value, sizeof value, "Unavailable");
    overlay_metric(p, "Room light", value, 24, label_w, true);

    hud_rule(p, hud_take(p, 28));
    hud_toggle(p, "A/B split-screen", NULL, LAB_SPLIT, ctrl->lab_split_ab);
    if (ctrl->lab_split_ab) {
        snprintf(value, sizeof value, "%.0f%%", ctrl->lab_split_x*100);
        hud_fader(p, "Wipe position", value, (ctrl->lab_split_x - 0.10f) / 0.80f, SLIDER_LAB_SPLIT);
    }

    hud_rule(p, hud_take(p, 28));
    cy = hud_take(p, 44);
    Inspector seed = *p;
    seed.w -= 142*p->s;
    hud_button(&seed, cy, "Fresh seed", FRESH_SEED, 0);
    hud_button(p, cy, "Fork & remix", FORK_WORLD, 0);
    float ex_cy = hud_take(p, 40);
    Inspector ex_png = *p;
    ex_png.w -= 142*p->s;
    hud_button(&ex_png, ex_cy, "4K PNG", EXPORT_4K, 0);
    hud_button(p, ex_cy, "15s MP4", EXPORT_MP4, 0);
    if (ctrl->lab_notice[0]) {
        char font[96];
        snprintf(font, sizeof font, "%s Regular %.1fpx", t->font_display, 13*p->s);
        hud_draw_pango_text(p->cr, font, ctrl->lab_notice, p->x, p->y + 4*p->v, p->w,
                        PANGO_ALIGN_RIGHT, t->accent, p->alpha, true);
    }
}

void fun_hud_render(FunHUD *hud, FunPipeline *pipe, FunWorldCatalog *cat, int current_world, const FunWorldGPU *gpu,
                    const FunLiveState *sys, const FunAudioSnapshot *audio, const FunStudioControls *ctrl, double dt,
                    double fps_actual) {
    if (!hud || !pipe || !cat || !ctrl) return;

    if (sys && sys->media_player[0]) {
        snprintf(hud->last_media_player, sizeof hud->last_media_player, "%s", sys->media_player);
    }

    /* Smooth spring-like transitions */
    float target_g = hud->gallery_open ? 1.0f : 0.0f;
    hud->gallery_anim += (target_g - hud->gallery_anim) * fminf(1.0f, (float)dt * 11.5f);
    if (fabsf(target_g - hud->gallery_anim) < 0.002f) hud->gallery_anim = target_g;

    float target_p = hud->palette_open ? 1.0f : 0.0f;
    hud->palette_anim += (target_p - hud->palette_anim) * fminf(1.0f, (float)dt * 14.0f);
    if (fabsf(target_p - hud->palette_anim) < 0.002f) hud->palette_anim = target_p;

    float target_h = hud->help_open ? 1.0f : 0.0f;
    hud->help_anim += (target_h - hud->help_anim) * fminf(1.0f, (float)dt * 14.0f);
    if (fabsf(target_h - hud->help_anim) < 0.002f) hud->help_anim = target_h;

    if (hud->gallery_open && hud->thumb_retry_timer > 0.0f) {
        hud->thumb_retry_timer -= (float)dt;
        if (hud->thumb_retry_timer <= 0.0f) {
            hud->thumb_retry_timer = 0.0f;
            hud->dirty = true;
        }
    }

    float target_z = (ctrl->zen_mode && !hud->gallery_open) ? 1.0f : 0.0f;
    hud->zen_anim += (target_z - hud->zen_anim) * fminf(1.0f, (float)dt * 10.0f);
    if (fabsf(target_z - hud->zen_anim) < 0.002f) hud->zen_anim = target_z;

    bool crossfading = (pipe->crossfade > 0.02f);
    bool help_active = (hud->help_open || hud->help_anim > 0.02f);
    bool overlay_quiet = (hud->gallery_open || hud->palette_open || ctrl->lab_open || ctrl->placard_open || help_active || ctrl->zen_mode);
    if (hud->first_run_hint_timer > 0.0f) {
        if (overlay_quiet) hud->first_run_hint_timer = 0.0f;
        else hud->first_run_hint_timer = fmaxf(0.0f, hud->first_run_hint_timer - (float)dt);
    }
    float hint_alpha = (!overlay_quiet && !pipe->output_fbo && hud->first_run_hint_timer > 0.0f)
                     ? fminf(1.0f, hud->first_run_hint_timer / 1.2f)
                     : 0.0f;

    hud->chrome_idle_sec += (float)dt;
    float target_c = (!hud->gallery_open && !ctrl->zen_mode && !help_active && hud->chrome_idle_sec < 5.0f && !pipe->output_fbo) ? 1.0f : 0.0f;
    hud->chrome_anim += (target_c - hud->chrome_anim) * fminf(1.0f, (float)dt * 8.0f);
    if (fabsf(target_c - hud->chrome_anim) < 0.002f) hud->chrome_anim = target_c;

    if (hud->toast_timer > 0.0f) hud->toast_timer -= (float)dt;
    float target_t = (hud->toast_timer > 0.0f && !overlay_quiet && !crossfading) ? 1.0f : 0.0f;
    hud->toast_anim += (target_t - hud->toast_anim) * fminf(1.0f, (float)dt * 7.5f);
    if (fabsf(target_t - hud->toast_anim) < 0.002f) hud->toast_anim = target_t;

    /* Media pill pause auto-fade (for Playing-only mode) */
    if (sys && sys->media_active && !sys->media_playing) hud->media_pause_sec += (float)dt;
    else hud->media_pause_sec = 0.0f;
    bool media_eligible = sys && sys->media_active &&
                          (ctrl->media_mode == FUN_MEDIA_ALWAYS ||
                           (ctrl->media_mode == FUN_MEDIA_PLAYING && (sys->media_playing || hud->media_pause_sec < 5.0f)));
    float target_m = media_eligible ? 1.0f : 0.0f;
    if (pipe->output_fbo) hud->media_vis_anim = target_m;
    else {
        hud->media_vis_anim += (target_m - hud->media_vis_anim) * fminf(1.0f, (float)dt * 7.0f);
        if (fabsf(target_m - hud->media_vis_anim) < 0.002f) hud->media_vis_anim = target_m;
    }

    hud->scroll_y += (hud->scroll_target - hud->scroll_y) * fminf(1.0f, (float)dt * 14.0f);
    if (fabsf(hud->scroll_target - hud->scroll_y) < 0.25f) hud->scroll_y = hud->scroll_target;
    float previous_scroll = hud->insp_scroll_y;
    hud->insp_scroll_y += (hud->insp_scroll_target - hud->insp_scroll_y) * fminf(1.0f, (float)dt * 14.0f);
    if (fabsf(hud->insp_scroll_target - hud->insp_scroll_y) < 0.25f) hud->insp_scroll_y = hud->insp_scroll_target;

    float s = hud->scale;
    float W = (float)hud->width;
    float H = (float)hud->height;
    const FunWorldMeta *wm = (current_world >= 0 && current_world < cat->count) ? &cat->items[current_world] : NULL;
    float hud_vis = 1.0f - hud->zen_anim;

    /* Continuous sub-second phase for Orbital sweeping second-dot */
    if (sys) {
        if (sys->second != hud->last_orbital_sec_int) {
            hud->orbital_sec = (double)sys->second;
            hud->last_orbital_sec_int = sys->second;
        } else {
            hud->orbital_sec = fmod(hud->orbital_sec + dt, 60.0);
        }
    }

    FunClockStyle eff_clk_style = hud_resolve_clock_style(ctrl, wm);
    FunClockZone clk_zone = hud_resolve_clock_zone(ctrl, wm);
    bool clock_visible = ctrl->show_clock && sys &&
                         (ctrl->clock_pos != FUN_CLOCK_POS_AUTO || !wm || wm->clock_zone != FUN_CLOCK_DIEGETIC);

    /* Low-frequency (~2-3 Hz) luminance probe behind clock & media pill (only marks dirty if ink shifts!) */
    if ((clock_visible || media_eligible) &&
        (hud->luma_sample_frame == 0 || pipe->frame_index - hud->luma_sample_frame >= 30 || pipe->output_fbo)) {
        float prev_clk_dk = hud->clock_dark_ink;
        float prev_med_dk = hud->media_dark_ink;
        if (clock_visible) {
            float lx = (clk_zone == FUN_CLOCK_TOP_RIGHT || clk_zone == FUN_CLOCK_BOTTOM_RIGHT) ? 0.85f
                     : (clk_zone == FUN_CLOCK_CENTER_TOP) ? 0.50f : 0.15f;
            float ly = (clk_zone == FUN_CLOCK_BOTTOM_LEFT || clk_zone == FUN_CLOCK_BOTTOM_RIGHT) ? 0.85f
                     : (eff_clk_style == FUN_CLOCK_STYLE_MONUMENT && clk_zone == FUN_CLOCK_CENTER_TOP) ? 0.22f : 0.15f;
            float span_x = (eff_clk_style == FUN_CLOCK_STYLE_MONUMENT) ? 0.12f : 0.075f;
            float span_y = (eff_clk_style == FUN_CLOCK_STYLE_MONUMENT) ? 0.08f : 0.055f;
            /* 3x3 luminance grid over the clock region: compute mean + upper-quartile (q75) + variance */
            float samples[9];
            int k = 0;
            float sum = 0.0f;
            for (int ry = -1; ry <= 1; ++ry) {
                for (int rx = -1; rx <= 1; ++rx) {
                    float sx = fminf(0.97f, fmaxf(0.03f, lx + rx * span_x));
                    float sy = fminf(0.97f, fmaxf(0.03f, ly + ry * span_y));
                    float v = fun_pipeline_sample_luma(pipe, sx, sy);
                    samples[k++] = v;
                    sum += v;
                }
            }
            for (int i = 0; i < 9; ++i) {
                for (int j = i + 1; j < 9; ++j) {
                    if (samples[j] < samples[i]) {
                        float tmp = samples[i]; samples[i] = samples[j]; samples[j] = tmp;
                    }
                }
            }
            float mean = sum / 9.0f;
            float q75 = samples[6];
            float range = samples[8] - samples[0];
            float luma = mean * 0.45f + q75 * 0.55f;
            float target_dk = (luma > 0.54f) ? 1.0f : (luma < 0.42f ? 0.0f : (luma - 0.42f) / 0.12f);
            bool prev_lc = hud->clock_low_contrast;
            hud->clock_low_contrast = (range > 0.24f) || (luma >= 0.30f && luma <= 0.68f);
            if (hud->luma_sample_frame == 0 || pipe->output_fbo) hud->clock_dark_ink = target_dk;
            else hud->clock_dark_ink += (target_dk - hud->clock_dark_ink) * 0.35f;
            if (prev_lc != hud->clock_low_contrast) hud->dirty = true;
        }
        if (media_eligible) {
            float mlx = (clock_visible && clk_zone == FUN_CLOCK_BOTTOM_LEFT) ? 0.86f : 0.14f;
            float mluma = fun_pipeline_sample_luma(pipe, mlx, 0.90f);
            float mtarget = (mluma > 0.56f) ? 1.0f : (mluma < 0.44f ? 0.0f : (mluma - 0.44f) / 0.12f);
            if (hud->luma_sample_frame == 0 || pipe->output_fbo) hud->media_dark_ink = mtarget;
            else hud->media_dark_ink += (mtarget - hud->media_dark_ink) * 0.35f;
        }
        hud->luma_sample_frame = pipe->frame_index ? pipe->frame_index : 1;
        if (fabsf(hud->clock_dark_ink - prev_clk_dk) > 0.005f ||
            fabsf(hud->media_dark_ink - prev_med_dk) > 0.005f) {
            hud->dirty = true;
        }
    }

    /* ----------------------------------------------------------------------
       1. GPU REAL-TIME FROSTED GLASS BACKDROPS (Responsive from 700x400 to 4K)
       ---------------------------------------------------------------------- */
    float g = hud->gallery_anim;
    bool compact = (hud->width < 1020);
    float margin_x = compact ? 12.0f : fmaxf(18.0f, 36.0f * s);
    float margin_y = compact ? 12.0f : fmaxf(18.0f, 34.0f * s);
    float gap = compact ? 0.0f : fmaxf(14.0f, 18.0f * s);
    float insp_w = compact ? (W - 2.0f * margin_x)
                           : roundf(fminf(430.0f * s, fmaxf(310.0f * s, W * 0.30f)));
    float main_w = compact ? (W - 2.0f * margin_x)
                           : fminf(1360.0f * s, W - 2.0f * margin_x - insp_w - gap);
    float main_h = fminf(936.0f * s, H - 2.0f * margin_y);
    float main_x = compact ? margin_x : floorf((W - main_w - insp_w - gap) * 0.5f);
    float main_y = floorf((H - main_h) * 0.5f);
    float insp_x = compact ? margin_x : floorf(main_x + main_w + gap);
    float mode_bar_h = compact ? fmaxf(40.0f, 44.0f * s) : 0.0f;
    float pill_radius = hud->theme.pill_radius * s;
    float drift_x = sys ? roundf(sys->burnin_dx) : 0.0f;
    float drift_y = sys ? roundf(sys->burnin_dy) : 0.0f;
    bool studio_overlay = !ctrl->zen_mode && !hud->gallery_open && g <= 0.02f &&
                          !hud->palette_open && hud->palette_anim <= 0.02f && !help_active;
    bool show_lab = studio_overlay && ctrl->lab_open;
    bool show_placard = studio_overlay && !show_lab && ctrl->placard_open && wm && !crossfading;

    float panel_w = fminf((show_lab ? 460 : 460)*s, W - 2*margin_x);
    float panel_h = fminf((show_lab ? 704 : 276)*s, H - 2*margin_y);
    float panel_x = roundf(show_lab ? W - margin_x - panel_w : (W - panel_w)/2);
    float panel_y = roundf(show_lab ? (H - panel_h)/2 : fmaxf(margin_y, H - panel_h - 104*s));

    if (pipe->output_fbo && hud->last_frame == pipe->frame_index) {
        glBlitNamedFramebuffer(pipe->ldr_fbo, pipe->output_fbo, 0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT,
                               GL_NEAREST);
    }
    hud->last_frame = pipe->frame_index;

    /* Adaptive Frosted Obsidian / Ivory Media Pill backdrop */
    float media_alpha = (1.0f - g * 2.0f) * hud_vis * hud->media_vis_anim;
    bool show_media_pill = sys && sys->media_active && media_alpha > 0.02f;
    float mp_w = 442 * s, mp_h = 74 * s;
    float mp_x = (clock_visible && clk_zone == FUN_CLOCK_BOTTOM_LEFT ? W - mp_w - 44*s : 44*s) + drift_x;
    float mp_y = H - mp_h - 42*s + drift_y;
    float mdk = hud->media_dark_ink;
    if (show_media_pill) {
        float mp_tint[4] = {
            hud->theme.pill_tint[0] * (1.0f - mdk) + 0.945f * mdk,
            hud->theme.pill_tint[1] * (1.0f - mdk) + 0.935f * mdk,
            hud->theme.pill_tint[2] * (1.0f - mdk) + 0.912f * mdk,
            hud->theme.pill_tint[3] * (1.0f - mdk) + 0.720f * mdk,
        };
        float mp_border[4] = {
            hud->theme.glass_border[0] * (1.0f - mdk) + 0.14f * mdk,
            hud->theme.glass_border[1] * (1.0f - mdk) + 0.15f * mdk,
            hud->theme.glass_border[2] * (1.0f - mdk) + 0.18f * mdk,
            hud->theme.glass_border[3] * (1.0f - mdk) + 0.24f * mdk,
        };
        if (sys->media_accent[0] + sys->media_accent[1] + sys->media_accent[2] > 0.1f && mdk < 0.5f) {
            mp_border[0] = mp_border[0] * 0.55f + sys->media_accent[0] * 0.45f;
            mp_border[1] = mp_border[1] * 0.55f + sys->media_accent[1] * 0.45f;
            mp_border[2] = mp_border[2] * 0.55f + sys->media_accent[2] * 0.45f;
        }
        fun_pipeline_draw_glass_panel(pipe, mp_x, mp_y, mp_w, mp_h, 24.0f * s, mp_tint,
                                      mp_border, media_alpha, mdk > 0.5f ? 0.35f : 0.85f,
                                      hud->theme.glass_refract * s * 0.7f);
    }

    /* Pointer-reveal top-right corner bar: Browse · Settings · ? · Hide */
    float qb_w = fminf(W - 40.0f * s, 296.0f * s), qb_h = fmaxf(34.0f, 38.0f * s);
    float qb_x = W - qb_w - fmaxf(18.0f, 32.0f * s);
    float qb_y = fmaxf(18.0f, 28.0f * s);
    if (clock_visible && clk_zone == FUN_CLOCK_TOP_RIGHT) qb_y = H - qb_h - fmaxf(18.0f, 30.0f * s);
    if (hud->chrome_anim > 0.02f) {
        fun_pipeline_draw_glass_panel(pipe, qb_x, qb_y, qb_w, qb_h, pill_radius, hud->theme.pill_tint,
                                      hud->theme.glass_border, hud->chrome_anim * 0.92f, 0.65f,
                                      hud->theme.glass_refract * s * 0.5f);
    }

    /* First-run bottom-center editorial hint pill (fades out over last 1.2s) */
    float hint_w = fminf(W - 36.0f, 392.0f * fmaxf(0.82f, s)), hint_h = fmaxf(32.0f, 36.0f * s);
    float hint_x = floorf((W - hint_w) * 0.5f);
    float hint_y = H - hint_h - fmaxf(20.0f, 34.0f * s);
    if (hint_alpha > 0.01f) {
        fun_pipeline_draw_glass_panel(pipe, hint_x, hint_y, hint_w, hint_h, pill_radius, hud->theme.pill_tint,
                                      hud->theme.glass_border, hint_alpha * 0.88f, 0.55f,
                                      hud->theme.glass_refract * s * 0.45f);
    }

    /* Pomodoro Focus Pill backdrop (top-right when active & gallery closed) */
    float focus_alpha = (1.0f - g * 2.0f) * hud_vis;
    bool show_focus_pill = ctrl->focus_active && focus_alpha > 0.02f;
    float fp_w = 150.0f * s, fp_h = 62.0f * s;
    float fp_x = (clock_visible && clk_zone == FUN_CLOCK_TOP_RIGHT ? 44*s : W - fp_w - 44*s) + drift_x;
    float fp_y = 40*s + drift_y;
    if (show_focus_pill) {
        fun_pipeline_draw_glass_panel(pipe, fp_x, fp_y, fp_w, fp_h, pill_radius, hud->theme.pill_tint,
                                      hud->theme.glass_border, focus_alpha, 0.75f,
                                      hud->theme.glass_refract * s * 0.6f);
    }

    /* World Switch Toast backdrop (bottom-center; stacks cleanly above first-run hint when visible) */
    float tw = hud->toast_width * s, th = 68 * s;
    float tx = (W - tw) * 0.5f;
    float ty_base = (hint_alpha > 0.01f) ? (hint_y - th - 12.0f * s) : (H - th - 46.0f * s);
    float ty = ty_base + (1.0f - hud->toast_anim) * 18.0f * s;
    if (hud->toast_anim > 0.01f) {
        fun_pipeline_draw_glass_panel(pipe, tx, ty, tw, th, pill_radius, hud->theme.pill_tint,
                                      hud->theme.glass_border, hud->toast_anim, 0.62f,
                                      hud->theme.glass_refract * s * 0.7f);
    }

    /* Hot-reload GLSL compile error glass banner (top-center) */
    bool has_err = (gpu && gpu->last_error[0] != '\0');
    if (has_err) {
        float err_tint[4] = {0.36f, 0.06f, 0.08f, 0.76f};
        float err_border[4] = {1.00f, 0.45f, 0.45f, 0.45f};
        fun_pipeline_draw_glass_panel(pipe, W * 0.15f, 26.0f * s, W * 0.70f, 64.0f * s, 16.0f * s, err_tint,
                                      err_border, 0.98f, 0.9f, 5.0f);
    }

    /* Frosted-Glass Gallery + Slide-Out Atmosphere Inspector Backdrops */
    if (g > 0.01f) {
        float slide_y = (1.0f - g) * 28.0f * s;
        float slide_x = (1.0f - g) * 36.0f * s;
        if (compact) {
            float tint[4];
            memcpy(tint, hud->theme.glass_tint, sizeof tint);
            tint[3] = 1.0f - (1.0f - tint[3]) * 0.28f;
            fun_pipeline_draw_glass_panel(pipe, main_x, main_y + slide_y, main_w, main_h,
                                          fminf(hud->theme.panel_radius * s, 20.0f), tint,
                                          hud->theme.glass_border, g, hud->theme.glass_shadow,
                                          hud->theme.glass_refract * s);
        } else {
            fun_pipeline_draw_glass_panel(pipe, main_x, main_y + slide_y, main_w, main_h, hud->theme.panel_radius * s,
                                          hud->theme.glass_tint, hud->theme.glass_border, g, hud->theme.glass_shadow,
                                          hud->theme.glass_refract * s);
            /* Preserve a trace of the artwork without letting bright regions break text contrast. */
            float tint[4];
            memcpy(tint, hud->theme.glass_tint, sizeof tint);
            tint[3] = 1.0f - (1.0f - tint[3]) * 0.32f;
            fun_pipeline_draw_glass_panel(pipe, insp_x + slide_x, main_y + slide_y, insp_w, main_h,
                                          hud->theme.panel_radius * s, tint, hud->theme.glass_border, g,
                                          hud->theme.glass_shadow, hud->theme.glass_refract * s);
        }
    }

    /* Keyboard Shortcuts Help Overlay backdrop */
    float help_w = fminf(600.0f * fmaxf(0.85f, s), W - 32.0f);
    float help_h = fminf(344.0f * fmaxf(0.85f, s), H - 32.0f);
    float help_x = floorf((W - help_w) * 0.5f);
    float help_y = floorf((H - help_h) * 0.5f + (1.0f - hud->help_anim) * 16.0f * s);
    if (hud->help_anim > 0.01f) {
        float tint[4];
        memcpy(tint, hud->theme.glass_tint, sizeof tint);
        tint[3] = 1.0f - (1.0f - tint[3]) * 0.20f;
        fun_pipeline_draw_glass_panel(pipe, help_x, help_y, help_w, help_h, fminf(24.0f, 24.0f * s),
                                      tint, hud->theme.glass_border, hud->help_anim,
                                      hud->theme.glass_shadow, hud->theme.glass_refract * s);
    }

    if (show_lab || show_placard) {
        float tint[4];
        memcpy(tint, hud->theme.glass_tint, sizeof tint);
        tint[3] = 1.0f - (1.0f - tint[3]) * 0.32f;
        fun_pipeline_draw_glass_panel(pipe, panel_x, panel_y, panel_w, panel_h,
                                      hud->theme.panel_radius*s, tint, hud->theme.glass_border,
                                      1, hud->theme.glass_shadow, hud->theme.glass_refract*s);
    }

    /* Instant Command Palette Frosted Spotlight Backdrop */
    float pal_w = fminf(560.0f * s, W - 48.0f * s);
    float pal_h = fminf(456.0f * s, H - 80.0f * s);
    float pal_x = floorf((W - pal_w) * 0.5f);
    float pal_y = floorf(H * 0.17f + (1.0f - hud->palette_anim) * 18.0f * s);
    if (hud->palette_anim > 0.01f) {
        fun_pipeline_draw_glass_panel(pipe, pal_x, pal_y, pal_w, pal_h, 22.0f * s,
                                      hud->theme.glass_tint, hud->theme.glass_border, hud->palette_anim,
                                      hud->theme.glass_shadow, hud->theme.glass_refract * s);
    }

    /* ----------------------------------------------------------------------
       2. DIRTY-ONLY PANGOCAIRO HI-DPI TYPOGRAPHY & WIDGETS
          (Zero idle redraws in Zen Mode; 1 Hz telemetry in Gallery; ~18 Hz FFT)
       ---------------------------------------------------------------------- */
    int clock_key = clock_visible
                  ? ((int)eff_clk_style | ((int)clk_zone << 4) | (ctrl->clock_24h ? 0x100 : 0) |
                     (ctrl->clock_subtle ? 0x200 : 0))
                  : -1;
    bool anim_moving = (g != hud->last_gallery_anim) || (hud->palette_anim != hud->last_palette_anim) ||
                       (hud->help_anim != hud->last_help_anim) ||
                       (fabsf(hint_alpha - hud->last_hint_alpha) > 0.005f) ||
                       (crossfading != hud->had_crossfade) ||
                       (hud->toast_anim != hud->last_toast_anim) ||
                       (hud->zen_anim != hud->last_zen_anim) || (hud->chrome_anim != hud->last_chrome_anim) ||
                       (hud->media_vis_anim != hud->last_media_vis) ||
                       (g > 0.02f && (fabsf(hud->scroll_y - hud->last_scroll_y) > 0.2f ||
                                      roundf(hud->insp_scroll_y) != roundf(previous_scroll)));
    bool sec_tick = (sys && sys->second != hud->last_sec);
    bool min_tick = (sys && sys->minute != hud->last_min);
    bool need_sec = (clock_visible && (eff_clk_style == FUN_CLOCK_STYLE_CHRONO || eff_clk_style == FUN_CLOCK_STYLE_NIXIE)) ||
                    show_focus_pill || (g > 0.02f);
    bool orbital_tick = false;
    if (clock_visible && (eff_clk_style == FUN_CLOCK_STYLE_ORBITAL || eff_clk_style == FUN_CLOCK_STYLE_APERTURE) &&
        g < 0.5f && hud_vis > 0.02f) {
        hud->orbital_accum += (float)dt;
        if (hud->orbital_accum >= 0.066f) { /* Smooth ~15 Hz orbital dot sweep */
            hud->orbital_accum = 0.0f;
            orbital_tick = true;
        }
    }

    bool media_changed = false;
    int media_prog_q = (sys && show_media_pill) ? (int)(sys->media_progress * 400.0f) : 0;
    if (show_media_pill != hud->had_media) media_changed = true;
    else if (show_media_pill && sys) {
        if (sys->media_playing != hud->last_media_playing ||
            media_prog_q != hud->last_media_prog_q ||
            strcmp(sys->media_title, hud->last_media_title) != 0) {
            media_changed = true;
        } else if (sys->media_playing && audio) {
            hud->fft_accum += (float)dt;
            if (hud->fft_accum >= 0.055f) { /* ~18 Hz silky FFT bar refresh instead of 144 Hz */
                hud->fft_accum = 0.0f;
                media_changed = true;
            }
        }
    }

    bool overlay_visible = show_lab || show_placard;
    bool telemetry_visible = overlay_visible || (g > 0.02f);
    hud->telemetry_elapsed = telemetry_visible ? hud->telemetry_elapsed + (float)dt : 0;
    bool telemetry_tick = hud->telemetry_elapsed >= (show_lab ? 0.20f : 0.50f);
    bool overlay_changed = show_lab != hud->had_lab || show_placard != hud->had_placard;
    bool refresh_telemetry = telemetry_visible &&
                             (telemetry_tick || overlay_changed || current_world != hud->telemetry_world);
    if (refresh_telemetry) {
        /* Read CPU-side copy of the exact frame uniforms without stalling the GL pipeline. */
        if (pipe->frame_index) hud->telemetry = pipe->last_globals;
        hud->telemetry_elapsed = 0;
        hud->telemetry_world = current_world;
        hud->telemetry_gpu_ms = pipe->last_gpu_ms;
        if (show_placard && pipe->output_fbo && pipe->timer_primed && hud->telemetry_gpu_ms <= 0) {
            hud->telemetry_gpu_ms = fun_pipeline_finish_gpu_ms(pipe);
        }
    }
    bool drift_changed = (show_media_pill || show_focus_pill) &&
                         (drift_x != hud->last_burnin_dx || drift_y != hud->last_burnin_dy);
    bool need_redraw = refresh_telemetry || overlay_changed || drift_changed || hud->dirty || anim_moving || clock_key != hud->last_clock ||
                       media_changed || show_focus_pill != hud->had_focus || has_err != hud->had_error ||
                       has_err || orbital_tick || (clock_visible && min_tick) || (need_sec && sec_tick);
    if (need_redraw) {
        hud->hit_count = 0;
        hud->nav.count = 0;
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

        /* A. Adaptive-Luminance Bespoke & Multi-Style Clock */
        float clock_a = (1.0f - g * 1.6f) * hud_vis;
        if (clock_visible && !show_lab && clock_a > 0.01f) {
            hud_clock_hud(hud, ctrl, sys, wm, clk_zone, clock_a);
        }

        /* B. Adaptive Frosted Media Pill (Obsidian on dark worlds, Ivory on bright worlds) */
        if (show_media_pill) {
            float ma = media_alpha;
            float accent[4] = {
                hud->theme.accent[0], hud->theme.accent[1], hud->theme.accent[2], 1.0f
            };
            if (sys->media_accent[0] + sys->media_accent[1] + sys->media_accent[2] > 0.1f) {
                accent[0] = sys->media_accent[0];
                accent[1] = sys->media_accent[1];
                accent[2] = sys->media_accent[2];
            }
            if (mdk > 0.5f) {
                accent[0] *= 0.62f; accent[1] *= 0.58f; accent[2] *= 0.48f;
            }
            float m_fg[4] = {
                hud->theme.text_primary[0] * (1.0f - mdk) + 0.09f * mdk,
                hud->theme.text_primary[1] * (1.0f - mdk) + 0.10f * mdk,
                hud->theme.text_primary[2] * (1.0f - mdk) + 0.13f * mdk,
                hud->theme.text_primary[3],
            };
            float m_sub[4] = {
                hud->theme.text_secondary[0] * (1.0f - mdk) + 0.28f * mdk,
                hud->theme.text_secondary[1] * (1.0f - mdk) + 0.30f * mdk,
                hud->theme.text_secondary[2] * (1.0f - mdk) + 0.34f * mdk,
                hud->theme.text_secondary[3],
            };

            float ctrl_w = 104.0f * s;
            float eq_w = (audio && sys->media_playing) ? 42.0f * s : 6.0f * s;
            float text_x = mp_x + (pipe->has_album_art ? 74 * s : 22 * s);
            float text_w = mp_w - (text_x - mp_x) - ctrl_w - eq_w - 20 * s;
            char tf[96], af[96];
            snprintf(tf, sizeof(tf), "%s SemiBold %.1fpx", hud->theme.font_display, 14.5f * s);
            snprintf(af, sizeof(af), "%s Regular %.1fpx", hud->theme.font_display, 12.2f * s);
            hud_draw_pango_text(cr, tf, sys->media_title, text_x, mp_y + (sys->media_artist[0] ? 13 : 25) * s, text_w,
                            PANGO_ALIGN_LEFT, m_fg, ma, false);
            hud_draw_pango_text(cr, af, sys->media_artist, text_x, mp_y + 36 * s, text_w, PANGO_ALIGN_LEFT,
                            m_sub, ma, false);

            float cx0 = mp_x + mp_w - ctrl_w - eq_w - 10 * s;
            draw_media_controls(hud, cx0, mp_y + 34.0f * s, s, ma, sys->media_playing, accent, m_fg);

            if (audio && sys->media_playing) {
                float bx = mp_x + mp_w - eq_w - 4 * s;
                float by = mp_y + 34.0f * s;
                for (int b = 0; b < 6; ++b) {
                    float v = audio->bands[b * 8 + 3];
                    float bh = (4.0f + fminf(1.0f, v * 1.4f) * 20.0f) * s;
                    hud_rounded_rect_path(cr, bx + b * 5.0f * s, by - bh * 0.5f, 2.5f * s, bh, 1.25f * s);
                    hud_ink(cr, accent, 0.88 * ma);
                    cairo_fill(cr);
                }
            }

            if (sys->media_progress > 0.001f) {
                float px0 = mp_x + 22 * s, pw = mp_w - 44 * s, py0 = mp_y + mp_h - 8 * s;
                hud_rounded_rect_path(cr, px0, py0, pw, 2.5f * s, 1.25f * s);
                hud_ink(cr, m_fg, 0.16 * ma);
                cairo_fill(cr);
                hud_rounded_rect_path(cr, px0, py0, fmaxf(3.0f * s, pw * sys->media_progress), 2.5f * s, 1.25f * s);
                hud_ink(cr, accent, 0.90 * ma);
                cairo_fill(cr);
            }
        }

        /* B2. Pointer-reveal top-right corner bar: Browse · Settings · ? · Hide */
        if (hud->chrome_anim > 0.02f) {
            float ca = hud->chrome_anim;
            char qf[96];
            snprintf(qf, sizeof qf, "%s Medium %.1fpx", hud->theme.font_display, fmaxf(11.5f, 12.5f * s));
            const float fracs[] = {0.30f, 0.32f, 0.14f, 0.24f};
            const char *labels[] = {"Browse", "Settings", "?", "Hide"};
            const int kinds[] = {14, HIT_OPEN_SETTINGS, HIT_HELP_OPEN, 13};
            float bx = qb_x;
            for (int i = 0; i < 4; ++i) {
                float bw = qb_w * fracs[i];
                bool hot = hud_hovered(hud, bx, qb_y, bw, qb_h);
                hud_draw_pango_text(cr, qf, labels[i], bx + 2 * s, qb_y + (qb_h - 14.0f * s) * 0.5f, bw - 4 * s,
                                    PANGO_ALIGN_CENTER, hot ? hud->theme.accent : hud->theme.text_primary,
                                    ca * 0.94f, false);
                hud_add_hit(hud, bx, qb_y, bw, qb_h, kinds[i], 0);
                if (i < 3) {
                    hud_ink(cr, hud->theme.text_primary, 0.15 * ca);
                    hud_line(cr, floorf(bx + bw) + 0.5f, qb_y + 10 * s, floorf(bx + bw) + 0.5f, qb_y + qb_h - 10 * s, 1.0);
                }
                bx += bw;
            }
        }

        /* B3. First-run quiet bottom-center editorial hint pill */
        if (hint_alpha > 0.01f) {
            char hf[96];
            snprintf(hf, sizeof hf, "%s Medium %.1fpx", hud->theme.font_display, fmaxf(11.5f, 12.5f * s));
            hud_draw_pango_text(cr, hf, "G Browse  ·  / Search  ·  ? Keys  ·  Esc Quit",
                                hint_x + 12 * s, hint_y + (hint_h - 14.0f * s) * 0.5f, hint_w - 24 * s,
                                PANGO_ALIGN_CENTER, hud->theme.text_primary, hint_alpha * 0.88f, false);
        }

        /* C. Pomodoro Focus Ring Content */
        if (show_focus_pill) {
            float fa = focus_alpha;
            float prog = (ctrl->focus_total_sec > 1.0)
                             ? (float)(1.0 - ctrl->focus_remaining_sec / ctrl->focus_total_sec)
                             : 0.0f;
            float r = 17.0f * s;
            float rcx = fp_x + 32.0f * s;
            float rcy = fp_y + fp_h * 0.5f;
            cairo_set_line_width(cr, 3.0 * s);
            cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.16 * fa);
            cairo_arc(cr, rcx, rcy, r, 0, M_PI * 2.0);
            cairo_stroke(cr);
            cairo_set_source_rgba(cr, hud->theme.accent[0], hud->theme.accent[1], hud->theme.accent[2], 0.95 * fa);
            cairo_arc(cr, rcx, rcy, r, -M_PI * 0.5, -M_PI * 0.5 + prog * M_PI * 2.0);
            cairo_stroke(cr);

            int rem = (int)ceil(fmax(0.0, ctrl->focus_remaining_sec));
            char fstr[32], ff[96];
            snprintf(fstr, sizeof(fstr), "%02d:%02d", rem / 60, rem % 60);
            snprintf(ff, sizeof(ff), "%s Medium %.1fpx", hud->theme.font_mono, 20.0f * s);
            hud_draw_pango_text(cr, ff, fstr, fp_x + 62.0f * s, fp_y + 18.0f * s, 110.0f * s, PANGO_ALIGN_LEFT,
                            hud->theme.text_primary, fa, false);
        }

        /* D. World Switch Toast Content */
        if (hud->toast_anim > 0.01f) {
            char tf[96], sf[96];
            snprintf(tf, sizeof(tf), "%s SemiBold %.1fpx", hud->theme.font_display, 18.0f * s);
            snprintf(sf, sizeof(sf), "%s Regular %.1fpx", hud->theme.font_display, 13.0f * s);
            hud_draw_pango_text(cr, tf, hud->toast_title, tx + 24.0f * s, ty + 11 * s, tw - 48.0f * s, PANGO_ALIGN_CENTER,
                            hud->theme.text_primary, hud->toast_anim, false);
            hud_draw_pango_text(cr, sf, hud->toast_sub[0] ? hud->toast_sub : hud->toast_cat, tx + 24.0f * s, ty + 37 * s,
                            tw - 48.0f * s, PANGO_ALIGN_CENTER, hud->theme.accent, hud->toast_anim, false);
        }

        /* E. Hot-Reload Error Banner Content */
        if (has_err) {
            char ef[96];
            snprintf(ef, sizeof(ef), "%s Medium %.1fpx", hud->theme.font_mono, 12.5f * s);
            hud_draw_pango_text(cr, ef, gpu->last_error, W * 0.15f + 20.0f * s, 38.0f * s, W * 0.70f - 40.0f * s,
                            PANGO_ALIGN_LEFT, hud->theme.text_primary, 0.96f, false);
        }

        /* F. Full Real-Time Frosted-Glass Gallery & Slide-Out Inspector */
        if (g > 0.02f) {
            float slide_y = (1.0f - g) * 28.0f * s;
            float slide_x = (1.0f - g) * 36.0f * s;
            if (compact) {
                float py0 = main_y + slide_y;
                float pad_x = 16.0f;
                /* Crisp segmented top mode bar: Browse | Settings | Search / | × */
                float seg_w = fminf(204.0f, (main_w - 2 * pad_x) * 0.56f);
                float seg_h = 30.0f;
                float seg_y = py0 + (mode_bar_h - seg_h) * 0.5f;
                float seg_x = main_x + pad_x;
                hud_rounded_rect_path(cr, seg_x, seg_y, seg_w, seg_h, seg_h * 0.5f);
                hud_ink(cr, hud->theme.text_primary, 0.08 * g);
                cairo_fill(cr);
                const char *mode_labels[] = {"Browse", "Settings"};
                char mf[96];
                snprintf(mf, sizeof mf, "%s SemiBold %.1fpx", hud->theme.font_display, 12.5f);
                for (int m = 0; m < 2; ++m) {
                    float mx0 = seg_x + m * (seg_w * 0.5f) + 2;
                    float mw0 = seg_w * 0.5f - 4;
                    bool on = (hud->compact_pane == m);
                    bool hot = hud_hovered(hud, mx0, seg_y, mw0, seg_h);
                    if (on) {
                        hud_rounded_rect_path(cr, mx0, seg_y + 2, mw0, seg_h - 4, (seg_h - 4) * 0.5f);
                        hud_ink(cr, hud->theme.accent, 0.94 * g);
                        cairo_fill(cr);
                    }
                    const float dark[] = {0.08f, 0.07f, 0.055f, 1.0f};
                    hud_draw_pango_text(cr, mf, mode_labels[m], mx0, seg_y + 7.5f, mw0, PANGO_ALIGN_CENTER,
                                        on ? dark : (hot ? hud->theme.accent : hud->theme.text_primary), g, false);
                    hud_add_hit(hud, mx0, seg_y, mw0, seg_h, HIT_COMPACT_PANE, m);
                }
                /* Compact Close × button & Search / button on right */
                float cl_sz = 30.0f;
                float cl_x = main_x + main_w - pad_x - cl_sz;
                bool cl_hot = hud_hovered(hud, cl_x, seg_y, cl_sz, cl_sz);
                hud_rounded_rect_path(cr, cl_x, seg_y, cl_sz, cl_sz, cl_sz * 0.5f);
                hud_ink(cr, hud->theme.text_primary, (cl_hot ? 0.18f : 0.08f) * g);
                cairo_fill(cr);
                hud_ink(cr, hud->theme.text_primary, g);
                float ccx = cl_x + cl_sz * 0.5f, ccy = seg_y + cl_sz * 0.5f;
                hud_line(cr, ccx - 4.5, ccy - 4.5, ccx + 4.5, ccy + 4.5, 1.5);
                hud_line(cr, ccx - 4.5, ccy + 4.5, ccx + 4.5, ccy - 4.5, 1.5);
                hud_add_hit(hud, cl_x, seg_y, cl_sz, cl_sz, 16, 0);

                float sr_w = 82.0f, sr_x = cl_x - sr_w - 8.0f;
                bool sr_hot = hud_hovered(hud, sr_x, seg_y, sr_w, seg_h);
                hud_rounded_rect_path(cr, sr_x, seg_y, sr_w, seg_h, seg_h * 0.5f);
                hud_ink(cr, hud->theme.text_primary, (sr_hot ? 0.15f : 0.07f) * g);
                cairo_fill(cr);
                snprintf(mf, sizeof mf, "%s Medium %.1fpx", hud->theme.font_display, 12.0f);
                hud_draw_pango_text(cr, mf, "Search /", sr_x, seg_y + 8.0f, sr_w, PANGO_ALIGN_CENTER,
                                    sr_hot ? hud->theme.accent : hud->theme.text_primary, g, false);
                hud_add_hit(hud, sr_x, seg_y, sr_w, seg_h, 29, 0);

                hud_ink(cr, hud->theme.text_primary, 0.12 * g);
                hud_line(cr, main_x + pad_x, floorf(py0 + mode_bar_h) + 0.5f,
                         main_x + main_w - pad_x, floorf(py0 + mode_bar_h) + 0.5f, 1.0);

                if (hud->compact_pane == 0) {
                    hud_gallery(hud, pipe, cat, current_world, main_x + pad_x, py0 + mode_bar_h,
                                main_w - 2 * pad_x, main_h - mode_bar_h);
                } else {
                    hud->card_quad_count = 0;
                    hud_inspector(hud, main_x + pad_x, py0 + mode_bar_h,
                                  main_w - 2 * pad_x, main_h - mode_bar_h, wm, cat, ctrl, sys,
                                  fps_actual, pipe->last_gpu_ms);
                }
            } else {
                hud_gallery(hud, pipe, cat, current_world, main_x + 30 * s, main_y + slide_y, main_w - 60 * s, main_h);
                hud_inspector(hud, insp_x + slide_x + 24 * s, main_y + slide_y, insp_w - 48 * s, main_h, wm, cat, ctrl, sys,
                          fps_actual, pipe->last_gpu_ms);
            }
        } else {
            hud->card_quad_count = 0;
        }

        if (overlay_visible) {
            float padding = 24*s;
            float v = fminf(s, (panel_h - 2*padding) / (show_lab ? 656 : 206));
            Inspector overlay = {hud, cr, &hud->theme, panel_x + padding, panel_y + padding,
                                 panel_w - 2*padding, s, v, 1, show_lab};
            hud_add_hit(hud, panel_x, panel_y, panel_w, panel_h, show_lab ? HIT_LAB : HIT_PLACARD, 0);
            cairo_save(cr);
            cairo_rectangle(cr, panel_x, panel_y, panel_w, panel_h);
            cairo_clip(cr);
            if (show_lab) world_lab(&overlay, ctrl, sys, audio, &hud->telemetry, &pipe->pass_prof);
            else museum_placard(&overlay, wm, ctrl);
            cairo_restore(cr);
        }
        hud->had_lab = show_lab;
        hud->had_placard = show_placard;
        hud->last_burnin_dx = drift_x;
        hud->last_burnin_dy = drift_y;

        /* G. Instant Command Palette ('/' or Ctrl+K) */
        if (hud->palette_anim > 0.02f) {
            hud_draw_command_palette(hud, cat, current_world, pal_x, pal_y, pal_w, pal_h);
        }

        /* H. Keyboard Shortcuts Help Overlay ('?' / F1) */
        if (hud->help_anim > 0.02f) {
            draw_help_overlay(hud, help_x, help_y, help_w, help_h);
        }

        hud->last_clock = clock_key;
        hud->had_media = show_media_pill;
        hud->had_focus = show_focus_pill;
        hud->had_error = has_err;
        hud->last_gallery_anim = g;
        hud->last_palette_anim = hud->palette_anim;
        hud->last_help_anim = hud->help_anim;
        hud->last_hint_alpha = hint_alpha;
        hud->had_crossfade = crossfading;
        hud->last_toast_anim = hud->toast_anim;
        hud->last_zen_anim = hud->zen_anim;
        hud->last_chrome_anim = hud->chrome_anim;
        hud->last_media_vis = hud->media_vis_anim;
        hud->last_scroll_y = hud->scroll_y;
        hud->last_media_playing = (sys && sys->media_playing);
        hud->last_media_prog_q = media_prog_q;
        snprintf(hud->last_media_title, sizeof hud->last_media_title, "%s", (sys && show_media_pill) ? sys->media_title : "");
        hud_upload_cairo_surface(hud);
        hud->last_sec = sys ? sys->second : -1;
        hud->last_min = sys ? sys->minute : -1;
        hud->dirty = false;
    }

    /* ----------------------------------------------------------------------
       3. COMPOSITE GPU CARD THUMBNAILS + ALBUM ART + PANGOCAIRO OVERLAY
       ---------------------------------------------------------------------- */
    if (g > 0.02f && hud->card_quad_count > 0) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, hud->height - (int)hud->card_clip_bottom, hud->width,
                  (int)(hud->card_clip_bottom - hud->card_clip_top));
        for (int ci = 0; ci < hud->card_quad_count; ++ci) {
            const CardQuad *cq = &hud->card_quads[ci];
            GLuint qtex = cq->active ? hud_live_preview(hud, pipe) : cq->tex;
            if (qtex) fun_pipeline_draw_quad_tex(pipe, qtex, cq->x, cq->y, cq->w, cq->h, g, cq->r);
        }
        glDisable(GL_SCISSOR_TEST);
    }

    if (show_media_pill && pipe->has_album_art && pipe->tex_album_art) {
        fun_pipeline_draw_quad_tex(pipe, pipe->tex_album_art, mp_x + 12 * s, mp_y + 11 * s, 50.0f * s, 50.0f * s,
                                   media_alpha, 12 * s);
    }

    /* Only composite Cairo overlay texture if anything could be visible (zero draw in Zen Mode!) */
    if (hud_vis > 0.005f || g > 0.005f || hud->palette_anim > 0.005f || hud->help_anim > 0.005f || has_err) {
        fun_pipeline_draw_quad_tex(pipe, hud->overlay_tex, 0.0f, 0.0f, W, H, 1.0f, 0.0f);
    }
}

