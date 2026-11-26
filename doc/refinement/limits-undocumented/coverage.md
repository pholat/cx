# `language.md` completeness relative to the `stm32h533-cx` exercise

What the roadmap item *Undocumented limits* still owes.

Legend for the *after the fix* column:

- **state** — behaviour is unchanged but undocumented; `language.md` gains the
  sentence.
- **fix** — the behaviour changes; `language.md` documents the new form and its
  lowering like any other rule.
- **list** — it stays illegal; it goes into the single negative table in
  [`../../language.md`](../../language.md) §14, with the workaround.

## Constructs still open

| # | construct | session evidence | `language.md` today | after the fix |
| --: | :-- | :-- | :-- | :-- |
| 1 | prototype inside a `.cx` | `reg.cx:12:11: unexpected '*'` — the same error a type from an `#include`d header used to produce, so the case was never isolated | §12 describes the `.hx`/`.cx` split but not whether a `.cx` may repeat a prototype | re-verify without the `#include`d-type noise, then **state** |
| 2 | `sm` `[*] -> s` spends the first event | [`../sm-entry-consumes-event/`](../sm-entry-consumes-event/) | §17 documents `[*]` but not dispatch in `entry` | **state** (or **fix** by moving the entry move into `init()`) |

## Not exercised by this session

The exercise only proves these untested, so completion here does not cover them:
`namespace`, `trait`/`implements`, `macro_rules!`, the `std_*.hx` container
layer, `#[cleanup]`, `defer`, `goto`/labels, `do … while`, nested and parallel
`sm`, the LSP, and `sm` guards that read `from`/`to`/`event` rather than `m`.
The target ended up `namespace`-free only because `static` is still missing
([`../../required-features.md`](../../required-features.md) §1), not because
namespaces were rejected.

## Definition of complete

`language.md` is complete relative to this exercise when:

- [ ] both rows above are either documented as a supported form (with its
      lowering) or listed in the negative table with the workaround.

Outside this directory, but still open, and found by the same session: all six
constructs `cx features --json` reports as unsupported make `cx check` print a
plain `syntax error, unexpected …`, so no diagnostic names its feature id
(`roadmap.md` § *Diagnostics, docs and tooling*).
