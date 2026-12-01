"""The mod watch's review of new mods: its settings, and an optional AI review of the addresses a newly
downloaded mod uses that CDAL has no ID for yet (docs/maintainers/NEXUS.md, "Reviewing new mods").

The settings file (`%LOCALAPPDATA%\\CDAL\\mod-watch-settings.json`) holds everything about how the mod watch
works: how often it checks Nexus and what it downloads, how it scans, which AI looks at the gaps (Claude
Code or Codex, model and reasoning level), a second review agent, and what happens with the findings. The
Command Center edits it (Mods > Settings and AI review); `cdal nexus settings` shows and changes it from a terminal.

A review never lets an AI change CDAL. The first agent (the analyst) and the review agent both run
read-only and answer with a report that ends in a JSON block. With "draft pull request", this script, not
an AI, adds the findings the Claude review agent accepted (`request-import`), regenerates the headers and
docs, adds a CHANGELOG line, checks `validate --check-generated` and opens a draft pull request. Codex can
be the analyst or the review agent but never the one whose verdict changes files.
"""
from __future__ import annotations

import json
import os
import re
import shutil
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path
from typing import Callable

from . import safefile

SETTINGS_FORMAT = 1
STATE_FORMAT = 1
ENGINES = ("claude", "codex")
# What each command line accepts; "default" passes nothing and leaves the program's own default.
REASONING = {"claude": ("default", "low", "medium", "high", "xhigh", "max"),
             "codex": ("default", "low", "medium", "high", "xhigh")}
MODEL_RE = re.compile(r"^[A-Za-z0-9._:\[\]-]{0,64}$")
AUTHOR_RE = re.compile(r"^[^\s,;\"'`$|&<>]{1,64}$")

# The settings, by section, with what the Command Center shows. Kinds: bool, int (min..max), choice, model,
# text. Every key here is documented in docs/maintainers/NEXUS.md (a test checks it).
SCHEMA: list[dict] = [
    {"section": "download", "title": "Downloading",
     "help": "How the mod watch checks Nexus and what it downloads. Lean mode and skipped authors stay library "
             "settings (nexus-mods.ps1 -Lean, -SkipAuthor).",
     "fields": [
         {"key": "check_every_min", "kind": "int", "default": 30, "min": 10, "max": 1440,
          "label": "Check Nexus every (minutes)",
          "help": "The AI review, when it is on, runs right after each check. The scheduled task runs every 30 "
                  "minutes and checks when this interval is up; for an interval under 30, reinstall the mod watch "
                  "on Services after saving."},
         {"key": "max_mods", "kind": "int", "default": 0, "min": 0, "max": 500,
          "label": "Mods read per check (0: every changed mod)"},
         {"key": "max_size_mb", "kind": "int", "default": 0, "min": 0, "max": 20000,
          "label": "Largest file to download, MB (0: no limit)",
          "help": "Bigger files wait in the index as not downloaded yet."},
         {"key": "top_after_patch", "kind": "int", "default": 60, "min": 0, "max": 2000,
          "label": "After a game patch, rescan this many most-downloaded mods first"},
         {"key": "reports", "kind": "bool", "default": True, "label": "Scan the mods members report on Discord"},
         {"key": "list_every_min", "kind": "int", "default": 180, "min": 0, "max": 10080,
          "label": "Update the Nexus mod list pull request every (minutes, 0: never)"},
         {"key": "auto_merge_list", "kind": "bool", "default": True,
          "label": "Let the Nexus mod list pull request merge itself once CI passes"},
     ]},
    {"section": "scan", "title": "Scanning",
     "help": "Every downloaded file gets the static scan: its byte patterns against the installed game and "
             "CDAL's IDs. The AI review then looks at the addresses CDAL has no ID for.",
     "fields": [
         {"key": "method", "kind": "choice", "default": "static", "choices": ["static", "static+ai"],
          "labels": {"static": "Static scan only", "static+ai": "Static scan, then an AI review of the gaps"},
          "label": "Scan method"},
         {"key": "which", "kind": "choice", "default": "new_addresses", "choices": ["new_addresses", "changed"],
          "labels": {"new_addresses": "Mods with addresses CDAL has no ID for",
                     "changed": "Every new or updated mod with code"},
          "label": "Which mods the AI reviews"},
         {"key": "backlog", "kind": "bool", "default": False,
          "label": "Also review mods that were in the library before the AI review was turned on",
          "help": "Off: only files downloaded after that. On: the whole library, a few per run."},
         {"key": "min_downloads", "kind": "int", "default": 0, "min": 0, "max": 10_000_000,
          "label": "Only mods with at least this many downloads"},
         {"key": "per_run", "kind": "int", "default": 2, "min": 1, "max": 20,
          "label": "Reviews after each Nexus check", "help": "The rest wait in the queue for the next check."},
         {"key": "max_addresses", "kind": "int", "default": 60, "min": 1, "max": 500,
          "label": "Most addresses one review looks at"},
     ]},
    {"section": "analyst", "title": "AI that reviews the gaps",
     "help": "Runs read-only in a fresh worktree of origin/main and answers with a report. It changes nothing.",
     "fields": [
         {"key": "engine", "kind": "choice", "default": "claude", "choices": list(ENGINES),
          "labels": {"claude": "Claude Code (claude -p)", "codex": "ChatGPT Codex (codex exec)"}, "label": "Agent"},
         {"key": "model", "kind": "model", "default": "", "label": "Model (empty: the program's default)"},
         {"key": "reasoning", "kind": "choice", "default": "high", "choices": list(REASONING["claude"]),
          "label": "Reasoning level", "help": "Codex has no max."},
         {"key": "timeout_min", "kind": "int", "default": 60, "min": 5, "max": 480, "label": "Time limit (minutes)"},
     ]},
    {"section": "review", "title": "Review agent",
     "help": "A second agent checks the first one's findings against the scan and CDAL's database, read-only. "
             "Draft pull requests need it on and set to Claude.",
     "fields": [
         {"key": "enabled", "kind": "bool", "default": True, "label": "Review the findings with a second agent"},
         {"key": "engine", "kind": "choice", "default": "claude", "choices": list(ENGINES),
          "labels": {"claude": "Claude Code (claude -p)", "codex": "ChatGPT Codex (codex exec)"}, "label": "Agent"},
         {"key": "model", "kind": "model", "default": "", "label": "Model (empty: the program's default)"},
         {"key": "reasoning", "kind": "choice", "default": "high", "choices": list(REASONING["claude"]),
          "label": "Reasoning level", "help": "Codex has no max."},
         {"key": "timeout_min", "kind": "int", "default": 60, "min": 5, "max": 480, "label": "Time limit (minutes)"},
     ]},
    {"section": "findings", "title": "What to do with the findings",
     "help": "The report is always written. Mods whose author opted out (db/compat-opt-out.json) only ever get "
             "the report.",
     "fields": [
         {"key": "action", "kind": "choice", "default": "report", "choices": ["report", "issue", "draft_pr"],
          "labels": {"report": "Report only (library and Command Center)",
                     "issue": "Report, and a GitHub issue labelled mod-gaps",
                     "draft_pr": "Report, and a draft pull request with the accepted IDs"},
          "label": "Action"},
         {"key": "symbols_file", "kind": "text", "default": "requests.json",
          "label": "db/symbols file for new IDs when the review names none",
          "help": "A file name such as requests.json; the review agent may pick an existing area file instead."},
     ]},
]


def defaults() -> dict:
    return {s["section"]: {f["key"]: f["default"] for f in s["fields"]} for s in SCHEMA}


