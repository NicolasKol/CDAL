"""The mod watch's settings and its AI review of new mods (cdal_tools.mod_review), with fake agents."""
import json
import subprocess

import pytest
from pathlib import Path

from cdal_tools import mod_review
from cdal_tools.cli import main

REPO = Path(__file__).resolve().parents[2]
BUILD = "1.0.0.3576"


def test_defaults_are_valid_and_review_is_off():
    s, errors = mod_review.validate({})
    assert not errors
    assert s == mod_review.defaults()
    assert s["scan"]["method"] == "static"  # nothing runs an AI until someone turns it on
    assert s["findings"]["action"] == "report"


def test_validate_rejects_bad_values():
    _, errors = mod_review.validate({"scan": {"method": "magic", "per_run": 0}, "nope": {}, "download": {"x": 1}})
    text = "\n".join(errors)
    assert "scan.method must be one of" in text and "scan.per_run" in text
    assert "unknown section 'nope'" in text and "unknown setting download.x" in text
    _, errors = mod_review.validate({"analyst": {"engine": "codex", "reasoning": "max"}})
    assert any("not a level codex has" in e for e in errors)
    _, errors = mod_review.validate({"analyst": {"model": "gpt 6; rm -rf"}})
    assert errors
    _, errors = mod_review.validate({"download": {"reports": "yes"}})
    assert errors
    _, errors = mod_review.validate({"findings": {"symbols_file": "../x.json"}})
    assert errors


def test_draft_pr_needs_a_claude_review():
    # The maintainer's rule: Codex is report-only; only a Claude review's accepted findings may change CDAL.
    _, errors = mod_review.validate({"findings": {"action": "draft_pr"}, "review": {"engine": "codex"}})
    assert any("draft_pr needs the review agent" in e for e in errors)
    _, errors = mod_review.validate({"findings": {"action": "draft_pr"}, "review": {"enabled": False}})
    assert errors
    s, errors = mod_review.validate({"findings": {"action": "draft_pr"}, "analyst": {"engine": "codex",
                                                                                    "reasoning": "xhigh"}})
    assert not errors and s["analyst"]["engine"] == "codex"


def test_settings_cli_round_trip(tmp_path, capsys):
    f = tmp_path / "s.json"
    assert main(["nexus", "settings", "--file", str(f), "--set", "scan.method=static+ai",
                 "--set", "download.check_every_min=45", "--by", "test"]) == 0
    doc = json.loads(f.read_text(encoding="utf-8"))
    assert doc["scan"]["method"] == "static+ai" and doc["download"]["check_every_min"] == 45
    assert doc["updated_by"] == "test"
    capsys.readouterr()
    assert main(["nexus", "settings", "--file", str(f), "--set", "findings.action=draft_pr",
                 "--set", "review.engine=codex", "--json"]) == 1
    out = json.loads(capsys.readouterr().out)
    assert out["saved"] is False and out["errors"]
    assert json.loads(f.read_text(encoding="utf-8"))["findings"]["action"] == "report"  # unchanged
    new = tmp_path / "new.json"
    new.write_text(json.dumps({"settings": {"analyst": {"engine": "codex", "reasoning": "medium"}}}), encoding="utf-8")
    assert main(["nexus", "settings", "--file", str(f), "--set-file", str(new), "--json"]) == 0
    out = json.loads(capsys.readouterr().out)
    assert out["settings"]["analyst"]["engine"] == "codex" and out["saved"]
    assert out["settings"]["scan"]["method"] == "static"  # --set-file replaces, it doesn't merge
    assert {s["section"] for s in out["schema"]} == {"download", "scan", "analyst", "review", "findings"}


def test_every_setting_is_documented():
    path = REPO / "docs" / "maintainers" / "NEXUS.md"
    if not path.is_file():
        pytest.skip("docs/maintainers/NEXUS.md is only in the work repository")
    guide = path.read_text(encoding="utf-8")
    for sec in mod_review.SCHEMA:
        for f in sec["fields"]:
            assert f"`{sec['section']}.{f['key']}`" in guide, f"{sec['section']}.{f['key']} is not in NEXUS.md"


