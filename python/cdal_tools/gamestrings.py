"""Every string the game's code uses, in every encoding the game stores text in, and the code that uses it.

Crimson Desert keeps its developer messages in Korean. They name the systems, tables and fields a function
works on ("InventoryInfo의 _maxSlot를 읽어들이는데 실패했다": failed to read InventoryInfo's _maxSlot), so a
string is often the fastest way to find a function no mod has used yet. The text comes in three forms:

- ASCII and UTF-8 (NUL-terminated): log, assert and table-loader messages. About 11,000 Korean UTF-8
  strings on 1.0.0.3663.
- UTF-16LE (two NUL bytes at the end, `L"..."` in the source): editor and script descriptions, such as the
  condition functions' help text ("[...] CheckElementalMaterialStateSuccess(ElementalStatType, ...)"). About
  1,200 Korean UTF-16 strings on 1.0.0.3663, many returned by a one-instruction getter in a vtable.
- CP949 / EUC-KR (the old Korean Windows code page): checked, because older code and data use it. None of
  the strings code points at on 1.0.0.3663 is CP949, but the check stays so a build that adds some shows
  them.

Only text that code points at counts (a `lea r64, [rip+disp32]` to it): a byte run that only looks like
Korean in UTF-16 or CP949 is common in packed data, and nothing in the code uses it. Each string keeps
the instructions that use it, so the caller can name the function, its class (when the function is a vtable
slot) and the CDAL ID there, if any.
"""

from __future__ import annotations

import re
import struct
from collections import defaultdict
from dataclasses import dataclass, field

from . import pe

ENCODINGS = ("ascii", "utf-8", "utf-16-le", "cp949")
MIN_CHARS = 4
MAX_BYTES = 4096

# Korean syllables that appear in almost every real Korean sentence (particles and verb endings). A run of
# random bytes decoded as UTF-16 or CP949 gives random syllables, which rarely include these.
_COMMON = set("다니이는을를에가한습지하서로수없있되않입요기어된할것정보의도와과")


def _syllable(c: str) -> bool:
    return "\uac00" <= c <= "\ud7a3"


def has_korean(text: str) -> bool:
    return any(_syllable(c) or "\u3131" <= c <= "\u318e" for c in text)


def _plain(c: str) -> bool:
    return " " <= c <= "~" or c in "\t\r\n"


def looks_korean(text: str) -> bool:
    """Real Korean text, not bytes that happen to decode to Hangul: at least two syllables, almost nothing
    but Hangul and printable ASCII, and at least one of the common particles or endings."""
    n = sum(_syllable(c) for c in text)
    if n < 2:
        return False
    ok = sum(_syllable(c) or _plain(c) for c in text)
    if ok < 0.97 * len(text) or not any(c in _COMMON for c in text):
        return False
    # a run of consecutive syllables (a lookup table of the alphabet) is not a message
    return n >= 4 or " " in text or any(c.isascii() and c.isalpha() for c in text)


def _ascii_text(text: str) -> bool:
    return len(text) >= MIN_CHARS and all(_plain(c) for c in text) and any(c.isalnum() for c in text)


def decode(data: bytes, rva: int) -> tuple[str, str] | None:
    """(encoding, text) of the string at `rva`, or None when no encoding gives real text."""
    end = data.find(b"\0", rva, rva + MAX_BYTES)
    if end > rva:
        raw = data[rva:end]
        if max(raw) < 0x80:
            text = raw.decode("ascii")
            if _ascii_text(text):
                return "ascii", text
        else:
            try:
                text = raw.decode("utf-8")
            except UnicodeDecodeError:
                text = None
            if text is not None:
                if len(text) >= 2 and all(_plain(c) or ord(c) >= 0xA0 for c in text):
                    return "utf-8", text
            else:
                try:
                    text = raw.decode("cp949")
                except UnicodeDecodeError:
                    text = None
                wide = _wide_at(data, rva)
                if wide is not None:
                    return "utf-16-le", wide
                if text is not None and looks_korean(text):
                    return "cp949", text
    wide = _wide_at(data, rva)
    if wide is not None:
        return "utf-16-le", wide
    return None


