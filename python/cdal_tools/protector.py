"""Protector-only rewrites: is a function's new code the same as its old code once the protector's
per-build noise is taken out?

The game's protector rewrites some functions on every build without changing what they do. These forms
account for every such change seen so far (1.0.0.3479, 3527 and 3576):

* **Dead junk.** An instruction whose only effects are writes to registers and flags that are overwritten
  before anything reads them, plus, at most, a write into an executable section (the protector's own
  tables; game code never writes its code sections). For example `mov rdx, [rip+x]` with rdx reloaded a
  few instructions later, or `and dword [rip+x], edx` into the code section.
* **Hidden constants.** `mov r32, [rip+g]` then `xor`/`add`/`sub r32, K`, where `g` is in an executable
  section and the result equals a constant the other build writes directly, either as `mov r32, c` or
  folded into the next instruction (`lea r11, [rsp+rbx]` for `lea r11, [rsp+0x1b0]`), with the register
  overwritten before anything else reads it. The constant may also come first:
  `mov r32, K` then `add`/`sub`/`xor r32, [rip+g]` (`K + [g]`, `K - [g]`, `K ^ [g]`).
* **Junk through a pointer.** `lea r64, [rip+x]` into an executable section, then one store or
  read-modify-write through `[r64]` (`mov byte [rdx], 0x2f`, `sub word [rdx], 0x4c95`), with r64 and the
  flags overwritten before anything reads them. Both instructions are junk.
* **Immediate encodings.** `cmp r9d, -1` (sign-extended 8-bit) and `cmp r9d, 0xffffffff` (32-bit) are the
  same instruction; immediates are compared at their operand size.
* **Jump tables.** A switch's `mov ecx, [r8 + rax*4 + table]` names the table by its RVA, and the table
  (RVAs of the cases) sits after the function's code. The table is compared by where its cases land
  relative to the function's start, not as code.

`compare` removes only what it can prove has no effect, by a straight-line scan with no branch, call or
unknown instruction in between; anything it can't prove stays and makes the bodies differ. It assumes the
protector's constant tables keep their file values at run time, which the protected game itself relies on.
Patch day uses it so that a checked contract is not held for review only because of this noise
(`audit.py`); it is an offline comparison, not a gameplay test.
"""

from __future__ import annotations

import re
from dataclasses import dataclass

from . import pe

SCAN = 64  # instructions a liveness scan may look at before it gives up (and keeps the instruction)

_FAMILIES = {}
for _full, _names in {
    "rax": ("rax", "eax", "ax", "al", "ah"), "rbx": ("rbx", "ebx", "bx", "bl", "bh"),
    "rcx": ("rcx", "ecx", "cx", "cl", "ch"), "rdx": ("rdx", "edx", "dx", "dl", "dh"),
    "rsi": ("rsi", "esi", "si", "sil"), "rdi": ("rdi", "edi", "di", "dil"),
    "rbp": ("rbp", "ebp", "bp", "bpl"), "rsp": ("rsp", "esp", "sp", "spl"),
    **{f"r{n}": (f"r{n}", f"r{n}d", f"r{n}w", f"r{n}b") for n in range(8, 16)},
}.items():
    for _i, _n in enumerate(_names):
        # A write to the 64- or 32-bit name replaces the whole register; smaller writes merge into it.
        _FAMILIES[_n] = (_full, _i < 2)
_FLAGS = "flags"
VOLATILE = {"rcx", "rdx", "r8", "r9", "r10", "r11"}   # dead at `ret` (rax carries the result)
_FOLD_OPS = {"xor": lambda a, k: a ^ k, "add": lambda a, k: a + k, "sub": lambda a, k: a - k}
_RIP = re.compile(r"\[rip [+-] 0x[0-9a-f]+\]")
_TARGET = re.compile(r"\b0x[0-9a-f]{5,}\b")


@dataclass
class Result:
    """`same` is True when the bodies match after removing `junk` instructions and resolving `folded`
    hidden constants (counted over both bodies)."""

    same: bool
    junk: int = 0
    folded: int = 0

    def text(self) -> str:
        return (f"protector-only rewrite ({self.junk} dead junk instruction{'s' * (self.junk != 1)}, "
                f"{self.folded} hidden constant{'s' * (self.folded != 1)})")