def _library(tmp_path: Path) -> Path:
    lib = tmp_path / "lib"
    (lib / "scans" / BUILD).mkdir(parents=True)
    scan = {"cdal_request": 1, "mod": "Tailwind", "build": BUILD, "pe_timestamp": "0x1", "size_of_image": "0x2",
            "sites": [
                {"rva": "0x1000", "how": "pattern", "function": "0x1000", "inside": None, "pattern": "48 8B ??",
                 "covered": [], "proposal": {"name": "Unnamed::Sub_1000", "kind": "function", "evidence": "e1",
                                             "signatures": [{"pattern": "48 8B 05", "ops": []}]}},
                {"rva": "0x2000", "how": "pattern", "function": "0x1F00", "inside": None, "pattern": "C3",
                 "covered": [], "proposal": {"name": "Unnamed::Sub_1F00_2000", "kind": "code", "evidence": "e2",
                                             "signatures": []}},
                {"rva": "0x3000", "how": "pattern", "covered": [{"id": 5}], "proposal": None}]}
    (lib / "scans" / BUILD / "101-9.json").write_text(json.dumps(scan), encoding="utf-8")

    def mod(mid, name, downloads, fid, new):
        return {"name": name, "downloads": downloads, "author": "someone", "files": {fid: {
            "status": "downloaded", "version": "1.2", "category": "MAIN",
            "scan": {"build": BUILD, "file": f"scans/{BUILD}/{mid}-{fid}.json", "new": new, "ids": [5]}}}}
    index = {"cdal_nexus": 1, "scanned_build": BUILD, "mods": {
        "101": mod("101", "Tailwind", 500, "9", ["0x1000", "0x2000"]),
        "102": mod("102", "No gaps", 900, "4", []),
    }}
    (lib / "index.json").write_text(json.dumps(index), encoding="utf-8")
    return lib


def test_queue_starts_with_a_baseline(tmp_path):
    lib = _library(tmp_path)
    s = mod_review.defaults()
    data = json.loads((lib / "index.json").read_text(encoding="utf-8"))
    found = mod_review.candidates(data, s)
    assert [c["key"] for c in found] == ["101-9"]  # only mods with addresses CDAL lacks
    state = mod_review.load_state(lib)
    assert mod_review.enqueue(state, found, s) == []  # the first run marks the library as seen
    assert state["items"]["101-9"]["status"] == "seen" and state["baseline"]
    data["mods"]["101"]["files"]["10"] = {**data["mods"]["101"]["files"]["9"]}  # a new version
    assert mod_review.enqueue(state, mod_review.candidates(data, s), s) == ["101-10"]
    assert mod_review.enqueue(state, mod_review.candidates(data, s), s) == []  # never twice
    assert mod_review.enqueue(state, mod_review.candidates(data, s), s, only=[101]) == ["101-9", "101-10"]
    s["scan"]["which"] = "changed"
    assert {c["key"] for c in mod_review.candidates(data, s)} == {"101-9", "101-10", "102-4"}
    s["scan"]["min_downloads"] = 600
    assert {c["key"] for c in mod_review.candidates(data, s)} == {"102-4"}
    fresh = mod_review.load_state(lib)
    s = mod_review.defaults()
    s["scan"]["backlog"] = True
    assert mod_review.enqueue(fresh, mod_review.candidates(data, s), s) == ["101-9", "101-10"]


def test_agent_command_lines_are_read_only(tmp_path):
    argv, stdout = mod_review.agent_argv("codex", "gpt-6.1-terra", "xhigh", tmp_path, tmp_path / "o.md", [])
    assert argv[1:6] == ["exec", "--skip-git-repo-check", "--sandbox", "read-only", "-C"]
    assert ["-m", "gpt-6.1-terra"] == argv[7:9] and "model_reasoning_effort=xhigh" in argv and argv[-1] == "-"
    assert not stdout
    argv, stdout = mod_review.agent_argv("claude", "", "max", tmp_path, tmp_path / "o.md", [tmp_path])
    assert stdout and "--model" not in argv and argv[argv.index("--effort") + 1] == "max"
    assert argv[argv.index("--permission-mode") + 1] == "dontAsk"
    tools = argv[argv.index("--allowedTools") + 1]
    assert "Edit" not in tools and "Write" not in tools and "Bash(python -m cdal_tools:*)" in tools
    argv, _ = mod_review.agent_argv("claude", "", "default", tmp_path, tmp_path / "o.md", [])
    assert "--effort" not in argv


def test_findings_parsing_and_acceptance():
    text = "report\n```json\n{\"bad\": \n```\nmore\n```json\n{\"findings\": [{\"rva\": \"0x1000\", " \
           "\"verdict\": \"request_id\", \"name\": \"A::B\"}, {\"rva\": \"0x2000\", \"verdict\": \"site_pack\"}]}\n```\n"
    doc = mod_review.last_json(text)
    assert doc and len(doc["findings"]) == 2
    assert mod_review.last_json("no json here") is None
    f = doc["findings"]
    assert [x["rva"] for x in mod_review.accepted(f, None)] == ["0x1000"]
    take = mod_review.accepted(f, [{"rva": "0x1000", "accept": True, "name": "World::Tick", "into": "engine.json"},
                                   {"rva": "0x2000", "accept": True}])  # not a request_id: ignored
    assert take == [{"rva": "0x1000", "verdict": "request_id", "name": "World::Tick", "into": "engine.json"}]
    assert mod_review.accepted(f, [{"rva": "0x1000", "accept": False}]) == []