def _now() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def state_dir() -> Path:
    """%LOCALAPPDATA%\\CDAL on Windows (where the mod watch keeps its state); ~/.local/share/cdal elsewhere."""
    if os.environ.get("CDAL_STATE_DIR"):
        return Path(os.environ["CDAL_STATE_DIR"])
    if os.name == "nt" and os.environ.get("LOCALAPPDATA"):
        return Path(os.environ["LOCALAPPDATA"]) / "CDAL"
    base = os.environ.get("XDG_DATA_HOME") or str(Path.home() / ".local" / "share")
    return Path(base) / "cdal"


def settings_path() -> Path:
    return Path(os.environ.get("CDAL_MOD_WATCH_SETTINGS") or state_dir() / "mod-watch-settings.json")


def default_library() -> Path | None:
    """The library nexus-mods.ps1 remembers (%LOCALAPPDATA%\\CDAL\\nexus-mods.json)."""
    p = state_dir() / "nexus-mods.json"
    try:
        lib = json.loads(p.read_text(encoding="utf-8-sig")).get("library")
    except (OSError, ValueError, AttributeError):
        return None
    return Path(lib) if lib else None


def validate(raw: dict) -> tuple[dict, list[str]]:
    """The settings with every missing value filled in, and what is wrong with them. Unknown keys are errors,
    so a typo never goes unnoticed."""
    out = defaults()
    errors: list[str] = []
    if not isinstance(raw, dict):
        return out, ["settings must be a JSON object"]
    known = {s["section"]: {f["key"]: f for f in s["fields"]} for s in SCHEMA}
    for section, values in raw.items():
        if section in ("cdal_mod_watch_settings", "updated", "updated_by"):
            continue
        if section not in known:
            errors.append(f"unknown section {section!r}")
            continue
        if not isinstance(values, dict):
            errors.append(f"{section} must be an object")
            continue
        for key, v in values.items():
            f = known[section].get(key)
            where = f"{section}.{key}"
            if not f:
                errors.append(f"unknown setting {where}")
                continue
            kind = f["kind"]
            if kind == "bool":
                if not isinstance(v, bool):
                    errors.append(f"{where} must be true or false")
                    continue
            elif kind == "int":
                if isinstance(v, bool) or not isinstance(v, int) or not f["min"] <= v <= f["max"]:
                    errors.append(f"{where} must be a whole number from {f['min']} to {f['max']}")
                    continue
            elif kind == "choice":
                if v not in f["choices"]:
                    errors.append(f"{where} must be one of {', '.join(f['choices'])}")
                    continue
            elif kind == "model":
                if not isinstance(v, str) or not MODEL_RE.match(v.strip()):
                    errors.append(f"{where}: letters, digits and . _ - : [ ] only, at most 64")
                    continue
                v = v.strip()
            elif kind == "text":
                if not isinstance(v, str) or not re.fullmatch(r"[a-z0-9_]{1,60}\.json", v.strip()):
                    errors.append(f"{where} must be a file name such as requests.json")
                    continue
                v = v.strip()
            out[section][key] = v
    for agent in ("analyst", "review"):
        a = out[agent]
        if a["reasoning"] not in REASONING[a["engine"]]:
            errors.append(f"{agent}.reasoning {a['reasoning']} is not a level {a['engine']} has "
                          f"({', '.join(REASONING[a['engine']])})")
    if out["findings"]["action"] == "draft_pr" and not (out["review"]["enabled"] and out["review"]["engine"] == "claude"):
        errors.append("findings.action draft_pr needs the review agent on and set to Claude: Codex reviews are "
                      "report-only, and only a Claude review's accepted findings are added to CDAL")
    return out, errors


def load(path: Path | None = None) -> tuple[dict, list[str], bool]:
    """(settings, errors, the file exists). A missing file gives the defaults."""
    p = path or settings_path()
    if not p.is_file():
        return defaults(), [], False
    try:
        raw = json.loads(p.read_text(encoding="utf-8-sig"))
    except (OSError, ValueError) as e:
        return defaults(), [f"{p}: {e}"], True
    s, errors = validate(raw)
    return s, errors, True


def save(settings: dict, path: Path | None = None, who: str = "") -> Path:
    p = path or settings_path()
    p.parent.mkdir(parents=True, exist_ok=True)
    doc = {"cdal_mod_watch_settings": SETTINGS_FORMAT, "updated": _now(), **({"updated_by": who} if who else {}),
           **settings}
    safefile.write_text(p, json.dumps(doc, indent=2) + "\n")  # retried while OneDrive holds the file
    return p


def describe(path: Path | None = None) -> dict:
    """What `nexus settings --json` prints and the Command Center reads."""
    p = path or settings_path()
    s, errors, exists = load(p)
    return {"cdal_mod_watch_settings": SETTINGS_FORMAT, "file": str(p), "exists": exists, "settings": s,
            "errors": errors, "schema": SCHEMA, "reasoning": {k: list(v) for k, v in REASONING.items()}}


# --- The review queue ---------------------------------------------------------------------------------

def state_file(library: Path) -> Path:
    return Path(library) / "reviews" / "state.json"


def load_state(library: Path) -> dict:
    p = state_file(library)
    if p.is_file():
        doc = json.loads(p.read_text(encoding="utf-8"))
        if doc.get("cdal_mod_review") == STATE_FORMAT:
            doc.setdefault("items", {})
            return doc
    return {"cdal_mod_review": STATE_FORMAT, "baseline": "", "items": {}}


def save_state(library: Path, state: dict) -> None:
    p = state_file(library)
    p.parent.mkdir(parents=True, exist_ok=True)
    safefile.write_text(p, json.dumps(state, indent=1, sort_keys=True) + "\n")  # the library can be in OneDrive


def candidates(lib_data: dict, settings: dict) -> list[dict]:
    """Every current code file scanned on the library's last build that the settings say to review, most
    downloads first."""
    from .nexus import current_files
    build = lib_data.get("scanned_build") or ""
    scan = settings["scan"]
    out = []
    for mid, m in lib_data.get("mods", {}).items():
        if int(m.get("downloads", 0)) < scan["min_downloads"]:
            continue
        for fid, e in current_files(m):
            s = e.get("scan") or {}
            if s.get("build") != build or s.get("error") or not s.get("file"):
                continue
            if scan["which"] == "new_addresses" and not s.get("new"):
                continue
            out.append({"key": f"{mid}-{fid}", "mod": int(mid), "file": fid, "name": m.get("name") or f"mod {mid}",
                        "author": m.get("author") or m.get("uploader") or "", "uploader": m.get("uploader", ""),
                        "url": m.get("url") or f"https://www.nexusmods.com/crimsondesert/mods/{mid}",
                        "version": e.get("version", ""), "downloads": int(m.get("downloads", 0)), "build": build,
                        "scan_file": s["file"], "new": len(s.get("new") or []), "ids": len(s.get("ids") or [])})
    out.sort(key=lambda c: (-c["downloads"], c["mod"], int(c["file"]) if str(c["file"]).isdigit() else 0))
    return out


def enqueue(state: dict, found: list[dict], settings: dict, only: list[int] | None = None) -> list[str]:
    """Adds files not seen before to the queue. The first time (no baseline yet) every file already in the
    library is marked seen instead, unless the settings ask for the backlog: the review is for new mods.
    `only` queues those mods' files again, whatever their state. Returns the keys queued."""
    items = state["items"]
    queued = []
    first = not state.get("baseline")
    for c in found:
        if only:
            if c["mod"] not in only:
                continue
        elif c["key"] in items:
            continue
        elif first and not settings["scan"]["backlog"]:
            items[c["key"]] = {**c, "status": "seen", "queued": _now(), "note": "in the library before the review was on"}
            continue
        items[c["key"]] = {**c, "status": "queued", "queued": _now()}
        queued.append(c["key"])
    if first:
        state["baseline"] = _now()
    return queued


