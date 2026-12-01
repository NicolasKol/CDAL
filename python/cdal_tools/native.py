"""Runs cdal-resolve (tools/resolver/cdal_resolve.cpp), the native resolver, for `cdal resolve` and
`cdal patch-analyze`, and reads its results back as the Python scanner's Resolutions.

cdal-resolve maps the image the same way pe.py does and resolves each signature on its own with cdal.hpp's
scanner, with batch passes for all the byte patterns, rtti and str signatures; its results are exactly the
Python scanner's (tests/cpp/test_resolve.cpp checks it on the synthetic image, and patch day's parity check on
real builds). The decisions after it (signatures that disagree, a value in the wrong kind of place) stay in Python.

Where it is looked for, first found wins: `--native-resolver` (or CDAL_NATIVE_RESOLVER), then
build/Release/cdal-resolve.exe, build/cdal-resolve(.exe), tools/cdal-resolve(.exe) in the repository.
CDAL_PYTHON_ONLY=1 (or `cdal resolve --python-only`) always uses the Python scanner.
"""

from __future__ import annotations

import json
import os
import subprocess
import tempfile
import time
from pathlib import Path

from . import binfmt, sourcedb
from .pattern import Resolution

REPO = Path(__file__).resolve().parents[2]
CANDIDATES = ("build/Release/cdal-resolve.exe", "build/cdal-resolve.exe", "build/cdal-resolve",
              "tools/cdal-resolve.exe", "tools/cdal-resolve")


class NativeError(RuntimeError):
    pass


def python_only() -> bool:
    return os.environ.get("CDAL_PYTHON_ONLY", "").strip().lower() in ("1", "true", "yes", "on")


def find_resolver(explicit: str | Path | None = None, root: Path = REPO) -> Path | None:
    """The cdal-resolve to run, or None when none is built. A path given (or CDAL_NATIVE_RESOLVER) must exist."""
    given = explicit or os.environ.get("CDAL_NATIVE_RESOLVER")
    if given:
        p = Path(given)
        if not p.is_file():
            raise SystemExit(f"error: native resolver {p} not found")
        return p
    for rel in CANDIDATES:
        p = root / rel
        if p.is_file():
            return p
    return None


def signatures_file(db: sourcedb.SourceDB, out: Path) -> Path:
    """cdal-signatures.cdal for `db`: every ID with all its signatures, no values (what `cdal compile` writes)."""
    out.write_bytes(binfmt.write(binfmt.CdalFile(sourcedb.SIGNATURES_BUILD, 0, 0, 0, sourcedb._entries(db, None))))
    return out


def _resolution(sig: dict) -> Resolution:
    ok = bool(sig["ok"])
    return Resolution(ok, value=int(sig["value"], 16) if ok else 0, is_value=bool(sig.get("is_value")),
                      matches=int(sig.get("matches", 0)), error="" if ok else sig.get("error", ""),
                      hooked=bool(sig.get("hooked")))


def parse(doc: dict) -> dict[int, list[Resolution]]:
    return {int(e["id"]): [_resolution(s) for s in e["signatures"]] for e in doc["ids"]}


def run(resolver: str | Path, image: str | Path, db: sourcedb.SourceDB, img=None, allow_hooked: bool = True,
        progress_file: str | Path | None = None, log=print, keep: str | Path | None = None) -> dict[int, list[Resolution]]:
    """ID -> each signature's Resolution, from cdal-resolve on `image`. `img` (the pe.Image of `image`) is
    checked against what cdal-resolve read. `keep` also saves its JSON there."""
    t0 = time.monotonic()
    with tempfile.TemporaryDirectory(prefix="cdal-resolve-") as tmp:
        sig = signatures_file(db, Path(tmp) / "cdal-signatures.cdal")
        out = Path(keep) if keep else Path(tmp) / "resolve.json"
        cmd = [str(resolver), str(image), str(sig), "-o", str(out)]
        if allow_hooked:
            cmd.append("--allow-hooked")
        if progress_file:
            cmd += ["--progress-file", str(progress_file)]
        log(f"resolving with {resolver}")
        try:
            proc = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
        except OSError as e:
            raise NativeError(f"cannot run {resolver}: {e}") from e
        for line in proc.stderr.splitlines():
            log("  " + line)
        if proc.returncode != 0:
            raise NativeError(f"{resolver} failed (exit {proc.returncode})")
        try:
            doc = json.loads(out.read_text(encoding="utf-8"))
        except (OSError, ValueError) as e:
            raise NativeError(f"cannot read {resolver}'s results: {e}") from e
    if img is not None and (int(doc["pe_timestamp"], 16), int(doc["size_of_image"], 16)) != \
            (img.timestamp, img.size_of_image):
        raise NativeError(f"{resolver} read another image than {image}")
    if bool(doc.get("allow_hooked")) != allow_hooked:
        raise NativeError(f"{resolver} ignored --allow-hooked")
    log(f"native resolve: {doc['resolved']} resolved, {doc['failed']} failed in {time.monotonic() - t0:.1f} s "
        f"(peak {doc.get('peak_rss_mb', '?')} MB)")
    return parse(doc)
