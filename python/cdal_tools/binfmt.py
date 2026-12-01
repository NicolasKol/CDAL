"""Reader and writer for the compiled .cdal runtime format (docs/reference/FORMAT.md)."""

from __future__ import annotations

import struct
from dataclasses import dataclass, field

MAGIC = b"CDAL"
FORMAT = 1
HEADER = struct.Struct("<4sHHIIIIIIII24s")  # 64 bytes
ENTRY = struct.Struct("<IBBHIIQ")  # 24 bytes
SIG = struct.Struct("<IIiI")  # 16 bytes
assert HEADER.size == 64 and ENTRY.size == 24 and SIG.size == 16

FLAG_HAS_VALUES = 1 << 0
FLAG_RUNTIME = 1 << 1
FLAG_CHECKED_IDS = 1 << 2
FLAG_BSX_CHECKED = 1 << 3  # BSX was checked in game on this build (build file `bsx_checked`)

KINDS = {"unknown": 0, "function": 1, "data": 2, "vtable": 3, "offset": 4, "code": 5}
STATUSES = {"missing": 0, "resolved": 1, "verified": 2, "scanned": 3}
KIND_NAMES = {v: k for k, v in KINDS.items()}
STATUS_NAMES = {v: k for k, v in STATUSES.items()}


@dataclass
class Sig:
    pattern: str
    recipe: str
    index: int = -1


@dataclass
class Entry:
    id: int
    name: str
    kind: str
    status: str = "missing"
    value: int = 0
    sigs: list[Sig] = field(default_factory=list)


@dataclass
class CdalFile:
    build: str
    pe_timestamp: int
    size_of_image: int
    flags: int
    entries: list[Entry]
    checked_ids: list[int] = field(default_factory=list)


def write(f: CdalFile) -> bytes:
    if len(f.build.encode()) > 23:
        raise ValueError("build name longer than 23 bytes")
    strings = bytearray()
    offsets: dict[str, int] = {}

    def intern(s: str) -> int:
        if s not in offsets:
            offsets[s] = len(strings)
            strings.extend(s.encode() + b"\0")
        return offsets[s]

    entries = sorted(f.entries, key=lambda e: e.id)
    ebytes = bytearray()
    sbytes = bytearray()
    nsig = 0
    for e in entries:
        if not 0 < e.id <= 0xFFFFFFFF:
            raise ValueError(f"bad id {e.id}")
        ebytes += ENTRY.pack(e.id, KINDS[e.kind], STATUSES[e.status], len(e.sigs), intern(e.name), nsig,
                             e.value & 0xFFFFFFFFFFFFFFFF)
        for s in e.sigs:
            sbytes += SIG.pack(intern(s.pattern), intern(s.recipe), s.index, 0)
            nsig += 1
    entries_off = HEADER.size
    sigs_off = entries_off + len(ebytes)
    strings_off = sigs_off + len(sbytes)
    checked = sorted(f.checked_ids)
    available = {e.id for e in entries if e.status in ("resolved", "verified")}
    if len(set(checked)) != len(checked) or any(i not in available for i in checked):
        raise ValueError("checked IDs must be unique stored values")
    if checked and not f.flags & FLAG_HAS_VALUES:
        raise ValueError("checked IDs require a build database")
    trailer = struct.pack("<4sII", b"CHKD", 1, len(checked)) + b"".join(struct.pack("<I", i) for i in checked) if checked else b""
    flags = (f.flags & ~FLAG_CHECKED_IDS) | (FLAG_CHECKED_IDS if checked else 0)
    header = HEADER.pack(MAGIC, FORMAT, flags, f.pe_timestamp, f.size_of_image, len(entries), entries_off,
                         nsig, sigs_off, strings_off, len(strings), f.build.encode().ljust(24, b"\0"))
    return bytes(header + ebytes + sbytes + strings + trailer)


def read(data: bytes) -> CdalFile:
    if len(data) < HEADER.size:
        raise ValueError("not a CDAL database")
    (magic, fmt, flags, ts, soi, n, eoff, nsig, soff, stoff, stsize, build) = HEADER.unpack_from(data)
    if magic != MAGIC:
        raise ValueError("not a CDAL database")
    if fmt != FORMAT:
        raise ValueError(f"unsupported CDAL format {fmt}")
    strings = data[stoff : stoff + stsize]

    def s(off: int) -> str:
        end = strings.index(b"\0", off)
        return strings[off:end].decode()

    sigs = []
    for i in range(nsig):
        p, r, idx, _ = SIG.unpack_from(data, soff + i * SIG.size)
        sigs.append(Sig(s(p), s(r), idx))
    entries = []
    for i in range(n):
        eid, kind, status, count, name, first, value = ENTRY.unpack_from(data, eoff + i * ENTRY.size)
        if first > nsig or count > nsig - first:
            raise ValueError(f"entry {eid}: signatures {first}..{first + count} are outside the table of {nsig}")
        entries.append(Entry(eid, s(name), KIND_NAMES.get(kind, "unknown"), STATUS_NAMES.get(status, "missing"),
                             value, sigs[first : first + count]))
    checked = []
    if flags & FLAG_CHECKED_IDS:
        at = stoff + stsize
        if at + 12 > len(data):
            raise ValueError("truncated checked-ID trailer")
        magic, version, count = struct.unpack_from("<4sII", data, at)
        if magic != b"CHKD" or version != 1 or count > n or at + 12 + count * 4 != len(data):
            raise ValueError("invalid checked-ID trailer")
        checked = list(struct.unpack_from(f"<{count}I", data, at + 12))
        available = {e.id for e in entries if e.status in ("resolved", "verified")}
        if not flags & FLAG_HAS_VALUES or checked != sorted(set(checked)) or any(i not in available for i in checked):
            raise ValueError("checked IDs must be sorted unique stored values")
    return CdalFile(build.rstrip(b"\0").decode(), ts, soi, flags, entries, checked)