# --- Prompts and agents -------------------------------------------------------------------------------

def sites(scan: dict, limit: int) -> list[dict]:
    """The addresses of a scan without a CDAL ID (those with a proposal), trimmed for a prompt."""
    out = []
    for s in scan.get("sites", []):
        p = s.get("proposal")
        if not p:
            continue
        out.append({"rva": s["rva"], "how": s.get("how", ""), "function": s.get("function"),
                    "inside": s.get("inside"), "pattern": s.get("pattern"), "proposal_name": p.get("name"),
                    "kind": p.get("kind"), "evidence": p.get("evidence", ""),
                    "signature": (p.get("signatures") or [{}])[0].get("pattern") if p.get("signatures") else None,
                    "note": p.get("note", "")})
    return out[:limit]


RULES = """\
Rules for this job:
- You are read-only. Don't create, change or delete any file, and never commit, push, tag, merge or open
  issues or pull requests. A script and a person act on your report.
- Use only file reading, search and the shell commands named above. Never use desktop, screen, browser or
  computer-use tools. If a command gives an error, fix its arguments from its --help or go on without it,
  and say so in the report. Only if no command runs at all, stop and say so.
- Copy nothing from the mod but addresses and byte patterns; descriptions are your own words.
- Say what you checked. When the evidence is thin, say "unsure" rather than guess.
- Names follow docs/reference/ids.md: Class::member in the game's own terms where the code shows them
  (RTTI class names, strings), never the mod's feature name.
"""


def _site_table(rows: list[dict]) -> str:
    lines = ["| rva | how | proposed name | kind | where | signature |", "|---|---|---|---|---|---|"]
    for r in rows:
        where = (f"{r['inside']['name']} +{r['inside']['offset']}" if isinstance(r.get("inside"), dict)
                 else f"function {r['function']}" if r.get("function") else "")
        lines.append(f"| {r['rva']} | {r['how']} | {r['proposal_name']} | {r['kind']} | {where} | "
                     f"{('`' + r['signature'] + '`') if r.get('signature') else r.get('note', '')} |")
    return "\n".join(lines)


def _context(item: dict, rows: list[dict], wt: Path, image: Path | None, scan_copy: Path, total: int) -> str:
    py = wt / "python"
    img = f' "{image}"' if image else " <the game exe>"
    more = f" The scan has {total} such addresses; this review covers the first {len(rows)}." if total > len(rows) else ""
    return f"""\
Mod: {item['name']} (Nexus mod {item['mod']}, file {item['file']}, version {item['version'] or '?'}) by \
{item['author'] or 'unknown'}, {item['url']}, {item['downloads']} downloads.
Game build: {item['build']}.{f' Game exe: {image}.' if image else ''}
CDAL: a detached worktree of origin/main at {wt}. Read AGENTS.md ("Working on CDAL itself"),
docs/maintainers/NEXUS.md ("Turning addresses into IDs") and docs/guides/REQUEST_IDS.md there first.
The mod's scan (CDAL request format): {scan_copy}. It lists each site with the mod's pattern, where it lands
and a proposed entry.
Read-only tools you may run, with PYTHONPATH={py} (the exe is a plain argument, not an option):
  python -m cdal_tools --db "{wt / 'db'}" lookup{img}                     (which build the exe is)
  python -m cdal_tools --db "{wt / 'db'}" rtti --grep <text>{img}         (RTTI class names)
  python -m cdal_tools --db "{wt / 'db'}" disasm --function{img} <rva>    (the code around an address,
      with CDAL ID names for calls, jumps and data it touches; add -n 120 for more lines)
  python -m cdal_tools --db "{wt / 'db'}" xrefs{img} <rva>                (who calls, jumps to or reads
      an address, and the function each caller is in, then the vtable slots (class, slot) that point to
      it: names come from what the callers do and which class it belongs to)
Where every ID lands on this build: {wt / 'db' / 'builds' / (item['build'] + '.json')} ("values": id -> value).
Search db/symbols/*.json and docs/reference/ids.md for existing IDs near each address.
The scan file is large: read it in parts or search it for each rva rather than reading it whole.

The addresses this mod uses that CDAL has no ID for.{more}

{_site_table(rows)}
"""


def analyst_prompt(item: dict, rows: list[dict], wt: Path, image: Path | None, scan_copy: Path, total: int) -> str:
    return f"""\
You review a Crimson Desert mod that the CDAL mod watch just downloaded: which of the game addresses it uses
should become CDAL IDs.

{RULES}
{_context(item, rows, wt, image, scan_copy, total)}
For each address, decide one verdict:
- "request_id": other mods could use it too (a well-known function, a singleton, a struct offset, a hook site
  in shared game code). Give a real name, the kind (function, code or data) and a description in the style of
  docs/reference/ids.md: what it is, and for code which instruction and which register holds what; for data how
  many times to dereference.
- "exists": CDAL already has an ID for this place or for the function it sits in. Give existing_id (the
  number) and say which ID in the reason.
- "site_pack": only this mod needs it (AGENTS.md rule 9).
- "not_hookable": not a place for an ID at all: the pattern doesn't land on game code or data a mod could use
  (it finds nothing reliable, lands mid-instruction, in padding, in a string, or in the mod's own code).
- "unsure": the evidence doesn't settle it; say exactly what is missing (which command or in-game check would
  settle it).
Every finding gets a "reason": one plain sentence a maintainer can check, naming the function, ID or code you saw.

Write your report in Markdown: a short summary, then one line per address with the verdict and why. End with
exactly one fenced json block and nothing after it:

```json
{{"findings": [{{"rva": "0x1234", "verdict": "request_id", "name": "Class::member", "kind": "function",
  "description": "...", "reason": "...", "existing_id": null}}]}}
```
"""


def reviewer_prompt(item: dict, rows: list[dict], wt: Path, image: Path | None, scan_copy: Path, total: int,
                    analyst_report: str, symbol_files: list[str]) -> str:
    return f"""\
You are the second reviewer of a report on a Crimson Desert mod that the CDAL mod watch downloaded. Another
agent decided which of the game addresses the mod uses should become CDAL IDs. Check every finding yourself
against the scan, the game exe and CDAL's database before you accept it.

{RULES}
{_context(item, rows, wt, image, scan_copy, total)}
Accept a "request_id" finding only when the evidence holds: the address is what the description says, no ID
already covers it, and the name follows CDAL's naming. Correct the name, kind or description where needed.
Reject the rest, with a note. For each accepted one, choose the db/symbols file it belongs in from this list
(or leave "into" empty): {', '.join(symbol_files)}.

The first agent's report:

<report>
{analyst_report.strip()}
</report>

Write your review in Markdown: a summary, then one line per finding. End with exactly one fenced json block and
nothing after it:

```json
{{"summary": "...", "reviews": [{{"rva": "0x1234", "accept": true, "name": "Class::member", "kind": "function",
  "description": "...", "into": "", "note": "..."}}]}}
```
"""


def last_json(text: str) -> dict | None:
    """The last fenced ```json block of an answer, parsed; None when there is none or it isn't JSON."""
    blocks = re.findall(r"```json\s*\n(.*?)```", text, flags=re.S)
    for b in reversed(blocks):
        try:
            v = json.loads(b)
        except ValueError:
            continue
        if isinstance(v, dict):
            return v
    return None


