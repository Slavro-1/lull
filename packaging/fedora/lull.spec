Name:           lull
Version:        2.0.6
Release:        1%{?dist}
Summary:        Living Canvas — real-time ambient worlds, musical soundscapes, and live wallpapers
License:        GPL-3.0-or-later AND CC-BY-NC-SA-4.0 AND HPND-sell-variant
URL:            https://github.com/Slavro-1/lull
Source0:        https://github.com/Slavro-1/lull/archive/refs/tags/v%{version}/lull-%{version}.tar.gz

BuildRequires:  cmake
BuildRequires:  ninja-build
BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  pkgconf-pkg-config
BuildRequires:  vulkan-headers
BuildRequires:  vulkan-loader-devel
BuildRequires:  mesa-libGL-devel
BuildRequires:  mesa-libEGL-devel
BuildRequires:  pulseaudio-libs-devel
BuildRequires:  libX11-devel
BuildRequires:  libXext-devel
BuildRequires:  wayland-devel
BuildRequires:  wayland-protocols-devel
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtbase-private-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  qt6-qtshadertools-devel
BuildRequires:  python3 >= 3.11

Requires:       vulkan-loader
Requires:       libglvnd-opengl
Requires:       mesa-libGL
Requires:       mesa-libEGL
Requires:       mesa-dri-drivers
Requires:       pulseaudio-libs
Requires:       libX11
Requires:       libXext
Requires:       libwayland-client
Requires:       qt6-qtbase
Requires:       qt6-qtdeclarative
Requires:       qt6-qtshadertools
Requires:       qt6-qtwayland
Requires:       python3 >= 3.11
Requires:       python3-gobject
Requires:       python3-cairo
Requires:       python3-pillow

Recommends:     xprintidle
Recommends:     ffmpeg
Recommends:     playerctl
Recommends:     wl-clipboard
Recommends:     xclip

%description
Lull brings 25 animated screensaver and live wallpaper scenes, custom photo and
video scenes you can build without coding, ambient music soundscapes, built-in
clocks, live desktop wallpapers, automatic idle activation, and a system tray.

%prep
%autosetup -n lull-%{version}

%build
cmake -B build-v2 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-v2

%install
python3 -I packaging/stage_install.py --destdir %{buildroot} --prefix /usr

%check
./build-v2/test_lull_core_and_shaders .
python3 -I installer/install_files.py validate

%files
%license %{_datadir}/licenses/lull/
%{_bindir}/lull
%{_bindir}/lull-config
%{_bindir}/lull-idle
%{_bindir}/lull-tray
%{_prefix}/lib/lull/
%{_datadir}/applications/lull.desktop
%{_datadir}/icons/hicolor/scalable/apps/lull.svg
%{_datadir}/icons/hicolor/512x512/apps/lull.png
%{_datadir}/icons/hicolor/scalable/apps/lull-symbolic.svg
%{_datadir}/icons/hicolor/scalable/status/lull-symbolic.svg
%{_datadir}/metainfo/io.github.slavro_1.lull.metainfo.xml
%{_datadir}/doc/lull/copyright

%changelog
* Wed Dec 30 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 2.0.6-1
- Fix visual glitches in Ferrofluid Study, Chladni, and Gilded Physarum across Intel, AMD, and NVIDIA graphics, and fix Linux in-app updates

* Tue Dec 29 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 2.0.5-1
- Smooth live wallpapers on KDE Plasma and Wayland, Windows 11 startup/wallpaper/scaling/Studio fixes, pre-built artwork for illustrated scenes, and upgraded app icons

* Tue Dec 29 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 2.0.4-1
- Real moon phases across 4 sky worlds, full 24h cycle for Midnight Sleeper, fuller Open Swell clouds, X11 wallpaper fix, silent wallpaper default, and automatic fullscreen/screensaver pause

* Sun Dec 27 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 2.0.3-1
- Add Midnight Sleeper alpine night train world and fix auto-idle audio blocker loop

* Sat Dec 26 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 2.0.2-1
- Fix washed-out colors on OpenGL and unify linear color handling across all GPUs

* Sat Dec 26 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 2.0.1-1
- Self-contained Qt 6.8 Linux runtime, scene rotation fixes, and rate-limit-free updater

* Fri Dec 25 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 2.0.0-1
- Rebuilt on C++20 and Qt 6.8 QRhi (Vulkan / OpenGL / DX12)
- Added real-instrument generative musical soundscapes (TinySoundFont + 20 acoustic instruments)
- Added custom photo and video worlds with optional weather/particle overlays
- Cross-distro auto-idle improvements and refreshed monochrome floating-paper icon

* Mon Dec 21 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 1.1.1-1
- Raise playback gain for soundscapes, interface clicks, and chimes

* Mon Dec 21 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 1.1.0-1
- Update to Lull 1.1.0 with split licensing, Qt Wayland support, and GPU fallbacks

* Sun Dec 20 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 1.0.0-1
- Initial standalone Lull (Living Canvas) RPM specification
