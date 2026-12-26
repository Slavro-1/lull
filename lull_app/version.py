"""Single source of truth for the Lull version string."""
from __future__ import annotations

from .paths import ROOT

_FALLBACK_VERSION = '2.0.2'


def read_version() -> str:
    try:
        text = (ROOT / 'VERSION').read_text(encoding='utf-8').strip()
        return text or _FALLBACK_VERSION
    except OSError:
        return _FALLBACK_VERSION


VERSION = read_version()
