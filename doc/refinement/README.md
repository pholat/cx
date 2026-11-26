# Refinement examples

Distilled failure examples for the items in
[`roadmap.md`](../roadmap.md) § *Refinement → Diagnostics, docs and tooling*.

Every directory holds only material transcribed from one session (building a
`stm32h533-cx` target in `../stm32fun` with cx 0.1.0). Nothing here is verified:
the files exist to reproduce and explain a defect, and are checked when the
corresponding roadmap item is resolved.

| directory | item |
| :-- | :-- |
| [`limits-undocumented/`](./limits-undocumented/) | limits are discovered black-box |
| [`segfault-file-scope-decl/`](./segfault-file-scope-decl/) | bug: file-scope declaration crashes `cx build` |
| [`diamond-imports/`](./diamond-imports/) | bug: two headers importing a common third break the parse |
| [`multiline-expression-parse-error/`](./multiline-expression-parse-error/) | bug: diagnostics name the wrong file, line or token |
| [`exit-code-illusion/`](./exit-code-illusion/) | bug: success and failure look the same in a pipeline |
| [`build-plumbing/`](./build-plumbing/) | refinement: transpile-step plumbing friction |
| [`sm-entry-consumes-event/`](./sm-entry-consumes-event/) | `sm`: the entry pseudo-state swallows the first event |
| [`features-introspection/`](./features-introspection/) | tooling: `cx features --json` |
