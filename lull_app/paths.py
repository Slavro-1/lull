"""Locate Lull launchers and data files in a checkout or installed prefix."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
COMMANDS = ROOT if (ROOT / 'lull').is_file() else ROOT.parents[1] / 'bin'
