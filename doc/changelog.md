# Cx — Changelog

Session log. Append a dated entry per session with the headline changes.
(Moved here from `technical.md` §9.)

### Session 2026-11-06 (initial)

* Evaluated approaches; chose **Flex/Bison transpiler**; wrote the initial
  decision notes (later folded into `readme.md` and `technical.md`).
* Scaffolded the project: headers, arena/AST, diag, buf, sema (symbols/scope/
  raii), codegen (mangle/line_map/c_emitter), LSP skeleton, CLI, Makefile,
  examples, golden tests.
* Fixed build/test issues: missing `%type` for `struct_member`; `yylex`/`yyerror`
  prototypes (`yyerror` takes `YYLTYPE *` first); empty-block shift/reduce;
  required `;` after structs; deterministic line/column tracking.
* Added `integration.md`.
* LSP: dependency-free JSON parser/serializer; real JSON-RPC dispatch;
  `publishDiagnostics` on open/change/close (runs parser+sema).
* Neovim: LSP config in `init.lua`; `syntax/cx.vim` + `ftdetect/cx.vim`.
* Language: nested namespaces (`namespace a::b`); destructor name == struct
  enforced; **C++-style constructors**; **nested structs**; **member ctor/dtor
  calls**; **preprocessor passthrough**; **control flow** (`if`/`else`/`while`/
  `for`/`break`/`continue`); **operators** (comparison/logical/bitwise,
  `++`/`--`, compound assignment); **pointers, `->`, `[]`, `&`/`*`** via the
  type-name lexer hack.
* Emission reordered to four passes (structs → protos → helpers → bodies) to
  enable struct-by-value returns and member ctor calls.
* klib (`submodules/klib`): added `klib_bridge.{c,h}` + `list.cx`/`map.cx`
  wrappers and `required-features.md`.
* Roadmap item 1: **casts `(T)expr`** and **`sizeof`** (`CAST`/`SIZEOF` nodes;
  `casts.cx` test).
* Roadmap item 2: **`switch`/`case`/`default`**, **`goto`** and labels
  (`SWITCH`/`CASE`/`DEFAULT`/`LABEL`/`GOTO` nodes; `switch.cx` test).
* Roadmap item 3: **function pointers** — `T (*name)(params)` declarator
  (`declarator`/`fp_param` rules, `emit_decl`, `is_funcptr`); bare function
  identifiers emit their mangled name (`funcptr.cx` test).
* Roadmap item 4: **`auto`** type inference (`infer_auto` sema pass; `auto.cx`
  test).
* Roadmap item 5 (partial): **multi-word types** (`type TYPE_NAME`, `const`/
  `volatile`) and **`typedef`** (registered in the lexer type set; emitted in
  phase 1). `types.cx` test.
* **Multiple declarators** (`int a, b = 2;`): a declaration now holds a list of
  declarators (`one_decl_list`); codegen emits one line per declarator and sema
  iterates. `multi.cx` test.
* **Declaration-only headers**: `cx build foo.hx -o foo.h` (`cx_emit_h`, phases
  1–2 + include guard); destructors switched to external linkage so headers can
  declare them. `header.hx` test (`run.sh` now `-fsyntax-only`-checks `.hx`
  output).
* **LSP features**: `textDocument/documentSymbol`, `definition`, and `hover`
  (`features/nav.c` position→node + range helpers; `symbols.c`/`definition.c`/
  `hover.c`). The server dispatch handles them as requests.
* **Cx-to-Cx imports**: `import "mod.hx";` — nested parse (`parse_source`)
  sharing the type set, declaration merge in sema, and `#include "mod.h"` in the
  output. `run.sh` now transpiles headers first and compiles with `-I$tmp`.
  `imports.cx` + `imported.hx` test.
* **LSP completion**: `textDocument/completion` (symbol table + keywords,
  prefix-filtered; `completionProvider` advertised). `features/completion.c`,
  `cx_lsp_prefix_at`.
* **Planning**: added [`macro-rules.md`](./macro-rules.md) (Rust-style
  `macro_rules!` design) and linked it from the roadmap; set direction to
  C-interop (`raw { … }` + macro-invocation passthrough) + `macro_rules!`, with
  klib as the container backend.
* **LSP robustness**: imports resolve from `file://` URIs (and store the target
  as a URI); `definition`/`hover` resolve the **word under the cursor** (so type
  references work); each symbol records its source file, so `definition` jumps
  into imported files; `textDocument/declaration` is handled like `definition`
  and `declarationProvider` is advertised. (Neovim side: `gd` was not bound to
  LSP definition in the user config — added.)
* Tests added: `nested.cx`, `ctor.cx`, `nested_struct.cx`, `control.cx`,
  `operators.cx`, `prelude.cx`, `pointers.cx`, `casts.cx`, `switch.cx`,
  `funcptr.cx`, `auto.cx`, `types.cx`, `multi.cx`, `header.hx`.

### Session 2026-11-06 (C interop + static traits)

* **Roadmap 1 — C interop.** `raw { … }` verbatim C passthrough (file scope,
  struct member, statement) via a Flex `RAW` start condition capturing balanced
  braces; `NAME!( … );` C macro-invocation passthrough via a `MACRO` start
  condition capturing balanced parens, allowed at file/statement position.
  `#include`/`#define` passthrough already existed.
* **Roadmap 4 — static traits.** `trait T { <ret> m(self, …); … };` plus an
  `implements T { … }` block inside a struct. Lowers to one `struct T__vtable`
  per trait, a `static const` per-type table, and one pointer field per trait
  (field name = trait name). Sema checks conformance (method presence +
  signature; `self` receiver ignored). The pointer is installed by the ctor or,
  for `T v;`, by a statement after the declaration (globals via a designated
  initializer).
* Emitter gained **phase 0** (preamble: trait vtable types, `raw` blocks, macro
  invocations) and impl-method/vtable emission in phases 2–3; headers emit
  phases 0–2 (static impls are `.c`-only).
* AST: `CX_NODE_RAW`, `CX_NODE_MACRO`, `CX_NODE_TRAIT`, `CX_NODE_TRAIT_METHOD`,
  `CX_NODE_IMPLEMENTS`, `CX_NODE_IMPL_METHOD`; new keywords `trait`,
  `implements`, `self`; `CxParseCtx` gained capture buffers; `cx_buf_clear`.
* Tests: `raw.cx`, `traits.cx`.
* Not yet: expression-position macro invocation / a postfix call syntax (needed
  to call through a trait table without a function-pointer local); attributes
  `#[…]`; `macro_rules!`/`macro!`.

### Session 2026-11-06 (attributes)

* **Attributes `#[name]` / `#[name(args)]`** before external declarations and
  struct members. Honoured: `#[inline]`/`#[noreturn]` (leading specifiers);
  `#[export("c_name")]` (emitted *and* called under the plain C name, no
  mangling); `#[cleanup(fn)]` on a struct (locals get
  `__attribute__((cleanup(fn)))` — RAII without `~Type()`); `#[test]` (Cx-only).
  Everything else passes through as `__attribute__((…))` (`#[packed]`,
  `#[repr(packed)]`, `#[aligned(n)]`, `#[deprecated]`, `#[unused]`, …); unknown
  names become `__attribute__((name))`.
* Lexer: new `ATTR` start condition captures the attribute body; the
  preprocessor-line rule now excludes `#[` so attributes aren't swallowed.
* AST: `CX_NODE_ATTR` + a `CxVec attrs` on `CxNode`. Sema records `export_name`
  and `cleanup_fn` on symbols, and `cx_raii_dtor_name` prefers `#[cleanup]`.
  Emitter gained `emit_attr_leading`/`emit_attr_trailing` and `fn_c_name`; LSP
  hover shows the attributes. `cx dump` prints them.
* Tests: `attributes.cx`. Also fixed a pre-existing `-Wdiscarded-qualifiers`
  warning in `emit_struct_pass`.
* `#[ctor]` / `#[dtor]` raise an error — ctor/dtor declaration keeps `Type(args)`
  / `~Type()`.
* Not yet: attributes on statements.

### Session 2026-11-06 (`macro_rules!`)

* **Roadmap 1 — `macro_rules!`.** Added a token-level pre-parse expander
  (`include/cx/macro.h`, `src/macro.c`): tokenises into a token tree, collects
  and removes `macro_rules!` definitions, matches invocations, applies `##`
  concatenation, unrolls `$( … )*` / `$( … )+` repetitions with optional single
  separators, and substitutes fragments (`ident`, `ty`, `expr`, `stmt`, `tt`,
  `lit`, `path`, `field`). Expansion is iterative (nested invocations) and runs
  before `cx_parse` / `cx_import`, so generated types register in the lexer type
  set and generated functions in the symbol table.
* **Expression-position invocation** works because the expansion is textual; the
  result is re-parsed like ordinary Cx. Unknown `NAME!( … )` invocations are left
  alone, preserving C-macro passthrough.
* Item-position invocations own a trailing `;` (the expansion supplies complete
  declarations); expression-position invocations keep theirs.
* `cx expand <file>` prints the expanded source. `raw { … }`, preprocessor lines
  and `#[…]` attributes are opaque to the expander (passed through verbatim).
* Tests: `tests/golden/macro_rules.cx` (generated struct + function, `##`,
  repetition, expression position, nested macro invocation),
  `tests/golden/traits_make_total.cx` (`make_total!(total, Row)` generates the
  `total(Row)` function against the static vtable), and
  `tests/golden/traits_macro.cx` (`total!(r)` is an expression macro over a
  generic `iterable_total(void *, len, at)` helper). The two trait examples
  show the generated-function and expression-macro forms side by side.
