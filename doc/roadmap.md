# Cx — Roadmap

> Living document. Update **this file** (not `technical.md`) when priorities or
> the design direction change. `technical.md` §8 is just a pointer here.
>
> Related: [`technical.md`](./technical.md) (implementation map),
> [`language.md`](./language.md) (language surface),
> [`generics.md`](./generics.md) (traits/attributes/generics rationale),
> [`macro-rules.md`](./macro-rules.md) (`macro_rules!` reference),
> [`required-features.md`](./required-features.md) (remaining C/klib gaps),
> [`changelog.md`](./changelog.md) (session-by-session history).

## Status

Implemented: **C interop** (`raw { … }`, `#include`, `NAME!(…)` passthrough),
**static traits** (`trait`/`implements`), **attributes** (`#[…]`),
**`macro_rules!`** (item/statement/expression position, repetitions incl.
**nested**, `##`, `requires`, `$x:method`, `$x:block` / `$x:item`, imports),
**checked trait requirements** (structs, primitives, function/method bindings),
the **paired `.hx`/`.cx` model**, **`auto` return types**, **multiple value
unpacking** (`auto [a, b] = f();`, `auto [a, c] = f()=>[a, c];`), **`.`/`->`
method calls** (receiver-type tracking, **chained and computed receivers**), the
**klib-backed container layer** (`std_*.hx` modules, owning variants, teardown,
**`std/std.hx` `for!`**), **macros across `import` boundaries**,
**`do…while`** and the **conditional `?:`**, the **LSP**
navigation/hover/completion/signature/occurrence features (read/write highlight
kinds, doc comments on hover, cross-open-document references/rename), plus
**enums** with **`#[str]`**, **`cast[T](expr)`**, **`sm` state machines**, a
**`macro_rules!`-generated static map** (`std/static_map.hx`), and
**coroutines** (`#[coro]` promises with `yield` / `await` / `terminate`).

For the dated details of any item, see [`changelog.md`](./changelog.md). This
file keeps only what is **next**.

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
| 6 | **Tooling / infrastructure**: **landed** (`cx compdb`, `cx new-feature`, `make fuzz`, `make ci`, `cx build -g` statement `#line`, paired out-of-line destructor + `.c`-only helper prototypes; the shared LSP position index is `src/lsp/features/nav.c`). | Tooling |
| 7 | **Considered extensions (not committed)** — see the section at the end. | Extensions |
| 8 | **Struct-keyed maps** (user-supplied hash/equal pair) and a real **capacity/growth policy** for the container layer; then a `std` overview. | Containers / stdlib |
| 9 | Managed memory pools - Adam Dunkels mmem style | Containers / stdlib |
| 10 | For sm create h and c automatically from just hx file - no cx required, or add sm declaration | Language surface |

## Refinement

### Containers / stdlib

- **Struct-keyed maps + capacity policy.** String keys and `Set` landed
  (`std_strmap.hx`, `std_set.hx` / `std_strset.hx`); remaining are struct keys
  (which need a user hash/equal pair) and a real capacity/growth policy.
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

- **Landed 2026-11-10.** Compile database (`cx compdb`), fuzzing (`make fuzz` /
  `tests/fuzz/`), `#line` polish (`cx build -g`), a CI target (`make ci`), the
  `cx new-feature` scaffolder, and the paired `.hx`/`.cx` out-of-line destructor
  + `.c`-only helper prototypes. See [`changelog.md`](./changelog.md) and
  [`technical.md`](./technical.md) §3/§7.
- `#line` for declarations that came from an *import* (they map to the importing
  file today), and a body-less *constructor* declaration (`Counter(int);` — the
  `(` collides with a function-pointer member; see `technical.md` §7).
- LSP naming: the shared position index is
  [`src/lsp/features/nav.c`](../src/lsp/features/nav.c) (`cx_lsp_word_at`,
  `cx_lsp_node_at`, `cx_lsp_scope_at`, `cx_lsp_dot_at`, …) — the roadmap's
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
- **Codebase refactor** — landed 2026-11-10 (split by feature and by concern:
  `src/features/`, the `c_emitter`/`symbols`/`macro` splits, per-feature grammar
  hooks, `tests/run_one.sh`). See [`changelog.md`](./changelog.md).


### Landed extensions — remaining follow-ups

These shipped (see [`language.md`](./language.md) §16–§18 and
[`changelog.md`](./changelog.md)); only the follow-ups remain:

- **Static map** (`std/static_map.hx`) — add index access over the used slots
  and an optional built-in length/full check. (Struct-keyed *dynamic* maps still
  need the user-supplied hash/equal pair from ordered item 8.)
- **`cast[T](expr)`** — an optional second parameter carrying a compile-time
  check (e.g. a `sizeof` assertion).
- **`sm` state machines** — real hierarchical/parallel semantics (currently
  flattened), per-state entry/exit hooks, and the planned trait interfaces for
  transitions. `#[str]` on an enum is complete.
- **Coroutines** — see the section below.

### Coroutines — landed 2026-11-12 (follow-ups only)

`#[coro]` (`yield` / `await` / `terminate`) shipped. Surface and lowering:
[`language.md`](./language.md) §18; session: [`changelog.md`](./changelog.md);
runnable example: `tests/example_coro/`; golden test: `tests/golden/coro.cx`.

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

**Remaining follow-ups.**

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