def _fakes(answers: dict, calls: list):
    """A fake agent runner (answers by engine) and a fake shell that records git and gh."""
    def run(argv, stdin=None, stdout=None, stderr=None, cwd=None, env=None, timeout=None):
        engine = "codex" if argv[1] == "exec" else "claude"
        prompt = stdin.read().decode("utf-8")
        calls.append((engine, prompt))
        text = answers[engine].pop(0)
        if engine == "codex":
            Path(argv[argv.index("-o") + 1]).write_text(text, encoding="utf-8")
            return subprocess.CompletedProcess(argv, 0, None, None)
        return subprocess.CompletedProcess(argv, 0, text.encode("utf-8"), None)

    def shell(argv, cwd, env=None):
        calls.append(("sh", " ".join(argv)))
        if argv[:2] == ["git", "-C"] and argv[3:5] == ["worktree", "add"]:
            (Path(argv[-2]) / "db" / "symbols").mkdir(parents=True, exist_ok=True)
            (Path(argv[-2]) / "db" / "symbols" / "engine.json").write_text("{}", encoding="utf-8")
        if argv[:2] == ["git", "-C"] and argv[3:5] == ["worktree", "remove"]:
            import shutil
            shutil.rmtree(argv[-1], ignore_errors=True)
        return subprocess.CompletedProcess(argv, 0, "https://github.com/cdal-dev/CDAL/issues/7\n", None)
    return run, shell


FINDINGS = "Two addresses.\n```json\n" + json.dumps({"findings": [
    {"rva": "0x1000", "verdict": "request_id", "name": "Wind::Update", "kind": "function", "description": "d"},
    {"rva": "0x2000", "verdict": "site_pack", "reason": "only this mod"}]}) + "\n```\n"
REVIEW = "Checked.\n```json\n" + json.dumps({"summary": "ok", "reviews": [
    {"rva": "0x1000", "accept": True, "name": "WindSystem::Update", "description": "Ticks the wind."}]}) + "\n```\n"


def test_review_runs_both_agents_and_opens_an_issue(tmp_path):
    lib = _library(tmp_path)
    repo = tmp_path / "repo"
    repo.mkdir()
    s = mod_review.defaults()
    s["scan"]["method"] = "static+ai"
    s["scan"]["backlog"] = True
    s["analyst"].update(engine="codex", reasoning="medium")
    s["findings"]["action"] = "issue"
    calls: list = []
    run, shell = _fakes({"codex": [FINDINGS], "claude": [REVIEW]}, calls)
    done = mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell)
    assert [d["status"] for d in done] == ["done"], done
    d = done[0]
    assert d["findings"] == 2 and d["accepted"] == 1 and "issues/7" in d["result"]
    folder = lib / d["folder"]
    review = (folder / "REVIEW.md").read_text(encoding="utf-8")
    assert "WindSystem::Update" in review and "Ticks the wind." in review and "Analyst: codex" in review
    engines = [c[0] for c in calls if c[0] != "sh"]
    assert engines == ["codex", "claude"]
    analyst_prompt, review_prompt = (c[1] for c in calls if c[0] != "sh")
    assert "0x1000" in analyst_prompt and "0x3000" not in analyst_prompt  # covered sites aren't asked about
    assert "read-only" in analyst_prompt and "Wind::Update" in review_prompt and "engine.json" in review_prompt
    gh = [c[1] for c in calls if c[0] == "sh" and c[1].startswith("gh issue create")]
    assert len(gh) == 1 and "--label mod-gaps" in gh[0]
    assert not (repo / ".work" / "worktrees" / "mod-review-101-9").exists()  # removed afterwards
    state = mod_review.load_state(lib)
    assert state["items"]["101-9"]["status"] == "done"
    assert mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell) == []  # nothing left
    listed = mod_review.listing(lib)
    assert listed["items"][0]["key"] == "101-9" and listed["counts"]["done"] == 1


