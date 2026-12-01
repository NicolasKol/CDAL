"""The byte-pattern forms the mod scan reads besides spaced text, and the "fixed addresses" verdict (PF-052)."""

import json
from pathlib import Path

from cdal_tools import compat, request, sourcedb

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = json.loads((ROOT / "studio" / "tests" / "pattern_forms.json").read_text(encoding="utf-8"))


def test_pattern_forms_fixture():
    """Hex with no spaces, backslash-x escapes written as text and a byte array with a mask string are read; an
    MD5, the hex alphabet, an all-zero run and an x-only mask are not. Studio's inspect reads the same file."""
    assert request.find_patterns(bytes.fromhex(FIXTURE["blob_hex"])) == FIXTURE["patterns"]


def test_spaced_patterns_come_first_and_are_not_read_twice():
    blob = b"\x0048 8B 05 ?? ?? ?? ?? 48 85 C0\x00488B05????????4885C0\x00"
    assert request.find_patterns(blob) == ["48 8B 05 ?? ?? ?? ?? 48 85 C0"]


def _db(tmp_path, old: dict[int, int], new: dict[int, int]) -> sourcedb.SourceDB:
    symbols = [sourcedb.Symbol(i, f"A::F{i}", "function") for i in sorted(set(old) | set(new))]
    builds = [sourcedb.Build("1.0", 1, 0x10000000, {i: sourcedb.BuildValue(v) for i, v in old.items()}, {}),
              sourcedb.Build("2.0", 2, 0x10000000, {i: sourcedb.BuildValue(v) for i, v in new.items()}, {})]
    return sourcedb.SourceDB(root=tmp_path, symbols=symbols, builds=builds, lock={})


def _mod(tmp_path, numbers: list[int]) -> list[tuple[str, dict]]:
    code = tmp_path / "mod.asi"
    code.write_bytes(b"MZ" + b"".join(n.to_bytes(4, "little") + b"\x90" for n in numbers))
    return [("1", {"code": [{"path": "mod.asi", "loader": False}]})]


def _runs(build: str, old: dict[int, int]) -> list[dict]:
    return [{"build": build, "sites": [{"rva": hex(v), "ids": [{"name": f"A::F{i}", "kind": "function"}]}
                                       for i, v in old.items()]}]


OLD = {1: 0x123456, 2: 0x234567, 3: 0x345678}
NEW = {1: 0x123500, 2: 0x234600, 3: 0x345700}


def test_fixed_addresses_for_an_older_version_make_the_mod_not_updated(tmp_path):
    """PF-053: the places the lab saw a mod hook on 1.0, held as numbers in its file, moved on 2.0."""
    db = _db(tmp_path, OLD, NEW)
    fixed = compat.fixed_addresses(tmp_path, _mod(tmp_path, list(OLD.values())), "2.0", db, _runs("1.0", OLD))
    assert fixed == {"build": "1.0", "ids": 3}
    doc = {"scan": {"build": "2.0", "patterns": 0, "not_found": 0}, "in_game": [], "fixed_addresses": fixed}
    assert compat.outdated(doc) is None  # not run on 2.0 yet: it may find its places another way
    doc["in_game"] = [{"build": "2.0", "reached": "world", "sites": []}]
    o = compat.outdated(doc)
    assert o["build"] == "2.0" and o["fixed"] == "1.0" and "fixed addresses for game version 1.0" in o["why"]
    doc["in_game"][0]["sites"] = [{"rva": "0x1", "ids": []}]
    assert compat.outdated(doc) is None  # it hooked the game on 2.0: not stuck on 1.0


def test_fixed_addresses_need_the_mods_own_hook_sites(tmp_path):
    """PF-053: numbers equal to CDAL addresses are no evidence alone; ordinary DLLs hold them by chance."""
    db = _db(tmp_path, OLD, NEW)
    current = _mod(tmp_path, list(OLD.values()))
    assert compat.fixed_addresses(tmp_path, current, "2.0", db) is None  # no lab run saw it hook there
    # One place only: not enough.
    assert compat.fixed_addresses(tmp_path, _mod(tmp_path, [0x123456]), "2.0", db, _runs("1.0", OLD)) is None
    # The places didn't move: nothing to say.
    assert compat.fixed_addresses(tmp_path, current, "2.0", _db(tmp_path, OLD, OLD), _runs("1.0", OLD)) is None
    # Sites seen on the newest build itself say nothing about an older version.
    assert compat.fixed_addresses(tmp_path, current, "2.0", db, _runs("2.0", OLD)) is None


