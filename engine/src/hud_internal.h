#ifndef FUN_HUD_INTERNAL_H
#define FUN_HUD_INTERNAL_H

#include "hud_ui.h"
#include "png_io.h"

#include <cairo/cairo.h>
#include <pango/pangocairo.h>
#include <ctype.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <sys/stat.h>

/* Inspector targets use the same geometry for pointer and keyboard navigation.
   Keep offscreen targets in order so keyboard focus can reveal them. */
typedef enum {
    NO_LIST, TUNE, RESET, SUN, TOUCH, WEATHER, SOUND, AUDIO_REACTIVE, CLOCK, FORMAT, SUBTLE, AMBER,
    VINYL, MEDIA, FOCUS, ZEN, ROTATE, ORDER, ROTATE_NOW, START_SAVER, PACING, DISPLAYS, WALLPAPER,
    CAFFEINE, AMBIENT_BG, OPEN_TOUR, OPEN_HELP, COPY_DIAGNOSTICS, RESET_ALL_PREFS, OPEN_LAB,
    BROWSE_FAVS, PICK_SOUND, PICK_LAYER2, PICK_FACE, PICK_POSITION, PICK_PLAYLIST, PICK_COMPANION,
    OPEN_LIST, TERRARIUM, FRESH_SEED, ROOM_LIGHT, AMBILIGHT, QUIET_FANS,
    BATTERY_ECO, UI_CLICKS, LAB_SPLIT, FORK_WORLD, EXPORT_4K, EXPORT_MP4,
    IDLE_ENABLE, IDLE_DELAY, ADV_TOGGLE
} Control;

typedef enum { ZONE_CHIPS = 0, ZONE_GRID = 1, ZONE_INSPECTOR = 2 } FocusZone;

typedef struct {
    float x, y, w, h;
    Control action;
    int arg;
    float value;
} Target;

typedef struct {
    Target items[FUN_MAX_WORLDS + 16];
    int count, focus, parent_focus;
    Control list;
    float top, bottom, extent, parent_scroll;
    float bar_x, thumb_y, thumb_h, grab;
    bool dragging_bar, opening_list;
} Navigation;

typedef struct CardQuad {
    float  x, y, w, h, r;
    int    world_idx;
    bool   active;
    GLuint tex;
} CardQuad;

enum { SLIDER_PAIR_LUMA = 5, SLIDER_LAB_SPLIT, SLIDER_LAYER2_VOL };
enum {
    HIT_PLACARD = 31, HIT_PLACARD_CLOSE, HIT_LAB_CLOSE, HIT_LAB_ACTION, HIT_LAB_SLIDER, HIT_LAB,
    HIT_HELP_OPEN = 35, HIT_COMPACT_PANE = 36, HIT_HELP_CLOSE = 37,
    HIT_HELP_BACKDROP = 38, HIT_OPEN_SETTINGS = 39,
    HIT_TOUR_BACKDROP = 40, HIT_TOUR_SKIP = 41, HIT_TOUR_BACK = 42, HIT_TOUR_NEXT = 43,
    HIT_TOUR_DOT = 44, HIT_TOUR_PLAYLIST = 45, HIT_TOUR_ROTATE = 46,
    HIT_TOUR_IDLE_TOGGLE = 47, HIT_TOUR_IDLE_DELAY = 48, HIT_TOUR_SOUND_TOGGLE = 49,
    HIT_EMPTY_CURATED = 50, HIT_EMPTY_FAV_CURRENT = 51, HIT_EMPTY_SHOW_ALL = 52,
    HIT_PALETTE_CLEAR = 53, HIT_SNOOZE_RESUME = 54
};

typedef struct RectHit {
    float x, y, w, h;
    /* Gallery category/card 0–1, media 10–12, Zen/gallery 13–14,
       inspector tab/close 15–16, favorite 17, back 18, palette 29–30. */
    int kind;
    int arg;
} RectHit;

struct FunHUD {
    int width;
    int height;
    float scale;
    FunUITheme theme;

