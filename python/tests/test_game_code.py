"""The game_code record: how the game's own code re-finds an ID, apart from who found it."""

import json

import pytest

from cdal_tools import catalog, site, sourcedb
from test_found_by import make_db, sig

HOW = "the only function that uses the string \"x failed\"; its first call"


def record(**kw):
    return {"signature": 0, "how": HOW, "checked_builds": ["test-1"], "agreed_runs": 2, **kw}


def test_game_code_keeps_the_credit_and_shows_in_the_catalogs(tmp_path):
    db = make_db(tmp_path, [
        {"id": 1, "name": "A::FromMod", "kind": "function", "game_code": record(signature=1),
         "signatures": sig("Some Mod (byte pattern, cdal request on 1.0.0.3576)") +
         sig("CDAL, from the game's code on test-1: string anchor")},
        {"id": 2, "name": "A::Plain", "kind": "function", "signatures": sig("old research")},
    ])
    assert sourcedb.validate(db) == []
    a, b = db.symbols
    assert sourcedb.found_by(a) == "mod" and sourcedb.proven_by_game_code(a)
    assert not sourcedb.proven_by_game_code(b)
    ids = {i["id"]: i for i in json.loads(catalog.catalog_json(db))["ids"]}
    assert ids[1]["game_code"]["how"] == HOW and ids[1]["credit"]["patterns"] == ["Some Mod"]
    assert "game_code" not in ids[2]
    md = catalog.catalog_md(db)
    assert "**Game code:** the only function that uses" in md and "1 of the 2 active IDs" in md
    assert site.credit_data(db)["summary"]["game_code"] == 1


@pytest.mark.parametrize("bad, message", [
    (record(signature=0), "source names a mod"),
    (record(signature=5), "index of one of the ID's signatures"),
    (record(how="x"), "game_code.how"),
    (record(agreed_runs=0), "agreed_runs"),
    (record(checked_builds=["test-2"]), "must have a stored value"),
    ({"signature": 0}, "exactly"),
])
def test_game_code_is_checked(tmp_path, bad, message):
    db = make_db(tmp_path, [{"id": 1, "name": "A::B", "kind": "function", "game_code": bad,
                             "signatures": sig("X (byte pattern, cdal request on 2026-01-01)")
                             if message == "source names a mod" else sig("CDAL, from the game's code")}])
    assert any(message in e for e in sourcedb.validate(db))


def test_new_ids_need_game_code(tmp_path):
    n = sourcedb.GAME_CODE_REQUIRED_FROM
    db = make_db(tmp_path, [{"id": n - 1, "name": "A::Old", "kind": "function", "signatures": sig("CDAL")},
                            {"id": n, "name": "A::New", "kind": "function", "signatures": sig("CDAL")}])
    errors = sourcedb.validate(db)
    assert len(errors) == 1 and "A::New" in errors[0] and "needs a game_code record" in errors[0]


def test_new_ids_list_their_tools(tmp_path):
    n = sourcedb.TOOLS_REQUIRED_FROM

    runs = iter(range(100))

    def ids(game_code):
        return make_db(tmp_path / str(next(runs)), [{"id": n, "name": "A::New", "kind": "function", "game_code": game_code,
                                   "signatures": sig("CDAL, from the game's code")}])
    assert any("must list the tools used" in e for e in sourcedb.validate(ids(record())))
    assert any("nonempty list" in e for e in sourcedb.validate(ids(record(tools=[]))))
    assert any("nonempty list" in e for e in sourcedb.validate(ids(record(tools=[" "]))))
    assert sourcedb.validate(ids(record(tools=["ida", "cdal disasm"]))) == []
    assert sourcedb.validate(ids(record(tools=["ghidra"]))) == []
    assert sourcedb.validate(ids(record(tools=["REA", "cdal disasm"]))) == []
    old = make_db(tmp_path / "old", [{"id": n - 1, "name": "A::Old", "kind": "function", "game_code": record(),
                              "signatures": sig("CDAL, from the game's code")}])
    assert sourcedb.validate(old) == []