* **Trait requirements in macros.** A rule may carry an optional `requires`
  clause between its pattern and `=>`, binding traits to metavariables:
  `($x:expr) requires $x: Iterable => { … }` or
  `requires $k: Hashable + Equatable, $v: Clone`. The clause is parsed,
  validated (the metavariable must exist in the pattern) and recorded on the
  rule; conformance checking is deferred. Trait members are reachable in the
  body through the field named after the trait. Test:
  `tests/golden/macro_requires.cx` (two traits, `requires $x: A + B`); the two
  trait tests also use the clause.
* Not yet: checked `requires` conformance; hygiene; LSP symbols/hover for macro
  definitions; richer fragment capture (current `expr`/`ty` are greedy to the
  next `,`/`;`).
* **Roadmap:** syntax/recording of traits-in-macros is done (moved to the Done
  list). Remaining order: (1) klib-backed containers; (2) **checked `requires`**
  after containers (deferred conformance check, so it targets real container
  requirements and associated types); (3) paired `.hx`/`.cx`.
* **Docs:** moved the roadmap and the generics/macros design note out of
  `technical.md` §8 into [`roadmap.md`](./roadmap.md); §8 is now a pointer.
* **Containers (start):** added `tests/golden/klib_list.cx`, a macro-defined
  `IntList` over klib's `klist.h`. The macro emits `KLIST_INIT!` (C passthrough)
  and wrappers around `kl_init_<Name>` / `kl_pushp_<Name>` / `kl_shift_<Name>` /
  `kl_destroy_<Name>`; the wrapper stores the list as `void *` because Cx cannot
  spell `klist_t(<Name>)`. `tests/run.sh` adds `-Isubmodules/klib`.
* **Associated calls**: added `Type::func(args)` in expression position (lowered
  to a function named `Type__func`), so container entry points read as
  `IntList::new()`, `IntList::push(&l, 10)`, etc. `.`-method calls still need
  receiver-type tracking; `::` with an explicit receiver is the current form.
  Tests: `tests/golden/assoc.cx` (plain `Point::new`/`Point::get`) and
  `tests/golden/klib_list.cx` (container API).
* **Macro method spelling:** a transcription may write `$name::method`; the
  expander rewrites it to the internal `Name__method` name, so macros no longer
  spell `##__`. `klib_list.cx` now declares `$name::new` / `::push` / `::pop` /
  `::size` / `::free`.
* **LSP macro origins (partial):** `CxMacroMap` on the TU records generated-name
  → macro-definition spans (for `$name::method`, generated `$name(params) { … }`
  functions and `struct $name`). `definition` is wired to prefer that origin, but
  **jump-to-definition for the macro-generated `IntList` methods in
  `klib_list.cx` is still broken** and remains an open LSP issue (see
  `roadmap.md`).

### Session 2026-11-07 (checked `requires` + klib containers)

* **Roadmap 2 — checked `requires`.** The macro expander now records, for each
  invocation, the concrete type every `requires`-constrained metavariable was
  bound to (`CxMacroReq` in `CxMacroMap`, attached to the TU; `src/macro.c`).
  `cx_sema_build` runs `check_macro_requires`: the required trait must exist and,
  when the bound type resolves to a struct, that struct must have a matching
  `implements` block. Built-in/unknown types are skipped (first cut). Positive
  coverage: `traits_make_total.cx` (`make_total!(total, Row)` → `Row: Iterable`).
  Negative: new `tests/golden/macro_requires_fail.fail.cx`; `tests/run.sh` now
  runs `*.fail.cx` and requires `cx build` to fail.
* **Roadmap 1 — klib-backed containers.** Added `tests/golden/klib_map.cx`: a
  macro-defined `IntMap` over khash (`KHASH_MAP_INIT_INT!` passthrough). Because
  khash values live behind a typed `vals` array that Cx cannot spell
  (`khash_t(<Name>)` is not expressible), a per-instantiation C macro
  (`CX_KHASH_MAP_HELPERS`) emits typed accessors over a `void *` handle; the
  wrapper tracks its own count. API: `IntMap::new` / `::put` / `::get` / `::has`
  / `::del` / `::size` / `::free`. Added `tests/golden/klib_bag.cx`, an
  element-typed container over `klist.h`
  (`define_bag!($name, $t) requires $t: Drop`) that stores `$t *` in `void *`
  slots, so the concrete element type appears only in Cx-generated code — this
  exercises a checked `requires` bound on a struct element type.
* **LSP jump-to-definition fix.** An initializer's declarator node now carries
  the whole `name = init` span (`SETSPAN` in the grammar), so
  `cx_lsp_node_at` can descend into the initializer; the identifier under the
  cursor resolves to the `Type__method` call node and is looked up in the macro
  origin map. Jump-to-definition for `IntList::new`/`::push`/… now lands in
  `macro_rules! define_list`.
* **Not yet:** a container free/RAII policy that calls the trait on teardown
  (`klib_bag.cx` checks the `Drop` bound but does not call `drop` from `free`);
  primitive element/key bounds (built-ins can't implement a trait, so the
  checker skips them); `.`-method calls (receiver local types are not in the
  symbol table); namespaced types in a `requires` fragment are not resolved (the
  recorder joins `::` with spaces, so only a bare type name is checked).

### Session 2026-11-07 (LSP: `gd`/hover/completion for macro containers)

* **`gd` on `Type::method`.** Added `cx_lsp_scope_at` (`features/nav.c`): it
  splits a `Qualifier::member` pair around the cursor, so both `gd` and hover can
  form `Type__method` and look it up. In `klib_map.cx`, `gd` on `new` in
  `IntMap::new()` now jumps to the `new` token in `macro_rules! define_int_map`
  (the `$name::method` origin is recorded at the method token; previously the
  `$name`).
* **`gd` on a macro invocation.** `CxMacroMap` gained `CxMacroInvoke`
  (`site` → `def`); the expander records every `macro_rules!` invocation.
  `cx_macro_map_find_invocation` resolves the cursor to its definition, so `gd`
  on `define_int_map!` jumps to `macro_rules! define_int_map`.
* **`cx_lsp_node_at` fix.** `search` no longer early-returns on a parent span
  that misses the position (it walks the tree and matches on each node's own
  span); the TU/declarator spans could hide a matching descendant.
* **Hover (`K`).** Resolves the `Type::method` pair and renders the full
  signature with parameters (`ret Type::method(params)`), and shows macro-
  generated `A__B` names as `A::B`.
* **Completion.** After `Type::`, offers the generated members as
  `Type::method` (label) with `insertText` = the bare member; the general list
  also shows macro-generated `A__B` names as `A::B` (no more `IntMap__new`).
* **Not yet:** `.`/`->` member completion and `Type::` signature help; hover
  does not show the macro's doc comment; `gd` on a local variable is not tracked.

### Session 2026-11-07 (`requires` on function metavariables)

* **`requires` on a function.** An `ident`/`path` constraint that names no struct
  is now checked against the trait's methods: `requires $a: A` requires the
  function `a` to be one of `A`'s required methods. `CxMacroReq` gained the
  metavariable's `frag`; `check_macro_requires` routes struct bindings to the
  `implements` check and function bindings to the method check. New negative
  test `tests/golden/macro_requires_method_fail.fail.cx`; `run.sh` accepts either
  diagnosis.

### Session 2026-11-07 (`Trait::member` references + LSP)

* **`$x:method` fragment / `Trait::member`.** New metavariable fragment matching
  a qualified method reference (`A::a`). In a transcription it expands to the
  vtable access `Trait->member` (`($x).$a` → `($x).A->a`), and the trait/member
  pair is checked (`a` must be a method of `A`). `tests/golden/macro_requires.cx`
  now has `both_total!($x, A::a, B::b)` (called from `require_both!`); the
  functions no longer need a `requires` clause — the qualification is the
  requirement.
* **LSP for `Trait::method`.** `cx_sema_find_trait_method` resolves a
  `Trait::method` pair to the trait's method node; `definition` jumps to it and
  hover shows the method signature, preceded by the `//` doc comment above its
  declaration (`cx_lsp_doc_above`).

### Session 2026-11-07 (docs reorganisation)

* Moved all docs except `readme.md` into `doc/`; the session log moved here from
  `technical.md`. Added a root `readme.md` with an architecture diagram pointing
  at `doc/`, and split the original approach decision into a separate note
  (later folded into `readme.md` / `technical.md`).
* Removed the hand-written klib bridge example (`examples/klib/`); the
  macro-based container examples in `tests/golden/klib_*.cx` supersede it.

### Session 2026-11-08 (paired `.hx`/`.cx` + `auto` return types)

