# Security Policy

## Privacy & Local-First Guarantees

Lull is designed to run locally on your desktop without telemetry:

- Weather lookups are disabled by default (`weather_enabled = false`) and use HTTPS only when explicitly enabled.
- System audio capture (`audio_reactive`) is disabled by default until explicitly enabled.
- Setting `LULL_OFFLINE=1` disables all outbound network requests (weather, NOAA SWPC space-weather data, and remote MPRIS artwork).
- Stage, wallpaper and ambient sockets use `$XDG_RUNTIME_DIR` with user-only permissions and fall back to `/tmp` when it is unset or empty.

## Reporting a Vulnerability

If you discover a security issue (for example, in IPC parsing, shader/manifest loading, packaging scripts, or desktop integration), please do **not** open a public issue with exploit details.

Instead, report it privately via GitHub Security Advisories on the `Slavro-1/lull` repository with:

1. A clear description of the issue and affected component.
2. Minimal reproduction steps or proof of concept.
3. Your OS, desktop environment (X11/Wayland), and Lull version (`lull --version`).

Reports are reviewed as promptly as possible, and fixes are released with credit to the reporter unless anonymity is requested.
