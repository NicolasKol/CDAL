"""cdal disasm: read-only disassembly at an RVA, with CDAL ID names for the targets."""
import struct
from types import SimpleNamespace

import pytest

from cdal_tools import disasm, fixture, pe
from cdal_tools.cli import main
from cdal_tools.sourcedb import BuildValue

pytest.importorskip("capstone")


def _exe(tmp_path):
    raw = bytearray(fixture.build_image())
    raw[0x11FC:0x1200] = b"\xCC" * 4  # MSVC-style padding before the function at 0x1200
    raw[0x2100:0x210A] = b"Wind::Up\0\0"  # a string the lea at 0x1500 points at
    raw[0x2040:0x2048] = struct.pack("<Q", 0x1234)  # sGlobal's value
    # movss xmm0, [rip+0x2050]; ret, and 1.5f at 0x2050
    raw[0x1700:0x1709] = b"\xF3\x0F\x10\x05" + struct.pack("<i", 0x2050 - 0x1708) + b"\xC3"
    raw[0x2050:0x2054] = struct.pack("<f", 1.5)
    p = tmp_path / "game.exe"
    p.write_bytes(bytes(raw))
    return p


def _db(img):
    sym = lambda i, n, k: SimpleNamespace(id=i, name=n, kind=k)  # noqa: E731
    build = SimpleNamespace(build="1.0.0.1", pe_timestamp=img.timestamp, size_of_image=img.size_of_image,
                            values={7: BuildValue(0x1300), 8: BuildValue(0x2040), 9: BuildValue(0x30)})
    return SimpleNamespace(builds=[build], symbols=[sym(7, "Thing::Direct", "function"),
                                                    sym(8, "sGlobal", "data"), sym(9, "Thing::Field", "offset")])


def test_disasm_names_targets_and_finds_the_function_start(tmp_path):
    exe = _exe(tmp_path)
    img = pe.load_image(exe)
    assert disasm.function_start(img, 0x1203) == 0x1200
    text = disasm.run(exe, 0x1203, 6, True, _db(img))
    assert "build 1.0.0.1" in text and "function starts at 0x1200" in text
    assert "> 0x00001203" in text and "call" in text and "ID 7 Thing::Direct" in text
    text = disasm.run(exe, 0x1100, 3, False, _db(img))
    assert "ID 8 sGlobal" in text and "Thing::Field" not in text  # offsets aren't addresses
    text = disasm.run(exe, 0x1306, 2, False, _db(img))
    assert "inside ID 7 Thing::Direct+0x6" in text


def test_disasm_inside_labels_follow_the_exception_table(tmp_path):
    exe = _exe(tmp_path)
    img = pe.load_image(exe)
    # 0x1400 is after ID 7 (0x1300) but the exception table has no function there: no label.
    assert "inside" not in disasm.run(exe, 0x1400, 1, False, _db(img))
    # 0x1600 is a chained part of ID 7's function.
    assert "inside ID 7 Thing::Direct (part at 0x1600)+0x3" in disasm.run(exe, 0x1603, 1, False, _db(img))
    # Without an exception table it falls back to the guess.
    raw = bytearray(exe.read_bytes())
    struct.pack_into("<II", raw, 0x80 + 24 + 112 + 3 * 8, 0, 0)
    exe.write_bytes(bytes(raw))
    img = pe.load_image(exe)
    assert "inside ID 7 Thing::Direct+0x100" in disasm.run(exe, 0x1400, 1, False, _db(img))


def test_disasm_shows_values_at_data_targets(tmp_path):
    exe = _exe(tmp_path)
    img = pe.load_image(exe)
    assert "ID 8 sGlobal = 0x1234" in disasm.run(exe, 0x1100, 1, False, _db(img))
    assert "-> 0x2050 = 1.5f" in disasm.run(exe, 0x1700, 1, False)


def test_disasm_cli(tmp_path, capsys):
    exe = _exe(tmp_path)
    assert main(["disasm", str(exe), "0x1300", "-n", "4"]) == 0
    out = capsys.readouterr().out
    assert "> 0x00001300" in out and "push rbx" in out and "unknown to the database" in out
    assert main(["disasm", str(exe), "0x999999"]) == 1
    assert "outside the image" in capsys.readouterr().err


def test_disasm_shows_strings_at_data_targets(tmp_path):
    exe = _exe(tmp_path)
    text = disasm.run(exe, 0x1500, 1, False)
    assert '"Wind::Up"' in text


def test_xrefs_lists_callers_and_readers(tmp_path, capsys):
    pytest.importorskip("numpy")
    exe = _exe(tmp_path)
    img = pe.load_image(exe)
    text = disasm.xrefs(img, 0x1300, db=_db(img))
    assert "1 reference(s) to 0x1300 (ID 7 Thing::Direct)" in text and "0x00001203  call/jmp  call" in text
    assert "3 pointer(s) to 0x1300 in data" in text
    assert "0x00002348  pointer   vtable 0x2348 slot 0 (+0x0) of .?AVFixture@test@@" in text
    assert "of .?AVLocal@?1??run@test@@YAXXZ@" in text
    text = disasm.xrefs(img, 0x1200, db=_db(img))
    assert "0x00002550  pointer   vtable 0x2548 slot 1 (+0x8) of .?AVBase@test@@" in text
    text = disasm.xrefs(img, 0x2040, db=_db(img))
    assert "0x00001100  data" in text and "mov rax" in text
    assert main(["xrefs", str(exe), "0x2100"]) == 0
    assert "0x00001500  data" in capsys.readouterr().out


def test_entry_jump_follows_a_single_jump_stub():
    """PF-045: an entry that is one jmp (rel32 or rel8) gives its target; anything else gives None."""
    data = bytearray(0x100)
    data[0x10:0x15] = b"\xE9" + struct.pack("<i", 0x40 - 0x15)
    data[0x20:0x22] = b"\xEB" + struct.pack("<b", -0x12)
    data[0x30:0x33] = b"\x48\x89\x5C"
    img = pe.Image(bytes(data), 0, len(data))
    assert disasm.entry_jump(img, 0x10) == 0x40
    assert disasm.entry_jump(img, 0x20) == 0x10
    assert disasm.entry_jump(img, 0x30) is None