* **Roadmap item 2 — paired `.hx`/`.cx` model.** A `.cx` built by the CLI now
  detects a sibling `.hx` (`sibling_hx`/`replace_ext`/`file_exists` in
  `src/cli/main.c`) and records the generated header's include name on the
  translation unit (`CxNode.paired_header`). `cx_emit_c` then prefixes the
  output with `#include "foo.h"` and skips phases 0–1 (preamble/trait vtable
  types, typedefs, struct definitions) while still emitting phase 2 (prototypes,
  including the `.cx`'s own helpers — a duplicate prototype is legal C) and
  phases 3–4 (impl methods/tables, ctor/dtor helpers, function bodies, globals).
  The 1:1 basename mapping is `foo.cx` ⇄ `foo.hx` ⇄ `foo.h`/`foo.c`; a `.cx`
  without a sibling `.hx` emits the full translation unit as before.
* **Roadmap item 3 — `auto` return types.** `infer_auto` (sema) now also
  handles an `auto` **function return type**: it infers from the first
  `return expr;` in the body and rewrites the function's symbol, so callers
  (including `auto` at the call site) see the resolved type. `infer_type` was
  widened to resolve function parameters (looked up in the AST, since they are
  not in the symbol table), binary comparison/logical operands (`int`), and the
  left operand of a binary arithmetic/bitwise expression. The element-creation
  half of the item (`auto x = …`) already worked.
* Tests: `tests/golden/paired.hx` + `tests/golden/paired.cx` (namespace + trait +
  ctor/dtor + a vtable call) and `tests/golden/auto_return.cx` (`auto` return
  from a call, a literal, a parameter expression, and a comparison).
* Docs: `technical.md` §4/§5/§7 and `roadmap.md` (both items moved to Done).

### Session 2026-11-08 (receiver types → `.`-method calls)

* **Roadmap — `.`/`->` method calls.** Added `expr '.' IDENT '(' arg_list ')'`
  and `expr ARROW IDENT '(' arg_list ')'` to the grammar, building a
  `CX_NODE_EXPR_CALL` that carries the receiver in `lhs` and the `.`/`->` spelling
  in `type` (the `(` after a member is what tells a call from the existing field
  access; there is no `expr '(' …` rule, so no conflict).
* **Sema.** New `resolve_receivers` pass (`src/sema/symbols.c`) with a flat
  per-function scope (`Scope`: parameters plus locals as encountered, with a
  global fallback). For `recv.method(args)` whose receiver has a known struct
  type it emits the associated call `Type__method(&recv, args)`; a pointer
  receiver is passed through (`p->m(x)` → `Type__m(p, x)`). An unresolved
  receiver is left as written.
* **`auto` interplay.** `infer_auto` gained a `report` flag and now runs twice:
  a silent pass first (so an `auto` local gets a concrete type and can be a
  receiver), then `resolve_receivers`, then a reporting pass (so
  `auto x = l.pop();` infers once the method call is lowered) — no duplicate
  diagnostics.
* **Emitter.** `emit_expr`'s `CX_NODE_EXPR_CALL` branch emits an unresolved
  method call (`lhs` set) back as `recv.method(args)`, so a call through a C
  function-pointer field keeps working.
* Test: `tests/golden/method.cx` (`.`-method, `auto` receiver, `->`-method
  through a pointer, associated `::` calls side by side).
* Docs: `technical.md` §4/§6/§7 and `roadmap.md` (item moved to Done; the
  remaining work is the LSP tooling it unlocks).

### Session 2026-11-08 (receiver-type LSP tooling)

* **Dot-completion.** After `recv.`/`recv->`, `textDocument/completion` offers
  the receiver type's methods (functions named `Type__member`) as bare member
  names. New `cx_sema_receiver_type` (sema) types the receiver from the enclosing
  function's locals/parameters (else a global); new `cx_lsp_dot_at` (`nav.c`)
  splits a `recv.member` access around the cursor, and `cx_lsp_base_type` strips
  pointer decoration. If the receiver cannot be typed, the general list is
  offered instead.
* **Hover.** `recv.method` resolves (via the receiver type) to `Type__method` and
  renders its signature; hovering a local/parameter now shows `<type> <name>`.
* **Go-to-definition.** `recv.method` jumps to `Type__method`'s declaration,
  preferring the macro origin (so `gd` on `l.push` in a klib container lands in
  the `macro_rules!` body).
* **Server.** `>` added to the completion `triggerCharacters` (for `->`).
* No new golden tests (the LSP has no automated harness); the behavior is
  documented in `technical.md` §3 and exercised manually.

### Session 2026-11-08 (LSP signature help)

* **`textDocument/signatureHelp`.** New `src/lsp/features/signature.c`
  (`cx_lsp_signature_help`). `cx_lsp_call_open_at` (`nav.c`) finds the `(` that
  opens the argument list around the cursor (a forward scan keeps a stack of open
  parens, skipping strings and comments) and the 0-based argument index
  (top-level commas). The callee is then resolved at the `(` via
  `cx_lsp_scope_at` (`Type::method`), `cx_lsp_dot_at` (`recv.method`), or
  `cx_lsp_prefix_at` (a plain `f`), and the resulting `Type__method` function's
  parameter list is rendered. A `.`-method's hidden receiver is dropped so the
  `activeParameter` maps to the arguments the user typed.
* **Server.** Advertised `signatureHelpProvider` with trigger characters `(`/`,`
  and dispatched `textDocument/signatureHelp` (`handle_query` kind 4).

### Session 2026-11-08 (`list.push()` example + dot-completion on incomplete code)

* **Example.** Added `tests/golden/example.cx`: a klib-backed `IntList` filled
  element by element with the `.`-method spelling
  (`list.push(1); … list.size(); list.free();`), i.e. `list.push(…)` lowers to
  `IntList__push(&list, …)`.
* **LSP dot-completion fix.** While typing `list.` the document is an incomplete
  expression, so the enclosing function fails to reduce and the local's
  declaration is absent from the AST — `list.` therefore fell back to the general
  list (showing `IntList::push`, not `push`). New `cx_lsp_receiver_base`
  (`nav.c`): it uses `cx_sema_receiver_type` (locals/params, else a global) and,
  on failure, reparses a copy of the document with the cursor's line completed by
  `__cx;` (everything before the cursor is preserved), recovering `list`'s
  declared type. `completion`, `hover`, `definition`, and `signatureHelp` now go
  through it, so `push`/`pop`/`size`/… are offered right after `list.`.
* Docs: `technical.md` §3 (resolution + caveats).

### Session 2026-11-08 (`method_with_macro.cx`)

* Added `tests/golden/method_with_macro.cx`: the same "fill a container with
  `.push()`" example, but the container is macro-defined
  (`define_vec!($name, $t) requires $t: Drop`) and its element type is
  constrained by an **interface** (the `Drop` trait). `Box implements Drop`;
  `BoxVec vec` is filled with `vec.push(&a)` / `vec.push(&b)` (each lowering to
  `BoxVec__push(&vec, &item)`), sized with `vec.size()`, and freed with
  `vec.free()`; the interface method is reached through the installed vtable
  (`a.Drop->drop`). Exercises the macro + trait + `.`-method paths together.

### Session 2026-11-08 (struct-field completion)

* **LSP struct-member completion.** After `recv.`/`recv->`, `textDocument/
  completion` now also offers the receiver struct's **fields** and its **trait
  vtable pointers** (read straight from the struct declaration's AST, so no
  symbol-table change was needed) — e.g. after `a.` where `a` is a `Box`, `v`
  and `Drop` are offered. Previously only macro-generated `Type__member`
  functions appeared (`vec.push`), so a plain struct showed nothing.
* Also: `recv.Trait->` now offers the trait's required methods (e.g.
  `a.Drop->drop`), and dot-methods are filtered to **instance** methods (the
  first parameter must be the receiver type), so a static `Type__new()` no longer
  appears after `recv.`.
* Docs: `technical.md` §3, `roadmap.md` (tooling + LSP backlog).

### Session 2026-11-08 (field hover + definition)

* **LSP member hover/definition.** Complementing field completion, `hover` and
  `definition` now handle a struct member access `recv.field`:
  * hover shows `<type> <field>`; a trait vtable pointer shows
    ``trait `T` (vtable pointer on `S`)``; `recv.Trait->method` shows the trait
    method signature;
  * `gd` jumps to a field's declarator, to the trait declaration (for a vtable
    pointer), or to the trait method declaration (with a preceding `//` doc
    comment).
  Fields are read from the struct's AST declaration (the same source the
  completion uses), so no symbol-table change was needed.

### Session 2026-11-08 (`self` as a receiver)

* **`self` in method bodies.** `resolve_receivers` (`src/sema/symbols.c`) now
  walks a struct's constructor/destructor/`implements` method bodies with `self`
  bound to the enclosing struct as a pointer (`<Struct> *`), so `self.method(x)`
  lowers to `Type__method(self, x)` (the pointer is passed through, not `&self`).
  Struct fields are no longer pushed into the local scope (only method bodies are
  walked). `cx_sema_receiver_type` likewise types `self` — via a new
  `enclosing_struct_for_self` — so the LSP's completion / hover / `gd` work after
  `self.`/`self->` in those bodies too.
* Test: `tests/golden/self_receiver.cx` (`show(self)` calls `self.get()` /
  `self.set(...)`, which lower to `Counter__get(self)` / `Counter__set(self, …)`).
* Docs: `technical.md` §3/§4/§6/§7, `roadmap.md`.

### Session 2026-11-08 (block-scoped receivers)