def test_review_failures_and_opt_out(tmp_path):
    lib = _library(tmp_path)
    repo = tmp_path / "repo"
    repo.mkdir()
    s = mod_review.defaults()
    s["scan"].update(method="static+ai", backlog=True)
    s["review"]["enabled"] = False
    calls: list = []
    run, shell = _fakes({"claude": ["I found nothing worth an ID."]}, calls)
    done = mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell)
    assert done[0]["status"] == "failed" and "no findings JSON" in done[0]["error"]
    # An opted-out author gets the report and nothing on GitHub, whatever the action.
    s["findings"]["action"] = "issue"
    run, shell = _fakes({"claude": [FINDINGS]}, calls)
    done = mod_review.run_reviews(lib, repo, None, s, only=[101], run=run, shell=shell, opt_out=lambda c: True)
    assert done[0]["status"] == "done" and "opted out" in done[0]["result"]
    assert not any(c[0] == "sh" and c[1].startswith("gh ") for c in calls)


def test_review_cli_respects_the_switch(tmp_path, capsys, monkeypatch):
    lib = _library(tmp_path)
    monkeypatch.setenv("CDAL_MOD_WATCH_SETTINGS", str(tmp_path / "none.json"))
    assert main(["nexus", "review", str(lib)]) == 0
    assert "The AI review is off" in capsys.readouterr().out
    assert main(["nexus", "review", str(lib), "--list", "--json"]) == 0
    assert json.loads(capsys.readouterr().out)["items"] == []
    assert main(["nexus", "review", str(tmp_path / "nolib")]) == 1


def test_filtered_request_keeps_only_accepted_sites():
    scan = {"cdal_request": 1, "sites": [{"rva": "0x10", "proposal": {"name": "Unnamed::A", "kind": "code"}},
                                         {"rva": "0x20", "proposal": {"name": "Unnamed::B", "kind": "code"}},
                                         {"rva": "0x30", "proposal": None}]}
    req = mod_review.filtered_request(scan, [{"rva": "0x20", "kind": "function", "description": " New. "}])
    assert [s["rva"] for s in req["sites"]] == ["0x20"]
    assert req["sites"][0]["proposal"] == {"name": "Unnamed::B", "kind": "function", "description": "New."}
    assert scan["sites"][1]["proposal"]["kind"] == "code"  # the scan itself is untouched


def test_agent_programs_are_found_outside_path(tmp_path, monkeypatch):
    monkeypatch.setattr(mod_review.shutil, "which", lambda name: None)
    monkeypatch.setattr(mod_review.Path, "home", classmethod(lambda cls: tmp_path))
    monkeypatch.delenv("CDAL_CODEX", raising=False)
    monkeypatch.delenv("CDAL_CLAUDE", raising=False)
    monkeypatch.delenv("APPDATA", raising=False)  # not this PC's Claude desktop app
    s = mod_review.defaults()
    s["analyst"]["engine"] = "codex"
    assert mod_review.find_program("codex") is None
    missing = mod_review.missing_programs(s)
    assert len(missing) == 2 and "CDAL_CODEX" in missing[0] and "CDAL_CLAUDE" in missing[1]
    # Claude Code's native installer; Codex from CDAL_CODEX.
    exe = mod_review._known_places("claude")[0]
    exe.parent.mkdir(parents=True)
    exe.write_bytes(b"")
    assert mod_review.find_program("claude") == str(exe)
    assert len(mod_review.missing_programs(s)) == 1
    monkeypatch.setenv("CDAL_CODEX", "C:/tools/codex.exe")
    assert mod_review.program("codex") == "C:/tools/codex.exe" and mod_review.missing_programs(s) == []
    # Never the Codex app's ~/.codex/.sandbox-bin copy: it can't run commands.
    assert not any(".sandbox-bin" in str(x) for x in mod_review._known_places("codex"))

def test_claude_is_found_in_the_desktop_app_newest_version_first(tmp_path):
    """Without the native installer, the copy the Claude desktop app keeps under %APPDATA%: newest version first."""
    for v in ("2.1.9", "2.1.325", "2.1.40"):
        exe = tmp_path / "Claude" / "claude-code" / v / "abc123" / "claude.exe"
        exe.parent.mkdir(parents=True)
        exe.write_bytes(b"")
    found = [p.relative_to(tmp_path).parts[2] for p in mod_review.desktop_app_claude(tmp_path)]
    assert found == ["2.1.325", "2.1.40", "2.1.9"]
    assert mod_review.desktop_app_claude(tmp_path / "missing") == []


def test_review_cli_stops_before_the_queue_without_an_agent(tmp_path, capsys, monkeypatch):
    lib = _library(tmp_path)
    f = tmp_path / "s.json"
    monkeypatch.setenv("CDAL_MOD_WATCH_SETTINGS", str(f))
    monkeypatch.setattr(mod_review, "find_program", lambda engine: None)
    assert main(["nexus", "settings", "--set", "scan.method=static+ai", "--set", "scan.backlog=true"]) == 0
    capsys.readouterr()
    assert main(["nexus", "review", str(lib)]) == 1
    err = capsys.readouterr().err
    assert "claude is not installed here" in err and "queue is unchanged" in err
    assert mod_review.load_state(lib)["items"] == {}


