#ifndef FUN_PLATFORM_WAYLAND_H
#define FUN_PLATFORM_WAYLAND_H

#include <EGL/egl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct FunWaylandProbe {
    bool wayland_available, layer_shell_available, egl_available;
    int output_count;
    char compositor[96], occlusion_mode[64], detail[256];
} FunWaylandProbe;

typedef struct FunWaylandOutput {
    uint32_t wl_name;
    struct wl_output *output;
    struct wl_surface *surface;
    struct zwlr_layer_surface_v1 *layer_surface;
    struct wl_egl_window *egl_window;
    EGLSurface egl_surface;
    struct wl_callback *frame_cb;
    int logical_w, logical_h, scale, pixel_w, pixel_h;
    bool configured, closed, frame_ready, needs_redraw, occluded;
    char name[64];
} FunWaylandOutput;

typedef struct FunWaylandApp FunWaylandApp;

/* True when the native wallpaper backend is usable. Diagnostics also on failure. */
bool fun_wayland_probe(FunWaylandProbe *out, bool check_egl);
FunWaylandApp *fun_wayland_wallpaper_create(bool primary_only, char *err_buf, size_t err_cap);
void fun_wayland_wallpaper_destroy(FunWaylandApp *app);
int fun_wayland_wallpaper_fd(const FunWaylandApp *app);
bool fun_wayland_wallpaper_dispatch(FunWaylandApp *app);
/* Re-enumerate after dispatch. Skip outputs awaiting their first configure. */
int fun_wayland_wallpaper_output_count(const FunWaylandApp *app);
FunWaylandOutput *fun_wayland_wallpaper_output(FunWaylandApp *app, int idx);
bool fun_wayland_wallpaper_make_current(FunWaylandApp *app, int output_idx);
void fun_wayland_wallpaper_present(FunWaylandApp *app, int output_idx, bool request_next_frame);
void fun_wayland_wallpaper_kick_frame(FunWaylandApp *app, int output_idx);
bool fun_wayland_wallpaper_check_compositor_occluded(FunWaylandApp *app, char *reason_buf, size_t reason_cap);
void fun_wayland_wallpaper_info(const FunWaylandApp *app, char *wm_buf, size_t wm_cap,
                                char *occ_mode_buf, size_t occ_cap);
#endif