class _Insn:
    def __init__(self, md, insn, img: pe.Image):
        from capstone import x86

        self.address, self.size = insn.address, insn.size
        self.mnemonic, self.op_str = insn.mnemonic, insn.op_str
        self.groups = set(insn.groups)
        try:
            reads, writes = insn.regs_access()
        except Exception:  # capstone can't describe it: treat as unknown
            reads, writes = None, None
        self.known = reads is not None
        self.reads: set[str] = set()
        self.kills: set[str] = set()
        self.writes: set[str] = set()
        for r in reads or ():
            self.reads.add(self._family(md, r)[0])
        for r in writes or ():
            fam, whole = self._family(md, r)
            self.writes.add(fam)
            if whole or fam == _FLAGS:
                self.kills.add(fam)
            else:
                self.reads.add(fam)  # a partial write keeps the rest of the register
        if insn.mnemonic in ("xor", "sub") and len(insn.operands) == 2 \
                and all(op.type == x86.X86_OP_REG for op in insn.operands) \
                and insn.operands[0].reg == insn.operands[1].reg:
            # The zero idiom (`xor edx, edx`) doesn't depend on the register's old value.
            self.reads.discard(self._family(md, insn.operands[0].reg)[0])
        if "cmpxchg" in insn.mnemonic:
            # Capstone lists no writes for cmpxchg; it sets the flags as `cmp` does and may load the
            # accumulator (a partial write, so the accumulator also counts as read).
            self.writes |= {_FLAGS, "rax"}
            self.kills.add(_FLAGS)
            self.reads.add("rax")
        if insn.mnemonic.startswith("cmov") or insn.mnemonic.startswith("set"):
            # Capstone lists a conditional move's destination as written only; it keeps its old value
            # when the condition fails, so the old value is read too. (setcc writes one byte: partial.)
            for fam in self.writes - {_FLAGS}:
                self.reads.add(fam)
        self.mem_writes: list[int | None] = []  # target RVAs of memory writes; None = not RIP-relative
        self.mem_reads_other = False             # reads memory through something other than RIP
        for op in insn.operands:
            if op.type != x86.X86_OP_MEM:
                continue
            rip = op.mem.base == x86.X86_REG_RIP and op.mem.index == 0
            target = insn.address + insn.size + op.mem.disp if rip else None
            if insn.mnemonic == "lea":
                continue
            if op.access & 2:  # CS_AC_WRITE
                self.mem_writes.append(target)
            if (op.access & 1 or not op.access) and not rip:
                self.mem_reads_other = True
        if insn.mnemonic.startswith(("push", "pop", "call", "ret", "enter", "leave", "stos", "movs", "scas",
                                     "cmps", "lods", "rep", "int", "syscall", "cpuid", "rdtsc", "xchg", "cmpxchg", "lock")):
            self.junkable = False  # stack, string and system instructions are never junk
        else:
            self.junkable = self.known
        if insn.mnemonic == "mov" and len(insn.operands) == 2 and insn.operands[0].type == x86.X86_OP_REG \
                and insn.operands[1].type == x86.X86_OP_MEM and insn.operands[1].mem.base == x86.X86_REG_RIP \
                and insn.operands[1].mem.index == 0 and insn.operands[1].size == 4:
            self.load32 = (md.reg_name(insn.operands[0].reg), insn.address + insn.size + insn.operands[1].mem.disp)
        else:
            self.load32 = None
        if insn.mnemonic in _FOLD_OPS and len(insn.operands) == 2 and insn.operands[0].type == x86.X86_OP_REG \
                and insn.operands[1].type == x86.X86_OP_IMM:
            self.alu_imm = (md.reg_name(insn.operands[0].reg), insn.operands[1].imm & 0xFFFFFFFF)
        else:
            self.alu_imm = None
        # Constant-first hidden constant: `add/sub/xor r32, dword [rip+g]` (with `mov r32, K` before it).
        if insn.mnemonic in _FOLD_OPS and len(insn.operands) == 2 and insn.operands[0].type == x86.X86_OP_REG \
                and insn.operands[1].type == x86.X86_OP_MEM and insn.operands[1].mem.base == x86.X86_REG_RIP \
                and insn.operands[1].mem.index == 0 and insn.operands[1].size == 4:
            self.alu_rip = (md.reg_name(insn.operands[0].reg), insn.address + insn.size + insn.operands[1].mem.disp)
        else:
            self.alu_rip = None
        if insn.mnemonic == "mov" and len(insn.operands) == 2 and insn.operands[0].type == x86.X86_OP_REG \
                and insn.operands[0].size == 4 and insn.operands[1].type == x86.X86_OP_IMM:
            self.mov_imm32 = (md.reg_name(insn.operands[0].reg), insn.operands[1].imm & 0xFFFFFFFF)
        else:
            self.mov_imm32 = None
        # `lea r64, [rip+g]`: the start of a junk store through a pointer.
        if insn.mnemonic == "lea" and len(insn.operands) == 2 and insn.operands[0].type == x86.X86_OP_REG \
                and insn.operands[0].size == 8 and insn.operands[1].mem.base == x86.X86_REG_RIP \
                and insn.operands[1].mem.index == 0:
            self.lea_rip = (self._family(md, insn.operands[0].reg)[0],
                            insn.address + insn.size + insn.operands[1].mem.disp)
        else:
            self.lea_rip = None
        # Memory operands as (base family, has index, displacement), for the store half of that pair.
        self.mem_ops = [(self._family(md, op.mem.base)[0] if op.mem.base else None, op.mem.index != 0, op.mem.disp)
                        for op in insn.operands if op.type == x86.X86_OP_MEM]
        # A switch table operand: `[base + index*4 + disp32]` with disp32 an RVA (patched to be relative later).
        self.table = None
        for op in insn.operands:
            if op.type == x86.X86_OP_MEM and op.mem.base not in (0, x86.X86_REG_RIP) and op.mem.index != 0 \
                    and op.mem.scale == 4 and op.mem.disp >= 0x1000:
                self.table = op.mem.disp
        # The last operand, when it is an immediate, at its operand size (`-1` and `0xffffffff` agree).
        last = insn.operands[-1] if len(insn.operands) >= 2 else None
        if last is not None and last.type == x86.X86_OP_IMM and last.size in (1, 2, 4, 8):
            self.imm_last = last.imm & ((1 << (8 * last.size)) - 1)
        else:
            self.imm_last = None
        # `mov r, [rip+g]` (any size): the start of a junk store that uses a value read from the code section.
        if insn.mnemonic == "mov" and len(insn.operands) == 2 and insn.operands[0].type == x86.X86_OP_REG \
                and insn.operands[1].type == x86.X86_OP_MEM and insn.operands[1].mem.base == x86.X86_REG_RIP \
                and insn.operands[1].mem.index == 0:
            self.load_rip = (self._family(md, insn.operands[0].reg)[0],
                             insn.address + insn.size + insn.operands[1].mem.disp)
        else:
            self.load_rip = None
        # Two-operand `imul r64, r64`, where a hidden constant may be the destination's old value.
        if insn.mnemonic == "imul" and len(insn.operands) == 2 \
                and all(op.type == x86.X86_OP_REG for op in insn.operands):
            self.imul2 = (self._family(md, insn.operands[0].reg)[0], md.reg_name(insn.operands[0].reg),
                          md.reg_name(insn.operands[1].reg))
        else:
            self.imul2 = None
        self.text = f"{self.mnemonic} {self.op_str}".strip()
        self.func_start: int | None = None  # set by decode, for relative jump-table operands
        self.abs64 = any(op.type == x86.X86_OP_IMM and op.size == 8 and insn.imm_size == 8
                         for op in insn.operands)

    @staticmethod
    def _family(md, r) -> tuple[str, bool]:
        name = md.reg_name(r)
        if name in ("rflags", "eflags", "flags"):
            return _FLAGS, True
        return _FAMILIES.get(name, (name, True))

    @property
    def control(self) -> bool:
        from capstone import x86

        return bool(self.groups & {x86.X86_GRP_JUMP, x86.X86_GRP_CALL, x86.X86_GRP_RET, x86.X86_GRP_INT,
                                   x86.X86_GRP_IRET, x86.X86_GRP_BRANCH_RELATIVE}) or self.mnemonic.startswith(
            ("j", "call", "ret", "loop", "int"))

    def norm(self) -> str:
        """The instruction with what moves between builds masked, as `fingerprint` masks it: branch and call
        targets, RIP-relative displacements and 64-bit absolute values. Other constants are kept."""
        text = _RIP.sub("[rip+G]", self.text)
        if self.control or self.abs64:
            text = _TARGET.sub("ADDR", text)
        elif self.imm_last is not None and ", " in text:
            text = text.rsplit(", ", 1)[0] + ", " + _imm(self.imm_last)
        if self.table is not None and self.func_start is not None:
            text = text.replace(hex(self.table), f"TABLE{self.table - self.func_start:+#x}")
        return text


