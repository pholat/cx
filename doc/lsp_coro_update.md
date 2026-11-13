# Cx — LSP updates for coroutines

Status of the language-server work needed to make the coroutine feature feel
native in the editor. The transpiler side (diagnostics, go-to-definition,
hover and completion for the source text) shares the parser and symbol table
with `cx build`, so `local p = promise();` type-checks exactly as it compiles.
The items below are **open**.

`### Coroutine` in [`roadmap.md`](./roadmap.md) describes the language design;
[`language.md`](./language.md) §18 documents the implemented surface.

## 1. `gd` on a member of a chained access — `a.result.a`

`gd` on the final `a` of `a.result.a` currently answers "No locations found"
even though it should jump to the struct field's declarator (`work::a`).

Cause: `definition`'s member-access step (`src/lsp/features/definition.c`,
the `cx_lsp_dot_at` branch) resolves only a **single** `recv.member` pair.
`cx_lsp_dot_at` returns the identifier immediately before the last dot, so the
chain `a.result.a` is seen as receiver `result`, and `result` is not a local
variable. `cx_sema_receiver_type` therefore fails and the definition falls
through to `null`.

Fix sketch:

1. Extract the whole dotted chain (`a` → `result` → `a`), not just the last
   hop (`cx_lsp_chain_at`, next to `cx_lsp_dot_at`).
2. The first segment resolves to its declared type; each following segment
   resolves by looking the previous type up as a struct
   (`cx_sema_find_struct`) and reading the field's declared type.
3. The final member's declarator (and its file) comes from the last resolved
   struct. Reuse the existing field scan in the single-dot branch.

The same helper is needed by hover (`recv.field` through a chain) and
completion §2.

## 2. Completion after a promise variable — `a.` should list the promise's fields

After a `#[coro]` function's promise variable, completion should offer the
promise's generated fields: `resume`, `cancel`, `status`, `result`, plus the
hoisted locals. Today the general project list is offered instead.

Cause: the promise struct is synthetic — its name (`Cxo_<mangled fn>`) is
registered in the symbol table by the coroutine `collect` hook, and the
promise-typed local's declaration is a normal `var_decl`. The single-dot
completion branch already resolves a struct receiver and lists its `VAR_DECL`
children; what is missing is chained-receiver typing (the same helper as §1)
and the promise's `CX_NODE_VAR_DECL` fields, which are already in the
synthetic struct's `children`.

Expected items and details after the fix:

| label | detail |
| :-- | :-- |
| `resume` | `void *` (bookkeeping; rarely useful in Cx source) |
| `cancel` | `volatile int` |
| `status` | `Cx__CoroStatus` |
| `result` | the coroutine's return type |
| a hoisted local | the local's declared type |

Keep `resume` out if the "editor noise" argument wins; the rest are the
promise contract documented in [`language.md`](./language.md) §18.

## 3. `await` and `terminate` highlighted as keywords

The Vim syntax layer on the user's machine (`~/.config/nvim/syntax/cx.vim`)
is layered on `syntax/c.vim` and currently declares only `namespace`,
`trait`, `implements` and `self`. Add the coroutine keywords so they are not
shown as identifiers:

```vim
syntax keyword cxKeyword trait implements self
syntax keyword cxKeyword await yield terminate
highlight def link cxKeyword Keyword
```

`#[coro]` and `coro` stay identifiers in the implementation; `coro` is only
inside the attribute (`#[coro]`), so no extra keyword group is needed for it.
Update [`integration.md`](./integration.md) §6 when the layer changes so the
documentation and the shipped snippets stay in sync.

## What already works

- Parser diagnostics for `yield` / `await` / `terminate` outside a
  `#[coro]` function come from the same sema pass as `cx build`
  (e.g. "`yield` is only valid inside a `#[coro]` function").
- `documentSymbol` lists the routine; the generated promise struct is
  synthetic and not a source-level declaration.
- `hover` on a promise variable prints its declared `Cxo_…` type; on a
  promise's `result` field it prints the payload type once the receiver
  resolves (blocked by §1/§2).

## Out of scope for the "finished for now" cut

- `await` as an expression (only the statement forms are implemented).
- Cross-file coroutine declarations beyond the paired `.hx`/`.cx` model; the
  promise layout is TU-local because the hoisted locals are in the type.
- Promise-returning expressions in `await` (`await (foo());`); a promise
  variable is required so the promise outlives the suspensions.
