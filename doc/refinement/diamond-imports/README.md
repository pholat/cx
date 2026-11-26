# Bug: diamond imports break the parse

Roadmap: *Diagnostics, docs and tooling* → **Bug — diamond imports**.

The shape: `dm.cx` imports `c1.hx` and `c2.hx`, and both of those import
`base.hx`. Nothing is cyclic — `base.hx` imports nothing.

## Reported error

```
dm.cx:7:25: error: syntax error, unexpected ';', expecting IDENT or TYPE_NAME or '*' or '('
```

`dm.cx` has six lines. Line 7 does not exist, and column 25 of anything in the
file is not a `;`. The location points into the expanded import stream but is
labelled with the importing file's name.

## How it was isolated

| step | file | result |
| :-- | :-- | :-- |
| 1 | `a.cx` — `import "base.hx"; import "clock.hx";`, where `clock.hx` also imports `base.hx` | fails, `a.cx:7:25` |
| 2 | `a2.cx` — same, but the second header does not import `base.hx` | parses |
| 3 | `a3.cx` — same as 2 with a different module name | parses |
| 4 | `a4.cx` — same as 2, second header still has `#include <stdint.h>` | parses |
| 5 | `a5.cx` — `import "clock.hx"` only (reaches `base.hx` transitively) | parses |
| 6 | `dm.cx` — two *sibling* headers sharing `base.hx` | fails, `dm.cx:7:25` |
| 7 | `ok_z.cx` — two sibling headers, no shared third | parses |

Only step 6 fails. Reaching the same header twice through one import chain is
fine; reaching it through two is not.

## Cost

Ten bisection steps (including truncating `clock.hx` to `head -$n` and
re-running), then a rewrite of every header in the target to be self-contained —
no shared base header at all. That rewrite is why the target's `.hx` files
repeat `typedef unsigned char u8;` instead of importing a common one, and it
blocks the natural "one base header, one namespace per module" layout.

## Files

`dm.cx`, `c1.hx`, `c2.hx` and `ok_z.cx`, `ok_x.hx`, `ok_y.hx` are transcribed
verbatim from the session (`ok_*` are the `x.hx`/`y.hx`/`z.cx` sanity check that
proved sibling imports are fine on their own). `base.hx` is the session's
`x.hx` under the name the failing test used — a two-line header that provides
`u32`.