class _Body(list):
    """A function's instructions, with the index of each instruction's address."""

    def __init__(self, code: list[_Insn]):
        super().__init__(code)
        self.at = {insn.address: i for i, insn in enumerate(code)}


def _target(insn: _Insn) -> int | None:
    t = _TARGET.fullmatch(insn.op_str) or re.fullmatch(r"0x[0-9a-f]+", insn.op_str)
    return int(insn.op_str, 16) if t else None


def _dead(code: _Body, at: int, reg: str) -> bool:
    """True when `reg` (a family name or flags) is overwritten after code[at] before anything reads it, on
    every path inside this body: conditional and direct branches are followed; a call (except for flags,
    which never survive one), an indirect branch, a branch out of the body or a long path count as a read."""
    todo, seen, steps = [at + 1], set(), 0
    while todo:
        i = todo.pop()
        while True:
            if i in seen:
                break
            if i >= len(code) or steps >= 4 * SCAN:
                return False
            seen.add(i)
            steps += 1
            insn = code[i]
            if insn.mnemonic.startswith("ret"):
                if not (reg == _FLAGS or reg in VOLATILE):
                    return False
                break
            if insn.control:
                if insn.mnemonic.startswith("call"):
                    if reg != _FLAGS:
                        return False
                    break
                t = _target(insn)
                if t is None or t not in code.at:
                    return False
                if reg in insn.reads:      # a conditional branch reads the flags
                    return False
                if insn.mnemonic == "jmp":
                    i = code.at[t]
                    continue
                todo.append(code.at[t])
                i += 1
                continue
            if not insn.known:
                return False
            if reg in insn.reads:
                return False
            if reg in insn.kills:
                break
            i += 1
    return True


