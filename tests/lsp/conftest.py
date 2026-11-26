"""Fixtures for the `cx lsp` pytest suite.

Run it from the repo root:

    make lsp-test                       # or:
    .venv/bin/python -m pytest tests/lsp -q

Every test drives one `cx lsp` process over stdio (`tests/lsp/lspclient.py`).
Case inputs live in `tests/lsp/cases/` and carry `<<|name|>>` cursor markers;
`tests/lsp/sources/` is the older hand-driven corpus, used as a smoke test.
"""
import os
import subprocess

import pytest

from corpus import CASES, GOLDEN, REPO_ROOT
from lspclient import LspClient, open_case


@pytest.fixture(scope="session")
def repo_root():
    return REPO_ROOT


@pytest.fixture(scope="session")
def golden_dir():
    return GOLDEN


@pytest.fixture(scope="session")
def cx_bin(repo_root):
    """The `cx` binary; built once if the tree has none."""
    binary = os.path.join(repo_root, "cx")
    if not os.access(binary, os.X_OK):
        subprocess.run(["make", "-s", "cx"], cwd=repo_root, check=False)
    if not os.access(binary, os.X_OK):
        pytest.skip("no cx binary; run `make` first")
    return binary


@pytest.fixture
def lsp(cx_bin):
    """An initialized server, shut down (and reaped) after the test."""
    client = LspClient(cx_bin)
    client.initialize()
    try:
        yield client
    finally:
        client.shutdown()


@pytest.fixture
def open_doc(lsp):
    """Open a case file by name: `open_doc("promise_members.cx")`."""

    def _open(name, wait_diagnostics=True):
        return open_case(lsp, os.path.join(CASES, name), wait_diagnostics)

    return _open
