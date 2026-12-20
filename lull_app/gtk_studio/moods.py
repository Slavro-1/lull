"""Human mood/atmosphere taxonomy, soundscape groups, and timepiece metadata."""
from __future__ import annotations

from datetime import datetime

CURATED_WORLD_IDS = ('rainroom', 'hifi', 'alcove', 'sumi', 'aurora', 'mycelium')

MOOD_COLLECTIONS: tuple[tuple[str, str, tuple[str, ...]], ...] = (
    ('all', 'All', ()),
    ('curated', 'Curated', CURATED_WORLD_IDS),
    ('favorites', 'Favorites', ()),
    ('cozy', 'Cozy', ('rainroom', 'hifi', 'alcove', 'yukimi', 'calyx', 'greenhouse')),
    ('focus', 'Focus', ('sumi', 'counterform', 'selvedge', 'cistern', 'carillon', 'iris')),
    ('night', 'Night', ('observatory', 'vesper', 'aurora', 'cydippe', 'pelagic', 'aerostat')),
    ('organic', 'Living', ('mycelium', 'chladni', 'ferro', 'coral', 'prism', 'stratos')),
)

SOUND_GROUPS: tuple[tuple[str, tuple[tuple[str, str, str], ...]], ...] = (
    (
        'Rain & Water',
        (
            ('window_rain', 'Midnight Rain', 'Soft rain on glass with distant city hush'),
            ('glasshouse', 'Glasshouse Mist', 'Botanical mist and gentle leaf droplets'),
            ('courtyard', 'Courtyard Water', 'Terracotta water ripples and soft drops'),
            ('deep_swell', 'Deep Ocean Swell', 'Slow open-ocean waves and underwater warmth'),
            ('abyssal_tide', 'Abyssal Tide', 'Deep current with subtle glass harmonics'),
            ('reef_flow', 'Coral Reef Flow', 'Shallow reef flow and rising bubbles'),
        ),
    ),
    (
        'Warmth & Rooms',
        (
            ('vinyl_jazz', 'Vinyl Jazz Trio', 'Midnight Rhodes chords with soft vinyl warmth'),
            ('hearth_alcove', 'Cedar Hearth', 'Quiet timber room with gentle ember crackle'),
            ('loom_press', 'Loom & Press', 'Rhythmic linen loom and paper-press hush'),
            ('optical_atelier', 'Optical Atelier', 'Hushed darkroom air and fine brass shimmer'),
        ),
    ),
    (
        'Stillness & Chimes',
        (
            ('zen_ink', 'Zen Brush & Ink', 'Bamboo breath, silk brush, and water drops'),
            ('snow_temple', 'Snow Temple Bell', 'Winter eaves with distant bronze bell'),
            ('orchard_dusk', 'Orchard Dusk', 'Twilight breeze with soft evening crickets'),
            ('porcelain', 'Porcelain Chimes', 'Just-intonation chimes in coastal air'),
            ('crystal_bowl', 'Quartz Singing Bowl', 'Warm quartz overtones and glass resonance'),
        ),
    ),
    (
        'Sky & Cosmos',
        (
            ('aurora_choir', 'Aurora Choir', 'Arctic wind whisper and open-fifth pad'),
            ('stratos_air', 'Stratosphere', 'Silky high-altitude air and sunlit harmonic'),
            ('horology', 'Horology Orrery', 'Muted brass escapement and celestial drone'),
            ('orbital_rings', 'Saturnian Rings', 'Deep sub-harmonic pad and crystalline glints'),
            ('magnetic_lab', 'Magnetic Lab Hum', 'Warm analog induction purr and slow pulse'),
        ),
    ),
)

LAYER2_BED_CHOICES: tuple[tuple[str, str], ...] = (
    ('none', 'Off'),
    ('window_rain', 'Midnight Rain'),
    ('hearth_alcove', 'Cedar Hearth'),
    ('snow_temple', 'Snow Temple'),
    ('orchard_dusk', 'Orchard Dusk'),
    ('deep_swell', 'Ocean Swell'),
    ('stratos_air', 'Stratosphere Wind'),
    ('courtyard', 'Courtyard Water'),
    ('vinyl_jazz', 'Vinyl Warmth'),
)

CLOCK_STYLES: tuple[tuple[str, str], ...] = (
    ('auto', 'Auto (Per World)'),
    ('orbital', 'Orbital Dial'),
    ('seal', 'Tategaki Seal'),
    ('split_tile', 'Split Tile'),
    ('ghost', 'Ghost Outline'),
    ('aperture', 'Aperture Ring'),
    ('nixie', 'Nixie Studio'),
    ('swiss', 'Swiss Grid'),
    ('horizon', 'Solar Horizon'),
    ('editorial', 'Editorial Serif'),
    ('monument', 'Monument'),
    ('modern', 'Modern Sans'),
    ('chrono', 'Chronograph'),
    ('minimal', 'Minimal'),
)

CLOCK_POSITIONS: tuple[tuple[str, str], ...] = (
    ('auto', 'Auto'),
    ('top_left', 'Top Left'),
    ('top_right', 'Top Right'),
    ('center', 'Center'),
    ('bottom_left', 'Bottom Left'),
)

PLAYLIST_CHOICES: tuple[tuple[str, str], ...] = (
    ('all', 'All Worlds'),
    ('favorites', 'Favorites'),
    ('day_arc', 'Circadian Day Arc'),
    ('deep_work', 'Deep Work'),
    ('late_night', 'Late Night'),
    ('calm_focus', 'Calm Focus'),
)

PLAYLIST_MEMBERS: dict[str, tuple[str, ...]] = {
    'deep_work': ('sumi', 'counterform', 'selvedge', 'cistern', 'chladni', 'mycelium', 'iris', 'ferro'),
    'late_night': ('rainroom', 'hifi', 'alcove', 'observatory', 'vesper', 'aurora', 'cydippe', 'yukimi'),
    'calm_focus': ('rainroom', 'sumi', 'alcove', 'greenhouse', 'carillon', 'pelagic', 'calyx', 'stratos'),
}


def day_arc_world_ids(hour: int | None = None) -> tuple[str, ...]:
    hr = datetime.now().hour if hour is None else hour
    if 6 <= hr < 12:
        return ('sumi', 'counterform', 'cistern', 'greenhouse', 'carillon', 'coral')
    if 12 <= hr < 17:
        return ('selvedge', 'pelagic', 'iris', 'prism', 'ferro', 'chladni')
    if 17 <= hr < 21:
        return ('stratos', 'aerostat', 'alcove', 'calyx', 'yukimi', 'mycelium')
    return ('observatory', 'cydippe', 'rainroom', 'vesper', 'aurora', 'hifi')


def world_matches_mood(world: dict, mood_id: str, favorites: set[str]) -> bool:
    wid = world.get('id', '')
    if mood_id == 'all':
        return True
    if mood_id == 'favorites':
        return wid in favorites
    for mid, _label, members in MOOD_COLLECTIONS:
        if mid == mood_id:
            return wid in members
    return True


def playlist_world_ids(catalog: list[dict], playlist: str, favorites: set[str]) -> list[str]:
    all_ids = [w['id'] for w in catalog]
    if playlist == 'favorites':
        return [wid for wid in all_ids if wid in favorites]
    if playlist == 'day_arc':
        arc = set(day_arc_world_ids())
        return [wid for wid in all_ids if wid in arc] or all_ids
    if playlist in PLAYLIST_MEMBERS:
        allowed = set(PLAYLIST_MEMBERS[playlist])
        return [wid for wid in all_ids if wid in allowed] or all_ids
    return all_ids
