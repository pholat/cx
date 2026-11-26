"""Smoke test over the hand-driven `tests/lsp/sources/` corpus.

The sources were written to reproduce specific editor scenarios (promise
completion, trait vtable pointers, chained fields, coroutines). Here they are
only checked for liveness: every identifier start accepts a `definition` and a
`hover`, every receiver trigger (`.`, `->`, `::`) accepts a `completion`, and no
request is answered with a JSON-RPC error. `LspClient.request` raises
`LspError`, so a server-side error fails the test with the method name.
"""
import os

import pytest

from corpus import SOURCES, source_names
from lspclient import LspError, open_case

# Bounded so the suite stays quick; the positions are deterministic (document
# order), so a regression in the first N positions is still caught.
MAX_IDENTIFIERS = 40


def identifier_starts(text):
    out, inside = [], False
    for line_no, line in enumerate(text.split("\n")):
        for col, ch in enumerate(line):
            if ch.isalnum() or ch == "_":
                if not inside:
                    out.append((line_no, col))
                inside = True
            else:
                inside = False
    return out


def receiver_positions(text):
    """Cursor positions right after a completion trigger (`.`, `->`, `::`)."""
    out = []
    for line_no, line in enumerate(text.split("\n")):
        for col, ch in enumerate(line):
            if ch == ".":
                out.append((line_no, col + 1))
            elif line[col:col + 2] in ("->", "::"):
                out.append((line_no, col + 2))
    return out


@pytest.mark.parametrize("name", source_names())
def test_the_source_corpus_answers_every_query(lsp, name):
    doc = open_case(lsp, os.path.join(SOURCES, name))
    assert doc.diagnostics is not None  # didOpen published a diagnostics list

    for position in identifier_starts(doc.text)[:MAX_IDENTIFIERS]:
        try:
            definition = lsp.definition(doc.uri, *position)
            hover = lsp.hover(doc.uri, *position)
        except LspError as exc:  # pragma: no cover - only on a server defect
            raise AssertionError(
                "%s at %d:%d returned an error: %s"
                % (name, position[0] + 1, position[1] + 1, exc)
            ) from None
        # A location, a list of them or "nothing here" are all valid answers.
        if isinstance(definition, dict):
            assert "uri" in definition and "range" in definition
        if hover is not None:
            assert isinstance(hover.get("contents", {}).get("value"), str)

    for position in receiver_positions(doc.text):
        try:
            items = lsp.completions(doc.uri, *position)
        except LspError as exc:  # pragma: no cover - only on a server defect
            raise AssertionError(
                "%s at %d:%d returned an error: %s"
                % (name, position[0] + 1, position[1] + 1, exc)
            ) from None
        assert all("label" in item for item in items)

    assert lsp.proc.poll() is None, "the server died on %s" % name