def _known_places(engine: str) -> list[Path]:
    """Where an engine's command is when it isn't on PATH. Codex: the copy inside the Codex desktop app
    (newest version first), which has the helper programs next to it. The copy in ~/.codex/.sandbox-bin is
    not used: it lacks codex-code-mode-host.exe, so its agent can't run any command. Claude Code: its native
    installer's ~/.local/bin, then the copy the Claude desktop app keeps in %APPDATA%/Claude/claude-code/<version>
    (newest version first), which uses the desktop app's sign-in."""
    exe = ".exe" if os.name == "nt" else ""
    if engine == "codex":
        apps = Path(os.environ.get("ProgramFiles", r"C:\Program Files")) / "WindowsApps"
        try:
            found = sorted(apps.glob("OpenAI.Codex_*"), reverse=True) if os.name == "nt" else []
        except OSError:  # WindowsApps may not be listable
            found = []
        return [d / "app" / "resources" / "codex.exe" for d in found]
    if engine == "claude":
        places = [Path.home() / ".local" / "bin" / f"claude{exe}"]
        appdata = os.environ.get("APPDATA")
        if os.name == "nt" and appdata:
            places += desktop_app_claude(Path(appdata), exe)
        return places
    return []


def desktop_app_claude(appdata: Path, exe: str = ".exe") -> list[Path]:
    """The Claude Code copies the Claude desktop app keeps in <appdata>/Claude/claude-code/<version>/<build>/,
    newest version first."""
    def version(p: Path) -> tuple:
        return tuple(int(x) if x.isdigit() else -1 for x in p.parent.parent.name.split("."))
    try:
        return sorted((appdata / "Claude" / "claude-code").glob(f"*/*/claude{exe}"), key=version, reverse=True)
    except OSError:
        return []


def find_program(engine: str) -> str | None:
    """The command for an engine, or None: CDAL_CLAUDE / CDAL_CODEX first, then PATH (on Windows also the
    .cmd shim npm installs), then the places the desktop apps and installers use."""
    env = os.environ.get(f"CDAL_{engine.upper()}")
    if env:
        return env
    found = shutil.which(engine)
    if found:
        return found
    return next((str(p) for p in _known_places(engine) if p.is_file()), None)


def program(engine: str) -> str:
    return find_program(engine) or engine


def missing_programs(settings: dict) -> list[str]:
    """One line for each agent the settings use whose command can't be found, so a run stops before it marks
    queued mods failed."""
    engines = [settings["analyst"]["engine"]]
    if settings["review"]["enabled"]:
        engines.append(settings["review"]["engine"])
    out = []
    for e in dict.fromkeys(engines):
        if not find_program(e):
            where = ", ".join(str(p) for p in _known_places(e)) or "the desktop app's folder"
            out.append(f"{e} is not installed here: it is not on PATH, not in {where}, and CDAL_{e.upper()} "
                       f"is not set. Set the user environment variable CDAL_{e.upper()} to the full path of "
                       f"{e}{'.exe' if os.name == 'nt' else ''} and restart the Command Center agent, or choose "
                       f"another agent in the settings.")
    return out


def agent_argv(engine: str, model: str, reasoning: str, cwd: Path, out: Path, read_dirs: list[Path]) -> tuple[list[str], bool]:
    """(argv, the answer comes on stdout). Both engines run read-only: Codex in its read-only sandbox, Claude
    in dontAsk mode with only reading tools and CDAL's read-only commands allowed."""
    if engine == "codex":
        argv = [program("codex"), "exec", "--skip-git-repo-check", "--sandbox", "read-only", "-C", str(cwd)]
        if model:
            argv += ["-m", model]
        if reasoning != "default":
            argv += ["-c", f"model_reasoning_effort={reasoning}"]
        return argv + ["-o", str(out), "-"], False
    if engine == "claude":
        argv = [program("claude"), "-p", "--output-format", "text", "--permission-mode", "dontAsk",
                "--allowedTools", "Read Grep Glob Bash(python -m cdal_tools:*) Bash(python3 -m cdal_tools:*) "
                                  "Bash(git log:*) Bash(git show:*)"]
        for d in read_dirs:
            argv += ["--add-dir", str(d)]
        if model:
            argv += ["--model", model]
        if reasoning != "default":
            argv += ["--effort", reasoning]
        return argv, True
    raise ValueError(f"unknown engine {engine}")


Runner = Callable[..., subprocess.CompletedProcess]


def run_agent(engine: str, cfg: dict, prompt: Path, out: Path, cwd: Path, read_dirs: list[Path], env: dict,
              run: Runner = subprocess.run) -> tuple[int, str]:
    """Runs one agent with the prompt on stdin. Returns (exit code, its answer)."""
    argv, stdout = agent_argv(engine, cfg["model"], cfg["reasoning"], cwd, out, read_dirs)
    log = out.with_suffix(".log")
    with open(prompt, "rb") as fin, open(log, "wb") as flog:
        try:
            r = run(argv, stdin=fin, stdout=subprocess.PIPE if stdout else flog, stderr=flog, cwd=str(cwd),
                    env=env, timeout=cfg["timeout_min"] * 60)
        except FileNotFoundError:
            return 127, f"{argv[0]} is not installed or not on PATH"
        except subprocess.TimeoutExpired:
            return 124, f"{engine} took longer than {cfg['timeout_min']} minutes"
    if stdout:
        out.write_bytes(r.stdout or b"")
    text = out.read_text(encoding="utf-8", errors="replace") if out.is_file() else ""
    logged = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    broken = tools_broken(logged)
    if broken:
        return 125, f"its tools didn't start, so it could read nothing ({broken}; see {log.name})"
    if r.returncode:
        limit = usage_limited(logged + "\n" + text)
        if limit:
            return 126, f"{engine} has used up its allowance for now ({limit})"
    return r.returncode, text


# What the agent programs say when the account's allowance is used up. Every review after that fails within
# seconds, so the review stops and the file waits in the queue for a later run instead of counting as failed.
USAGE_LIMIT = re.compile(r"hit your usage limit|usage limit reached|credit balance is too low|insufficient_quota|"
                         r"rate_limit_error|exceeded your current quota", re.IGNORECASE)


def usage_limited(text: str) -> str:
    """The first line that says the agent's allowance is used up, or "". Only for a run that failed."""
    for line in text.splitlines():
        line = re.sub(r"\x1b\[[0-9;]*m", "", line).strip()
        if USAGE_LIMIT.search(line):
            return line[:300]
    return ""


class AgentLimited(RuntimeError):
    """An agent's allowance is used up: the review waits for a later run."""


# The agent program's own error lines that mean it couldn't run any command: its answer then rests on
# nothing. Only lines the program itself logs count; the log also holds what the agent read (these docs
# among them), so a plain search for the words would match text it merely printed.
TOOL_FAILURES = (re.compile(r"^\S*\s*ERROR\s+codex_\w+(::\w+)*:.*failed to spawn", re.IGNORECASE),
                 re.compile(r"^\S*\s*(WARN|ERROR)\s+codex_\w+(::\w+)*:.*code mode is unavailable", re.IGNORECASE))


def tools_broken(log: str) -> str:
    """The first line where the agent program says its tools didn't start, or ""."""
    for line in log.splitlines():
        line = re.sub(r"\x1b\[[0-9;]*m", "", line)  # colour codes
        if any(p.search(line.strip()) for p in TOOL_FAILURES):
            return line.strip()[:300]
    return ""


# --- One review ---------------------------------------------------------------------------------------

Shell = Callable[[list[str], Path], subprocess.CompletedProcess]


def sh(argv: list[str], cwd: Path, env: dict | None = None) -> subprocess.CompletedProcess:
    print("  > " + " ".join(argv), flush=True)
    return subprocess.run(argv, cwd=str(cwd), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                          encoding="utf-8", errors="replace")


