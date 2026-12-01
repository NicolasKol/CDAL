"""The pitfalls register (docs/pitfalls/README.md) keeps its shape, so every entry can be found, read the same way
and later be split into wiki pages: numbered entries with every field, a known status, an index row that
matches, and IDs that exist."""

import json
import re
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
REGISTER = REPO / "docs" / "pitfalls" / "README.md"
FIELDS = ["Status", "Kind", "Reported", "Builds", "IDs", "What broke", "Root cause", "Fix or workaround",
          "Check that catches it now", "Lessons"]
STATUSES = {"fixed", "workaround", "investigating", "open", "not fixable yet"}
KINDS = {"layout", "value", "contract", "hook", "tool", "process", "other mod"}
HEADING = re.compile(r"^### (PF-(\d{3})): (.+)$", re.MULTILINE)


def _text() -> str:
    return REGISTER.read_text(encoding="utf-8")


def _entries() -> list[tuple[str, int, str, str]]:
    """(PF-NNN, number, title, body) for each entry, in order."""
    text = _text()
    heads = list(HEADING.finditer(text))
    out = []
    for i, m in enumerate(heads):
        end = heads[i + 1].start() if i + 1 < len(heads) else len(text)
        out.append((m.group(1), int(m.group(2)), m.group(3), text[m.end():end]))
    return out


def _fields(body: str) -> list[tuple[str, str]]:
    return re.findall(r"^- \*\*([^*]+):\*\* (.+)$", body, re.MULTILINE)


def _anchor(heading: str) -> str:
    return re.sub(r"[^a-z0-9 -]", "", heading.lower()).replace(" ", "-")


def test_entries_are_numbered_in_order():
    numbers = [n for _, n, _, _ in _entries()]
    assert numbers, "the register has no entries"
    assert numbers == list(range(1, len(numbers) + 1)), "number entries PF-001, PF-002, ... in order, none skipped"


def test_every_entry_has_every_field():
    for pf, _, _, body in _entries():
        names = [k for k, _ in _fields(body)]
        assert names == FIELDS, f"{pf}: give these fields in this order: {', '.join(FIELDS)} (has {names})"
        values = dict(_fields(body))
        assert values["Status"] in STATUSES, f"{pf}: status must be one of {sorted(STATUSES)}"
        assert values["Kind"] in KINDS, f"{pf}: kind must be one of {sorted(KINDS)}"
        assert all(v.strip() for v in values.values()), f"{pf}: a field is empty"


def test_the_index_matches_the_entries():
    text = _text()
    rows = re.findall(r"^\| \[(PF-\d{3})\]\(#([^)]+)\) \| (.+?) \| (.+?) \| (.+?) \|$", text, re.MULTILINE)
    entries = _entries()
    assert [r[0] for r in rows] == [pf for pf, _, _, _ in entries], "the index needs one row per entry, in order"
    for (pf, anchor, title, kind, status), (_, _, heading, body) in zip(rows, entries):
        values = dict(_fields(body))
        assert title == heading, f"{pf}: the index title differs from the heading"
        assert anchor == _anchor(f"{pf}: {heading}"), f"{pf}: the index link should be #{_anchor(pf + ': ' + heading)}"
        assert (kind, status) == (values["Kind"], values["Status"]), f"{pf}: the index kind or status differs"


def test_named_ids_exist():
    lock = json.loads((REPO / "db" / "ids.lock.json").read_text(encoding="utf-8"))["ids"]
    for pf, _, _, body in _entries():
        ids = dict(_fields(body))["IDs"]
        if ids == "none":
            continue
        for part in ids.split(","):
            n = part.strip()
            assert n.isdigit(), f"{pf}: list IDs as numbers separated by commas, or write none ({n!r})"
            assert n in lock, f"{pf}: ID {n} isn't in db/ids.lock.json"


def test_no_local_paths_or_people():
    text = _text()
    assert not re.search(r"[A-Za-z]:\\\\|[A-Za-z]:\\[A-Za-z]|/mnt/|/home/|%TEMP%", text), \
        "keep local paths out of the register (lab provenance belongs in the PR, not the docs)"
    assert "@" not in text, "name people by their role (a mod author, a beta tester), not by handle or email"
