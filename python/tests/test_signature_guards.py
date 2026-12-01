"""A `read` that walks a byte distance into code must check the instruction it reads (PF-075).

On 1.0.0.3840 two offset signatures read a byte at a fixed distance with no `expect` in between, and the code
there had moved: 3871 CraftToolInfo::CraftToolGroupRow read 0xB0 and 1627 SubLevelDefinition::MaximumLevel read
0x48, both garbage that disagreed with the ID's other signatures. (Two function signatures, 740 and 1046, walked
a fixed distance without a check in the same way; this test covers reads only.) A signature whose last move
before `read` is an `add`, `call` or
`func_start` needs an `expect` or a `find_in_func` after that move. A read after `rip` or `ptr` reads data, which
no `expect` can check, so those are left alone.

The signatures that already did this before 2026-11-27 are listed below and may only leave the list (fix one by
adding an `expect` that holds on every build where it matched, checked against every dump)."""

import json
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
MOVES = ("add", "ptr", "rip", "call", "func_start")
CHECKS = ("expect", "find_in_func")

# (id, signature index) of the unguarded reads written before PF-075; shrink only.
KNOWN = {
    (198, 0), (205, 0), (206, 0), (207, 0), (208, 0), (208, 1), (209, 0), (249, 0), (266, 0), (266, 1), (266, 2),
    (267, 0), (268, 0), (269, 0), (269, 1), (270, 0), (270, 1), (270, 2), (271, 0), (272, 0), (274, 0), (540, 0),
    (627, 1), (760, 1), (1330, 0), (1331, 0), (1544, 2), (1627, 0), (3532, 1), (3533, 1), (3534, 1), (3535, 1),
    (3536, 1), (3537, 1), (3559, 1), (3560, 1), (3561, 1), (3567, 1), (3568, 1), (3719, 1), (3721, 1),
    (3722, 1), (3724, 1), (3725, 1), (3726, 1), (3762, 1), (3764, 1), (3765, 1), (3825, 1), (3826, 1), (3870, 1),
    (3872, 1), (3873, 1), (3874, 1),
}


def unguarded_reads() -> set[tuple[int, int]]:
    out = set()
    for f in sorted((REPO / "db" / "symbols").glob("*.json")):
        for s in json.loads(f.read_text(encoding="utf-8"))["symbols"]:
            for n, g in enumerate(s.get("signatures", [])):
                ops = [str(o).strip() for o in g.get("ops", [])]
                reads = [i for i, o in enumerate(ops) if o.startswith("read")]
                if not reads:
                    continue
                before = ops[:reads[0]]
                moves = [i for i, o in enumerate(before) if o.split()[0] in MOVES]
                if not moves or before[moves[-1]].split()[0] in ("rip", "ptr"):
                    continue
                if not any(o.split()[0] in CHECKS for o in before[moves[-1] + 1:]):
                    out.add((s["id"], n))
    return out


def test_no_new_unguarded_reads():
    new = sorted(unguarded_reads() - KNOWN)
    assert not new, (f"signatures that read at a byte distance without checking the instruction (PF-075): {new}; "
                     "add an `expect` of the instruction's first bytes before the `read`")


def test_known_list_only_shrinks():
    gone = sorted(KNOWN - unguarded_reads())
    assert not gone, f"these are guarded now or no longer exist; take them off KNOWN: {gone}"