* **Transpiler.** `resolve_receivers` gained a `CX_NODE_BLOCK` case (save/restore
  the scope length around a block's statements), so a local declared in an inner
  block shadows an outer one and is popped at the block's `}`. Previously the
  environment was flat per function, so an inner declaration leaked past its
  block and could mis-resolve a later `x.m()`.
* **LSP.** `cx_sema_receiver_type` now walks the enclosing body with block scope:
  new `collect_visible` accumulates the bindings visible at the cursor (skipping
  statements that start after it, popping per block), and the lookup prefers the
  innermost/most-recent binding (params first, then locals). It also gained an
  `arena` parameter (for the scratch scope) and now finds the enclosing body
  owner via `innermost_body_owner` (function **or** constructor/destructor/
  `implements` method), so locals inside method bodies resolve too.
* Test: `tests/golden/block_scope.cx` (an inner `B x` shadows an outer `A x`;
  `x.m()` resolves to `B__m` inside the block and back to `A__m` after it).
* Docs: `technical.md` §3/§4/§6/§7, `roadmap.md`.

### Session 2026-11-08 (container element teardown)

* **List/bag RAII.** `define_bag!` (`klib_bag.cx`) and `define_vec!`
  (`method_with_macro.cx`) now give their `free` an element-teardown policy: it
  pops each stored `$t *` with `kl_shift_<Name>` and invokes `drop` through the
  installed vtable (`void (*dropfn)(void *) = p->Drop->drop; dropfn(p);`) before
  destroying the list. No C helper was needed — a `void *` converts implicitly to
  the generated `kl_<Name>_t *`.
* **Map RAII.** New `tests/golden/klib_map_drop.cx`: `define_obj_map!` stores
  `void *` values (so the `KHASH_MAP_INIT_INT` passthrough never names a Cx
  struct), with a per-instantiation C helper (`CX_KHASH_PTR_HELPERS`) providing a
  typed `put` and a `kh_foreach_value` iterator; `free` drops every stored value
  through its interface, then destroys the table.
* Docs: `roadmap.md` (container item, refinement, suggested order).

### Session 2026-11-08 (container variants: string map + set)

* **`StrMap`** (`tests/golden/klib_strmap.cx`): a string-keyed khash map
  (`KHASH_MAP_INIT_STR`) from `const char *` to `int`. Keys are not copied by
  klib, so the caller keeps them alive (string literals). A per-instantiation C
  helper (`CX_KHASH_STRMAP_HELPERS`) provides `put`/`get`/`has`/`del` over the
  `void *` handle; the Cx wrapper adds `size`/`free` and uses the `.`-method
  spelling (`m.put("alpha", 1)`).
* **`IntSet`** (`tests/golden/klib_set.cx`): an int khash set
  (`KHASH_SET_INIT_INT`) with `add`/`has`/`del`/`size`/`free`
  (`CX_KHASH_SET_HELPERS`); `add` returns whether the element was new.
* Both follow the existing `klib_map.cx` pattern (per-instantiation C helper +
  `void *` handle, since Cx cannot spell `khash_t(<Name>)`).
* Docs: `roadmap.md` (container Done list, suggested order). Remaining: a real
  capacity/growth policy, struct-keyed maps (user hash/equal), and the
  user-facing `std` module (blocked on macro definitions crossing `import`).

### Session 2026-11-08 (macros across `import` boundaries)

* **Feature.** `cx_macro_expand` (`src/macro.c`) now collects `macro_rules!`
  definitions from the files a source `import`s — recursively and cycle-bounded
  (`depth > 16`) — into its expander table **before** expanding the source, so a
  `.hx` can export a macro to its importer. The importer's own definitions are
  collected by the normal pass, so they take precedence over imported ones of the
  same name.
* New helpers in `macro.c`: `collect_imports_from` (tokenize, `scan_defs`,
  recurse), `find_imports` (a recursive token scan for `import "…"`),
  `str_unquote`, `resolve_rel` (path relative to a file path or `file://` URI)
  and `read_file`. A missing/unreadable import is skipped silently.
* Test: `tests/golden/macro_lib.hx` (the macro) + `macro_import.cx`
  (`import "macro_lib.hx";` then `define_pair!(IntPair, int)` and use of the
  generated struct/function).
* Docs: `technical.md` §4/§7, `roadmap.md`, `integration.md`. This unblocks a
  user-facing `std` module.

### Session 2026-11-08 (std container modules)

* **Modules.** Added `tests/golden/std_list.hx` (`define_list!`) and
  `tests/golden/std_map.hx` (`define_int_map!`) — the container macros packaged
  as reusable module files now that macros cross `import` boundaries. Each module
  carries the C context it needs (`#include "klist.h"` / `#include "khash.h"`,
  the `cx_nofree` pool callback, and the `CX_KHASH_MAP_HELPERS` accessors) in its
  generated header, so an importer needs nothing extra.
* **Example.** New `tests/golden/std_demo.cx` (existing examples left untouched):
  ```
  import "std_list.hx";
  import "std_map.hx";
  define_list!(IntList, int);
  define_int_map!(IntMap, int);
  ```
  then fills/reads through `.`-methods (`l.push(1)`, `l.pop(0)`, `m.put(1, x)`,
  `m.get(1, 0)`).
* Docs: `roadmap.md` (container item, Done list, suggested order).

### Session 2026-11-08 (std owning containers)

* **Modules.** Added `tests/golden/std_drop.hx` (the `Drop` interface),
  `std_vec.hx` (element-typed `define_vec!`, `requires $t: Drop`, with
  `drop`-on-teardown) and `std_set.hx` (`define_int_set!`), joining
  `std_list.hx`/`std_map.hx`. Each module carries its own C context in the
  generated header.
* **Example.** New `tests/golden/std_owned_demo.cx` (existing examples left
  untouched): imports `std_drop.hx`/`std_vec.hx`/`std_set.hx`, declares a `Box`
  that `implements Drop`, `define_vec!(BoxVec, Box)` + `define_int_set!(IntSet)`,
  and exercises `vec.push(&x)` / `vec.free()` (dropping the elements through the
  interface) and `s.add(1)` / `s.has(2)` / `s.free()`.
* Docs: `roadmap.md`.

### Session 2026-11-08 (std string containers)

* **Modules.** Added `tests/golden/std_strmap.hx` (`define_str_map!`,
  `KHASH_MAP_INIT_STR`, `const char *` keys → `$v`) and
  `tests/golden/std_strset.hx` (`define_str_set!`, `KHASH_SET_INIT_STR`), with
  their own accessor helpers (`CX_KHASH_STRMAP_HELPERS` /
  `CX_KHASH_STRSET_HELPERS`) over the `void *` handle.
* **Example.** New `tests/golden/std_str_demo.cx` (existing examples untouched):
  imports both modules, `define_str_map!(NameMap, int)` +
  `define_str_set!(NameSet)`, and exercises `m.put("alpha", 1)`,
  `m.get("alpha", 0)`, `m.has`/`m.del`/`m.size`/`m.free` and
  `s.add("x")` / `s.has("y")` / `s.free()`.
* Docs: `roadmap.md`.

### Session 2026-11-08 (LSP documentHighlight + references)

* **Feature.** New `src/lsp/features/occurrences.c`: `cx_lsp_document_highlight`
  and `cx_lsp_references` share one scanner that collects whole-word occurrences
  of the identifier under the cursor, skipping `//` / `/* */` comments and
  string/char literals (tracking line/column through them). It is lexical and
  same-file: `documentHighlight` answers `[{range, kind:1}, …]`, `references`
  answers `[{uri, range}, …]`.
* **Server.** Registered `documentHighlightProvider` / `referencesProvider` and
  dispatched `textDocument/documentHighlight` (`handle_query` kind 5) and
  `textDocument/references` (kind 6).
* Docs: `technical.md` §2/§3, `roadmap.md`. Cross-file `references` and `rename`
  remain.

### Session 2026-11-08 (LSP rename + self_receiver fix)

* **Fix.** `tests/golden/self_receiver.cx` declared its two associated functions
  (`Counter__get`/`Counter__set`) *inside* the struct body, which Cx rejects
  (functions are not struct members), so `make test` failed at that file. They
  now live at namespace scope; the test still exercises `self.get()` lowering to
  `Counter__get(self)`.
* **Feature.** `textDocument/rename`. The occurrence scanner was refactored into
  `occurrences_body` (mode 0 = `{range, kind}`, 1 = `{uri, range}`, 2 =
  `{range, newText}`), and `cx_lsp_rename` returns a `WorkspaceEdit` —
  `{"changes": {"<uri>": [ … ]}}` — with one edit per whole-word occurrence of
  the identifier under the cursor (same-file, lexical, like `references`),
  or `null` when the cursor is not on an identifier / there is nothing to rewrite.
* **Server.** Registered `renameProvider` and dispatched `textDocument/rename`
  (`handle_query` kind 7, reading `params.newName`).
* Docs: `technical.md` §3, `roadmap.md`, `integration.md`.

### Session 2026-11-08 (`do…while` + the conditional `?:`)

* **Grammar.** Added the `DO` token with the rule `DO stmt WHILE '(' expr ')' ';'`
  (`CX_NODE_DO`; `body` = the statement, `cond` = the condition) and the rule
  `expr '?' expr ':' expr %prec '?'` (`CX_NODE_EXPR_TERNARY`;
  `cond`/`lhs`/`rhs`), with `%right '?'` declared between assignment and `||`, so
  it is right-associative and binds tighter than `=` (like C).
* **Lexer.** Added the `do` keyword and the `?` punctuation (previously `?` was
  silently dropped by the catch-all rule).
* **Emitter.** `emit_stmt` emits `do { … }` followed by `while (cond);` (a
  single-statement body is wrapped in braces by `emit_branch`); `emit_expr`
  emits `cond ? a : b`. `infer_type` resolves a ternary through its operands (so
  `auto x = a ? b : c;` works).
* **Tests.** `tests/golden/do_while.cx`, `tests/golden/ternary.cx`.
* Docs: `language.md`, `roadmap.md`, `required-features.md`.

### Session 2026-11-08 (roadmap tidy + primitive `requires`)

* **Roadmap.** Moved the completed "klib-backed containers" ordered item into
  the Done list (the container layer is done; the remaining refinements —
  struct-keyed maps, a capacity policy — stay in the Refinement backlog), so
  "Write down cx rules" is now the only ordered item. Refreshed the
  receiver-types/fields prose that had gone stale.
* **`requires` bounds on primitives.** `check_macro_requires`
  (`src/sema/symbols.c`) no longer skips a primitive binding: new
  `is_primitive_type` recognizes a built-in type (`int`, `unsigned int`,
  `const char`, `float *`, …) and the binding is checked against a fixed set of
  built-in capability traits (`Hashable`, `Equatable`, `Comparable`, `Ordered`
  via `primitive_impls_trait`). So `requires $k: Hashable` on `int` passes and
  `requires $k: Drop` on `int` is a conformance error (both were silently
  skipped before). Unknown C types still skip.
* Tests: `tests/golden/primitive_requires.cx` (positive),
  `tests/golden/primitive_requires_fail.fail.cx` (negative).
* Docs: `technical.md` §4/§6, `roadmap.md`.

### Session 2026-11-08 (language reference — the last ordered item)

* **Doc.** New `rules.md` (now [`language.md`](./language.md)): a rule-by-rule summary of the language
  extensions over C, each stated as syntax → lowering, with notes —
  `namespace`, constructors/destructors + RAII (incl. `#[cleanup]`), associated
  calls `Type::method(…)`, receiver methods `recv.method(…)`, static traits
  (`trait`/`implements` + vtable layout), attributes, `import` and the paired
  `.hx`/`.cx` model, `macro_rules!` (fragments, repetition, `requires`, import
  collection), `raw { … }` / the `#…` prelude, the `NAME!(…)` C-macro
  passthrough, `auto`, and `#line` back-mapping — plus a short "not an
  extension / differences" section. It excludes the klib container layer, as
  the ordered item required.
* **Roadmap.** That was the last ordered item, so the `Ordered items` section
  now reads "all complete"; `language.md` is linked from `roadmap.md`,
  `readme.md`, and `technical.md`.

### Session 2026-11-08 (roadmap backlog becomes the new ordered items)

* **Roadmap.** Rebuilt the `## Ordered items` section into the next backlog:
  every leftover proposition from the Refinement themes and the "Considered
  extensions" list is now a flat, prioritised 14-item list — struct-keyed maps +
  capacity policy, chained receivers, trait associated types/constants, macro
  hygiene + non-greedy fragments, cross-file `references`/binding-aware
  `rename`, `for` over containers, infer-trait-from-object, more fragments +
  nested repetitions, macro-definition doc comments/indexing, more trait
  features, LSP polish, language surface, tooling, and the not-committed
  considered extensions. Each entry names its theme for the detail below.
* Folded the old "Suggested order" list into it (the Refinement section now
  points back at **Ordered items**), refreshed the ordering rationale, and
  dropped a stale `Map`/`Set` bullet (string keys and `Set` landed).

### Session 2026-11-08 (documentation cleanup)

* **Removed obsolete docs.** Deleted `plan.md` and `origin.md` (their still-valid
  rationale is folded into `readme.md` and `technical.md` §1) and the
  unlinked `FIX.md` scratchpad (its macro-`gd` issue is now under
  `roadmap.md` *Known issues*).
* **One naming format.** All doc filenames are now lowercase kebab-case:
  `technical.md`, `language.md`, `roadmap.md`, `changelog.md`, `generics.md`,
  `macro-rules.md`, `lsp.md`, `integration.md`, `required-features.md`.
* **One owner per topic.** The full language surface now lives in
  `language.md` (previously split between `RULES.md` and `technical.md` §4);
  `technical.md` keeps codegen/sema/gotchas and links out. `generics.md` is now
  design rationale only; `macro-rules.md` is the single macro reference;
  `lsp.md` owns LSP features and `integration.md` owns editor/build setup.
  `required-features.md` is reduced to the remaining C/klib gaps.
* **Roadmap trimmed.** The dated Done list now lives only in this changelog;
  `roadmap.md` keeps the ordered table, known issues, refinement themes and
  considered extensions.
* **Stale claims fixed.** Removed the false "RAII cleanup suppressed on return
  by value" note, corrected `MACRO_RULES.md`'s "definitions do not cross import"
  status, and documented that traits are exercised in
  `macro_requires.cx`, `traits_macro.cx`, `traits_make_total.cx` and
  `std_vec.hx`.

### Session 2026-11-09 (roadmap items 1, 4–6, 9-partial + macro-`gd` fix)

* **Macro `gd` in imported `.hx` (Known issue).** `CxMacroMap` now records the
  **definition file** for both macro invocations (`CxMacroInvoke.def_file`) and
  generated names (`CxMacroOrigin.file`). The expander threads the defining
  file through `collect_imports_from` → `scan_defs` → `Macro.file` →
  `macro_invoke_add` / `macro_map_add`, and `definition.c` uses it for the
  returned `Location.uri`. `Macro.file` is arena-owned (the import path lives in
  a stack buffer at collection time, so a raw pointer produced garbage URIs).
  `gd` on `define_list!` / `define_int_map!` in an importing `.cx` now jumps
  into `std_list.hx` / `std_map.hx`.
* **Chained and computed receivers (roadmap item 1).** `src/sema/symbols.c`
  gained `expr_type` (identifiers, calls, method-call return types,
  field/arrow members, subscripts, parens, casts, binary/ternary) and
  `resolve_receivers` now resolves the receiver **first**, so `a.b().c()`,
  `make().m()` and `arr[i].m()` lower to the associated calls.
* **Local receiver type in the LSP.** `cx_sema_receiver_type` now walks the
  enclosing body's top-level statements individually instead of passing the body
  block to `collect_visible`, which popped the body's own locals on exit. As a
  result `.`-completion / hover / `gd` resolve **locals** again (e.g. `out.`
  offers `get` rather than the general list showing `Outer__get`).
* **Computed-receiver completion.** `cx_lsp_computed_receiver_base` reparses a
  repaired copy (`recv.__cx_comp();`) and types the receiver expression via the
  new `cx_sema_expr_type` (a wrapper over the sema `expr_type`), so
  `out.get().` offers `value` (the members of `Inner`) instead of the general
  list.
* **Trait associated types (roadmap item 2) — paused.** A `type Item;` member
  was prototyped but removed again: it has little value while traits are
  method-only. The idea now lives under *Considered extensions* in the roadmap.
  Traits remain functions-only.
* **Cross-file references / rename (roadmap item 4).** `references` and
  `rename` now also scan every **open** document (`cx_doc_store_all`), producing
  a multi-file `changes` map. Scope is open documents only and the match stays
  lexical (binding-aware rename is still future work).
* **`for!` over containers (roadmap item 5).** New `tests/golden/std/std.hx`
  is the std catalog; it ships a `for!` macro that lowers to an indexed loop
  over `.len()` / `.at(i)`. The element local is declared with **`auto`**
  (inferred from `.at`), so the invocation is `for!(x, list, { … })` with no
  type argument; `std_iter_demo.cx` imports the catalog and exercises it.
* **More macro fragments + nested repetitions (roadmap item 6).** `$x:block`
  (a balanced `{ … }`) and `$x:item` (a balanced group, or a `;`-terminated
  run) are supported. Repetition captures now carry an **index path**, so
  `$( $( … )* )*` matches and transcribes with the right per-iteration binding
  (`MBind.paths`/`depths`, `MEnv.path`, path-aware `trans_count` / `bind_find`).
* **Multiple value unpacking.** `auto [a, b] = f();` (fields in declaration
  order) and `auto [a, c] = f()=>[a, c];` (fields by name) parse as
  `CX_NODE_UNPACK`; sema's `lower_unpack` types the source with `expr_type` and
  rewrites the statement into a temporary plus one typed declaration per target.
  `tests/golden/unpack.cx` exercises both. The lexer now has a `=>` token.
* **LSP polish (roadmap item 9, partial).** `documentHighlight` now reports
  read/write kinds (2/3, a lexical assignment-target heuristic) instead of a
  flat `1`; hover leads **every** target with its `//` doc comment, not just
  trait methods. `semanticTokens`, inlay hints, `positionEncoding`, workspace
  symbols, call hierarchy and the `codeAction` remain pending.

### Session 2026-11-10 (enums / `#[str]`, `cast`, `sm`, static map)

Promoted four "Considered extensions" into the language and added the static
map module, all covered by golden tests.

* **Enums + `#[str]`.** New `enum E { A, B = 2, … };` (lexer `ENUM`, grammar
  `enum_decl`/`enum_members`/`enum_member`, `CX_NODE_ENUM`, a `CX_NODE_ENUM`
  symbol). Codegen (`emit_enum_def`, phase 1) emits
  `typedef enum <tag> { E__A, … } <tag>;` — the tag is namespace-mangled, the
  enumerators carry the *bare* enum-name prefix so the new `Type::member`
  expression spelling (`E::A` → `E__A`) resolves. `#[str]` emits `E__c_str(E)`
  (proto phase 2, body phase 4), a `switch` returning each member's name with a
  `""` fallback. Also added `expr: TYPE_NAME SCOPE IDENT` (a non-call
  `Type::member`) so enum members and generated constants can be referenced.
  Test: `tests/golden/enum_str.cx`.
* **`cast[T](expr)`.** Readable sugar for the C cast; a parser-only rule that
  builds the existing `CX_NODE_EXPR_CAST`, so `auto`/receiver typing are
  unchanged. New `CAST` keyword. Test: `tests/golden/cast.cx`.
* **`sm` state machines.** A new `SMCAP` Flex start condition captures
  `sm Name { … }` verbatim (mirroring `raw`); the body is parsed by
  `fsm_parse` in `c_emitter.c` (line/block comments are stripped). Generated C
  uses cx-style `__` sub-namespacing off the bare machine name: `<M>__State` /
  `<M>__Event` enums (values `<M>__state__<s>` / `<M>__event__<e>`), `<M>__Guard`
  = `int (*)(<M>*, <M>__State from, <M>__State to, <M>__Event event)` and
  `<M>__Action` = `void (*)(…)`, and a
  `struct <M> { <M>__State state; void *ctx; <M>__Guard guard_<g>; …;
  <M>__Action action_<a>; … }`. Transitions are
  `Src -> Dst : Event [G, …] / A, …`, first-match-wins; `[*]` is the entry
  pseudo-state, `[any]` a fallback evaluated last, `[current]` keeps the state;
  a NULL guard counts as `false`, a NULL action is skipped. **Events are enum
  constants (not assignable, written `Machine::event::start`); only guards and
  actions are assignable**, and every callback receives the **typed** machine,
  the **`from`** state, the **`to`** state and the **event** (enums, not ints);
  `m->ctx` is the `void *` user context. `__get_state` returns `<M>__State` and
  `__process_event` takes `<M>__Event`. An explicit `#[str] enum <M>::State;` /
  `#[str] enum <M>::Event;` marker (`CX_NODE_ENUM_STR`) opts in to
  `<M>__State__c_str` / `<M>__Event__c_str` (for `Machine::State::c_str`),
  emitted after the machine declaration and before the functions. The `.cx` file
  names the enums with the Cx-qualified `type: TYPE_NAME SCOPE IDENT` rule
  (`Machine::State` / `Machine::Event`); casts/`sizeof` use a separate
  `cast_type` nonterminal (no qualified form) so the shared `'('` state stays
  unambiguous and the qualified-type rule is not dropped by Bison. Sema registers
  the four API functions as synthetic `CX_NODE_FUNCTION` symbols, so
  `m.init(ctx)` / `m.process_event(ev)` / `m.get_state()` lower to the associated
  `Machine__…(&m, …)` calls. The `Type::sub::member` expression rule
  (`Type__sub__member`, plus a 3-part call) spells the event constants and
  `Machine::State::c_str`. Parallel/sub-state blocks flatten (first cut). Tests:
  `tests/golden/fsm.cx` and the runnable `tests/example_sm/`.
* **Build fix:** a `/*` inside the `fsm_strip_comments` doc comment closed it
  early; the comment was reworded.
* **Static map (macro + interfaces).** New `tests/golden/std/static_map.hx`
  defines the `Hashable`/`Equatable` interfaces and a
  `define_static_map!(Name, Key, Val, $($slot)*)` macro with
  `requires $k: Hashable + Equatable`. The map is constant-size, never
  allocates (one `_key`/`_val`/`_used` triple per slot name, generated by
  repetition) and probes linearly through the key's `Equatable` vtable. Test:
  `tests/golden/static_map_demo.cx`.
* **`std/std.hx`** now declares an `Iterable` interface and attaches
  `requires $seq: Iterable` to the `for!` macro definition.
* **Macro engine:** `trans_count` now counts a repetition from the metavariable
  that actually has captures at that depth, skipping one bound *outside* it — so
  a body may name an outer metavariable before the repeated one
  (`$($k $slot##_key; …)*`).
* **Build fix:** the `sm` lexer rule comments were moved out of the Flex rules
  section (Flex rejects multi-line comments there).

### Session 2026-11-10 (codebase refactor: split by feature and by concern)

Structural refactor only — **no language or output change**. The generated C was
snapshotted first (`sh tests/run.sh save` → `tests/reference-output/`, 64 files)
and `sh tests/run.sh compare` stayed byte-identical after every stage.

* **Test tooling.** `tests/run.sh` gained `save` / `compare` modes: it transpiles
  every golden input from the repo root with relative paths and either writes
  each output to `tests/reference-output/` or `diff`s it against the snapshot,
  exiting non-zero on a mismatch — a byte-for-byte regression guard (and the
  golden-output test the roadmap asked for). Paths are relative so the embedded
  `#line` file names are stable and a single case can be checked by hand:
  `./cx build tests/golden/hello.cx | diff tests/reference-output/hello.c -`.
  New `tests/run_one.sh <file>` is the sub-second single-file loop (generates the
  sibling headers so imports resolve, compiles, and prints the generated C / AST
  / expansion with `--c` / `--dump` / `--expand`).
* **Macro split** (`src/macro.c` → `src/macro/`): `macro_lex.c` (tokenizer +
  `MToken` helpers), `macro_match.c` (pattern parse + matcher +
  `MEnv`/`MBind`), `macro_transcribe.c` (transcription + `render_tokens`) and
  `macro_driver.c` (definitions, invocation scanning, import collection,
  assembly, public API), sharing a private `macro_internal.h`. The matcher and
  transcriber are now independent and unit-testable.
* **Sema split** (`src/sema/symbols.c` → `collect.c` + `conform.c` +
  `receivers.c` + `diagnostics.c`): collection/lookups/`cx_sema_build`,
  the trait + `requires` checks, `auto` inference + receiver resolution (incl.
  the LSP receiver lookups) and the attribute/call diagnostics, sharing
  `BuildCtx` in `sema_internal.h`. The new `cx_sema_receivers_pass` wraps the
  silent-infer → resolve → reporting-infer trio verbatim, so `cx_sema_build`'s
  call order is unchanged.
* **Codegen split** (`src/codegen/c_emitter.c` → driver + `emit_types.c`,
  `emit_expr.c`, `emit_stmt.c`, `emit_traits.c`): the five-phase `walk` and the
  public entry points stay in `c_emitter.c`, and the emitters share the `Emit`
  struct now declared in a new `c_emitter.h`. `walk` tracks whether a node was
  handled and delegates the rest to the feature registry.
* **Feature modules** (`src/features/`): a `CxFeature` (`collect` sema hook +
  `emit` codegen hook) in `feature.h`, with the registry in `registry.c`. Enum,
  `sm`, `#[str]` and `cast` moved into `enum/`, `fsm/`, `str/`, `cast/`;
  `collect.c`'s `walk` and `c_emitter.c`'s `walk` dispatch through
  `cx_feature_collect` / `cx_feature_emit`, and `emit_expr`'s cast case calls
  `cx_cast_emit`. `symbol_new`/`table_push` are shared via `sema_internal.h`.
* **Grammar** (`grammar/parser.y`): the `enum` / `sm` / `cast` fragments now
  call per-feature parser hooks (`enum_parser.h`, `fsm_parser.h`,
  `cast_parser.h`, pulled in by the prologue), with a new `SPAN(@$)` macro, so
  the node construction left the grammar. A "Grammar map" banner documents where
  each feature's productions live; rule order and precedence are unchanged (no
  new conflicts). Parser-side type-set registration for these features stays a
  grammar mid-rule; a `CxFeature.register` hook is a follow-up.
