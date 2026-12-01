import struct

from cdal_tools import exeinfo
from cdal_tools.fixture import TIMESTAMP, SIZE_OF_IMAGE, build_image


def _game(tmp_path, paver: bytes | None):
    exe = tmp_path / "bin64" / "CrimsonDesert.exe"
    exe.parent.mkdir()
    exe.write_bytes(build_image())
    if paver is not None:
        (tmp_path / "meta").mkdir()
        (tmp_path / "meta" / "0.paver").write_bytes(paver)
    return exe


def test_game_version_and_hash_from_the_game_folder(tmp_path):
    # meta/0.paver as on 1.0.0.3732 (2.05.01): three little-endian 16-bit numbers, then more data.
    exe = _game(tmp_path, struct.pack("<3H", 2, 5, 1) + b"\x01\x00\x00\x00\x06\x00dlc_01")
    info = exeinfo.exe_info(exe, TIMESTAMP, SIZE_OF_IMAGE)
    assert info["game_version"] == "2.05.01" and info["game_version_from"] == "game files"
    assert len(info["exe_sha256"]) == 64 and info["exe_size"] == exe.stat().st_size


def test_no_version_without_paver_and_nothing_for_another_exe(tmp_path):
    exe = _game(tmp_path, b"\x02\x00")
    assert "game_version" not in exeinfo.exe_info(exe, TIMESTAMP, SIZE_OF_IMAGE)
    assert exeinfo.exe_info(exe, TIMESTAMP + 1, SIZE_OF_IMAGE) == {}
