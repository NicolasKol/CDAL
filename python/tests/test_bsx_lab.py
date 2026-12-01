import json

from cdal_tools import bsx_lab
from cdal_tools.cli import main

GOOD = """20:01:00.000 info  BSX 0.3.2, API 3
20:01:00.001 warn  BSX runs its game events on unchecked game build 1.0.0.3732 ([BSX] UncheckedBuild=1)
20:01:20.000 info  loading BSX.Lua
20:01:20.100 info  [BSX.Lua] event 2 (FRAME) is on
20:01:20.200 info  [bsx_selftest] event 6 (SAVE_LOADED) is on
20:01:20.300 warn  [bsx_selftest] event 12 (WEAPON_SWAP) is unavailable: 1.0.0.3732: not checked
20:01:21.000 info  [BSX.Lua] [smoke] on
20:01:21.100 info  [BSX.Lua] [heal] on (native: safety promises off)
20:01:22.000 info  Startup summary: BSX 0.3.2, CDAL 0.7.8, game build 1.0.0.3732
20:01:22.001 info  Enabled BSX switches: UncheckedBuild=1 WorldReady=1
20:01:22.002 info  BSX.Lua.dll (BSX.Lua): loaded
20:01:22.003 info  bsx_selftest.dll (bsx_selftest): loaded
20:01:22.004 info  Startup summary end
20:02:30.000 info  [BSX.Lua] [smoke] smoke: PASS 12 checks
"""


def write(run, log, **meta):
    run.mkdir(exist_ok=True)
    (run / "bsx.log").write_text(log, encoding="utf-8")
    (run / "run.json").write_text(json.dumps({"reached": "world", "scripts": ["smoke", "heal"],
                                              "plugins": ["BSX.Lua.dll", "bsx_selftest.dll"],
                                              "events": ["FRAME", "SAVE_LOADED"], **meta}))


def test_a_clean_run_passes(tmp_path, capsys):
    write(tmp_path / "run", GOOD)
    assert main(["bsx-lab-report", str(tmp_path / "run")]) == 0
    r = bsx_lab.judge(tmp_path / "run")
    assert r.build == "1.0.0.3732" and r.events["WEAPON_SWAP"]["state"] == "unavailable"
    assert r.scripts == {"smoke": "on", "heal": "on (native: safety promises off)"}
    assert (tmp_path / "run/report.md").read_text().startswith("# BSX lab run run")
    assert "Verdict: PASS" in capsys.readouterr().out


def test_each_failure_is_named(tmp_path):
    bad = (GOOD.replace("[smoke] smoke: PASS 12 checks", "[smoke] smoke: FAIL hp")
           .replace("[heal] on (native: safety promises off)", "[heal] off: native tier not approved in BSX.Lua.dll.ini")
           .replace("bsx_selftest.dll (bsx_selftest): loaded", "bsx_selftest.dll (bsx_selftest): off; needs X")
           + "20:03:00.000 error [BSX.Lua] callback fault\n")
    write(tmp_path / "run", bad, reached="menu", events=["FRAME", "SAVE_LOADED", "WEAPON_SWAP"])
    (tmp_path / "run/crash-1.txt").write_text("x")
    problems = "\n".join(bsx_lab.judge(tmp_path / "run").problems)
    for part in ("did not reach the world", "crash-1.txt", "bsx_selftest.dll is off", "script heal: off",
                 "WEAPON_SWAP: unavailable", "smoke: smoke: FAIL hp", "error line"):
        assert part in problems


def test_closed_gate_and_missing_log(tmp_path):
    gated = GOOD.replace("Enabled BSX switches: UncheckedBuild=1 WorldReady=1", "Enabled BSX switches: WorldReady=1") + \
        "20:01:00.002 warn  BSX is not checked on game build 1.0.0.3732 yet, so its game events stay off; [BSX] UncheckedBuild=1 turns them on for a test session\n"
    write(tmp_path / "a", gated)
    assert any("kept its game events off" in p for p in bsx_lab.judge(tmp_path / "a").problems)
    (tmp_path / "b").mkdir()
    assert "no bsx.log" in bsx_lab.judge(tmp_path / "b").problems[0]


def test_smoke_equip_checks_need_a_person(tmp_path):
    write(tmp_path / "a", GOOD.replace("smoke: PASS 12 checks", "smoke: FAIL equip_applied,unequip_applied"))
    r = bsx_lab.judge(tmp_path / "a")
    assert r.passed and r.by_hand == ["equip_applied", "unequip_applied"]
    assert "## Needs a person" in bsx_lab.markdown(tmp_path / "a", r)
    write(tmp_path / "b", GOOD.replace("smoke: PASS 12 checks", "smoke: FAIL hp,equip_applied"))
    assert any("smoke: FAIL hp,equip_applied" in p for p in bsx_lab.judge(tmp_path / "b").problems)


def test_run_json_with_a_bom(tmp_path):
    write(tmp_path / "run", GOOD)
    meta = (tmp_path / "run/run.json").read_bytes()
    (tmp_path / "run/run.json").write_bytes(b"\xef\xbb\xbf" + meta)
    assert bsx_lab.judge(tmp_path / "run").world == "world"


def test_dated_timestamps_from_buffered_log(tmp_path):
    dated = "\n".join("2026-11-30 " + line for line in GOOD.splitlines()) + "\n"
    write(tmp_path / "dated", dated)
    r = bsx_lab.judge(tmp_path / "dated")
    assert r.passed
    assert r.build == "1.0.0.3732"
    assert "BSX.Lua.dll" in r.plugins
    assert r.scripts == {"smoke": "on", "heal": "on (native: safety promises off)"}
