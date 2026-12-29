#include "lull/platform_host.hpp"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace {

BOOL CALLBACK findWorkerWProc(HWND topHandle, LPARAM lParam) {
    HWND shell = FindWindowExW(topHandle, nullptr, L"SHELLDLL_DefView", nullptr);
    if (shell != nullptr) {
        HWND *outWorker = reinterpret_cast<HWND *>(lParam);
        *outWorker = FindWindowExW(nullptr, topHandle, L"WorkerW", nullptr);
        return FALSE;
    }
    return TRUE;
}

} // namespace
#endif

namespace lull::platform {

PlatformCaps probeCapabilities() {
    PlatformCaps c;
    c.osName = "windows";
    c.sessionName = "win32";
    c.wallpaperSupported = true;
    c.screensaverSupported = true;
    return c;
}

bool attachWallpaperWindow(QWindow *window) {
    if (!window) return false;
    window->setFlags(Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    QRect geom;
    if (QScreen *scr = window->screen() ? window->screen() : QGuiApplication::primaryScreen()) {
        geom = scr->geometry();
        window->setGeometry(geom);
    }
    window->show();

#if defined(_WIN32)
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) return false;
    DWORD_PTR result = 0;
    SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &result);

    HWND workerW = nullptr;
    EnumWindows(findWorkerWProc, reinterpret_cast<LPARAM>(&workerW));

    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) return false;

    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    SetWindowLongPtrW(hwnd, GWL_STYLE, (style & ~WS_POPUP) | WS_CHILD);
    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE,
                      exStyle | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW);

    const qreal dpr = window->devicePixelRatio() > 0.0 ? window->devicePixelRatio() : 1.0;
    const int w = geom.width() > 0 ? static_cast<int>(geom.width() * dpr + 0.5) : GetSystemMetrics(SM_CXSCREEN);
    const int h = geom.height() > 0 ? static_cast<int>(geom.height() * dpr + 0.5) : GetSystemMetrics(SM_CYSCREEN);

    if (workerW) {
        // Classic Win10 / Win11 <= 23H2: top-level WorkerW sibling behind SHELLDLL_DefView
        SetParent(hwnd, workerW);
        SetWindowPos(hwnd, HWND_TOP, 0, 0, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        // Windows 11 24H2 / 25H2 / 26H2 raised desktop: SHELLDLL_DefView and WorkerW are children of Progman.
        // Place our window as a child of Progman immediately below SHELLDLL_DefView (icons) and above WorkerW.
        HWND defView = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr);
        SetParent(hwnd, progman);
        SetWindowPos(hwnd, defView ? defView : HWND_BOTTOM, 0, 0, w, h,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    return true;
#else
    return false;
#endif
}

void configureScreensaverWindow(QWindow *window) {
    if (!window) return;
    window->setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    window->setCursor(QCursor(Qt::BlankCursor));
    window->showFullScreen();
}

OcclusionReason checkWindowOcclusion(QWindow *window, bool /*checkOtherDesktop*/) {
    if (!window) return OcclusionReason::None;
#if defined(_WIN32)
    // Pause when workstation is locked or on secure desktop
    HDESK hDesk = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (!hDesk) {
        return OcclusionReason::DisplayOff;
    }
    CloseDesktop(hDesk);

    HWND fg = GetForegroundWindow();
    if (!fg || !IsWindowVisible(fg) || IsIconic(fg)) return OcclusionReason::None;

    DWORD fgPid = 0;
    GetWindowThreadProcessId(fg, &fgPid);
    if (fgPid == GetCurrentProcessId()) return OcclusionReason::None;

    wchar_t cls[64] = {};
    if (GetClassNameW(fg, cls, 64) > 0) {
        if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 ||
            wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0) {
            return OcclusionReason::None;
        }
    }

    HWND selfHwnd = reinterpret_cast<HWND>(window->winId());
    if (!selfHwnd) return OcclusionReason::None;

    HMONITOR selfMon = MonitorFromWindow(selfHwnd, MONITOR_DEFAULTTONEAREST);
    HMONITOR fgMon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    if (!selfMon || selfMon != fgMon) return OcclusionReason::None;

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    RECT fgRect{};
    if (!GetMonitorInfoW(selfMon, &mi) || !GetWindowRect(fg, &fgRect)) return OcclusionReason::None;

    const RECT &mr = mi.rcMonitor;
    if (fgRect.left <= mr.left + 2 && fgRect.top <= mr.top + 2 &&
        fgRect.right >= mr.right - 2 && fgRect.bottom >= mr.bottom - 2) {
        return OcclusionReason::FullscreenApp;
    }
#endif
    return OcclusionReason::None;
}

} // namespace lull::platform