    /* Smooth spring-animated visibility [0..1] */
    bool gallery_open;
    float gallery_anim;
    float zen_anim;          /* 0 = visible HUD, 1 = completely hidden Zen Mode */
    float chrome_idle_sec;   /* seconds since last mouse move for auto-quiet corner buttons */
    float chrome_anim;       /* 0 = hidden, 1 = visible quick corner buttons */
    float media_pause_sec;   /* seconds media has been paused (for Playing-only auto-fade) */
    float media_vis_anim;    /* 0 = hidden, 1 = visible media pill */
    float clock_dark_ink;    /* 0 = ivory ink (dark bg), 1 = deep charcoal ink (bright bg) */
    bool  clock_low_contrast;/* true when local 3x3 luminance variance or mid-tone needs soft scrim */
    float media_dark_ink;    /* 0 = obsidian glass, 1 = frosted ivory glass over bright worlds */
    uint32_t luma_sample_frame;
    float toast_timer;
    float toast_width;
    float toast_anim;
    char toast_title[96];
    char toast_sub[160];
    char toast_cat[64];
    char last_media_player[64];

    /* Gallery & Inspector navigation */
    int active_category;
    int inspector_tab;       /* 0 = Scene, 1 = Look, 2 = System */
    int compact_pane;        /* 0 = Browse, 1 = Settings (used when W < 1020) */
    bool adv_open[3];        /* collapsed Advanced sections per Inspector tab */
    float scroll_y;
    float scroll_target;
    float insp_scroll_y;
    float insp_scroll_target;
    float insp_box_x, insp_box_y, insp_box_w, insp_box_h;
    Navigation nav;
    FocusZone focus_zone;
    int focused_chip;
    int focused_grid_pos;
    bool keyboard_active;
    int last_grid_count;
    int last_grid_cols;
    int last_grid_visible[FUN_MAX_WORLDS];
    float last_grid_top, last_grid_bottom, last_grid_ch, last_grid_gap;
    float thumb_retry_timer;
    float mouse_x, mouse_y;
    GLuint preview_tex, preview_fbo;
    uint32_t last_frame;
    int dragging_slider;

    /* Keyboard Shortcuts Help Overlay ('?' / F1) & First-run Hint */
    bool  help_open;
    float help_anim;
    float last_help_anim;
    float first_run_hint_timer;
    float last_hint_alpha;
    bool  had_crossfade;

    /* Interactive First-Run Welcome Tour */
    bool  tour_open;
    float tour_anim;
    float last_tour_anim;
    int   tour_step;
    float reset_confirm_timer;
    int   last_snooze_min;
    bool  had_snooze_pill;

    /* Instant Command Palette ('/' or Ctrl+K) */
    bool  palette_open;
    float palette_anim;
    float last_palette_anim;
    char  palette_query[64];
    int   palette_sel;
    int   palette_match_kind[10]; /* 0=world, 1=action */
    int   palette_match_arg[10];
    int   palette_match_count;

    /* Interactive hitboxes rebuilt on layout */
    RectHit hits[256];
    int hit_count;
    CardQuad card_quads[FUN_MAX_WORLDS];
    int card_quad_count;
    float card_clip_top, card_clip_bottom;

    /* Fullscreen premultiplied RGBA8 Cairo overlay surface + GL texture */
    cairo_surface_t *surface;
    cairo_t *cr;
    GLuint overlay_tex;
    int surf_w;
    int surf_h;

    /* Cached redraw keys so idle HUD / Zen Mode / Gallery do zero wasted Cairo uploads */
    int last_sec;
    int last_min;
    int last_clock;
    int last_hover_idx;
    bool had_media, had_focus, had_error;
    bool last_media_playing;
    int last_media_prog_q;
    char last_media_title[160];
    float last_gallery_anim;
    float last_toast_anim;
    float last_zen_anim;
    float last_chrome_anim;
    float last_media_vis;
    float last_scroll_y;
    float fft_accum;
    float orbital_accum;
    double orbital_sec;
    int last_orbital_sec_int;
    bool had_placard, had_lab;
    float telemetry_elapsed;
    FunGlobalsUBO telemetry;
    double telemetry_gpu_ms;
    int telemetry_world;
    float last_burnin_dx, last_burnin_dy;
    bool dirty;
};

typedef struct FunClockSpec {
    FunClockStyle style;
    FunClockZone  zone;
    float         accent[3];
    const char   *label;
} FunClockSpec;

/* A single vertical flow. Horizontal dimensions scale with the type, while
   vertical spacing can tighten independently on short displays. */
typedef struct {
    FunHUD *hud;
    cairo_t *cr;
    const FunUITheme *theme;
    float x, y, w, s, v, alpha;
    bool lab;
} Inspector;


