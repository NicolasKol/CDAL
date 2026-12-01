# SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
"""Judges one automated BSX lab run (tools/bsx-lab.ps1) from the files it collected.

The run folder holds bsx.log, the self-test logs, CDAL's hooks.log, any crash note and the harness's
run.json. This reads them only; it never starts the game. The verdict is PASS only when the game reached
the world, nothing crashed, every plugin and script loaded, no game event the run asked for stayed off,
`smoke` logged PASS when it ran, and no error line was logged.
"""
from __future__ import annotations

import json
import re
from dataclasses import dataclass, field
from pathlib import Path

LINE = re.compile(r"^(?:(?P<date>\d{4}-\d{2}-\d{2}) )?(?P<time>\d\d:\d\d:\d\d\.\d{3}) (?P<level>debug|info |warn |error) (?:\[(?P<plugin>[^\]]{1,256})\] )?(?P<text>.*)$")
EVENT = re.compile(r"^event (?P<number>\d+) \((?P<name>[A-Z_]+)\) (?:is on|is unavailable: (?P<why>.*)|goes on before plugins load|switched off(?:: (?P<off>.*))?)$")
PLUGIN_ROW = re.compile(r"^(?P<file>[^ ]+\.dll) \((?P<name>[^)]*)\): (?P<state>loaded|off)(?:; (?P<rest>.*))?$")
SCRIPT = re.compile(r"^\[(?P<folder>[A-Za-z0-9_. -]{1,80})\] (?P<text>.*)$")
# smoke checks that need a person: the lab run never equips or unequips anything
SMOKE_BY_HAND = {"equip_applied", "unequip_applied"}


@dataclass
class Result:
    build: str = ""
    bsx: str = ""
    switches: list[str] = field(default_factory=list)
    gate: str = ""
    events: dict[str, dict] = field(default_factory=dict)
    plugins: dict[str, dict] = field(default_factory=dict)
    scripts: dict[str, str] = field(default_factory=dict)
    script_lines: dict[str, list[str]] = field(default_factory=dict)
    errors: list[str] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)
    smoke: str = ""
    crashes: list[str] = field(default_factory=list)
    world: str = ""
    by_hand: list[str] = field(default_factory=list)
    problems: list[str] = field(default_factory=list)

    @property
    def passed(self) -> bool:
        return not self.problems


def read_text(path: Path) -> str:
    data = path.read_bytes()
    if data.startswith(b"\xff\xfe"):
        return data.decode("utf-16")
    return data.decode("utf-8-sig", "replace")  # PowerShell 5.1 writes UTF-8 with a BOM


def parse_bsx_log(text: str, result: Result) -> None:
    for raw in text.splitlines():
        m = LINE.match(raw.rstrip("\r"))
        if not m:
            continue
        level, plugin, msg = m["level"].strip(), m["plugin"] or "", m["text"]
        if level == "error":
            result.errors.append(raw.strip())
        elif level == "warn":
            result.warnings.append(raw.strip())
        if msg.startswith("Startup summary: "):
            s = re.search(r"Startup summary: BSX (\S+), CDAL \S+, game build (.*)$", msg)
            if s:
                result.bsx, result.build = s[1].rstrip(","), s[2]
        elif msg.startswith("Enabled BSX switches:"):
            result.switches = msg.split(":", 1)[1].split()
        elif "is not checked on game build" in msg or "has no database for this game build" in msg \
                or "older than this BSX (no cdal_build_flags)" in msg:
            result.gate = msg
        elif "UncheckedBuild" in msg and level == "warn" and not result.gate:
            result.gate = msg
        e = EVENT.match(msg)
        if e:
            name = e["name"]
            row = result.events.setdefault(name, {"number": int(e["number"]), "state": "", "why": "", "plugins": []})
            if plugin and plugin not in row["plugins"]:
                row["plugins"].append(plugin)
            if "is on" in msg or "goes on before" in msg:
                row["state"] = row["state"] or "on"
            elif "is unavailable" in msg:
                row["state"], row["why"] = "unavailable", e["why"] or ""
            elif "switched off" in msg:
                row["state"], row["why"] = "switched off", e["off"] or ""
        p = PLUGIN_ROW.match(msg) if not plugin else None
        if p:
            result.plugins[p["file"]] = {"name": p["name"], "state": p["state"], "detail": p["rest"] or ""}
        if plugin == "BSX.Lua":
            s = SCRIPT.match(msg)
            if s:
                folder, body = s["folder"], s["text"]
                result.script_lines.setdefault(folder, []).append(body)
                if body == "on" or body.startswith("on ") or body.startswith("on;") or body.startswith("on (") \
                        or body.startswith("off:") or "disabled until reload" in body:
                    result.scripts[folder] = body
                if "smoke: PASS" in body or "smoke: FAIL" in body:
                    result.smoke = body[body.index("smoke: "):]


