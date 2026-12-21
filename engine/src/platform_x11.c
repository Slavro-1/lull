#include "platform_x11.h"
#include <SDL2/SDL_syswm.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/extensions/shape.h>
#include <X11/extensions/dpms.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

typedef struct MotifHints {
    unsigned long flags;
    unsigned long functions;
    unsigned long decorations;
    long          input_mode;
    unsigned long status;
} MotifHints;

static void send_ewmh_state(Display *dpy, Window xw, Atom a1, Atom a2) {
    XEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = xw;
    ev.xclient.message_type = XInternAtom(dpy, "_NET_WM_STATE", False);
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 1; /* _NET_WM_STATE_ADD */
    ev.xclient.data.l[1] = (long)a1;
    ev.xclient.data.l[2] = (long)a2;
    ev.xclient.data.l[3] = 1;
    XSendEvent(dpy, DefaultRootWindow(dpy), False,
               SubstructureRedirectMask | SubstructureNotifyMask, &ev);
}

static void send_ewmh_all_desktops(Display *dpy, Window xw) {
    unsigned long all_desk = 0xFFFFFFFFUL;
    Atom desktop_atom = XInternAtom(dpy, "_NET_WM_DESKTOP", False);
    XChangeProperty(dpy, xw, desktop_atom, XA_CARDINAL, 32, PropModeReplace,
                    (unsigned char *)&all_desk, 1);
    XEvent ev;
    memset(&ev, 0, sizeof(ev));
    ev.xclient.type = ClientMessage;
    ev.xclient.window = xw;
    ev.xclient.message_type = desktop_atom;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = (long)all_desk;
    ev.xclient.data.l[1] = 1;
    XSendEvent(dpy, DefaultRootWindow(dpy), False,
               SubstructureRedirectMask | SubstructureNotifyMask, &ev);
}

static int g_curtain_x11_err = 0;

static int curtain_x11_err_handler(Display *dpy, XErrorEvent *ev) {
    (void)dpy;
    (void)ev;
    g_curtain_x11_err = 1;
    return 0;
}

uint8_t *capture_x11_curtain(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0 || w > 7680 || h > 4320) return NULL;
    /* XWayland root windows cannot read Wayland compositor pixels and throw BadMatch. */
    const char *wl = getenv("WAYLAND_DISPLAY");
    const char *stype = getenv("XDG_SESSION_TYPE");
    if ((wl && wl[0]) || (stype && strcmp(stype, "wayland") == 0)) return NULL;
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) return NULL;
    Window root = DefaultRootWindow(dpy);
    XWindowAttributes wa;
    if (!XGetWindowAttributes(dpy, root, &wa) || x < 0 || y < 0 || x + w > wa.width || y + h > wa.height) {
        XCloseDisplay(dpy);
        return NULL;
    }
    g_curtain_x11_err = 0;
    XErrorHandler prev_handler = XSetErrorHandler(curtain_x11_err_handler);
    XImage *img = XGetImage(dpy, root, x, y, (unsigned)w, (unsigned)h, AllPlanes, ZPixmap);
    XSync(dpy, False);
    XSetErrorHandler(prev_handler);
    if (!img || g_curtain_x11_err) {
        if (img) XDestroyImage(img);
        XCloseDisplay(dpy);
        return NULL;
    }
    uint8_t *rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    if (rgba) {
        for (int py = 0; py < h; ++py) {
            uint8_t *dst = rgba + (size_t)py * (size_t)w * 4;
            for (int px = 0; px < w; ++px) {
                unsigned long p = XGetPixel(img, px, py);
                dst[px * 4 + 0] = (uint8_t)((p & img->red_mask) >> 16);
                dst[px * 4 + 1] = (uint8_t)((p & img->green_mask) >> 8);
                dst[px * 4 + 2] = (uint8_t)(p & img->blue_mask);
                dst[px * 4 + 3] = 255;
            }
        }
    }
    XDestroyImage(img);
    XCloseDisplay(dpy);
    return rgba;
}