void hud_rounded_rect_path(cairo_t *cr, double x, double y, double w, double h, double r);
void hud_draw_pango_text(cairo_t *cr, const char *font_desc_str, const char *text, double x, double y,
                            double max_w, PangoAlignment align, const float col[4], double alpha_mul, bool shadow);
void hud_draw_pango_wrapped(cairo_t *cr, const char *font_desc_str, const char *text, double x, double y,
                            double max_w, PangoAlignment align, const float col[4], double alpha_mul, bool shadow);
void hud_draw_lull_emblem(cairo_t *cr, float cx, float cy, float r, const FunUITheme *t, float alpha);
void hud_upload_cairo_surface(FunHUD *hud);
void hud_add_hit(FunHUD *hud, float x, float y, float w, float h, int kind, int arg);
void hud_ink(cairo_t *cr, const float col[4], double alpha);
void hud_line(cairo_t *cr, double x, double y, double x2, double y2, double width);
void hud_halo(cairo_t *cr, float x, float y, float radius, const float color[4], float alpha);
void hud_focus_ring(cairo_t *cr, float x, float y, float w, float h, float r, float s, const float accent[4], float alpha);
bool hud_hovered(const FunHUD *hud, float x, float y, float w, float h);
int hud_execute_palette_action(FunHUD *hud, int action_id, FunWorldCatalog *cat,
                                  FunStudioControls *ctrl, const FunWorldMeta *wm, bool *changed);
void hud_build_palette_matches(FunHUD *hud, const FunWorldCatalog *cat);
int hud_gallery_category_count(void);
void hud_gallery(FunHUD *hud, FunPipeline *pipe, FunWorldCatalog *cat, int current, float x, float y, float w,
                    float h);
#ifndef LULL_ENGINE_LIB
int hud_gallery_key(FunHUD *hud, SDL_Keycode key, FunWorldCatalog *cat, bool *out_controls_changed);
#endif
void hud_select_playlist(FunStudioControls *ctrl, int index);
void hud_apply_slider(int id, float t, FunStudioControls *ctrl, FunWorldMeta *wm);
int hud_target_at(const FunHUD *hud);
void hud_leave_list(FunHUD *hud);
bool hud_activate(FunHUD *hud, Target t, FunStudioControls *c, FunWorldMeta *wm,
                     const FunWorldCatalog *cat);
#ifndef LULL_ENGINE_LIB
bool hud_inspector_key(FunHUD *hud, SDL_Keycode key, FunStudioControls *c,
                          FunWorldMeta *wm, const FunWorldCatalog *cat);
#endif
bool hud_drag_lab_slider(FunHUD *hud, FunStudioControls *ctrl, float x);
void hud_drag_bar(FunHUD *hud);
float hud_take(Inspector *p, float height);
void hud_caption(Inspector *p, const char *text, float x, float cy, float w, float size,
                    const char *weight, PangoAlignment align, const float *color);
void hud_label(Inspector *p, const char *text, float cy, float w);
void hud_note(Inspector *p, const char *text, float cy, float w);
void hud_fill(Inspector *p, float x, float y, float w, float h, float r, const float *color, float opacity);
void hud_rule(Inspector *p, float cy);
void hud_section(Inspector *p, const char *name, bool first);
void hud_button(Inspector *p, float cy, const char *text, Control action, int arg);
void hud_toggle(Inspector *p, const char *name, const char *sub, Control action, bool on);
void hud_fader(Inspector *p, const char *name, const char *text, float amount, int id);
void hud_inspector(FunHUD *hud, float x, float y, float w, float h, const FunWorldMeta *world,
                      const FunWorldCatalog *cat, const FunStudioControls *ctrl, const FunLiveState *sys,
                      double fps, double ms);
void hud_resolve_signature_spec(const FunWorldMeta *wm, FunClockSpec *out);
const char *hud_clock_style_label(FunClockStyle st);
FunClockStyle hud_resolve_clock_style(const FunStudioControls *ctrl, const FunWorldMeta *wm);
FunClockZone hud_resolve_clock_zone(const FunStudioControls *ctrl, const FunWorldMeta *wm);
void hud_clock_hud(FunHUD *hud, const FunStudioControls *ctrl, const FunLiveState *sys,
                      const FunWorldMeta *wm, FunClockZone zone, float alpha);


void hud_draw_command_palette(FunHUD *hud, const FunWorldCatalog *cat, int current_world,
                                 float px, float py, float pw, float ph);
GLuint hud_live_preview(FunHUD *hud, FunPipeline *pipe);

#endif
