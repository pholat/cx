coroutine design and rationale
------------------------------

`#[coro]` (`yield` / `await` / `terminate`) shipped 2026-11-12. Surface and
lowering: [`language.md`](./language.md) §18; runnable example:
`tests/example_coro/`; golden test: `tests/golden/coro.cx`. Remaining follow-ups:
[`roadmap.md`](./roadmap.md).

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
