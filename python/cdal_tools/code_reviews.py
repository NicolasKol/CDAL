"""The mod watch's automatic code reviews: for each mod whose newest code file had no game address found (by its
byte patterns, the mod lab or its own log) and no review of that file yet, an AI agent reads what the file says
about itself and answers whether the mod uses the game's code and how. The answer goes into
db/compat-code-reviews.json (compat.code_reviews), which the status page shows instead of "Not checked yet",
and into the "Nexus mod list" pull request with the rest of the export (docs/maintainers/NEXUS.md).

An agent never writes the file. This module builds a fixed evidence pack from the mod's files (the text in its
code, its readme and settings), runs the configured analyst read-only, and, when the review agent is on, the review
agent on the same pack without the analyst's answer. It keeps an answer only when both agree on whether the mod uses
the game's code and how, the answer's evidence sentence quotes only text that is in the mod's files, and it names no
address or byte pattern. Anything else waits for a person, and the log says why.
"""
from __future__ import annotations

import json
import re
from datetime import date
from pathlib import Path
from typing import Callable

from . import compat, mod_review, nexus

MAX_STRINGS = 500  # text lines from the code files in one evidence pack
MAX_TEXT = 4000  # characters of each readme or settings file beside the code
TEXT_FILES = (".txt", ".md", ".ini", ".json", ".toml", ".cfg", ".yaml", ".yml")
# Text an evidence sentence may not hold: an address, an offset or a byte pattern. A log line's format string
# ("FAILED patch: %s at %p") may be quoted: the quote check makes sure it is the mod's own text.
BAD = re.compile(r"(?i)0x|\b[0-9a-f]{6,}\b|\?\?|\brva\b|\+[0-9a-f]{3,}|\bexe\+|\b[0-9a-f]{2}(?: [0-9a-f]{2}){2,}\b")
STRINGS = re.compile(rb"[\x20-\x7e]{6,160}")
WSTRINGS = re.compile(rb"(?:[\x20-\x7e]\x00){6,160}")
# Code-file text that says something about what the mod does: words, not compiler or C-runtime noise.
NOISE = re.compile(r"^(?:[A-Za-z0-9_@?$.]{0,3}|.*(?:Microsoft Visual|__cxx|std::|vector<|basic_string|"
                   r"\.CRT\$|\.text\$|GCC: |mingw|_RTC_|operator |`anonymous namespace').*)$")


def candidates(db_root: Path, lib_root: Path) -> list[dict]:
    """The mods a review would move whose newest code file has no review yet, most downloaded first:
    [{"nexus_id", "name", "uploaded", "files"}]. Those are the mods the page shows without a game address found
    ("Not checked yet" or "Not run yet"), and the mods with no byte pattern to check whose every place has a CDAL ID
    on the newest build but wasn't seen in use there: a review that says they search for their places makes them
    Likely works (site.same_places, "searches")."""
    from . import site, sourcedb  # site imports compat; keep this module light to import
    db = sourcedb.load(db_root)
    data = site.build_data(db)
    records = {r.get("nexus_id"): r for r in compat.load(db)}
    reviews = compat.code_reviews(db)
    index = json.loads((lib_root / "index.json").read_text(encoding="utf-8")).get("mods", {})
    newest = (data.get("builds") or [{}])[0].get("build")
    out = []
    for m in data.get("mods", []):
        cov = m.get("coverage") or {}
        status = (m.get("builds") or {}).get(newest, {}).get("status")
        searchable = cov.get("level") == "full" and not cov.get("changed") and status in site.NO_FORECAST
        if m.get("group") != "scanned" or (cov.get("level") not in ("nothing", "unrun") and not searchable):
            continue
        nid = compat.nexus_id((m.get("nexus") or "").rstrip("/"))
        rec = records.get(nid) or {}
        uploaded = compat.public_date(rec.get("newest_code_upload"))
        if nid is None or not uploaded or compat.code_review(reviews, rec):
            continue
        files = [lib_root / c["path"] for _, e in nexus.current_files(index.get(str(nid), {"files": {}}))
                 for c in e.get("code", []) if (not c.get("loader") or c.get("own"))
                 and not str(c["path"]).lower().endswith(".ct")]
        files = [f for f in files if f.is_file()]
        if files:
            out.append({"nexus_id": nid, "name": m.get("name", ""), "uploaded": uploaded, "files": files,
                        "downloads": (index.get(str(nid)) or {}).get("downloads", 0)})
    return sorted(out, key=lambda c: (-c["downloads"], c["nexus_id"]))


def _strings(blob: bytes) -> list[str]:
    seen, out = set(), []
    found = [m.group(0).decode("ascii") for m in STRINGS.finditer(blob)]
    found += [m.group(0).decode("utf-16-le") for m in WSTRINGS.finditer(blob)]
    for s in found:
        s = s.strip()
        if len(s) >= 6 and s not in seen and re.search(r"[A-Za-z]{3}", s) and not NOISE.match(s):
            seen.add(s)
            out.append(s)
    return out


