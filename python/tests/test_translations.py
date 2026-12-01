"""Translations stay in step with English (docs/maintainers/TRANSLATING.md).

Every language file records a hash of the English text it was translated from. A pull request that changes an
English text without translating it again fails here, as does a missing or extra key, a changed placeholder, or a
translated guide whose English changed.
"""
import json
import shutil
from html.parser import HTMLParser
from pathlib import Path

import pytest

from cdal_tools import i18n, site

REPO = Path(__file__).resolve().parents[2]
CATALOGS = {
    "status page": REPO / "python" / "cdal_tools" / "site_locales",
    "CDAL Studio": REPO / "studio" / "locales",
}


@pytest.mark.parametrize("name", sorted(CATALOGS))
def test_catalogs_are_complete_and_current(name):
    problems = i18n.problems(CATALOGS[name])
    assert not problems, f"{name} translations:\n" + "\n".join(problems)


def test_studio_en_json_has_exactly_the_texts_in_studios_source():
    """Studio's key is the English text, so en.json is every t(), tn() and tr() text in the app and the Rust core."""
    used = i18n.studio_texts(REPO / "studio")
    en = i18n.texts(i18n.read(CATALOGS["CDAL Studio"] / "en.json"))
    base = {k for k in en if not i18n.PLURAL.search(k)}
    assert sorted(set(used) - base) == [], "add these to studio/locales/en.json (and every language)"
    assert sorted(base - set(used)) == [], "no screen uses these any more: remove them from every studio/locales file"
    assert [k for k in base if en[k] != k] == [], "in studio/locales/en.json each text is its own key"
    plural = {i18n.PLURAL.sub("", k) for k in en if i18n.PLURAL.search(k)}
    assert plural == {k for k, counted in used.items() if counted}, "each tn() text needs a \"<text>#one\" form"


def test_studio_texts_reads_rust_escapes_and_js_strings(tmp_path):
    (tmp_path / "app" / "src").mkdir(parents=True)
    (tmp_path / "core" / "src").mkdir(parents=True)
    (tmp_path / "app" / "src" / "A.svelte").write_text('{t("Say \\"hi\\"")} {tn("{n} files", n)} {at("no")}', "utf-8")
    (tmp_path / "core" / "src" / "a.rs").write_text(
        'fn f() { tr("bin64\\\\CDAL \\\n        next", &[]); }\n#[cfg(test)]\nmod t { fn g() { tr("test only", &[]); } }',
        "utf-8")
    assert i18n.studio_texts(tmp_path) == {'Say "hi"': False, "{n} files": True, "bin64\\CDAL next": False}
    # The app's own commands show their errors and notes in the window too.
    (tmp_path / "app" / "src-tauri" / "src").mkdir(parents=True)
    (tmp_path / "app" / "src-tauri" / "src" / "lib.rs").write_text('fn g() { tr("Scan first.", &[]); }', "utf-8")
    assert "Scan first." in i18n.studio_texts(tmp_path)


GUIDES = REPO / "docs" / "guides"
TRANSLATED_GUIDES = {"ENROLL.md", "GAME_UPDATES.md", "PORTING_GUIDE.md", "QUICKSTART.md", "STUDIO.md"}


def test_translated_guides_are_current_and_only_the_author_guides():
    langs = sorted(p.name for p in GUIDES.iterdir() if p.is_dir() and p.name != "img")
    assert set(langs) <= set(i18n.languages(CATALOGS["status page"])), "a guide folder for a language with no catalog"
    assert i18n.markdown_problems(GUIDES, langs) == []
    for lang in langs:
        names = {p.name for p in (GUIDES / lang).glob("*.md")}
        assert names <= TRANSLATED_GUIDES, f"docs/guides/{lang}: only {sorted(TRANSLATED_GUIDES)} are translated"
        for p in (GUIDES / lang).glob("*.md"):
            # The honesty note: a quote near the top that says it was translated and links the English page.
            top = p.read_text(encoding="utf-8").splitlines()[:6]
            assert any(l.startswith("> ") and f"](../{p.name}" in l for l in top), f"{lang}/{p.name} needs the note"


def test_a_translated_section_goes_stale_only_when_its_own_english_changes(tmp_path):
    shutil.copytree(GUIDES / "fr", tmp_path / "fr")
    english = (GUIDES / "QUICKSTART.md").read_text(encoding="utf-8")
    (tmp_path / "QUICKSTART.md").write_text(english.replace("## Plugin authors\n", "## Plugin authors\n\nNew line.\n"), "utf-8")
    for name in TRANSLATED_GUIDES - {"QUICKSTART.md"}:
        shutil.copy(GUIDES / name, tmp_path / name)
    assert i18n.markdown_problems(tmp_path, ["fr"]) == [], "a change outside the players' part"
    (tmp_path / "QUICKSTART.md").write_text(english.replace("### Install CDAL\n", "### Install CDAL\n\nNew line.\n"), "utf-8")
    problems = i18n.markdown_problems(tmp_path, ["fr"])
    assert len(problems) == 1 and "QUICKSTART.md#players changed" in problems[0]


