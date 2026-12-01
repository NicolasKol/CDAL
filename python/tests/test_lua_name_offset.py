# SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
"""ID 457's checked instruction encodings, including the implicit zero operand."""
import json
from pathlib import Path

import pytest

from cdal_tools.pattern import parse_ops, resolve_signature, run_ops
from cdal_tools.pe import Image

ROOT = Path(__file__).resolve().parents[2]
SYMBOL = next(s for s in json.loads((ROOT / "db/symbols/lua_read_offsets.json").read_text(encoding="utf-8"))["symbols"]
              if s["name"] == "DefinitionRow::InternalName")

# Actual bytes at the five name loads listed in READS_CONTRACT.md. The suffix
# reads the holder's text pointer and checks null/empty before comparing names.
SUFFIX = bytes.fromhex("48 8B 08 48 85 C9 74 09 80 39 00 74 04 32 D2 EB 02 B2 01 4D 85 C0")


@pytest.mark.parametrize("build", [2976, 3392, 3424, 3446, 3460])
def test_name_member_encoding_resolves_to_stored_value(build):
    code = bytes.fromhex("48 8B 40 08" if build == 2976 else "48 8B 00") + SUFFIX
    img = Image(code, 0, len(code))
    results = [resolve_signature(img, s["pattern"], parse_ops(s["ops"])) for s in SYMBOL["signatures"]]
    accepted = [r for r in results if r.ok]
    stored = json.loads((ROOT / f"db/builds/1.0.0.{build}.json").read_text(encoding="utf-8"))["values"][str(SYMBOL["id"])]
    assert len(accepted) == 1
    assert accepted[0].is_value and accepted[0].matches == 1
    assert accepted[0].value == int(stored["value"], 0) == (8 if build == 2976 else 0)


@pytest.mark.parametrize("instruction", ["48 8B 40 08", "48 8B 40 00", "48 8B 03", "48 8B 08"])
def test_zero_recipe_refuses_another_operand_encoding(instruction):
    # Reading a random zero from another operand is not evidence of this member.
    # Even an equivalent explicit-disp8 form needs its own checked signature.
    code = bytes.fromhex(instruction) + SUFFIX
    img = Image(code, 0, len(code))
    sig = SYMBOL["signatures"][1]
    assert not resolve_signature(img, sig["pattern"], parse_ops(sig["ops"])).ok
    assert not run_ops(img, 0, parse_ops(sig["ops"])).ok