def test_failed_reviews_can_be_retried_and_empty_ones_skip_the_agents(tmp_path):
    lib = _library(tmp_path)
    repo = tmp_path / "repo"
    repo.mkdir()
    s = mod_review.defaults()
    s["scan"].update(method="static+ai", backlog=True)
    s["review"]["enabled"] = False
    calls: list = []
    run, shell = _fakes({"claude": ["no JSON here"]}, calls)
    assert mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell)[0]["status"] == "failed"
    assert mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell) == []  # failed stays failed
    run, shell = _fakes({"claude": [FINDINGS]}, calls)
    done = mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell, retry_failed=True)
    assert [d["status"] for d in done] == ["done"] and "no JSON" not in json.dumps(done[0].get("error", ""))
    # "changed" also queues files without an address CDAL lacks; those finish without an agent.
    s["scan"]["which"] = "changed"
    (lib / "scans" / BUILD / "102-4.json").write_text(json.dumps({"sites": [{"rva": "0x3000", "id": 5}]}),
                                                       encoding="utf-8")
    calls.clear()
    assert mod_review.run_reviews(lib, repo, None, s, only=[102], run=run, shell=shell) == []
    item = mod_review.load_state(lib)["items"]["102-4"]
    assert item["status"] == "done" and item["result"] == "no addresses without an ID"
    assert not [c for c in calls if c[0] != "sh"]
    # Such files don't use up a run's reviews: a queue of many of them still reaches the next real one.
    state = mod_review.load_state(lib)
    for i in range(5):
        state["items"][f"9{i}-1"] = {**item, "key": f"9{i}-1", "status": "queued", "queued": "2000-01-01T00:00:0{i}Z"}
    state["items"]["101-9"].update(status="queued", queued="2001-01-01T00:00:00Z")
    mod_review.save_state(lib, state)
    s["scan"]["per_run"] = 1
    run, shell = _fakes({"claude": [FINDINGS]}, calls)
    done = mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell)
    assert [d["key"] for d in done] == ["101-9"]
    items = mod_review.load_state(lib)["items"]
    # The made-up files aren't in the library, so they are skipped as no longer current; the real ones are done.
    assert all(v["status"] == "skipped" for k, v in items.items() if k.startswith("9"))
    assert all(v["status"] == "done" for k, v in items.items() if not k.startswith("9"))


def test_an_agent_whose_tools_did_not_start_fails_and_unsure_opens_no_issue(tmp_path):
    lib = _library(tmp_path)
    repo = tmp_path / "repo"
    repo.mkdir()
    s = mod_review.defaults()
    s["scan"].update(method="static+ai", backlog=True)
    s["analyst"]["engine"] = "codex"
    s["review"]["enabled"] = False
    s["findings"]["action"] = "issue"
    calls: list = []
    run, shell = _fakes({"codex": [FINDINGS]}, calls)

    def broken(argv, stdin=None, stdout=None, stderr=None, **kw):
        stderr.write(b"2026-11-10T21:11:47.120Z ERROR codex_core::tools::router: error=failed to spawn code-mode "
                     b"host C:\\x\\codex-code-mode-host.exe: not found\n")
        return run(argv, stdin=stdin, stdout=stdout, stderr=stderr, **kw)

    done = mod_review.run_reviews(lib, repo, None, s, run=broken, shell=shell)
    assert done[0]["status"] == "failed" and "tools didn't start" in done[0]["error"]
    assert not any(c[0] == "sh" and c[1].startswith("gh ") for c in calls)
    # Only "unsure" findings: the report, no issue.
    unsure = "x\n```json\n" + json.dumps({"findings": [{"rva": "0x1000", "verdict": "unsure"}]}) + "\n```\n"
    run, shell = _fakes({"codex": [unsure]}, calls)
    done = mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell, retry_failed=True)
    assert done[0]["status"] == "done" and "no new ID to request" in done[0]["result"]
    assert "0 real gaps, 0 already covered, 0 not hookable, 1 unsure (need a human look)" in done[0]["result"]
    assert done[0]["verdicts"]["unsure"] == 1
    assert not any(c[0] == "sh" and c[1].startswith("gh ") for c in calls)
    assert "computer-use" in mod_review.RULES


