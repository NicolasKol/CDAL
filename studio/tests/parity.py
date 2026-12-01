"""Checks that `cdal-studio scan --json` reports the same findings as `python -m cdal_tools port-scan`.

Usage (from the repository root):
    cargo build -p cdal-studio-cli
    python studio/tests/parity.py <mod source folder> [<more folders>...]

Exit 0 when every folder matches. Order is ignored (the tools walk folders in different orders);
paths are compared with forward slashes.
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "python"))

from cdal_tools import port_scan, sourcedb  # noqa: E402

EXE = ROOT / "target" / "debug" / ("cdal-studio.exe" if os.name == "nt" else "cdal-studio")


def norm_py(rep: dict) -> dict:
    f = lambda s: s.replace("\\", "/")
    return {
        "files": rep["files"],
        "patterns": sorted((f(p["file"]), p["line"], p["pattern"], tuple((m["id"], m["how"], m["offset"], tuple(m["ops"]), m["value"], m["status"], m["retired"]) for m in p["matches"])) for p in rep["patterns"]),
        "values": sorted((f(v["file"]), v["line"], v["id"], v["build"], v["status"], v["text"]) for v in rep["values"]),
        "hooks": sorted((f(h["file"]), h["line"], h["what"], h["text"]) for h in rep["hooks"]),
        "dllmain": sorted(f(d) for d in rep["dllmain"]),
        "game_check": rep["game_check"],
        "binaries": sorted((f(b["file"]), b["line"], b["kind"], b["name"], b["text"]) for b in rep.get("binaries", [])),
        "left_out": sorted((f(b["file"]), b["line"], b["end"], b["why"]) for b in rep.get("left_out", [])),
        "copies": sorted((f(c["file"]), f(c["same_as"])) for c in rep.get("copies", [])),
    }


def main() -> int:
    db = sourcedb.load(ROOT / "db")
    bad = 0
    for folder in sys.argv[1:]:
        py = json.loads(port_scan.to_json(port_scan.scan(db, folder)))
        rs = json.loads(subprocess.run([str(EXE), "scan", folder, "--json"], check=True, capture_output=True, text=True, encoding="utf-8").stdout)
        a, b = norm_py(py), norm_py(rs)
        if a == b:
            print(f"same  {folder}: {a['files']} files, {len(a['patterns'])} patterns, {len(a['values'])} values, {len(a['hooks'])} hooks")
            continue
        bad += 1
        print(f"DIFF  {folder}")
        for k in a:
            if a[k] != b[k]:
                if isinstance(a[k], list):
                    print(f"  {k}: python-only {[x for x in a[k] if x not in b[k]][:5]}")
                    print(f"  {k}: rust-only   {[x for x in b[k] if x not in a[k]][:5]}")
                else:
                    print(f"  {k}: python {a[k]!r}, rust {b[k]!r}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