* **Docs:** `technical.md` §2 (layout), §3 (test modes), §5 (codegen files),
  §6 (sema split) and §7 (feature modules gotcha) updated; `macro-rules.md`'s
  expander path fixed; `roadmap.md`'s refactor item marked landed and the
  Tooling backlog refreshed.

### Session 2026-11-10 (roadmap item 6 — tooling / infrastructure)

* **Compile database — `cx compdb <dir|file.c>... [--include DIR]... [--cc CC] [--std STD]`.**
  Takes generated `*.c` files and/or directories (scanned recursively) and writes
  `compile_commands.json` next to the first path: one
  `{directory, file, arguments}` entry per file, with the file's own directory
  plus every `--include DIR` on the include path. Paths are absolute
  (`realpath`) and entries are sorted, so the DB is deterministic. The DB covers
  *generated* sources, so build some first (`./cx build foo.cx -o out/foo.c`); if
  none are found it writes `[]` and says so on stderr.
* **`cx new-feature <name>` scaffolder.** Writes
  `src/features/<name>/<name>_feature.{c,h}` (a `CxFeature` with stub
  `collect`/`emit` hooks) and prints how to register it in
  `src/features/registry.c` plus where to add a grammar hook and a test. The name
  must match `[a-z][a-z0-9_]*`; an existing directory is refused.
