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

- **Globals inside a `namespace` are not mangled** — `namespace a { int x; }`
  emits `int x;` (a file-scope declaration keeps its bare C name, `language.md`
  §4), so two namespaces cannot both declare `x`. Mangling needs an
  identifier→global resolution in sema: a local of the same name must shadow the
  global, so it cannot be done by bare-name lookup at emit time.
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

Resolved in session 2026-11-26 — the four bugs that were listed here, each now
a golden test: the file-scope-declaration crash
(`tests/golden/global_var.cx`), diamond imports
(`tests/golden/import_diamond/`), diagnostics naming the wrong file/line/token
(`tests/golden/import_diagnostic/`, `tests/golden/multiline_expr.cx`) and the
exit-status contract (the `cli failure contract` step in `tests/run.sh`). The
tooling item below is resolved too: `cx features --json` and `cx check` ship the
grammar-derived capability document (`src/caps/`, `tests/caps/check.sh`).

- **Undocumented limits: every rejected C construct is learned by trial and
  error.** *(The description below is the state at transcription time;
  2026-11-26 added the negative table — see the Done note at the end of this
  item.)* [`language.md`](./language.md) is written as "what Cx adds"; what it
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
  *Done 2026-11-26:* the executable list is `cx features --json`, the human
  negative table is [`language.md`](./language.md) §14, and `for (…; i++)` is
  confirmed supported (`statements.for_postfix_incr`), so only the
  prototype-in-`.cx` claim is left to isolate.
- **Feature ids for the remaining rejections.** `cx features --json` lists
  thirteen unsupported constructs, and seven of them name their id in the
  diagnostic.
  Still a plain `syntax error, unexpected …`:
  `declarations.void_param_list` (`f(void)`),
  `declarations.anonymous_struct_typedef`,
  `declarations.storage_class` (`static`/`extern`/`inline`),
  `expressions.comma`, `statements.declaration_in_for_init`, and — the session's
  most expensive gap — `declarations.c_typedef_from_include`, a type that comes
  from an `#include`d header (`uint8_t`, `size_t`), which needs an
  unknown-identifier-in-type-position heuristic or a keyword token.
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
