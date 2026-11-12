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
**enums** with **`#[str]`**, **`cast[T](expr)`**, **`sm` state machines**, and a
**`macro_rules!`-generated static map** (`std/static_map.hx`).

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

These shipped (see [`language.md`](./language.md) §16–§17 and
[`changelog.md`](./changelog.md)); only the follow-ups remain:

- **Static map** (`std/static_map.hx`) — add index access over the used slots
  and an optional built-in length/full check. (Struct-keyed *dynamic* maps still
  need the user-supplied hash/equal pair from ordered item 8.)
- **`cast[T](expr)`** — an optional second parameter carrying a compile-time
  check (e.g. a `sizeof` assertion).
- **`sm` state machines** — real hierarchical/parallel semantics (currently
  flattened), per-state entry/exit hooks, and the planned trait interfaces for
  transitions. `#[str]` on an enum is complete.

### Coroutine

**Goal.** A coroutine is marked `#[coro]` (or `coro`) and returns a **promise**:
`{ handle to the coro + its context, status: { finished, canceled, terminated,
active }, result: <the function's return type> }`. Any status but `active` means
the coro is done, so it completes the `await`. It must be **stackable** (a coro
can call/await another coro), must accept **any Cx/C syntax** inside, and must be
**fully deterministic**. It runs on an embedded target, so a `volatile`-typed
**cancel** flag is required: it ends the coro with a garbage result but a
finished status.

**Approach — `goto` + `&&label` (GCC labels-as-values).** Three known ways to
write coros in C:

1. **Contiki-style macros** (line-number `switch` cases) — can't nest, so it
   can't take arbitrary C syntax. Rejected.
2. **Per-coro state machine** — correct but too taxing to write by hand. Not
   selected for now.
3. **`goto` + `&&label`** — the least taxing, and Cx already relies on a
   GCC/Clang extension for RAII (`__attribute__((cleanup))`), so the extension
   cost is already paid. Selected.

Portability: a non-GNU/Clang compiler would need the compiler kind passed to
`cx`; not supported yet.

The basic C implementation this lowers toward:

```
#include <stdio.h>

typedef struct {
    void* resume_ptr; // Stores &&label address
    int i;            // Local state preserved across yields
} Coro;

// Macros for clean coroutine syntax
#define CORO_BEGIN(c) if ((c)->resume_ptr) goto *(c)->resume_ptr;
#define CORO_YIELD(c, val) do { \
    label resume_label; \
    (c)->resume_ptr = &&resume_label; \
    return (val); \
    resume_label:; \
} while (0)
#define CORO_END(c) (c)->resume_ptr = NULL;

// Example coroutine using nested switch and loops freely
int worker(Coro* c) {
    CORO_BEGIN(c);

    for (c->i = 0; c->i < 3; c->i++) {
        // Nested switch works here—impossible with Duff's device!
        switch (c->i) {
            case 0: printf("Step zero\n"); break;
            default: printf("Step %d\n", c->i); break;
        }
        CORO_YIELD(c, c->i * 10);
    }

    CORO_END(c);
    return -1;
}

int main() {
    Coro c = {0};
    int val;
    while ((val = worker(&c)) != -1) {
        printf("Yielded: %d\n", val);
    }
    return 0;
}
```

**Composition / scheduling (o1).** Chaining a parent pointer through the promise
(one extra pointer per coro) lets a coro `await`/race sub-coros:

```
typedef struct {
    Task base;
    Task* branch_a;
    Task* branch_b;
    int winner; // 1 for A, 2 for B
} AnyRace;

Task* any_race_fn(Task* base) {
    AnyRace* self = (AnyRace*)base;
    CORO_BEGIN(self);

    // Point both branches back to this race coordinator
    self->branch_a->parent = (Task*)self;
    self->branch_b->parent = (Task*)self;
    self->winner = 0;

    while (true) {
        // Step Branch A once
        Task* next_a = self->branch_a->step(self->branch_a);
        if (next_a == (Task*)self) {
            // Branch A finished and returned to us!
            self->winner = 1;
            self->branch_b->resume_ptr = NULL; // Cancel Branch B
            break;
        }
        self->branch_a = next_a; // Update in case A awaited a sub-task

        // Step Branch B once
        Task* next_b = self->branch_b->step(self->branch_b);
        if (next_b == (Task*)self) {
            // Branch B finished and returned to us!
            self->winner = 2;
            self->branch_a->resume_ptr = NULL; // Cancel Branch A
            break;
        }
        self->branch_b = next_b; // Update in case B awaited a sub-task

        // Neither finished yet; yield back to main event loop
        CORO_YIELD(self);
    }

    CORO_RETURN(self);
}

// Helper macro to race two tasks inside any parent coroutine
#define CORO_ANY(parent, race_struct, task_a, task_b) do { \
    (race_struct) = (AnyRace){ \
        .base = { .step = any_race_fn }, \
        .branch_a = (Task*)(task_a), \
        .branch_b = (Task*)(task_b) \
    }; \
    CORO_AWAIT(parent, &(race_struct)); \
} while (0)
```

