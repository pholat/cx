# Cx — Roadmap

> Living document. Tracks **unfinished work only** — shipped features live in
> [`technical.md`](./technical.md) and [`language.md`](./language.md), with the
> dated history in [`changelog.md`](./changelog.md). Update **this file** when
> priorities or the design direction change. `technical.md` §8 is just a
> pointer here.
>
> Related: [`technical.md`](./technical.md) (implementation map),
> [`language.md`](./language.md) (language surface),
> [`generics.md`](./generics.md) (traits/attributes/generics rationale),
> [`macro-rules.md`](./macro-rules.md) (`macro_rules!` reference),
> [`required-features.md`](./required-features.md) (remaining C/klib gaps),
> [`changelog.md`](./changelog.md) (session-by-session history),
> [`refinement/`](./refinement/) (transcribed failure examples for the items
> below).

## Ordered items

Roughly prioritised; themes are not strict serial order. Detail for each theme
is in **Refinement** below.

| # | Item | Area |
| --: | :-- | :-- |
| 1 | **Macro hygiene** (fresh-name renaming) and **non-greedy fragments** (so `($k:expr => $v:expr)` can be written). | Macro system |
| 2 | **Doc comments on macro definitions** (`/// …`) for hover, and **LSP indexing of macro definitions**. | Macro system |
| 3 | **Default method bodies** (`trait X { int f(self) { … } }`). | Traits |
| 4 | **LSP polish (remaining)**: binding-aware `rename`; on-disk workspace indexing; `semanticTokens`; inlay hints; `codeAction` "implement missing trait method"; `positionEncoding` (UTF-16 columns); workspace symbols; call hierarchy. | LSP |
| 5 | **Language surface**: the comma operator; `static`/`extern`/`inline` specifiers; array types; **scoped imports**; `defer`. | Language surface |
| 6 | **Considered extensions (not committed)** — see the section at the end. | Extensions |
| 7 | **Struct-keyed maps** (user-supplied hash/equal pair) and a real **capacity/growth policy** for the container layer; then a `std` overview. | Containers / stdlib |
| 8 | Managed memory pools - Adam Dunkels mmem style | Containers / stdlib |

## Refinement

### Containers / stdlib

- **Struct-keyed maps + capacity policy.** Remaining are struct keys (which need
  a user hash/equal pair) and a real capacity/growth policy.
  `requires` bounds on primitives are checked against the built-in capability
  traits (`Hashable`, `Equatable`, `Comparable`, `Ordered`).

### Macro system

- **Hygiene** — body-introduced identifiers are emitted verbatim; add fresh-name
  renaming (`__cx_m_<n>`).
- **Non-greedy fragments** — `$x:expr` / `$x:ty` capture to the next top-level
  `,` / `;`, so `($k:expr => $v:expr)` cannot be written. A backtracking /
  balanced matcher (or a must-not-be lookahead) fixes composition.
- **Doc comments on macro definitions** (`/// …`) captured by the expander and
  surfaced for hover; **LSP indexing of macro definitions** (currently gone
  before the AST, so `documentSymbol` / rename cannot see them).

### Traits

- **Default method bodies** (`trait X { int f(self) { … } }`).

### LSP

- **Binding-aware `rename`** and **on-disk workspace indexing** (`references` /
  `rename` currently cover open documents and are lexical).
- `semanticTokens`, inlay hints.
- `codeAction` "implement missing trait method" from the trait's required set.
- `positionEncoding` negotiation (UTF-16 columns); workspace symbols; call
  hierarchy.
- **Chains through a computed receiver** — `a.result.a` resolves hop by hop, but
  a hop whose receiver is computed (`f(x).a.`, `arr[i].a.`) stops the chain
  (`cx_lsp_chain_at` only collects plain identifier segments).

### Language surface (also see `required-features.md`)

- The comma operator, `static`/`extern`/`inline` specifiers, array types.
- **Scoped imports** (names only for a scope).
- `defer`.

