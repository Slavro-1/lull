"""Focused, transient floating sheets over the live OpenGL canvas."""
from __future__ import annotations

from pathlib import Path
from typing import Any, Callable

import gi

gi.require_version('Gtk', '4.0')
gi.require_version('Adw', '1')
gi.require_version('Gdk', '4.0')
from gi.repository import Gdk, Gio, GLib, Gtk, Pango

from .moods import (
    CLOCK_POSITIONS,
    CLOCK_STYLES,
    CURATED_WORLD_IDS,
    LAYER2_BED_CHOICES,
    MOOD_COLLECTIONS,
    SOUND_GROUPS,
    world_matches_mood,
)


def _thumb_path(cache_dir: Path, world_id: str) -> Path:
    return cache_dir / 'thumbs' / f'{world_id}.png'


def _make_header(title: str, subtitle: str, on_close: Callable[[], None]) -> Gtk.Box:
    row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
    row.set_margin_bottom(8)
    left = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=2)
    left.set_hexpand(True)
    lbl = Gtk.Label(label=title, xalign=0.0)
    lbl.add_css_class('lull-sheet-title')
    left.append(lbl)
    if subtitle:
        sub = Gtk.Label(label=subtitle, xalign=0.0)
        sub.add_css_class('lull-muted')
        sub.set_ellipsize(Pango.EllipsizeMode.END)
        left.append(sub)
    row.append(left)

    close_btn = Gtk.Button(icon_name='window-close-symbolic')
    close_btn.add_css_class('flat')
    close_btn.add_css_class('lull-dock-icon-btn')
    close_btn.set_tooltip_text('Close (Esc)')
    close_btn.set_valign(Gtk.Align.START)
    close_btn.connect('clicked', lambda _b: on_close())
    row.append(close_btn)
    return row