def accepted(findings: list[dict], reviews: list[dict] | None) -> list[dict]:
    """The findings to act on: "request_id" verdicts, and with a review only those it accepted, with its
    corrections."""
    want = {f["rva"].upper(): f for f in findings if isinstance(f, dict) and f.get("verdict") == "request_id"
            and isinstance(f.get("rva"), str)}
    if reviews is None:
        return list(want.values())
    out = []
    for r in reviews:
        if not isinstance(r, dict) or not r.get("accept") or not isinstance(r.get("rva"), str):
            continue
        f = want.get(r["rva"].upper())
        if not f:
            continue
        out.append({**f, **{k: r[k] for k in ("name", "kind", "description", "into") if r.get(k)}})
    return out


def filtered_request(scan: dict, take: list[dict]) -> dict:
    """The scan as a request with only the accepted sites, each with its reviewed kind and description."""
    by = {t["rva"].upper(): t for t in take}
    keep = []
    for s in scan.get("sites", []):
        t = by.get(str(s.get("rva", "")).upper())
        if not t or not s.get("proposal"):
            continue
        p = dict(s["proposal"])
        if t.get("kind") in ("function", "code", "data"):
            p["kind"] = t["kind"]
        p["description"] = (t.get("description") or "").strip()
        keep.append({**s, "proposal": p})
    return {**scan, "sites": keep}


VERDICT_WORDS = {
    "request_id": "real gap: worth a CDAL ID",
    "site_pack": "real gap: only this mod needs it (site pack)",
    "exists": "already covered",
    "not_hookable": "not hookable",
    "unsure": "unsure: needs a human look",
}


def breakdown(findings: list[dict], reviews: list[dict] | None, take: list[dict]) -> dict:
    """Each finding in plain words, and the counts the result line and the Command Center show: real gaps
    (accepted as new IDs, site pack only, rejected by the review agent), already covered (with the IDs),
    not hookable, unsure."""
    by_review = {str(r.get("rva", "")).upper(): r for r in reviews or [] if isinstance(r, dict)}
    taken = {str(t.get("rva", "")).upper() for t in take}
    rows, covered_ids = [], []
    n = {"accepted": 0, "site_pack": 0, "rejected": 0, "covered": 0, "not_hookable": 0, "unsure": 0}
    for f in findings:
        rva = str(f.get("rva", "?"))
        v = f.get("verdict") if f.get("verdict") in VERDICT_WORDS else "unsure"
        r = by_review.get(rva.upper())
        note = str((r or {}).get("note") or "").strip()
        what = VERDICT_WORDS[v]
        if v == "request_id":
            if rva.upper() in taken:
                n["accepted"] += 1
                what = "real gap: accepted as a new ID"
            elif reviews is not None:
                n["rejected"] += 1
                what = "proposed as a new ID, rejected by the review agent"
            else:
                n["accepted"] += 1
        elif v == "site_pack":
            n["site_pack"] += 1
        elif v == "exists":
            n["covered"] += 1
            if f.get("existing_id") not in (None, ""):
                covered_ids.append(_id_text(f["existing_id"]))
        else:
            n[v] += 1
        name = f.get("name") or ""
        if v == "exists" and f.get("existing_id") not in (None, ""):
            name = (f"ID {_id_text(f['existing_id'])}" + (f" {name}" if name else "")).strip()
        rows.append({"rva": rva, "verdict": v, "what": what, "id": name,
                     "why": str(f.get("reason") or f.get("description") or "").strip(), "review": note})
    return {"counts": n, "covered_ids": sorted(set(covered_ids), key=lambda x: (not x.isdigit(), len(x), x)), "rows": rows}


def _id_text(x) -> str:
    """An agent's existing_id: a number (`319`), or the ID's name when it gave that instead."""
    return str(x).strip()


def breakdown_line(b: dict) -> str:
    """`3 real gaps (1 accepted as new IDs, 1 site pack only, 1 rejected by the review), 5 already covered
    (IDs 12, 40), 1 not hookable, 2 unsure (need a human look)`."""
    n = b["counts"]
    gaps = n["accepted"] + n["site_pack"] + n["rejected"]
    parts = []
    detail = [f"{n['accepted']} accepted as new IDs"] + \
             ([f"{n['site_pack']} site pack only"] if n["site_pack"] else []) + \
             ([f"{n['rejected']} rejected by the review"] if n["rejected"] else [])
    parts.append(f"{gaps} real gap{'s' if gaps != 1 else ''}" + (f" ({', '.join(detail)})" if gaps else ""))
    ids = b["covered_ids"]
    parts.append(f"{n['covered']} already covered" + (f" (ID{'s' if len(ids) != 1 else ''} {', '.join(ids)})"
                                                       if ids else ""))
    parts.append(f"{n['not_hookable']} not hookable")
    parts.append(f"{n['unsure']} unsure" + (" (need a human look)" if n["unsure"] else ""))
    return ", ".join(parts)


def summary_markdown(item: dict, settings: dict, findings: list[dict], analyst_text: str,
                     review: dict | None, review_text: str, take: list[dict], result: str) -> str:
    a, r = settings["analyst"], settings["review"]
    who = lambda c: f"{c['engine']}{' ' + c['model'] if c['model'] else ''}, reasoning {c['reasoning']}"  # noqa: E731
    counts: dict[str, int] = {}
    for f in findings:
        counts[f.get("verdict", "?")] = counts.get(f.get("verdict", "?"), 0) + 1
    lines = [f"# Mod watch review: {item['name']} {item['version']}".rstrip(), "",
             f"[{item['name']}]({item['url']}) by {item['author'] or 'unknown'}, Nexus mod {item['mod']} file "
             f"{item['file']}, {item['downloads']} downloads, scanned on game build {item['build']}: {item['new']} "
             f"addresses without a CDAL ID, {item['ids']} CDAL IDs matched.", "",
             f"- Analyst: {who(a)}. Findings: " + (", ".join(f"{v} {k}" for k, v in sorted(counts.items())) or "none") + ".",
             f"- Review agent: {who(r) if review is not None else 'off'}."
             + (f" Accepted {len(take)}." if review is not None else ""),
             f"- Result: {result}", "",
             "A static scan and AI reading of the code, not an in-game test. Names and descriptions need a "
             "maintainer's check before they merge (names are permanent once released).", ""]
    b = breakdown(findings, review.get("reviews") if isinstance(review, dict) else None, take)
    lines[4:4] = [f"- **{breakdown_line(b)}.**"]
    if b["rows"]:
        lines += ["## Every address", "", "| rva | verdict | ID or name | why | review agent |", "|---|---|---|---|---|"]
        cell = lambda t: str(t).replace("|", "/").replace("\r", " ").replace("\n", " ")  # noqa: E731
        for row in b["rows"]:
            lines.append(f"| {row['rva']} | {row['what']} | {cell(row['id'])} | {cell(row['why'])} | "
                         f"{cell(row['review'])} |")
        lines.append("")
    if take:
        lines += ["## To add as CDAL IDs", "", "| rva | name | kind | description |", "|---|---|---|---|"]
        for t in take:
            lines.append(f"| {t['rva']} | `{t.get('name', '')}` | {t.get('kind', '')} | "
                         f"{(t.get('description') or '').replace('|', '/').replace(chr(10), ' ')} |")
        lines.append("")
    lines += ["## Analyst's report", "", analyst_text.strip(), ""]
    if review is not None:
        lines += ["## Review", "", review_text.strip(), ""]
    return "\n".join(lines)


def _worktree(repo: Path, path: Path, shell: Shell) -> str:
    shell(["git", "-C", str(repo), "worktree", "remove", "--force", str(path)], repo)
    r = shell(["git", "-C", str(repo), "worktree", "add", "--detach", str(path), "origin/main"], repo)
    if r.returncode:
        raise RuntimeError(f"git worktree add failed: {r.stdout.strip()}")
    head = shell(["git", "-C", str(path), "rev-parse", "--short", "HEAD"], repo)
    return head.stdout.strip()


