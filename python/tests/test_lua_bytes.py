"""lua-bytes: a script's `expect` bytes compared with an image at its IDs' stored values (no game bytes)."""

import json
from types import SimpleNamespace

from cdal_tools import bsx_lua_tools as t


def _script(tmp_path, name, lua, needs=()):
    d = tmp_path / name
    d.mkdir()
    (d / "script.json").write_text(json.dumps({"name": name, "lua_api": 3, "native": True, "needs_ids": list(needs)}))
    (d / "main.lua").write_text(lua)
    return d


CATALOG = {"Site::A": SimpleNamespace(id=1), "Site::B": SimpleNamespace(id=2)}


def test_patterns_are_matched_at_the_ids_values(tmp_path):
    d = _script(tmp_path, "s", 'local x = cdal.rule("Site::A", { expect = "41 0F ?? 45" })\n'
                               'local y = old and "90 90" or "41 0F 58 45"\n', needs=["Site::A"])
    data = bytes(16) + bytes.fromhex("410F5845") + bytes(16)
    (r,) = t.bytes_report([d], CATALOG, data, {1: 16})
    assert r["ids"] == ["Site::A"] and r["missing_ids"] == []
    assert {p["bytes"]: p["matches"] for p in r["patterns"]} == {
        "41 0F ?? 45": ["Site::A"], "41 0F 58 45": ["Site::A"], "90 90": []}
    assert r["unmatched"] == ["90 90"] and r["broken"] == []


def test_a_pattern_that_matched_the_previous_build_is_a_break(tmp_path):
    d = _script(tmp_path, "s", 'cdal.rule("Site::B", { expect = "C5 FA 11 83" })\n')
    old = bytes.fromhex("C5FA1183") + bytes(8)
    new = bytes(4) + bytes.fromhex("C5FA1283") + bytes(8)
    (r,) = t.bytes_report([d], CATALOG, new, {2: 4}, previous=(old, {2: 0}))
    assert r["broken"] == ["C5 FA 11 83"]
    (r,) = t.bytes_report([d], CATALOG, old, {2: 0}, previous=(new, {2: 4}))
    assert r["broken"] == []


def test_an_old_alternative_is_not_a_break(tmp_path):
    d = _script(tmp_path, "s", 'cdal.rule("Site::A", { expect = old and "E8 A8 DF FF FF" or "E8 88 DF FF FF" })\n')
    data = bytes.fromhex("E888DFFFFF")
    (r,) = t.bytes_report([d], CATALOG, data, {1: 0}, previous=(data, {1: 0}))
    assert r["broken"] == [] and r["unmatched"] == ["E8 A8 DF FF FF"]


def test_ids_without_a_value_are_listed(tmp_path):
    d = _script(tmp_path, "s", 'cdal.rule("Site::B", { expect = "90 90" })\n', needs=["Site::A"])
    (r,) = t.bytes_report([d], CATALOG, bytes(4), {1: 0})
    assert r["missing_ids"] == ["Site::B"]


def test_patterns_past_the_image_end_do_not_match():
    assert not t._bytes_match(b"\x90", 0, "90 90")
    assert t._bytes_match(b"\x90\x91", 0, "90 ??")
