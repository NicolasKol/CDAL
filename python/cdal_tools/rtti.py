"""Class dumper: every class with MSVC x64 RTTI, its vtables, their slot counts and its base classes.

The layout it reads (all fields are 32-bit RVAs unless noted):
  TypeDescriptor           +0 type_info vtable (pointer), +8 spare, +16 decorated name ".?AVName@ns@@"
  CompleteObjectLocator    signature (1), offset of the subobject, ctor displacement offset,
                           TypeDescriptor, ClassHierarchyDescriptor, its own RVA
  vtable                   slot -1 holds the locator's address, slots 0.. the virtual functions
  ClassHierarchyDescriptor signature, attributes, number of bases, BaseClassArray
  BaseClassArray           BaseClassDescriptors, the class itself first, then its bases depth first
  BaseClassDescriptor      TypeDescriptor, number of bases it contains, mdisp, pdisp, vdisp, attributes, CHD
"""

from __future__ import annotations

import re
import struct
from bisect import bisect_right
from dataclasses import dataclass, field
from itertools import compress

from .pattern import RTTI_NAME, header_base
from .pe import Image

# Any decorated type name. Names of function-local types end in "@Z@" or "XZ@", not "@@", and
# template names can run to hundreds of characters.
_TYPE_NAME = re.compile(rb"\.\?A[UV][\x21-\x7E]{1,4096}\x00")
MAX_SLOTS = 4096
MAX_BASES = 1024


@dataclass
class VTable:
    rva: int
    offset: int  # where this subobject starts in the complete object; 0 for the primary vtable
    slots: int   # leading entries that point into executable sections
    locator: int


@dataclass
class Base:
    type: str
    offset: int   # mdisp: where the base starts in the class (for a virtual base, inside the vbase)
    direct: bool
    virtual: bool

    @property
    def name(self) -> str:
        return demangle(self.type)


@dataclass
class Class:
    type: str
    descriptor: int
    vtables: list[VTable] = field(default_factory=list)
    bases: list[Base] = field(default_factory=list)

    @property
    def name(self) -> str:
        return demangle(self.type)

    @property
    def is_struct(self) -> bool:
        return self.type.startswith(".?AU")

    @property
    def primary(self) -> VTable | None:
        """The offset-0 vtable, when there is exactly one (what an rtti signature resolves to)."""
        p = [v for v in self.vtables if v.offset == 0]
        return p[0] if len(p) == 1 else None


_PRIMITIVES = {"C": "signed char", "D": "char", "E": "unsigned char", "F": "short", "G": "unsigned short",
               "H": "int", "I": "unsigned int", "J": "long", "K": "unsigned long", "M": "float", "N": "double",
               "O": "long double", "X": "void"}
_EXTENDED = {"N": "bool", "J": "__int64", "K": "unsigned __int64", "W": "wchar_t", "S": "char16_t",
             "U": "char32_t", "Q": "char8_t"}
_CV = {"A": "", "B": "const ", "C": "volatile ", "D": "const volatile "}


class _Unsupported(Exception):
    pass


