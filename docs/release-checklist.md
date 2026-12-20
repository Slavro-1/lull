# Lull Release Checklist

## Automated checks

- [ ] Build native engine cleanly: `make -C engine clean all` and `make -C engine sanitize`.
- [ ] Build Qt 6 Studio cleanly: `make -C qt_studio`.
- [ ] Run Bash syntax checks on `install.sh`, `uninstall.sh`, `installer/dependencies.sh`, `packaging/build-deb.sh`, and `packaging/build-tarball.sh`.
- [ ] Run Python compilation on `lull`, `lull-config`, `lull-idle`, `lull-tray`, `lull_app/`, `installer/`, `packaging/`, and `tests/`.
- [ ] Run `/usr/bin/python3 installer/install_files.py validate`.
- [ ] Run `/usr/bin/python3 -m unittest discover -s tests -p 'test_*.py'`.
- [ ] Build `.deb` and `.tar.xz` packages and validate `lull.desktop` (`desktop-file-validate`) and `io.github.slavro_1.lull.metainfo.xml` (`appstreamcli validate --no-net`).

## Desktop session checks

- [ ] Open `lull --studio` and verify the world browser, left-anchored Look & Clocks and Sound sheets, Built-in / Classic / Off clock modes, Adaptive Now-Playing card, and touch-the-canvas ripples.
- [ ] Verify `lull wallpaper diagnose`, `lull wallpaper apply rainroom`, and `lull wallpaper restore`.
- [ ] Check `lull-tray --check` and live tray icon/menu in your session.
- [ ] Check `lull-idle --diagnose`, run `lull-idle --test`, observe a single fullscreen stage window and dismiss it with input, then confirm `lull-idle --status`.
- [ ] Verify clean `.deb` and portable tarball install/uninstall without leaving orphaned files or overwriting `~/.config/lull`.
