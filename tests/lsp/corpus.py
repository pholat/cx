"""Where the LSP test inputs live.

`cases/` holds one `.cx` per behaviour, with `<<|name|>>` cursor markers
(`lspclient.read_case`). `sources/` is the older hand-driven corpus, kept as a
smoke-test input: every file is opened and queried at many positions. Its files
are named after the shape they probe (`trait_vtable_arrow.cx`, ...).
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(os.path.dirname(HERE))
CASES = os.path.join(HERE, "cases")
SOURCES = os.path.join(HERE, "sources")
GOLDEN = os.path.join(REPO_ROOT, "tests", "golden")


def _names(directory):
    return sorted(name for name in os.listdir(directory)
                  if name.endswith(".cx"))


def case_names():
    return _names(CASES)


def source_names():
    return _names(SOURCES)