* **Fuzzing.** New `tests/fuzz/`: `fuzz_driver.c` (runs `cx_macro_expand`, or
  `cx_parse` + `cx_sema_build`, then exits 0) and `run.sh`, which feeds every
  golden source (seeded corpus) plus N random Cx-ish inputs (default 200, from
  `/dev/urandom` filtered to Cx characters) with a 10 s timeout each; a crash or
  hang keeps the input as `fuzz-crash-<mode>.cx`. `make fuzz` builds
  `build/fuzz_driver` (the front end minus `build/cli/main.o`) and runs it.
* **CI target.** `make ci` = build + `make test` + `sh tests/run.sh compare` +
  `sh tests/fuzz/run.sh`. (Requires `tests/reference-output/`.)
* **`#line` / debug-info polish.** `cx build -g` (`--line-map`) sets a codegen
  option (`cx_codegen_set_line_map`, `Emit.line_map`) that makes the emitter
  place a `#line` before **every statement**, so a body's compiler errors and
  debugger frames map to the exact Cx line. Off by default, so plain output is
  unchanged.
* **Paired `.hx`/`.cx` follow-ups.** A destructor may now be body-less
  (`~Counter();`) — a new `destructor_decl` alternative; the header emits only
  its prototype and the emitter skips a ctor/dtor *definition* whose body is
  absent, so the `.cx` provides it. `.c`-only helpers are covered by the phase-2
  prototypes the `.c` emits for every function. New golden test
  `tests/golden/ool.hx` + `ool.cx`. **Known limitation:** a body-less
  *constructor* (`Counter(int);`) is not accepted — after a type name, `(` is
  ambiguous with a function-pointer member (`T (*fp)(…)`) and LALR(1) resolves
  it in favour of the declaration — so a header writes `Counter(int v) { }` as the
  placeholder. Recorded in `technical.md` §7 and on the roadmap.
* **Tests/docs.** `technical.md` §3 (CLI + test commands), §5 (`-g`) and §7
  (paired bodies, the constructor caveat) updated; `language.md` §2 documents the
  body-less `~Type();` declaration and the constructor placeholder;
  `integration.md` §1/§2/§4 gain `cx compdb` (clangd), `-g`, and refreshed
  receiver/LSP limitation notes; `roadmap.md` item 6 marked landed with the
  remaining gaps (`query.c` naming, `#line` for imported declarations).
  Regenerate the reference (`sh tests/run.sh save`) so `compare` has the two new
  `ool` entries.

### Session 2026-11-12 (coroutines — `#[coro]` / `yield` / `await` / `terminate`)

The roadmap's `### Coroutine` design landed. **Stackless**: resume points are
GCC/Clang computed goto (`&&label` / `goto *ptr`), the same compiler family the
RAII `cleanup` attribute already requires.

