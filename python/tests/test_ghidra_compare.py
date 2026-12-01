"""cdal_tools.ghidra_compare: Ghidra Version Tracking output against the stored values (report only)."""

import json
from types import SimpleNamespace as NS

from cdal_tools import ghidra_compare as gc


def _db():
    sym = lambda i, kind, name=None: NS(id=i, name=name or f"A::F{i}", kind=kind, retired=False)
    val = lambda v: NS(value=v)
    old = NS(build="1.0.0.1", values={1: val(0x1000), 2: val(0x2010), 3: val(0x3000), 4: val(0x4000), 5: val(0x5000), 6: val(0x6000)})
    new = NS(build="1.0.0.2", values={1: val(0x1100), 2: val(0x2210), 3: val(0x3333), 5: val(0x5500), 6: val(0x6600)})
    symbols = [sym(1, "function"), sym(2, "code"), sym(3, "function"), sym(4, "function"), sym(5, "data"), sym(6, "function")]
    return NS(symbols=symbols, builds=[old, new])


def _map():
    m = lambda corr, fn, rva=None: {"correlator": corr, "score": 1.0, "function": fn, "rva": rva}
    lines = [
        {"correlators": ["Exact Function Bytes Match"], "matches": 9},
        {"query": "0x1000", "function": "0x1000", "offset": "0x0", "matches": [m("Exact Function Bytes Match", "0x1100", "0x1100")]},
        # a code site: placed by the exact-bytes match, moved by its offset into the function
        {"query": "0x2010", "function": "0x2000", "offset": "0x10", "matches": [m("Exact Function Bytes Match", "0x2200", "0x2210")]},
        {"query": "0x3000", "function": "0x3000", "offset": "0x0", "matches": [m("Exact Function Instructions Match", "0x3300")]},
        {"query": "0x4000", "function": "0x4000", "offset": "0x0", "matches": [m("Exact Function Mnemonics Match", "0x4400")]},
        {"query": "0x6000", "function": "0x6000", "offset": "0x0", "matches": [m("Exact Function Mnemonics Match", "0x6600"),
                                                                               m("Combined Function and Data Reference Match", "0x6800")]},
    ]
    return [json.dumps(x) for x in lines]


def test_verdicts():
    rows = {r.id: r for r in gc.compare(_db(), gc.read_map(_map()), "1.0.0.1", "1.0.0.2")}
    assert rows[1].verdict == "agree"
    assert rows[2].verdict == "agree" and rows[2].ghidra == 0x2210      # code site moved with its function
    assert rows[3].verdict == "disagree" and rows[3].ghidra == 0x3300 and rows[3].stored == 0x3333
    assert rows[4].verdict == "ghidra-only"                              # no stored value on the new build
    assert 5 not in rows                                                 # data IDs are not placed by function matches
    assert rows[6].verdict == "ambiguous"                                # two correlators, two places


def test_code_site_without_exact_bytes_is_not_placed():
    lines = [json.dumps({"query": "0x2010", "function": "0x2000", "offset": "0x10",
                         "matches": [{"correlator": "Exact Function Mnemonics Match", "score": 1.0, "function": "0x2200", "rva": None}]})]
    rows = {r.id: r for r in gc.compare(_db(), gc.read_map(lines), "1.0.0.1", "1.0.0.2")}
    assert rows[2].verdict == "no-match" and rows[2].ghidra is None


def test_report_lists_disagreements_and_changes_nothing():
    db = _db()
    before = {s.id: v.value for b in db.builds for s, v in ((NS(id=k), v) for k, v in b.values.items())}
    text = gc.report(gc.compare(db, gc.read_map(_map()), "1.0.0.1", "1.0.0.2"), "1.0.0.1", "1.0.0.2")
    assert "| disagree | 1 |" in text and "| 3 | A::F3 | function | 0x3000 | 0x3333 | 0x3300 |" in text
    assert "## Ghidra places, the database has no value" in text
    assert {s.id: v.value for b in db.builds for s, v in ((NS(id=k), v) for k, v in b.values.items())} == before