static unsigned long *property(Display *d, Window w, const char *key, Atom type,
                               unsigned long *count) {
    Atom actual;
    int format;
    unsigned long after;
    unsigned char *data = NULL;
    *count = 0;
    if (XGetWindowProperty(d, w, XInternAtom(d, key, False), 0, 65536, False, type,
                           &actual, &format, count, &after, &data) == Success &&
        actual == type && format == 32 && !after && *count) return (unsigned long *)data;
    XFree(data);
    *count = 0;
    return NULL;
}

static uint32_t cardinal(Display *d, Window w, const char *key, uint32_t fallback) {
    unsigned long n;
    unsigned long *p = property(d, w, key, XA_CARDINAL, &n);
    uint32_t value = p ? (uint32_t)*p : fallback;
    XFree(p);
    return value;
}

static Window xid(const SDL_Window *win, Display **d) {
    SDL_SysWMinfo wm;
    SDL_VERSION(&wm.version);
    if (!win || !SDL_GetWindowWMInfo((SDL_Window *)win, &wm) || wm.subsystem != SDL_SYSWM_X11)
        return None;
    if (d) *d = wm.info.x11.display;
    return wm.info.x11.window;
}

void x11_activate_window(SDL_Window *win) {
    Display *d;
    Window w = xid(win, &d);
    if (!w) return;
    XWindowAttributes attrs;
    if (!XGetWindowAttributes(d, w, &attrs)) return;
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = w;
    ev.xclient.message_type = XInternAtom(d, "_NET_ACTIVE_WINDOW", False);
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 1;
    ev.xclient.data.l[1] = CurrentTime;
    XSendEvent(d, attrs.root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XMapRaised(d, w);
    XFlush(d);
}

/* The WM can destroy a client while its XID is still in the stacking list. */
static Display *query_display;
static XErrorHandler previous_error_handler;
static bool query_failed;

static int handle_query_error(Display *d, XErrorEvent *error) {
    if (d == query_display) {
        query_failed = true;
        return 0;
    }
    return previous_error_handler ? previous_error_handler(d, error) : 0;
}

static void begin_window_query(Display *d) {
    XSync(d, False);
    query_display = d;
    query_failed = false;
    previous_error_handler = XSetErrorHandler(handle_query_error);
}

static bool end_window_query(Display *d) {
    XSync(d, False);
    XSetErrorHandler(previous_error_handler);
    query_display = NULL;
    return !query_failed;
}

bool x11_dpms_is_off(SDL_Window *win) {
    Display *d;
    int event_base, error_base;
    CARD16 level;
    BOOL enabled;
    if (!xid(win, &d) || !DPMSQueryExtension(d, &event_base, &error_base)) return false;
    begin_window_query(d);
    bool off = DPMSInfo(d, &level, &enabled) && enabled && level != DPMSModeOn;
    return end_window_query(d) && off;
}

void x11_detect_wm_name(SDL_Window *win, char *out, size_t cap) {
    if (!out || !cap) return;
    snprintf(out, cap, "unknown");
    Display *d;
    if (!xid(win, &d)) return;
    unsigned long n;
    Window *check = property(d, DefaultRootWindow(d), "_NET_SUPPORTING_WM_CHECK", XA_WINDOW, &n);
    if (!check) return;
    const char *keys[] = {"_NET_WM_NAME", "WM_NAME"};
    for (int i = 0; i < 2; ++i) {
        XTextProperty text = {0};
        if (XGetTextProperty(d, *check, &text, XInternAtom(d, keys[i], False)) &&
            text.format == 8 && text.nitems) {
            snprintf(out, cap, "%s", (char *)text.value);
            XFree(text.value);
            break;
        }
        XFree(text.value);
    }
    XFree(check);
}

static void wallpaper_type(SDL_Window *win, Display *d, Window w) {
    char name[96];
    x11_detect_wm_name(win, name, sizeof name);
    bool plasma = !strncasecmp(name, "kwin", 4) || !strncasecmp(name, "plasma", 6) ||
                  (!strcmp(name, "unknown") && getenv("KDE_FULL_SESSION"));
    Atom type = XInternAtom(d, plasma ? "_NET_WM_WINDOW_TYPE_NORMAL" :
                                      "_NET_WM_WINDOW_TYPE_DESKTOP", False);
    XChangeProperty(d, w, XInternAtom(d, "_NET_WM_WINDOW_TYPE", False), XA_ATOM,
                    32, PropModeReplace, (unsigned char *)&type, 1);
}

void attach_x11_wallpaper_layer(SDL_Window *win, int x, int y, int w, int h) {
    SDL_SysWMinfo wm;
    SDL_VERSION(&wm.version);
    if (!SDL_GetWindowWMInfo(win, &wm) || wm.subsystem != SDL_SYSWM_X11) return;
    Display *dpy = wm.info.x11.display;
    Window xw = wm.info.x11.window;

    /* Remove any decorations via Motif hints */
    Atom motif = XInternAtom(dpy, "_MOTIF_WM_HINTS", False);
    MotifHints mh = { 2, 0, 0, 0, 0 };
    XChangeProperty(dpy, xw, motif, motif, 32, PropModeReplace, (unsigned char *)&mh, 5);

    wallpaper_type(win, dpy, xw);

    Atom st = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom states[4] = {
        XInternAtom(dpy, "_NET_WM_STATE_BELOW", False),
        XInternAtom(dpy, "_NET_WM_STATE_STICKY", False),
        XInternAtom(dpy, "_NET_WM_STATE_SKIP_TASKBAR", False),
        XInternAtom(dpy, "_NET_WM_STATE_SKIP_PAGER", False),
    };
    XChangeProperty(dpy, xw, st, XA_ATOM, 32, PropModeReplace, (unsigned char *)states, 4);

    unsigned long all_desk = 0xFFFFFFFFUL;
    XChangeProperty(dpy, xw, XInternAtom(dpy, "_NET_WM_DESKTOP", False), XA_CARDINAL, 32,
                    PropModeReplace, (unsigned char *)&all_desk, 1);

    /* Never accept keyboard focus or appear in Alt+Tab */
    XWMHints *wmh = XGetWMHints(dpy, xw);
    XWMHints hints;
    if (wmh) { hints = *wmh; XFree(wmh); } else { memset(&hints, 0, sizeof(hints)); }
    hints.flags |= InputHint;
    hints.input = False;
    XSetWMHints(dpy, xw, &hints);

    /* Explicitly allow KWin compositing so panels, blur, and window shadows blend cleanly above us. */
    unsigned long bypass_zero = 0;
    XChangeProperty(dpy, xw, XInternAtom(dpy, "_NET_WM_BYPASS_COMPOSITOR", False),
                    XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&bypass_zero, 1);
    /* Empty ShapeInput region = 100% click-through to desktop underneath */
    XShapeCombineRectangles(dpy, xw, ShapeInput, 0, 0, NULL, 0, ShapeSet, Unsorted);

    if (w > 0 && h > 0) XMoveResizeWindow(dpy, xw, x, y, (unsigned)w, (unsigned)h);
    XFlush(dpy);
}

void finalize_x11_wallpaper_layer(SDL_Window *win, int x, int y, int w, int h) {
    SDL_SysWMinfo wm;
    SDL_VERSION(&wm.version);
    if (!SDL_GetWindowWMInfo(win, &wm) || wm.subsystem != SDL_SYSWM_X11) return;
    Display *dpy = wm.info.x11.display;
    Window xw = wm.info.x11.window;

    wallpaper_type(win, dpy, xw);
    Atom a_below = XInternAtom(dpy, "_NET_WM_STATE_BELOW", False);
    Atom a_sticky = XInternAtom(dpy, "_NET_WM_STATE_STICKY", False);
    Atom a_skip_tb = XInternAtom(dpy, "_NET_WM_STATE_SKIP_TASKBAR", False);
    Atom a_skip_pg = XInternAtom(dpy, "_NET_WM_STATE_SKIP_PAGER", False);

    send_ewmh_state(dpy, xw, a_below, a_sticky);
    send_ewmh_state(dpy, xw, a_skip_tb, a_skip_pg);
    send_ewmh_all_desktops(dpy, xw);
    XShapeCombineRectangles(dpy, xw, ShapeInput, 0, 0, NULL, 0, ShapeSet, Unsorted);
    if (w > 0 && h > 0) XMoveResizeWindow(dpy, xw, x, y, (unsigned)w, (unsigned)h);
    XLowerWindow(dpy, xw);
    XSync(dpy, False);
}

static bool contains(const unsigned long *values, unsigned long n, unsigned long value) {
    for (unsigned long i = 0; i < n; ++i)
        if (values[i] == value) return true;
    return false;
}

static bool bounds(Display *d, Window w, SDL_Rect *r) {
    XWindowAttributes attrs;
    Window child;
    if (!XGetWindowAttributes(d, w, &attrs) || attrs.map_state != IsViewable ||
        attrs.class != InputOutput ||
        !XTranslateCoordinates(d, w, attrs.root, 0, 0, &r->x, &r->y, &child))
        return false;
    r->w = attrs.width;
    r->h = attrs.height;
    return r->w > 0 && r->h > 0;
}

/* _NET_CLIENT_LIST is mapping order. Compare reparented top-level frames
   against XQueryTree's bottom-to-top order when stacking data is absent. */
static Window frame_window(Display *d, Window w) {
    for (int depth = 0; depth < 32 && w; ++depth) {
        Window root, parent, *children = NULL;
        unsigned int n;
        if (!XQueryTree(d, w, &root, &parent, &children, &n)) return None;
        XFree(children);
        if (parent == root) return w;
        w = parent;
    }
    return None;
}

static Window *above(Display *d, Window self, unsigned long *n) {
    Window root = DefaultRootWindow(d);
    Window *list = property(d, root, "_NET_CLIENT_LIST_STACKING", XA_WINDOW, n);
    for (unsigned long i = 0; i < *n; ++i) {
        if (list[i] != self) continue;
        *n -= i + 1;
        memmove(list, list + i + 1, *n * sizeof *list);
        return list;
    }
    if (!list) list = property(d, root, "_NET_CLIENT_LIST", XA_WINDOW, n);
    Window frame = frame_window(d, self), r, parent, *children = NULL;
    unsigned int count;
    unsigned long kept = 0;
    if (list && frame && XQueryTree(d, root, &r, &parent, &children, &count)) {
        unsigned int pos = 0;
        while (pos < count && children[pos] != frame) ++pos;
        if (pos < count) {
            ++pos;
            for (unsigned long i = 0; i < *n; ++i)
                if (contains(children + pos, count - pos, frame_window(d, list[i])))
                    list[kept++] = list[i];
        }
        XFree(children);
    }
    *n = kept;
    return list;
}

static bool covers(SDL_Rect target, SDL_Rect rect) {
    SDL_Rect overlap;
    return SDL_IntersectRect(&target, &rect, &overlap) &&
        (int64_t)overlap.w * overlap.h * 100 >= (int64_t)target.w * target.h * 95;
}

static bool window_can_cover(Display *d, Window w, uint32_t desktop, bool wallpaper) {
    unsigned long n;
    unsigned long *types = property(d, w, "_NET_WM_WINDOW_TYPE", XA_ATOM, &n);
    const char *skip[] = {"_NET_WM_WINDOW_TYPE_DESKTOP", "_NET_WM_WINDOW_TYPE_DOCK",
        "_NET_WM_WINDOW_TYPE_NOTIFICATION", "_NET_WM_WINDOW_TYPE_SPLASH",
        "_NET_WM_WINDOW_TYPE_TOOLTIP", "_NET_WM_WINDOW_TYPE_UTILITY"};
    size_t count = sizeof skip / sizeof *skip - !wallpaper;
    bool ignore = false;
    for (size_t i = 0; n && i < count; ++i)
        if (contains(types, n, XInternAtom(d, skip[i], False))) ignore = true;
    XFree(types);
    if (ignore) return false;
    uint32_t desk = cardinal(d, w, "_NET_WM_DESKTOP", desktop);
    if (desk != UINT32_MAX && desk != desktop) return false;
    uint32_t min_opacity = wallpaper ? 0xF5000000U : 0xF0000000U;
    return cardinal(d, w, "_NET_WM_WINDOW_OPACITY", UINT32_MAX) >= min_opacity;
}

static bool frame_bounds(Display *d, Window w, SDL_Rect *rect) {
    if (!bounds(d, w, rect)) return false;
    unsigned long n;
    unsigned long *e = property(d, w, "_NET_FRAME_EXTENTS", XA_CARDINAL, &n);
    if (n == 4 && e[0] <= 65535 && e[1] <= 65535 && e[2] <= 65535 && e[3] <= 65535) {
        rect->x -= (int)e[0];
        rect->y -= (int)e[2];
        rect->w += (int)(e[0] + e[1]);
        rect->h += (int)(e[2] + e[3]);
    } else {
        Window frame = frame_window(d, w);
        if (frame && frame != w) bounds(d, frame, rect);
    }
    XFree(e);
    return true;
}

bool x11_window_fully_occluded(SDL_Window *win) {
    Display *d;
    Window self = xid(win, &d);
    SDL_Rect target;
    XWindowAttributes attrs;
    if (!self) return false;
    begin_window_query(d);
    if (!XGetWindowAttributes(d, self, &attrs) || !bounds(d, self, &target)) {
        end_window_query(d);
        return false;
    }

    uint32_t current = cardinal(d, attrs.root, "_NET_CURRENT_DESKTOP", 0);
    uint32_t desktop = cardinal(d, self, "_NET_WM_DESKTOP", current);
    if (desktop == UINT32_MAX) desktop = current;
    unsigned long n;
    Window *list = property(d, attrs.root, "_NET_CLIENT_LIST_STACKING", XA_WINDOW, &n);
    bool occluded = false;
    for (unsigned long i = 0; i < n; ++i) {
        if (list[i] != self) continue;
        for (++i; i < n; ++i) {
            SDL_Rect rect;
            if (window_can_cover(d, list[i], desktop, false) && frame_bounds(d, list[i], &rect) &&
                rect.x <= target.x && rect.y <= target.y &&
                rect.x + rect.w >= target.x + target.w && rect.y + rect.h >= target.y + target.h) {
                occluded = true;
                break;
            }
        }
        break;
    }
    XFree(list);
    return end_window_query(d) && occluded;
}

static const char *cover_reason(Display *d, Window w, uint32_t desktop,
                                SDL_Rect full, SDL_Rect work) {
    if (!window_can_cover(d, w, desktop, true)) return NULL;
    unsigned long n;
    unsigned long *state = property(d, w, "_NET_WM_STATE", XA_ATOM, &n);
#define HAS_STATE(key) contains(state, n, XInternAtom(d, "_NET_WM_STATE_" key, False))
    bool ignore = HAS_STATE("HIDDEN") || HAS_STATE("SHADED") || HAS_STATE("BELOW");
    bool fullscreen = HAS_STATE("FULLSCREEN");
    bool maximized = HAS_STATE("MAXIMIZED_HORZ") && HAS_STATE("MAXIMIZED_VERT");
#undef HAS_STATE
    XFree(state);
    SDL_Rect rect;
    if (ignore || !frame_bounds(d, w, &rect)) return NULL;
    if (fullscreen) return covers(full, rect) ? "fullscreen_window" : NULL;
    if (maximized && covers(work, rect)) return "maximized_window";
    return covers(full, rect) ? "opaque_window" : NULL;
}

bool x11_output_occluded(SDL_Window *win, const SDL_Window *const *own, int count,
                         FunX11Occlusion *info) {
    FunX11Occlusion result = {.reason = "visible"};
    if (info) *info = result;
    Display *d;
    Window self = xid(win, &d);
    SDL_Rect full;
    if (!self) return false;
    begin_window_query(d);
    if (!bounds(d, self, &full)) {
        end_window_query(d);
        return false;
    }
    Window root = DefaultRootWindow(d);
    if (cardinal(d, root, "_NET_SHOWING_DESKTOP", 0) != 0) {
        snprintf(result.reason, sizeof result.reason, "showing_desktop");
        if (info) *info = result;
        end_window_query(d);
        return false;
    }
    uint32_t desktop = cardinal(d, root, "_NET_CURRENT_DESKTOP", 0);
    unsigned long n;
    unsigned long *areas = property(d, root, "_NET_WORKAREA", XA_CARDINAL, &n);
    SDL_Rect work = full;
    if (desktop < n / 4) {
        unsigned long *v = areas + 4 * desktop;
        if (v[0] <= 65535 && v[1] <= 65535 && v[2] <= 65535 && v[3] <= 65535) {
            SDL_Rect area = {(int)v[0], (int)v[1], (int)v[2], (int)v[3]};
            if (!SDL_IntersectRect(&full, &area, &work)) work = full;
        }
    }
    XFree(areas);
    Window *list = above(d, self, &n);
    while (n) {
        Window w = list[--n];
        bool skip = w == self;
        for (int i = 0; own && i < count; ++i)
            if (xid(own[i], NULL) == w) skip = true;
        if (skip) continue;
        const char *reason = cover_reason(d, w, desktop, full, work);
        if (!reason) continue;
        if (!result.covering_windows++) snprintf(result.reason, sizeof result.reason, "%s", reason);
        result.occluded = true;
    }
    XFree(list);
    if (!end_window_query(d)) result = (FunX11Occlusion){.reason = "visible"};
    if (info) *info = result;
    return result.occluded;
}

bool x11_desktop_occluded(SDL_Window *win) {
    const SDL_Window *one = win;
    return x11_output_occluded(win, &one, 1, NULL);
}

static Display *g_blank_cursor_dpy = NULL;
static Cursor g_blank_cursor = None;

void x11_set_window_cursor_hidden(SDL_Window *win, bool hidden) {
    Display *d = NULL;
    Window w = xid(win, &d);
    if (!w || !d) return;
    if (hidden) {
        if (g_blank_cursor == None || g_blank_cursor_dpy != d) {
            static const char zero_data[1] = {0};
            Pixmap bm = XCreateBitmapFromData(d, w, zero_data, 1, 1);
            if (bm != None) {
                XColor black;
                memset(&black, 0, sizeof black);
                g_blank_cursor = XCreatePixmapCursor(d, bm, bm, &black, &black, 0, 0);
                g_blank_cursor_dpy = d;
                XFreePixmap(d, bm);
            }
        }
        if (g_blank_cursor != None) {
            XDefineCursor(d, w, g_blank_cursor);
            XFlush(d);
        }
    } else {
        XUndefineCursor(d, w);
        XFlush(d);
    }
}

/* SDL drains its own connection during SDL_PumpEvents. Keep root notifications
   separate so polling never steals input events or misses an SDL pump. */
static Display *observer;

static void close_observer(void) {
    if (observer) XCloseDisplay(observer);
    observer = NULL;
}

void x11_subscribe_root_events(SDL_Window *win) {
    Display *d;
    if (observer || !xid(win, &d)) return;
    observer = XOpenDisplay(DisplayString(d));
    if (!observer) return;
    atexit(close_observer);
    XSelectInput(observer, DefaultRootWindow(observer), PropertyChangeMask | SubstructureNotifyMask);
    XSync(observer, False);
}

bool x11_poll_root_stack_changed(SDL_Window *win) {
    if (!observer || !xid(win, NULL)) return false;
    bool changed = false;
    while (XPending(observer)) {
        XEvent ev;
        XNextEvent(observer, &ev);
        switch (ev.type) {
        case MapNotify: case UnmapNotify: case DestroyNotify: case ReparentNotify:
        case ConfigureNotify: case CirculateNotify: case PropertyNotify:
            changed = true;
            break;
        }
    }
    return changed;
}

int find_primary_display(SDL_Rect *bounds) {
    int primary = 0;
    long best_area = -1;
    *bounds = (SDL_Rect){0, 0, 1920, 1080};
    for (int i = 0; i < SDL_GetNumVideoDisplays(); ++i) {
        SDL_Rect candidate;
        if (SDL_GetDisplayBounds(i, &candidate) != 0) continue;
        long area = (long)candidate.w * candidate.h;
        if (area > best_area) {
            best_area = area;
            primary = i;
            *bounds = candidate;
        }
    }
    return primary;
}
