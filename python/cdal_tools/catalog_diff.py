"""Whether docs/reference/ids.json changed in a way the programs that embed it care about.

The catalog also credits, per ID, the mods whose scans found it (`credit`). The mod watch's Nexus mod list pull
request changes only that, several times a day. CDAL Studio and the Command Center agent embed the catalog but
don't use the credits, so command-center/update.ps1 asks this before it rebuilds them for such a commit.
"""
from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

CATALOG = "docs/reference/ids.json"


def _without_credits(doc):
    if isinstance(doc, dict):
        return {k: _without_credits(v) for k, v in doc.items() if k != "credit"}
    if isinstance(doc, list):
        return [_without_credits(v) for v in doc]
    return doc


def _at(repo: Path, rev: str):
    r = subprocess.run(["git", "-C", str(repo), "show", f"{rev}:{CATALOG}"], capture_output=True)
    if r.returncode:
        return None
    return json.loads(r.stdout.decode("utf-8"))


def changed(repo: Path, old: str, new: str) -> bool:
    """True when the catalog differs between the two commits other than in its credits, or can't be read."""
    try:
        a, b = _at(repo, old), _at(repo, new)
    except ValueError:
        return True
    if a is None or b is None:
        return a is not b
    return _without_credits(a) != _without_credits(b)


def main(argv: list[str]) -> int:
    """catalog_diff <repo> <old commit> <new commit>: exit 1 when the catalog changed beyond its credits."""
    repo, old, new = argv
    return 1 if changed(Path(repo), old, new) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
