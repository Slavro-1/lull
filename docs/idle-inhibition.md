# Investigating a KDE Plasma Idle Blocker

When `lull-idle` does not automatically launch after your configured delay on KDE Plasma, PowerDevil or another user service may be holding a session screen-idle inhibition.

## Diagnosing Active Blockers

Run the built-in diagnostic command to separate idle-time tracking, screen-lock state, power policy, and active D-Bus inhibitors:

```bash
lull-idle --diagnose
```

Common causes on KDE Plasma:

1. **AC Power / Screen-Lock Inhibitors:** Custom user services or desktop widgets that call `org.freedesktop.ScreenSaver.Inhibit` (for example, to keep the session unlocked while on AC power) can conflict with Lull's default **only while charging** setting, leaving no eligible idle window.
2. **Active Media or Fullscreen Applications:** Browsers, video players, and games hold legitimate D-Bus inhibitors while playing. Lull always honors these and never bypasses desktop power or lock policies.
3. **PowerDevil Policy vs. Inhibitor List:** On older Plasma releases, PowerDevil reports all active inhibition requests together. Use `lull-idle --diagnose` to inspect which request is actually holding back launch.

While an automatic launch is inhibited, you can always start Lull manually with `lull` or `lull --world <id>`.