def _changelog_line(wt: Path, item: dict, written: str) -> None:
    p = wt / "CHANGELOG.md"
    text = p.read_text(encoding="utf-8")
    line = (f"- Add IDs for addresses that {item['name']} {item['version']} (Nexus mod {item['mod']}) uses on "
            f"{item['build']}: {written}. Found by the mod watch's AI review and accepted by its Claude review "
            f"agent; names and descriptions not yet checked by a maintainer, no in-game validation.")
    marker = "## Unreleased\n\n"
    if marker not in text:
        raise RuntimeError("CHANGELOG.md has no '## Unreleased' section")
    p.write_text(text.replace(marker, marker + line + "\n", 1), encoding="utf-8", newline="\n")


def check_untouched(wt: Path, head: str | None, shell: Shell) -> None:
    """Refuses to go on when anything in the review's worktree changed since it was made: the agents read a
    mod's files and text that its author wrote, so one could be talked into editing CDAL through the commands
    it may run. Their answers are data; only `apply_draft_pr` writes, on a worktree exactly as checked out."""
    r = shell(["git", "-C", str(wt), "status", "--porcelain", "--untracked-files=all"], wt)
    changed = r.stdout.strip() if r.returncode == 0 else f"git status failed: {r.stdout.strip()}"
    now = shell(["git", "-C", str(wt), "rev-parse", "--short", "HEAD"], wt).stdout.strip()
    if changed or (head and now != head):
        what = changed.splitlines()[:10] if changed else [f"HEAD moved from {head} to {now}"]
        raise RuntimeError("an agent changed the review's worktree, so nothing was committed or pushed: "
                           + "; ".join(what))