**Resolved design points.**

- **Locals live in the ctx — it's the only option.** `&&label` is a *code*
  address, not a frame address: after a `yield`'s `return` the frame is gone, so
  resuming jumps into code whose stack locals no longer exist. Keeping them on
  the stack needs *stackful* coros (`setjmp`/`longjmp`, `ucontext`, or a
  hand-rolled stack swap) — a per-coro stack, non-portable, too costly for
  embedded. So the transpiler **hoists** resume-spanning locals into the ctx:
  - hoist only locals whose **live range spans a `yield`/`await`**; a local used
    between two resumes stays on the stack;
  - temporaries never span a resume (resumes happen only at statements), so the
    ctx doesn't need every intermediate value;
  - overlapping-free lifetimes can share slots (register-allocation style) to
    shrink the ctx.
- **RAII across `yield` falls out of hoisting; no explicit guard.**
  `__attribute__((cleanup))` fires on every `return`, and `yield` lowers to a
  `return`, so a naive RAII local would be destroyed on each yield. But an RAII
  local whose scope contains a `yield` is hoisted into the ctx by the rule
  above; once hoisted there is no C local and no cleanup attribute, and a single
  explicit `<Type>__dtor(&ctx->field)` is emitted at the coro's final exit. A
  local whose scope does **not** contain a `yield` keeps normal RAII (its dtor
  runs before any yield-return). No `coro_guard`, no thread-local, no
  compiler-specific wrapper. Move semantics is irrelevant here — it's a
  structural hoist, not a return problem.
- **Cancel is checked at every resume point, not just `yield`.** A coro blocked
  on `await` never reaches a `yield`, so a `yield`-only check misses cancel.
  Inject the check after every resume label target and after every `await`
  resume; the flag is `volatile`. `terminate coro;` is the external cancel.
- **`||`/`&&` on promises lower in sema, not the grammar.** Keep them C
  operators; when sema sees promise-typed operands it rewrites the node to
  `_cx_any_of(a, b)` / `_cx_all_of(a, b)`. Left-assoc chains flatten to nested
  binary calls — no variadic list. Becoming a call drops C short-circuiting,
  which is exactly the wanted any/all semantics. The combined promise needs a
  decided result type.

**Surface syntax.**

- `await ( coro )` — await one; `await ( a || b )` / `await ( a && b )` — any /
  all (lowered as above).
- `return` ends the coro and yields a value.
- `yield` returns from the coro with status `active`.
- `terminate` — inside a coro, returns the value as-is and sets status
  `terminated`; `terminate coro;` sets the promise to `canceled`.

Target surface:

```
struct work {
    int a;
    int b;
    work(int ra, int rb) {
        a = ra;
        b = rb;
    }
};

#[coro]
auto foo()
{
    for (int i = 0; i < 5; ++i)
    {
        print("%d attempt: not finished yet...", i);
        yield;
    }
    return work{a = 1, b = 2};
}

await ( coro );
print( "coro result: %d", coro.result.a);
```

**Known limitations.** No move semantics yet, so the promise `result` is
overwritten at the function end (fine for simple types). An RAII local returned
**by value** from a coro is broken (the existing no-move rule; not
coro-specific).

**Difficulty.** High, and multi-session. It spans the lexer (new keywords
`yield` / `await` / `terminate` / `coro`), the grammar (expression `await`,
statement `yield`), sema (local hoisting / liveness), and a new
`src/features/coro/` module (codegen with label-address resolution). Prototype
the single-`yield` + hoisting path end-to-end before the `await` combinators and
status transitions.
