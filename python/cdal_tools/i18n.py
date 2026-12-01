"""Translations: one flat JSON catalog per language, the same format in CDAL-dev and crimson-discord.

A catalog maps a key to a text with `{name}` placeholders. `en.json` is the source. Every other language file also
has `"@source"`: for each key, `source_hash()` of the English text it was translated from. `check()` fails when
English changed and a translation did not (the hash no longer matches), when keys or placeholders differ, or when
a text is over a length limit. So the pull request that changes English updates every language in the same pull
request (docs/maintainers/TRANSLATING.md).

Markdown translations (docs/guides/<lang>/*.md) start with `<!-- translated from <file> @ <hash> -->`, the hash of
the whole English file (`markdown_problems`).
"""

from __future__ import annotations

import hashlib
import json
import re
from pathlib import Path

SOURCE = "en"
META = "@source"
PLURAL = re.compile(r"#(zero|one|two|few|many|other)\Z")  # Studio: "<text>#one", a plural form (Intl.PluralRules)
PSEUDO = "pseudo"  # for development: every text a third longer, to catch clipped buttons before German does
PLACEHOLDER = re.compile(r"\{([a-z_][a-z0-9_]*)\}")
# A translated guide's first line: the English file, optionally one of its "## " sections by anchor, and the hash.
MD_HEADER = re.compile(r"\A<!-- translated from ([^\s#]+)(?:#([\w-]+))? @ ([0-9a-f]{8}) -->\n")


def source_hash(text: str) -> str:
    return hashlib.sha256(text.encode("utf-8")).hexdigest()[:8]


def read(path: str | Path) -> dict:
    doc = json.loads(Path(path).read_text(encoding="utf-8"))
    if not isinstance(doc, dict):
        raise ValueError(f"{path}: a catalog is one JSON object")
    return doc


def texts(doc: dict) -> dict[str, str]:
    return {k: v for k, v in doc.items() if not k.startswith("@")}


def languages(folder: str | Path) -> list[str]:
    """The languages a folder has a catalog for, English first."""
    names = sorted(p.stem for p in Path(folder).glob("*.json"))
    return [SOURCE] + [n for n in names if n != SOURCE]


