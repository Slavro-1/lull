"""Native libadwaita Preferences, Command Palette, and Keyboard Shortcuts dialogs."""
from __future__ import annotations

from typing import Any, Callable

import gi

gi.require_version('Gtk', '4.0')
gi.require_version('Adw', '1')
from gi.repository import Adw, Gdk, Gtk, Pango

from .moods import PLAYLIST_CHOICES


def build_preferences_dialog(
    *,
    parent: Gtk.Window,
    settings: dict[str, Any],
    idle_state: dict[str, Any],
    wallpaper_status: str,
    wallpaper_active: bool,
    ambient_active: bool,
    playlist_count: int,
    rotation_remaining: float,
    on_setting_change: Callable[[dict[str, Any]], None],
    on_idle_change: Callable[[bool, int], None],
    on_snooze: Callable[[str], None],
    on_rotate_now: Callable[[], None],
    on_start_saver: Callable[[], None],
    on_toggle_wallpaper: Callable[[bool], None],
    on_toggle_ambient: Callable[[bool], None],
    on_open_lab: Callable[[], None],
    on_export_4k: Callable[[], None],
    on_export_mp4: Callable[[], None],
    on_copy_diagnostics: Callable[[], str],
    on_reset_all: Callable[[], None],
    on_show_shortcuts: Callable[[], None],
) -> Adw.PreferencesDialog:
    dlg = Adw.PreferencesDialog()
    dlg.set_title('Preferences')
    dlg.set_search_enabled(True)
    syncing = {'v': True}

    # =========================================================================
    # Page 1: Playback & Rotation
    # =========================================================================
    p_play = Adw.PreferencesPage(title='Playback', icon_name='media-playlist-shuffle-symbolic')

    g_rot = Adw.PreferencesGroup(
        title='World Rotation',
        description='Cycle smoothly through a mood playlist while Studio or Wallpaper is running.',
    )
    pl_keys = [k for k, _ in PLAYLIST_CHOICES]
    pl_row = Adw.ComboRow(title='Mood playlist')
    pl_row.set_model(Gtk.StringList.new([lbl for _, lbl in PLAYLIST_CHOICES]))
    cur_pl = str(settings.get('playlist', 'all'))
    pl_row.set_selected(pl_keys.index(cur_pl) if cur_pl in pl_keys else 0)
    if rotation_remaining > 0:
        mins, secs = divmod(int(rotation_remaining), 60)
        pl_row.set_subtitle(f'{playlist_count} worlds · Next switch in {mins}m {secs:02d}s')
    else:
        pl_row.set_subtitle(f'{playlist_count} worlds in playlist')

    def _on_pl(row: Adw.ComboRow, _p: Any) -> None:
        if not syncing['v']:
            idx = row.get_selected()
            if 0 <= idx < len(pl_keys):
                pl = pl_keys[idx]
                on_setting_change({'playlist': pl, 'day_arc': pl == 'day_arc'})

    pl_row.connect('notify::selected', _on_pl)
    g_rot.add(pl_row)

    rot_vals = (0, 5, 10, 20, 30)
    rot_labels = ('Off', 'Every 5 minutes', 'Every 10 minutes', 'Every 20 minutes', 'Every 30 minutes')
    rot_row = Adw.ComboRow(title='Auto-rotate interval')
    rot_row.set_model(Gtk.StringList.new(list(rot_labels)))
    cur_min = int(settings.get('minutes', 10))
    rot_row.set_selected(rot_vals.index(cur_min) if cur_min in rot_vals else 2)
    rot_row.connect(
        'notify::selected',
        lambda r, _p: None if syncing['v'] else on_setting_change({'minutes': rot_vals[r.get_selected()]}),
    )
    g_rot.add(rot_row)

    ord_keys = ('random', 'sequential', 'day_arc')
    ord_labels = ('Random', 'Sequential', 'Circadian Day Arc')
    ord_row = Adw.ComboRow(title='Playback order')
    ord_row.set_model(Gtk.StringList.new(list(ord_labels)))
    cur_ord = str(settings.get('order', 'random'))
    ord_row.set_selected(ord_keys.index(cur_ord) if cur_ord in ord_keys else 0)
    ord_row.connect(
        'notify::selected',
        lambda r, _p: None if syncing['v'] else on_setting_change({'order': ord_keys[r.get_selected()]}),
    )
    g_rot.add(ord_row)

    act_row = Adw.ActionRow(title='Immediate actions')
    b_rot = Gtk.Button(label='Next World')
    b_rot.set_valign(Gtk.Align.CENTER)
    b_rot.connect('clicked', lambda _b: on_rotate_now())
    b_sav = Gtk.Button(label='Start Screensaver')
    b_sav.add_css_class('lull-accent-pill')
    b_sav.set_valign(Gtk.Align.CENTER)
    b_sav.connect('clicked', lambda _b: (dlg.close(), on_start_saver()))
    act_row.add_suffix(b_rot)
    act_row.add_suffix(b_sav)
    g_rot.add(act_row)
    p_play.add(g_rot)

    g_perf = Adw.PreferencesGroup(title='Pacing &amp; Power')
    pac_keys = ('silent', 'whisper', 'ultra')
    pac_labels = ('Eco (30 fps · low power)', 'Smooth (60–72 fps)', 'Native (max refresh)')
    pac_row = Adw.ComboRow(title='Frame pacing')
    pac_row.set_model(Gtk.StringList.new(list(pac_labels)))
    cur_pac = str(settings.get('pacing', 'whisper'))
    pac_row.set_selected(pac_keys.index(cur_pac) if cur_pac in pac_keys else 1)
    pac_row.connect(
        'notify::selected',
        lambda r, _p: None if syncing['v'] else on_setting_change({'pacing': pac_keys[r.get_selected()]}),
    )
    g_perf.add(pac_row)

    bat_row = Adw.SwitchRow(
        title='Battery auto-eco',
        subtitle='Automatically step down to Eco pacing when unplugged',
    )
    bat_row.set_active(bool(settings.get('battery_auto_eco', True)))
    bat_row.connect(
        'notify::active',
        lambda r, _p: None if syncing['v'] else on_setting_change({'battery_auto_eco': r.get_active()}),
    )
    g_perf.add(bat_row)

    click_row = Adw.SwitchRow(
        title='Subtle tactile UI clicks',
        subtitle='Soft damped acoustic feedback when toggling controls',
    )
    click_row.set_active(bool(settings.get('ui_clicks', False)))
    click_row.connect(
        'notify::active',
        lambda r, _p: None if syncing['v'] else on_setting_change({'ui_clicks': r.get_active()}),
    )
    g_perf.add(click_row)
    p_play.add(g_perf)
    dlg.add(p_play)

    # =========================================================================
    # Page 2: Desktop & Auto-Idle
    # =========================================================================
    p_desk = Adw.PreferencesPage(title='Desktop', icon_name='preferences-desktop-display-symbolic')

    g_idle = Adw.PreferencesGroup(
        title='Auto-Idle Screensaver',
        description='Launches fullscreen Lull automatically when you step away. Videos, games, and system inhibitors are always honored.',
    )
    idle_on = bool(idle_state.get('enabled', False))
    idle_min = int(round(float(idle_state.get('minutes', 13))))
    snooze_min = int(idle_state.get('paused_min', 0))

    idle_sw = Adw.SwitchRow(title='Enable auto-idle screensaver')
    idle_sw.set_active(idle_on)

    delay_vals = (5, 10, 13, 15, 30)
    delay_labels = ('5 minutes', '10 minutes', '13 minutes', '15 minutes', '30 minutes')
    delay_row = Adw.ComboRow(title='Idle delay')
    delay_row.set_model(Gtk.StringList.new(list(delay_labels)))
    delay_row.set_selected(delay_vals.index(idle_min) if idle_min in delay_vals else 2)
    delay_row.set_visible(idle_on)

    snooze_vals = ('off', '30', '60', '120', 'forever')
    snooze_labels = ('Active (not snoozed)', 'Snooze 30 minutes', 'Snooze 1 hour', 'Snooze 2 hours', 'Snooze until resumed')
    snooze_row = Adw.ComboRow(title='Temporary snooze (Caffeine)')
    snooze_row.set_model(Gtk.StringList.new(list(snooze_labels)))
    if snooze_min < 0:
        snooze_row.set_selected(4)
    elif snooze_min >= 90:
        snooze_row.set_selected(3)
    elif snooze_min >= 45:
        snooze_row.set_selected(2)
    elif snooze_min > 0:
        snooze_row.set_selected(1)
    else:
        snooze_row.set_selected(0)
    snooze_row.set_visible(idle_on)

    def _on_idle_toggle(row: Adw.SwitchRow, _p: Any) -> None:
        if syncing['v']:
            return
        en = row.get_active()
        delay_row.set_visible(en)
        snooze_row.set_visible(en)
        on_idle_change(en, delay_vals[delay_row.get_selected()])

    def _on_delay(row: Adw.ComboRow, _p: Any) -> None:
        if not syncing['v']:
            on_idle_change(idle_sw.get_active(), delay_vals[row.get_selected()])

    def _on_snooze(row: Adw.ComboRow, _p: Any) -> None:
        if not syncing['v']:
            on_snooze(snooze_vals[row.get_selected()])

    idle_sw.connect('notify::active', _on_idle_toggle)
    delay_row.connect('notify::selected', _on_delay)
    snooze_row.connect('notify::selected', _on_snooze)
    g_idle.add(idle_sw)
    g_idle.add(delay_row)
    g_idle.add(snooze_row)
    p_desk.add(g_idle)

    g_bg = Adw.PreferencesGroup(title='Background Surfaces')
    wp_row = Adw.SwitchRow(title='Live desktop wallpaper', subtitle=wallpaper_status)
    wp_row.set_active(wallpaper_active)
    wp_row.connect(
        'notify::active',
        lambda r, _p: None if syncing['v'] else on_toggle_wallpaper(r.get_active()),
    )
    g_bg.add(wp_row)

    amb_row = Adw.SwitchRow(
        title='Background ambient audio',
        subtitle='Keep zero-GPU soundscape playing after closing Studio',
    )
    amb_row.set_active(ambient_active)
    amb_row.connect(
        'notify::active',
        lambda r, _p: None if syncing['v'] else on_toggle_ambient(r.get_active()),
    )
    g_bg.add(amb_row)

    mm_keys = ('mirror', 'pair', 'independent', 'primary')
    mm_labels = ('Mirror across displays', 'Complementary companion world', 'Independent per display', 'Primary display only')
    mm_row = Adw.ComboRow(title='Multi-monitor screensaver')
    mm_row.set_model(Gtk.StringList.new(list(mm_labels)))
    cur_mm = str(settings.get('multi_monitor', 'mirror'))
    mm_row.set_selected(mm_keys.index(cur_mm) if cur_mm in mm_keys else 0)
    mm_row.connect(
        'notify::selected',
        lambda r, _p: None if syncing['v'] else on_setting_change({'multi_monitor': mm_keys[r.get_selected()]}),
    )
    g_bg.add(mm_row)

    ambi_row = Adw.SwitchRow(
        title='Ambilight room/keyboard bridge',
        subtitle='Stream 4×2 scene color grid to OpenRGB / Hue / Yeelight',
    )
    ambi_row.set_active(bool(settings.get('ambilight_enabled', False)))
    ambi_row.connect(
        'notify::active',
        lambda r, _p: None if syncing['v'] else on_setting_change({'ambilight_enabled': r.get_active()}),
    )
    g_bg.add(ambi_row)
    p_desk.add(g_bg)
    dlg.add(p_desk)

    # =========================================================================
    # Page 3: Creative Tools & Troubleshooting
    # =========================================================================
    p_tools = Adw.PreferencesPage(title='Tools', icon_name='applications-utilities-symbolic')

    g_exp = Adw.PreferencesGroup(title='Export &amp; World Lab')
    exp_row = Adw.ActionRow(
        title='Capture active world',
        subtitle='Saves to ~/Pictures/lull/ (MP4 exports are silent H.264)',
    )
    b4k = Gtk.Button(label='4K PNG')
    b4k.set_valign(Gtk.Align.CENTER)
    b4k.connect('clicked', lambda _b: on_export_4k())
    bmp4 = Gtk.Button(label='15s MP4')
    bmp4.set_valign(Gtk.Align.CENTER)
    bmp4.connect('clicked', lambda _b: on_export_mp4())
    exp_row.add_suffix(b4k)
    exp_row.add_suffix(bmp4)
    g_exp.add(exp_row)

    lab_row = Adw.ActionRow(
        title='World Lab (L)',
        subtitle='Live GPU pass timings, shader reload, and A/B split-screen comparison',
    )
    blab = Gtk.Button(label='Open Lab')
    blab.set_valign(Gtk.Align.CENTER)
    blab.connect('clicked', lambda _b: (dlg.close(), on_open_lab()))
    lab_row.add_suffix(blab)
    g_exp.add(lab_row)
    p_tools.add(g_exp)

    g_help = Adw.PreferencesGroup(title='Help &amp; Troubleshooting')
    sh_row = Adw.ActionRow(title='Keyboard shortcuts', subtitle='View all navigation and canvas keys')
    bsh = Gtk.Button(label='View (?)')
    bsh.set_valign(Gtk.Align.CENTER)
    bsh.connect('clicked', lambda _b: (dlg.close(), on_show_shortcuts()))
    sh_row.add_suffix(bsh)
    g_help.add(sh_row)

    diag_row = Adw.ActionRow(
        title='Copy scrubbed diagnostics',
        subtitle='Anonymized report safe for bug reports (redacts paths, IPs, and location)',
    )
    bdiag = Gtk.Button(label='Copy Report')
    bdiag.set_valign(Gtk.Align.CENTER)

    def _do_diag(_b: Gtk.Button) -> None:
        report = on_copy_diagnostics()
        clip = Gdk.Display.get_default().get_clipboard()
        clip.set(report)
        diag_row.set_subtitle('Copied anonymized diagnostics to clipboard and saved to cache.')

    bdiag.connect('clicked', _do_diag)
    diag_row.add_suffix(bdiag)
    g_help.add(diag_row)

    rst_row = Adw.ActionRow(
        title='Reset all preferences',
        subtitle='Restores factory settings while keeping custom forked worlds intact',
    )
    brst = Gtk.Button(label='Reset…')
    brst.add_css_class('destructive-action')
    brst.set_valign(Gtk.Align.CENTER)

    def _confirm_reset(_b: Gtk.Button) -> None:
        alert = Adw.AlertDialog(
            heading='Reset all Lull preferences?',
            body='This restores default Studio settings and world parameters. Your custom worlds in ~/.config/lull/worlds/ will not be deleted.',
        )
        alert.add_response('cancel', 'Cancel')
        alert.add_response('reset', 'Reset Preferences')
        alert.set_response_appearance('reset', Adw.ResponseAppearance.DESTRUCTIVE)
        alert.set_default_response('cancel')
        alert.set_close_response('cancel')

        def _on_resp(_d: Adw.AlertDialog, resp: str) -> None:
            if resp == 'reset':
                on_reset_all()
                dlg.close()

        alert.connect('response', _on_resp)
        alert.present(parent)

    brst.connect('clicked', _confirm_reset)
    rst_row.add_suffix(brst)
    g_help.add(rst_row)
    p_tools.add(g_help)

    dlg.add(p_tools)
    syncing['v'] = False
    return dlg