def test_patterns_that_all_miss_are_not_no_game_addresses():
    """PF-053: a mod whose byte patterns all miss on the build uses the game's code; only its places weren't found."""
    from cdal_tools import site
    c = site.coverage_summary({"total": 0, "with_id": 0}, {"total": 0, "found": 0}, unfound=14)
    assert c["level"] == "unfound" and c["use"] == "unknown"
    c = site.coverage_summary({"total": 0, "with_id": 0, "groups": []}, {"total": 0, "found": 0}, ready=0, unfound=1)
    assert c["level"] == "unfound" and c["use"] == "unknown"
    assert site.coverage_summary({"total": 0, "with_id": 0}, {"total": 0, "found": 0})["level"] == "nothing"


def test_a_new_file_keeps_the_places_an_older_file_was_seen_using(tmp_path, monkeypatch):
    """PF-053: until the lab runs a mod's new file in the world, the places its older file was seen hooking stay."""
    from types import SimpleNamespace
    monkeypatch.setattr(compat, "_texts", lambda *args: {})
    (tmp_path / "request.json").write_text(json.dumps({"sites": []}))
    files = {"2": {"status": "downloaded", "category": "MAIN", "name": "A", "version": "2", "code": [],
                   "scan": {"build": "2.0", "file": "request.json", "patterns": 0, "unmatched": 0}}}
    old = tmp_path / "lab" / "99-1"
    old.mkdir(parents=True)
    (old / "run.json").write_text(json.dumps({"build": "2.0", "date": "2026-11-20", "files": ["a.asi"],
                                              "result": "kept running", "reached": "world"}))
    (old / "request.json").write_text(json.dumps({"sites": [{"rva": "0x1234", "how": "hook", "mod": "a.asi"}]}))
    doc = compat.from_library(SimpleNamespace(root=tmp_path), "99", {"files": files}, list(files.items()))
    assert [(s["rva"], s["older_file"], s["build"]) for s in doc["sites"]] == [("0x1234", 1, "2.0")]
    # A run on an older game build: its addresses keep that build, so they match that build's IDs (PF-058).
    (old / "run.json").write_text(json.dumps({"build": "1.0", "date": "2026-11-20", "files": ["a.asi"],
                                              "result": "kept running", "reached": "world"}))
    assert compat.from_library(SimpleNamespace(root=tmp_path), "99", {"files": files},
                               list(files.items()))["sites"][0]["build"] == "1.0"
    (old / "run.json").write_text(json.dumps({"build": "2.0", "date": "2026-11-20", "files": ["a.asi"],
                                              "result": "kept running", "reached": "world"}))
    assert compat.public(doc)["addresses"]["total"] == 1
    new = tmp_path / "lab" / "99-2"
    new.mkdir()
    (new / "run.json").write_text(json.dumps({"build": "2.0", "date": "2026-11-22", "files": ["a.asi"],
                                              "result": "kept running", "reached": "world"}))
    doc = compat.from_library(SimpleNamespace(root=tmp_path), "99", {"files": files}, list(files.items()))
    assert doc["sites"] == []  # The new file has run: what it was seen doing is what counts.


def test_a_solo_run_owns_the_byte_patches_other_solo_runs_dont_have(tmp_path):
    """PF-053: a byte patch has no jump into a mod, so the collector names no owner, and cdal request drops one made
    before its first scan as the game's own. In a run of the mod alone (FastLoad beside it), one that solo runs of
    other mods don't hold is the mod's; the common ones, and the protector's section, are nobody's."""
    def run(name: str, rvas: list[str], noise: int = 0) -> Path:
        d = tmp_path / "lab" / name
        d.mkdir(parents=True)
        (d / "run.json").write_text(json.dumps({"build": "2.0", "files": [f"{name}.asi"], "result": "kept running",
                                                "reached": "world", "with": "Crimson FastLoad (installed, abc)"}))
        sites = [{"rva": r, "section": ".code", "owner": None, "jump": None, "early": True, "present": True}
                 for r in rvas]
        sites += [{"rva": hex(0x9000 + k), "section": ".prot", "owner": None, "jump": None, "present": True}
                  for k in range(noise)]
        (d / "hooks-1.json").write_text(json.dumps({"cdal_collect": 1, "sites": sites}))
        return d / "run.json"
    for k in range(5):
        run(f"{10 + k}-1", ["0xA"])
    mine = run("99-1", ["0xA", "0xB"], noise=compat.PROTECTOR_CHANGES)
    compat._common.clear()
    assert [s["rva"] for s in compat.lab_run(mine)["sites"]] == ["0xB"]
    # Too few solo runs to tell the common patches apart: none is the mod's.
    for p in (tmp_path / "lab").glob("1[0-2]-1"):
        (p / "run.json").unlink()
    compat._common.clear()
    assert compat.lab_run(mine)["sites"] == []


