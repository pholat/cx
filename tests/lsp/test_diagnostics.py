"""Diagnostics: the file, line and token a message names.

These are the regression tests for the `stm32h533-cx` findings turned into
`tests/golden/import_diagnostic/` (see `doc/roadmap.md`): an error inside an
imported header must be published under the *header's* URI and line, and the
importer — which may not even have that line — must stay clean.
"""
import os
import re

from lspclient import open_case

ERR_RE = re.compile(
    r"^(?P<file>.+?):(?P<line>\d+):(?P<col>\d+): error: (?P<msg>.+)$"
)


def _case_dir(golden_dir):
    return os.path.join(golden_dir, "import_diagnostic")


def test_an_import_error_is_not_reported_against_the_importer(lsp, golden_dir):
    """`entry.fail.cx` is four lines long; the fault is on line 6 of the header,
    so publishing it here would be a location that cannot exist."""
    entry = os.path.join(_case_dir(golden_dir), "entry.fail.cx")
    doc = open_case(lsp, entry)
    assert doc.diagnostics == []


def test_an_import_error_names_the_imported_file(lsp, golden_dir):
    header = os.path.join(_case_dir(golden_dir), "broken.fail.hx")
    doc = open_case(lsp, header)

    # The expected file:line:col: message is the `cx build` golden for the same
    # broken header (`entry.fail.err`), so the editor and the transpiler cannot
    # drift apart without failing this test.
    with open(os.path.join(_case_dir(golden_dir), "entry.fail.err")) as f:
        expected = ERR_RE.match(f.readline().rstrip("\n"))
    assert expected, "entry.fail.err no longer holds a `file:line:col: error:` line"

    assert len(doc.diagnostics) == 1
    diag = doc.diagnostics[0]
    assert diag["severity"] == 1
    assert diag["source"] == "cx"
    assert diag["message"] == expected.group("msg")
    assert diag["range"]["start"] == {
        "line": int(expected.group("line")) - 1,
        "character": int(expected.group("col")) - 1,
    }
    assert os.path.basename(expected.group("file")) == "broken.fail.hx"
    assert doc.uri.endswith("/import_diagnostic/broken.fail.hx")
    assert diag["range"]["start"]["line"] < len(doc.lines)


def test_the_reported_token_is_at_the_reported_position(lsp, golden_dir):
    """The message quotes `;`, and the reported column is that `;`."""
    header = os.path.join(_case_dir(golden_dir), "broken.fail.hx")
    doc = open_case(lsp, header)
    diag = doc.diagnostics[0]
    start = diag["range"]["start"]
    line = doc.lines[start["line"]]
    assert line[start["character"]] == ";"
    assert "unexpected ';'" in diag["message"]