class WorldsSheet(Gtk.Box):
    """Airy bottom-sheet visual gallery that leaves the upper canvas visible & breathing."""

    def __init__(
        self,
        *,
        catalog: list[dict[str, Any]],
        cache_dir: Path,
        on_select: Callable[[str, bool], None],
        on_toggle_favorite: Callable[[str], None],
        on_close: Callable[[], None],
    ) -> None:
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=10)
        self.add_css_class('lull-world-sheet')
        self.set_valign(Gtk.Align.END)
        self.set_halign(Gtk.Align.FILL)
        self.set_margin_start(18)
        self.set_margin_end(18)

        curated_rank = {wid: i for i, wid in enumerate(CURATED_WORLD_IDS)}
        self._catalog = sorted(
            catalog,
            key=lambda w: (curated_rank.get(w.get('id', ''), 999), w.get('name', '')),
        )
        self._cache_dir = cache_dir
        self._on_select = on_select
        self._on_toggle_favorite = on_toggle_favorite
        self._on_close = on_close
        self._active_mood = 'all'
        self._active_world = ''
        self._favorites: set[str] = set()
        self._mood_buttons: dict[str, Gtk.Button] = {}
        self._card_widgets: dict[str, tuple[Gtk.Widget, Gtk.Button]] = {}
        self._thumb_cache: dict[str, Gdk.Texture] = {}

        # Top control strip: mood chips + live native search + close
        top = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        chips_scroll = Gtk.ScrolledWindow()
        chips_scroll.set_policy(Gtk.PolicyType.AUTOMATIC, Gtk.PolicyType.NEVER)
        chips_scroll.set_hexpand(True)
        chips_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        for mood_id, label, _members in MOOD_COLLECTIONS:
            btn = Gtk.Button(label=label)
            btn.add_css_class('lull-mood-chip')
            if mood_id == self._active_mood:
                btn.add_css_class('active')
            btn.connect('clicked', lambda _b, mid=mood_id: self.set_mood(mid))
            chips_box.append(btn)
            self._mood_buttons[mood_id] = btn
        chips_scroll.set_child(chips_box)
        top.append(chips_scroll)

        self._search = Gtk.SearchEntry()
        self._search.set_placeholder_text('Filter worlds…')
        self._search.set_size_request(190, -1)
        self._search.add_css_class('lull-search-entry')
        self._search.connect('search-changed', lambda _e: self._rebuild_cards())
        self._search.connect('stop-search', lambda _e: self._on_close())
        top.append(self._search)

        close_btn = Gtk.Button(icon_name='window-close-symbolic')
        close_btn.add_css_class('flat')
        close_btn.add_css_class('lull-dock-icon-btn')
        close_btn.set_tooltip_text('Close Gallery (Esc)')
        close_btn.connect('clicked', lambda _b: self._on_close())
        top.append(close_btn)
        self.append(top)

        # Stack between cards grid and actionable empty state
        self._stack = Gtk.Stack()
        self._stack.set_transition_type(Gtk.StackTransitionType.CROSSFADE)
        self._stack.set_transition_duration(120)

        self._scroll = Gtk.ScrolledWindow()
        self._scroll.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        self._scroll.set_min_content_height(240)
        self._scroll.set_max_content_height(330)

        self._flow = Gtk.FlowBox()
        self._flow.set_selection_mode(Gtk.SelectionMode.NONE)
        self._flow.set_homogeneous(True)
        self._flow.set_row_spacing(12)
        self._flow.set_column_spacing(12)
        self._flow.set_min_children_per_line(4)
        self._flow.set_max_children_per_line(4)
        self._scroll.set_child(self._flow)
        self._stack.add_named(self._scroll, 'grid')

        # Actionable empty state (e.g. empty Favorites or empty filter)
        empty = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10)
        empty.set_halign(Gtk.Align.CENTER)
        empty.set_valign(Gtk.Align.CENTER)
        empty.set_margin_top(26)
        empty.set_margin_bottom(26)
        self._empty_title = Gtk.Label(label='No favorite worlds yet')
        self._empty_title.add_css_class('lull-sheet-title')
        empty.append(self._empty_title)
        self._empty_sub = Gtk.Label(label='Star any world to build a personal rotation.')
        self._empty_sub.add_css_class('lull-muted')
        empty.append(self._empty_sub)

        btn_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        btn_row.set_halign(Gtk.Align.CENTER)
        self._empty_primary = Gtk.Button(label='Star Current World')
        self._empty_primary.add_css_class('lull-accent-pill')
        self._empty_primary.connect('clicked', lambda _b: self._star_current())
        btn_row.append(self._empty_primary)

        self._empty_secondary = Gtk.Button(label='Browse Curated')
        self._empty_secondary.add_css_class('lull-mood-chip')
        self._empty_secondary.connect('clicked', lambda _b: self._reset_filter())
        btn_row.append(self._empty_secondary)
        empty.append(btn_row)
        self._stack.add_named(empty, 'empty')

        self.append(self._stack)

    def _star_current(self) -> None:
        if self._active_world:
            self._on_toggle_favorite(self._active_world)

    def _reset_filter(self) -> None:
        self._search.set_text('')
        self.set_mood('curated')

    def set_mood(self, mood_id: str) -> None:
        self._active_mood = mood_id
        for mid, btn in self._mood_buttons.items():
            if mid == mood_id:
                btn.add_css_class('active')
            else:
                btn.remove_css_class('active')
        self._rebuild_cards()

    def sync_state(self, *, active_world: str, favorites: set[str], compact: bool = False) -> None:
        self._active_world = active_world
        self._favorites = set(favorites)
        cols = 2 if compact else 4
        self._scroll.set_min_content_height(180 if compact else 240)
        self._scroll.set_max_content_height(250 if compact else 330)
        self._flow.set_min_children_per_line(cols)
        self._flow.set_max_children_per_line(cols)
        self._rebuild_cards()

    def focus_search(self) -> None:
        self._search.grab_focus()

    def _load_texture(self, world_id: str) -> Gdk.Texture | None:
        if world_id in self._thumb_cache:
            return self._thumb_cache[world_id]
        path = _thumb_path(self._cache_dir, world_id)
        if not path.is_file():
            return None
        try:
            tex = Gdk.Texture.new_from_filename(str(path))
            self._thumb_cache[world_id] = tex
            return tex
        except Exception:
            return None

    def _build_card(self, world: dict[str, Any]) -> Gtk.Widget:
        wid = world['id']
        is_active = wid == self._active_world
        is_fav = wid in self._favorites

        card = Gtk.Overlay()
        card.add_css_class('lull-world-card')
        if is_active:
            card.add_css_class('active')
        card.set_overflow(Gtk.Overflow.HIDDEN)
        card.set_size_request(180, 136)

        # Thumbnail artwork
        tex = self._load_texture(wid)
        if tex is not None:
            pic = Gtk.Picture.new_for_paintable(tex)
            pic.set_content_fit(Gtk.ContentFit.COVER)
            pic.set_can_shrink(True)
            pic.set_size_request(180, 136)
            card.set_child(pic)
        else:
            ph = Gtk.Box()
            ph.set_size_request(180, 136)
            card.set_child(ph)

        # Clean bottom gradient caption: title + quiet subtitle ONLY
        cap = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=1)
        cap.add_css_class('lull-world-card-caption')
        cap.set_valign(Gtk.Align.END)
        cap.set_halign(Gtk.Align.FILL)
        title = Gtk.Label(label=world.get('name', wid), xalign=0.0)
        title.add_css_class('lull-world-card-title')
        title.set_ellipsize(Pango.EllipsizeMode.END)
        cap.append(title)
        sub = Gtk.Label(label=world.get('subtitle', ''), xalign=0.0)
        sub.add_css_class('lull-world-card-sub')
        sub.set_ellipsize(Pango.EllipsizeMode.END)
        cap.append(sub)
        card.add_overlay(cap)

        # Discrete favorite star top-right
        star = Gtk.Button(icon_name='starred-symbolic' if is_fav else 'non-starred-symbolic')
        star.add_css_class('lull-star-btn')
        if is_fav:
            star.add_css_class('starred')
        star.set_halign(Gtk.Align.END)
        star.set_valign(Gtk.Align.START)
        star.set_margin_top(8)
        star.set_margin_end(8)
        star.set_tooltip_text('Remove favorite' if is_fav else 'Add to favorites')
        star.connect('clicked', lambda _b, w=wid: self._on_toggle_favorite(w))
        card.add_overlay(star)

        click = Gtk.GestureClick()
        click.connect('released', lambda _g, n, _x, _y, w=wid: self._on_select(w, n >= 2))
        card.add_controller(click)
        return card

    def _rebuild_cards(self) -> None:
        while (child := self._flow.get_first_child()) is not None:
            self._flow.remove(child)
        self._card_widgets.clear()

        query = self._search.get_text().strip().lower()
        matches: list[dict[str, Any]] = []
        for world in self._catalog:
            if not world_matches_mood(world, self._active_mood, self._favorites):
                continue
            if query:
                hay = ' '.join((
                    world.get('name', ''),
                    world.get('id', ''),
                    world.get('subtitle', ''),
                    world.get('tags', ''),
                )).lower()
                if query not in hay:
                    continue
            matches.append(world)

        if not matches:
            if self._active_mood == 'favorites' and not query:
                self._empty_title.set_label('No favorite worlds yet')
                self._empty_sub.set_label('Star any world to build your personal rotation.')
                self._empty_primary.set_visible(True)
                self._empty_secondary.set_label('Browse Curated')
            else:
                self._empty_title.set_label('No worlds match your filter')
                self._empty_sub.set_label('Try another keyword or explore curated scenes.')
                self._empty_primary.set_visible(False)
                self._empty_secondary.set_label('Clear Filter')
            self._stack.set_visible_child_name('empty')
            return

        self._stack.set_visible_child_name('grid')
        for world in matches:
            self._flow.append(self._build_card(world))


