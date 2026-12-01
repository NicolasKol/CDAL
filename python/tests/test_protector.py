"""protector.compare: protector-only rewrites count as the same code, real changes never do.

The code below is hand-assembled generic x86-64 (no game bytes): an "old" body at 0x1000 and variants of
a "new" body at 0x1100, in a fake image with an executable section and a data section.
"""

import struct

import pytest

from cdal_tools import pe, protector

TEXT, DATA = 0x1000, 0x2000
JUNK = 0x1F00           # a word in the executable section that junk writes may hit
TABLE = 0x1F10          # a protector constant table entry in the executable section
TABLE_DATA = 0x2010     # the same value, but in the data section (never trusted for a hidden constant)
SECRET = 0x6024A48B     # SECRET ^ 0x6024A53B == 0x1B0


def _rip(at: int, length: int, target: int) -> bytes:
    return struct.pack("<i", target - (at + length))


class _Asm:
    def __init__(self, at: int):
        self.at, self.code = at, b""

    def raw(self, b: bytes):
        self.code += b
        return self

    def rip(self, prefix: bytes, target: int, suffix: bytes = b""):
        n = len(prefix) + 4 + len(suffix)
        return self.raw(prefix + _rip(self.at + len(self.code), n, target) + suffix)


def _image(old: bytes, new: bytes) -> pe.Image:
    data = bytearray(0x3000)
    data[0x1000:0x1000 + len(old)] = old
    data[0x1100:0x1100 + len(new)] = new
    struct.pack_into("<I", data, TABLE, SECRET)
    struct.pack_into("<I", data, TABLE_DATA, SECRET)
    return pe.Image(bytes(data), 0, len(data), [pe.Section(".text", TEXT, 0x1000, 0x60000020),
                                                pe.Section(".data", DATA, 0x1000, 0xC0000040)])


def _old(rbx_live=False) -> bytes:
    a = _Asm(0x1000)
    a.rip(b"\x48\x8B\x15", DATA)              # mov rdx, [rip+data]   (dead: reloaded below)
    a.raw(b"\xB8\x06\x00\x00\x00")            # mov eax, 6
    a.raw(b"\xB9\x08\x00\x00\x00")            # mov ecx, 8
    a.raw(b"\x80\x7C\x24\x30\x00")            # cmp byte [rsp+0x30], 0
    a.raw(b"\x0F\x45\xC1")                    # cmovne eax, ecx
    a.raw(b"\x48\x8D\x54\x24\x50")            # lea rdx, [rsp+0x50]
    a.raw(b"\x4C\x8D\x9C\x24\xB0\x01\x00\x00")  # lea r11, [rsp+0x1b0]
    if rbx_live:
        a.raw(b"\x48\x89\xD8")                # mov rax, rbx
    a.raw(b"\x49\x8B\x5B\x18")                # mov rbx, [r11+0x18]
    a.raw(b"\xC3")                            # ret
    return a.code


def _new(junk_target=JUNK, table=TABLE, eax=6, rbx_live=False, lea_disp=None) -> bytes:
    a = _Asm(0x1100)
    a.rip(b"\x21\x15", junk_target)           # and [rip+junk], edx   (junk store)
    a.raw(b"\xB8" + struct.pack("<I", eax))   # mov eax, 6
    a.raw(b"\xB9\x08\x00\x00\x00")
    a.raw(b"\x80\x7C\x24\x30\x00")
    a.raw(b"\x0F\x45\xC1")
    a.raw(b"\x48\x8D\x54\x24\x50")
    if lea_disp is not None:
        a.raw(b"\x4C\x8D\x9C\x24" + struct.pack("<I", lea_disp))
    else:
        a.rip(b"\x8B\x1D", table)             # mov ebx, [rip+table]
        a.raw(b"\x81\xF3\x3B\xA5\x24\x60")    # xor ebx, 0x6024a53b
        a.raw(b"\x4C\x8D\x1C\x1C")            # lea r11, [rsp+rbx]
    if rbx_live:
        a.raw(b"\x48\x89\xD8")                # mov rax, rbx  (reads the hidden constant's register)
    a.raw(b"\x49\x8B\x5B\x18")
    a.raw(b"\xC3")
    return a.code


def _compare(new: bytes, old: bytes | None = None) -> protector.Result:
    capstone = pytest.importorskip("capstone")
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    md.detail = True
    old = old or _old()
    img = _image(old, new)
    return protector.compare(md, img, (0x1000, 0x1000 + len(old)), img, (0x1100, 0x1100 + len(new)))


def test_junk_store_and_hidden_constant_are_the_same_code():
    r = _compare(_new())
    assert r.same and r.folded == 1 and r.junk >= 2
    assert r.text().startswith("protector-only rewrite (")


def test_identical_code_is_the_same():
    r = _compare(_new(lea_disp=0x1B0), old=_new(lea_disp=0x1B0))
    assert r.same and r.folded == 0


def test_a_different_constant_is_a_real_change():
    assert not _compare(_new(lea_disp=0x1B8)).same