def judge(run: Path, want_events: list[str] | None = None) -> Result:
    result = Result()
    meta_path = run / "run.json"
    meta = json.loads(read_text(meta_path)) if meta_path.exists() else {}
    result.world = str(meta.get("reached", ""))
    log = run / "bsx.log"
    if not log.exists():
        result.problems.append("no bsx.log: BSX did not load (is BSX.asi next to an ASI loader in bin64?)")
        return result
    parse_bsx_log(read_text(log), result)
    result.crashes = sorted(p.name for p in run.glob("crash*") if p.is_file())
    scripts = list(meta.get("scripts", []))
    plugins = list(meta.get("plugins", []))
    want = list(want_events if want_events is not None else meta.get("events", []))
    if result.world != "world":
        result.problems.append(f"the game did not reach the world (harness: {result.world or 'no run.json'})")
    if result.crashes:
        result.problems.append("crash notes: " + ", ".join(result.crashes))
    if not result.build:
        result.problems.append("bsx.log has no startup summary (BSX.Lua's first FRAME never came, or the game closed early)")
    if result.gate and "UncheckedBuild" not in " ".join(result.switches) and "UncheckedBuild=1 turns them on" in result.gate:
        result.problems.append("BSX kept its game events off: " + result.gate)
    for file, row in result.plugins.items():
        if row["state"] != "loaded":
            result.problems.append(f"plugin {file} is off: {row['detail']}")
    for name in plugins:
        if not any(f.lower() == name.lower() for f in result.plugins):
            result.problems.append(f"plugin {name} is not in the startup summary")
    for folder in scripts:
        state = result.scripts.get(folder, "")
        if not state:
            result.problems.append(f"script {folder} logged no state")
        elif not state.startswith("on") or state.startswith("on (read-only"):
            result.problems.append(f"script {folder}: {state}")
    for name in want:
        row = result.events.get(name)
        if not row:
            result.problems.append(f"event {name}: no plugin turned it on")
        elif row["state"] != "on":
            result.problems.append(f"event {name}: {row['state']}: {row['why']}")
    if "smoke" in scripts and not result.smoke.startswith("smoke: PASS"):
        failed = set(result.smoke[len("smoke: FAIL "):].split(",")) if result.smoke.startswith("smoke: FAIL ") else set()
        if failed and failed <= SMOKE_BY_HAND:
            result.by_hand = sorted(failed)
        else:
            result.problems.append("smoke: " + (result.smoke or "no verdict (the run may have been too short)"))
    for line in result.errors:
        result.problems.append("error line: " + line)
    return result


def markdown(run: Path, r: Result) -> str:
    out = [f"# BSX lab run {run.name}", "",
           f"**Verdict: {'PASS' if r.passed else 'FAIL'}**", "",
           f"- Game build: {r.build or 'unknown'}; BSX {r.bsx or 'unknown'}; reached: {r.world or 'unknown'}",
           f"- Switches: {' '.join(r.switches) or 'none'}",
           f"- Gate: {r.gate or 'open'}", ""]
    if r.problems:
        out += ["## Problems", ""] + [f"- {p}" for p in r.problems] + [""]
    if r.by_hand:
        out += ["## Needs a person", "",
                f"- smoke failed only {', '.join(r.by_hand)}: equipping and unequipping need a person, so these don't fail the run", ""]
    out += ["## Events", "", "| Event | State | Why | Plugins |", "|---|---|---|---|"]
    for name, row in sorted(r.events.items(), key=lambda kv: kv[1]["number"]):
        out.append(f"| {row['number']} {name} | {row['state']} | {row['why']} | {', '.join(row['plugins'])} |")
    out += ["", "## Plugins", "", "| File | Name | State | Detail |", "|---|---|---|---|"]
    for file, row in sorted(r.plugins.items()):
        out.append(f"| {file} | {row['name']} | {row['state']} | {row['detail']} |")
    out += ["", "## Scripts", "", "| Script | State | Last lines |", "|---|---|---|"]
    for folder in sorted(set(r.scripts) | set(r.script_lines)):
        last = "<br>".join(x.replace("|", "\\|") for x in r.script_lines.get(folder, [])[-3:])
        out.append(f"| {folder} | {r.scripts.get(folder, '')} | {last} |")
    if r.warnings:
        out += ["", "## Warnings", ""] + [f"- `{w}`" for w in r.warnings[:60]]
    return "\n".join(out) + "\n"


def command(args) -> int:
    run = Path(args.run)
    r = judge(run, args.event or None)
    text = markdown(run, r)
    (run / "report.md").write_text(text, encoding="utf-8")
    (run / "result.json").write_text(json.dumps({**r.__dict__, "passed": r.passed}, indent=2), encoding="utf-8")
    print(text)
    return 0 if r.passed else 1