class SoundSheet(Gtk.Box):
    """Focused ambient audio sheet with grouped soundscapes and progressive Layer 2."""

    def __init__(
        self,
        *,
        on_change: Callable[[dict[str, Any]], None],
        on_close: Callable[[], None],
    ) -> None:
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=10)
        self.add_css_class('lull-side-sheet')
        self.set_size_request(344, -1)
        self.set_valign(Gtk.Align.CENTER)
        self.set_halign(Gtk.Align.END)
        self.set_margin_end(20)
        self.set_margin_top(20)
        self.set_margin_bottom(84)

        self._on_change = on_change
        self._syncing = False
        self._preset_rows: dict[str, Gtk.Button] = {}
        self._bed_buttons: dict[str, Gtk.Button] = {}

        self.append(_make_header('Soundscape', 'Procedural zero-loop ambient audio', on_close))

        # Master enable + ducked pill
        top_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        lbl = Gtk.Label(label='Ambient sound', xalign=0.0)
        lbl.set_hexpand(True)
        top_row.append(lbl)
        self._duck_badge = Gtk.Label(label='Ducked')
        self._duck_badge.add_css_class('lull-status-pill')
        self._duck_badge.set_visible(False)
        top_row.append(self._duck_badge)
        self._enable_sw = Gtk.Switch()
        self._enable_sw.set_valign(Gtk.Align.CENTER)
        self._enable_sw.connect('notify::active', self._emit_enable)
        top_row.append(self._enable_sw)
        self.append(top_row)

        # Volume slider
        vol_head = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        v_lbl = Gtk.Label(label='Volume', xalign=0.0)
        v_lbl.add_css_class('lull-muted')
        v_lbl.set_hexpand(True)
        self._vol_val = Gtk.Label(label='45%')
        self._vol_val.add_css_class('lull-muted')
        vol_head.append(v_lbl)
        vol_head.append(self._vol_val)
        self.append(vol_head)

        self._vol_scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0.0, 1.0, 0.01)
        self._vol_scale.set_draw_value(False)
        self._vol_scale.connect('value-changed', self._emit_vol)
        self.append(self._vol_scale)

        # Follow active world switch
        follow_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        f_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=1)
        f_box.set_hexpand(True)
        f_title = Gtk.Label(label='Follow active world', xalign=0.0)
        self._follow_sub = Gtk.Label(label='Matches each world’s signature sound', xalign=0.0)
        self._follow_sub.add_css_class('lull-muted')
        f_box.append(f_title)
        f_box.append(self._follow_sub)
        follow_row.append(f_box)
        self._follow_sw = Gtk.Switch()
        self._follow_sw.set_valign(Gtk.Align.CENTER)
        self._follow_sw.connect('notify::active', self._emit_follow)
        follow_row.append(self._follow_sw)
        self.append(follow_row)

        # Grouped auditionable sound library
        scroll = Gtk.ScrolledWindow()
        scroll.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        scroll.set_min_content_height(190)
        scroll.set_max_content_height(290)
        lib_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10)
        lib_box.set_margin_end(4)

        for group_title, items in SOUND_GROUPS:
            g_lbl = Gtk.Label(label=group_title.upper(), xalign=0.0)
            g_lbl.add_css_class('lull-section-label')
            g_lbl.set_margin_top(4)
            lib_box.append(g_lbl)
            for pid, name, desc in items:
                btn = Gtk.Button()
                btn.add_css_class('flat')
                btn.add_css_class('lull-sound-row')
                inner = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=1)
                t = Gtk.Label(label=name, xalign=0.0)
                t.set_ellipsize(Pango.EllipsizeMode.END)
                d = Gtk.Label(label=desc, xalign=0.0)
                d.add_css_class('lull-muted')
                d.set_ellipsize(Pango.EllipsizeMode.END)
                inner.append(t)
                inner.append(d)
                btn.set_child(inner)
                btn.connect('clicked', lambda _b, p=pid: self._pick_preset(p))
                lib_box.append(btn)
                self._preset_rows[pid] = btn

        scroll.set_child(lib_box)
        self.append(scroll)

        # Progressive disclosure Layer 2 ambient bed
        sep = Gtk.Separator(orientation=Gtk.Orientation.HORIZONTAL)
        self.append(sep)
        self._bed_expander = Gtk.Expander(label='Add background layer (rain, hearth…)')
        bed_body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        bed_body.set_margin_top(6)

        bed_flow = Gtk.FlowBox()
        bed_flow.set_selection_mode(Gtk.SelectionMode.NONE)
        bed_flow.set_row_spacing(6)
        bed_flow.set_column_spacing(6)
        bed_flow.set_max_children_per_line(3)
        for bid, blabel in LAYER2_BED_CHOICES:
            b = Gtk.Button(label=blabel)
            b.add_css_class('lull-mood-chip')
            b.connect('clicked', lambda _b, p=bid: self._pick_layer2(p))
            bed_flow.append(b)
            self._bed_buttons[bid] = b
        bed_body.append(bed_flow)

        # Mix slider ONLY shown when Layer 2 != 'none'!
        self._bed_mix_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=4)
        bm_head = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        bm_lbl = Gtk.Label(label='Layer blend', xalign=0.0)
        bm_lbl.add_css_class('lull-muted')
        bm_lbl.set_hexpand(True)
        self._bed_vol_val = Gtk.Label(label='35%')
        self._bed_vol_val.add_css_class('lull-muted')
        bm_head.append(bm_lbl)
        bm_head.append(self._bed_vol_val)
        self._bed_mix_box.append(bm_head)
        self._bed_scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0.0, 1.0, 0.01)
        self._bed_scale.set_draw_value(False)
        self._bed_scale.connect('value-changed', self._emit_bed_vol)
        self._bed_mix_box.append(self._bed_scale)
        bed_body.append(self._bed_mix_box)

        self._bed_expander.set_child(bed_body)
        self.append(self._bed_expander)

    def sync_state(self, settings: dict[str, Any], *, world_sound_label: str, ducked: bool) -> None:
        self._syncing = True
        try:
            self._enable_sw.set_active(bool(settings.get('sound_enabled', False)))
            vol = float(settings.get('sound_volume', 0.45))
            self._vol_scale.set_value(vol)
            self._vol_val.set_label(f'{int(round(vol * 100))}%')
            preset = str(settings.get('sound_preset', 'auto'))
            self._follow_sw.set_active(preset == 'auto')
            self._follow_sub.set_label(
                f'Following world · {world_sound_label}' if preset == 'auto' else 'Custom soundscape selected'
            )
            self._duck_badge.set_visible(bool(ducked and settings.get('sound_enabled', False)))
            for pid, btn in self._preset_rows.items():
                if pid == preset:
                    btn.add_css_class('active')
                else:
                    btn.remove_css_class('active')
            l2 = str(settings.get('sound_layer2', 'none'))
            l2_vol = float(settings.get('sound_layer2_volume', 0.35))
            self._bed_scale.set_value(l2_vol)
            self._bed_vol_val.set_label(f'{int(round(l2_vol * 100))}%')
            has_bed = l2 != 'none'
            self._bed_mix_box.set_visible(has_bed)
            if has_bed:
                label_map = dict(LAYER2_BED_CHOICES)
                self._bed_expander.set_label(f'Background layer · {label_map.get(l2, l2)}')
            else:
                self._bed_expander.set_label('Add background layer (rain, hearth…)')
            for bid, btn in self._bed_buttons.items():
                if bid == l2:
                    btn.add_css_class('active')
                else:
                    btn.remove_css_class('active')
        finally:
            self._syncing = False

    def _emit_enable(self, sw: Gtk.Switch, _pspec: Any) -> None:
        if not self._syncing:
            self._on_change({'sound_enabled': sw.get_active()})

    def _emit_vol(self, scale: Gtk.Scale) -> None:
        v = round(scale.get_value(), 3)
        self._vol_val.set_label(f'{int(round(v * 100))}%')
        if not self._syncing:
            self._on_change({'sound_volume': v})

    def _emit_follow(self, sw: Gtk.Switch, _pspec: Any) -> None:
        if not self._syncing:
            if sw.get_active():
                self._on_change({'sound_preset': 'auto', 'sound_enabled': True})

    def _pick_preset(self, pid: str) -> None:
        self._on_change({'sound_preset': pid, 'sound_enabled': True})

    def _pick_layer2(self, bid: str) -> None:
        self._on_change({'sound_layer2': bid})

    def _emit_bed_vol(self, scale: Gtk.Scale) -> None:
        v = round(scale.get_value(), 3)
        self._bed_vol_val.set_label(f'{int(round(v * 100))}%')
        if not self._syncing:
            self._on_change({'sound_layer2_volume': v})