### Tooling / infrastructure

- **File-scope variable declarations crash `cx build`** (`int x = 1;`,
  `int *p;` → SIGSEGV): `collect.c`'s `CX_NODE_VAR_DECL` case passes `n->name`
  to `symbol_new`, but the name of a declaration lives on its declarator child,
  so `n->name` is NULL and `cx_arena_strdup(NULL)` dereferences it. An
  `int x, y;` row has one child per declarator, so the fix is one symbol per
  child. No golden declares a file-scope variable, so the path was never
  exercised.
- `#line` for declarations that came from an *import* (they map to the importing
  file today), and a body-less *constructor* declaration (`Counter(int);` — the
  `(` collides with a function-pointer member; see `technical.md` §7).
- LSP naming: the shared position index is
  [`src/lsp/features/nav.c`](../src/lsp/features/nav.c) — the roadmap's old
  `query.c` was a working name; renaming it is cosmetic.

### Diagnostics, docs and tooling (from the `stm32h533-cx` session)

Findings from building a `stm32h533-cx` target (in `../stm32fun`) with a 0.1.0
`cx`: crashes on valid C, a parse break on diamond imports, diagnostics that
point at the wrong place, an exit status the caller cannot read, undocumented
`sm` dispatch, and a language surface that had to be learned by probe. Each item
links a distilled example under [`refinement/`](./refinement/); those examples
are transcribed from the session, not verified, and are to be checked when the
item is resolved.

- **Undocumented limits: every rejected C construct is learned by trial and
  error.** [`language.md`](./language.md) is written as "what Cx adds"; what it
  subtracts is one sentence at the end of §14 (array types, the comma operator,
  storage classes) plus [`required-features.md`](./required-features.md) §1 (six
  gaps). Constructs that rejected the session's sources and appear in *neither*:
  a type that comes from an `#include`d header (`uint8_t`, `size_t`, `Ping_t` —
  the most expensive one: it forced hand-written typedefs in every header), the
  `struct T x;` spelling (§14 claims plain C declarations are accepted
  unchanged), `0x…` literals, integer suffixes (`4U`), `f(void)` parameter
  lists, `typedef struct { … } T;`, `auto x = <external C function>()`, the
  `|= &= ^= <<= >>=` family (silently absent from §5's "compound
  `+= -= *= /= %=`"), and `for (…; i++)` — while §5 lists `++`/`--` as supported
  operators, which reads as a promise the `for` clause honours. Also
  undocumented: a file-scope `raw { static … }` in a `.cx` that has a paired
  `.hx` is **silently dropped**, so state declared that way vanishes with no
  diagnostic. Cost in the session: ~60 probe invocations before the target's
  sources could be written.
  *Refinement.* One generated "C constructs the lexer/parser rejects" checklist
  in `required-features.md`, and the executable form of the same list below.
  [`refinement/limits-undocumented/coverage.md`](./refinement/limits-undocumented/coverage.md)
  is the per-construct acceptance checklist `language.md` has to satisfy once
  the items in this section are fixed; it also marks the two session claims
  (`for (…; i++)`, prototype-in-`.cx`) that were never isolated and must be
  re-verified rather than documented.
  See [`refinement/limits-undocumented/`](./refinement/limits-undocumented/).
- **Bug — a file-scope declaration segfaults `cx build`.** `int x = 1;`,
  `int *p;` and `T *p = storage;` at file scope exit with SIGSEGV (status 139)
  and print nothing, while `struct T v;` at the same place reports a normal
  parse error. Root cause is already recorded below under *Tooling /
  infrastructure* (`collect.c` passes `n->name`, NULL for a declaration, to
  `symbol_new`). A crash cannot be told apart from bad source by the caller, so
  the session restructured its sources around it — every buffer and register
  poke moved into `raw { }` behind an accessor — instead of reporting it.
  *Refinement.* Fix the crash, and turn an unhandled node into a diagnostic: a
  transpiler must not die on input that is valid C.
  See
  [`refinement/segfault-file-scope-decl/`](./refinement/segfault-file-scope-decl/).
- **Bug — diamond imports break the parse.** Two headers that both `import` a
  common third header make the importing `.cx` fail with
  `syntax error, unexpected ';', expecting IDENT or TYPE_NAME or '*' or '('` at
  a line that cannot hold the fault. The same file parses when the two headers
  do not share an import, and when the shared header is reached only
  transitively, so the trigger is the second *sibling* path to one module. §12
  documents cycles being skipped, not this. Cost: ten bisection steps, then a
  rewrite of every header in the target to be self-contained — which is also
  what blocks the natural "one base header" layout.
  *Refinement.* Key the imported-symbol table by resolved path so the second
  import of a module is a no-op rather than a re-parse.
  See [`refinement/diamond-imports/`](./refinement/diamond-imports/).
- **Bug — parse diagnostics name the wrong file, line or token.** Three shapes,
  all from the session. (a) A parse error inside an imported `.hx` is reported
  against the *importing* file at the imported file's line number:
  `probe.cx:3:9: unexpected STRUCT` while line 3 of `probe.cx` is
  `uint32_t s_counter = 0;` and the `struct` is on line 3 of `probe.hx`.
  (b) A location that cannot exist: `dm.cx:7:25` for a six-line file, or
  `c8.cx:7:25` pointing at column 25 of `#define SYS_CLOCK_HZ 250000000`.
  (c) A message naming a token that is not at that position — `unexpected ';'`
  where the file has a type name or a digit. The session's detour (blaming, then
  un-writing, three multi-line `|` expressions that changed nothing) is the
  direct consequence.
  *Refinement.* Carry a source span through import expansion and report the span
  of the offending token; never emit a location outside the named file.
  See
  [`refinement/multiline-expression-parse-error/`](./refinement/multiline-expression-parse-error/).
