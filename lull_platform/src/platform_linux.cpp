#include "lull/platform_host.hpp"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>

#if defined(__linux__)
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>

#if defined(LULL_HAS_WAYLAND_LAYER_SHELL)
#include <wayland-client.h>
#define namespace wl_namespace
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#undef namespace
#include <qpa/qplatformnativeinterface.h>

extern "C" {
__attribute__((weak)) extern const struct wl_interface xdg_popup_interface = {
    "xdg_popup", 1, 0, nullptr, 0, nullptr
};
}
#endif

namespace {

// Minimal X11 / XShape C ABI declarations for runtime dlopen (zero hard link dependency)
using XDisplay = void;
using XWindow = unsigned long;
using XAtom = unsigned long;

struct XRect {
    short x, y;
    unsigned short width, height;
};

constexpr int kPropModeReplace = 0;
constexpr int kShapeInput = 2;
constexpr int kShapeSet = 0;

#if defined(LULL_HAS_WAYLAND_LAYER_SHELL)
struct WlProbeState {
    bool hasLayerShell = false;
    wl_compositor *compositor = nullptr;
    zwlr_layer_shell_v1 *layerShell = nullptr;
};

void wlProbeGlobal(void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t ver) {
    auto *st = static_cast<WlProbeState *>(data);
    if (std::strcmp(iface, zwlr_layer_shell_v1_interface.name) == 0) {
        st->hasLayerShell = true;
        if (!st->layerShell) {
            st->layerShell = static_cast<zwlr_layer_shell_v1 *>(
                wl_registry_bind(reg, name, &zwlr_layer_shell_v1_interface, std::min<uint32_t>(ver, 4)));
        }
    } else if (std::strcmp(iface, wl_compositor_interface.name) == 0 && !st->compositor) {
        st->compositor = static_cast<wl_compositor *>(
            wl_registry_bind(reg, name, &wl_compositor_interface, std::min<uint32_t>(ver, 4)));
    }
}

void wlProbeRemove(void *, wl_registry *, uint32_t) {}

const wl_registry_listener kWlProbeListener = {
    wlProbeGlobal,
    wlProbeRemove,
};

void wlLayerConfigure(void *, zwlr_layer_surface_v1 *surface, uint32_t serial, uint32_t, uint32_t) {
    zwlr_layer_surface_v1_ack_configure(surface, serial);
}

void wlLayerClosed(void *, zwlr_layer_surface_v1 *) {}

const zwlr_layer_surface_v1_listener kWlLayerListener = {
    wlLayerConfigure,
    wlLayerClosed,
};

bool probeWaylandLayerShell() {
    wl_display *dpy = wl_display_connect(nullptr);
    if (!dpy) return false;
    WlProbeState st{};
    wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &kWlProbeListener, &st);
    wl_display_roundtrip(dpy);
    if (st.layerShell) zwlr_layer_shell_v1_destroy(st.layerShell);
    if (st.compositor) wl_compositor_destroy(st.compositor);
    wl_registry_destroy(reg);
    wl_display_disconnect(dpy);
    return st.hasLayerShell;
}