def _executable(img: pe.Image, rva: int | None) -> bool:
    if rva is None:
        return False
    return any(s.executable and s.rva <= rva < s.rva + s.size for s in img.sections)


def _junk(img: pe.Image, code: list[_Insn], at: int) -> bool:
    insn = code[at]
    if insn.mnemonic == "nop":
        return True  # multi-byte nops name a memory operand but never touch it
    if not insn.junkable or insn.control or insn.mem_reads_other:
        return False
    if any(not _executable(img, t) for t in insn.mem_writes):
        return False
    if "rsp" in insn.writes or "rip" in insn.writes:
        return False
    return all(_dead(code, at, r) for r in insn.writes)


def _u32(img: pe.Image, rva: int) -> int | None:
    if not _executable(img, rva) or not img.contains(rva, 4):
        return None
    return int.from_bytes(img.data[rva: rva + 4], "little")


def _imm(v: int) -> str:
    """An immediate written the way capstone writes one: decimal up to 9, hex above."""
    return str(v) if v <= 9 else hex(v)


def _hidden(img: pe.Image, code: list[_Insn], i: int) -> tuple[str, int] | None:
    """(32-bit register, value) when code[i], code[i+1] compute a hidden constant from an executable-section
    table, in either order (`mov r32, [g]; op r32, K` or `mov r32, K; op r32, [g]`), with the flags the
    second instruction sets overwritten before anything reads them."""
    a = code[i]
    b = code[i + 1] if i + 1 < len(code) else None
    if b is None:
        return None
    if a.load32 and b.alu_imm and b.alu_imm[0] == a.load32[0]:
        reg, raw, k = a.load32[0], _u32(img, a.load32[1]), b.alu_imm[1]
        if raw is None:
            return None
        value = _FOLD_OPS[b.mnemonic](raw, k)
    elif a.mov_imm32 and b.alu_rip and b.alu_rip[0] == a.mov_imm32[0]:
        reg, k, raw = a.mov_imm32[0], a.mov_imm32[1], _u32(img, b.alu_rip[1])
        if raw is None:
            return None
        value = _FOLD_OPS[b.mnemonic](k, raw)
    else:
        return None
    if not _dead(code, i + 1, _FLAGS):
        return None
    return reg, value & 0xFFFFFFFF


def _junk_pair(img: pe.Image, code: list[_Insn], i: int) -> bool:
    """code[i] is `lea r64, [rip+x]` into an executable section and code[i+1] only stores (or
    read-modify-writes) through [r64]; r64 and the flags are dead afterwards."""
    a = code[i]
    b = code[i + 1] if i + 1 < len(code) else None
    if b is None or not a.lea_rip or not _executable(img, a.lea_rip[1]):
        return False
    reg = a.lea_rip[0]
    if not b.known or not b.junkable or b.control or b.mnemonic == "lea" or not b.mem_writes:
        return False
    if b.mem_ops != [(reg, False, 0)]:
        return False
    if b.writes - {_FLAGS}:
        return False
    if _FLAGS in b.writes and not _dead(code, i + 1, _FLAGS):
        return False
    return _dead(code, i + 1, reg)


def _junk_load(img: pe.Image, code: list[_Insn], i: int) -> bool:
    """code[i] loads a register from an executable section only for code[i+1], a junk store into an
    executable section (`mov dx, [rip+x]; add [rip+y], dx`); the register is dead after the store."""
    a = code[i]
    if not a.load_rip or not _executable(img, a.load_rip[1]) or i + 1 >= len(code):
        return False
    b = code[i + 1]
    reg = a.load_rip[0]
    if reg not in b.reads or reg in b.writes or not b.mem_writes:
        return False
    return _junk(img, code, i + 1) and _dead(code, i + 1, reg)