def _wide_at(data: bytes, rva: int) -> str | None:
    """The UTF-16LE string at `rva` when it is real text (ASCII or Korean), else None."""
    if rva % 2:
        return None
    end = rva
    limit = min(rva + MAX_BYTES, len(data) - 1)
    while end < limit and (data[end] or data[end + 1]):
        end += 2
    if end - rva < 2 * MIN_CHARS or end >= limit:
        return None
    try:
        text = data[rva:end].decode("utf-16-le")
    except UnicodeDecodeError:
        return None
    if _ascii_text(text):
        return text
    if looks_korean(text):
        return text
    return None


@dataclass
class GameString:
    rva: int
    encoding: str
    text: str
    refs: list[int] = field(default_factory=list)    # the instructions that point at it

    @property
    def korean(self) -> bool:
        return has_korean(self.text)


def code_references(img: pe.Image) -> dict[int, list[int]]:
    """{target: [instruction RVA, ...]} for every `lea r64, [rip+disp32]` into a non-executable section."""
    import numpy as np

    data = img.data
    readonly = [(s.rva, min(s.rva + s.size, len(data))) for s in img.sections if not s.executable]
    out: dict[int, list[int]] = defaultdict(list)
    for s in img.sections:
        if not s.executable:
            continue
        lo, hi = s.rva, min(s.rva + s.size, len(data))
        if hi - lo < 8:
            continue
        buf = np.frombuffer(data, dtype=np.uint8, count=hi - lo, offset=lo)
        pos = np.nonzero(buf[1: len(buf) - 6] == 0x8D)[0].astype(np.int64) + 1
        rex, modrm = buf[pos - 1], buf[pos + 1]
        pos = pos[((rex & 0xF8) == 0x48) & ((modrm & 0xC7) == 0x05)]
        if not len(pos):
            continue
        d = buf[pos[:, None] + np.arange(2, 6)].astype(np.int64)
        d = d[:, 0] | (d[:, 1] << 8) | (d[:, 2] << 16) | (d[:, 3] << 24)
        d = np.where(d >= 1 << 31, d - (1 << 32), d)
        at = pos - 1 + lo
        tgt = at + 7 + d
        ok = np.zeros(len(tgt), dtype=bool)
        for a, b in readonly:
            ok |= (tgt >= a) & (tgt < b)
        for t, a in zip(tgt[ok].tolist(), at[ok].tolist()):
            out[t].append(a)
    return out


def scan(img: pe.Image, refs: dict[int, list[int]] | None = None) -> list[GameString]:
    """Every string code points at, by address. A string must start at its first byte (the byte before it is
    NUL, or the target is aligned), so a pointer into the middle of a message doesn't count twice."""
    data = img.data
    refs = code_references(img) if refs is None else refs
    out = []
    for t in sorted(refs):
        if t and data[t - 1] != 0:
            continue
        got = decode(data, t)
        if got is None:
            continue
        enc, text = got
        out.append(GameString(t, enc, text, sorted(refs[t])))
    return out


def search(strings: list[GameString], terms: list[str], korean_only: bool = False,
           encodings: tuple[str, ...] | None = None) -> list[GameString]:
    """The strings that contain any of `terms` (case-insensitive; Korean terms work as typed)."""
    low = [t.lower() for t in terms if t]
    out = []
    for s in strings:
        if encodings and s.encoding not in encodings:
            continue
        if korean_only and not s.korean:
            continue
        if low and not any(t in s.text.lower() for t in low):
            continue
        out.append(s)
    return out


def counts(strings: list[GameString]) -> dict[str, dict[str, int]]:
    """{encoding: {"all": n, "korean": n}}."""
    out = {e: {"all": 0, "korean": 0} for e in ENCODINGS}
    for s in strings:
        out[s.encoding]["all"] += 1
        out[s.encoding]["korean"] += s.korean
    return out