def test_a_hidden_constant_with_another_value_is_a_real_change():
    assert not _compare(_new(table=TABLE + 4)).same   # the table word there is 0


def test_a_hidden_constant_from_the_data_section_is_not_trusted():
    assert not _compare(_new(table=TABLE_DATA)).same


def test_a_store_outside_the_code_sections_is_never_junk():
    assert not _compare(_new(junk_target=DATA + 0x40)).same


def test_a_conditional_move_reads_its_destination():
    # Capstone lists cmov's destination as written only; eax=7 before it is a real change.
    assert not _compare(_new(eax=7)).same


def test_a_hidden_constant_whose_register_is_read_later_is_kept():
    # Old: rax = the caller's rbx. New: rax = 0x1B0. Same text otherwise, so only liveness tells them apart.
    assert not _compare(_new(rbx_live=True), old=_old(rbx_live=True)).same


def test_entry_thunks_are_followed():
    from types import SimpleNamespace

    from cdal_tools import audit

    data = bytearray(0x3000)
    data[0x1000:0x1005] = b"\xE9" + _rip(0x1000, 5, 0x1080)   # jmp 0x1080
    data[0x1080:0x1085] = b"\xE9" + _rip(0x1080, 5, 0x1200)   # jmp 0x1200
    data[0x1200] = 0xC3
    view = SimpleNamespace(img=pe.Image(bytes(data), 0, len(data), []))
    assert audit._View.entry(view, 0x1000) == 0x1200
    assert audit._View.entry(view, 0x1200) == 0x1200


def test_undecodable_bodies_are_not_the_same():
    assert not _compare(_new()[:-3]).same


# Forms first seen on 1.0.0.3527 and 3576 (hand-assembled, no game bytes).

def _body(*parts: bytes) -> bytes:
    return b"".join(parts)


def _lea_rip(at: int, reg_rdx=True, target=JUNK) -> bytes:
    return b"\x48\x8D\x15" + _rip(at, 7, target)          # lea rdx, [rip+target]


def test_constant_first_hidden_constant_is_the_same_code():
    # old: lea r11, [rsp+0x1b0]; ret     new: mov ebx, K; xor ebx, [rip+table]; lea r11, [rsp+rbx]; ret
    old = b"\x4C\x8D\x9C\x24\xB0\x01\x00\x00\x49\x8B\x5B\x18\x4C\x89\xD8\xC3"  # mov rbx, [r11+0x18]; mov rax, r11
    a = _Asm(0x1100)
    a.raw(b"\xBB\x3B\xA5\x24\x60")                         # mov ebx, 0x6024a53b
    a.rip(b"\x33\x1D", TABLE)                              # xor ebx, [rip+table]
    a.raw(b"\x4C\x8D\x1C\x1C\x49\x8B\x5B\x18\x4C\x89\xD8\xC3")  # lea r11, [rsp+rbx]; ...
    r = _compare(a.code, old=old)
    assert r.same and r.folded == 1


def test_junk_store_through_a_pointer_into_code_is_junk():
    old = b"\xB8\x06\x00\x00\x00\xC3"                       # mov eax, 6; ret
    a = _Asm(0x1100)
    a.rip(b"\x48\x8D\x15", JUNK)                           # lea rdx, [rip+junk]
    a.raw(b"\x66\x81\x2A\x95\x4C")                         # sub word [rdx], 0x4c95
    a.raw(b"\xB8\x06\x00\x00\x00\xC3")
    r = _compare(a.code, old=old)
    assert r.same and r.junk == 2


def test_a_store_through_a_pointer_into_data_is_kept():
    old = b"\xB8\x06\x00\x00\x00\xC3"
    a = _Asm(0x1100)
    a.rip(b"\x48\x8D\x15", DATA + 0x40)                    # lea rdx, [rip+data]
    a.raw(b"\xC6\x02\x2F")                                 # mov byte [rdx], 0x2f
    a.raw(b"\xB8\x06\x00\x00\x00\xC3")
    assert not _compare(a.code, old=old).same


def test_a_pointer_that_is_used_later_is_kept():
    old = b"\xB8\x06\x00\x00\x00\xC3"
    a = _Asm(0x1100)
    a.rip(b"\x48\x8D\x15", JUNK)                           # lea rdx, [rip+junk]
    a.raw(b"\xC6\x02\x2F")                                 # mov byte [rdx], 0x2f
    a.raw(b"\x48\x89\xD0\xC3")                             # mov rax, rdx; ret  (reads rdx)
    assert not _compare(a.code, old=old + b"").same


def test_a_load_used_only_by_a_junk_store_is_junk():
    old = b"\xB8\x06\x00\x00\x00\xC3"
    a = _Asm(0x1100)
    a.rip(b"\x66\x8B\x15", TABLE)                          # mov dx, [rip+table]
    a.rip(b"\x66\x01\x15", JUNK)                           # add [rip+junk], dx
    a.raw(b"\xB8\x06\x00\x00\x00\xC3")
    r = _compare(a.code, old=old)
    assert r.same and r.junk == 2


