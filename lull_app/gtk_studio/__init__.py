"""Canvas-First GTK4 + libadwaita Studio frontend backed by liblull_engine.so."""
from __future__ import annotations

import os
import sys


def ensure_gl_env() -> None:
    """Configure GTK4 GLX on X11 sessions where NVIDIA's X11 EGL fails desktop GL 4.6."""
    if os.environ.get('WAYLAND_DISPLAY'):
        return
    if not os.environ.get('DISPLAY'):
        return
    existing = os.environ.get('GDK_DEBUG', '')
    tokens = [t.strip() for t in existing.split(',') if t.strip()]
    if not any(t.startswith('gl-') for t in tokens):
        tokens.append('gl-glx')
        os.environ['GDK_DEBUG'] = ','.join(tokens)


def run_studio(argv: list[str] | None = None, *, initial_world: str = '', show_tour: bool | None = None) -> int:
    ensure_gl_env()
    from .app import launch_studio

    return launch_studio(argv if argv is not None else sys.argv[1:], initial_world=initial_world, show_tour=show_tour)
