#include "lull/platform_host.hpp"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>

namespace lull::platform {

PlatformCaps probeCapabilities() {
    PlatformCaps c;
    c.osName = "macos";
    c.sessionName = "cocoa";
    c.wallpaperSupported = true;
    c.screensaverSupported = true;
    return c;
}

bool attachWallpaperWindow(QWindow *window) {
    if (!window) return false;
    window->setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnBottomHint |
                     Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput);
    if (QScreen *scr = window->screen() ? window->screen() : QGuiApplication::primaryScreen()) {
        window->setGeometry(scr->geometry());
    }
    window->show();
    return true;
}

void configureScreensaverWindow(QWindow *window) {
    if (!window) return;
    window->setFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    window->setCursor(QCursor(Qt::BlankCursor));
    window->showFullScreen();
}

OcclusionReason checkWindowOcclusion(QWindow * /*window*/, bool /*checkOtherDesktop*/) {
    return OcclusionReason::None;
}

} // namespace lull::platform
