#pragma once

#include <QWindow>
#include <string>

namespace lull::platform {

struct PlatformCaps {
    std::string osName;
    std::string sessionName;
    bool wallpaperSupported = false;
    bool screensaverSupported = true;
};

PlatformCaps probeCapabilities();

enum class OcclusionReason {
    None,
    FullscreenApp,
    DisplayOff,
    OtherDesktop,
};

/* Configures window as a behind-desktop-icons click-through live wallpaper surface. */
bool attachWallpaperWindow(QWindow *window);

/* Configures window as a frameless stays-on-top screensaver surface with hidden cursor. */
void configureScreensaverWindow(QWindow *window);

/* Checks whether `window` is completely covered by a fullscreen window on its monitor,
   the display/session is powered off or locked, or (when `checkOtherDesktop` is true)
   the window sits on a non-active virtual desktop. */
OcclusionReason checkWindowOcclusion(QWindow *window, bool checkOtherDesktop = false);

} // namespace lull::platform