def build_command_palette_dialog(
    *,
    catalog: list[dict[str, Any]],
    actions: list[tuple[str, str, Callable[[], None]]],
    on_select_world: Callable[[str], None],
) -> Adw.Dialog:
    dlg = Adw.Dialog()
    dlg.set_title('Quick Jump')
    dlg.set_content_width(480)
    dlg.set_content_height(420)

    root = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
    root.set_margin_top(14)
    root.set_margin_bottom(14)
    root.set_margin_start(14)
    root.set_margin_end(14)

    entry = Gtk.SearchEntry()
    entry.set_placeholder_text('Jump to any world or command…')
    entry.add_css_class('lull-search-entry')
    root.append(entry)

    scroll = Gtk.ScrolledWindow()
    scroll.set_vexpand(True)
    scroll.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
    listbox = Gtk.ListBox()
    listbox.set_selection_mode(Gtk.SelectionMode.SINGLE)
    listbox.add_css_class('boxed-list')
    scroll.set_child(listbox)
    root.append(scroll)

    callbacks: list[Callable[[], None]] = []

    def rebuild() -> None:
        while (row := listbox.get_first_child()) is not None:
            listbox.remove(row)
        callbacks.clear()
        q = entry.get_text().strip().lower()

        def add_item(title: str, sub: str, badge: str, fn: Callable[[], None]) -> None:
            row = Gtk.ListBoxRow()
            box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
            box.set_margin_top(7)
            box.set_margin_bottom(7)
            box.set_margin_start(10)
            box.set_margin_end(10)
            left = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=1)
            left.set_hexpand(True)
            t = Gtk.Label(label=title, xalign=0.0)
            t.set_ellipsize(Pango.EllipsizeMode.END)
            s = Gtk.Label(label=sub, xalign=0.0)
            s.add_css_class('lull-muted')
            s.set_ellipsize(Pango.EllipsizeMode.END)
            left.append(t)
            left.append(s)
            box.append(left)
            b = Gtk.Label(label=badge)
            b.add_css_class('lull-muted')
            b.set_valign(Gtk.Align.CENTER)
            box.append(b)
            row.set_child(box)
            listbox.append(row)
            callbacks.append(fn)

        for w in catalog:
            hay = f"{w.get('name', '')} {w.get('id', '')} {w.get('subtitle', '')}".lower()
            if not q or q in hay:
                wid = w['id']
                add_item(w.get('name', wid), w.get('subtitle', ''), 'World', lambda i=wid: on_select_world(i))
            if len(callbacks) >= 8:
                break

        for label, hint, fn in actions:
            if not q or q in label.lower() or q in hint.lower():
                add_item(label, hint, 'Action', fn)
            if len(callbacks) >= 16:
                break

        if not callbacks:
            add_item('No matching worlds or commands', 'Click or press Enter to clear search', '', lambda: entry.set_text(''))

        first = listbox.get_row_at_index(0)
        if first is not None:
            listbox.select_row(first)

    def trigger_selected() -> None:
        row = listbox.get_selected_row()
        if row is not None:
            idx = row.get_index()
            if 0 <= idx < len(callbacks):
                fn = callbacks[idx]
                if entry.get_text().strip() and len(callbacks) == 1 and row.get_child() is not None:
                    fn()
                    return
                dlg.close()
                fn()

    entry.connect('search-changed', lambda _e: rebuild())
    entry.connect('stop-search', lambda _e: dlg.close())
    entry.connect('activate', lambda _e: trigger_selected())
    listbox.connect('row-activated', lambda _lb, _r: trigger_selected())

    key_ctl = Gtk.EventControllerKey()

    def on_key(_c: Gtk.EventControllerKey, keyval: int, _kc: int, _state: Gdk.ModifierType) -> bool:
        if keyval == Gdk.KEY_Down:
            row = listbox.get_selected_row()
            nxt = listbox.get_row_at_index((row.get_index() + 1) if row else 0)
            if nxt is not None:
                listbox.select_row(nxt)
            return True
        if keyval == Gdk.KEY_Up:
            row = listbox.get_selected_row()
            prv = listbox.get_row_at_index(max(0, (row.get_index() - 1) if row else 0))
            if prv is not None:
                listbox.select_row(prv)
            return True
        return False

    key_ctl.connect('key-pressed', on_key)
    root.add_controller(key_ctl)

    rebuild()
    dlg.set_child(root)
    entry.grab_focus()
    return dlg