def test_tool_failure_check_only_matches_the_programs_own_lines():
    assert mod_review.tools_broken("ERROR codex_core::tools::router: error=failed to spawn code-mode host x")
    assert mod_review.tools_broken("\x1b[2m2026-11-10T21:11:47Z\x1b[0m \x1b[33mWARN\x1b[0m codex_core::codex: "
                                   "Code Mode is unavailable: host missing")
    # What the agent read or printed (these docs, its own commands) never counts.
    doc = ("exec\nGet-Content docs/maintainers/NEXUS.md\n succeeded in 20ms:\n"
           "its tools didn't start so it could read nothing (its log says `failed to spawn`)\n"
           "command runner failed to start\nERROR: failed to spawn\n")
    assert mod_review.tools_broken(doc) == ""


def test_prompt_commands_match_the_tools(tmp_path, capsys):
    item = {"name": "M", "mod": 1, "file": "2", "version": "1", "author": "a", "url": "u", "downloads": 3,
            "build": BUILD}
    exe = tmp_path / "CrimsonDesert.exe"
    text = mod_review._context(item, [], REPO, exe, tmp_path / "scan.json", 0)
    assert "--image" not in text and "--id" not in text
    lines = [ln.strip() for ln in text.splitlines() if ln.strip().startswith("python -m cdal_tools")]
    assert len(lines) == 4
    for line in lines:
        argv = [a.strip('"') for a in line.split("(")[0].split()[3:]]
        argv = [{"<text>": "Wind", "<rva>": "0x1000"}.get(a, a) for a in argv]
        try:
            main(argv)  # the exe doesn't exist: a plain error is fine, an argparse usage error is not
        except SystemExit as e:
            assert e.code != 2, (line, capsys.readouterr().err)
        except OSError:
            pass


def test_answer_files_never_clash_with_the_summary_on_windows(tmp_path):
    lib = _library(tmp_path)
    repo = tmp_path / "repo"
    repo.mkdir()
    s = mod_review.defaults()
    s["scan"].update(method="static+ai", backlog=True)
    run, shell = _fakes({"claude": [FINDINGS, REVIEW]}, [])
    done = mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell)
    names = [p.name.lower() for p in (lib / done[0]["folder"]).iterdir()]
    assert "review.md" in names and "reviewer.md" in names and len(names) == len(set(names))


def test_breakdown_says_per_address_whether_it_is_a_real_gap():
    findings = [
        {"rva": "0x10", "verdict": "request_id", "name": "A::f", "reason": "shared hook site"},
        {"rva": "0x20", "verdict": "request_id", "name": "B::g", "reason": "looked shared"},
        {"rva": "0x30", "verdict": "site_pack", "reason": "only this mod's UI"},
        {"rva": "0x40", "verdict": "exists", "existing_id": 319, "name": "ReadLockScope::Acquire",
         "reason": "the pattern lands on ID 319"},
        {"rva": "0x50", "verdict": "exists", "existing_id": 40, "reason": "inside ID 40"},
        {"rva": "0x60", "verdict": "not_hookable", "reason": "lands in padding"},
        {"rva": "0x70", "verdict": "unsure", "reason": "needs a trace of who calls it"},
        {"rva": "0x80", "verdict": "made_up"},
    ]
    reviews = [{"rva": "0x10", "accept": True}, {"rva": "0x20", "accept": False, "note": "inside ID 12"}]
    b = mod_review.breakdown(findings, reviews, [findings[0]])
    assert b["counts"] == {"accepted": 1, "site_pack": 1, "rejected": 1, "covered": 2, "not_hookable": 1,
                           "unsure": 2}
    assert mod_review.breakdown_line(b) == (
        "3 real gaps (1 accepted as new IDs, 1 site pack only, 1 rejected by the review), 2 already covered "
        "(IDs 40, 319), 1 not hookable, 2 unsure (need a human look)")
    rows = {r["rva"]: r for r in b["rows"]}
    assert rows["0x20"]["what"] == "proposed as a new ID, rejected by the review agent"
    assert rows["0x20"]["review"] == "inside ID 12"
    assert rows["0x40"]["id"] == "ID 319 ReadLockScope::Acquire"
    assert rows["0x80"]["verdict"] == "unsure", "an unknown verdict counts as unsure"
    item = {"name": "M", "version": "1", "url": "u", "author": "a", "mod": 1, "file": 2, "downloads": 3,
            "build": "b", "new": 8, "ids": 0}
    md = mod_review.summary_markdown(item, mod_review.defaults(), findings, "report", {"reviews": reviews}, "rev",
                                     [findings[0]], "done")
    assert "- **3 real gaps" in md and "## Every address" in md
    assert "| 0x60 | not hookable |  | lands in padding |  |" in md


