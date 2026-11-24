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
> [`changelog.md`](./changelog.md) (session-by-session history).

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
