# Cx — Technical Notes

> **Living document.** Read this first when starting a session. At the end of
> every session, update [`language.md`](./language.md) / §4 below,
> [`roadmap.md`](./roadmap.md), and append to [`changelog.md`](./changelog.md).
> Keep it accurate — it is the map of the codebase.
>
> Doc filenames are **lowercase kebab-case**; use that style for anything new.

Related docs:

- [`../readme.md`](../readme.md) — entry point and architecture diagram
- [`language.md`](./language.md) — **the language surface** (syntax → lowering)
- [`roadmap.md`](./roadmap.md) — priorities and the refinement backlog
- [`changelog.md`](./changelog.md) — session log / history
- [`generics.md`](./generics.md) — traits, attributes, generics rationale
- [`macro-rules.md`](./macro-rules.md) — full `macro_rules!` reference
- [`lsp.md`](./lsp.md) — language-server features
- [`integration.md`](./integration.md) — using Cx from a C build + editor setup
- [`required-features.md`](./required-features.md) — remaining low-level C gaps

---

## 1. Overview

Cx is a thin extension over C adding **namespaces**, **RAII** (struct
constructors/destructors), **static traits**, **attributes**, and
**`macro_rules!`** macros. It is transpiled to **portable C** that any normal
toolchain (GCC, Clang, `arm-none-eabi-gcc`) compiles. The architecture is a
**Flex/Bison source-to-source transpiler** with a single shared AST + semantic
layer consumed by **both** the C code generator and the LSP server.

Output relies on `__attribute__((cleanup(fn)))` (GCC/Clang).

### Implemented surface

Implemented: **C interop** (`raw { … }`, `#include`, `NAME!(…)` passthrough),
**static traits** (`trait`/`implements`), **attributes** (`#[…]`),
**`macro_rules!`** (item/statement/expression position, repetitions incl.
**nested**, `##`, `requires`, `$x:method`, `$x:block` / `$x:item`, imports),
**checked trait requirements** (structs, primitives, function/method bindings),
the **paired `.hx`/`.cx` model**, **`auto` return types**, **multiple value
unpacking** (`auto [a, b] = f();`, `auto [a, c] = f()=>[a, c];`), **`.`/`->`
method calls** (receiver-type tracking, **chained and computed receivers**), the
**klib-backed container layer** (`std_*.hx` modules, owning variants, teardown,
**`std/std.hx` `for!`**; string keys and `Set` shipped as `std_strmap.hx`,
`std_set.hx` / `std_strset.hx`), **macros across `import` boundaries**,
**`do…while`** and the **conditional `?:`**, the **LSP**
navigation/hover/completion/signature/occurrence features (read/write highlight
kinds, doc comments on hover, cross-open-document references/rename), plus
**enums** with **`#[str]`**, **`cast[T](expr)`**, **`sm` state machines** (flat,
nested and parallel states, with `.`/`->` receiver completion), a
**`macro_rules!`-generated static map** (`std/static_map.hx`), and
**coroutines** (`#[coro]` promises with `yield` / `await` / `terminate`).

For the dated details of any item, see [`changelog.md`](./changelog.md).

### Why this architecture

The early design notes (approach choice) are folded into this summary:

- **New syntax, not C syntax.** Cx adds `namespace`, `~Dtor()`, `trait`,
  `implements`, `#[…]` and `macro_rules!`. Clang's C grammar cannot parse those,
  so a Clang-based frontend would mean forking the parser.
- **The parser is the LSP.** The LSP needs a reentrant parser, exact locations
  on every node, and error recovery that yields a partial AST on every edit.
  Bison provides `%locations`, `%define api.pure full`, `%define parse.lac full`
  and `error` productions directly.
- **One grammar, no drift.** Lexer, parser, AST and sema are shared verbatim by
  codegen and the LSP, so editor diagnostics cannot diverge from the transpiler.
- **Portable output.** Codegen emits standard C using
  `__attribute__((cleanup(fn)))`; the result is not tied to a compiler version.
- **Clang stays optional** — a semantic verifier after transpilation, never the
  frontend.

---

## 2. Repository layout

