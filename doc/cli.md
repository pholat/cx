cli
---

| Command | Effect |
| :-- | :-- |
| `cx build <file.cx\|file.hx> [-o <out>] [-g]` | transpile to C (stdout without `-o`); `-g` adds a `#line` before every statement. On failure: diagnostics on `stderr`, then `cx: N error(s) — no output written`, and the `-o` file is not written (a stale one is removed) |
| `cx check <file.cx\|file.hx>` | parse only: `stdout` empty, diagnostics on `stderr`, the exit status is the answer (the probe primitive) |
| `cx expand <file.cx>` | print the source after `macro_rules!` expansion |
| `cx dump <file.cx>` | print the AST |
| `cx compdb <dir\|file.c>... [--include DIR]... [--cc CC] [--std STD]` | write a `compile_commands.json` for the given generated `*.c` files (dirs are scanned) |
| `cx features [--json]` | print the capability document: which constructs parse, with the feature ids |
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
`cx check <file>` is the probe itself (parse only, exit status only). The
capability document is **generated from the grammar** — `tools/gen_caps.py`
reads `grammar/lexer.l` and `grammar/parser.y` and writes
`src/caps/caps_gen.h`, which is checked in — so nothing has to be kept in sync by
hand: a construct the parser recognises only in order to reject it carries an
`UNSUPPORTED <feature id>` tag next to its rule, and that tag is both what the
document reports and what the diagnostic names. `tests/caps/check.sh` (the last
step of `tests/run.sh`, `make caps-test`) re-runs the generator and diffs the
result, so an unreflected grammar change fails the test rather than drifting;
it also carries one probe per feature the document calls supported, so a
construct that stops parsing fails there too.
See [`language.md`](./language.md) §14 for the human-facing list of what is not
supported.

