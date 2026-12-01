"""Read-only disassembly of a game exe or dump at an RVA, for people and for the mod watch's AI review.

`cdal disasm <exe> <rva>` prints the instructions from that address (or, with `--function`, from the start
of the function around it), marks the asked address, and names every call, jump and RIP-relative target
that is the value of a CDAL ID on this build (or lands inside a function ID, by the exception table).
RIP-relative reads show the value stored there. Nothing is written.
"""
from __future__ import annotations

import bisect
import struct
from dataclasses import dataclass
from pathlib import Path
from typing import Callable

from . import pe

# A run of int3 (0xCC) at least this long ends the previous function: MSVC pads between functions.
PAD_RUN = 2
MAX_BACK = 0x10000


@dataclass
class Line:
    rva: int
    raw: bytes
    text: str
    note: str = ""


def function_start(img: pe.Image, rva: int, max_back: int = MAX_BACK) -> int | None:
    """The first byte after the nearest run of int3 padding before `rva`, or None when none is near.
    A heuristic: right for MSVC-built code, which pads functions with int3."""
    lo = max(0, rva - max_back)
    run = 0
    for a in range(rva - 1, lo - 1, -1):
        if img.data[a] == 0xCC:
            run += 1
            continue
        if run >= PAD_RUN:
            return a + run + 1
        run = 0
    return None


def entry_jump(img: pe.Image, rva: int) -> int | None:
    """Where `rva` jumps when its first instruction is a single `jmp rel32` (E9) or `jmp rel8` (EB), else None.
    Protected functions and vtable slots are often such an entry stub, and a blind run that follows it lands on the
    target: the comparison of blind runs calls that the same function, not a disagreement (PF-045)."""
    d = img.data
    if img.contains(rva, 5) and d[rva] == 0xE9:
        return rva + 5 + struct.unpack_from("<i", d, rva + 1)[0]
    if img.contains(rva, 2) and d[rva] == 0xEB:
        return rva + 2 + struct.unpack_from("<b", d, rva + 1)[0]
    return None


def containing_function(img: pe.Image, rva: int) -> tuple[int | None, str]:
    """(start of the function around `rva`, how it was found): the exception table (.pdata) first, then
    the int3 padding heuristic."""
    from .request import Functions

    try:
        f = Functions(img).containing(rva)
    except Exception:  # a damaged or missing exception directory
        f = None
    if f is not None:
        return f, "exception table"
    fs = function_start(img, rva)
    return (fs, "after int3 padding") if fs is not None else (None, "")


def xrefs(img: pe.Image, target: int, limit: int = 200, db=None) -> str:
    """Every instruction that calls, jumps to or reads/writes `target` through a rel32 (calls, jumps and
    RIP-relative operands), with the function each sits in; then every 8-byte pointer to it in the data
    sections (vtable slots, with the slot number and class, and other pointer tables)."""
    from . import pack
    from .request import Functions, _disassembler

    md = _disassembler()
    if md is None:
        raise ImportError("capstone")
    refs = pack.find_references(md, img, {target})[target]
    funcs = Functions(img)
    _, names, _ = id_names(db, img) if db is not None else (None, {}, None)
    rows = [f"; {len(refs)} reference(s) to 0x{target:X}" + (f" ({names[target]})" if target in names else "")]
    for at, _, size, branch in sorted(refs)[:limit]:
        f = funcs.containing(at)
        insn = _aligned(md, img, f, at, size)
        if insn is not None:
            at = insn.address
        text = f"{insn.mnemonic} {insn.op_str}".strip() if insn else "?"
        where = ""
        if f is not None:
            label = names.get(f)
            where = f"in function 0x{f:X}" + (f" ({label})" if label else "") + f" +0x{at - f:X}"
        rows.append(f"  0x{at:08X}  {'call/jmp' if branch else 'data    '}  {text:<40} {where}".rstrip())
    if len(refs) > limit:
        rows.append(f"; ... {len(refs) - limit} more")
    ptrs = pointers_to(img, target)
    rows.append(f"; {len(ptrs)} pointer(s) to 0x{target:X} in data")
    for at in ptrs[:limit]:
        rows.append(f"  0x{at:08X}  pointer   {_pointer_note(img, at)}")
    if len(ptrs) > limit:
        rows.append(f"; ... {len(ptrs) - limit} more")
    return "\n".join(rows)