def test_other_forms_count_only_when_they_find_their_place(tmp_path):
    """PF-054: hex with no spaces, escapes and masked arrays often hold one pattern per game version. One that finds
    nothing on the scanned build is left out of the counts; a spaced pattern that finds nothing still counts."""
    from cdal_tools import pe
    code = bytes.fromhex("488B0511223344488B4C2420C3") + bytes(range(64))
    img = pe.Image(code, 0, len(code))
    mod = tmp_path / "mod.asi"
    mod.write_bytes(b"\x00488B0511223344488B4C2420\x00"          # no spaces, finds its place
                    + b"48895C2408574883EC2099\x00"              # no spaces, another version's: not counted
                    + b"48 8B 0D 99 88 77 66 48 85 C9\x00")       # spaced, finds nothing: counted as not found
    found, other = request.pattern_sites(img, None, mod)
    assert [s.rva for s in found] == [0]
    assert [o["pattern"] for o in other] == ["48 8B 0D 99 88 77 66 48 85 C9"]


def test_matches_that_all_load_one_address_found_it(tmp_path):
    """PF-061: a pattern that matches several times and always loads the same address doesn't depend on which match
    the mod takes. Matches that load different addresses, or several loads, still count as not found."""
    from cdal_tools import pe

    def load(at: int, to: int) -> bytes:
        return bytes.fromhex("488B05") + (to - at - 7).to_bytes(4, "little", signed=True) + bytes.fromhex("488B4830C3")

    def image(second: int) -> pe.Image:
        code = load(0, 0x60) + load(12, second) + bytes(0x80)
        return pe.Image(code, 0, len(code))

    mod = tmp_path / "mod.asi"
    mod.write_bytes(b"\x0048 8B 05 ?? ?? ?? ?? 48 8B 48 30 C3\x00")
    found, other = request.pattern_sites(image(0x60), None, mod)
    assert [s.rva for s in found] == [0x60] and other == []
    found, other = request.pattern_sites(image(0x70), None, mod)
    assert found == [] and other[0]["matches"] == 2
    assert request._loaded_at([0x48, 0x8B, 0x05, None, None, None, None, 0x48, 0x8D, 0x0D, None, None, None, None, 0x90]) is None
    # A mod whose patterns match several times isn't one whose patterns are all absent.
    doc = {"scan": {"build": "2.0", "patterns": 1, "not_found": 1}, "in_game": []}
    assert compat.outdated(doc)
    doc["scan"]["several"] = 1
    assert compat.outdated(doc) is None


def _log_run(tmp_path, logs: dict[str, str]) -> Path:
    d = tmp_path / "lab" / "99-1"
    (d / "modlogs").mkdir(parents=True)
    (d / "run.json").write_text(json.dumps({"build": "2.0", "files": ["ClassicHUDFixedZoom.asi"], "reached": "world",
                                            "result": "kept running", "with": "Crimson FastLoad (installed, abc)"}))
    for name, text in logs.items():
        (d / "modlogs" / name).write_text(text)
    return d / "run.json"


def test_the_addresses_a_mods_own_log_names_count(tmp_path):
    """PF-055: a mod that writes game data the collector can't see often logs every address it uses."""
    run = compat.lab_run(_log_run(tmp_path, {
        "ClassicHUDFixedZoom.log": "PLAN[0] RVA0x7187998 hash=1\nAFTER[0] rva=0x71879E8 value=0.8\nbase 0x140000000\n",
        "CrimsonFastLoad_fastload.log": "patched RVA 0x883E1A\n"}))  # another mod's log: not this mod's
    assert [(s["rva"], s["how"]) for s in run["sites"]] == [("0x7187998", "log"), ("0x71879E8", "log")]
    doc = {"scan": {"build": "2.0", "patterns": 0, "not_found": 0}, "in_game": [run]}
    assert compat.outdated(doc) is None


def test_a_mod_whose_own_log_refuses_the_build_is_not_updated(tmp_path):
    """PF-055: what a mod pinned to one game build says in its log; the addresses it names then don't count."""
    run = compat.lab_run(_log_run(tmp_path, {
        "ClassicHUDFixedZoom.log": "DISABLED: unsupported CrimsonDesert.exe build; no patches applied\nRVA0x7187998\n"}))
    assert run["sites"] == [] and "unsupported CrimsonDesert.exe build" in run["log_said"]["line"]
    o = compat.outdated({"scan": {"build": "2.0", "patterns": 0, "not_found": 0}, "in_game": [run]})
    assert o["build"] == "2.0" and o["why"].startswith("in game it said in its log")
