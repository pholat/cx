# Cx — a thin extension over C (namespaces · RAII · traits · macros)

Cx transpiles `.cx` / `.hx` sources to **portable C** that any normal toolchain (GCC, Clang, `arm-none-eabi-gcc`) compiles.
Normal excludes: msvc or iarcc - which would require separate implementation for: RAII & coro.

It adds syntax sugar over plain c which it compiles to. Any feature, if not mentioned othervise, can be used separatelly.
Namespaces, static traits and `sm` state machines are the core of the language; the rest is sugar on top.
- C++-style namespaces
- static traits &  attributes for static type and interface checking
- `macro_rules!` - rust style that can build on top of existing static traits and attributes.
    - it's meant as a clean metaprogramming with optional interface checks for c
- RAII ( implemented with: `__attribute__((cleanup))` and it's limitations )
- struct bound methods
    - RAII mentioned constructor and destructor included
- `auto` type
- stackless coroutines (`#[coro]` with `yield` / `await` / `terminate`) See: [coro](./tests/example_coro/README.md)
- State machine as first class language citizen. See [sm](./tests/example_sm/README.md) .
    - nested (`state …:`) and parallel (`| { … }`) states, namespaces, and a
      header-only declaration form (`sm Machine;` in the `.cx`).
    - after creating/changing the SM the only thing to do is to fill in the guards and actions.
    - The sm includes simple graphical editor with import & export: [fsm_play](https://github.com/pholat/fsm_play)
- LSP that shares the exact parser + symbol table the transpiler uses.
- `cx features --json`: a capability document naming every construct the front
  end accepts or rejects (generated from the grammar, so it cannot drift), with
  `cx check <file>` as the parse-only probe. It opens with the core features —
  `namespace`, `trait` / `implements`, `sm` — then the rest of what Cx adds,
  then the C surface. See [language.md §14](./doc/language.md).
- Minimal containers support based on klib ( or example on how klib can be used with cx )

The transpiler is build traditional way with yacc and bison. 
It's heavilly influenced by my wishes what C would support ( see: [human thoughts behind](./doc/human-thoughts-behind.md) )
and then any best feature I would love that the C extension would have influenced by nicest to use ones.

The project is in alpha state, the features should be complete, but may have their own quirks.

## How it works

```text
  .cx / .hx
     │
     ▼
┌─────────┐    ┌──────────┐    ┌────────┐    ┌─────────┐
│  Lexer  │───▶│  Parser  │───▶│  AST   │───▶│  Sema   │
│ (Flex)  │    │ (Bison)  │    │ shared │    │ symbols │
└─────────┘    └──────────┘    └────────┘    │ + RAII  │
                                             └────┬────┘
                                   ┌──────────────┴──────────────┐
                                   ▼                             ▼
                             ┌───────────┐                 ┌───────────┐
                             │  Codegen  │                 │ LSP server│
                             │ generic C │                 │ (cx lsp)  │
                             └─────┬─────┘                 └─────┬─────┘
                                   ▼                             ▼
                            build/*.c, build/*.h        diagnostics, gd,
                            (+ #line back to .cx)       hover, completion
```

The **AST + semantic layer is the contract**: the C backend and the language
server are two consumers of the *same* tree, so editor diagnostics cannot
diverge from what the transpiler accepts.

## Why a transpiler

Cx adds syntax that Clang/GCC's C frontends cannot parse (`namespace`,
`~Dtor()`, `trait`, `implements`, `#[…]`, `macro_rules!`). Rather than patch a
compiler, Cx is a Flex/Bison source-to-source transpiler:

- the output is plain C, so it works with any compiler version;
- the same reentrant parser powers the LSP, so there is one grammar and no
  backend/editor drift — and `cx features --json` is generated from that same
  grammar, so the capability report cannot drift either;
- Clang stays optional — a semantic verifier after transpilation, never the
  frontend.

The approach rationale (why a transpiler, why a shared AST) is summarized in
[`doc/technical.md`](./doc/technical.md) §1.

## Quick start

```sh
make            # build ./cx
make test       # transpile + compile every tests/golden/*.cx
make ci         # build + tests + output compare + fuzz
./cx build file.cx -o file.c
./cx features --json   # which constructs this cx accepts (and the feature ids)
```

A runnable, end-to-end example (generated C + RAII + a klib-backed list) lives
in [`tests/example/`](./tests/example): `make run` there after building `./cx`.
The coroutine example (`#[coro]`, `await ( a && b )`) lives in
[`tests/example_coro/`](./tests/example_coro), the `sm` state-machine example in
[`tests/example_sm/`](./tests/example_sm).

## Documentation

All documentation lives in [`doc/`](./doc). Filenames are **lowercase
kebab-case**.

| Doc | Contents |
| :-- | :-- |
| [`doc/technical.md`](./doc/technical.md) | **Start here.** Living map of the codebase: build, codegen passes, sema, gotchas. |
| [`doc/language.md`](./doc/language.md) | The implemented language surface, rule by rule (syntax → lowering). |
| [`doc/roadmap.md`](./doc/roadmap.md) | Priorities, known issues, and the **Refinement** backlog. |
| [`doc/generics.md`](./doc/generics.md) | Traits, attributes, generics rationale. |
| [`doc/macro-rules.md`](./doc/macro-rules.md) | `macro_rules!` reference. |
| [`doc/integration.md`](./doc/integration.md) | Using Cx from a C build + editor setup. |
| [`doc/lsp.md`](./doc/lsp.md) | LSP features and resolution order. |
| [`doc/required-features.md`](./doc/required-features.md) | Remaining low-level C / klib gaps. |