def test_a_changed_worktree_stops_the_draft_pull_request(tmp_path):
    wt = tmp_path / "wt"
    wt.mkdir()
    git = ["git", "-C", str(wt), "-c", "user.name=t", "-c", "user.email=t@example.invalid"]
    subprocess.run(["git", "init", "-q", str(wt)], check=True)
    (wt / "a.txt").write_text("a", encoding="utf-8")
    subprocess.run(git + ["add", "a.txt"], check=True)
    subprocess.run(git + ["commit", "-qm", "a"], check=True)
    head = mod_review.sh(["git", "-C", str(wt), "rev-parse", "--short", "HEAD"], wt).stdout.strip()
    mod_review.check_untouched(wt, head, mod_review.sh)  # clean: no error
    (wt / "db.json").write_text("{}", encoding="utf-8")  # what an agent's `cdal_tools gen` or `-o` could leave
    with pytest.raises(RuntimeError, match="an agent changed the review's worktree"):
        mod_review.check_untouched(wt, head, mod_review.sh)
    (wt / "db.json").unlink()
    (wt / "a.txt").write_text("b", encoding="utf-8")
    with pytest.raises(RuntimeError, match="a.txt"):
        mod_review.check_untouched(wt, head, mod_review.sh)


@pytest.mark.parametrize("url,slug", [
    ("https://github.com/cdal-dev/CDAL-dev.git", "cdal-dev/CDAL-dev"),
    ("https://github.com/cdal-dev/CDAL", "cdal-dev/CDAL"),
    ("git@github.com:Someone/Fork.git", "Someone/Fork"),
    ("/some/local/path", "cdal-dev/CDAL"),
])
def test_the_work_repository_is_the_clones_origin(tmp_path, url, slug):
    subprocess.run(["git", "init", "-q", str(tmp_path)], check=True)
    subprocess.run(["git", "-C", str(tmp_path), "remote", "add", "origin", url], check=True)
    assert mod_review.origin_slug(tmp_path) == slug


def test_without_an_origin_the_default_repository_is_used(tmp_path):
    subprocess.run(["git", "init", "-q", str(tmp_path)], check=True)
    assert mod_review.origin_slug(tmp_path) == "cdal-dev/CDAL"


def _ai_settings(**findings):
    s = mod_review.defaults()
    s["scan"].update(method="static+ai", backlog=True)
    s["review"]["enabled"] = False
    s["findings"].update(findings)
    return s


def _second_file(lib: Path, fid: str, extra_site: bool) -> None:
    """Adds another current file to mod 101: the same code, or one with one more address."""
    index = json.loads((lib / "index.json").read_text(encoding="utf-8"))
    scan = json.loads((lib / "scans" / BUILD / "101-9.json").read_text(encoding="utf-8"))
    new = ["0x1000", "0x2000"]
    if extra_site:
        scan["sites"].append({"rva": "0x4000", "how": "pattern", "covered": [],
                              "proposal": {"name": "Unnamed::Sub_4000", "kind": "function", "evidence": "e4",
                                           "signatures": []}})
        new.append("0x4000")
    (lib / "scans" / BUILD / f"101-{fid}.json").write_text(json.dumps(scan), encoding="utf-8")
    files = index["mods"]["101"]["files"]
    files[fid] = {**files["9"], "scan": {**files["9"]["scan"], "file": f"scans/{BUILD}/101-{fid}.json", "new": new}}
    (lib / "index.json").write_text(json.dumps(index), encoding="utf-8")


def test_a_second_review_run_stops_at_once_and_a_stopped_one_is_queued_again(tmp_path):
    from cdal_tools.nexus import library_lock
    lib = _library(tmp_path)
    repo = tmp_path / "repo"
    repo.mkdir()
    s = _ai_settings()
    calls: list = []
    run, shell = _fakes({"claude": [FINDINGS]}, calls)
    with library_lock(lib, wait_s=0, kind="mod-review"):
        assert mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell) == []
    assert not [c for c in calls if c[0] != "sh"]
    # A run that was stopped during a review left it "running": the next run queues it again and reviews it.
    state = mod_review.load_state(lib)
    state["baseline"] = "2000-01-01T00:00:00Z"
    state["items"]["101-9"] = {**mod_review.candidates(json.loads((lib / "index.json").read_text()), s)[0],
                               "status": "running", "queued": "2000-01-01T00:00:00Z", "started": "x"}
    mod_review.save_state(lib, state)
    done = mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell)
    assert [d["status"] for d in done] == ["done"]