def apply_draft_pr(item: dict, settings: dict, scan: dict, take: list[dict], wt: Path, library: Path, folder: Path,
                   repo_slug: str, push: bool, shell: Shell, python: str) -> str:
    """Adds the accepted findings to CDAL on a branch in the review's worktree and opens a draft pull request.
    Only this code changes files, never an agent: it first checks that the agents left the worktree as it was."""
    check_untouched(wt, item.get("cdal"), shell)
    env = {**os.environ, "PYTHONPATH": str(wt / "python")}
    cdal = [python, "-m", "cdal_tools", "--db", str(wt / "db")]
    groups: dict[str, list[dict]] = {}
    files = {p.name for p in (wt / "db" / "symbols").glob("*.json")}
    for t in take:
        into = t.get("into") if t.get("into") in files else settings["findings"]["symbols_file"]
        groups.setdefault(into, []).append(t)
    branch = f"mod-review/{item['mod']}-{item['file']}"
    r = shell(["git", "-C", str(wt), "checkout", "-B", branch], wt)
    if r.returncode:
        raise RuntimeError(f"git checkout failed: {r.stdout.strip()}")
    added: list[tuple[int, str]] = []
    for into, ts in groups.items():
        target = wt / "db" / "symbols" / into
        crlf = target.is_file() and b"\r\n" in target.read_bytes()
        req = folder / f"accepted-{Path(into).stem}.json"
        req.write_text(json.dumps(filtered_request(scan, ts), indent=1) + "\n", encoding="utf-8", newline="\n")
        argv = cdal + ["request-import", str(req), "--into", into]
        for t in ts:
            if t.get("name"):
                argv += ["--name", f"{t['rva']}={t['name']}"]
        r = subprocess.run(argv, cwd=str(wt), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        print(r.stdout, flush=True)
        if r.returncode:
            raise RuntimeError(f"request-import into {into} failed: {r.stdout.strip()[-400:]}")
        added += [(int(i), n) for i, n in re.findall(r"^\s+added\s+(\d+)\s+(\S+)", r.stdout, re.M)]
        if crlf:  # keep the file's own line endings, so the diff shows only the new entries
            target.write_bytes(target.read_bytes().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n"))
    for step in (["gen"], ["nexus", "export", str(library)], ["validate", "--check-generated"]):
        r = subprocess.run(cdal + step, cwd=str(wt), env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if r.returncode:
            raise RuntimeError(f"{' '.join(step[:2])} failed: {r.stdout.strip()[-400:]}")
    added.sort()
    written = ", ".join(f"{i} `{n}`" for i, n in added) or f"{len(take)} IDs"
    _changelog_line(wt, item, written)
    shell(["git", "-C", str(wt), "add", "-A", "db", "include", "docs", "bsx", "CHANGELOG.md"], wt)
    title = f"Add IDs from the mod watch review of {item['name']} {item['version']}".rstrip()
    msg = folder / "commit.txt"
    msg.write_text(f"{title}\n\nAddresses {item['name']} (Nexus mod {item['mod']}) uses on {item['build']}, found by "
                   f"the mod watch's AI review and accepted by its Claude review agent: {written}.\n",
                   encoding="utf-8", newline="\n")
    r = shell(["git", "-C", str(wt), "commit", "-q", "-F", str(msg)], wt)
    if r.returncode:
        raise RuntimeError(f"git commit failed: {r.stdout.strip()}")
    if not push:
        return f"branch {branch} committed in {wt}, not pushed (--no-push)"
    r = shell(["git", "-C", str(wt), "push", "--force", "-u", "origin", branch], wt)
    if r.returncode:
        raise RuntimeError(f"git push failed: {r.stdout.strip()}")
    body = folder / "pr.md"
    body.write_text("Opened as a draft by the mod watch (tools/mod-watch.ps1) after its AI review of a newly "
                    "downloaded mod. Check every name and description before you mark it ready: names are permanent "
                    "once released.\n\n" + (folder / "REVIEW.md").read_text(encoding="utf-8"),
                    encoding="utf-8", newline="\n")
    r = shell(["gh", "pr", "create", "--repo", repo_slug, "--draft", "--base", "main", "--head", branch,
               "--title", title, "--body-file", str(body)], wt)
    if r.returncode:
        raise RuntimeError(f"gh pr create failed: {r.stdout.strip()}")
    return f"draft pull request {r.stdout.strip().splitlines()[-1] if r.stdout.strip() else branch}"


# GitHub refuses an issue body or comment over 65,536 characters; a long review is cut below that.
ISSUE_BODY_MAX = 60_000
ISSUE_URL_RE = re.compile(r"https://github\.com/([^/\s]+/[^/\s]+)/issues/(\d+)")


def issue_body(folder: Path) -> Path:
    """REVIEW.md, cut to fit a GitHub issue when it is too long (the whole report stays in the library)."""
    text = (folder / "REVIEW.md").read_text(encoding="utf-8")
    if len(text) <= ISSUE_BODY_MAX:
        return folder / "REVIEW.md"
    cut = text[:ISSUE_BODY_MAX].rsplit("\n", 1)[0]
    out = folder / "issue-body.md"
    out.write_text(cut + f"\n\n_The review is longer than a GitHub issue allows; the rest is in the library's "
                   f"{folder.name}/REVIEW.md on the mod watch PC._\n", encoding="utf-8", newline="\n")
    return out


def open_issue(item: dict, folder: Path, repo_slug: str, push: bool, shell: Shell) -> str:
    """Opens the mod's mod-gaps issue, or, when an earlier review of the same mod opened one that is still open
    (item["prior_issue"]), adds this review to it as a comment: one issue per mod, not one per uploaded file."""
    if not push:
        return "issue not opened (--no-push)"
    title = f"Mod gaps: {item['name']} {item['version']}".rstrip()
    body = issue_body(folder)
    prior = item.get("prior_issue") or ""
    if prior:
        r = shell(["gh", "issue", "view", prior, "--repo", repo_slug, "--json", "state", "--jq", ".state"], folder)
        if r.returncode == 0 and r.stdout.strip().upper() == "OPEN":
            r = shell(["gh", "issue", "comment", prior, "--repo", repo_slug, "--body-file", str(body)], folder)
            if r.returncode:
                raise RuntimeError(f"gh issue comment failed: {r.stdout.strip()}")
            shell(["gh", "issue", "edit", prior, "--repo", repo_slug, "--title", title], folder)
            return f"issue {prior} (this review added as a comment)"
    shell(["gh", "label", "create", "mod-gaps", "--repo", repo_slug, "--color", "fbca04", "--force",
           "--description", "Addresses a new mod uses that CDAL has no ID for (the mod watch's review)"], folder)
    r = shell(["gh", "issue", "create", "--repo", repo_slug, "--title", title, "--label", "mod-gaps",
               "--body-file", str(body)], folder)
    if r.returncode:
        raise RuntimeError(f"gh issue create failed: {r.stdout.strip()}")
    return f"issue {r.stdout.strip().splitlines()[-1] if r.stdout.strip() else ''}".strip()


def review_one(item: dict, settings: dict, library: Path, repo: Path, image: Path | None, repo_slug: str,
               push: bool, opted_out: bool, run: Runner = subprocess.run, shell: Shell = sh,
               python: str = sys.executable) -> dict:
    """Runs the analyst, the review agent and the findings action for one queued file. Updates and returns
    the item (status done or failed, the counts and the result)."""
    folder = Path(library) / "reviews" / f"{item['mod']}-{item['file']}-{item['build']}"
    folder.mkdir(parents=True, exist_ok=True)
    item = {**item, "folder": folder.relative_to(library).as_posix(), "started": _now()}
    wt = Path(repo) / ".work" / "worktrees" / f"mod-review-{item['mod']}-{item['file']}"
    keep_wt = False
    try:
        scan = json.loads((Path(library) / item["scan_file"]).read_text(encoding="utf-8"))
        scan_copy = folder / "scan.json"
        scan_copy.write_text(json.dumps(scan, indent=1) + "\n", encoding="utf-8", newline="\n")
        total = sum(1 for s in scan.get("sites", []) if s.get("proposal"))
        rows = sites(scan, settings["scan"]["max_addresses"])
        if not rows:
            # The agents only look at addresses without an ID: with none, there is nothing to ask them.
            return {**item, "status": "done", "finished": _now(), "result": "no addresses without an ID"}
        wt.parent.mkdir(parents=True, exist_ok=True)
        head = _worktree(repo, wt, shell)
        item["cdal"] = head
        env = {**os.environ, "PYTHONPATH": str(wt / "python")}
        a = settings["analyst"]
        prompt = folder / "analyst.prompt.md"
        prompt.write_text(analyst_prompt(item, rows, wt, image, scan_copy, total), encoding="utf-8", newline="\n")
        print(f"[review] {item['name']}: analyst {a['engine']}", flush=True)
        code, analyst_text = run_agent(a["engine"], a, prompt, folder / "analyst.md", wt, [folder], env, run)
        doc = last_json(analyst_text)
        if code == 126:
            raise AgentLimited(f"the analyst: {analyst_text}")
        if code != 0 or doc is None or not isinstance(doc.get("findings"), list):
            why = analyst_text if code in (124, 125, 127) else (f"exit {code}" if code else "no findings JSON at the end")
            raise RuntimeError(f"the analyst ({a['engine']}) failed: {why}")
        findings = [f for f in doc["findings"] if isinstance(f, dict)]
        review = None
        review_text = ""
        r = settings["review"]
        if r["enabled"]:
            files = sorted(p.name for p in (wt / "db" / "symbols").glob("*.json"))
            rp = folder / "reviewer.prompt.md"
            rp.write_text(reviewer_prompt(item, rows, wt, image, scan_copy, total, analyst_text, files),
                          encoding="utf-8", newline="\n")
            print(f"[review] {item['name']}: review agent {r['engine']}", flush=True)
            code, review_text = run_agent(r["engine"], r, rp, folder / "reviewer.md", wt, [folder], env, run)
            review = last_json(review_text)
            if code == 126:
                raise AgentLimited(f"the review agent: {review_text}")
            if code != 0 or review is None or not isinstance(review.get("reviews"), list):
                why = review_text if code in (124, 125, 127) else (f"exit {code}" if code else "no reviews JSON at the end")
                raise RuntimeError(f"the review agent ({r['engine']}) failed: {why}")
        take = accepted(findings, review["reviews"] if review is not None else None)
        action = settings["findings"]["action"]
        result = "report written"
        if opted_out and action != "report":
            result = "report only: the mod's author opted out (db/compat-opt-out.json)"
            action = "report"
        (folder / "findings.json").write_text(json.dumps({"findings": findings, "review": review, "accepted": take},
                                                         indent=1) + "\n", encoding="utf-8", newline="\n")
        md = folder / "REVIEW.md"
        md.write_text(summary_markdown(item, settings, findings, analyst_text, review, review_text, take, result),
                      encoding="utf-8", newline="\n")
        if action != "report" and not take:
            # An issue or pull request is for IDs worth adding: "unsure" or "exists" alone stays a report.
            result = f"report only: no new ID to request. {breakdown_line(breakdown(findings, review['reviews'] if review is not None else None, take))}"
        elif action == "issue":
            result = open_issue(item, folder, repo_slug, push, shell)
        elif action == "draft_pr":
            keep_wt = not push
            result = apply_draft_pr(item, settings, scan, take, wt, Path(library), folder, repo_slug, push,
                                    shell, python)
        md.write_text(summary_markdown(item, settings, findings, analyst_text, review, review_text, take, result),
                      encoding="utf-8", newline="\n")
        counts = breakdown(findings, review["reviews"] if review is not None else None, take)["counts"]
        return {**item, "status": "done", "finished": _now(), "findings": len(findings), "accepted": len(take),
                "verdicts": counts, "result": result}
    except AgentLimited as e:
        item.pop("started", None)
        return {**item, "status": "queued", "deferred": f"{_now()}: {e}"[:600]}
    except (RuntimeError, OSError, ValueError, KeyError) as e:
        (folder / "error.txt").write_text(str(e) + "\n", encoding="utf-8")
        return {**item, "status": "failed", "finished": _now(), "error": str(e)[:600]}
    finally:
        if not keep_wt and wt.exists():
            shell(["git", "-C", str(repo), "worktree", "remove", "--force", str(wt)], repo)


def origin_slug(repo: Path, default: str = "cdal-dev/CDAL") -> str:
    """The GitHub repository a clone belongs to (its origin), as owner/name: where its pull requests go.

    Not always cdal-dev/CDAL: that name can be the clean repository players and authors see, while the work
    happens in a private one."""
    r = subprocess.run(["git", "-C", str(repo), "remote", "get-url", "origin"], capture_output=True, text=True)
    m = re.search(r"github\.com[:/]+([^/]+/[^/]+?)(?:\.git)?/?\s*$", r.stdout or "")
    return m.group(1) if r.returncode == 0 and m else default


def _gaps(library: Path, item: dict) -> set[str] | None:
    """The addresses without a CDAL ID in an item's scan (those the agents look at), or None when the scan
    can't be read any more."""
    try:
        scan = json.loads((Path(library) / item["scan_file"]).read_text(encoding="utf-8"))
    except (OSError, ValueError, KeyError):
        return None
    return {str(s["rva"]).upper() for s in scan.get("sites", []) if s.get("proposal") and s.get("rva")}


def _already_reviewed(library: Path, state: dict, key: str, item: dict) -> dict | None:
    """An earlier review by the agents of the same mod on the same build whose addresses cover all of this
    file's: another upload of the same code (a re-upload, or a variant file of one version) needs no second
    review."""
    mine = _gaps(library, item)
    if not mine:
        return None
    for k, v in sorted(state["items"].items(), key=lambda kv: kv[1].get("finished", ""), reverse=True):
        if k == key or v.get("mod") != item["mod"] or v.get("build") != item.get("build"):
            continue
        if v.get("status") != "done" or v.get("findings") is None or v.get("same_as"):
            continue
        theirs = _gaps(library, v)
        if theirs is not None and mine <= theirs:
            return {**v, "key": k}
    return None


def _prior_issue(state: dict, item: dict, repo_slug: str) -> str:
    """The issue an earlier review of the same mod opened in repo_slug, or ""."""
    for v in sorted(state["items"].values(), key=lambda v: v.get("finished", ""), reverse=True):
        if v.get("mod") != item["mod"] or v.get("status") != "done":
            continue
        m = ISSUE_URL_RE.search(v.get("result") or "")
        if m and m.group(1).casefold() == repo_slug.casefold():
            return m.group(0)
    return ""


def _limited_before(library: Path, item: dict) -> bool:
    """A failed review whose agent stopped on a used-up allowance (before reviews waited for that)."""
    folder = Path(library) / (item.get("folder") or "")
    if not item.get("folder") or not folder.is_dir():
        return False
    for name in ("analyst.log", "reviewer.log", "analyst.md", "reviewer.md"):
        f = folder / name
        if f.is_file() and usage_limited(f.read_text(encoding="utf-8", errors="replace")):
            return True
    return False


def run_reviews(library: Path, repo: Path, image: Path | None, settings: dict, repo_slug: str | None = None,
                only: list[int] | None = None, limit: int | None = None, push: bool = True, queue_only: bool = False,
                opt_out: Callable[[dict], bool] = lambda c: False, run: Runner = subprocess.run,
                shell: Shell = sh, retry_failed: bool = False,
                excluded: Callable[[dict], bool] = lambda c: False) -> list[dict]:
    """Queues new files, then reviews up to `limit` (settings scan.per_run) of the queue, oldest first.
    `retry_failed` queues the failed reviews again first.

    One run at a time per library: a second one (the mod watch and the Command Center's Review now at once)
    stops at once, so neither overwrites the other's queue. A review that a stopped run left "running" is
    queued again. A file that is no longer a current file with addresses without an ID is skipped, one whose
    addresses an earlier review of the same mod already covered is done without the agents, and when an agent's
    allowance is used up the run stops and the file waits for a later run."""
    from .nexus import LibraryBusy, library_lock
    try:
        lock = library_lock(Path(library), wait_s=0, kind="mod-review")
        lock.__enter__()
    except LibraryBusy:
        print("[review] another review of this library is still running; this one stops.", flush=True)
        return []
    try:
        return _run_reviews(library, repo, image, settings, repo_slug, only, limit, push, queue_only, opt_out, run,
                            shell, retry_failed, excluded)
    finally:
        lock.__exit__(None, None, None)


def _run_reviews(library, repo, image, settings, repo_slug, only, limit, push, queue_only, opt_out, run, shell,
                 retry_failed, excluded=lambda c: False) -> list[dict]:
    repo_slug = repo_slug or origin_slug(repo)
    lib_data = json.loads((Path(library) / "index.json").read_text(encoding="utf-8"))
    state = load_state(library)
    for v in state["items"].values():
        if v.get("status") == "running":
            # Only one review runs at a time (the lock), so this one's run ended before it finished.
            v.update(status="queued", note="queued again: the run reviewing it stopped before it finished")
            v.pop("started", None)
        elif v.get("status") == "failed" and (retry_failed or _limited_before(library, v)) \
                and (not only or v["mod"] in only):
            v.update(status="queued", queued=_now(), retried=v.get("error", ""))
            v.pop("error", None)
    found = candidates(lib_data, settings)
    queued = enqueue(state, found, settings, only)
    current = {c["key"] for c in found}
    for k, v in state["items"].items():
        if v.get("status") == "queued" and k not in current:
            v.update(status="skipped", finished=_now(),
                     result="no longer a current file with addresses CDAL has no ID for (a newer upload or new IDs)")
    save_state(library, state)
    if queued:
        print(f"[review] queued {len(queued)}: {', '.join(queued)}", flush=True)
    if queue_only:
        return []
    todo = [k for k, v in sorted(state["items"].items(), key=lambda kv: kv[1].get("queued", ""))
            if v.get("status") == "queued" and (not only or v["mod"] in only)]
    done = []
    budget = limit or settings["scan"]["per_run"]
    for key in todo:
        item = state["items"][key]
        if excluded(item):
            # The author is excluded from CDAL by request (db/compat-opt-out.json "scrub"): never reviewed.
            state["items"][key] = {**item, "status": "done", "finished": _now(),
                                   "result": "not reviewed: the author is excluded from CDAL by request"}
            save_state(library, state)
            continue
        if item.get("new") == 0:
            # Nothing for the agents (they only see addresses without an ID): finish it without one, and
            # without using up this run's reviews.
            state["items"][key] = {**item, "status": "done", "finished": _now(),
                                   "result": "no addresses without an ID"}
            save_state(library, state)
            continue
        same = None if only else _already_reviewed(library, state, key, item)
        if same:
            state["items"][key] = {**item, "status": "done", "finished": _now(), "same_as": same["key"],
                                   "result": f"same addresses as {same.get('name', '')} {same.get('version', '')} "
                                             f"(file {same.get('file')}), reviewed {same.get('finished', '')}: "
                                             f"{same.get('result', '')}"}
            save_state(library, state)
            print(f"[review] {item['name']}: same addresses as file {same.get('file')}, not reviewed again",
                  flush=True)
            continue
        if budget <= 0:
            break
        budget -= 1
        state["items"][key] = {**item, "status": "running", "started": _now()}
        save_state(library, state)
        prior = _prior_issue(state, item, repo_slug)
        res = review_one({**item, **({"prior_issue": prior} if prior else {})}, settings, library, repo, image,
                         repo_slug, push, opt_out(item), run, shell)
        res.pop("prior_issue", None)
        if res["status"] != "queued":
            res.pop("deferred", None)
        state["items"][key] = res
        save_state(library, state)
        if res["status"] == "queued":
            print(f"[review] {res['name']}: waits for a later run: {res.get('deferred', '')}", flush=True)
            print("[review] stopping: the next reviews would fail the same way.", flush=True)
            break
        print(f"[review] {res['name']}: {res['status']}: {res.get('result') or res.get('error', '')}", flush=True)
        done.append(res)
    return done


def listing(library: Path | None, limit: int = 50) -> dict:
    """The queue and the latest reviews, newest first, for `nexus review --list --json` and the Command Center."""
    if not library or not (Path(library) / "index.json").is_file():
        return {"library": str(library or ""), "baseline": "", "items": [], "counts": {},
                "error": "no Nexus library on this PC (nexus-mods.ps1 -Library)"}
    state = load_state(library)
    items = [v for v in state["items"].values() if v.get("status") != "seen"]
    items.sort(key=lambda v: v.get("finished") or v.get("started") or v.get("queued") or "", reverse=True)
    counts: dict[str, int] = {}
    for v in state["items"].values():
        counts[v.get("status", "?")] = counts.get(v.get("status", "?"), 0) + 1
    return {"library": str(library), "baseline": state.get("baseline", ""), "counts": counts, "items": items[:limit]}