class _Demangler:
    """The part of MSVC's name mangling that RTTI type names use: names, namespaces, templates and their
    arguments (types, pointers, references, integers). Function-local types and function types are not
    handled. Back-references: digits 0-9 stand for the first ten names of the current scope, and each
    template's arguments are their own scope, which starts with the template's name."""

    def __init__(self, text: str):
        self.s, self.i, self.names = text, 0, []

    def peek(self, n: int = 1) -> str:
        return self.s[self.i:self.i + n]

    def take(self, n: int = 1) -> str:
        if self.i + n > len(self.s):
            raise _Unsupported
        t = self.s[self.i:self.i + n]
        self.i += n
        return t

    def eat(self, t: str) -> bool:
        if self.s.startswith(t, self.i):
            self.i += len(t)
            return True
        return False

    def remember(self, name: str) -> str:
        if len(self.names) < 10 and name not in self.names:
            self.names.append(name)
        return name

    def simple(self) -> str:
        end = self.s.find("@", self.i)
        if end <= self.i:
            raise _Unsupported
        name = self.s[self.i:end]
        if not re.fullmatch(r"[A-Za-z_$][A-Za-z0-9_$<>]*", name):
            raise _Unsupported
        self.i = end + 1
        return name

    def fragment(self) -> str:
        c = self.peek()
        if c.isdigit():
            self.i += 1
            k = int(c)
            if k >= len(self.names):
                raise _Unsupported
            return self.names[k]
        if self.eat("?$"):
            return self.remember(self.template())
        if self.eat("?A"):  # anonymous namespace, ?A0x1234abcd@
            end = self.s.find("@", self.i)
            if end < 0:
                raise _Unsupported
            self.i = end + 1
            return "`anonymous namespace'"
        if c == "?":
            raise _Unsupported  # function-local scope and other special names
        return self.remember(self.simple())

    def qualified(self) -> str:
        parts = [self.fragment()]
        while not self.eat("@"):
            parts.append(self.fragment())
        return "::".join(reversed(parts))

    def template(self) -> str:
        outer, self.names = self.names, []
        name = self.remember(self.simple())
        args = []
        while not self.eat("@"):
            if self.eat("$$V") or self.eat("$$Z"):  # empty parameter pack, pack separator
                continue
            args.append(self.argument())
        self.names = outer
        return f"{name}<{','.join(args)}>"

    def number(self) -> int:
        neg = self.eat("?")
        c = self.take()
        if c.isdigit():
            v = int(c) + 1
        else:
            v = 0
            while c != "@":
                if not "A" <= c <= "P":
                    raise _Unsupported
                v = v * 16 + ord(c) - ord("A")
                c = self.take()
        return -v if neg else v

    def argument(self) -> str:
        if self.eat("$0"):
            return str(self.number())
        return self.type()

    def type(self) -> str:
        c = self.take()
        if c in _PRIMITIVES:
            return _PRIMITIVES[c]
        if c == "_":
            t = _EXTENDED.get(self.take())
            if t is None:
                raise _Unsupported
            return t
        if c in "VUT":
            return self.qualified()
        if c == "W":
            self.take()  # enum size
            return self.qualified()
        if c in "PQRS":  # pointer, const pointer, volatile pointer, const volatile pointer
            return self.indirect("*") + {"P": "", "Q": " const", "R": " volatile", "S": " const volatile"}[c]
        if c == "A":
            return self.indirect("&")
        if c == "$":
            if self.eat("$Q"):
                return self.indirect("&&")
            if self.eat("$C"):
                return _CV[self.cv()] + self.type()
            if self.eat("$T"):
                return "std::nullptr_t"
        raise _Unsupported

    def cv(self) -> str:
        c = self.take()
        if c not in _CV:
            raise _Unsupported
        return c

    def indirect(self, sym: str) -> str:
        self.eat("E")  # __ptr64
        if self.peek() == "6":
            raise _Unsupported  # function pointer
        return _CV[self.cv()] + self.type() + sym


def demangle(type_name: str) -> str:
    """".?AVFoo@ns@@" -> "ns::Foo", ".?AV?$Box@H@ns@@" -> "ns::Box<int>". Names it can't read, such as
    function-local types, are returned unchanged."""
    if not (type_name.startswith((".?AV", ".?AU")) and type_name.endswith("@")):
        return type_name
    d = _Demangler(type_name[4:])
    try:
        name = d.qualified()
    except (_Unsupported, ValueError):
        return type_name
    return name if d.i == len(d.s) else type_name