def _canonical(img: pe.Image, code: list[_Insn]) -> tuple[list[str], int, int]:
    """The body's instructions as masked text, without dead junk and with hidden constants resolved."""
    out: list[str] = []
    junk = folded = 0
    i = 0
    while i < len(code):
        a = code[i]
        hidden = _hidden(img, code, i)
        if hidden is not None:
            reg32, value = hidden
            fam = _FAMILIES.get(reg32, (reg32, True))[0]
            c = code[i + 2] if i + 2 < len(code) else None
            # Folded into the next instruction, the register is then dead.
            if c is not None and c.imul2 and c.imul2[0] == fam and c.imul2[2] not in (fam, reg32) \
                    and value < 0x80000000:
                # `mov edx, K; imul rdx, rax` is `imul rdx, rax, K` (K zero-extends, and fits imm32).
                out.append(f"imul {c.imul2[1]}, {c.imul2[2]}, {_imm(value)}")
                folded += 1
                i += 3
                continue
            if c is not None and c.junkable and not c.control and fam not in c.writes \
                    and _dead(code, i + 2, fam):
                names = [n for n in (fam, reg32) if re.search(rf"\b{n}\b", c.op_str)]
                if len(names) == 1:
                    c_text = c.text
                    c.text = re.sub(rf"\b{names[0]}\b", _imm(value), c_text)
                    out.append(c.norm())
                    c.text = c_text
                    folded += 1
                    i += 3
                    continue
            out.append(f"mov {reg32}, {_imm(value)}")
            folded += 1
            i += 2
            continue
        if _junk_pair(img, code, i) or _junk_load(img, code, i):
            junk += 2
            i += 2
            continue
        if _junk(img, code, i):
            junk += 1
            i += 1
            continue
        out.append(a.norm())
        i += 1
    return out, junk, folded


def _tables(md, img: pe.Image, start: int, end: int) -> tuple[int, list[str]] | None:
    """(where the code ends, the cases as offsets from the function's start) when the function's switch
    tables fill the end of its range: every 4-byte word from the first table to `end` must be the RVA of
    an instruction boundary inside the code before it. Anything else (an index-byte table, code or data
    after a table) gives None, and the body then doesn't decode, so it counts as changed."""
    from capstone import x86

    first = None
    pos = start
    while pos < end and (first is None or pos < first):
        insn = next(md.disasm(img.data[pos:min(end, pos + 15)], pos), None)
        if insn is None:
            break
        for op in insn.operands:
            if op.type == x86.X86_OP_MEM and op.mem.base not in (0, x86.X86_REG_RIP) and op.mem.index != 0 \
                    and op.mem.scale == 4 and start < op.mem.disp < end:
                first = op.mem.disp if first is None else min(first, op.mem.disp)
        pos += insn.size
    if first is None or (end - first) % 4:
        return None
    bounds = {i.address for i in md.disasm(img.data[start:first], start)}
    cases = []
    for at in range(first, end, 4):
        w = int.from_bytes(img.data[at:at + 4], "little")
        if w not in bounds:
            return None
        cases.append(f"case {w - start:+#x}")
    return first, cases


def decode(md, img: pe.Image, start: int, end: int) -> _Body | None:
    """The instructions of img[start:end]; None if they don't decode to the end. Switch tables after the
    code are left out (see `compare`)."""
    t = _tables(md, img, start, end)
    stop = t[0] if t else end
    code = [_Insn(md, insn, img) for insn in md.disasm(img.data[start:stop], start)]
    if not code or code[-1].address + code[-1].size != stop:
        return None
    for insn in code:
        insn.func_start = start
    return _Body(code)


def compare(md, old_img: pe.Image, old: tuple[int, int], new_img: pe.Image, new: tuple[int, int]) -> Result:
    """Compare two function bodies (start, end) in their images. `md` must have detail on."""
    a, b = decode(md, old_img, *old), decode(md, new_img, *new)
    if a is None or b is None:
        return Result(False)
    ta, tb = _tables(md, old_img, *old), _tables(md, new_img, *new)
    if (ta[1] if ta else None) != (tb[1] if tb else None):
        return Result(False)
    ca, ja, fa = _canonical(old_img, a)
    cb, jb, fb = _canonical(new_img, b)
    if ca != cb:
        return Result(False)
    return Result(True, ja + jb, fa + fb)