```
cx/
├── readme.md                   # entry point + architecture diagram
├── doc/                        # all documentation (lowercase kebab-case)
│   ├── technical.md            # this file: implementation map
│   ├── language.md             # language surface (syntax → lowering)
│   ├── roadmap.md              # priorities + refinement backlog
│   ├── changelog.md            # session log
│   ├── generics.md             # traits/attributes/generics rationale
│   ├── macro-rules.md          # macro_rules! reference
│   ├── lsp.md                  # LSP features
│   ├── integration.md          # C build + editor integration
│   └── required-features.md    # remaining low-level C gaps
├── Makefile, .gitignore, .clangd
├── grammar/
│   ├── lexer.l                 # Flex scanner (reentrant, bison-bridge/locations)
│   └── parser.y                # Bison grammar (pure, LAC, AMBIGUITY notes)
├── tools/gen_caps.py           # generates src/caps/caps_gen.h from the grammar
├── include/cx/                 # public headers
│   ├── span.h   ast.h   buf.h   diag.h
│   ├── parser.h                # CxParseCtx, CxTypeSet, cx_parse
│   ├── caps.h                  # the capability document (cx features, cx check)
│   ├── macro.h                 # macro_rules! expansion (pre-parse pass)
│   ├── symbols.h codegen.h lsp.h cx.h (umbrella)
├── src/
│   ├── ast.c buf.c diag.c typeset.c
│   ├── caps/   caps.c caps_gen.h (generated)  # `cx features`, feature ids
│   ├── sema/   collect.c conform.c receivers.c diagnostics.c
│   │           scope.c raii.c sema_internal.h
│   ├── codegen/ mangle.c line_map.c c_emitter.{c,h}
│   │           emit_{types,expr,stmt,traits}.c
│   ├── macro/  macro_lex.c macro_match.c macro_transcribe.c macro_driver.c
│   │           macro_internal.h
│   ├── features/ feature.h registry.c            # feature modules
│   │           enum/{enum_feature.{c,h},enum_parser.h}
│   │           fsm/{fsm_feature.{c,h},fsm_parser.h}
│   │           str/{str_feature.{c,h}} cast/{cast_feature.{c,h},cast_parser.h}
│   │           coro/{coro_feature.{c,h},coro_parser.h}
│   ├── lsp/    json.{h,c} lsp_internal.h transport.c documents.c server.c
│   │           features/{diagnostics,symbols,definition,hover,completion,
│   │                     signature,occurrences,nav}.c
│   └── cli/    main.c
├── tests/
│   ├── run.sh                  # transpile + compile (save/compare outputs)
│   ├── run_one.sh              # single-file inner loop
│   ├── caps/check.sh           # capability document: generated table + probes
│   ├── reference-output/       # saved cx outputs for `run.sh compare`
│   ├── golden/                 # *.cx, *.hx, *.fail.cx, std_*.hx; a
│   │                           # `<case>/` dir is one multi-file case
│   ├── example/                # standalone runnable app
│   ├── example_coro/           # runnable coroutine app (`#[coro]` / `await`)
│   ├── example_sm/             # runnable `sm` app
│   ├── fuzz/                   # macro + parser fuzzing (`make fuzz`)
│   └── lsp/                    # `cx lsp` behaviour tests (pytest)
└── submodules/klib/            # git submodule (header-only C containers)
```

Generated C and objects go to `build/` (git-ignored).

This layout is the result of the **2026-11-10 codebase refactor** — split by
feature and by concern: `src/features/`, the
`c_emitter`/`symbols`/`macro` splits, per-feature grammar hooks, and
`tests/run_one.sh`.

---

## 3. Build & test

Requires `cc`, `flex`, `bison`.

| Command | Effect |
| :-- | :-- |
| `make` | build `./cx` |
| `make test` | transpile every `tests/golden/*.cx` and compile the result |
| `sh tests/run.sh save` | save every golden output to `tests/reference-output/` |
| `sh tests/run.sh compare` | diff every golden output against the reference |
| `make fuzz` | fuzz the macro expander + parser (golden corpus + random inputs) |
| `make lsp-test` | drive `cx lsp` over stdio (pytest, `tests/lsp`) |
| `make caps-test` | capability document: generated table vs grammar, probes (sh+python3) |
| `make ci` | build + `make test` + `compare` + `fuzz` (needs the reference) |
| `make clean` | remove `build/` and `cx` |

The Makefile regenerates `build/parser.{c,h}` and `build/lexer.c` from the
grammar, and uses `-MMD -MP` so editing `include/cx/*.h` triggers rebuilds.

`tests/run.sh`:

1. transpiles every golden `.hx` and `-fsyntax-only`-checks the header;
2. transpiles every golden `.cx` (except `*.fail.cx`);
3. runs the negative `*.fail.cx` files: `cx build` must exit non-zero, keep
   `stdout` empty, and end its `stderr` with the failure summary; a sibling
   `*.fail.err` is the expected `stderr` byte-for-byte, otherwise a conformance
   diagnostic is required;
4. checks the `cx build` failure contract (a failed build writes no `-o` and
   removes a stale one);
5. compiles every generated `.c` with `-I submodules/klib`;
6. runs the capability-document tests (`tests/caps/check.sh`).

A **directory** under `tests/golden/` (other than `std/`) is one multi-file
case: every header in it is built (then syntax-checked with that directory on
the include path), then every source, e.g. `tests/golden/import_diamond/`.
Inputs named `*.fail.<ext>` are negative tests and are skipped by the regular
passes.

Two extra modes snapshot `cx`'s output byte-for-byte (used to prove a refactor
is output-identical):

- `sh tests/run.sh save` — transpile every golden input and write each output to
  `tests/reference-output/` (mirroring the golden layout).
- `sh tests/run.sh compare` — re-transpile and `diff` against
  `tests/reference-output/`; a mismatch prints the unified diff and exits
  non-zero. Both modes run `cx` from the repo root with relative paths, so the
  embedded `#line` file names are stable and a single case can be checked by
  hand: `./cx build tests/golden/hello.cx | diff tests/reference-output/hello.c -`.

`tests/run_one.sh <file.cx|file.hx>` is the sub-second inner loop: it transpiles
one input (generating every golden header first, case directories mirrored into
the scratch dir, so imports resolve) and compiles it; `--c` / `--dump` /
`--expand` print the generated C, the AST or the expanded source instead.

`tests/lsp/` holds the **language-server** tests (`make lsp-test`, pytest): they
spawn `cx lsp`, speak LSP over stdio (`lspclient.py`) and assert on the wire
result — diagnostics attribution, completion labels, definition/hover ranges,
rename edits. Case inputs in `tests/lsp/cases/` carry `<<|name|>>` cursor
markers so a test names a position instead of hard-coding `(line, column)`;
`tests/lsp/sources/` is the hand-driven corpus, used as a liveness smoke test.
See [`tests/lsp/README.md`](../tests/lsp/README.md).

### CLI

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
result, so an unreflected grammar change fails the test rather than drifting.
See [`language.md`](./language.md) §14 for the human-facing list of what is not
supported.

### LSP

Feature documentation lives in [`lsp.md`](./lsp.md); editor setup lives in
[`integration.md`](./integration.md). Update `lsp.md` after any LSP change, and
add a `tests/lsp/cases/` input plus a pytest case for new server behaviour
(`make lsp-test`). The
shared position index is [`src/lsp/features/nav.c`](../src/lsp/features/nav.c)
(`cx_lsp_word_at`, `cx_lsp_node_at`, `cx_lsp_scope_at`, `cx_lsp_dot_at`, …);
the roadmap's old `query.c` was a working name and renaming it is cosmetic.

---

## 4. Language reference

The complete implemented surface — namespaces, structs/RAII, types, expressions,
statements, preprocessor/C interop, traits, attributes, macros, headers/imports,
name mangling and "what is not an extension" — lives in
[`language.md`](./language.md). Update that file when the language changes.

This document only records the implementation seams:

- codegen passes and emission order: §5;
- sema passes and checked `requires`: §6;
- grammar/lexer traps and design decisions: §7;
- macro expansion internals: [`macro-rules.md`](./macro-rules.md);
- trait lowering and design rationale: [`generics.md`](./generics.md).

---

## 5. Code generation

`src/codegen/` emits a translation unit in **five passes** so the dependency
order is valid C. `c_emitter.c` is the phase walk + the public entry points
(`cx_emit_c`/`cx_emit_h`); `emit_types.c`, `emit_expr.c`, `emit_stmt.c` and
`emit_traits.c` hold the core emitters (sharing the `Emit` struct declared in
`c_emitter.h`), and the feature syntaxes live under `src/features/`:

0. **preamble** — trait vtable types (`struct T__vtable`), verbatim `raw { … }`
   blocks, and C macro invocations;
1. **struct definitions** (nested types first) and typedefs;
2. **function + constructor + destructor prototypes** (plus impl-method
   prototypes in `.c` output);
3. **destructor + constructor helpers**, preceded by impl methods and their
   `static const` vtables;
4. **function bodies + globals**.

Details:

- Struct tags are the mangled names (`struct ns__Foo`).
- In ctor/dtor bodies, a bare identifier that names a field is emitted as
  `self->field`.
- `#line N "file.cx"` is emitted before declarations so downstream compiler
  errors and GDB map back to the Cx source. `cx build -g` (`Emit.line_map`)
  also emits one before every statement, so a body's frames map to the exact
  Cx line; it is off by default so the plain output stays declaration-level.
- Destructor helpers have **external linkage** (`void T__dtor(struct T *)`), so
  a generated header can declare them and a consumer TU can link the `.c`.
- Headers use `cx_emit_h` (phases 0–2) wrapped in an include guard. The vtable
  *types* and the struct's trait pointer fields are declared, but the `static`
  impl methods/tables are `.c`-only.
- `raw { … }` is emitted verbatim (first line indented; the rest kept as
  written). A top-level `raw`/macro line goes in phase 0.
- **Paired `.c`** (`foo.cx` with a sibling `foo.hx`): `cx_emit_c` prefixes the
  output with `#include "foo.h"` and skips phases 0–1. Phase 2 and phases 3–4
  are still emitted.
- In an `implements` method body the receiver is a local
  `struct T *self = self_; (void)self;`.
- Attributes are emitted by `emit_attr_leading` (before the return type) and
  `emit_attr_trailing` (after the declarator / struct body). `#[export]` and
  `#[cleanup]` are resolved through the symbol table rather than emitted.
- **Enums** (`src/features/enum/`, `emit_enum_def`, phase 1) become
  `typedef enum <tag> { … } <tag>;`; the tag is namespace-mangled (via the
  `CX_NODE_ENUM` symbol) and the enumerators are prefixed with the *bare* enum
  name (`E__A`), so the `E::A` → `E__A` spelling resolves. `#[str]`
  (`src/features/str/`) adds `E__c_str(E)` (prototype in phase 2, body in
  phase 4).
- **State machines** (`src/features/fsm/`, `emit_fsm_def`/`emit_fsm_protos`/
  `emit_fsm_funcs`) parse the verbatim `sm` body (`fsm_parse` / `fsm_parse_h`;
  line/block comments are stripped). A **flat** body (`Src -> Dst` rows only)
  emits `<M>__State`/`<M>__Event` enums (values `<M>__state__<s>` /
  `<M>__event__<e>`), the guard/action callback typedefs (`<M>__Guard` =
  `int (*)(<M>*, <M>__State from, <M>__State to, <M>__Event event)`,
  `<M>__Action` = `void (*)(…)`), the machine struct (`state`, `void *ctx`, one
  `guard_<g>` / `action_<a>` field), the `<M>__init` / `__reset` /
  `__get_state` (returns `<M>__State`) / `__process_event` (takes `<M>__Event`)
  functions — byte-for-byte the pre-hierarchy output (guarded by
  `run.sh compare`). A body that uses `state Name:` sections and/or `| { … }`
  parallel regions is **hierarchical** (`fsm_is_hierarchical`, which skips
  comments): `fsm_parse_h` builds a node tree (root index 0 + named states +
  anonymous region nodes), the struct gains `unsigned long long active` (a
  per-state bitset), and `process_event` walks active leaves deepest-first and
  bubbles up the parent chain; a parallel node's regions are all active, each
  receiving the event. Transitions on one source are **alternatives in definition
  order**, exactly as in a flat machine (`language.md` §17): a fired transition
  ends its `case` (`if (done) break;`, emitted only when a source has more than
  one candidate), so a guarded transition's same-event fallback is reached only
  when the guard chain failed. The `[any]` row list is guarded the same way from
  the second row on (a fired row sets `fired`). `emit_fsm_funcs_h` emits the node tables
  (`<M>__parent`/`__first`/`__next`/`__kind`/`__pub`) and the
  `__enter`/`__clear`/`__to_entry`/`__is_leaf` helpers — only those the machine
  uses, so no `-Wunused-function` fires. An explicit `#[str] enum <M>::State;` /
  `#[str] enum <M>::Event;` marker (`CX_NODE_ENUM_STR`,
  `emit_fsm_cstr_proto`/`emit_fsm_cstr_def`) opts in to the `c_str` name
  helpers, emitted where the user asked (after the machine declaration, before
  the functions). The `.cx` names the enums in Cx syntax (`<M>::State`,
  `<M>::Event`) via the `type: TYPE_NAME SCOPE IDENT` rule; the `sm_block` hook
  (`cx_fsm_decl`) registers only `<M>` in the lexer type set. A **body-less**
  `sm <M>;` (a lexer rule parallel to the `{ … }` one) is a reference:
  `emit_fsm_*` resolve the body through `cx_fsm_body` from an imported `.hx` and
  emit only the function bodies. The `collect` hook registers the four API
  functions as **synthetic function symbols** (kind `CX_NODE_FUNCTION`, bare C
  names), so `m.process_event(ev)` lowers to `Machine__process_event(&m, ev)`.
  Generated C names are the machine name mangled to its namespace
  (`ns__M__State`, `ns__M__init`, …); `cx_fsm_cname` rewrites a machine-derived
  spelling (`M__State`, `M__event__<e>`, `M__init`, …) at emit time and
  `emit_type` mangles the machine type, so the Cx spelling stays bare inside the
  namespace.
- **Coroutines** (`src/features/coro/`, `coro_collect` + `coro_emit`). A
  `#[coro]` function emits a **synthetic promise struct** (`struct Cxo_<mangled
  fn>`: `resume` / `cancel` / `status` / `result` when non-`void` / parameters /
  hoisted locals), a **step** function (`Cxo_<fn>__step`, resumed with
  `goto *resume` + `&&label`) and the user-facing function, which returns a
  fresh promise by value. The feature's `emit` hook emits the two prototypes in
  phase 2 and the bodies in phase 4 (`emit_step_def` / `emit_init_def`); the
  promise struct itself goes through the ordinary struct phase (the pass appends
  its node to the TU), and the `CX_CORO_*` status enum (`Cx__CoroStatus`) is
  emitted once per TU behind `CX_CORO_STATUS` in phase 0. In a paired `.c` (phases 0–1 skipped) the owning
  function's phase-2 hook emits the struct before the prototypes, and a
  body-less declaration only forward-declares `struct Cxo_<fn>;`. Codegen only
  handles `yield` and the `terminate p;` cancel: `await` is an ordinary `while`
  loop by then.
- File-scope constructor calls are not supported (emitted as a comment).

---

## 6. Semantics & diagnostics

`src/sema/` walks the tree building a symbol table (structs, enums, state
machines, fields, functions, globals, traits) with namespace-qualified names.
`collect.c` owns the collection + lookups and the `cx_sema_build` orchestrator;
`conform.c` the trait/`requires` checks; `receivers.c` the `auto` inference and
receiver resolution; `diagnostics.c` the call/attribute checks (sharing
`BuildCtx` from `sema_internal.h`):

- enforces **dtor/ctor name == struct name** and rejects duplicates;
- `check_calls` (diagnostics.c) rejects a call whose callee is a struct with no
  constructor;
- `resolve_receivers` **lowers `.`/`->` method calls**: it keeps a
  **block-scoped** environment (parameters + locals, pushed/popped per block)
  and rewrites `recv.method(args)` whose receiver has a known struct type into
  the associated call `Type__method(&recv, args)`. It resolves the receiver
  **first**, and `expr_type` types chained/computed receivers (`a.b().c()`,
  `make().m()`, `arr[i].m()`) from call return types, struct members and
  subscripts, so those lower too. Constructor/destructor/`implements` method
  bodies are walked with `self` bound to the enclosing struct, and struct fields
  are kept out of the local scope. It runs between two `infer_auto` passes (a
  silent one first, a reporting one after);
- `lower_unpack` (receivers.c, called from `resolve_receivers`) rewrites a
  `CX_NODE_UNPACK` (`auto [a, b] = expr;` / `auto [a, c] = expr=>[a, c];`) into
  a block: a
  temporary of the source struct plus one typed declaration per target. The
  source type comes from `expr_type` (so locals/params work); positional targets
  take fields in declaration order, `=>[…]` selects by name;
- `cx_coro_pass` (`src/features/coro/`, `language.md` §18) runs after
  `cx_sema_receivers_pass` and before the check passes. The feature's `collect`
  hook (`coro_collect`) has already registered the synthetic promise struct and
  made the function's **symbol** type the promise (so `auto p = foo();` infers
  it); the pass then hoists resume-spanning parameters/locals into that struct
  and lowers `yield` / `await` / `terminate` / `return`, and finally appends the
  promise structs to the TU — after `collect`, so they are never registered
  under a namespace. `receivers.c`'s `local_type` (used by `infer_type`) types a
  bare local identifier, so a promise-typed local resolves without a
  symbol-table entry.
- `check_macro_requires` (conform.c) verifies **checked `requires`**: for each
  binding the macro expander recorded on the TU (`CxMacroMap`), the required
  trait must exist, and then:
  - a binding that resolves to a **struct** must have a matching `implements`
    block;
  - a **primitive** binding (`int`, `unsigned int`, `const char`, `float *`, … —
    `is_primitive_type`) is checked against a fixed set of built-in capability
    traits (`Hashable`, `Equatable`, `Comparable`, `Ordered`);
  - an **`ident`/`path`** binding that names no struct is a function binding and
    must name one of the trait's required methods;
  - anything else (a C type Cx does not know) is not checkable and is skipped.

Negative tests: `tests/golden/macro_requires_fail.fail.cx` (struct),
`macro_requires_method_fail.fail.cx` (method),
`primitive_requires_fail.fail.cx` (primitive); positive:
`tests/golden/primitive_requires.cx`.

`collect.c` registers a **file-scope variable** (`int x = 1;`, `int *p;`,
`int a, b = 2;`) as one symbol per declarator: the declaration node carries the
type, each declarator child its name, span and initializer. `symbol_new_named`
takes the name explicitly for exactly this reason (and `table_push` ignores a
NULL symbol), so an unnamed node can no longer reach `cx_arena_strdup(NULL)` —
the segfault the 2026-11-26 golden `global_var.cx` pins. Globals are emitted in
phase 4 under their **bare** name, even inside a namespace (roadmap item).

Every diagnostic carries the **file its span lives in** (`CxDiagnostic.file`,
defaulting to `CxDiagList.filename`). A nested import parse switches the list's
filename to the imported file for its duration, so a syntax error in an imported
`.hx` is reported against that header — file, line, column and the quoted token
all belong to the same file. The LSP publishes only the diagnostics whose file
is the requested document.

The LSP diagnostics path runs `cx_parse` **and** `cx_sema_build`, so editor
diagnostics match the transpiler. `CxSpan` is 1-based inclusive; the LSP
converts to 0-based, end-exclusive ranges.

---

## 7. Design decisions & gotchas

Read this before changing the grammar/lexer.

**Conventions.**

- **Prefer Cx syntax in `.cx` / `.hx` files.** Write the Cx spelling, not the C
  it lowers to: `cast[T](x)` over `(T)x`, `Type::member` / `Type::sub::member`
  over a mangled `Type__member`, `.`/`->` method calls over the associated
  `Type__m(&x)` form, a generated `Type::c_str` over a hand-written `switch`,
  Cx-qualified types (`Type::Sub`) over raw `Type__Sub` names, and so on. The
  generated C is an implementation detail of the transpiler, not the language.
- **Prefer traits in `macro_rules!`.** When a macro body depends on an operation
  an argument type must provide, express it as a trait and attach it with a
  `requires $x: Trait` clause (checked after expansion) instead of assuming the
  operation exists.
- **Reject a construct by name, not with a syntax error.** When the front end
  cannot accept something, recognise it just far enough to reject it — a lexer
  rule that reports and hands the text back as a proxy token (the `cx_unsup`
  helper in `grammar/lexer.l`), or a grammar rule whose action reports and keeps
  the node — so the reader gets one diagnostic naming a feature id instead of a
  cascade of `unexpected` errors. Tag the rule `UNSUPPORTED <group.key>` and
  report through `cx_caps_diag`; `tools/gen_caps.py` then puts it in
  `cx features --json` automatically, and `tests/caps/check.sh` fails unless the
  tag, the diagnostic and a probe all agree. Each such grammar rule costs the
  two usual postfix conflicts (`expr • '['`, `expr • ARROW`), like every other
  binary operator — the current total is 76 shift/reduce, 1 reduce/reduce.
- **Feature modules** (`src/features/`). A Cx-introduced syntax that spans the
  grammar, sema and codegen lives in one `src/features/<name>/` module behind
  the `collect`/`emit` hooks in `feature.h`. The grammar's feature rules are
  thin hooks that build the node (`enum_parser.h`, `fsm_parser.h`,
  `cast_parser.h`, `coro_parser.h` — `#include`d by `parser.y`'s `%code`), the
  `collect` hook adds the feature's symbols, and the `emit` hook emits its code
  in a codegen phase. Enum, `sm`, `#[str]`, `cast` and `coro` are registered in
  `src/features/registry.c`;
  add a new feature there and give it a directory. (Splitting a feature's code
  out of the shared tree is what keeps `parser.y`, `collect.c` and the emitters
  from growing one edit at a time.)
- **Coroutines are stackless** (`src/features/coro/`, `language.md` §18).
  Resume points are GCC/Clang computed goto (`&&label` / `goto *ptr`), so the
  generated C is not portable to MSVC and the compiler kind is not passed to
  `cx`. Locals live in the promise struct — the pass hoists the parameters and
  every local whose remaining block scope contains a suspension — because after
  a `yield`'s `return` the frame is gone; stackful coroutines would need a
  per-coroutine stack. The promise struct is **synthetic**: `collect` registers
  it and retypes the function symbol, while the function *node* keeps the real
  result type (`infer_auto` skips the symbol update for a node with `promise`),
  and the struct is appended to the TU after the pass. `yield` lowers to
  `resume = &&label; return;` with a `volatile`-flag cancel check after the
  label, so every resume point is also a cancellation point.
- **Type-name lexer hack** (`CxTypeSet`, `src/typeset.c`). To disambiguate
  `T *x` from `a * b`, the lexer returns `TYPE_NAME` for identifiers in a known
  set (built-ins + struct names). Struct names are registered by a **mid-rule
  action** in `struct_decl`, before the body, so self-references work. An
  identifier that shadows a type name is mislexed; types are single tokens.
- **Dangling `else`** is resolved with `%prec LOWER_THAN_ELSE` vs `%nonassoc
  ELSE`.
- **Unary vs binary** `*`/`&` and pointer `type '*'` live in different parser
  states; unary precedences are `UDEREF`/`UADDR`, postfix is `POSTFIX`.
- **Prelude lifecycle**: preprocessor lines are accumulated in
  `CxParseCtx.prelude` (`CxBuf`), attached to the TU node, and emitted at the
  top; the buffer is freed in `cx_parse`.
- **Locations** are tracked explicitly in the lexer (`ctx.line`/`column`, newline
  counting in `YY_USER_ACTION`) — do not rely on Flex `yylineno`.
- **No move semantics.** Returning an RAII local by value runs its destructor, so
  factories returning destructible handles are unsafe. klib wrappers avoid this
  by not using a destructor (manual `free`).
- **Default construction.** `T v;` does **not** call a zero-arg constructor; only
  `T v(args);` / `T v = T(args);` do.
- **No implicit destructor.** If a struct embeds a destructible member but
  declares no `~T()`, member dtors are not called (no place to hook them).
- **`auto` inference** is a sema pass (`infer_auto`) that rewrites the var's
  type in place. It resolves call return types (including `auto` functions whose
  type was already inferred), constructor calls, literals, strings, parens,
  casts, function parameters, comparison/logical operands (`int`), binary
  arithmetic/bitwise operands (the left operand's type), and identifiers of
  symbols in the table (globals/functions); anything else reports
  *cannot infer type for 'auto'*. Locals are not in the table. An `auto`
  function's return type is inferred from the first `return expr;`.
- **Receiver types / `.`-method calls.** `resolve_receivers` keeps a
  **block-scoped** environment; only an `IDENT` receiver is resolved this way —
  use the associated `Type::method(…)` form for a computed receiver. An
  unresolved method call is emitted verbatim, so a call through a C
  function-pointer field keeps working. The grammar distinguishes the method call
  from field access by the `(` after the member.
- **Typedef aliases** are emitted verbatim and registered in the lexer type set,
  but struct-specific behaviour (cleanup, member ctor/dtor calls, `auto`
  inference) keys off the **struct name**, not the alias — aliasing a
  destructible struct loses its RAII.
- **Multi-word types** come from `type TYPE_NAME` (concatenation), so any two
  type words combine (`int int` is accepted by the parser and left to the C
  compiler to reject).
- **Keyword style**: Cx-introduced keywords are **lowercase full words** — no
  abbreviations (`implements`, not `impl`; `function`, not `func`). C keywords
  keep their C spelling. There is **no inheritance**; abstractions are built from
  an explicit `implements Trait { … }` block inside a struct — see
  [`generics.md`](./generics.md).
- **Imports** (`import "mod.hx";`) use a nested `parse_source` that shares the
  same `CxParseCtx` but saves/restores the per-parse fields. Paths resolve
  relative to the importing file. `ctx->imported` holds the **resolved** paths
  already parsed (marked before the nested parse), so a diamond — two siblings
  importing a common third — and a cycle are both no-ops: re-parsing a module
  would fail, because its own `typedef` names are in the type set by then and
  lex as `TYPE_NAME`. Diagnostics raised while parsing an import are attributed
  to the imported file (`CxDiagList.filename` is switched around the nested
  parse), not to the importer. The macro pass separately collects
  `macro_rules!` definitions from imported files (recursively, cycle-bounded).
  A `.cx` is *paired* with a sibling `.hx` of the same basename (detected in the
  CLI, not the parser).
- **Paired `.hx`/`.cx` out-of-line bodies.** The header declares the API and the
  `.cx` provides the bodies. A destructor may be written body-less
  (`~Counter();`); the header emits only its prototype, and the `.cx` defines it
  (`~Counter() { … }`). More generally the emitter skips a ctor/dtor *definition*
  whose body is absent. A `.c`-only helper — a function the header does not
  declare — is covered by the phase-2 prototypes the `.c` emits for *every*
  function, so it may be called before its definition. **Caveat:** a body-less
  *constructor* (`Counter(int);`) is not accepted: after a type name, `(` is
  ambiguous with a function-pointer member `T (*fp)(…)`, and LALR(1) resolves it
  in favour of the declaration. Write `Counter(int v) { }` in the header as the
  placeholder; the real body lives in the `.cx` (`tests/golden/ool.{hx,cx}`).
- **Verbatim capture** (`raw { … }`, `NAME!( … )`) uses two Flex start
  conditions (`RAW`/`MACRO`) that copy balanced `{}`/`()` into a buffer; the text
  is copied into the arena when the token is produced, so it survives LAC
  lookahead. `raw` is a block only when followed by `{`, and `NAME!(…)` requires
  the `!` immediately after the identifier. The C `NAME!( … )` passthrough is
  file/statement position only; Cx `macro_rules!` invocations work in
  expression position too (they are expanded before parsing).
- **Traits** are static and check-only: `implements T { … }` is verified against
  the trait's members (names + signatures; the `self` receiver is ignored). No
  postfix-call syntax exists, so a call *through* the vtable needs a
  function-pointer local. The table pointer is installed by the ctor or by a
  statement emitted after a default declaration `T v;` (and by a designated
  initializer for globals); a `malloc`'d struct is the user's responsibility.
- **Attributes** (`#[…]`) are captured by a Flex `ATTR` start condition; the
  preprocessor-line rule excludes `#[`. Leading (`inline`/`noreturn`) become
  specifiers; anything else becomes `__attribute__((…))`. `export`, `cleanup`
  and `test` are front-end only; `ctor`/`dtor` are rejected with an error.
  Attributes are accepted before external declarations and struct members, not
  statements.
- **Macro expansion is a text pass before parsing** (`src/macro/`:
  `macro_lex.c`, `macro_match.c`, `macro_transcribe.c`, `macro_driver.c`). It
  tokenises the source, removes `macro_rules!` definitions, and substitutes
  matching invocations; expansion is iterative (max 64 passes). Fragments are
  `ident`/`field`, `tt`, `item` (a balanced group or `;`-terminated run),
  `block` (a `{ … }`), `lit`, `path`, `method`, `ty`, `expr`, `stmt`.
  Repetitions capture an **index path** (`MBind.paths`/`depths`, `MEnv.path`) so
  nested `$( $( … )* )*` transcribes the right per-iteration binding. A
  repetition is counted from the metavariable that has captures at its depth, so
  a body may name an outer metavariable (`$k $slot##_key;`) before the repeated
  one (`trans_count`). `raw { … }`, preprocessor lines and `#[…]` attributes are
  opaque to the expander. The expander records generated-name origins and
  invocation sites in a `CxMacroMap` on the TU, **including the defining file**
  (so `gd` on an invocation of an imported macro lands in the importing module).
  Consequences and limits are documented in [`macro-rules.md`](./macro-rules.md)
  §3–§4.
- **Enums** register their name in the lexer type set (a mid-rule action, like
  structs) and emit `typedef enum …`; enumerators are prefixed with the *bare*
  enum name so the `E::A` → `E__A` spelling resolves in any namespace.
  **`sm`** blocks are captured verbatim by an `SMCAP` Flex start condition
  (mirroring `raw`) and parsed by codegen; the machine name is registered as a
  type. A body-less `sm Name;` (its own lexer rule, returning `SM` with an empty
  body) is a reference to a machine declared in an imported `.hx`, emitted as
  function bodies only. A body using `state Name:` sections or `| { … }`
  parallel regions is parsed into a node tree by `fsm_parse_h` (hierarchical
  semantics, an `active` bitset); a flat body keeps the legacy flattened emit,
  byte-identical. **`cast[T](expr)`** is a parser-only sugar that builds the
  existing `CX_NODE_EXPR_CAST`. `cast`, `enum` and `sm` are reserved keywords.
- `Type::member` and `Type::sub::member` in expression position lower to the
  identifiers `Type__member` / `Type__sub__member`; there is no shift/reduce
  conflict because `(`/`::` never follow an `expr`. They resolve to enum
  members, generated container names or the `sm` event constants
  (`Machine::event::start`); a 3-part form with `(…)` is a call
  (`Machine::State::c_str(x)`). `Type::Sub` is also a **type** (the
  `type: TYPE_NAME SCOPE IDENT` rule, e.g. `Machine::State`). To keep the shared
  `'('` state unambiguous (a qualified name is both a type and an expression),
  casts/`sizeof` use a separate `cast_type` nonterminal that excludes the
  qualified form — cast to a qualified type with `cast[T](x)`.
- Bison blocks are written for **GNU Bison 3.8**; the parser is pure/reentrant
  and the scanner is `reentrant bison-bridge bison-locations`.
- In the Neovim syntax file, `~` must be escaped (`\~`) — `~` is the
  "previous substitute string" atom.

---

## 8. Roadmap

See [`roadmap.md`](./roadmap.md) (including the "Refinement" backlog). Update it
there so roadmap changes do not churn this file.

---

## 9. Changelog

The session log lives in [`changelog.md`](./changelog.md). Append a dated entry
there at the end of every session.

---

## 10. Coroutine design rationale

`#[coro]` (`yield` / `await` / `terminate`) shipped 2026-11-12. Surface and
lowering: [`language.md`](./language.md) §18; runnable example:
`tests/example_coro/`; golden test: `tests/golden/coro.cx`. Remaining follow-ups:
[`roadmap.md`](./roadmap.md).

**Goal.** A coroutine is marked `#[coro]` and returns a **promise** — the handle
to the coro plus its context (status, result, parameters) — where any status but
`active` means the coro is done and completes the `await`.

**Approaches considered.**

- **Contiki-style macros** (line-number `switch` cases) — cannot nest, so they
  cannot take arbitrary C syntax. Rejected.
- **Per-coro state machine** — correct, but too taxing to write by hand. Not
  selected.
- **`goto` + `&&label`** (GCC/Clang computed goto) — the least taxing, and Cx
  already relies on a GCC/Clang extension for RAII
  (`__attribute__((cleanup))`), so the extension cost was already paid.
  Selected.

**Implementation decisions that matter.**

- **Locals live in the promise, not on the stack.** `&&label` is a *code*
  address: after a `yield`'s `return` the frame is gone, so resuming jumps into
  code whose stack locals no longer exist. Stackful coros
  (`setjmp`/`longjmp`, `ucontext`, a hand-rolled stack swap) need a per-coro
  stack — non-portable, too costly for embedded. So the pass **hoists**:
  - **parameters** are always live across the body, so each becomes a field;
  - a **local** is hoisted when its remaining block scope (to the end of the
    enclosing block, nested blocks included) contains a suspension; a local
    declared *after* the last suspension stays on the stack;
  - the field name is the local's name, suffixed `__2` when it collides with the
    bookkeeping fields (`resume`/`cancel`/`status`/`result`) or an
    already-hoisted local of an inner block;
  - a stacking coroutine's own promise is just another hoisted field of the
    caller's promise.
- **RAII across a `yield` falls out of hoisting; no explicit guard.** A hoisted
  destructible object has no C local and no `cleanup` attribute: its constructor
  runs once (first step), and one `<T>__dtor(&ctx->field)` is emitted at the
  coro's exit in reverse field order. A local whose scope holds no suspension
  keeps normal RAII (its dtor runs before the yield-return).
- **Cancel is checked at every resume point, not only at `yield`.** A coro
  blocked on `await` never reaches a `yield`, so the check sits at the step
  entry, after every resume label and on every `await` iteration; the flag is
  `volatile` (an ISR may set it). A canceled coro gets status `canceled`, clears
  `resume`, and marks every promise it was driving `cancel = 1` in turn.
- **`||` / `&&` on promises lower in sema, not in the grammar.** They stay C
  operators; the coroutine pass rewrites `await (a || b)` / `await (a && b)`
  into a step loop over the two promises. Becoming a loop drops C
  short-circuiting — exactly the wanted any/all semantics. `||` leaves the loser
  `active` (it is not a race and cancels nothing; `terminate p;` is the explicit
  cancel).
- **The promise struct is synthetic** — registered by the feature's `collect`
  hook (so `auto p = foo();` types as the promise) and appended to the TU after
  the pass, so `collect` never registers it under a namespace. Its layout
  depends on the body, so only the file holding the body defines it; a body-less
  declaration in a `.hx` forward-declares `struct Cxo_<fn>;`.

---

## 11. Maintaining this document

At the end of a session:

1. Append a dated entry to [`changelog.md`](./changelog.md).
2. Move finished items out of [`roadmap.md`](./roadmap.md), and add any new
   gaps/gotchas to §7.
3. Update [`language.md`](./language.md) when the language surface changes; if
   affected, update §5 (codegen) and §6 (semantics) here.
4. Keep [`roadmap.md`](./roadmap.md) and
   [`required-features.md`](./required-features.md) consistent.
5. Keep doc filenames **lowercase kebab-case**.