def decorate(name: str) -> list[str]:
    """The decorated names a class or struct called `name` ("ns::Foo" or ".?AVFoo@ns@@") can have."""
    if RTTI_NAME.fullmatch(name):
        return [name]
    parts = name.split("::")
    if not all(re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", p) for p in parts):
        return []
    body = "@".join(reversed(parts))
    return [f".?AV{body}@@", f".?AU{body}@@"]


def _data_ranges(img: Image) -> list[tuple[int, int]]:
    """Where locators and vtables live: the non-executable sections (all of them if every one is)."""
    if not img.sections:
        return [(0, len(img.data))]
    data = [s for s in img.sections if not s.executable] or img.sections
    return [(s.rva, min(s.rva + s.size, len(img.data))) for s in data]


def _words(data: bytes, lo: int, hi: int, size: int) -> tuple[int, memoryview]:
    start = (lo + size - 1) // size * size
    end = start + max(0, hi - start) // size * size
    return start, memoryview(data)[start:end].cast("I" if size == 4 else "Q")


def _read_name(data: bytes, td: int) -> str | None:
    m = _TYPE_NAME.match(data, td + 16) if 0 <= td + 16 < len(data) else None
    return m.group()[:-1].decode("ascii") if m else None


def type_descriptors(img: Image) -> dict[int, str]:
    """TypeDescriptor RVA -> decorated name, for every 8-aligned name in the image."""
    return {m.start() - 16: m.group()[:-1].decode("ascii")
            for m in _TYPE_NAME.finditer(img.data) if m.start() % 8 == 0 and m.start() >= 16}


def _bases(data: bytes, chd: int, names: dict[int, str]) -> list[Base]:
    if not 0 < chd or chd + 16 > len(data):
        return []
    _, _, count, array = struct.unpack_from("<4I", data, chd)
    if not 0 < count <= MAX_BASES or array + 4 * count > len(data):
        return []
    descs = []
    for rva in struct.unpack_from(f"<{count}I", data, array):
        if rva + 24 > len(data):
            return []
        td, contained, mdisp, pdisp, _ = struct.unpack_from("<IIiiI", data, rva)
        name = names.get(td) or _read_name(data, td)
        if name is None:
            return []
        descs.append((name, contained, mdisp, pdisp))
    direct, i = set(), 1
    while i < len(descs):
        direct.add(i)
        i += 1 + descs[i][1]
    return [Base(name, mdisp, i in direct, pdisp >= 0)
            for i, (name, _, mdisp, pdisp) in enumerate(descs) if i > 0]


def dump(img: Image) -> list[Class]:
    """Every class that has a vtable, sorted by name."""
    data = img.data
    names = type_descriptors(img)
    ranges = _data_ranges(img)

    # Locators: signature 1, a known TypeDescriptor at +12 and their own RVA at +20.
    locators: dict[int, tuple[int, int, int]] = {}
    for lo, hi in ranges:
        start, words = _words(data, lo, hi, 4)
        for i in compress(range(len(words)), map((1).__eq__, words)):
            p = start + 4 * i
            if p + 24 <= len(data):
                _, offset, _, td, chd, self_rva = struct.unpack_from("<6I", data, p)
                if self_rva == p and td in names:
                    locators[p] = (offset, td, chd)

    # vtables: a pointer to a locator, then the slots. Pointers hold the header's ImageBase, which a
    # cdal-dump sets to the address the game was loaded at.
    base = header_base(img)
    meta = {base + p: p for p in locators}
    code = sorted((s.rva, s.rva + s.size) for s in img.sections if s.executable)
    starts = [lo for lo, _ in code]

    def is_code(ptr: int) -> bool:
        rva = ptr - base
        k = bisect_right(starts, rva) - 1
        return k >= 0 and rva < code[k][1]

    classes: dict[int, Class] = {}
    chds: dict[int, int] = {}
    for lo, hi in ranges:
        start, words = _words(data, lo, hi, 8)
        for i in compress(range(len(words)), map(meta.__contains__, words)):
            col = meta[words[i]]
            offset, td, chd = locators[col]
            n = i + 1
            while n < len(words) and n - i <= MAX_SLOTS and is_code(words[n]):
                n += 1
            cls = classes.setdefault(td, Class(names[td], td))
            cls.vtables.append(VTable(start + 8 * (i + 1), offset, n - i - 1, col))
            chds.setdefault(td, chd)
    for td, cls in classes.items():
        cls.vtables.sort(key=lambda v: (v.offset, v.rva))
        cls.bases = _bases(data, chds[td], names)
    return sorted(classes.values(), key=lambda c: (c.name, c.type))


def to_json(img: Image, classes: list[Class]) -> dict:
    return {
        "cdal_rtti": 1,
        "pe_timestamp": f"0x{img.timestamp:08X}",
        "size_of_image": f"0x{img.size_of_image:X}",
        "classes": [{
            "name": c.name,
            "type": c.type,
            "kind": "struct" if c.is_struct else "class",
            "type_descriptor": f"0x{c.descriptor:X}",
            "vtables": [{"rva": f"0x{v.rva:X}", "offset": v.offset, "slots": v.slots} for v in c.vtables],
            "bases": [{"name": b.name, "type": b.type, "offset": b.offset, "direct": b.direct, "virtual": b.virtual}
                      for b in c.bases],
        } for c in classes],
    }
