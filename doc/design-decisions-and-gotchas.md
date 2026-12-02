design decisions and gotchas
----------------------------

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
  add a new feature there and give it a directory. Add its `language.<name>` row
  in `tools/gen_caps.py` too — that is what makes `cx features` list it (the row
  is probed with `feature_registered("<name>")`, so a module dropped from the
  registry shows as `no` instead of a stale claim). (Splitting a feature's code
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
  type was already inferred), constructor calls, literals (`int` for an integer
  or character literal, `double` for a float literal), strings, parens, casts,
  function parameters, comparison/logical operands (`int`), binary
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


