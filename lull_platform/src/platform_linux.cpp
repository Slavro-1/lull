#include "lull/platform_host.hpp"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>

#if defined(__linux__)
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <unistd.h>

#if defined(LULL_HAS_WAYLAND_LAYER_SHELL)
#include <wayland-client.h>
#define namespace wl_namespace
#include "wlr-layer-shell-unstable-v1-client-protocol.h"
#undef namespace
#include <qpa/qplatformnativeinterface.h>
#if defined(LULL_HAS_QT_WAYLAND_PRIVATE)
#include <QtWaylandClient/private/qwaylandshellintegration_p.h>
#include <QtWaylandClient/private/qwaylandshellsurface_p.h>
#include <QtWaylandClient/private/qwaylandwindow_p.h>
#endif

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

#if defined(LULL_HAS_QT_WAYLAND_PRIVATE)
class LullLayerShellSurface : public QtWaylandClient::QWaylandShellSurface {
public:
    LullLayerShellSurface(QtWaylandClient::QWaylandWindow *ww,
                          zwlr_layer_shell_v1 *layerShell,
                          wl_compositor *compositor,
                          wl_output *wlOut,
                          uint32_t layer,
                          const QSize &initialSize)
        : QtWaylandClient::QWaylandShellSurface(ww),
          m_layerShell(layerShell),
          m_compositor(compositor),
          m_pendingSize(initialSize) {
        wl_surface *surf = wlSurface();
        if (!surf || !m_layerShell) return;
        m_layerSurf = zwlr_layer_shell_v1_get_layer_surface(
            m_layerShell, surf, wlOut, layer, "lull-wallpaper");
        if (!m_layerSurf) return;

        zwlr_layer_surface_v1_set_size(
            m_layerSurf,
            static_cast<uint32_t>(std::max(1, initialSize.width())),
            static_cast<uint32_t>(std::max(1, initialSize.height())));
        zwlr_layer_surface_v1_set_anchor(
            m_layerSurf,
            ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
            ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
        zwlr_layer_surface_v1_set_exclusive_zone(m_layerSurf, -1);
        zwlr_layer_surface_v1_set_keyboard_interactivity(
            m_layerSurf, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
        zwlr_layer_surface_v1_add_listener(m_layerSurf, &kListener, this);

        if (m_compositor) {
            wl_region *emptyRegion = wl_compositor_create_region(m_compositor);
            if (emptyRegion) {
                wl_surface_set_input_region(surf, emptyRegion);
                wl_region_destroy(emptyRegion);
            }
        }
        wl_surface_commit(surf);
    }

    ~LullLayerShellSurface() override {
        if (m_layerSurf) zwlr_layer_surface_v1_destroy(m_layerSurf);
    }

    bool isExposed() const override { return m_configured; }

    void applyConfigure() override {
        if (!m_pendingSize.isEmpty()) {
            resizeFromApplyConfigure(m_pendingSize);
        }
    }

private:
    static void onConfigure(void *data, zwlr_layer_surface_v1 *surface,
                            uint32_t serial, uint32_t width, uint32_t height) {
        zwlr_layer_surface_v1_ack_configure(surface, serial);
        auto *self = static_cast<LullLayerShellSurface *>(data);
        if (!self) return;
        if (width > 0 && height > 0) {
            self->m_pendingSize = QSize(static_cast<int>(width), static_cast<int>(height));
        }
        self->m_configured = true;
        self->applyConfigureWhenPossible();
    }
    static void onClosed(void *data, zwlr_layer_surface_v1 *) {
        if (auto *self = static_cast<LullLayerShellSurface *>(data)) {
            self->m_configured = false;
        }
    }

    static constexpr zwlr_layer_surface_v1_listener kListener = {
        &LullLayerShellSurface::onConfigure,
        &LullLayerShellSurface::onClosed,
    };

    zwlr_layer_surface_v1 *m_layerSurf = nullptr;
    zwlr_layer_shell_v1 *m_layerShell = nullptr;
    wl_compositor *m_compositor = nullptr;
    QSize m_pendingSize;
    bool m_configured = false;
};

class LullLayerShellIntegration : public QtWaylandClient::QWaylandShellIntegration {
public:
    LullLayerShellIntegration(zwlr_layer_shell_v1 *layerShell,
                              wl_compositor *compositor,
                              wl_output *wlOut,
                              uint32_t layer,
                              const QSize &initialSize)
        : m_layerShell(layerShell),
          m_compositor(compositor),
          m_wlOut(wlOut),
          m_layer(layer),
          m_initialSize(initialSize) {}

    ~LullLayerShellIntegration() override {
        if (m_layerShell) zwlr_layer_shell_v1_destroy(m_layerShell);
        if (m_compositor) wl_compositor_destroy(m_compositor);
    }

    bool initialize(QtWaylandClient::QWaylandDisplay *) override { return m_layerShell != nullptr; }

    QtWaylandClient::QWaylandShellSurface *createShellSurface(QtWaylandClient::QWaylandWindow *ww) override {
        return new LullLayerShellSurface(ww, m_layerShell, m_compositor, m_wlOut, m_layer, m_initialSize);
    }

private:
    zwlr_layer_shell_v1 *m_layerShell = nullptr;
    wl_compositor *m_compositor = nullptr;
    wl_output *m_wlOut = nullptr;
    uint32_t m_layer = ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND;
    QSize m_initialSize;
};
#endif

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
    QScreen *scr = window->screen() ? window->screen() : QGuiApplication::primaryScreen();
    if (scr) {
        window->setGeometry(scr->geometry());
    }
    window->create();

    WlProbeState st{};
    wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &kWlProbeListener, &st);
    wl_display_roundtrip(dpy);
    wl_registry_destroy(reg);

