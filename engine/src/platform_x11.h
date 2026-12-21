#ifndef FUN_PLATFORM_X11_H
#define FUN_PLATFORM_X11_H

#include <SDL2/SDL.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

uint8_t *capture_x11_curtain(int x, int y, int w, int h);
void attach_x11_wallpaper_layer(SDL_Window *win, int x, int y, int w, int h);
void finalize_x11_wallpaper_layer(SDL_Window *win, int x, int y, int w, int h);
typedef struct FunX11Occlusion {
    bool occluded;
    char reason[128];
    int covering_windows;
} FunX11Occlusion;

void x11_detect_wm_name(SDL_Window *win, char *out, size_t cap);
void x11_activate_window(SDL_Window *win);
void x11_set_window_cursor_hidden(SDL_Window *win, bool hidden);
bool x11_dpms_is_off(SDL_Window *win);
bool x11_window_fully_occluded(SDL_Window *win);
bool x11_output_occluded(SDL_Window *self_win, const SDL_Window *const *all_self_wins,
                         int self_count, FunX11Occlusion *info);
void x11_subscribe_root_events(SDL_Window *win);
bool x11_poll_root_stack_changed(SDL_Window *win);
bool x11_desktop_occluded(SDL_Window *self_win);
int find_primary_display(SDL_Rect *bounds);

#endif
