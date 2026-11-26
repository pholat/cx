semantics and diagnostics
-------------------------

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