class LookSheet(Gtk.Box):
    """Compact clock, atmosphere & scene tuning sheet anchored away from the live clock."""

    def __init__(
        self,
        *,
        on_change: Callable[[dict[str, Any]], None],
        on_world_param: Callable[[str, float], None],
        on_reset_scene: Callable[[], None],
        on_fresh_seed: Callable[[], None],
        on_focus_timer: Callable[[int], None],
        on_close: Callable[[], None],
    ) -> None:
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=10)
        self.add_css_class('lull-side-sheet')
        self.set_size_request(336, -1)
        self.set_valign(Gtk.Align.CENTER)
        self.set_halign(Gtk.Align.END)
        self.set_margin_start(20)
        self.set_margin_end(20)
        self.set_margin_top(20)
        self.set_margin_bottom(84)

        self._on_change = on_change
        self._on_world_param = on_world_param
        self._on_reset_scene = on_reset_scene
        self._on_fresh_seed = on_fresh_seed
        self._on_focus_timer = on_focus_timer
        self._syncing = False
        self._amber_btns: dict[str, Gtk.Button] = {}
        self._media_btns: dict[str, Gtk.Button] = {}
        self._focus_btns: dict[int, Gtk.Button] = {}

        self.append(_make_header('Look & Scene', 'Changes preview live on the canvas', on_close))

        scroll = Gtk.ScrolledWindow()
        scroll.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        scroll.set_min_content_height(260)
        scroll.set_max_content_height(460)
        body = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12)
        body.set_margin_end(4)

        # --- TIMEPIECE ---
        body.append(self._section('TIMEPIECE'))
        self._show_clock_sw = self._switch_row(body, 'Show timepiece', lambda v: self._emit({'show_clock': v}))

        self._clock_details = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        style_model = Gtk.StringList.new([lbl for _k, lbl in CLOCK_STYLES])
        self._style_dd = Gtk.DropDown(model=style_model)
        self._style_dd.connect('notify::selected', self._on_style_selected)
        self._clock_details.append(self._labeled_row('Face', self._style_dd))

        pos_model = Gtk.StringList.new([lbl for _k, lbl in CLOCK_POSITIONS])
        self._pos_dd = Gtk.DropDown(model=pos_model)
        self._pos_dd.connect('notify::selected', self._on_pos_selected)
        self._clock_details.append(self._labeled_row('Placement', self._pos_dd))

        self._clock_24h_sw = self._switch_row(self._clock_details, '24-hour time', lambda v: self._emit({'clock_24h': v}))
        self._clock_subtle_sw = self._switch_row(
            self._clock_details, 'Soft night presence', lambda v: self._emit({'clock_subtle': v})
        )
        body.append(self._clock_details)

        # --- ATMOSPHERE ---
        body.append(Gtk.Separator(orientation=Gtk.Orientation.HORIZONTAL))
        body.append(self._section('ATMOSPHERE'))
        body.append(self._segmented_row(
            'Amber warmth',
            (('off', 'Off'), ('auto', 'Night'), ('on', 'On')),
            self._amber_btns,
            lambda k: self._emit({'amber_mode': k}),
        ))
        body.append(self._segmented_row(
            'Now playing',
            (('off', 'Off'), ('playing', 'Playing'), ('always', 'Always')),
            self._media_btns,
            lambda k: self._emit({'media_mode': k, 'show_media': k != 'off'}),
        ))
        body.append(self._segmented_row(
            'Focus timer',
            ((0, 'Off'), (25, '25m'), (50, '50m')),
            self._focus_btns,
            lambda m: self._on_focus_timer(int(m)),
        ))

        # --- SCENE TUNING ---
        body.append(Gtk.Separator(orientation=Gtk.Orientation.HORIZONTAL))
        scene_hdr = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        s_lbl = self._section('SCENE')
        s_lbl.set_hexpand(True)
        scene_hdr.append(s_lbl)
        reset_btn = Gtk.Button(label='Reset')
        reset_btn.add_css_class('lull-mood-chip')
        reset_btn.connect('clicked', lambda _b: self._on_reset_scene())
        scene_hdr.append(reset_btn)
        body.append(scene_hdr)

        self._world_params_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        body.append(self._world_params_box)

        self._speed_scale, self._speed_val = self._slider_row(
            body, 'Motion pace', 0.2, 2.0, 0.05, lambda v: f'{v:.2f}×',
            lambda v: self._emit({'speed': round(v, 3)}),
        )

        self._fresh_seed_btn = Gtk.Button(label='Fresh simulation seed')
        self._fresh_seed_btn.add_css_class('lull-mood-chip')
        self._fresh_seed_btn.set_halign(Gtk.Align.START)
        self._fresh_seed_btn.connect('clicked', lambda _b: self._on_fresh_seed())
        body.append(self._fresh_seed_btn)

        # Collapsible fine adjustments (keeps everyday sheet serene)
        adv = Gtk.Expander(label='Fine adjustments')
        adv_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        adv_box.set_margin_top(6)
        self._bloom_scale, self._bloom_val = self._slider_row(
            adv_box, 'Glow & bloom', 0.0, 2.0, 0.05, lambda v: f'{int(round(v * 100))}%',
            lambda v: self._emit({'bloom': round(v, 3)}),
        )
        self._touch_sw = self._switch_row(adv_box, 'Canvas touch ripples', lambda v: self._emit({'touch_canvas': v}))
        self._vinyl_sw = self._switch_row(adv_box, 'Album art color glow', lambda v: self._emit({'vinyl_mood': v}))
        self._room_sw = self._switch_row(adv_box, 'Room-light contrast', lambda v: self._emit({'room_light_auto': v}))
        self._weather_sw = self._switch_row(
            adv_box, 'Local weather infusion',
            lambda v: self._emit({'weather_enabled': v, 'show_weather': v}),
        )
        self._terrarium_sw = self._switch_row(
            adv_box, 'Remember simulation state', lambda v: self._emit({'terrarium_memory': v})
        )
        self._reactive_sw = self._switch_row(
            adv_box, 'System audio reactivity', lambda v: self._emit({'audio_reactive': v})
        )
        adv.set_child(adv_box)
        body.append(adv)

        scroll.set_child(body)
        self.append(scroll)

    def _section(self, text: str) -> Gtk.Label:
        lbl = Gtk.Label(label=text, xalign=0.0)
        lbl.add_css_class('lull-section-label')
        return lbl

    def _labeled_row(self, title: str, widget: Gtk.Widget) -> Gtk.Box:
        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        lbl = Gtk.Label(label=title, xalign=0.0)
        lbl.set_hexpand(True)
        row.append(lbl)
        row.append(widget)
        return row

    def _switch_row(self, parent: Gtk.Box, title: str, cb: Callable[[bool], None]) -> Gtk.Switch:
        sw = Gtk.Switch()
        sw.set_valign(Gtk.Align.CENTER)
        sw.connect('notify::active', lambda s, _p: None if self._syncing else cb(s.get_active()))
        parent.append(self._labeled_row(title, sw))
        return sw

    def _segmented_row(
        self,
        title: str,
        choices: tuple[tuple[Any, str], ...],
        store: dict[Any, Gtk.Button],
        cb: Callable[[Any], None],
    ) -> Gtk.Box:
        outer = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=5)
        lbl = Gtk.Label(label=title, xalign=0.0)
        lbl.add_css_class('lull-muted')
        outer.append(lbl)
        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        row.set_homogeneous(True)
        for key, text in choices:
            btn = Gtk.Button(label=text)
            btn.add_css_class('lull-mood-chip')
            btn.connect('clicked', lambda _b, k=key: None if self._syncing else cb(k))
            row.append(btn)
            store[key] = btn
        outer.append(row)
        return outer

    def _slider_row(
        self,
        parent: Gtk.Box,
        title: str,
        lo: float,
        hi: float,
        step: float,
        fmt: Callable[[float], str],
        cb: Callable[[float], None],
    ) -> tuple[Gtk.Scale, Gtk.Label]:
        head = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        lbl = Gtk.Label(label=title, xalign=0.0)
        lbl.add_css_class('lull-muted')
        lbl.set_hexpand(True)
        val_lbl = Gtk.Label(label=fmt(lo))
        val_lbl.add_css_class('lull-muted')
        head.append(lbl)
        head.append(val_lbl)
        parent.append(head)
        scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, lo, hi, step)
        scale.set_draw_value(False)

        def on_val(s: Gtk.Scale) -> None:
            v = s.get_value()
            val_lbl.set_label(fmt(v))
            if not self._syncing:
                cb(v)

        scale.connect('value-changed', on_val)
        parent.append(scale)
        return scale, val_lbl

    def _emit(self, updates: dict[str, Any]) -> None:
        if not self._syncing:
            self._on_change(updates)

    def _on_style_selected(self, dd: Gtk.DropDown, _pspec: Any) -> None:
        if self._syncing:
            return
        idx = dd.get_selected()
        if 0 <= idx < len(CLOCK_STYLES):
            self._on_change({'clock_style': CLOCK_STYLES[idx][0], 'show_clock': True})

    def _on_pos_selected(self, dd: Gtk.DropDown, _pspec: Any) -> None:
        if self._syncing:
            return
        idx = dd.get_selected()
        if 0 <= idx < len(CLOCK_POSITIONS):
            self._on_change({'clock_pos': CLOCK_POSITIONS[idx][0]})

    def sync_state(
        self,
        settings: dict[str, Any],
        *,
        world: dict[str, Any] | None,
        speed: float,
        focus_minutes: int,
    ) -> None:
        self._syncing = True
        try:
            # Anchor sheet AWAY from active clock so user watches timepiece update live!
            clock_zone = (world or {}).get('clock_zone', 'top_left')
            pos = str(settings.get('clock_pos', 'auto'))
            eff_zone = clock_zone if pos == 'auto' else pos
            if eff_zone in ('top_right', 'bottom_right'):
                self.set_halign(Gtk.Align.START)
            else:
                self.set_halign(Gtk.Align.END)

            show_clk = bool(settings.get('show_clock', True))
            self._show_clock_sw.set_active(show_clk)
            self._clock_details.set_visible(show_clk)

            style_keys = [k for k, _ in CLOCK_STYLES]
            st = str(settings.get('clock_style', 'auto'))
            self._style_dd.set_selected(style_keys.index(st) if st in style_keys else 0)

            pos_keys = [k for k, _ in CLOCK_POSITIONS]
            self._pos_dd.set_selected(pos_keys.index(pos) if pos in pos_keys else 0)

            self._clock_24h_sw.set_active(bool(settings.get('clock_24h', False)))
            self._clock_subtle_sw.set_active(bool(settings.get('clock_subtle', False)))

            amber = str(settings.get('amber_mode', 'auto'))
            for k, b in self._amber_btns.items():
                b.add_css_class('active') if k == amber else b.remove_css_class('active')

            media = str(settings.get('media_mode', 'playing'))
            for k, b in self._media_btns.items():
                b.add_css_class('active') if k == media else b.remove_css_class('active')

            for m, b in self._focus_btns.items():
                b.add_css_class('active') if m == focus_minutes else b.remove_css_class('active')

            self._speed_scale.set_value(speed)
            self._speed_val.set_label(f'{speed:.2f}×')
            bloom = float(settings.get('bloom', 1.0))
            self._bloom_scale.set_value(bloom)
            self._bloom_val.set_label(f'{int(round(bloom * 100))}%')
            self._touch_sw.set_active(bool(settings.get('touch_canvas', True)))
            self._vinyl_sw.set_active(bool(settings.get('vinyl_mood', True)))
            self._room_sw.set_active(bool(settings.get('room_light_auto', True)))
            self._weather_sw.set_active(bool(settings.get('weather_enabled', False)))
            self._terrarium_sw.set_active(bool(settings.get('terrarium_memory', True)))
            self._reactive_sw.set_active(bool(settings.get('audio_reactive', False)))
            self._fresh_seed_btn.set_visible(bool((world or {}).get('has_passes', False)))

            # Rebuild per-world custom parameters
            while (child := self._world_params_box.get_first_child()) is not None:
                self._world_params_box.remove(child)
            params = (world or {}).get('params', [])
            self._world_params_box.set_visible(bool(params))
            for p in params:
                pname = p['name']
                plabel = p.get('label', pname)
                lo, hi = float(p.get('min', 0.0)), float(p.get('max', 1.0))
                val = float(p.get('value', p.get('default', lo)))
                step = max(0.01, (hi - lo) / 100.0)
                sc, vl = self._slider_row(
                    self._world_params_box,
                    plabel,
                    lo,
                    hi,
                    step,
                    lambda v: f'{v:.2f}',
                    lambda v, n=pname: self._on_world_param(n, v),
                )
                sc.set_value(val)
                vl.set_label(f'{val:.2f}')
        finally:
            self._syncing = False


