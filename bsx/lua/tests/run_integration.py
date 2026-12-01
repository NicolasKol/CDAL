"""Run the real Lua DLL/BSX loader against synthetic CDAL data, without the game."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from cdal_tools import binfmt


exe, plugin, fixture, scratch = map(Path, sys.argv[1:])
scratch.mkdir(parents=True, exist_ok=True)
root = Path(tempfile.mkdtemp(prefix="integration-", dir=scratch))
data = exe.read_bytes()
pe = struct.unpack_from("<I", data, 0x3C)[0]
assert data[pe:pe + 4] == b"PE\0\0"
timestamp = struct.unpack_from("<I", data, pe + 8)[0]
image_size = struct.unpack_from("<I", data, pe + 24 + 56)[0]
pack = root / "scripts/good/fixture.cdal"
pack.parent.mkdir(parents=True)
pack.write_bytes(binfmt.write(binfmt.CdalFile("lua-test", timestamp, image_size, binfmt.FLAG_HAS_VALUES, [
    binfmt.Entry(1, "Fixture::DOS", "data", "verified", 1),
    binfmt.Entry(2, "Fixture::Missing", "data"),
    binfmt.Entry(3, "Fixture::Offset", "offset", "resolved", 24),
])))
result = subprocess.run([str(exe), str(plugin), str(fixture), str(root)], env=os.environ)
raise SystemExit(result.returncode)