def build_shortcuts_dialog(parent: Gtk.Window) -> Gtk.ShortcutsWindow:
    win = Gtk.ShortcutsWindow(transient_for=parent, modal=True)
    section = Gtk.ShortcutsSection(visible=True, section_name='shortcuts', title='Lull Studio')

    groups = (
        (
            'Navigation & Sheets',
            (
                ('G', 'Browse Worlds'),
                ('slash <Ctrl>K', 'Quick Jump & Commands'),
                ('A', 'Soundscape Mixer'),
                ('C', 'Clock & Look Sheet'),
                ('<Ctrl>comma', 'Preferences'),
                ('Escape', 'Close Sheet / Exit Zen'),
            ),
        ),
        (
            'Canvas & Playback',
            (
                ('Left Right', 'Previous / Next World'),
                ('S', 'Favorite Current World'),
                ('H', 'Zen Mode (Hide Chrome)'),
                ('F F11', 'Toggle Fullscreen'),
                ('L', 'World Lab (GPU Profiler)'),
                ('R', 'Reload Active World Shaders'),
            ),
        ),
    )

    for gtitle, items in groups:
        grp = Gtk.ShortcutsGroup(title=gtitle, visible=True)
        for accel, title in items:
            grp.append(Gtk.ShortcutsShortcut(accelerator=accel, title=title, visible=True))
        section.append(grp)
    win.append(section)
    return win
