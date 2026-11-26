code generation
---------------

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
- **Literals** are emitted verbatim (`CX_NODE_EXPR_INT` / `CX_NODE_EXPR_FLOAT` /
  `CX_NODE_EXPR_STRING` print `name`), so `0xFFu`, `'a'` and `1.5e-3f` survive
  unchanged; only `auto` typing distinguishes them (`int` vs `double`).
- **Declarators** carry an optional `dims` list (`emit_declarator`): one
  expression per `[...]`, a `CX_NODE_EMPTY` dimension for `[]`, emitted after
  the name (`int xs[]`, `int m[2][3]`).
- **`struct T` (the C spelling)** is kept in the type text. `emit_type` (and
  `struct_of`, `type_base`) strip the keyword for the symbol lookup, then emit
  `struct <mangled>` when `T` is a Cx struct — otherwise the text is emitted
  as written, so a struct from an `#include`d header keeps its C tag.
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