# The identifiers in a message (InventoryInfo, _maxSlot, LockOnPreset): what the message is about.
_IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]{3,}")
_WORDS = {"File", "Line", "Type", "Name", "Key", "Count", "Data", "Index", "Value", "true", "false", "NULL",
          "nullptr", "Error", "Warning", "Fail", "Failed", "Info", "This", "with", "from", "that", "have",
          "Check", "Load", "Preset", "String", "Table", "List", "Size", "Path"}


def topics(text: str) -> list[str]:
    """The CamelCase type and member names a message mentions."""
    out = []
    for w in _IDENT.findall(text):
        if w in _WORDS or w.isupper() or w.islower() and not w.startswith("_"):
            continue
        if w.startswith("_") or sum(c.isupper() for c in w) >= 2:
            out.append(w)
    return out


class Owners:
    """Who uses an instruction: the function (exception table, else the int3 padding before it), the vtable
    slots that point at that function, and the CDAL ID there on this build."""

    def __init__(self, img: pe.Image, db=None):
        from . import disasm, rtti
        from .pattern import header_base
        from .request import Functions

        self.img = img
        self.funcs = Functions(img)
        self.build, self.names, self.inside = disasm.id_names(db, img) if db is not None else (None, {}, None)
        base = header_base(img)
        self.slots: dict[int, list[tuple[str, int]]] = defaultdict(list)
        for c in rtti.dump(img):
            for v in c.vtables:
                for k in range(v.slots):
                    p = struct.unpack_from("<Q", img.data, v.rva + 8 * k)[0] - base
                    self.slots[p].append((c.name, k))

    def function(self, at: int) -> tuple[int | None, bool]:
        """(function start, from the exception table?)"""
        f = self.funcs.containing(at)
        if f is not None:
            return f, True
        from .disasm import function_start
        return function_start(self.img, at), False

    def id_at(self, f: int | None, at: int) -> str | None:
        if f is not None and f in self.names:
            return self.names[f]
        if at in self.names:
            return self.names[at]
        return self.inside(at) if self.inside else None

    def describe(self, at: int) -> dict:
        f, table = self.function(at)
        slots = self.slots.get(f, []) if f is not None else []
        return {"at": at, "function": f, "exception_table": table,
                "classes": [f"{c} slot {k}" for c, k in slots[:4]] + (["..."] if len(slots) > 4 else []),
                "id": self.id_at(f, at)}


def _sort_key(s: GameString):
    return (s.encoding, s.rva)


def as_rows(strings: list[GameString], owners: Owners, limit: int | None = None) -> list[dict]:
    rows = []
    for s in sorted(strings, key=_sort_key)[:limit]:
        rows.append({"rva": s.rva, "encoding": s.encoding, "korean": s.korean, "text": s.text,
                     "users": [owners.describe(a) for a in s.refs[:8]], "uses": len(s.refs)})
    return rows


def render(rows: list[dict], total: int, width: int = 160) -> str:
    lines = [f"; {total} string(s)" + (f", first {len(rows)} shown" if len(rows) < total else "")]
    for r in rows:
        text = r["text"].replace("\n", "\\n").replace("\r", "\\r")
        if len(text) > width:
            text = text[:width] + "..."
        lines.append(f"0x{r['rva']:08X}  {r['encoding']:<9} \"{text}\"")
        for u in r["users"]:
            f = u["function"]
            where = f"function 0x{f:X}" if f is not None else "no function"
            if f is not None and not u["exception_table"]:
                where += " (not in the exception table: start from the int3 padding)"
            cls = f", {', '.join(u['classes'])}" if u["classes"] else ""
            ident = u["id"] or "no CDAL ID"
            lines.append(f"    0x{u['at']:08X}  {where}{cls}  [{ident}]")
        if r["uses"] > len(r["users"]):
            lines.append(f"    ... {r['uses'] - len(r['users'])} more")
    return "\n".join(lines) + "\n"


def by_function(strings: list[GameString], owners: Owners) -> dict[int, list[GameString]]:
    out: dict[int, list[GameString]] = defaultdict(list)
    for s in strings:
        seen = set()
        for a in s.refs:
            f, _ = owners.function(a)
            if f is not None and f not in seen:
                seen.add(f)
                out[f].append(s)
    return out
