# Refinement examples

Distilled failure examples for the items in
[`roadmap.md`](../roadmap.md) § *Refinement → Diagnostics, docs and tooling*.

Every directory holds only material transcribed from one session (building a
`stm32h533-cx` target in `../stm32fun` with cx 0.1.0). Nothing here is verified:
the files exist to reproduce and explain a defect, and are checked when the
corresponding roadmap item is resolved. A resolved item's directory is deleted
and replaced by a golden test.

| directory | item |
| :-- | :-- |
| [`limits-undocumented/`](./limits-undocumented/) | limits are discovered black-box |
| [`build-plumbing/`](./build-plumbing/) | refinement: transpile-step plumbing friction |
| [`sm-entry-consumes-event/`](./sm-entry-consumes-event/) | `sm`: the entry pseudo-state swallows the first event |

Resolved from this list (session 2026-11-26):

| item | covered by |
| :-- | :-- |
| bug: file-scope declaration crashes `cx build` | `tests/golden/global_var.cx` |
| bug: two headers importing a common third break the parse | `tests/golden/import_diamond/` |
| bug: diagnostics name the wrong file, line or token | `tests/golden/import_diagnostic/`, `tests/golden/multiline_expr.cx` |
| bug: success and failure look the same in a pipeline | the `cli failure contract` step in `tests/run.sh` |
| tooling: `cx features --json` (+ `cx check`) | `src/caps/` (generated from the grammar), `tests/caps/check.sh` |