* **Surface.** `#[coro]` on a function — lexer `YIELD` / `AWAIT` / `TERMINATE`;
  a `coro_stmt` alternative in `stmt` (`grammar/parser.y`) building
  `CX_NODE_CORO_YIELD` / `_AWAIT` / `_TERMINATE` through `cx_coro_stmt`
  (`coro_parser.h`). Inside a coroutine: `yield;` / `yield expr;`,
  `return expr;`, `terminate;` (returns as-is with status `terminated`), and
  `terminate p;` — the external cancel, which is also valid in a plain function.
  `await ( p );`, `await ( a || b );` (any-of) and `await ( a && b );` (all-of)
  are statements and work in plain functions too.
* **The promise.** A coroutine returns a **promise** — a synthetic struct
  `Cxo_<mangled fn>` holding `resume` (the `&&label`), `cancel` (a `volatile
  int`), `status` (`Cx__CoroStatus`), `result` (only when the return type is not
  `void`), then the parameters and the hoisted locals. `auto p = foo();` infers
  the promise: the `collect` hook retypes the function **symbol**, while the
  function *node* keeps the result type its `auto` inference produced (a new
  `n->promise` guard in `receivers.c`'s `infer_auto`; `local_type` types a bare
  local identifier so a local's declared type resolves without a symbol-table
  entry). Codegen emits the status enum once per TU (behind `CX_CORO_STATUS`),
  the struct in the struct phase, and a step function (`Cxo_<fn>__step`) plus
  the promise-returning entry function in the body phase. With a paired
  `.hx`/`.cx` the body-less declaration only forward-declares `struct Cxo_<fn>;`;
  the `.c` emits the layout before its prototypes.
* **Lowering.** `yield` → `resume = &&label; return;` + label + cancel check;
  `return` / `terminate;` → `result` (if any) + status + `resume = 0` + one
  explicit `<T>__dtor(&ctx->field)` per hoisted object + `return`; `await ( p )`
  → `while (p.status == CX_CORO_ACTIVE) { <cancel check>; p__step(&p); }`.
  `await ( a || b )` steps both alternately and stops at the first finished one
  (the loser stays `active` — it is not a race and cancels nothing);
  `await ( a && b )` drives both to completion. The `||` / `&&` forms lower in
  the coroutine pass, not in the grammar, so the operands stay plain C operators.