def evidence(item: dict) -> tuple[str, bytes]:
    """(the evidence pack for the agents, every byte of the mod's files for checking their answer)."""
    blob, parts = b"", []
    folders = sorted({f.parent for f in item["files"]})
    for f in item["files"]:
        data = f.read_bytes()
        blob += data
        lines = _strings(data)
        parts.append(f"## Text in {f.name} ({len(data)} bytes, {len(lines)} lines kept"
                     + (f", the first {MAX_STRINGS} shown" if len(lines) > MAX_STRINGS else "") + ")\n")
        parts.append("\n".join(lines[:MAX_STRINGS]) + "\n")
    for d in folders:
        for f in sorted(d.iterdir()):
            if f.is_file() and f.suffix.lower() in TEXT_FILES and f.stat().st_size <= 200_000:
                text = f.read_bytes()
                blob += text
                parts.append(f"## {f.name} (beside the code)\n" + text.decode("utf-8", "replace")[:MAX_TEXT] + "\n")
    return "\n".join(parts), blob


def prompt(item: dict, pack: str) -> str:
    hows = "\n".join(f"- {k}: {v} (uses_game_code {str(compat.CODE_HOW[k]).lower()})"
                     for k, v in compat.CODE_HOW_TEXT.items())
    return f"""You review one Crimson Desert mod for CDAL, read-only. Decide from the evidence below whether the mod
uses the game's own code (CrimsonDesert.exe): hooks or patches functions in it, or finds places in it by byte
patterns, fixed addresses or class tables. Reading or writing game values in memory, hooking only Windows, DirectX
or input functions, loading other files or mods, or changing game files on disk does not count as using the
game's code.

Mod: {item['name']} (Nexus {item['nexus_id']}), newest code file uploaded {item['uploaded']}.

Answer with one fenced ```json block at the end:
{{"uses_game_code": true or false, "how": one of the values below, "evidence": "one sentence that names the file
and quotes, in double quotes, at most two strings exactly as they appear in the evidence, never an address, offset
or byte pattern", "confidence": "high", "medium" or "low"}}

The values of "how":
{hows}

Say "low" when the evidence doesn't settle it; such an answer waits for a person.

# Evidence (text extracted from the mod's files)

{pack}"""


def check(answer: dict | None, blob: bytes) -> tuple[dict | None, str]:
    """(the answer when it may be kept, else None; why not)."""
    if not isinstance(answer, dict):
        return None, "no JSON answer"
    how = answer.get("how")
    if how not in compat.CODE_HOW:
        return None, f"unknown how {how!r}"
    if answer.get("uses_game_code") is not compat.CODE_HOW[how]:
        return None, f"uses_game_code doesn't fit how {how}"
    if answer.get("confidence") not in ("high", "medium"):
        return None, f"confidence {answer.get('confidence')!r}"
    text = answer.get("evidence")
    if not isinstance(text, str) or not 20 <= len(text) <= 400 or BAD.search(text):
        return None, "the evidence sentence is missing, too long or names an address or pattern"
    for q in re.findall(r'"([^"]{3,})"', text):
        if q.encode() not in blob and q.encode("utf-16-le") not in blob:
            return None, f"quotes text that isn't in the mod's files: {q[:60]!r}"
    return {"uses_game_code": compat.CODE_HOW[how], "how": how, "evidence": text.strip()}, ""


Agent = Callable[[str, dict, Path, Path], tuple[int, str]]


def review(db_root: Path, lib_root: Path, settings: dict, limit: int, run: Agent | None = None,
           today: str | None = None, say: Callable[[str], None] = print) -> list[dict]:
    """Reviews up to `limit` candidates and writes the kept answers into db_root/compat-code-reviews.json.
    Returns the entries written. `run(engine, cfg, prompt_file, out_file)` runs one agent (tests pass a stand-in)."""
    work = lib_root / "reviews" / "code"
    work.mkdir(parents=True, exist_ok=True)
    today = today or date.today().isoformat()
    if run is None:
        def run(engine, cfg, p, out):
            return mod_review.run_agent(engine, cfg, p, out, work, [work], env=None)
    path = db_root / compat.CODE_REVIEWS
    data = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {"reviews": []}
    written = []
    for item in candidates(db_root, lib_root)[:limit]:
        pack, blob = evidence(item)
        p = work / f"{item['nexus_id']}-{today}.md"
        p.write_text(prompt(item, pack), encoding="utf-8")
        answers = []
        agents = [("analyst", settings["analyst"])] + ([("review", settings["review"])] if settings["review"]["enabled"] else [])
        for role, cfg in agents:
            code, text = run(cfg["engine"], cfg, p, work / f"{item['nexus_id']}-{today}-{role}.txt")
            answers.append(check(mod_review.last_json(text) if code == 0 else None, blob))
        kept = [a for a, _ in answers]
        if any(a is None for a in kept):
            say(f"{item['name']} ({item['nexus_id']}): left for a person: "
                + "; ".join(why for a, why in answers if a is None))
            continue
        if len({(a["uses_game_code"], a["how"]) for a in kept}) != 1:
            say(f"{item['name']} ({item['nexus_id']}): left for a person: the agents disagree "
                f"({', '.join(a['how'] for a in kept)})")
            continue
        entry = {"nexus_id": item["nexus_id"], "mod": item["name"], "file_uploaded": item["uploaded"],
                 **kept[0], "checked": today}
        entry = {k: entry[k] for k in ("nexus_id", "mod", "file_uploaded", "uses_game_code", "how", "checked", "evidence")}
        data["reviews"] = [e for e in data.get("reviews", []) if e.get("nexus_id") != item["nexus_id"]] + [entry]
        written.append(entry)
        say(f"{item['name']} ({item['nexus_id']}): {entry['how']}")
    if written:
        data["reviews"].sort(key=lambda e: e["nexus_id"])
        path.write_text(json.dumps(data, indent=1, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    return written