def test_immediates_compare_at_their_operand_size():
    old = b"\x41\x83\xF9\xFF\x0F\x94\xC0\xC3"               # cmp r9d, -1; sete al; ret
    new = b"\x41\x81\xF9\xFF\xFF\xFF\xFF\x0F\x94\xC0\xC3"   # cmp r9d, 0xffffffff; sete al; ret
    assert _compare(new, old=old).same
    assert not _compare(b"\x41\x81\xF9\xFE\xFF\xFF\xFF\x0F\x94\xC0\xC3", old=old).same


def test_the_zero_idiom_does_not_read_its_register():
    # A dead `sub rdx, [rip+junk]` before `xor edx, edx` is junk.
    old = b"\x31\xD2\x89\xD0\xC3"                           # xor edx, edx; mov eax, edx; ret
    a = _Asm(0x1100)
    a.rip(b"\x48\x2B\x15", JUNK)                           # sub rdx, [rip+junk]
    a.raw(old)
    assert _compare(a.code, old=old).same


def test_a_hidden_constant_as_an_imul_factor():
    old = b"\x48\x69\xD0\xD0\x00\x00\x00\x48\x89\xD0\xC3"   # imul rdx, rax, 0xd0; mov rax, rdx; ret
    a = _Asm(0x1100)
    a.rip(b"\x8B\x15", TABLE)                              # mov edx, [rip+table]
    a.raw(b"\x81\xF2" + struct.pack("<I", SECRET ^ 0xD0))   # xor edx, K   (edx = 0xd0)
    a.raw(b"\x48\x0F\xAF\xD0\x48\x89\xD0\xC3")             # imul rdx, rax; mov rax, rdx; ret
    assert _compare(a.code, old=old).same


def test_cmpxchg_sets_the_flags():
    # mov edx,[t]; xor edx,K (=1); lock cmpxchg [rcx+0x4b], dl; sete: the xor's flags die at cmpxchg.
    old = b"\xBA\x01\x00\x00\x00\xF0\x0F\xB0\x51\x4B\x0F\x94\xC0\xC3"   # ...; sete al; ret
    a = _Asm(0x1100)
    a.rip(b"\x8B\x15", TABLE)
    a.raw(b"\x81\xF2" + struct.pack("<I", SECRET ^ 1))
    a.raw(b"\xF0\x0F\xB0\x51\x4B\x0F\x94\xC0\xC3")
    assert _compare(a.code, old=old).same


def _switch(at: int, case_offsets) -> bytes:
    # cmp eax, n; ja end; lea r8, [rip+image]; mov ecx, [r8+rax*4+table]; add rcx, r8; jmp rcx;
    # cases: nop*; ret ... ; then the table of case RVAs.
    head = bytearray()
    head += b"\x83\xF8" + bytes([len(case_offsets) - 1])   # cmp eax, n-1
    head += b"\x77\x00"                                     # ja +0 (patched below)
    head += b"\x4C\x8D\x05" + _rip(at + len(head), 7, 0)    # lea r8, [rip+image base 0]
    mov_at = len(head)
    head += b"\x41\x8B\x8C\x80\x00\x00\x00\x00"             # mov ecx, [r8+rax*4+disp32]
    head += b"\x4C\x01\xC1\xFF\xE1"                         # add rcx, r8; jmp rcx
    body = head + b"\x90\x90\x90\xC3\x90\xC3"
    ja_to = len(body) - 1
    body[3] = ja_to - 4
    table = at + len(body)
    struct.pack_into("<I", body, mov_at + 4, table)
    for off in case_offsets:
        body += struct.pack("<I", at + len(head) + off)
    return bytes(body)


def test_switch_tables_compare_by_case_offsets():
    old, new = _switch(0x1000, [0, 3, 4]), _switch(0x1100, [0, 3, 4])
    assert old != new
    assert _compare(new, old=old).same


def test_a_switch_case_that_moved_is_a_real_change():
    assert not _compare(_switch(0x1100, [0, 4, 4]), old=_switch(0x1000, [0, 3, 4])).same


def test_a_switch_table_entry_outside_the_code_is_not_trusted():
    assert not _compare(_switch(0x1100, [0, 3, 0x200]), old=_switch(0x1000, [0, 3, 0x200])).same


def test_a_constant_first_hidden_constant_with_another_value_is_a_real_change():
    old = b"\x4C\x8D\x9C\x24\xB0\x01\x00\x00\x49\x8B\x5B\x18\x4C\x89\xD8\xC3"
    a = _Asm(0x1100)
    a.raw(b"\xBB\x33\xA5\x24\x60")                         # mov ebx, 0x6024a533 (gives 0x1b8)
    a.rip(b"\x33\x1D", TABLE)
    a.raw(b"\x4C\x8D\x1C\x1C\x49\x8B\x5B\x18\x4C\x89\xD8\xC3")
    assert not _compare(a.code, old=old).same
