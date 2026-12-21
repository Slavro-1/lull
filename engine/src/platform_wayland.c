#include "platform_wayland.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#include <EGL/eglext.h>
#include <wayland-egl.h>
#include <errno.h>
#include <json-glib/json-glib.h>
#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

typedef struct Monitor {
    FunWaylandOutput pub;
    int width, height, transform, buffer_scale;
    struct Monitor *next;
} Monitor;

struct FunWaylandApp {
    struct wl_display *display;
    struct wl_registry *registry;
    struct wl_compositor *compositor;
    struct zwlr_layer_shell_v1 *shell;
    Monitor *monitors;
    EGLDisplay egl;
    EGLConfig config;
    EGLContext context;
    EGLSurface fallback;
    bool primary_only, failed, synced, hypr, sway;
    const char *egl_error;
};

static int64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

static const char *env(const char *key) {
    const char *s = getenv(key);
    return s && *s ? s : NULL;
}

static void copy(char *dst, size_t cap, const char *s) {
    if (dst && cap) snprintf(dst, cap, "%s", s);
}

void fun_wayland_wallpaper_info(const FunWaylandApp *a, char *wm, size_t wc, char *mode, size_t mc) {
    const char *name = env("HYPRLAND_INSTANCE_SIGNATURE") ? "Hyprland" :
                       env("SWAYSOCK") ? "Sway" : env("XDG_CURRENT_DESKTOP");
    if (!name) name = env("XDG_SESSION_DESKTOP");
    copy(wm, wc, name ? name : "unknown");
    copy(mode, mc, a && a->sway ? "wayland_sway_ipc" : a && a->hypr ? "wayland_hyprland_ipc" : "wayland_frame_callback");
}

static void geometry(void *data, struct wl_output *o, int x, int y, int w, int h,
                     int subpixel, const char *make, const char *model, int transform) {
    ((Monitor *)data)->transform = transform;
}

static void mode(void *data, struct wl_output *o, uint32_t flags, int w, int h, int refresh) {
    Monitor *m = data;
    if (flags & WL_OUTPUT_MODE_CURRENT) {
        m->width = w;
        m->height = h;
    }
}

static void scale(void *data, struct wl_output *o, int factor) {
    Monitor *m = data;
    if (factor > 0 && m->pub.scale != factor) {
        m->pub.scale = factor;
        m->pub.needs_redraw = true;
    }
}

static void name(void *data, struct wl_output *o, const char *s) {
    Monitor *m = data;
    copy(m->pub.name, sizeof m->pub.name, s);
}

static void description(void *data, struct wl_output *o, const char *s) {}
static void done(void *data, struct wl_output *o) {
    ((Monitor *)data)->pub.needs_redraw = true;
}

static const struct wl_output_listener output_events = {
    .geometry = geometry, .mode = mode, .scale = scale, .done = done,
    .name = name, .description = description
};

static void global(void *data, struct wl_registry *r, uint32_t id, const char *iface, uint32_t v) {
    FunWaylandApp *a = data;
    if (!strcmp(iface, "wl_compositor") && !a->compositor && v >= 3) {
        a->compositor = wl_registry_bind(r, id, &wl_compositor_interface, 3);
    } else if (!strcmp(iface, "zwlr_layer_shell_v1") && !a->shell) {
        a->shell = wl_registry_bind(r, id, &zwlr_layer_shell_v1_interface, v < 4 ? v : 4);
    } else if (!strcmp(iface, "wl_output")) {
        Monitor *m = calloc(1, sizeof *m);
        if (!m) { a->failed = true; return; }
        Monitor **tail = &a->monitors;
        while (*tail) tail = &(*tail)->next;
        *tail = m;
        m->pub.wl_name = id;
        m->pub.scale = 1;
        snprintf(m->pub.name, sizeof m->pub.name, "output-%u", id);
        m->pub.output = wl_registry_bind(r, id, &wl_output_interface, v < 4 ? v : 4);
        if (!m->pub.output || wl_output_add_listener(m->pub.output, &output_events, m))
            a->failed = true;
    }
}

static void removed(void *data, struct wl_registry *r, uint32_t id) {
    FunWaylandApp *a = data;
    for (Monitor *m = a->monitors; m; m = m->next)
        if (m->pub.wl_name == id) m->pub.closed = true;
}

static const struct wl_registry_listener registry_events = {global, removed};