def pointers_to(img: pe.Image, target: int) -> list[int]:
    """The 8-byte aligned places in the non-executable sections that hold `target` as an absolute pointer
    (ImageBase + RVA): vtable slots, function tables, pointers in globals."""
    from .pattern import header_base
    from .rtti import _data_ranges

    needle = struct.pack("<Q", header_base(img) + target)
    out = []
    for lo, hi in _data_ranges(img):
        at = img.data.find(needle, lo, hi)
        while at != -1:
            if at % 8 == 0:
                out.append(at)
            at = img.data.find(needle, at + 1, hi)
    return sorted(out)


def _pointer_note(img: pe.Image, at: int) -> str:
    from .request import table_of

    start, slot, cls = table_of(img, at)
    if cls:
        return f"vtable 0x{start:X} slot {slot} (+0x{slot * 8:X}) of {cls}"
    if start != at or _next_is_code_pointer(img, at):
        return f"table of code pointers at 0x{start:X}, entry {slot}"
    return "pointer"


def _next_is_code_pointer(img: pe.Image, at: int) -> bool:
    from .request import _code_pointer

    return _code_pointer(img, at + 8) is not None


def _aligned(md, img: pe.Image, func: int | None, at: int, size: int):
    """The real instruction around a rel32 found at `at`: a backwards guess can start a byte late (inside a
    REX prefix), so decode forward from the function's start when it is known and take the instruction
    that ends where the guess ends; otherwise widen over a REX prefix."""
    end = at + size
    if func is not None and 0 <= end - func <= 0x20000:
        for insn in md.disasm(img.data[func:end], func):
            if insn.address + insn.size == end and insn.address <= at:
                return insn
            if insn.address >= end:
                break
    if at > 0 and 0x40 <= img.data[at - 1] <= 0x4F:
        insn = next(md.disasm(img.data[at - 1:end], at - 1), None)
        if insn is not None and insn.size == size + 1:
            return insn
    return next(md.disasm(img.data[at:end], at), None)


def _target(insn, x86) -> tuple[int | None, bool, int]:
    """(the RVA an instruction refers to, whether it is a call or jump target, the memory operand's size)."""
    for op in insn.operands:
        if op.type == x86.X86_OP_IMM and (insn.group(x86.X86_GRP_CALL) or insn.group(x86.X86_GRP_JUMP)):
            return op.imm, True, 0
        if op.type == x86.X86_OP_MEM and op.mem.base == x86.X86_REG_RIP:
            return insn.address + insn.size + op.mem.disp, False, op.size
    return None, False, 0


def value_at(img: pe.Image, rva: int, size: int, mnemonic: str) -> str:
    """The value a RIP-relative operand reads, as `= ...`: a float or double for scalar SSE instructions,
    hex otherwise. "" when it isn't a plain 1-8 byte read in the image. In a dump this is the live value,
    in an exe the initial one."""
    if size not in (1, 2, 4, 8) or not img.contains(rva, size) or mnemonic == "lea":
        return ""
    raw = img.data[rva:rva + size]
    if size == 4 and mnemonic.endswith("ss"):
        return f"= {struct.unpack('<f', raw)[0]:g}f"
    if size == 8 and mnemonic.endswith("sd"):
        return f"= {struct.unpack('<d', raw)[0]:g}"
    return f"= 0x{int.from_bytes(raw, 'little'):X}"


def disassemble(img: pe.Image, start: int, count: int, names: dict[int, str] | None = None,
                inside: Callable[[int], str | None] | None = None) -> list[Line]:
    """Up to `count` instructions from `start`. `names` maps exact RVAs to ID names; `inside` names a
    target inside a function ID (`name+0xN`), or returns None."""
    import capstone
    from capstone import x86

    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    names = names or {}
    out: list[Line] = []
    end = min(len(img.data), start + count * 15)
    for insn in md.disasm(img.data[start:end], start):
        note = ""
        t, branch, size = _target(insn, x86)
        if t is not None:
            note = names.get(t) or (inside(t) if inside else None) or ""
            if not note:
                note = f"-> 0x{t:X}"
                text = "" if branch else string_at(img, t)
                if text:
                    note += f" {text}"
            if not branch and not string_at(img, t):
                v = value_at(img, t, size, insn.mnemonic)
                if v:
                    note += f" {v}"
        out.append(Line(insn.address, bytes(insn.bytes), f"{insn.mnemonic} {insn.op_str}".strip(), note))
        if len(out) >= count:
            break
    return out


