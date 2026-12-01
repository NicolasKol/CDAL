"""Compare Ghidra Version Tracking's view of a new game build with the values CDAL stores for it.

tools/ghidra/version-track.ps1 runs Ghidra's correlators from an older build's project onto a newer one
(CdalVersionMap.java) for every ID that has a value on the older build, and hands the JSON Lines it wrote to
this module. The result is a second opinion beside cdal_tools.match: it never changes a value, it only lists
where Ghidra and the database disagree, so a person or a research run looks at those IDs.

    python -m cdal_tools.ghidra_compare <version-map.jsonl> --old 1.0.0.3663 --new 1.0.0.3732 [-o report.md]
"""

from __future__ import annotations

import argparse
import json
from dataclasses import dataclass
from pathlib import Path

from . import sourcedb

# Kinds whose value is inside a function, so a function match can place them.
PLACEABLE = ("function", "code")


@dataclass
class Row:
    id: int
    name: str
    kind: str
    old: int
    stored: int | None      # the value the database has on the new build, if any
    ghidra: int | None      # where Ghidra puts it (exact function bytes; for a function its matched entry)
    correlators: list[str]
    verdict: str            # agree | disagree | ghidra-only | no-match | ambiguous


def read_map(lines) -> dict[int, dict]:
    """The version-map records by old-build RVA, skipping the summary line."""
    out = {}
    for line in lines:
        line = line.strip()
        if not line.startswith("{"):
            continue
        r = json.loads(line)
        if "query" in r:
            out[int(r["query"], 16)] = r
    return out


def place(record: dict, kind: str) -> tuple[int | None, list[str], bool]:
    """Where a version-map record puts one ID: (rva or None, correlators that matched, ambiguous)."""
    matches = record.get("matches") or []
    if not matches:
        return None, [], False
    if kind == "function" and record.get("offset") not in ("0x0", None):
        kind = "code"  # a function ID whose stored value is not the entry is placed like a code site
    if kind == "function":
        targets = {int(m["function"], 16) for m in matches}
    else:
        targets = {int(m["rva"], 16) for m in matches if m.get("rva")}
    corr = sorted({m["correlator"] for m in matches})
    if len(targets) == 1:
        return next(iter(targets)), corr, False
    return None, corr, len(targets) > 1


def compare(db, records: dict[int, dict], old: str, new: str) -> list[Row]:
    builds = {b.build: b for b in db.builds}
    ob, nb = builds[old], builds.get(new)
    rows = []
    for s in sorted(db.symbols, key=lambda s: s.id):
        if s.retired or s.kind not in PLACEABLE or s.id not in ob.values:
            continue
        ov = ob.values[s.id].value
        rec = records.get(ov)
        if rec is None:
            continue
        stored = nb.values[s.id].value if nb and s.id in nb.values else None
        got, corr, ambiguous = place(rec, s.kind)
        if got is None:
            verdict = "ambiguous" if ambiguous else "no-match"
        elif stored is None:
            verdict = "ghidra-only"
        else:
            verdict = "agree" if got == stored else "disagree"
        rows.append(Row(s.id, s.name, s.kind, ov, stored, got, corr, verdict))
    return rows


def report(rows: list[Row], old: str, new: str) -> str:
    counts = {}
    for r in rows:
        counts[r.verdict] = counts.get(r.verdict, 0) + 1
    out = [f"# Ghidra Version Tracking, {old} to {new}", "",
           "A second opinion from Ghidra's correlators (exact function bytes, instructions, mnemonics, function and data "
           "references). It changes no value. Look at every disagreement before trusting either side.", "",
           "| Result | IDs |", "|---|---|"]
    out += [f"| {k} | {counts[k]} |" for k in ("agree", "disagree", "ghidra-only", "ambiguous", "no-match") if k in counts]
    for title, want in (("Disagreements", "disagree"), ("Ghidra places, the database has no value", "ghidra-only")):
        sel = [r for r in rows if r.verdict == want]
        if not sel:
            continue
        out += ["", f"## {title}", "", f"| ID | Name | Kind | {old} | Stored {new} | Ghidra {new} | Correlators |", "|---|---|---|---|---|---|---|"]
        for r in sel:
            stored = f"0x{r.stored:X}" if r.stored is not None else "none"
            out.append(f"| {r.id} | {r.name} | {r.kind} | 0x{r.old:X} | {stored} | 0x{r.ghidra:X} | {', '.join(r.correlators)} |")
    return "\n".join(out) + "\n"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m cdal_tools.ghidra_compare", description=__doc__.split("\n\n")[0])
    ap.add_argument("map", help="the JSON Lines CdalVersionMap.java wrote")
    ap.add_argument("--old", required=True)
    ap.add_argument("--new", required=True)
    ap.add_argument("--db", default=str(Path(__file__).resolve().parents[2] / "db"))
    ap.add_argument("-o", "--out")
    a = ap.parse_args(argv)
    db = sourcedb.load(a.db)
    rows = compare(db, read_map(open(a.map, encoding="utf-8")), a.old, a.new)
    text = report(rows, a.old, a.new)
    if a.out:
        Path(a.out).write_text(text, encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
