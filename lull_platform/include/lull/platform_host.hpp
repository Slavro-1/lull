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

/* Configures window as a behind-desktop-icons click-through live wallpaper surface. */
bool attachWallpaperWindow(QWindow *window);

/* Configures window as a frameless stays-on-top screensaver surface with hidden cursor. */
void configureScreensaverWindow(QWindow *window);

} // namespace lull::platform