def pseudo(text: str) -> str:
    """A third longer, placeholders kept, so a clipped button shows up in English layouts."""
    parts = PLACEHOLDER.split(text)
    out = []
    for i, part in enumerate(parts):
        out.append("{" + part + "}" if i % 2 else part)
    body = "".join(out)
    return "[" + body + " " + "~" * max(1, len(text) // 3) + "]"


def load(folder: str | Path, lang: str) -> dict[str, str]:
    """English, overlaid with `lang`'s texts (a missing key falls back to English; check() reports it)."""
    folder = Path(folder)
    base = texts(read(folder / f"{SOURCE}.json"))
    if lang == SOURCE:
        return base
    if lang == PSEUDO:
        return {k: pseudo(v) for k, v in base.items()}
    return {**base, **texts(read(folder / f"{lang}.json"))}


def fill(template: str, **values) -> str:
    """`{name}` replaced by values; an unknown placeholder raises KeyError so a typo fails a test."""
    return PLACEHOLDER.sub(lambda m: str(values[m.group(1)]), template)


def stamp(english: dict[str, str], translated: dict[str, str]) -> dict:
    """A language file's content: the texts in English's key order, and the hash of each English text."""
    keys = [k for k in english if k in translated]
    return {META: {k: source_hash(english[k]) for k in keys}, **{k: translated[k] for k in keys}}


def problems(folder: str | Path, limits: dict[str, int] | None = None) -> list[str]:
    """Everything wrong with the catalogs in `folder`, in plain words."""
    folder = Path(folder)
    out = []
    en = texts(read(folder / f"{SOURCE}.json"))
    for key, text in en.items():
        if not isinstance(text, str) or not text:
            out.append(f"{SOURCE}.json: {key} must be a non-empty text")
    for lang in languages(folder)[1:]:
        doc = read(folder / f"{lang}.json")
        tr, meta = texts(doc), doc.get(META, {})
        name = f"{lang}.json"
        for key in sorted(set(en) - set(tr)):
            if not PLURAL.search(key):  # "<text>#one": only languages with that plural form need it
                out.append(f"{name}: {key} is missing; translate it")
        for key in sorted(set(tr) - set(en)):
            out.append(f"{name}: {key} isn't in {SOURCE}.json any more; remove it")
        for key in sorted(set(en) & set(tr)):
            if not isinstance(tr[key], str) or not tr[key]:
                out.append(f"{name}: {key} must be a non-empty text")
                continue
            if meta.get(key) != source_hash(en[key]):
                out.append(f"{name}: {key} is stale: the English text changed; translate it again and update "
                           f"{META} (source_hash)")
            if set(PLACEHOLDER.findall(tr[key])) != set(PLACEHOLDER.findall(en[key])):
                out.append(f"{name}: {key} must use the same placeholders as English: "
                           + ", ".join("{" + p + "}" for p in sorted(set(PLACEHOLDER.findall(en[key])))))
    for lang in languages(folder):
        tr = texts(read(folder / f"{lang}.json"))
        for prefix, limit in (limits or {}).items():
            for key, text in tr.items():
                if key.startswith(prefix) and isinstance(text, str) and len(text) > limit:
                    out.append(f"{lang}.json: {key} is {len(text)} characters, over the limit of {limit}")
    return out


def _anchor(heading: str) -> str:
    return re.sub(r"[^\w\- ]", "", heading.strip().lower()).replace(" ", "-")


def markdown_source(source: Path, section: str | None) -> str | None:
    """The English a guide was translated from: the whole file, or the "## " section with that anchor (up to the
    next "## " heading). None when the file or the section doesn't exist."""
    if not source.is_file():
        return None
    text = source.read_text(encoding="utf-8")
    if not section:
        return text
    lines = text.splitlines(keepends=True)
    start = next((i for i, l in enumerate(lines) if l.startswith("## ") and _anchor(l[3:]) == section), None)
    if start is None:
        return None
    end = next((i for i in range(start + 1, len(lines)) if lines[i].startswith("## ")), len(lines))
    return "".join(lines[start:end])


def markdown_problems(english_dir: str | Path, langs: list[str]) -> list[str]:
    """Translated guides (`<english_dir>/<lang>/<file>.md`) whose English changed after they were translated."""
    english_dir = Path(english_dir)
    out = []
    for lang in langs:
        for path in sorted((english_dir / lang).glob("*.md")):
            m = MD_HEADER.match(path.read_text(encoding="utf-8"))
            if not m:
                out.append(f"{lang}/{path.name}: must start with <!-- translated from {path.name} @ <hash> -->")
                continue
            ref = m.group(1) + (f"#{m.group(2)}" if m.group(2) else "")
            english = markdown_source(english_dir / m.group(1), m.group(2))
            if english is None:
                out.append(f"{lang}/{path.name}: translated from {ref}, which doesn't exist")
            elif source_hash(english) != m.group(3):
                out.append(f"{lang}/{path.name}: stale: {ref} changed; translate the change, then run python -m "
                           f"cdal_tools translations --guide docs/guides/{lang}/{path.name} (the new hash is "
                           f"{source_hash(english)})")
    return out


# Studio: the key is the English text. These find every t("..."), tn("...") (app) and tr("...") (Rust core) call.
_JS_CALL = re.compile(r'(?<![\w.$])(tn?)\(\s*"((?:[^"\\\n]|\\.)*)"')
_RS_CALL = re.compile(r'(?<![\w.:])(tr)\(\s*"((?:[^"\\]|\\.)*)"', re.S)
_RS_ESCAPE = re.compile(r'\\(\n\s*|u\{([0-9a-fA-F]+)\}|.)')
_RS_SIMPLE = {"n": "\n", "t": "\t", "r": "\r", "0": "\0", "\\": "\\", '"': '"', "'": "'"}


def _rust_unescape(body: str) -> str:
    def one(m: re.Match) -> str:
        if m.group(1).startswith("\n"):
            return ""
        if m.group(2):
            return chr(int(m.group(2), 16))
        return _RS_SIMPLE[m.group(1)]
    return _RS_ESCAPE.sub(one, body)


def studio_page_words(studio: str | Path) -> dict[str, int]:
    """The words of English text each Studio page (studio/app/src/pages/<Page>.svelte) can show, by page."""
    out = {}
    for path in sorted((Path(studio) / "app" / "src" / "pages").glob("*.svelte")):
        found = {json.loads('"' + m.group(2).replace("\\'", "'") + '"') for m in _JS_CALL.finditer(path.read_text(encoding="utf-8"))}
        out[path.stem] = sum(len(t.split()) for t in found)
    return out


def studio_texts(studio: str | Path) -> dict[str, bool]:
    """Every text Studio translates, from its source: {english text: True when tn() counts it}."""
    studio = Path(studio)
    out: dict[str, bool] = {}
    for path in sorted((studio / "app" / "src").rglob("*")):
        if path.suffix not in (".svelte", ".ts") or path.name == "i18n.svelte.ts":
            continue
        for m in _JS_CALL.finditer(path.read_text(encoding="utf-8")):
            text = json.loads('"' + m.group(2).replace("\\'", "'") + '"')
            out[text] = out.get(text, False) or m.group(1) == "tn"
    # The Rust core, and the app's own commands (studio/app/src-tauri/src), whose errors and notes the window shows.
    rust = sorted((studio / "core" / "src").glob("*.rs")) + sorted((studio / "app" / "src-tauri" / "src").glob("*.rs"))
    for path in rust:
        if path.name == "i18n.rs":
            continue
        code = path.read_text(encoding="utf-8").split("#[cfg(test)]")[0]
        for m in _RS_CALL.finditer(code):
            out.setdefault(_rust_unescape(m.group(2)), False)
    return out