- **Bug — success and failure look the same in a pipeline.** `cx build` exits 1
  on a parse error when run bare, but the session's idiom
  (`cx build x.cx -o x.c 2>&1 | head; echo $?`) reports `head`'s status, so
  `rc=0` appeared next to `error: syntax error…` more than once and turns were
  lost re-checking whether an output file had been written. Related: the same
  diagnostics go to `stderr`, so a harness capturing only `stdout` printed an
  empty message for ten failing builds.
  *Refinement.* Diagnostics on `stderr` only, a final
  `cx: N error(s) — no output written` line on failure, never a stale `-o`
  artefact, and the unpiped invocation shown in
  [`integration.md`](./integration.md).
  See [`refinement/exit-code-illusion/`](./refinement/exit-code-illusion/).
- **Refinement — transpile-step plumbing friction.** Five snags, each costing a
  configure/build cycle: Meson's `custom_target` rejects path segments in
  `output` (so generated sources cannot live in a subdirectory); a relative
  `find_program('../cx/cx')` does not resolve from the source root; generated
  `sm` guards always warn `-Wunused-parameter` for the three parameters they do
  not read, so every consumer needs `-Wno-unused-parameter`; a paired
  `.hx`/`.cx` includes its own header twice; and eight newlib stub warnings bury
  the line that matters on every link. None of it is wrong in isolation, all of
  it is re-derived by each consumer.
  *Refinement.* A documented Meson/CMake transpile snippet with the intended
  flags, unused-parameter casts (or a pragma) in the emitted `sm` bodies, one
  include per header from the paired emit, and flat generated names.
  See [`refinement/build-plumbing/`](./refinement/build-plumbing/).