class WorldLabSheet(Gtk.Box):
    """Explicit developer & creative tools panel (only shown when user opens World Lab)."""

    def __init__(
        self,
        *,
        on_lab_change: Callable[[bool, float], None],
        on_fresh_seed: Callable[[], None],
        on_reload_shaders: Callable[[], None],
        on_export_4k: Callable[[], None],
        on_export_mp4: Callable[[], None],
        on_close: Callable[[], None],
    ) -> None:
        super().__init__(orientation=Gtk.Orientation.VERTICAL, spacing=10)
        self.add_css_class('lull-side-sheet')
        self.set_size_request(332, -1)
        self.set_valign(Gtk.Align.CENTER)
        self.set_halign(Gtk.Align.END)
        self.set_margin_end(20)
        self.set_margin_top(20)
        self.set_margin_bottom(84)

        self._on_lab_change = on_lab_change
        self.append(_make_header('World Lab', 'GPU pass profiler & creative export', on_close))

        self._metrics = Gtk.Label(label='Waiting for GPU timing…', xalign=0.0)
        self._metrics.add_css_class('lull-mono')
        self._metrics.set_selectable(True)
        self.append(self._metrics)

        self.append(Gtk.Separator(orientation=Gtk.Orientation.HORIZONTAL))

        split_row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
        s_lbl = Gtk.Label(label='A/B split-screen compare', xalign=0.0)
        s_lbl.set_hexpand(True)
        self._split_sw = Gtk.Switch()
        self._split_sw.set_valign(Gtk.Align.CENTER)
        self._split_sw.connect('notify::active', lambda _s, _p: self._emit_split())
        split_row.append(s_lbl)
        split_row.append(self._split_sw)
        self.append(split_row)

        self._split_scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0.1, 0.9, 0.01)
        self._split_scale.set_value(0.5)
        self._split_scale.set_draw_value(False)
        self._split_scale.set_visible(False)
        self._split_scale.connect('value-changed', lambda _s: self._emit_split())
        self.append(self._split_scale)

        actions = Gtk.Grid(column_spacing=8, row_spacing=8)
        actions.set_column_homogeneous(True)
        b_seed = Gtk.Button(label='Fresh seed')
        b_seed.add_css_class('lull-mood-chip')
        b_seed.connect('clicked', lambda _b: on_fresh_seed())
        b_reload = Gtk.Button(label='Reload shaders')
        b_reload.add_css_class('lull-mood-chip')
        b_reload.connect('clicked', lambda _b: on_reload_shaders())
        b_png = Gtk.Button(label='Export 4K PNG')
        b_png.add_css_class('lull-mood-chip')
        b_png.connect('clicked', lambda _b: on_export_4k())
        b_mp4 = Gtk.Button(label='Export 15s MP4')
        b_mp4.add_css_class('lull-mood-chip')
        b_mp4.connect('clicked', lambda _b: on_export_mp4())
        actions.attach(b_seed, 0, 0, 1, 1)
        actions.attach(b_reload, 1, 0, 1, 1)
        actions.attach(b_png, 0, 1, 1, 1)
        actions.attach(b_mp4, 1, 1, 1, 1)
        self.append(actions)

        self._notice = Gtk.Label(label='', xalign=0.0)
        self._notice.add_css_class('lull-muted')
        self._notice.set_wrap(True)
        self.append(self._notice)

    def _emit_split(self) -> None:
        active = self._split_sw.get_active()
        self._split_scale.set_visible(active)
        self._on_lab_change(active, float(self._split_scale.get_value()))

    def update_metrics(self, status: dict[str, Any], fps: float) -> None:
        lines = [
            f"GL:    {status.get('gl_version', '—')}",
            f"Frame: {fps:.1f} fps · {status.get('gpu_ms', 0.0):.2f} ms GPU",
            f"Sim:   {status.get('sim_ms', 0.0):.2f} ms · Main: {status.get('main_ms', 0.0):.2f} ms",
            f"Bloom: {status.get('bloom_ms', 0.0):.2f} ms · Comp: {status.get('comp_ms', 0.0):.2f} ms",
        ]
        temp = float(status.get('gpu_temp_c', 0.0))
        pwr = float(status.get('gpu_power_w', 0.0))
        rpm = int(status.get('fan_rpm', 0))
        readings = []
        if temp > 0:
            readings.append(f'{temp:.0f}°C')
        if pwr > 0:
            readings.append(f'{pwr:g} W')
        if rpm > 0:
            readings.append(f'{rpm} RPM')
        if readings:
            lines.append('Therm: ' + ' · '.join(readings))
        err = status.get('last_error', '')
        if err:
            lines.append(f'Error: {err[:90]}')
        self._metrics.set_label('\n'.join(lines))

    def set_notice(self, text: str) -> None:
        self._notice.set_label(text)
