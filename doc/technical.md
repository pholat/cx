# Cx — Technical Notes

> **Living document.** Read this first when starting a session. At the end of
> every session, update [`language.md`](./language.md) / §4 below,
> [`roadmap.md`](./roadmap.md).
> Keep it accurate — it is the map of the codebase.
>
> Doc filenames are **lowercase kebab-case**; use that style for anything new.

Related docs:

- [`../readme.md`](../readme.md) — entry point and architecture diagram
- [`language.md`](./language.md) — **the language surface** (syntax → lowering)
- [`roadmap.md`](./roadmap.md) — priorities and the refinement backlog
- [`generics.md`](./generics.md) — traits, attributes, generics rationale
- [`macro-rules.md`](./macro-rules.md) — full `macro_rules!` reference
- [`lsp.md`](./lsp.md) — language-server features
- [`integration.md`](./integration.md) — using Cx from a C build + editor setup
- [`required-features.md`](./required-features.md) — remaining low-level C gaps
- ['build-and-test.md'](./build-and-test.md) — building and testing documentation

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

Implemented: **C interop** (`raw { … }`, `#include`, `NAME!(…)` passthrough,
the plain C spellings — hex / integer-suffix / character / floating-point
literals, array declarators `T x[N]` / `T x[]` (parameters, fields, typedefs,
multiple dimensions), the `struct T x` form — and the full compound-assignment
family `+= -= *= /= %= |= &= ^= <<= >>=`),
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

`cx features` lists that surface construct by construct. It opens with the three
features Cx is built around — **namespaces**, **static traits** and **`sm`**
(the `core` group) — then the rest of what Cx adds (the `language` group: RAII,
attributes, `macro_rules!`, methods, `auto`, enums, `cast`, coroutines, `raw`,
C-macro passthrough, `import`), then the C surface itself. Every row is probed
from the grammar or the feature registry, so the report cannot claim a feature
the tree does not have.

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
│                               #   + the feature registry
├── include/cx/                 # public headers
│   ├── span.h   ast.h   buf.h   diag.h
│   ├── parser.h                # CxParseCtx, CxTypeSet, cx_parse
│   ├── caps.h                  # the capability document (cx features, cx check)
│   ├── macro.h                 # macro_rules! expansion (pre-parse pass)
│   ├── symbols.h codegen.h lsp.h cx.h (umbrella)
├── src/
│   ├── ast.c buf.c diag.c typeset.c
│   ├── caps/   caps.c caps_gen.h (generated)  # `cx features`: the core
│   │           #   group (namespace/trait/sm) first, then the feature ids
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

Feature documentation lives in [`build-and-test.md`](./build-and-test.md)

### CLI

Feature documentation lives in [`cli.md`](./cli.md)

### LSP

Feature documentation lives in [`lsp.md`](./lsp.md); editor setup lives in
[`integration.md`](./integration.md). Update `lsp.md` after any LSP change, and
add a `tests/lsp/cases/` input plus a pytest case for new server behaviour
(`make lsp-test`). The
shared position index is [`src/lsp/features/nav.c`](../src/lsp/features/nav.c)
(`cx_lsp_word_at`, `cx_lsp_node_at`, `cx_lsp_scope_at`, `cx_lsp_dot_at`, …);
the roadmap's old `query.c` was a working name and renaming it is cosmetic.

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

## 5. Code generation

Code generation documentaton lives in [`./code-generation.md`](./code-generation.md)

## 6. Semantics & diagnostics

Semantics and diagnostics documentation lives in [`./semantics-and-diagnostics.md`](./semantics-and-diagnostics.md)

## 7. Design decisions & gotchas

Design decisions and gotchas live in [`./design-decisions-and-gotchas.md`](./design-decisions-and-gotchas.md)

## 8. Roadmap

See [`roadmap.md`](./roadmap.md) (including the "Refinement" backlog). Update it
there so roadmap changes do not churn this file.

## 9. Changelog

Do not keep changelog.

## 10. Coroutine design rationale

Coroutine design rationale lives in [`./coroutine-design-and-rationale.md`](./coroutine-design-and-rationale.md)

## 11. Maintaining this document

At the end of a session:

1. Move finished items out of [`roadmap.md`](./roadmap.md)
2. Update reffered affected documents.
3. Keep [`roadmap.md`](./roadmap.md) and [`required-features.md`](./required-features.md) consistent.
4. Keep doc filenames **lowercase kebab-case**.
