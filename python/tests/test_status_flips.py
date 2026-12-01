"""PF-054: an export that turns mods broken or not updated with no new game build waits for a person."""

from cdal_tools import site


def _data(build, mods):
    return {"latest_game": {"version": build}, "mods": [
        {"key": k, "name": k, "group": "scanned", "builds": {build: {"status": s}},
         "coverage": {"level": lvl}, "lab": lab} for k, s, lvl, lab in mods]}


RAN = {"verdict": "ran", "build": "2.0"}


def test_a_mod_the_lab_ran_to_the_world_that_turns_broken_holds_the_export():
    before = _data("2.0", [("1-A", "ok", "full", RAN), ("2-B", "nopatterns", "nothing", {})])
    after = _data("2.0", [("1-A", "broken", "full", RAN), ("2-B", "nopatterns", "nothing", {})])
    res = site.status_flips(before, after)
    assert [(f["key"], f["was"], f["now"], f["lab_world"]) for f in res["flips"]] == [("1-A", "ok", "broken", True)]
    assert res["hold"]


def test_a_few_flips_without_a_lab_run_pass_and_more_hold():
    old = [(f"{i}-M", "ok", "full", {}) for i in range(10)]
    few = [(f"{i}-M", "outdated" if i < site.FLIP_LIMIT else "ok", "full", {}) for i in range(10)]
    assert not site.status_flips(_data("2.0", old), _data("2.0", few))["hold"]
    many = [(f"{i}-M", "nopatterns", "unfound" if i <= site.FLIP_LIMIT else "full", {}) for i in range(10)]
    res = site.status_flips(_data("2.0", old), _data("2.0", many))
    assert len(res["flips"]) == site.FLIP_LIMIT + 1 and res["hold"]


def test_a_new_game_build_expects_broken_mods():
    before = _data("1.0", [("1-A", "ok", "full", RAN)])
    after = _data("2.0", [("1-A", "broken", "full", RAN)])
    assert site.status_flips(before, after) == {"build": "2.0", "flips": [], "hold": False}


def test_a_mod_already_broken_is_no_flip():
    before = _data("2.0", [("1-A", "broken", "full", RAN)])
    after = _data("2.0", [("1-A", "outdated", "full", RAN)])
    assert site.status_flips(before, after)["flips"] == []
