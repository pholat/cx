# Bug: diagnostics name the wrong file, line or token

Roadmap: *Diagnostics, docs and tooling* → **Bug — parse diagnostics name the
wrong file, line or token**. The session knew this as "misleading parse errors
on multi-line expressions", because that was its first and wrong hypothesis.

`blamed_multiline.cx` holds the construct that was blamed (verbatim) so the
next person can confirm it is not the fault.

## Three shapes, all from the session

### 1. An error inside an imported header is reported against the importer

`probe.cx` line 3 is `uint32_t s_counter = 0;`. The reported error was:

```
probe.cx:3:9: error: syntax error, unexpected STRUCT, expecting TYPE_NAME or AUTO
```

Line 3 of the imported `probe.hx` (at that point) was `typedef struct {`. Same
line number, wrong file, and the wrong token was attributed to the importer's
line 3. Building `probe.hx` on its own reported the same error as
`probe.hx:3:9`.

Consequence: the session spent turns editing `probe.cx` for a fault that was in
`probe.hx`.

### 2. A location that cannot exist

- `dm.cx:7:25` for a six-line file (see
  [`../diamond-imports/`](../diamond-imports/)).
- `c8.cx:7:25`, where line 7 is `#define SYS_CLOCK_HZ 250000000` — 30
  characters wide, and column 25 is the middle of the numeric literal:
  `syntax error, unexpected ';'`.

### 3. A message that names a token that is not there

Both cases above report `unexpected ';'` at a position that holds a type name or
a digit. `c9.cx` (the same file with all three `|` continuations collapsed to
one line each) produced the identical `c9.cx:7:25` — proof that collapsing the
multi-line expressions changed nothing.

## The detour it caused

1. Error seen: `c9.cx:7:25: error: syntax error, unexpected ';'`.
2. Hypothesis: multi-line `|` continuation not accepted.
3. All three expressions rewritten to a single line.
4. Rebuild: byte-identical error, `c9.cx:7:25`.
5. Follow-up: `clock.cx` bisected by truncation (`head -18`, `head -22`, then
   splitting the file on blank lines and rebuilding once per prefix). Every
   prefix failed; the bisection captured only stdout, so the harness printed
   `FAIL void wait_vos_ready() { []` with an empty message — `cx` writes the
   diagnostic to stderr.
6. The actual cause turned out to be the import graph, not the expressions.

## Suggested expectations

- A span from the file the token actually lives in, including through `import`.
- Never a line/column outside the file named.
- The token quoted in the message should be the token at that position.
- Diagnostics on one stream, so a harness that captures just one does not see an
  empty result.