def id_names(db, img: pe.Image) -> tuple[str | None, dict[int, str], Callable[[int], str | None] | None]:
    """(build, {rva: "ID n Name"}, inside) for this image from the database, by PE fingerprint. `inside(rva)`
    names the function ID an address is in, by the exception table (.pdata): only when the table puts it
    in that ID's function. Without an exception table it guesses that a function ID runs to the next
    function ID's start (at most 0x4000 bytes)."""
    build = next((b for b in db.builds if b.pe_timestamp == img.timestamp and b.size_of_image == img.size_of_image),
                 None)
    if build is None:
        return None, {}, None
    by_id = {s.id: s for s in db.symbols}
    names: dict[int, str] = {}
    funcs: list[tuple[int, str]] = []
    for i, v in build.values.items():
        s = by_id.get(int(i))
        if s is None or v is None or s.kind == "offset":
            continue
        rva = v.value
        label = f"ID {s.id} {s.name}"
        names[rva] = label
        if s.kind == "function":
            funcs.append((rva, label))
    return build.build, names, _inside(img, dict(funcs))


def _inside(img: pe.Image, funcs: dict[int, str]) -> Callable[[int], str | None]:
    from .request import Functions

    try:
        table = Functions(img)
    except Exception:  # a damaged or missing exception directory
        table = None
    if table is not None and len(table):
        def by_table(rva: int) -> str | None:
            f = table.containing(rva)
            if f is None or f not in funcs:
                return None
            begin = table.begins[bisect.bisect_right(table.begins, rva) - 1]
            if begin == f:
                return f"{funcs[f]}+0x{rva - f:X}"
            return f"{funcs[f]} (part at 0x{begin:X})+0x{rva - begin:X}"
        return by_table
    starts = sorted(funcs)

    def by_guess(rva: int) -> str | None:
        i = bisect.bisect_right(starts, rva) - 1
        if i < 0:
            return None
        a = starts[i]
        end = min(starts[i + 1] if i + 1 < len(starts) else a + 0x4000, a + 0x4000)
        return f"{funcs[a]}+0x{rva - a:X}" if rva < end else None
    return by_guess


def string_at(img: pe.Image, rva: int, limit: int = 80) -> str:
    """A quoted ASCII or UTF-16 string at `rva` (at least 4 printable characters), or ""."""
    if not img.contains(rva, 4):
        return ""
    data = img.data
    for step, enc in ((1, "ascii"), (2, "utf-16-le")):
        end = rva
        while end + step <= len(data) and end - rva < limit * step:
            ch = data[end] if step == 1 else data[end] | (data[end + 1] << 8)
            if not 0x20 <= ch < 0x7F:
                break
            end += step
        n = (end - rva) // step
        if n >= 4 and end + step <= len(data) and all(b == 0 for b in data[end:end + step]):
            return '"' + data[rva:end].decode(enc) + '"'
    return ""


def render(lines: list[Line], mark: int) -> str:
    rows = []
    for ln in lines:
        arrow = ">" if ln.rva == mark else " "
        note = f"  ; {ln.note}" if ln.note else ""
        rows.append(f"{arrow} 0x{ln.rva:08X}  {ln.raw.hex(' ').upper():<30}  {ln.text}{note}")
    return "\n".join(rows)


def run(image: Path, rva: int, count: int, from_function: bool, db=None) -> str:
    img = pe.load_image(image)
    if not img.contains(rva, 1):
        raise ValueError(f"0x{rva:X} is outside the image (size 0x{len(img.data):X})")
    start = rva
    head = []
    if from_function:
        fs, how = containing_function(img, rva)
        if fs is None:
            head.append(f"; no function found around 0x{rva:X} (no exception-table entry, no int3 padding "
                        f"within 0x{MAX_BACK:X} bytes): starting at it")
        else:
            start = fs
            head.append(f"; function starts at 0x{fs:X} ({how}), 0x{rva - fs:X} bytes before 0x{rva:X}")
            count += _count_between(img, fs, rva)
    build, names, inside = id_names(db, img) if db is not None else (None, {}, None)
    head.insert(0, f"; build {build or 'unknown to the database'}; '>' marks 0x{rva:X}")
    if rva in names:
        head.append(f"; 0x{rva:X} is {names[rva]}")
    else:
        where = inside(rva) if inside else None
        if where:
            head.append(f"; 0x{rva:X} is inside {where}")
    lines = disassemble(img, start, count, names, inside)
    if not any(ln.rva == rva for ln in lines) and start != rva:
        head.append(f"; note: decoding from the function start does not land on 0x{rva:X} exactly")
    return "\n".join(head + [render(lines, rva)])


def _count_between(img: pe.Image, a: int, b: int) -> int:
    import capstone

    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    return sum(1 for i in md.disasm(img.data[a:b], a))
