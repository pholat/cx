cli
---

| Command | Effect |
| :-- | :-- |
| `cx build <file.cx\|file.hx> [-o <out>] [-g]` | transpile to C (stdout without `-o`); `-g` adds a `#line` before every statement. On failure: diagnostics on `stderr`, then `cx: N error(s) — no output written`, and the `-o` file is not written (a stale one is removed) |
| `cx check <file.cx\|file.hx>` | parse only: `stdout` empty, diagnostics on `stderr`, the exit status is the answer (the probe primitive) |
| `cx expand <file.cx>` | print the source after `macro_rules!` expansion |
| `cx dump <file.cx>` | print the AST |
| `cx compdb <dir\|file.c>... [--include DIR]... [--cc CC] [--std STD]` | write a `compile_commands.json` for the given generated `*.c` files (dirs are scanned) |
| `cx features [--json]` | print the capability document: the core features first, then every construct this cx accepts, with the feature ids |
| `cx new-feature <name>` | scaffold `src/features/<name>/` (a feature module) |
| `cx lsp` | run the language server on stdio |
| `cx --help` / `cx --version` | usage / version |

A failed `cx build` is unmistakable in a pipeline: `stdout` stays empty (all
diagnostics go to `stderr`), the last line is `cx: N error(s) — no output
written` (or `cx: build failed — no output written` when there are no
diagnostics, e.g. an unwritable `-o`), and the `-o` file is removed — including
a stale one from an earlier run, so its existence always means the last build
succeeded. `tests/run.sh`'s `cli failure contract` step pins the behaviour;
[`integration.md`](./integration.md) §4 shows the invocation to copy.

`cx compdb` exists so clangd resolves the transpiled output. It takes generated
`*.c` files and/or directories (scanned recursively) — an empty result means the
paths held no `*.c` — and writes a `{directory, file, arguments}` entry per file,
with the file's own directory plus every `--include` on the include path; the DB
lands next to the first path. `cx new-feature` writes
`<name>_feature.{c,h}` (the `collect`/`emit` hooks) and prints how to register
the feature in `src/features/registry.c`.

`cx features` answers "will this construct parse?" without a probe loop, and
`cx check <file>` is the probe itself (parse only, exit status only). The report
opens with Cx's own constructs: the `core` group — `namespace`, `trait` /
`implements`, `sm` — introduced by a line stating that these are part of the
language, not optional extensions, then the `language` group (RAII, attributes,
`macro_rules!`, methods, `auto`, enums, `cast`, coroutines, `raw`, C-macro
passthrough, `import`, `#include`), and only then the C surface this front end
accepts. Both the preamble and the group come from a `core` flag on each table
entry, so naming a fourth core feature is one flag, not a second list.
`cx features --json` carries the same claim as a top-level `core_features`
array (`["core.namespace", "core.trait", "core.sm"]`) ahead of the groups.

The capability document is **generated from the grammar** — `tools/gen_caps.py`
reads `grammar/lexer.l`, `grammar/parser.y` and the feature registry
(`src/features/registry.c`), and writes `src/caps/caps_gen.h`, which is checked
in — so nothing has to be kept in sync by hand: a construct the parser recognises
only in order to reject it carries an `UNSUPPORTED <feature id>` tag next to its
rule, and that tag is both what the document reports and what the diagnostic
names. A Cx feature is probed the same
way — against the rule that introduces it or the `cx_feature_<name>` entry in
the registry — so deleting a feature module turns its row `no` instead of
leaving a stale claim. `tests/caps/check.sh` (the last step of `tests/run.sh`,
`make caps-test`) re-runs the generator and diffs the result, so an unreflected
grammar change fails the test rather than drifting;
it also carries one probe per feature the document calls supported, so a
construct that stops parsing fails there too.
See [`language.md`](./language.md) §14 for the human-facing list of what is not
supported.