static void configure(void *data, struct zwlr_layer_surface_v1 *layer,
                      uint32_t serial, uint32_t w, uint32_t h) {
    Monitor *m = data;
    FunWaylandOutput *o = &m->pub;
    zwlr_layer_surface_v1_ack_configure(layer, serial);
    bool rotated = m->transform & 1;
    o->logical_w = w ? (int)w : (rotated ? m->height : m->width) / o->scale;
    o->logical_h = h ? (int)h : (rotated ? m->width : m->height) / o->scale;
    o->configured = o->needs_redraw = o->frame_ready = true;
}

static void closed(void *data, struct zwlr_layer_surface_v1 *layer) {
    ((Monitor *)data)->pub.closed = true;
}

static const struct zwlr_layer_surface_v1_listener layer_events = {configure, closed};

static bool attach(FunWaylandApp *a, Monitor *m) {
    FunWaylandOutput *o = &m->pub;
    o->surface = wl_compositor_create_surface(a->compositor);
    if (!o->surface) return false;
    struct wl_region *empty = wl_compositor_create_region(a->compositor);
    if (!empty) return false;
    wl_surface_set_input_region(o->surface, empty);
    wl_region_destroy(empty);
    o->layer_surface = zwlr_layer_shell_v1_get_layer_surface(a->shell, o->surface,
        o->output, ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND, "lull-stage");
    struct zwlr_layer_surface_v1 *l = o->layer_surface;
    if (!l || zwlr_layer_surface_v1_add_listener(l, &layer_events, m)) return false;
    zwlr_layer_surface_v1_set_anchor(l, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
        ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
        ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_exclusive_zone(l, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(l, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
    wl_surface_commit(o->surface);
    return true;
}

int fun_wayland_wallpaper_output_count(const FunWaylandApp *a) {
    int n = 0;
    for (Monitor *m = a->monitors; m; m = m->next)
        if (m->pub.surface && !m->pub.closed) ++n;
    return n;
}

FunWaylandOutput *fun_wayland_wallpaper_output(FunWaylandApp *a, int idx) {
    for (Monitor *m = a->monitors; m; m = m->next)
        if (m->pub.surface && !m->pub.closed && idx-- == 0) return &m->pub;
    return NULL;
}

bool fun_wayland_wallpaper_make_current(FunWaylandApp *a, int idx) {
    EGLSurface s = a->fallback;
    if (idx >= 0) {
        FunWaylandOutput *o = fun_wayland_wallpaper_output(a, idx);
        if (!o || !o->egl_surface) return false;
        s = o->egl_surface;
    }
    return eglMakeCurrent(a->egl, s, s, a->context) && (idx < 0 || eglSwapInterval(a->egl, 0));
}

static bool init_egl(FunWaylandApp *a) {
    a->egl_error = "Wayland EGL initialization failed";
    a->egl = eglGetPlatformDisplay(EGL_PLATFORM_WAYLAND_KHR, a->display, NULL);
    if (!a->egl) {
        PFNEGLGETPLATFORMDISPLAYEXTPROC get =
            (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
        if (get) a->egl = get(EGL_PLATFORM_WAYLAND_KHR, a->display, NULL);
    }
    if (!a->egl) a->egl = eglGetDisplay((EGLNativeDisplayType)a->display);
    if (!a->egl || !eglInitialize(a->egl, NULL, NULL) || !eglBindAPI(EGL_OPENGL_API)) return false;
    EGLint attrs[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8, EGL_MIN_SWAP_INTERVAL, 0, EGL_NONE};
    EGLint count;
    if (!eglChooseConfig(a->egl, attrs, &a->config, 1, &count) || !count) {
        attrs[1] = EGL_WINDOW_BIT;
        if (!eglChooseConfig(a->egl, attrs, &a->config, 1, &count) || !count) return false;
    }
    EGLint core[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 6,
        EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    const int versions[] = {46, 45, 43, 33};
    a->egl_error = "Wayland EGL requires OpenGL 3.3+ Core (4.3+ for compute worlds)";
    for (int i = 0; i < 4 && !a->context; ++i) {
        core[1] = versions[i] / 10;
        core[3] = versions[i] % 10;
        a->context = eglCreateContext(a->egl, a->config, EGL_NO_CONTEXT, core);
    }
    if (!a->context) return false;
    a->egl_error = "Wayland eglMakeCurrent failed";
    if (attrs[1] & EGL_PBUFFER_BIT) {
        const EGLint size[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
        a->fallback = eglCreatePbufferSurface(a->egl, a->config, size);
    }
    return fun_wayland_wallpaper_make_current(a, -1);
}

static void release_monitor(FunWaylandApp *a, Monitor *m) {
    FunWaylandOutput *o = &m->pub;
    if (o->frame_cb) wl_callback_destroy(o->frame_cb);
    if (o->egl_surface) eglDestroySurface(a->egl, o->egl_surface);
    if (o->egl_window) wl_egl_window_destroy(o->egl_window);
    if (o->layer_surface) zwlr_layer_surface_v1_destroy(o->layer_surface);
    if (o->surface) wl_surface_destroy(o->surface);
    if (o->output) {
        if (wl_output_get_version(o->output) >= 3) wl_output_release(o->output);
        else wl_output_destroy(o->output);
    }
    free(m);
}

void fun_wayland_wallpaper_destroy(FunWaylandApp *a) {
    if (!a) return;
    if (a->context && eglGetCurrentContext() == a->context)
        eglMakeCurrent(a->egl, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    while (a->monitors) {
        Monitor *m = a->monitors;
        a->monitors = m->next;
        release_monitor(a, m);
    }
    if (a->fallback) eglDestroySurface(a->egl, a->fallback);
    if (a->context) eglDestroyContext(a->egl, a->context);
    if (a->egl) eglTerminate(a->egl);
    if (a->shell) {
        if (zwlr_layer_shell_v1_get_version(a->shell) >= 3) zwlr_layer_shell_v1_destroy(a->shell);
        else wl_proxy_destroy((struct wl_proxy *)a->shell);
    }
    if (a->compositor) wl_compositor_destroy(a->compositor);
    if (a->registry) wl_registry_destroy(a->registry);
    if (a->display) wl_display_disconnect(a->display);
    free(a);
}

int fun_wayland_wallpaper_fd(const FunWaylandApp *a) {
    return wl_display_get_fd(a->display);
}

static bool flush(FunWaylandApp *a) {
    return wl_display_flush(a->display) >= 0 || errno == EAGAIN;
}

static bool pump(FunWaylandApp *a, int timeout) {
    struct wl_display *d = a->display;
    while (wl_display_prepare_read(d) != 0) {
        if (wl_display_dispatch_pending(d) < 0) return false;
        timeout = 0;
    }
    struct pollfd p = {wl_display_get_fd(d), POLLIN, 0};
    if (wl_display_flush(d) < 0) {
        if (errno != EAGAIN) { wl_display_cancel_read(d); return false; }
        p.events |= POLLOUT;
    }
    int n = poll(&p, 1, timeout);
    if (n > 0 && (p.revents & POLLIN)) {
        if (wl_display_read_events(d) < 0) return false;
    } else {
        wl_display_cancel_read(d);
        if ((n < 0 && errno != EINTR) || (p.revents & (POLLERR|POLLHUP|POLLNVAL))) return false;
    }
    return wl_display_dispatch_pending(d) >= 0 && !a->failed && flush(a);
}

static void synced(void *data, struct wl_callback *cb, uint32_t serial) {
    ((FunWaylandApp *)data)->synced = true;
}

static bool roundtrip(FunWaylandApp *a) {
    static const struct wl_callback_listener listener = {synced};
    struct wl_callback *cb = wl_display_sync(a->display);
    if (!cb) return false;
    a->synced = false;
    wl_callback_add_listener(cb, &listener, a);
    int64_t deadline = now_ms() + 1500;
    int left;
    while (!a->synced && (left = deadline - now_ms()) > 0 && pump(a, left)) {}
    wl_callback_destroy(cb);
    return a->synced && !a->failed;
}

static bool reconcile(FunWaylandApp *a) {
    int idx = 0;
    for (Monitor **link = &a->monitors; *link;) {
        Monitor *m = *link;
        FunWaylandOutput *o = &m->pub;
        if (o->closed) {
            if (o->egl_surface && !fun_wayland_wallpaper_make_current(a, -1)) return false;
            *link = m->next;
            release_monitor(a, m);
            continue;
        }
        link = &m->next;
        if (a->primary_only && idx) continue;
        if (!o->surface && !attach(a, m)) return false;
        if (o->configured) {
            if (o->logical_w <= 0 || o->logical_h <= 0 ||
                o->logical_w > INT_MAX / o->scale || o->logical_h > INT_MAX / o->scale) return false;
            int w = o->logical_w * o->scale, h = o->logical_h * o->scale;
            if (w != o->pixel_w || h != o->pixel_h || m->buffer_scale != o->scale) {
                m->buffer_scale = o->scale;
                wl_surface_set_buffer_scale(o->surface, o->scale);
                o->pixel_w = w;
                o->pixel_h = h;
                if (o->egl_window) wl_egl_window_resize(o->egl_window, w, h, 0, 0);
                else {
                    o->egl_window = wl_egl_window_create(o->surface, w, h);
                    if (!o->egl_window) return false;
                    o->egl_surface = eglCreateWindowSurface(a->egl, a->config,
                        (EGLNativeWindowType)o->egl_window, NULL);
                    if (!fun_wayland_wallpaper_make_current(a, idx)) return false;
                }
                o->frame_ready = o->needs_redraw = true;
            }
        }
        ++idx;
    }
    return flush(a);
}

bool fun_wayland_wallpaper_dispatch(FunWaylandApp *a) {
    return !a->failed && pump(a, 0) && reconcile(a);
}

static const char *discover(FunWaylandApp *a) {
    a->display = wl_display_connect(NULL);
    if (!a->display) return "Cannot connect to Wayland display";
    a->registry = wl_display_get_registry(a->display);
    if (!a->registry || wl_registry_add_listener(a->registry, &registry_events, a) ||
        !roundtrip(a) || !roundtrip(a)) return "Wayland registry unavailable or timed out";
    if (!a->shell) return "Compositor lacks zwlr_layer_shell_v1 (e.g. stock GNOME/Mutter)";
    if (!a->compositor) return "Wayland requires wl_compositor version 3 or newer";
    if (!a->monitors) return "No Wayland outputs";
    return NULL;
}

bool fun_wayland_probe(FunWaylandProbe *out, bool check_egl) {
    if (!out) return false;
    *out = (FunWaylandProbe){0};
    FunWaylandApp *a = calloc(1, sizeof *a);
    if (!a) return false;
    const char *error = discover(a);
    out->wayland_available = !!a->display;
    out->layer_shell_available = !!a->shell;
    for (Monitor *m = a->monitors; m; m = m->next)
        if (!m->pub.closed) ++out->output_count;
    if (check_egl) {
        out->egl_available = a->synced && !a->failed && init_egl(a);
        if (!error && !out->egl_available) error = a->egl_error;
    }
    if (!error) fun_wayland_wallpaper_check_compositor_occluded(a, NULL, 0);
    fun_wayland_wallpaper_info(a, out->compositor, sizeof out->compositor,
                               out->occlusion_mode, sizeof out->occlusion_mode);
    const char *available = check_egl ? "Layer shell and EGL OpenGL 3.3+ Core available" : "Layer shell available";
    copy(out->detail, sizeof out->detail, error ? error : available);
    fun_wayland_wallpaper_destroy(a);
    return !error;
}

FunWaylandApp *fun_wayland_wallpaper_create(bool primary, char *err, size_t cap) {
    FunWaylandApp *a = calloc(1, sizeof *a);
    const char *error = a ? discover(a) : "Out of memory";
    if (error) goto fail;
    a->primary_only = primary;
    if (!init_egl(a)) { error = a->egl_error; goto fail; }
    error = "Cannot create Wayland background surfaces";
    if (!reconcile(a)) goto fail;
    int64_t deadline = now_ms() + 2500;
    for (;;) {
        bool ready = true;
        for (Monitor *m = a->monitors; m; m = m->next)
            if (m->pub.surface && !m->pub.configured) ready = false;
        if (ready) break;
        int left = deadline - now_ms();
        if (left <= 0) { error = "Timed out waiting for layer-shell configure"; goto fail; }
        if (!pump(a, left) || !reconcile(a)) goto fail;
    }
    fun_wayland_wallpaper_check_compositor_occluded(a, NULL, 0);
    copy(err, cap, "");
    return a;
fail:
    copy(err, cap, error);
    fun_wayland_wallpaper_destroy(a);
    return NULL;
}

static void frame(void *data, struct wl_callback *cb, uint32_t time) {
    FunWaylandOutput *o = data;
    wl_callback_destroy(cb);
    o->frame_cb = NULL;
    o->frame_ready = true;
}

void fun_wayland_wallpaper_present(FunWaylandApp *a, int idx, bool next) {
    static const struct wl_callback_listener listener = {frame};
    FunWaylandOutput *o = fun_wayland_wallpaper_output(a, idx);
    if (!o || !o->egl_surface) return;
    if (next && !o->frame_cb) {
        o->frame_cb = wl_surface_frame(o->surface);
        if (!o->frame_cb || wl_callback_add_listener(o->frame_cb, &listener, o)) {
            a->failed = true;
            return;
        }
    }
    o->frame_ready = o->needs_redraw = false;
    if (!eglSwapBuffers(a->egl, o->egl_surface) || !flush(a)) a->failed = true;
}

void fun_wayland_wallpaper_kick_frame(FunWaylandApp *a, int idx) {
    FunWaylandOutput *o = fun_wayland_wallpaper_output(a, idx);
    if (o && o->configured) o->frame_ready = o->needs_redraw = true;
}

static bool wait_socket(int fd, short events, int64_t deadline) {
    struct pollfd p = {fd, events, 0};
    int left = deadline - now_ms();
    return left > 0 && poll(&p, 1, left) > 0 && (p.revents & (events | POLLHUP));
}

static JsonArray *query(const struct sockaddr_un *addr, const char *cmd, int64_t deadline) {
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return NULL;
    JsonArray *result = NULL;
    GString *buf = g_string_new(NULL);
    if (connect(fd, (const struct sockaddr *)addr, sizeof *addr) &&
        (errno != EINPROGRESS || !wait_socket(fd, POLLOUT, deadline))) goto out;
    if (send(fd, cmd, strlen(cmd), MSG_NOSIGNAL) != (ssize_t)strlen(cmd)) goto out;
    while (buf->len < 262144 && wait_socket(fd, POLLIN, deadline)) {
        char chunk[4096];
        ssize_t n = recv(fd, chunk, sizeof chunk, 0);
        if (n < 0) break;
        if (!n) {
            JsonParser *parser = json_parser_new();
            if (json_parser_load_from_data(parser, buf->str, buf->len, NULL)) {
                JsonNode *root = json_parser_get_root(parser);
                if (root && JSON_NODE_HOLDS_ARRAY(root)) result = json_node_dup_array(root);
            }
            g_object_unref(parser);
            break;
        }
        g_string_append_len(buf, chunk, n);
    }
out:
    close(fd);
    g_string_free(buf, TRUE);
    return result;
}

static JsonObject *object_at(JsonArray *array, guint i) {
    JsonNode *n = json_array_get_element(array, i);
    return JSON_NODE_HOLDS_OBJECT(n) ? json_node_get_object(n) : NULL;
}

/* Some Hyprland versions publish hasfullscreen only on j/workspaces. */
static int fullscreen(JsonObject *monitor, JsonArray **spaces,
                      const struct sockaddr_un *addr, int64_t deadline) {
    JsonNode *active = json_object_get_member(monitor, "activeWorkspace");
    if (!active || !JSON_NODE_HOLDS_OBJECT(active)) return -1;
    JsonObject *ws = json_node_get_object(active);
    if (!json_object_has_member(ws, "hasfullscreen")) {
        gint64 id = json_object_get_int_member_with_default(ws, "id", -1);
        if (id < 0) return -1;
        if (!*spaces) *spaces = query(addr, "j/workspaces", deadline);
        if (!*spaces) return -1;
        ws = NULL;
        for (guint i = 0; i < json_array_get_length(*spaces); ++i) {
            JsonObject *s = object_at(*spaces, i);
            if (s && json_object_get_int_member_with_default(s, "id", -1) == id) {
                ws = s;
                break;
            }
        }
    }
    if (!ws) return -1;
    JsonNode *flag = json_object_get_member(ws, "hasfullscreen");
    return flag && json_node_get_value_type(flag) == G_TYPE_BOOLEAN ? json_node_get_boolean(flag) : -1;
}

static bool read_exact(int fd, char *buf, size_t len, int64_t deadline) {
    while (len && wait_socket(fd, POLLIN, deadline)) {
        ssize_t n = recv(fd, buf, len, 0);
        if (n <= 0) return false;
        buf += n;
        len -= n;
    }
    return !len;
}

static bool sway_fullscreen(JsonObject *obj, const char *workspace, int mode, int depth) {
    if (!obj || depth > 64) return false;
    const char *type = json_object_get_string_member_with_default(obj, "type", "");
    if (workspace && !strcmp(type, "workspace") && strcmp(workspace,
        json_object_get_string_member_with_default(obj, "name", ""))) return false;
    // Sway marks workspace nodes as fullscreen even when they contain no window.
    if ((!strcmp(type, "con") || !strcmp(type, "floating_con")) &&
        json_object_get_int_member_with_default(obj, "fullscreen_mode", 0) == mode) return true;
    const char *keys[] = {"nodes", "floating_nodes"};
    for (int k = 0; k < 2; ++k) {
        if (!json_object_has_member(obj, keys[k])) continue;
        JsonArray *nodes = json_object_get_array_member(obj, keys[k]);
        for (guint i = 0; nodes && i < json_array_get_length(nodes); ++i)
            if (sway_fullscreen(object_at(nodes, i), workspace, mode, depth + 1)) return true;
    }
    return false;
}

static bool sway_occlusion(FunWaylandApp *a, const char *path, int64_t deadline) {
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    if (strlen(path) >= sizeof addr.sun_path) return false;
    copy(addr.sun_path, sizeof addr.sun_path, path);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    char header[14] = "i3-ipc";
    uint32_t len, type = 4; // GET_TREE, native byte order
    memcpy(header + 10, &type, 4);
    char *body = NULL;
    bool all = true;
    JsonParser *parser = json_parser_new();
    if (connect(fd, (struct sockaddr *)&addr, sizeof addr) &&
        (errno != EINPROGRESS || !wait_socket(fd, POLLOUT, deadline))) goto done;
    if (send(fd, header, sizeof header, MSG_NOSIGNAL) != sizeof header ||
        !read_exact(fd, header, sizeof header, deadline) || memcmp(header, "i3-ipc", 6)) goto done;
    memcpy(&len, header + 6, 4);
    memcpy(&type, header + 10, 4);
    if (type != 4 || !len || len > 8 * 1024 * 1024) goto done;
    body = g_malloc(len);
    if (!read_exact(fd, body, len, deadline) ||
        !json_parser_load_from_data(parser, body, len, NULL)) goto done;
    JsonNode *root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_OBJECT(root)) goto done;
    JsonObject *tree = json_node_get_object(root);
    const bool global = sway_fullscreen(tree, NULL, 2, 0);
    JsonArray *outputs = json_object_get_array_member(tree, "nodes");
    for (Monitor *m = a->monitors; m; m = m->next) {
        if (m->pub.closed || (a->primary_only && !m->pub.surface)) continue;
        for (guint i = 0; outputs && i < json_array_get_length(outputs); ++i) {
            JsonObject *o = object_at(outputs, i);
            if (!o || strcmp(m->pub.name, json_object_get_string_member_with_default(o,"name",""))) continue;
            const char *ws = json_object_get_string_member_with_default(o,"current_workspace","");
            m->pub.occluded = global || sway_fullscreen(o, ws, 1, 0);
            a->sway = true;
            break;
        }
        all &= m->pub.occluded;
    }
done:
    g_object_unref(parser);
    g_free(body);
    close(fd);
    return a->sway && all;
}

bool fun_wayland_wallpaper_check_compositor_occluded(FunWaylandApp *a, char *reason, size_t cap) {
    const char *sig = env("HYPRLAND_INSTANCE_SIGNATURE"), *dir = env("XDG_RUNTIME_DIR");
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    int64_t deadline = now_ms() + 100;
    bool all = true;
    a->hypr = a->sway = false;
    for (Monitor *m = a->monitors; m; m = m->next) m->pub.occluded = false;
    if (dir && sig && !strchr(sig, '/') &&
        snprintf(addr.sun_path, sizeof addr.sun_path, "%s/hypr/%s/.socket.sock", dir, sig)
            < (int)sizeof addr.sun_path) {
        JsonArray *monitors = query(&addr, "j/monitors", deadline), *spaces = NULL;
        if (monitors) {
            int matched = 0;
            for (Monitor *m = a->monitors; m; m = m->next) {
                if (a->primary_only && !m->pub.surface) continue;
                for (guint i = 0; i < json_array_get_length(monitors); ++i) {
                    JsonObject *obj = object_at(monitors, i);
                    if (!obj || strcmp(m->pub.name, json_object_get_string_member_with_default(obj, "name", "")))
                        continue;
                    int fs = fullscreen(obj, &spaces, &addr, deadline);
                    if (fs >= 0) ++matched;
                    m->pub.occluded = fs == 1;
                    break;
                }
                all &= m->pub.occluded;
            }
            a->hypr = matched > 0;
            json_array_unref(monitors);
            if (spaces) json_array_unref(spaces);
        }
    }
    if (!a->hypr && env("SWAYSOCK")) all = sway_occlusion(a, env("SWAYSOCK"), deadline);
    copy(reason, cap, !a->hypr && !a->sway ? "wayland_frame_callback" : all ? "fullscreen_window" : "visible");
    return (a->hypr || a->sway) && all;
}
