"""CTest cross-language check of the native dump normalizer, without game files."""
import sys

from cdal_tools import fixture, pe
from cdal_tools.pattern import parse_ops, resolve_signature

image = pe.load_image(sys.argv[1])
assert image.data[0x1000:] == fixture.build_image()[0x1000:]
for _, name, kind, pattern, ops, index, expected in fixture.SYMBOLS:
    result = resolve_signature(image, pattern, parse_ops(ops), index)
    assert result.ok == (expected is not None), (name, result)
    if result.ok:
        assert result.value == expected and result.is_value == (kind == "offset"), (name, result)
print(f"native dump -> Python: all {len(fixture.SYMBOLS)} signature outcomes match, including RTTI and str")