def test_a_used_up_allowance_keeps_the_file_queued_and_stops_the_run(tmp_path):
    lib = _library(tmp_path)
    _second_file(lib, "10", extra_site=True)
    repo = tmp_path / "repo"
    repo.mkdir()
    s = _ai_settings()
    s["analyst"]["engine"] = "codex"
    tries = []

    def limited(argv, stdin=None, stdout=None, stderr=None, cwd=None, env=None, timeout=None):
        tries.append(argv)
        stderr.write(b"ERROR: You've hit your usage limit. Try again at Nov 16th, 2026 5:48 PM.\n")
        return subprocess.CompletedProcess(argv, 1, None, None)
    _, shell = _fakes({}, [])
    assert mod_review.run_reviews(lib, repo, None, s, run=limited, shell=shell) == []
    assert len(tries) == 1  # the second file isn't tried: it would fail the same way
    items = mod_review.load_state(lib)["items"]
    assert {v["status"] for v in items.values()} == {"queued"}
    assert sum("allowance" in v.get("deferred", "") for v in items.values()) == 1
    # A review that failed that way before reviews waited for it is queued again by itself.
    state = mod_review.load_state(lib)
    first = next(k for k, v in state["items"].items() if v.get("deferred"))
    state["items"][first].update(status="failed", error="the analyst (codex) failed: exit 1")
    mod_review.save_state(lib, state)
    run, shell = _fakes({"codex": [FINDINGS, FINDINGS]}, [])
    done = mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell)
    assert [d["status"] for d in done] == ["done"]
    # 101-9's addresses are all in 101-10's, so whichever came second needed no agents.
    assert {v["status"] for v in mod_review.load_state(lib)["items"].values()} == {"done"}


def test_another_upload_of_the_same_code_is_not_reviewed_again(tmp_path):
    lib = _library(tmp_path)
    _second_file(lib, "10", extra_site=False)
    repo = tmp_path / "repo"
    repo.mkdir()
    calls: list = []
    run, shell = _fakes({"claude": [FINDINGS]}, calls)
    done = mod_review.run_reviews(lib, repo, None, _ai_settings(), run=run, shell=shell)
    assert len(done) == 1 and len([c for c in calls if c[0] != "sh"]) == 1
    items = mod_review.load_state(lib)["items"]
    other = next(v for k, v in items.items() if k != done[0]["key"])
    assert other["status"] == "done" and other["same_as"] == done[0]["key"]
    assert other["result"].startswith("same addresses as Tailwind")


def test_a_file_that_is_no_longer_current_is_skipped(tmp_path):
    lib = _library(tmp_path)
    repo = tmp_path / "repo"
    repo.mkdir()
    s = _ai_settings()
    _, shell = _fakes({}, [])
    assert mod_review.run_reviews(lib, repo, None, s, queue_only=True, shell=shell) == []
    index = json.loads((lib / "index.json").read_text(encoding="utf-8"))
    index["mods"]["101"]["files"]["9"]["scan"]["new"] = []  # new IDs cover it now (or a newer upload replaced it)
    (lib / "index.json").write_text(json.dumps(index), encoding="utf-8")
    calls: list = []
    run, shell = _fakes({}, calls)
    assert mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell) == []
    assert mod_review.load_state(lib)["items"]["101-9"]["status"] == "skipped"
    assert not [c for c in calls if c[0] != "sh"]


def test_one_issue_per_mod_and_long_reviews_fit_github(tmp_path):
    lib = _library(tmp_path)
    _second_file(lib, "10", extra_site=True)
    repo = tmp_path / "repo"
    repo.mkdir()
    s = _ai_settings(action="issue")
    s["scan"]["per_run"] = 1
    calls: list = []
    run, base = _fakes({"claude": [FINDINGS, FINDINGS]}, calls)

    def shell(argv, cwd, env=None):
        r = base(argv, cwd, env)
        if argv[:3] == ["gh", "issue", "view"]:
            return subprocess.CompletedProcess(argv, 0, "OPEN\n", None)
        return r
    first = mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell)
    assert "issues/7" in first[0]["result"]
    second = mod_review.run_reviews(lib, repo, None, s, run=run, shell=shell)
    assert "added as a comment" in second[0]["result"]
    gh = [c[1] for c in calls if c[0] == "sh" and c[1].startswith("gh issue")]
    assert len([g for g in gh if g.startswith("gh issue create")]) == 1
    assert len([g for g in gh if g.startswith("gh issue comment https://github.com/cdal-dev/CDAL/issues/7")]) == 1
    # A review longer than GitHub takes is cut for the issue; REVIEW.md keeps all of it.
    folder = lib / second[0]["folder"]
    (folder / "REVIEW.md").write_text("line\n" * 20_000, encoding="utf-8")
    body = mod_review.issue_body(folder)
    assert body.name == "issue-body.md" and len(body.read_text(encoding="utf-8")) < 65_536
    assert len((folder / "REVIEW.md").read_text(encoding="utf-8")) == 100_000
