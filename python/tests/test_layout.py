"""The audit's layout check (docs/pitfalls/README.md, PF-001): struct offsets an ID's description gives, read
again against the code on both builds, and which flagged IDs were re-checked on the new build (PF-002)."""

import json
from collections import Counter

import pytest

from cdal_tools import cli, fixture, layout


def test_offsets_come_from_the_description():
    d = ("Dereference once. +0x08 u32 row count, +0x28 row directory; [[actor+0x68]+0x20]+0x30; slot +8; "
         "+0 is the vtable; 1.0.0.3663 +0x1.5")
    assert layout.offsets(d) == [0x8, 0x28, 0x68, 0x20, 0x30]
    assert layout.offsets("no offsets here, version 1.0.0.3576") == []


def test_a_description_that_names_the_build_counts_as_re_read():
    assert layout.names_build("On 1.0.0.3663 the count is at +0x28.", "1.0.0.3663")
    assert layout.names_build("checked on 3663", "1.0.0.3663")
    assert not layout.names_build("checked on 36631 and 1.0.0.3576", "1.0.0.3663")
    assert not layout.names_build("The row offsets are not re-checked on 1.0.0.3663.", "1.0.0.3663")
    assert not layout.names_build("not re-checked on 3663", "1.0.0.3663")


def test_register_families():
    assert {layout._family(r) for r in ("rax", "eax", "ax", "al")} == {"rax"}
    assert {layout._family(r) for r in ("r8", "r8d", "r8w", "r8b")} == {"r8"}
    assert layout._family("rsi") != layout._family("rdi")


def test_most_read_fields_moving_is_reported():
    old = Counter({0x6C: 22, 0x68: 21, 0x78: 18, 0x8: 1})
    new = Counter({0x54: 22, 0x50: 21, 0x60: 18, 0x28: 2})
    assert "+0x6C, +0x68, +0x78 on the old build, +0x54, +0x50, +0x60 now" in layout._moved(old, 243, new, 242)
    assert layout._moved(old, 243, old, 243) == ""
    assert layout._moved(Counter({0x8: 5}), 5, Counter({0x10: 5}), 5) == ""  # one field: too little to tell


def _db(tmp_path, description):
    syms = [(1, "Lay::LoadGlobal", "function", description), (3, "Lay::sGlobal", "data", description),
            (4, "Lay::Plain", "data", "Address of a global. Dereference once.")]
    f = fixture.PACK_FUNCTIONS
    db = tmp_path / "db"
    (db / "symbols").mkdir(parents=True)
    (db / "builds").mkdir()
    (db / "symbols" / "lay.json").write_text(json.dumps({"symbols": [
        {"id": i, "name": n, "kind": k, "description": d, "signatures": [{"pattern": "0F 0B 0F 0B 0F 0B"}]}
        for i, n, k, d in syms]}))
    (db / "ids.lock.json").write_text(json.dumps({"ids": {str(i): {"name": n, "kind": k} for i, n, k, _ in syms}}))
    for build, ts, new in (("fixture-1.0", fixture.TIMESTAMP, 0), ("fixture-2.0", fixture.PACK_NEW_TIMESTAMP, 1)):
        values = {1: f["LoadGlobal"][new], 3: fixture.PACK_GLOBAL[new], 4: fixture.PACK_GLOBAL[new]}
        (db / "builds" / f"{build}.json").write_text(json.dumps({
            "build": build, "pe_timestamp": hex(ts), "size_of_image": hex(fixture.SIZE_OF_IMAGE),
            "values": {str(k): {"value": hex(v), "status": "resolved"} for k, v in values.items()}}))
    return db


def _images(tmp_path, moved: bool):
    ref, new = tmp_path / "ref.exe", tmp_path / "new.exe"
    ref.write_bytes(fixture.build_pack_image(False))
    raw = bytearray(fixture.build_pack_image(True))
    if moved:  # LoadGlobal's mov rcx, [rax+30h] reads +0x38 on the new build
        at = fixture.PACK_FUNCTIONS["LoadGlobal"][1] + 7
        assert raw[at:at + 4] == b"\x48\x8B\x48\x30"
        raw[at + 3] = 0x38
    new.write_bytes(bytes(raw))
    return ref, new


def _audit(tmp_path, db, ref, new):
    js = tmp_path / "audit.json"
    out = tmp_path / "audit.md"
    assert cli.main(["--db", str(db), "audit", str(new), "--previous-image", str(ref), "--build", "fixture-2.0", "--no-signature-checks",
                     "--no-second-opinion", "--json", str(js), "-o", str(out)]) == 0
    return json.loads(js.read_text()), out.read_text()


def test_a_field_the_new_code_no_longer_reads_holds_back_the_merge(tmp_path):
    pytest.importorskip("capstone")
    db = _db(tmp_path, "Dereference once. +0x30 is the row count.")
    res, text = _audit(tmp_path, db, *_images(tmp_path, moved=True))
    lay = {x["id"]: x for x in res["layout"]}
    assert sorted(lay) == [1, 3] and res["layout_checked"]
    assert lay[3]["offsets"] == ["0x30"] and "+0x30 after 1 of 1 loads, now 0 of 1" in lay[3]["evidence"]
    assert "+0x30 read 1 times by the old function, not by the new one" in lay[1]["evidence"]
    assert res["blockers"] == 2
    assert "**Layout to re-read.**" in text and "| 3 | `Lay::sGlobal` | data |" in text


def test_the_same_fields_or_a_re_read_description_pass(tmp_path):
    pytest.importorskip("capstone")
    # The code still reads +0x30: nothing to say.
    db = _db(tmp_path, "Dereference once. +0x30 is the row count.")
    res, _ = _audit(tmp_path, db, *_images(tmp_path, moved=False))
    assert res["layout"] == [] and res["blockers"] == 0
    # Moved, but the description already says what it is on the new build.
    db = _db(tmp_path / "b", "Dereference once. +0x30 is the row count; on fixture-2.0 it is +0x38.")
    res, _ = _audit(tmp_path / "b", db, *_images(tmp_path / "b", moved=True))
    assert res["layout"] == []


def test_flagged_ids_say_whether_anyone_re_checked_them(tmp_path):
    pytest.importorskip("capstone")
    from cdal_tools import audit, pe, sourcedb

    db = _db(tmp_path, "Dereference once.")
    ref, new = _images(tmp_path, moved=False)
    src = sourcedb.load(db)
    builds = {b.build: b for b in src.builds}
    # Each global moved into code on the new build: both get flagged; only one was re-checked there.
    values = {3: fixture.PACK_FUNCTIONS["LoadGlobal"][1] + 4, 4: fixture.PACK_FUNCTIONS["LoadGlobal"][1] + 4}
    doc = json.loads((db / "symbols" / "lay.json").read_text())
    doc["symbols"][1]["description"] += " Checked on fixture-2.0: unchanged."
    (db / "symbols" / "lay.json").write_text(json.dumps(doc))
    src = sourcedb.load(db)
    res = audit.audit(src, values, pe.load_image(new), builds["fixture-1.0"], pe.load_image(ref), log=lambda _: None,
                      build="fixture-2.0")
    assert {f.id: f.rechecked for f in res.findings} == {3: True, 4: False}
    assert [f.id for f in res.not_rechecked] == [4]
    text = audit.markdown("fixture-2.0", res)
    assert "1 of 2 aren't re-checked yet" in text and "| 4 | `Lay::Plain` |" in text.split("| 3 |")[0]
