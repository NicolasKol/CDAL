"""What patch day records about the game's exe for the build table (docs/maintainers/STATUS_SITE.md#game-builds):
its SHA-256 and size, and the game version the game folder names. Only these numbers are kept; the exe is never
copied or published."""
from __future__ import annotations

import hashlib
import struct
from pathlib import Path

from . import pe

# <game>\meta\0.paver starts with the game version as three little-endian 16-bit numbers: 02 00 05 00 01 00 is
# 2.05.01 (checked on 1.0.0.3732, 2026-11-20).
PAVER = Path("meta") / "0.paver"


def game_version(exe: str | Path) -> str | None:
    """The game version in <game>/meta/0.paver, for an exe in <game>/bin64; None when the file is missing or short."""
    path = Path(exe).resolve().parent.parent / PAVER
    try:
        raw = path.read_bytes()[:6]
    except OSError:
        return None
    if len(raw) < 6:
        return None
    major, minor, patch = struct.unpack("<3H", raw)
    return f"{major}.{minor:02d}.{patch:02d}"


def exe_info(exe: str | Path, timestamp: int, size_of_image: int) -> dict:
    """exe_sha256, exe_size and game_version for the build file, or {} when this exe isn't the resolved image
    (another fingerprint), so a dump's build never gets another exe's hash."""
    fp = pe.fingerprint(exe)
    if (int(fp["pe_timestamp"], 0), int(fp["size_of_image"], 0)) != (timestamp, size_of_image):
        return {}
    h = hashlib.sha256()
    with open(exe, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    out = {"exe_sha256": h.hexdigest(), "exe_size": Path(exe).stat().st_size}
    version = game_version(exe)
    if version:
        out |= {"game_version": version, "game_version_from": "game files"}
    return out
