import json

import pytest

from cdal_tools import cli, discover, fixture, gamestrings, match, pe

F = fixture.MATCH_FUNCTIONS
KOREAN = fixture.MATCH_KOREAN


def _image(text: bytes, new: bool = False) -> pe.Image:
    """The function-matching fixture with Root's string replaced by `text` (already encoded, NUL-terminated)."""
    raw = bytearray(fixture.build_match_image(new))
    s = fixture.MATCH_STRING[new]
    raw[s : s + 0x60] = bytes(0x60)
    raw[s : s + len(text)] = text
    return pe.map_image(bytes(raw))


@pytest.fixture(autouse=True)
def _numpy():
    pytest.importorskip("numpy")


def test_looks_korean_tells_text_from_noise():
    assert gamestrings.looks_korean("아이템 정보를 찾을 수 없다")
    assert gamestrings.looks_korean("[기믹이 하우징 모드 상태인지] IsGimmickHousingMode()")
    # random syllables from packed data, and a lookup table of the alphabet, are not messages
    assert not gamestrings.looks_korean("⼄瑭퐄쿿℆")
    assert not gamestrings.looks_korean("꺐꺘꺠꺨꺰꺸껀껈")
    assert not gamestrings.looks_korean("abc")


@pytest.mark.parametrize("encoding,raw", [
    ("utf-8", KOREAN.encode("utf-8") + b"\0"),
    ("utf-16-le", KOREAN.encode("utf-16-le") + b"\0\0"),
    ("cp949", KOREAN.encode("cp949") + b"\0"),
    ("ascii", b"InventoryInfo _maxSlot\0"),
    ("utf-16-le", "InventoryInfo".encode("utf-16-le") + b"\0\0"),
])
def test_scan_reads_every_encoding_code_points_at(encoding, raw):
    img = _image(raw)
    (s,) = gamestrings.scan(img)
    assert s.encoding == encoding
    assert s.rva == fixture.MATCH_STRING[0]
    assert s.refs == [F["Root"][0] + 4]  # the lea in Root
    assert s.korean == (encoding not in ("ascii",) and "Inventory" not in s.text)


def test_text_nothing_points_at_does_not_count():
    raw = bytearray(fixture.build_match_image(False))
    t = "아무도 쓰지 않는 문자열입니다".encode("utf-16-le") + b"\0\0"
    raw[0x2600 : 0x2600 + len(t)] = t
    img = pe.map_image(bytes(raw))
    assert [s.rva for s in gamestrings.scan(img)] == [fixture.MATCH_STRING[0]]


def test_search_takes_korean_words_and_filters():
    img = _image(KOREAN.encode("utf-16-le") + b"\0\0")
    ss = gamestrings.scan(img)
    assert gamestrings.search(ss, ["아이템"]) == ss
    assert gamestrings.search(ss, ["inventory"]) == []
    assert gamestrings.search(ss, [], encodings=("utf-8",)) == []
    assert gamestrings.search(ss, [], korean_only=True) == ss


def test_topics_are_type_and_member_names():
    assert gamestrings.topics("InventoryInfo의 _maxSlot를 읽어들이는데 실패했다. [Line: %#]") == ["InventoryInfo", "_maxSlot"]


def test_matcher_anchors_on_utf16_strings():
    pytest.importorskip("capstone")
    text = KOREAN.encode("utf-16-le") + b"\0\0"
    old, new = match.load(_image(text)), match.load(_image(text, True))
    (s,) = old.strings[F["Root"][0]]
    assert s.startswith(b"w:") and s[2:].decode("utf-8") == KOREAN
    m = match.match(old, new)
    assert m.pairs[F["Root"][0]].how == "string" and m.pairs[F["Root"][0]].new == F["Root"][1]
    # without UTF-16 the rewritten functions have no anchor at all
    assert not match.match(match.load(_image(text), wide=False), match.load(_image(text, True), wide=False)).pairs


def test_strings_command(tmp_path, capsys):
    exe = tmp_path / "game.exe"
    raw = bytearray(fixture.build_match_image(False))
    t = KOREAN.encode("utf-16-le") + b"\0\0"
    s = fixture.MATCH_STRING[0]
    raw[s : s + 0x60] = bytes(0x60)
    raw[s : s + len(t)] = t
    exe.write_bytes(bytes(raw))
    out = tmp_path / "s.json"
    assert cli.main(["--db", str(tmp_path / "nodb"), "strings", str(exe), "아이템", "--json", str(out)]) == 0
    text = capsys.readouterr().out
    assert "utf-16-le 1 (1 Korean)" in text and KOREAN in text and "no CDAL ID" in text
    got = json.loads(out.read_text(encoding="utf-8"))
    assert got["total"] == 1 and got["strings"][0]["users"][0]["function"] == F["Root"][0]


def test_discover_reports_topics_and_candidates(tmp_path):
    img = _image("InventoryInfo의 _maxSlot를 읽어들이는데 실패했다".encode("utf-8") + b"\0")
    r = discover.run(img, None)
    assert r.counts["utf-8"] == {"all": 1, "korean": 1}
    assert {t.name for t in r.topics} == {"InventoryInfo", "_maxSlot"}
    (c,) = r.candidates
    assert c.function == F["Root"][0] and c.korean == 1
    md = discover.markdown(r)
    assert "`InventoryInfo`" in md and "## Named condition functions" in md
    assert discover.to_json(r)["candidates"][0]["function"] == f"0x{F['Root'][0]:X}"
