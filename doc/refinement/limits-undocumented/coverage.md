# `language.md` completeness relative to the `stm32h533-cx` exercise

The acceptance checklist for the roadmap item *Undocumented limits*, and the
definition of "`language.md` is complete" for this exercise. One row per
construct the session actually hit, plus one row per construct that was claimed
but never isolated.

Legend for the *after the fix* column:

- **support** — the construct becomes legal; `language.md` documents its form and
  lowering like any other rule.
- **list** — it stays illegal; it goes into the single negative table (see the
  bottom of this file), with the workaround.
- **state** — behaviour is unchanged but undocumented; `language.md` gains the
  sentence.

## Constructs met by the exercise

| # | construct | session evidence | `language.md` today | after the fix |
| --: | :-- | :-- | :-- | :-- |
| 1 | file-scope variable `int x = 1;`, `T *p;` | SIGSEGV, status 139 | not mentioned | **support** — *done* (2026-11-26, `tests/golden/global_var.cx`); §4 documents file-scope declarations |
| 2 | array type `T x[N]` | `probe.cx:4:17: unexpected '['` | §14, one clause; `required-features.md` §1 | **list** |
| 3 | array member of a `struct` | worked only as `raw { uint8_t data[512]; }` | §8 permits `raw` as a struct member; never says an array member needs it | **list** (or **support**), but say it where struct members are described, not only in §14 |
| 4 | a type that comes from an `#include`d header (`uint8_t`, `uint32_t`, `size_t`, `Ping_t`) | `header_types.hx:4:5: unexpected IDENT`; `fp.hx:3:9: unexpected IDENT` for `typedef uint32_t u32;`; `reg.cx:12:11: unexpected '*'` for a `CallbackTable *` return | §4 says a type is a builtin or a struct name, and that a `typedef` **written in cx** registers a name. Nothing says a prelude `#include` contributes no types | **state** — this is the single most expensive gap of the session; it forced hand-written `typedef unsigned char uint8_t;` in every header |
| 5 | `struct T x;` / `struct T *p` (the C spelling) | `coro.cx:18:15: unexpected STRUCT` (a parameter) | §14 states *"Cx accepts plain C declarations … without changing them"* — a direct contradiction | **support** or **list**; §14 must stop claiming it either way |
| 6 | `f(void)` parameter list | `probe.cx:25:15: unexpected ')'` | not mentioned | **list** (zero args are spelled `f()`) |
| 7 | `0x02` hex literal | `fp.cx:10:24: unexpected IDENT` | not mentioned | **list**, with the decimal / `#define` workaround |
| 8 | integer suffix `4U` | `probe.cx:27:22: unexpected IDENT` at the `U` | not mentioned | **list** |
| 9 | `\|=` `&=` `^=` `<<=` `>>=` | `usbish.cx:15:14: unexpected '='` | §5 gives a closed list `+= -= *= /= %=` and stops | **list** — and §5 must read as exhaustive, not exemplary |
| 10 | `for (…; i++)` | asserted in the session summary, **never isolated**: the `4U` on the same line was changed in the same edit | §5 lists `++`/`--` as supported; §6 is silent on the `for` clause | **verify first**, then **support** or **state** the restriction |
| 11 | `typedef struct { … } T;` | `probe.hx:3:9: unexpected STRUCT` | not mentioned | **list** (a named `struct T { … };` plus separate typedef) |
| 12 | `auto x = <external C function>()` | `reg2.cx:16:5: cannot infer type for 'auto'` (twice) | §4 says `auto` infers "a call's return type (including an `auto` function)" with no qualifier | **state** — "…when the callee's return type is known to cx; a function only seen in an `#include` is not" |
| 13 | `const` at file scope | masked by the diamond-import error, never isolated | not mentioned | resolved by row 1 |
| 14 | file-scope `raw { static … }` in a `.cx` that has a paired `.hx` | block present in the source, absent from the generated `.c` → `'g_fp' undeclared` at C compile time | §12 says the header's declarations are skipped; `raw` is not named in that set | **state** at minimum; a silent drop is worse than either answer |
| 15 | prototype inside a `.cx` | `reg.cx:12:11: unexpected '*'` | §12 describes the `.hx`/`.cx` split but not whether a `.cx` may repeat a prototype | re-verify apart from row 4, then **state** |
| 16 | diamond import (two `.hx` → one shared `.hx`) | `dm.cx:7:25` | §12 mentions cycles only | **fix** — *done* (2026-11-26, `tests/golden/import_diamond/`); §12 states a resolved path is imported once |
| 17 | `sm` `[*] -> s` spends the first event | `../sm-entry-consumes-event/` | §17 documents `[*]` but not dispatch in `entry` | **state** (or **fix** by moving the entry move into `init()`) |

Rows 1, 4, 5 and 14 are the ones that were missing from the first pass of this
directory; rows 10 and 15 are recorded as *claimed, not isolated*.

## Not exercised by this session

The exercise only proves these untested, so "complete relative to the exercise"
does not cover them: `namespace`, `trait`/`implements`, `macro_rules!`, the
`std_*.hx` container layer, `#[cleanup]`, `defer`, `goto`/labels, `do … while`,
nested and parallel `sm`, the LSP, and `sm` guards that read `from`/`to`/`event`
rather than `m`. The target ended up `namespace`-free only because of rows 4/14
(no shared base header) and the missing `static` in
[`../../required-features.md`](../../required-features.md) §1 — not because
namespaces were rejected.

## Definition of complete

`language.md` is complete relative to this exercise when:

- [ ] every row above is either documented as a supported form (with its
      lowering) or listed in one negative table with the workaround;
- [x] the negative table exists in **one** place — [`../../language.md`](../../language.md)
      §14 (done 2026-11-26); `required-features.md` §1 keeps only the thematic
      rows and points at it, so there is no way to tell whether a construct is
      absent from both because it is supported or because it was forgotten;
- [x] `language.md` §14 no longer claims that plain C declarations are accepted
      unchanged (done 2026-11-26 — it is now an explicit "not a superset of C"
      table), while row 5 says otherwise;
- [x] `required-features.md` §1 no longer claims "all common operators" while
      row 9 says otherwise (done 2026-11-26 — it lists the operator set
      exhaustively and names the compound-assignment gap);
- [x] the negative table is checked against the parser rather than maintained by
      hand — `cx features --json` ([`../../technical.md`](../../technical.md) §3,
      `tests/caps/check.sh`) — so a grammar change that is not reflected in the
      docs fails a test (done 2026-11-26).

Still open in this directory: row 15 (a prototype inside a `.cx`) has not been
isolated from row 4, so it is neither documented nor re-verified; row 17 (`sm`
entry dispatch) is [`../sm-entry-consumes-event/`](../sm-entry-consumes-event/),
still on the roadmap. Seven of the thirteen rows `cx features --json` lists as
unsupported name a feature id in their diagnostic; six still report a plain
syntax error (`roadmap.md` § *Diagnostics, docs and tooling*).