    if (!st.layerShell) {
        if (st.compositor) wl_compositor_destroy(st.compositor);
        return false;
    }

    auto *wlOut = scr ? static_cast<wl_output *>(pni->nativeResourceForScreen("output", scr)) : nullptr;
    const char *desk = std::getenv("XDG_CURRENT_DESKTOP");
    const bool isKde = desk && (std::strstr(desk, "KDE") != nullptr || std::strstr(desk, "kde") != nullptr);
    const uint32_t layer = isKde ? ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM : ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND;
    const QSize sz = scr ? scr->geometry().size() : QSize(1920, 1080);

#if defined(LULL_HAS_QT_WAYLAND_PRIVATE)
    if (auto *ww = dynamic_cast<QtWaylandClient::QWaylandWindow *>(window->handle())) {
        auto *integ = new LullLayerShellIntegration(st.layerShell, st.compositor, wlOut, layer, sz);
        QObject::connect(window, &QObject::destroyed, [integ]() { delete integ; });
        ww->setShellIntegration(integ);
        window->show();
        wl_display_roundtrip(dpy);
        return true;
    }
#endif

    if (st.layerShell) zwlr_layer_shell_v1_destroy(st.layerShell);
    if (st.compositor) wl_compositor_destroy(st.compositor);
    return false;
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

OcclusionReason checkWindowOcclusion(QWindow *window, bool checkOtherDesktop) {
    if (!window) return OcclusionReason::None;

#if defined(__linux__)
    if (QGuiApplication::platformName() != QStringLiteral("xcb")) {
        return OcclusionReason::None;
    }

    // Minimal X11 structs matching standard Xlib ABI (64-bit / 32-bit safe)
    struct XWinAttrs {
        int x, y, width, height, border_width, depth;
        void *visual;
        XWindow root;
        int c_class, bit_gravity, win_gravity, backing_store;
        unsigned long backing_planes, backing_pixel;
        int save_under;
        unsigned long colormap;
        int map_installed, map_state;
        long all_event_masks, your_event_mask, do_not_propagate_mask;
        int override_redirect;
        void *screen;
    };
    struct XErrEvt {
        int type;
        XDisplay *display;
        unsigned long resourceid;
        unsigned long serial;
        unsigned char error_code;
        unsigned char request_code;
        unsigned char minor_code;
    };
    using ErrorHandlerFn = int (*)(XDisplay *, XErrEvt *);

    struct X11OcclusionCache {
        void *x11 = nullptr;
        void *xext = nullptr;
        XDisplay *dpy = nullptr;
        bool initTried = false;

        using OpenDisplayFn = XDisplay *(*)(const char *);
        using DefaultRootFn = XWindow (*)(XDisplay *);
        using InternAtomFn = XAtom (*)(XDisplay *, const char *, int);
        using GetPropFn = int (*)(XDisplay *, XWindow, XAtom, long, long, int, XAtom,
                                  XAtom *, int *, unsigned long *, unsigned long *, unsigned char **);
        using FreeFn = int (*)(void *);
        using GetAttrsFn = int (*)(XDisplay *, XWindow, XWinAttrs *);
        using TranslateFn = int (*)(XDisplay *, XWindow, XWindow, int, int, int *, int *, XWindow *);
        using SetErrHandlerFn = ErrorHandlerFn (*)(ErrorHandlerFn);
        using DpmsInfoFn = int (*)(XDisplay *, unsigned short *, unsigned char *);

        DefaultRootFn xDefaultRoot = nullptr;
        InternAtomFn xIntern = nullptr;
        GetPropFn xGetProp = nullptr;
        FreeFn xFree = nullptr;
        GetAttrsFn xGetAttrs = nullptr;
        TranslateFn xTranslate = nullptr;
        SetErrHandlerFn xSetErr = nullptr;
        DpmsInfoFn dpmsInfo = nullptr;

        XAtom aClientStacking = 0;
        XAtom aClientList = 0;
        XAtom aCurDesktop = 0;
        XAtom aWmDesktop = 0;
        XAtom aWmState = 0;
        XAtom aStateFullscreen = 0;
        XAtom aStateHidden = 0;
        XAtom aWmType = 0;
        XAtom aTypeDesktop = 0;
        XAtom aTypeDock = 0;
        XAtom aWmPid = 0;

        bool ensureInit() {
            if (initTried) return dpy != nullptr;
            initTried = true;
            x11 = ::dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
            if (!x11) return false;
            auto xOpen = reinterpret_cast<OpenDisplayFn>(::dlsym(x11, "XOpenDisplay"));
            xDefaultRoot = reinterpret_cast<DefaultRootFn>(::dlsym(x11, "XDefaultRootWindow"));
            xIntern = reinterpret_cast<InternAtomFn>(::dlsym(x11, "XInternAtom"));
            xGetProp = reinterpret_cast<GetPropFn>(::dlsym(x11, "XGetWindowProperty"));
            xFree = reinterpret_cast<FreeFn>(::dlsym(x11, "XFree"));
            xGetAttrs = reinterpret_cast<GetAttrsFn>(::dlsym(x11, "XGetWindowAttributes"));
            xTranslate = reinterpret_cast<TranslateFn>(::dlsym(x11, "XTranslateCoordinates"));
            xSetErr = reinterpret_cast<SetErrHandlerFn>(::dlsym(x11, "XSetErrorHandler"));
            if (!xOpen || !xDefaultRoot || !xIntern || !xGetProp || !xFree || !xGetAttrs || !xTranslate) {
                return false;
            }
            dpy = xOpen(nullptr);
            if (!dpy) return false;

            aClientStacking = xIntern(dpy, "_NET_CLIENT_LIST_STACKING", 0);
            aClientList = xIntern(dpy, "_NET_CLIENT_LIST", 0);
            aCurDesktop = xIntern(dpy, "_NET_CURRENT_DESKTOP", 0);
            aWmDesktop = xIntern(dpy, "_NET_WM_DESKTOP", 0);
            aWmState = xIntern(dpy, "_NET_WM_STATE", 0);
            aStateFullscreen = xIntern(dpy, "_NET_WM_STATE_FULLSCREEN", 0);
            aStateHidden = xIntern(dpy, "_NET_WM_STATE_HIDDEN", 0);
            aWmType = xIntern(dpy, "_NET_WM_WINDOW_TYPE", 0);
            aTypeDesktop = xIntern(dpy, "_NET_WM_WINDOW_TYPE_DESKTOP", 0);
            aTypeDock = xIntern(dpy, "_NET_WM_WINDOW_TYPE_DOCK", 0);
            aWmPid = xIntern(dpy, "_NET_WM_PID", 0);

            xext = ::dlopen("libXext.so.6", RTLD_LAZY | RTLD_LOCAL);
            if (xext) {
                dpmsInfo = reinterpret_cast<DpmsInfoFn>(::dlsym(xext, "DPMSInfo"));
            }
            return true;
        }

        bool readSingleCardinal(XWindow w, XAtom prop, unsigned long &out) {
            XAtom actualType = 0;
            int actualFormat = 0;
            unsigned long nItems = 0, bytesAfter = 0;
            unsigned char *data = nullptr;
            if (xGetProp(dpy, w, prop, 0, 1, 0, 0 /* AnyPropertyType */,
                         &actualType, &actualFormat, &nItems, &bytesAfter, &data) != 0 || !data) {
                return false;
            }
            bool ok = false;
            if (nItems >= 1 && actualFormat == 32) {
                out = *reinterpret_cast<unsigned long *>(data);
                ok = true;
            }
            xFree(data);
            return ok;
        }

        bool atomListContains(XWindow w, XAtom prop, XAtom needle) {
            XAtom actualType = 0;
            int actualFormat = 0;
            unsigned long nItems = 0, bytesAfter = 0;
            unsigned char *data = nullptr;
            if (xGetProp(dpy, w, prop, 0, 64, 0, 4 /* XA_ATOM */,
                         &actualType, &actualFormat, &nItems, &bytesAfter, &data) != 0 || !data) {
                return false;
            }
            bool found = false;
            if (actualFormat == 32) {
                const auto *atoms = reinterpret_cast<const XAtom *>(data);
                for (unsigned long i = 0; i < nItems; ++i) {
                    if (atoms[i] == needle) {
                        found = true;
                        break;
                    }
                }
            }
            xFree(data);
            return found;
        }
    };

    static X11OcclusionCache cache;
    if (!cache.ensureInit()) return OcclusionReason::None;

    auto quietErr = [](XDisplay *, XErrEvt *) -> int { return 0; };
    ErrorHandlerFn prevErr = cache.xSetErr ? cache.xSetErr(quietErr) : nullptr;
    auto restoreErr = [&]() {
        if (cache.xSetErr && prevErr) cache.xSetErr(prevErr);
    };

    // 1. Check DPMS monitor power state (Standby / Suspend / Off -> pause rendering!)
    if (cache.dpmsInfo) {
        unsigned short powerLevel = 0;
        unsigned char state = 0;
        if (cache.dpmsInfo(cache.dpy, &powerLevel, &state) && state != 0 && powerLevel != 0) {
            restoreErr();
            return OcclusionReason::DisplayOff;
        }
    }

    const XWindow root = cache.xDefaultRoot(cache.dpy);
    const XWindow selfWin = static_cast<XWindow>(window->winId());
    if (!selfWin) {
        restoreErr();
        return OcclusionReason::None;
    }

    unsigned long curDesk = 0;
    const bool hasCurDesk = cache.readSingleCardinal(root, cache.aCurDesktop, curDesk);

    // 2. For non-sticky windows (Studio), pause if switched onto another virtual desktop
    if (checkOtherDesktop && hasCurDesk) {
        unsigned long selfDesk = 0;
        if (cache.readSingleCardinal(selfWin, cache.aWmDesktop, selfDesk)) {
            if (selfDesk != 0xFFFFFFFFUL && selfDesk != curDesk) {
                restoreErr();
                return OcclusionReason::OtherDesktop;
            }
        }
    }

    // 3. Measure our target window's exact root-space pixel rectangle
    XWinAttrs selfAttr{};
    int selfX = 0, selfY = 0;
    XWindow dummyChild = 0;
    if (!cache.xGetAttrs(cache.dpy, selfWin, &selfAttr) || selfAttr.width <= 0 || selfAttr.height <= 0 ||
        !cache.xTranslate(cache.dpy, selfWin, root, 0, 0, &selfX, &selfY, &dummyChild)) {
        restoreErr();
        return OcclusionReason::None;
    }
    const long long selfArea = static_cast<long long>(selfAttr.width) * selfAttr.height;
    const unsigned long selfPid = static_cast<unsigned long>(::getpid());

    // Fetch stacking order (bottom -> top)
    XAtom actualType = 0;
    int actualFormat = 0;
    unsigned long nWins = 0, bytesAfter = 0;
    unsigned char *winData = nullptr;
    if (cache.xGetProp(cache.dpy, root, cache.aClientStacking, 0, 2048, 0, 33 /* XA_WINDOW */,
                       &actualType, &actualFormat, &nWins, &bytesAfter, &winData) != 0 || !winData || nWins == 0) {
        if (winData) { cache.xFree(winData); winData = nullptr; }
        if (cache.xGetProp(cache.dpy, root, cache.aClientList, 0, 2048, 0, 33 /* XA_WINDOW */,
                           &actualType, &actualFormat, &nWins, &bytesAfter, &winData) != 0 || !winData) {
            restoreErr();
            return OcclusionReason::None;
        }
    }

    OcclusionReason result = OcclusionReason::None;
    if (actualFormat == 32 && nWins > 0) {
        const auto *wins = reinterpret_cast<const XWindow *>(winData);
        // Walk top-down and stop once we reach our own window: only windows ABOVE us can occlude us
        for (long idx = static_cast<long>(nWins) - 1; idx >= 0; --idx) {
            const XWindow w = wins[idx];
            if (w == selfWin) break;

            unsigned long pid = 0;
            if (cache.readSingleCardinal(w, cache.aWmPid, pid) && pid == selfPid) continue;

            if (cache.atomListContains(w, cache.aWmType, cache.aTypeDesktop) ||
                cache.atomListContains(w, cache.aWmType, cache.aTypeDock)) {
                continue;
            }
            if (cache.atomListContains(w, cache.aWmState, cache.aStateHidden)) continue;

            if (hasCurDesk) {
                unsigned long wDesk = 0;
                if (cache.readSingleCardinal(w, cache.aWmDesktop, wDesk) &&
                    wDesk != 0xFFFFFFFFUL && wDesk != curDesk) {
                    continue;
                }
            }

            XWinAttrs attr{};
            if (!cache.xGetAttrs(cache.dpy, w, &attr) || attr.map_state != 2 /* IsViewable */) continue;
            if (attr.width <= 0 || attr.height <= 0) continue;

            int wx = 0, wy = 0;
            if (!cache.xTranslate(cache.dpy, w, root, 0, 0, &wx, &wy, &dummyChild)) continue;

            const int ix0 = std::max(selfX, wx);
            const int iy0 = std::max(selfY, wy);
            const int ix1 = std::min(selfX + selfAttr.width, wx + attr.width);
            const int iy1 = std::min(selfY + selfAttr.height, wy + attr.height);
            if (ix1 <= ix0 || iy1 <= iy0) continue;

            const long long interArea = static_cast<long long>(ix1 - ix0) * (iy1 - iy0);
            const bool isFsAtom = cache.atomListContains(w, cache.aWmState, cache.aStateFullscreen);
            const bool coversExactMonitor = (wx <= selfX + 2 && wy <= selfY + 2 &&
                                             wx + attr.width >= selfX + selfAttr.width - 2 &&
                                             wy + attr.height >= selfY + selfAttr.height - 2);
            if ((isFsAtom && interArea * 100 >= selfArea * 80) || (!checkOtherDesktop && coversExactMonitor)) {
                result = OcclusionReason::FullscreenApp;
                break;
            }
        }
    }

    cache.xFree(winData);
    restoreErr();
    return result;
#else
    (void)checkOtherDesktop;
    return OcclusionReason::None;
#endif
}

void configureScreensaverWindow(QWindow *window) {
    if (!window) return;
    window->setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    window->setCursor(QCursor(Qt::BlankCursor));
    window->showFullScreen();
}

} // namespace lull::platform
