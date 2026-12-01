"""A function ID that moves onto a tiny shared stub is a finding (PF-072)."""

from cdal_tools import audit


def _facts(size, stub):
    return {"section": ".text", "executable": True, "function start": True, "body size": size, "body": "x",
            "stub": stub}


def test_a_function_that_became_a_stub_is_flagged():
    why = audit._differences(_facts(147, False), _facts(3, True), audit.ORDER)
    assert why == [f"now a stub of at most {audit.STUB_BYTES} bytes (a moved vtable slot?)"]


def test_a_stub_that_stays_a_stub_is_not():
    assert audit._differences(_facts(3, True), _facts(3, True), audit.ORDER) == []


def test_older_facts_without_the_stub_field_are_not_flagged():
    old = _facts(147, False)
    del old["stub"]
    assert audit._differences(old, _facts(147, False), audit.ORDER) == []