bool attachWaylandLayerShell(QWindow *window) {
    auto *pni = QGuiApplication::platformNativeInterface();
    if (!pni) return false;
    auto *dpy = static_cast<wl_display *>(pni->nativeResourceForIntegration("wl_display"));
    if (!dpy) dpy = static_cast<wl_display *>(pni->nativeResourceForIntegration("display"));
    if (!dpy) return false;

    window->setFlags(Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    if (QScreen *scr = window->screen() ? window->screen() : QGuiApplication::primaryScreen()) {
        window->setGeometry(scr->geometry());
    }
    window->create();

    auto *surf = static_cast<wl_surface *>(pni->nativeResourceForWindow("surface", window));
    if (!surf) return false;

    WlProbeState st{};
    wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &kWlProbeListener, &st);
    wl_display_roundtrip(dpy);
    wl_registry_destroy(reg);

    if (!st.layerShell) {
        if (st.compositor) wl_compositor_destroy(st.compositor);
        return false;
    }

    zwlr_layer_surface_v1 *layerSurf = zwlr_layer_shell_v1_get_layer_surface(
        st.layerShell, surf, nullptr, ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND, "lull-wallpaper");
    if (!layerSurf) {
        zwlr_layer_shell_v1_destroy(st.layerShell);
        if (st.compositor) wl_compositor_destroy(st.compositor);
        return false;
    }

    zwlr_layer_surface_v1_set_anchor(
        layerSurf,
        ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
        ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_exclusive_zone(layerSurf, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(layerSurf, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
    zwlr_layer_surface_v1_add_listener(layerSurf, &kWlLayerListener, nullptr);

    if (st.compositor) {
        wl_region *emptyRegion = wl_compositor_create_region(st.compositor);
        if (emptyRegion) {
            wl_surface_set_input_region(surf, emptyRegion);
            wl_region_destroy(emptyRegion);
        }
    }

    wl_surface_commit(surf);
    wl_display_roundtrip(dpy);
    window->show();
    return true;
}
#endif

} // namespace
#endif

namespace lull::platform {

PlatformCaps probeCapabilities() {
    PlatformCaps c;
    c.osName = "linux";
    const char *wl = std::getenv("WAYLAND_DISPLAY");
    if (wl && *wl) {
        c.sessionName = "wayland";
#if defined(LULL_HAS_WAYLAND_LAYER_SHELL)
        c.wallpaperSupported = probeWaylandLayerShell();
#else
        c.wallpaperSupported = false;
#endif
    } else {
        c.sessionName = "x11";
        c.wallpaperSupported = true;
    }
    c.screensaverSupported = true;
    return c;
}

bool attachWallpaperWindow(QWindow *window) {
    if (!window) return false;

#if defined(__linux__) && defined(LULL_HAS_WAYLAND_LAYER_SHELL)
    if (QGuiApplication::platformName().startsWith(QStringLiteral("wayland"))) {
        return attachWaylandLayerShell(window);
    }
#endif

    window->setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnBottomHint | Qt::WindowDoesNotAcceptFocus);
    if (QScreen *scr = window->screen() ? window->screen() : QGuiApplication::primaryScreen()) {
        window->setGeometry(scr->geometry());
    }

#if defined(__linux__)
    if (QGuiApplication::platformName() != QStringLiteral("xcb")) {
        window->show();
        return false;
    }

    // Create the native X11 window before mapping so EWMH properties take effect immediately
    // (KWin/Mutter ignore raw _NET_WM_STATE property writes performed after MapWindow).
    window->create();

    void *x11 = ::dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (!x11) {
        window->show();
        return false;
    }

    using OpenDisplayFn = XDisplay *(*)(const char *);
    using CloseDisplayFn = int (*)(XDisplay *);
    using InternAtomFn = XAtom (*)(XDisplay *, const char *, int);
    using ChangePropFn = int (*)(XDisplay *, XWindow, XAtom, XAtom, int, int, const unsigned char *, int);
    using FlushFn = int (*)(XDisplay *);

    auto xOpen = reinterpret_cast<OpenDisplayFn>(::dlsym(x11, "XOpenDisplay"));
    auto xClose = reinterpret_cast<CloseDisplayFn>(::dlsym(x11, "XCloseDisplay"));
    auto xIntern = reinterpret_cast<InternAtomFn>(::dlsym(x11, "XInternAtom"));
    auto xChangeProp = reinterpret_cast<ChangePropFn>(::dlsym(x11, "XChangeProperty"));
    auto xFlush = reinterpret_cast<FlushFn>(::dlsym(x11, "XFlush"));

    if (!xOpen || !xClose || !xIntern || !xChangeProp || !xFlush) {
        ::dlclose(x11);
        window->show();
        return false;
    }

    XDisplay *dpy = xOpen(nullptr);
    if (!dpy) {
        ::dlclose(x11);
        window->show();
        return false;
    }

    const XWindow xwin = static_cast<XWindow>(window->winId());
    const XAtom xaAtom = 4;     // XA_ATOM
    const XAtom xaCardinal = 6; // XA_CARDINAL

    // Keep the live wallpaper in the EWMH BELOW layer (strictly above Plasma/Nautilus/XFCE's
    // opaque DESKTOP window, yet strictly below all normal windows, docks, and panels).
    // Setting _NET_WM_WINDOW_TYPE_DESKTOP + XLowerWindow caused KDE Plasma's opaque desktop
    // window to cover Lull completely.
    const XAtom wmState = xIntern(dpy, "_NET_WM_STATE", 0);
    const XAtom states[4] = {
        xIntern(dpy, "_NET_WM_STATE_BELOW", 0),
        xIntern(dpy, "_NET_WM_STATE_STICKY", 0),
        xIntern(dpy, "_NET_WM_STATE_SKIP_TASKBAR", 0),
        xIntern(dpy, "_NET_WM_STATE_SKIP_PAGER", 0),
    };
    xChangeProp(dpy, xwin, wmState, xaAtom, 32, kPropModeReplace,
                reinterpret_cast<const unsigned char *>(states), 4);

    // Pin to all virtual desktops (0xFFFFFFFF)
    const XAtom wmDesktop = xIntern(dpy, "_NET_WM_DESKTOP", 0);
    const unsigned long allDesktops = 0xFFFFFFFFUL;
    xChangeProp(dpy, xwin, wmDesktop, xaCardinal, 32, kPropModeReplace,
                reinterpret_cast<const unsigned char *>(&allDesktops), 1);

    // Make the window 100% click-through so desktop clicks pass right through to the DE
    if (void *xext = ::dlopen("libXext.so.6", RTLD_LAZY | RTLD_LOCAL)) {
        using ShapeRectsFn = void (*)(XDisplay *, XWindow, int, int, int, XRect *, int, int, int);
        if (auto shapeFn = reinterpret_cast<ShapeRectsFn>(::dlsym(xext, "XShapeCombineRectangles"))) {
            shapeFn(dpy, xwin, kShapeInput, 0, 0, nullptr, 0, kShapeSet, 0);
        }
        ::dlclose(xext);
    }

    xFlush(dpy);
    xClose(dpy);
    ::dlclose(x11);

    window->show();
    return true;
#else
    window->show();
    return false;
#endif
}

void configureScreensaverWindow(QWindow *window) {
    if (!window) return;
    window->setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    window->setCursor(QCursor(Qt::BlankCursor));
    window->showFullScreen();
}

} // namespace lull::platform
