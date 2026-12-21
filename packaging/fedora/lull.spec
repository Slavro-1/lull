Name:           lull
Version:        1.1.1
Release:        1%{?dist}
Summary:        Living Canvas — OpenGL 4.3+ ambient worlds, procedural soundscapes, and live wallpapers
License:        GPL-3.0-or-later AND CC-BY-NC-SA-4.0 AND HPND-sell-variant
URL:            https://github.com/Slavro-1/lull
Source0:        https://github.com/Slavro-1/lull/releases/download/v%{version}/lull-%{version}.tar.gz

BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  make
BuildRequires:  pkgconf-pkg-config
BuildRequires:  SDL2-devel
BuildRequires:  mesa-libGL-devel
BuildRequires:  mesa-libEGL-devel
BuildRequires:  mesa-libgbm-devel
BuildRequires:  cairo-devel
BuildRequires:  pango-devel
BuildRequires:  pulseaudio-libs-devel
BuildRequires:  libX11-devel
BuildRequires:  libXext-devel
BuildRequires:  libXrandr-devel
BuildRequires:  wayland-devel
BuildRequires:  wayland-protocols-devel
BuildRequires:  json-glib-devel
BuildRequires:  glib2-devel
BuildRequires:  zlib-devel
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qtdeclarative-devel
BuildRequires:  qt6-qtshadertools-devel
BuildRequires:  python3 >= 3.11

Requires:       SDL2
Requires:       mesa-libGL
Requires:       mesa-libEGL
Requires:       mesa-dri-drivers
Requires:       mesa-libgbm
Requires:       cairo
Requires:       pango
Requires:       pulseaudio-libs
Requires:       libX11
Requires:       libXext
Requires:       libXrandr
Requires:       libwayland-client
Requires:       libwayland-egl
Requires:       json-glib
Requires:       gtk4
Requires:       libadwaita
Requires:       qt6-qtbase
Requires:       qt6-qtdeclarative
Requires:       qt6-qtwayland
Requires:       glib2
Requires:       zlib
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
Lull (Living Canvas) ships 24 ambient worlds with OpenGL 4.3+ and an
OpenGL 3.3 fallback for fragment worlds. It includes bespoke clocks,
a two-layer procedural soundscape mixer, live X11 and Wayland
(zwlr_layer_shell_v1) wallpapers, graphical-session idle activation,
and a StatusNotifierItem system tray.

%prep
%autosetup -n lull-%{version}

%build
%make_build -C engine all
%make_build -C qt_studio all

%install
python3 -I packaging/stage_install.py --destdir %{buildroot} --prefix /usr

%check
./engine/bin/lull-stage --version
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
%{_datadir}/icons/hicolor/scalable/apps/lull-symbolic.svg
%{_datadir}/icons/hicolor/scalable/status/lull-symbolic.svg
%{_datadir}/metainfo/io.github.slavro_1.lull.metainfo.xml
%{_datadir}/doc/lull/copyright

%changelog
* Mon Dec 21 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 1.1.1-1
- Raise playback gain for soundscapes, interface clicks, and chimes

* Mon Dec 21 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 1.1.0-1
- Update to Lull 1.1.0 with split licensing, Qt Wayland support, and GPU fallbacks

* Sun Dec 20 2026 Slavro-1 <Slavro-1@users.noreply.github.com> - 1.0.0-1
- Initial standalone Lull (Living Canvas) RPM specification