def test_a_changed_english_text_makes_its_translations_stale(tmp_path):
    folder = tmp_path / "locales"
    shutil.copytree(CATALOGS["status page"], folder)
    en = json.loads((folder / "en.json").read_text(encoding="utf-8"))
    en["page_title"] = "CDAL mod status, renamed"
    del en["search"]
    en["new_key"] = "Something {n}"
    (folder / "en.json").write_text(json.dumps(en), encoding="utf-8")
    fr = json.loads((folder / "fr.json").read_text(encoding="utf-8"))
    fr["empty"] = "Aucun mod {n}"
    (folder / "fr.json").write_text(json.dumps(fr), encoding="utf-8")
    problems = "\n".join(i18n.problems(folder))
    assert "fr.json: page_title is stale" in problems
    assert "fr.json: new_key is missing" in problems
    assert "fr.json: search isn't in en.json any more" in problems
    assert "fr.json: empty must use the same placeholders as English" in problems


def test_pseudo_language_is_a_third_longer_and_keeps_placeholders():
    text = "Show mods without CDAL IDs ({n})"
    out = i18n.pseudo(text)
    assert "{n}" in out and len(out) >= len(text) * 4 // 3
    assert i18n.fill(out, n=3).count("3") == 1


class _Page(HTMLParser):
    def __init__(self):
        super().__init__()
        self.lang = None
        self.alternates = {}
        self.switcher = []

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == "html":
            self.lang = a.get("lang")
        if tag == "link" and a.get("rel") == "alternate":
            self.alternates[a["hreflang"]] = a["href"]
        if tag == "a" and ("hreflang" in a or "aria-current" in a) and "lang" in a:
            self.switcher.append(a)


def test_every_language_page_has_lang_hreflang_switcher_and_the_machine_note(tmp_path):
    from test_tools import _enroll_db
    from cdal_tools import mods, sourcedb

    root = _enroll_db(tmp_path)
    db = sourcedb.load(root)
    path = root.parent / "docs" / "reference" / "mods.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(mods.mods_json(db, mods.load(db)), encoding="utf-8")
    folder = tmp_path / "site"
    site.write(db, folder)
    assert {p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file()} == site.output_files()
    assert len(site.LANGUAGES) >= 2 and site.LANGUAGES[0] == "en"
    data = site.build_data(db)
    lua_api = site.lua_api_data()
    for lang in site.LANGUAGES:
        for page, html in (("index.html", site.render(data, lang)),
                           ("game-builds.html", site.render_builds(data, lang)),
                           ("lua-api.html", site.render_lua_api(lua_api, lang))):
            parsed = _Page()
            parsed.feed(html)
            assert parsed.lang == lang
            assert set(parsed.alternates) == set(site.LANGUAGES) | {"x-default"}
            assert parsed.alternates["en"] == site.SITE_URL + ("" if page == "index.html" else page)
            current = [a for a in parsed.switcher if "aria-current" in a]
            assert [a["lang"] for a in current] == [lang] and len(parsed.switcher) == len(site.LANGUAGES)
            note = i18n.load(site.LOCALES, lang)["english_page"]
            assert (f'hreflang="en">{note}</a>' in html) == (lang != "en"), (lang, page)
            assert "http-equiv" not in html and "location.replace" not in html  # no automatic redirect
        texts = json.loads(site.render(data, lang).split('<script type="application/json" id="l10n">', 1)[1].split("</script>", 1)[0])
        assert texts["saved"] == i18n.load(site.LOCALES, lang)["js_saved"]


def html_block(path: Path) -> str:
    html = path.read_text(encoding="utf-8")
    return html.split('<script type="application/json" id="l10n">', 1)[1].split("</script>", 1)[0]


def test_the_pseudo_language_renders_every_text(tmp_path):
    from test_tools import _enroll_db
    from cdal_tools import mods, sourcedb

    root = _enroll_db(tmp_path)
    db = sourcedb.load(root)
    path = root.parent / "docs" / "reference" / "mods.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(mods.mods_json(db, mods.load(db)), encoding="utf-8")
    data = site.build_data(db, latest_game_version="9.0")
    html = site.render(data, i18n.PSEUDO)
    assert html.count("~]") > 50
    assert "~]" in site.render_builds(data, i18n.PSEUDO)
