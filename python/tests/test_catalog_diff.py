import json
import subprocess
from pathlib import Path

from cdal_tools import catalog_diff


def _commit(repo: Path, doc: dict, msg: str) -> str:
    f = repo / "docs" / "reference" / "ids.json"
    f.parent.mkdir(parents=True, exist_ok=True)
    f.write_text(json.dumps(doc, indent=1), encoding="utf-8")
    subprocess.run(["git", "-C", str(repo), "add", "-A"], check=True)
    subprocess.run(["git", "-C", str(repo), "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-qm", msg],
                   check=True)
    return subprocess.run(["git", "-C", str(repo), "rev-parse", "HEAD"], capture_output=True, text=True,
                          check=True).stdout.strip()


def test_only_credit_changes_need_no_rebuild(tmp_path):
    subprocess.run(["git", "init", "-q", str(tmp_path)], check=True)
    base = {"ids": [{"id": 1, "name": "A::B", "credit": {"found_by": "mod", "mod_scan": ["One"]}}]}
    a = _commit(tmp_path, base, "a")
    base["ids"][0]["credit"]["mod_scan"].append("Two")
    b = _commit(tmp_path, base, "credits")
    assert not catalog_diff.changed(tmp_path, a, b)
    assert catalog_diff.main([str(tmp_path), a, b]) == 0
    base["ids"][0]["name"] = "A::C"
    c = _commit(tmp_path, base, "rename")
    assert catalog_diff.changed(tmp_path, b, c) and catalog_diff.main([str(tmp_path), b, c]) == 1
    assert catalog_diff.changed(tmp_path, "0000000", c)  # an unknown commit: rebuild
