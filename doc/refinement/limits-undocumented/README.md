# Limits are discovered black-box

Roadmap: *Diagnostics, docs and tooling* → **Undocumented limits**.

Acceptance checklist for this item: [`coverage.md`](./coverage.md) — one row per
construct the exercise hit, what `language.md` says today, and what it has to say
once the defects are fixed.

## What happened

[`../../language.md`](../../language.md) documents what Cx **adds** to C. What
Cx **subtracts** lives in one closing sentence of §14 (`array types and the
comma operator are also missing`, next to the storage-class note) and in
[`../../required-features.md`](../../required-features.md) §1, which lists six
gaps. Both miss most of what actually rejected the session's sources, so every
construct below cost one probe round trip: write a file, run `cx build`, read
the error, narrow the file. Roughly 60 such round trips before the target's
sources could be written.

## Files

| file | origin |
| :-- | :-- |
| `probe.hx` | `/tmp/cxprobe/probe.hx` — the header form that finally parsed: C-spelled typedefs, a *named* struct, a function-pointer typedef |
| `probe.cx` | `/tmp/cxprobe/probe.cx` — failed three times in a row (see below), then exited 139 |
| `header_types.hx` | the session's second `probe.hx` attempt, verbatim: a header that `#include`s `<stdint.h>` and then uses `uint8_t`/`size_t` |

## Constructs that no document mentions

| construct | error |
| :-- | :-- |
| `uint8_t`, `size_t`, `uint32_t` from an `#include`d header | `header_types.hx:4:5: error: syntax error, unexpected IDENT` (`uint8_t *data;`); `fp.hx:3:9: unexpected IDENT` for `typedef uint32_t u32;` |
| `uint32_t s_counter = 0;` at file scope | `tg.cx:3:8: error: syntax error, unexpected TYPE_NAME, expecting IDENT`, then status 139 |
| `uint32_t s_table[4];` (array type) | `probe.cx:4:17: error: syntax error, unexpected '[', expecting '=' or ';' or ',' or '('` |
| `struct T *p` (the C spelling) | `coro.cx:18:15: error: syntax error, unexpected STRUCT` |
| `int entry(void)` (C parameter list) | `probe.cx:25:15: error: syntax error, unexpected ')'` |
| `for (i = 0; i < 4U; i++)` (integer suffix) | `probe.cx:27:22: error: syntax error, unexpected IDENT` — column 22 is the `U` of `4U` |
| `return c->byte == 0x02;` (hex literal) | `fp.cx:10:24: error: syntax error, unexpected IDENT` — `0x02` lexes as `0` then an identifier |
| `RCC->CR \|= RCC_CR_HSI48ON;` | `usbish.cx:15:14: error: syntax error, unexpected '='` |
| `typedef struct { … } Blob;` (anonymous) | `probe.hx:3:9: error: syntax error, unexpected STRUCT, expecting TYPE_NAME or AUTO` |
| `auto x = reg_c_function();` | `reg2.cx:16:5: error: cannot infer type for 'auto'` (also `22:5`) |
| file-scope `raw { static … }` in a `.cx` with a paired `.hx` | no error: the block is present in the source and absent from the generated `.c`, so the C compiler reports `'g_fp' undeclared` in the `.cx`'s own functions |

`probe.cx` is the file that produced the array, `f(void)` and `4U` rows in
sequence: fixing one moved the error to the next, and fixing those two exposed
the file-scope-declaration segfault (fixed 2026-11-26;
`tests/golden/global_var.cx`).

The `#include`d-typedef row is the expensive one. It is why `probe.hx` had to
open with `typedef unsigned char uint8_t;` — and why every header in the target
repeats its typedefs instead of importing one. `language.md` §4 says only that
a `typedef` *written in cx* registers a name; nothing says a prelude `#include`
contributes no types.

## Constructs documented only by omission

- §5 lists the compound assignments as `+= -= *= /= %=`. `|=`, `&=`, `^=`,
  `<<=`, `>>=` are absent from that list and nowhere else mentioned.
- §5 lists `++ --` as supported operators ("prefix and postfix"). §6 says a
  `for` clause is `for (init; cond; incr)` and only warns about
  declaration-in-init. Nothing says the `for` clause rejects `i++`, so the two
  sections together read as a promise the session relied on.
- §14 says a `struct`/`typedef` declaration requires a trailing `;` but not that
  the `typedef struct { … } T;` form is unsupported.
- §14 says Cx accepts plain C declarations "without changing them", which the
  `struct T *p` row contradicts directly.

## Claimed but never isolated

Two items from the session's own summary were never separated from a neighbour
on the same line, and must be re-checked before being written into
`language.md` as fact:

- `for (…; i++)` — the `4U` earlier on that same line was rewritten in the same
  edit, so the `++` was never proven to be the rejected token.
- a prototype inside a `.cx` — the observed `unexpected '*'` is equally
  explained by the `#include`d-typedef row (`CallbackTable` is not a cx type).

## Why this matters more than a format defect

A transpiler that claims C compatibility is judged on the delta from C. Without
an exhaustive delta list, an author's cheapest strategy is to write what C would
allow and let the compiler object — which is exactly what happened, at one round
trip per construct.

The executable form of the missing list is [`../../language.md`](../../language.md)
§14 (the negative table, with the workaround per row) and, machine-readably,
`cx features --json` — generated from the grammar, so a construct that is
rejected has a name and an id ([`../../technical.md`](../../technical.md) §3,
checked by `tests/caps/check.sh`).
