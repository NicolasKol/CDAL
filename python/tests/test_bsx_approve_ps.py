# SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
"""tools/bsx-approve.ps1 is the players' copy of `cdal_tools bsx-approve`. PowerShell isn't run here, so
this checks that it keeps the same approval-hash rules and INI file as the Python tool and the host."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PS = (ROOT / "tools" / "bsx-approve.ps1").read_text(encoding="utf-8")


def test_same_hash_rules_as_the_host():
    host = (ROOT / "bsx" / "lua" / "filesystem.cpp").read_text(encoding="utf-8")
    assert 'append("BSX changes v1\\n")' in host
    assert '"BSX changes v1`n"' in PS
    assert '_stricmp(name.c_str(), "settings.ini") == 0' in host and '-ine "settings.ini"' in PS
    assert '_stricmp(relative.c_str(), "data") == 0' in host and '$child.Name -ieq "data"' in PS
    assert "8 * 1024 * 1024" in host and "8MB" in PS and "1024" in PS
    assert "ReparsePoint" in PS and "FILE_ATTRIBUTE_REPARSE_POINT" in host
    # little-endian 64-bit lengths before each name and each file
    assert PS.count("[BitConverter]::GetBytes([uint64]") == 2


def test_same_ini_and_tiers_as_python():
    doctor = (ROOT / "python" / "cdal_tools" / "bsx_doctor.py").read_text(encoding="utf-8")
    assert '"BSX.Lua.dll.ini"' in doctor and "plugins\\BSX.Lua.dll.ini" in PS
    assert '(tier + ".SHA256", folder.name)' in doctor and 'section = "$tier.SHA256"' in PS
    assert '"Changes"' in PS and '"Native"' in PS
    # both save a UTF-16 BSX.Lua.dll.ini as UTF-8: BSX reads plugin INIs as UTF-8 only
    note = "was UTF-16, which BSX can't read: saved it as UTF-8."
    assert note in PS and note in doctor
    assert "[Text.Encoding]::Unicode.GetBytes" not in PS


def test_the_bsx_zip_ships_it():
    release = (ROOT / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
    assert 'Copy-Item "tools/Approve BSX scripts.cmd", tools/bsx-approve.ps1 pkg/bsx/BSX/' in release
    cmd = (ROOT / "tools" / "Approve BSX scripts.cmd").read_bytes()
    assert b"\r\n" in cmd and b'"%~dp0bsx-approve.ps1"' in cmd


def test_ps1_capability_markers_match_python():
    doctor = (ROOT / "python" / "cdal_tools" / "bsx_doctor.py").read_text(encoding="utf-8")
    for key in ("Lua.ServerCommands", "Lua.SnapshotProvider", "Overlay.Enabled", "BSX.CoSave", "BSX.Gamepad"):
        assert key in doctor and key in PS
    for leaf in ("BSX.Overlay.dll.ini", "bsx.ini"):
        assert leaf in doctor and leaf in PS