- **`sm`: the entry pseudo-state swallows the first event.** Generated
  `Name__process_event()` ends with an unconditional
  `if (m->state == Name__state__entry) { m->state = <entry target>; return; }`
  placed after every other state's transitions and with no event test. A machine
  written as `[*] -> boot` therefore spends whichever event arrives first on the
  entry move: the session's `boot -> service : tick / boot_hardware` needed a
  second `tick` to boot. §17 documents `[*]` as the entry pseudo-state but not
  this cost, and no example exercises an unguarded, event-less `[*] -> s`.
  *Refinement.* Either fire the entry transition from `init()` (so no event is
  spent) or document the current behaviour in §17 with the generated shape.
  See
  [`refinement/sm-entry-consumes-event/`](./refinement/sm-entry-consumes-event/).
- **Tooling — `cx features --json`.** Every item above could have been answered
  by one query instead of ~60 probes: which statement and operator forms parse,
  which suffixes the lexer accepts, which declaration forms are legal at file
  scope, and what is known to crash. `cx --help` lists seven subcommands and
  nothing about the language surface.
  *Refinement.* `cx features [--json]` printing a versioned, grammar-derived
  capability document (so it cannot drift), plus `cx check <file>` as the
  parse-only probe that a capability loop needs.
  See
  [`refinement/features-introspection/`](./refinement/features-introspection/).

## Considered extensions (not committed)

- **Scoped imports** — an `import` that introduces names only for a scope
  (block / function / namespace) instead of file-wide.
- **Compile database (`compile_commands.json`)** — emit include paths, flags and
  one entry per generated file so clangd and other C tooling resolve the
  transpiled output; could also help the Cx LSP discover module roots and import
  paths.
- **AVL/RB map** — for anything that provides an interface.
- **move semantics for real RAII** - but I've no idea how to make it plain c
  transpilable at the moment.
- c smartptr, in raw c it could possibly be done with double pointers and hepers
  calls on these.
- **Trait associated types/constants** — `trait Iterable { type Item; … }` (and
  a constant spelling that does not clash with the `const` type qualifier).
  Paused for now: a trait's members are method signatures only. It would let
  generic containers name an element type without a macro parameter, but needs
  per-implementation materialisation and `requires` checking.
- **Postfix vtable calls** (`x.T->m(a)` / `x.m(a)`) — removes the
  function-pointer-local boilerplate.
- **Derived/blanket implementations** (e.g. auto-`Equatable` for POD structs).
- **Receiver forms other than `self`** (`&self`, `self_`), which interacts with
  move semantics.

### Extension follow-ups

- **Static map** (`std/static_map.hx`) — add index access over the used slots
  and an optional built-in length/full check. (Struct-keyed *dynamic* maps still
  need the user-supplied hash/equal pair from ordered item 7.)
- **`cast[T](expr)`** — an optional second parameter carrying a compile-time
  check (e.g. a `sizeof` assertion).
- **`sm` state machines** — per-state entry/exit hooks and the planned trait
  interfaces for transitions. (**Landed:** nested (`state …:`) and parallel
  (`| { … }`) semantics, namespace-mangled names, the body-less `sm Name;`
  reference (so a paired `.cx` need not repeat the table), and machine-receiver
  completion — see `language.md` §17.)
- **Coroutines** — see the section below.

### Coroutines — remaining follow-ups

- coro:
    - sharing a promise across **TUs without** the paired `.hx`/`.cx` model (the
      layout is TU-local), and a compiler-kind flag for non-GNU/Clang C.
    - the bare `coro` prefix spelling (only `#[coro]` is implemented);
    - coro enums in *.hx header so that these could be used
    - coro_reset - to reset coro state
    - coro - internals scope moved to `<promise>.internal.value` instead
      `<promise>.value` - i don't know if it has any worth, as it only adds more
      types
    - make await i.e. an recursive function - to not copy code around in the c body
      but reuse one body
    - `await` in **expression** position, and awaiting a promise-returning
      expression (`await (foo());` — a promise *variable* is required today);
    - a **race** helper that abandons the `||` loser (today it stays `active`);
    - cant create a coro that returns nothing - auto shows grammar error, no type
      should be treated as a viable option.