* **Hoisting / RAII.** Parameters and every local whose remaining block scope
  contains a suspension become promise fields (a name colliding with the
  bookkeeping fields or an inner block's hoisted local gets a `__2` suffix);
  a local declared after the last suspension stays on the stack. A hoisted
  destructible object runs its constructor once (on the first step) and gets
  exactly **one** destructor call at the coroutine's exit, emitted in reverse
  field order, so RAII across a `yield` needs no guard. The cancel flag is
  checked at the step entry,
  after every resume label and on every `await` iteration (a coroutine blocked
  on `await` never reaches a `yield`); the flag is `volatile`.
* **Diagnostics.** `#[coro]` on a non-function; `yield` / a bare `terminate;`
  outside a `#[coro]` function; a value `yield`/`return` in a `void` coroutine;
  `await` on something that is not a promise variable.
* **Tests.** Golden `tests/golden/coro.cx` (stacking, `terminate;`, RAII across a
  suspension, the `scoped` / `after` hoist boundaries, `||` / `&&`, external
  cancel) and the runnable `tests/example_coro/` (`make run`, with its own
  README). `tests/reference-output/coro.c` added (`sh tests/run.sh save`).
* **Docs.** `language.md` §18 (new) plus §6 (the statements), §10 (`#[coro]`)
  and §15 (keywords); `roadmap.md` — coroutines added to the §Status list, the
  design section rewritten as landed (goal + the three approaches considered +
  the implementation decisions that matter + the follow-ups; the C prototypes
  dropped), item 4 gained the promise-member `gd` / completion polish;
  `technical.md` §2 (layout), §5 (codegen phases), §6 (`cx_coro_pass` and
  `local_type`), §7 (stackless gotcha); `integration.md` §1 (computed goto) and
  §5 (limitations); `readme.md` (feature list + examples).

### Session 2026-11-14 (LSP — receivers through a chain, promise members)

The language server learns to type a **whole** `.`/`->` receiver chain, which
closes the promise-editor items on the roadmap (no grammar, sema or codegen
change, so the generated C is byte-identical).

* **`cx_lsp_chain_at`** (`src/lsp/features/nav.c` + `nav.h`) — `cx_lsp_dot_at`
  generalised from one hop to the whole receiver: for `a.result.a` the chain
  `a.result` is copied out and the final member (`a`) separately. The chain is a
  lookup key, so it is normalised (`->` becomes `.`, separator spacing dropped).
  A receiver that is not a plain identifier chain (`arr[i].m`, `f(x).m`) returns
  0, leaving those to `cx_lsp_dot_at` / `cx_lsp_computed_receiver_base`.
* **`cx_lsp_chain_base`** — types the chain hop by hop: the first segment through
  `cx_lsp_receiver_base` (locals/params/globals, repaired-reparse fallback
  included), every later segment by `cx_sema_find_struct` plus the field's
  declared type. A single-segment chain delegates straight to
  `cx_lsp_receiver_base`, so single-hop behaviour is untouched.
* **Callers.** `definition.c`'s member branch now resolves the chain, with the
  method / field / `implements` scan factored into `resolve_struct_member` (shared
  by all three cases) and the `recv.Trait->method` fallback keyed off the chain's
  last segment; `hover.c`, `completion.c` and `signature.c` take the same swap.
  `gd`/hover on the final member of `a.result.a` land on the payload struct's
  field declarator, `a.result.` completes the nested struct's members, and
  `o.p->get(` gets signature help.
* **Promise members.** Completion after a promise variable — and after a chain
  into its payload (`a.result.`) — offers `resume` / `cancel` / `status` /
  `result` plus the hoisted locals; the synthetic `struct Cxo_<fn>` was already
  registered by the coroutine `collect` hook with those fields as ordinary
  `VAR_DECL` children, so only the chained-receiver typing was missing.
* **No regressions.** A sweep of `definition` + `hover` + `completion` at every
  identifier position of the 53 non-failing golden `.cx` files (58,978 LSP
  results), old binary vs new, differs in exactly 3 positions — `coro.cx`
  `coro.result.a` / `coro.result.b` and `chained.cx` `out.in.v` — all
  improvements (null → resolved, general list → the exact member list).
  `make ci` (build + `tests/run.sh` + `compare` + fuzz) is green.
* **Editor.** `await` / `yield` / `terminate` joined the `cxKeyword` group in
  `~/.config/nvim/syntax/cx.vim`; `coro` stays an identifier, since it is only
  spelled inside `#[coro]`.
* **Docs.** `lsp.md` — resolution order §3 (chained receiver), hover, completion
  (chains + the promise contract), signature help, receiver recovery (the chain
  walk, and the new note that the repaired reparse covers **the cursor's line
  only**), known limitations (a chain stops at a computed receiver);
  `integration.md` §6 ships the `syntax/cx.vim` + `ftdetect/cx.vim` snippets so
  the guide and the editor files stay in sync; `roadmap.md` — the promise-member
  polish leaves item 4 and the coroutine follow-ups, replaced by a "chain through
  a computed receiver" follow-up.


### Session 2026-11-23 (state machines — nested/parallel, `sm Name;`, namespaces)

The `sm` feature gains real hierarchy, a header-only declaration form, namespace
scoping and editor completion. Flat machines are untouched (the legacy emit is
preserved byte-for-byte; `run.sh compare` is green).

* **Nested and parallel states.** `state Name:` opens a composite whose body is
  a brace section, a `| { … } | { … }` parallel-region list, or a run of
  substate rows ending at the next sibling `state`. `fsm_parse_h`
  (`src/features/fsm/fsm_feature.c`) builds a node tree (root index 0 + named
  states + anonymous region nodes); `fsm_is_hierarchical` routes a body to it.
  The struct gains `unsigned long long active` (a per-state bitset);
  `process_event` walks the active leaves deepest-first, bubbling up the parent
  chain, and dispatches to **every** active region of a parallel state.
  `emit_fsm_funcs_h` emits the node tables (`__parent`/`__first`/`__next`/
  `__kind`/`__pub`) and the `__enter`/`__clear`/`__to_entry`/`__is_leaf` helpers,
  only the ones a machine uses. State names are unique machine-wide; a
  referenced-but-undeclared name is auto-created as a simple state.
* **Body-less `sm Name;`** (new lexer rule, `SM` with an empty body) references a
  machine declared in an imported `.hx`. `emit_fsm_*` resolve the body through
  `cx_fsm_body` and emit only the function bodies, so the paired `.cx` no longer
  repeats the transition table. `tests/example_sm/sm.cx` was converted to this
  form (program output unchanged); caveat: repeat the `#[str]` markers in the
  `.cx` to get the `c_str` definitions there.
* **Namespaces.** Generated C names are mangled (`app__Machine__State`,
  `app__Machine__init`, …). Sema symbol names stay bare (so `.`-method calls
  resolve); `cx_fsm_cname` (`fsm_feature.c`, called from `emit_type`/`emit_expr`)
  rewrites a machine-derived spelling at emit time and `emit_type` mangles the
  machine type, so the Cx spelling stays bare inside the namespace.
* **Editor completion.** A machine receiver (`m.` / `m->`) now completes the API
  (`init`/`reset`/`get_state`/`process_event`) and the fields (`state`, `ctx`,
  `guard_<g>`, `action_<a>`); the FSM is not a struct symbol, so `completion.c`
  gained an FSM branch backed by `fsm_member_names`.
* **Tests.** Golden `tests/golden/fsm_hsm.cx` (nested + parallel), `fsm_ns.cx`
  (namespace), `fsm_paired.{hx,cx}` (the `sm Name;` reference); references saved.
  `make ci` (build + `tests/run.sh` + `compare` + fuzz) is green.
* **Docs.** `language.md` §17 (rewritten: hierarchy, the paired `.hx`/`.cx`
  reference, namespaces, editor support) and §15; `technical.md` §1, §5 and §7;
  `roadmap.md` (ordered item 9 removed, the `sm` follow-up rewritten to the
  remaining entry/exit hooks + trait interfaces); `tests/example_sm/README.md`.


### Session 2026-11-24 (hierarchical `sm`: sibling transitions are alternatives)

A hierarchical machine ran a guarded transition **and** its same-event fallback;
`doc/sm_hsm_sequence_bug.md` is the analysis, kept as the record.

* **Fix.** `emit_fsm_funcs_h` emitted every candidate of one `switch (src)` case
  as an independent `if`, so `done = 1` stopped the parent bubbling but not the
  next block. A fired transition now ends the case (`if (done) break;`, emitted
  only when a source has more than one candidate) — the flat machine's `return`,
  so the same first-matching-transition rule holds in both models. The `[any]`
  fallback list had the same defect between sibling rows: a fired row now sets
  `fired` and each row from the second on is wrapped in `if (!fired)`, so at most
  one runs. A single-candidate case and a single `[any]` row keep the previous
  shape, so `tests/reference-output/fsm_hsm.c` is byte-identical and
  `run.sh compare` stays green (the flat emit is untouched).
* **Tests.** New golden `tests/golden/fsm_hsm_guard.cx` — a *non-parallel*
  composite with a guarded `stop` plus a same-event fallback and two `[any]`
  rows — with its saved reference. `tests/example_sm_parallel` regained region
  1's fallback (`playing -> [*] : stop / log_wont_stop`), so the runnable example
  exercises the path again: before the fix `send stop (guard = 1)` printed
  `log_stopped` *and* `log_wont_stop`; now only `log_stopped` runs, and with the
  guard failing only `log_wont_stop` (README expected output updated).
  Verified by building the pre-fix and post-fix binaries against the same
  example.
* **Found (not fixed).** A file-scope variable declaration crashes `cx build`
  (`int x = 1;`, `int *p;` → SIGSEGV in `collect.c`'s `CX_NODE_VAR_DECL` case:
  the node's `name` is NULL — it lives on the declaration's declarator child — so
  `symbol_new` reaches `cx_arena_strdup(NULL)`). No golden declares a file-scope
  variable, so the path was never exercised; logged in `roadmap.md`.
* **Docs.** `technical.md` §5 (the short-circuit rule + the `[any]` sibling
  guard); `doc/sm_hsm_sequence_bug.md` marked fixed with the resolution;
  `roadmap.md` gains the global-declaration crash; `tests/example_sm_parallel/README.md`.


### Session 2026-11-26 (four refinement bugs: globals, diamonds, diagnostics, exit status)

The four bugs distilled in `doc/refinement/` from the `stm32h533-cx` session.
Their refinement directories are deleted; each bug is now a golden test.

* **File-scope declarations no longer crash `cx build`.** `collect.c`'s
  `CX_NODE_VAR_DECL` case read `n->name`, which is NULL for a declaration (the
  name lives on its declarator children), and `cx_arena_strdup(NULL)` faulted —
  so `int x = 1;`, `int *p;` and `T *p = storage;` exited 139 with no output.
  `symbol_new_named` now takes the name explicitly and the case registers **one
  symbol per declarator** (`int a, b = 2;` → two), with `table_push` ignoring a
  NULL symbol. Emitted C is unchanged in shape: the declaration goes out in the
  globals pass. A namespaced global still keeps its bare C name (mangling it
  needs identifier→global resolution in sema — logged in `roadmap.md`).
  Golden: `tests/golden/global_var.cx`, `tests/golden/global_ns.cx`.
* **Diamond imports.** `cx_import` now keys the parse by **resolved path**
  (`CxParseCtx.imported`, replacing the cycle-only `active` list): a module
  reached twice — two siblings importing a common third, or a cycle — is a
  no-op instead of a re-parse that failed because the module's own `typedef`
  names had since entered the type set and lexed as `TYPE_NAME`. Golden:
  `tests/golden/import_diamond/` (base + two siblings + a header importing both).
* **Diagnostics name the right file, line and token.** A diagnostic carries the
  file its span lives in (`CxDiagnostic.file`), and a nested import parse
  switches `CxDiagList.filename` to the imported file for its duration. An
  error inside a `.hx` now reads `<header>:6:22` instead of
  `<importer>:6:22` — a line the importer may not even have. `cx lsp` publishes
  only diagnostics whose file is the requested document. Golden:
  `tests/golden/import_diagnostic/` (a `.fail.cx` plus its expected `stderr`)
  and `tests/golden/multiline_expr.cx` (the multi-line `|` shape the session
  wrongly blamed parses fine).
* **A failed build cannot be mistaken for a success.** `cx build` keeps
  diagnostics on `stderr`, writes nothing to `stdout`, ends `stderr` with
  `cx: N error(s) — no output written` (or `cx: build failed — …`), and removes
  the `-o` path — including a stale one — so its existence always means the last
  build succeeded. Pinned by the `cli failure contract` step in `tests/run.sh`.
* **Tests.** `tests/run.sh` gained multi-file case directories under
  `tests/golden/` (`<case>/`: headers built, syntax-checked, then sources),
  `*.fail.hx` / `*.fail.cx` negative inputs with an optional `*.fail.err`
  expected-`stderr` golden, and the exit-status/stdout/stale-`-o` checks.
  Reference catalog regenerated (`run.sh save`) and `compare` green.
* **Docs.** `technical.md` §2–§3, §6, §7 (imports keyed by path, diagnostic
  attribution, the failure contract); `language.md` §4 (file-scope
  declarations), §12 (one parse per resolved path, diagnostics), §14;
  `integration.md` §4 (unpiped invocation, the summary line);
  `roadmap.md` (four bug items removed, the namespaced-global gap added);
  `doc/refinement/` (four directories deleted, README table updated).

### Session 2026-11-26 (capability document: `cx features --json` + `cx check`)

The refinement item *Tooling — `cx features --json`*: the language surface was
learned by probe (~60 `cx build` round trips — see
`doc/refinement/limits-undocumented/`), because `cx --help` lists subcommands and
says nothing about what parses.

* **`cx features [--json]`** (`include/cx/caps.h`, `src/caps/`) prints the
  capability document: 31 keys in `lexer` / `expressions` / `statements` /
  `declarations`, plus `diagnostics` and `known_crashes`, with a `grammar` hash
  and the cx `version`. The human report and `--json` read the same table.
* **`cx check <file>`** — parse only, `stdout` empty, diagnostics on `stderr`,
  the exit status is the answer. `cx --help` added.
* **Generated from the grammar.** `tools/gen_caps.py` reads
  `grammar/{lexer.l,parser.y}` and writes `src/caps/caps_gen.h` (checked in):
  `supported` is "the grammar has the rule", unless the rule is tagged
  `UNSUPPORTED <feature id>` — the tag that also sits next to the diagnostic
  hook, so the document and the rejection cannot disagree. The hash makes any
  unreflected grammar edit visible.
* **Rejections now name a feature id.** A construct the front end cannot accept
  is recognised only far enough to reject it (`cx_unsup` in `grammar/lexer.l`
  reports and hands the text back as a proxy token; `UNSUPASSIGN` carries the
  operator to the `expr` rule), so the reader gets one diagnostic instead of a
  cascade: `lexer.hex_literal`, `lexer.int_suffix`, `lexer.char_literal`,
  `lexer.float_literal`, `expressions.bitwise_compound_assign`
  (`|= &= ^= <<= >>=`), `declarations.array_type` (`T x[N]`) and
  `declarations.struct_type_spelling` (`struct T x`).
* **Two derived facts corrected a claim.** `lexer.octal_literal` is *supported*
  (`010` is lexed and passed through, so C reads it as octal — the old guess was
  wrong), and `statements.for_postfix_incr` is *supported*, which resolves the
  `for (…; i++)` row of `limits-undocumented/coverage.md` that the session
  never isolated.
* **Tests.** `tests/caps/check.sh` (step 6 of `tests/run.sh`, `make caps-test`):
  regenerate-and-diff against `caps_gen.h`; `--json` parses and agrees with the
  human report; one probe per id the document says is diagnosed, which must fail
  `cx check` with a message naming that id (a new diagnosed id without a probe
  fails the test); `cx check` clean on a golden input.
* **Parser.** 74 → 76 shift/reduce conflicts, reduce/reduce unchanged at 1: the
  two added are the usual `expr • '['` / `expr • ARROW` postfix class that every
  binary operator already has. All other tests unchanged and green: golden,
  `run.sh compare` byte-for-byte, fuzz, 34 LSP tests.
* **Docs.** `technical.md` §2–§3 (layout, `make caps-test`, the two commands, the
  generated-table contract), §7 (the "reject by name" convention, the conflict
  count); `language.md` §4 (the `struct T x` spelling, array declarators,
  `(void)`, `auto` + an `#include`d callee), §5 (the compound-assignment list is
  exhaustive; which literals are rejected), §14 (rewritten as the single negative
  table with a feature id and a workaround per row); `required-features.md` §1
  (operator set exact, compound-assignment row, pointer to §14 and
  `cx features --json`); `integration.md` §1/§5; `readme.md`;
  `roadmap.md` (item resolved, new bullet for the ids still missing;
  `limits-undocumented/coverage.md` checklist ticked);
  `doc/refinement/features-introspection/` deleted, README table updated.
* **Still open.** Six entries `cx features --json` lists as unsupported report a
  plain syntax error instead of a named id: `declarations.void_param_list`,
  `anonymous_struct_typedef`, `storage_class`, `expressions.comma`,
  `statements.declaration_in_for_init` and `c_typedef_from_include` (a type from
  an `#include`d header — the session's most expensive gap). Logged in
  `roadmap.md`.
