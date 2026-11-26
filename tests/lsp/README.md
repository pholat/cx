# `cx lsp` tests (pytest)

Behaviour tests for the language server. They drive a real `cx lsp` process
over stdio — the same binary, framing and requests an editor sends — so they
pin the wire behaviour rather than C internals:

```
make lsp-test                                   # .venv/bin/python if present
.venv/bin/python -m pytest -q tests/lsp         # the same thing
```

The suite is sub-second. It needs a built `cx` (`make`); a missing binary is
skipped with a message rather than failed.

## Layout

| path | role |
| :-- | :-- |
| `lspclient.py` | the client: `Content-Length` framing, a reader thread, `initialize`/`didOpen`/`didChange`/`didClose`/`shutdown`, `request`, `wait_notification`, and the `Document` wrapper used by tests |
| `corpus.py` | where the inputs live (`cases/`, `sources/`, `tests/golden/`) |
| `conftest.py` | fixtures: `cx_bin`, `lsp` (one initialized server per test), `open_doc`, `golden_dir` |
| `cases/*.cx` | one behaviour per file, with `<<|name|>>` cursor markers |
| `sources/*.cx` | the older hand-driven corpus, used as a liveness smoke test (named after what they probe, see below) |
| `helpers/*.py` | the manual drivers (`lspdrv.py`, `lspsweep.py`) kept for hand-poking |

Manual drivers (they print, the tests assert):

```
.venv/bin/python tests/lsp/helpers/lspdrv.py tests/lsp/cases/navigation.cx \
    call:definition call:hover field:hover
.venv/bin/python tests/lsp/helpers/lspsweep.py ./cx /tmp/before.txt
```

`lspdrv.py` accepts a `<<|name|>>` marker name or a 0-based `line:char`;
`lspsweep.py` sweeps a directory of plain `.cx` files (default
`tests/golden`) and writes one line per position/method, so two runs diff
cleanly.

### `sources/` corpus

Each file was written by hand to probe one shape; the name says which.

| file | shape |
| :-- | :-- |
| `coro_promise_result.cx` | a promise (`auto a = make_work(); await (a);`) read as `a.result.a` |
| `coro_promise_dot.cx` | the same, left at `a.` while typing |
| `coro_payload_dot.cx` | the same, left at `a.result.` while typing |
| `coro_payload_fields.cx` | the complete form, reading both `a.result.a` and `a.result.b` |
| `coro_overview.cx` | the large coroutine tour (`yield`/`await`/`terminate`, combinators, RAII) |
| `trait_receiver_dot.cx` | `r.` on a struct with an `implements` block |
| `trait_vtable_arrow.cx` | `r.Iterable->` on the same struct |
| `trait_receiver_combined.cx` | both of the above in one body (the case that falls back to the general list) |
| `nested_struct_access.cx` | `o.p->n` / `o.q.m` through a field's struct |
| `namespace_receiver_methods.cx` | `o.q.get()` / `o.p->get()` resolving `Inner__get` inside a `namespace` |

## Cursor markers

A case file puts the position under test in the source instead of in an
`(line, character)` literal:

```cxc
    Range r(3);
    r.<<|members|>>
```

`read_case` strips `<<|members|>>` from the text the server sees and records its
0-based position, so the test reads

```python
doc = open_doc("struct_members.cx")
assert set(doc.labels("members")) == {"n", "Iterable"}
```

Two shapes are used deliberately:

- **line left incomplete** (`r.`) — the real "user is typing" state, which
  exercises the receiver-type recovery that reparses the cursor's line;
- **marker mid-line** (`o.q.<<|chain|>>m;`) — the document still parses, so the
  test covers plain typing of a complete file.

Completion is prefix-filtered by the member the cursor sits in, so a mid-line
marker yields the members matching that prefix. Two markers (`payload`,
`payload_b`) check both fields rather than expecting one unfiltered list.

## What is covered

- `test_lifecycle.py` — `initialize` capabilities, clean shutdown (`exit`
  status 0), `didOpen`/`didChange`/`didClose` republishing (and clearing)
  diagnostics.
- `test_diagnostics.py` — an error inside an imported `.hx` is published under
  the **header's** URI, line and column, and the importer stays clean; the
  expected `file:line:col: message` is read from
  `tests/golden/import_diagnostic/entry.fail.err`, so the editor and
  `cx build` cannot drift apart. Also asserts the quoted token (`;`) really
  sits at the reported position.
- `test_completion.py` — promise contract (`resume`/`cancel`/`status`/`result`),
  a promise payload chain (`a.result.`), struct fields + trait vtable pointers,
  `recv.Trait->`, chained receivers (`o.p->`, `o.q.`), a receiver inside a
  `namespace`, a state-machine receiver's generated API, and the general list.
- `test_navigation.py` — `definition`/`declaration` on a call and on the last
  hop of a chain, hover (signature, payload field), `signatureHelp`,
  `documentHighlight`, `references`, `rename` and `documentSymbol`.
- `test_corpus.py` — opens every file in `sources/` and sends
  `definition`/`hover` at each identifier start and `completion` at each
  `.`/`->`/`::` trigger: a crash, a hang or a JSON-RPC `error` fails the test.

## Adding a test

1. Add `cases/<behaviour>.cx` with the construct and a `<<|name|>>` marker
   (copy the smallest `sources/` file that already shows the shape).
2. Open it with `open_doc("<behaviour>.cx")` and assert on `doc.labels(...)`,
   `doc.hover(...)`, `doc.definition(...)` or
   `doc.request("<method>", "<marker>", **params)`.
3. Keep the assertion on the *behaviour* (`the payload's field is named`), not
   on incidental ordering, unless the order is part of the contract (the
   promise struct's fields are).

## Not covered yet

- `positionEncoding` (columns are byte offsets today) and non-ASCII text.
- `rename`/`references` across **unopened** documents (the server indexes open
  documents only).
- `documentHighlight` read/write kinds (`2`/`3`).
- A timing soak test (`sources/coro_overview.cx` is the largest input and is
  already in
  the smoke test).
