"""The mod watch's automatic code reviews (cdal_tools.code_reviews): kept only when both agents agree and the
evidence quotes the mod's own files, never an address or byte pattern."""

import json

from cdal_tools import code_reviews, mod_review

BLOB = b"\x00MH_CreateHook\x00REFUSED: executable hash differs\x00Unsupported game build\x00FAILED patch: %s\x00"


def _answer(how="fixed", uses=True, evidence='Mod.asi checks the exe: "REFUSED: executable hash differs".',
            confidence="high"):
    return "Reasoning...\n```json\n" + json.dumps({"uses_game_code": uses, "how": how, "evidence": evidence,
                                                   "confidence": confidence}) + "\n```\n"


def test_check_keeps_only_a_checked_answer():
    ok, why = code_reviews.check(mod_review.last_json(_answer()), BLOB)
    assert ok == {"uses_game_code": True, "how": "fixed",
                  "evidence": 'Mod.asi checks the exe: "REFUSED: executable hash differs".'} and why == ""
    bad = [
        _answer(how="magic"),                                              # not a known how
        _answer(how="system_only"),                                        # uses_game_code true with a "none" how
        _answer(confidence="low"),                                         # not sure: a person decides
        _answer(evidence='Mod.asi patches the game at "0x1A2B3C".'),       # an address
        _answer(evidence='Mod.asi scans for "48 8B 05 ?? ?? ?? ??".'),     # a byte pattern
        _answer(evidence='Mod.asi says "This string is not in the file".'),  # a quote that isn't in its files
    ]
    # A log line's format string, quoted from the file, is fine.
    assert code_reviews.check(mod_review.last_json(_answer(evidence='Mod.asi logs "FAILED patch: %s".')), BLOB)[0]
    for text in bad:
        assert code_reviews.check(mod_review.last_json(text), BLOB)[0] is None, text
    assert code_reviews.check(None, BLOB)[0] is None


def test_review_writes_only_what_both_agents_agree_on(tmp_path, monkeypatch):
    lib = tmp_path / "lib"
    (lib / "m").mkdir(parents=True)
    code = lib / "m" / "Mod.asi"
    code.write_bytes(BLOB)
    items = [{"nexus_id": n, "name": f"Mod {n}", "uploaded": "2026-11-20T10:00:00Z", "files": [code], "downloads": 1}
             for n in (1, 2, 3)]
    monkeypatch.setattr(code_reviews, "candidates", lambda db, lib: items)
    answers = {("1", "analyst"): _answer(), ("1", "review"): _answer(),
               ("2", "analyst"): _answer(), ("2", "review"): _answer(how="byte_patch", evidence='Mod.asi has "MH_CreateHook".'),
               ("3", "analyst"): _answer(), ("3", "review"): "no json here"}

    def run(engine, cfg, prompt, out):
        nid, role = out.stem.split("-")[0], out.stem.split("-")[-1]
        assert "Mod.asi" in prompt.read_text(encoding="utf-8")  # the pack holds the file's own text
        return 0, answers[(nid, role)]

    settings = mod_review.defaults()
    settings["review"]["enabled"] = True
    db = tmp_path / "db"
    db.mkdir()
    said = []
    written = code_reviews.review(db, lib, settings, 5, run=run, today="2026-11-22", say=said.append)
    assert [e["nexus_id"] for e in written] == [1]
    data = json.loads((db / "compat-code-reviews.json").read_text(encoding="utf-8"))
    assert data["reviews"] == [{"nexus_id": 1, "mod": "Mod 1", "file_uploaded": "2026-11-20T10:00:00Z",
                                "uses_game_code": True, "how": "fixed", "checked": "2026-11-22",
                                "evidence": 'Mod.asi checks the exe: "REFUSED: executable hash differs".'}]
    assert any("disagree" in s for s in said) and any("no JSON answer" in s for s in said)
