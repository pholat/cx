# Coroutine example

A single-file, runnable example of Cx coroutines: `#[coro]` functions return a
*promise*, and `await` drives a promise (or a pair of them) to completion.

```text
example_coro.cx  --cx build-->  example_coro.c  --cc-->  example_coro.out
```

## Build & run

```sh
make            # example_coro.cx -> example_coro.c -> example_coro.out
make run        # build then execute
make c          # print the generated C to stdout
```

`cx` must be built first (`make` in the repository root). The generated C uses
GCC/Clang `&&label` for its resume points, so build it with `-std=gnu11` (the
Makefile does).

Expected output:

```text
await ( a && b ):
  a.result = { 7, 12 }
  b.result = 5
  a: status 0 (0 finished, 1 canceled, 2 terminated, 3 active)
  b: status 0 (0 finished, 1 canceled, 2 terminated, 3 active)
await ( c || d ):
  d.result = 5
  c: status 3 (0 finished, 1 canceled, 2 terminated, 3 active)
  d: status 0 (0 finished, 1 canceled, 2 terminated, 3 active)
  c.result = { 0, 0 }
  c after a later await = { 7, 12 } (status 0)
terminate e; -> status 1 (canceled)
```

## What it demonstrates

| Feature | Where |
| :-- | :-- |
| `await ( a && b )` — all-of | `run()`: drives `alpha` to completion, then `beta`; both results readable |
| `await ( a || b )` — any-of | `run()`: `c` against `d`; stops as soon as one is done, the other stays `active` |
| a **struct** in the awaited promise `a` | `alpha` returns `work` by value; `a.result.a` / `a.result.b` are read after the await |
| resuming a left-behind coroutine | `run()`: `await ( c )` after the `||` continues `c` from its last `yield` |
| `yield` / `return` | `alpha` suspends twice, `beta` once, `gamma` three times |
| a local hoisted across a suspension | `alpha`'s `work w` is live across both `yield`s, so the promise carries it (its constructor runs once, at the first step) |
| external cancel | `terminate e;` sets `e.cancel`; the next step turns it into status `canceled` |
| `#[export]` / C `main` | `#[export("main")] int run()` becomes the C `main` |

## The promise

A `#[coro]` function `f` is emitted as a context struct plus two functions:

```c
struct Cxo_<f> {
    void *resume;            // where to continue (`&&label`)
    volatile int cancel;     // set by `terminate p;`
    Cx__CoroStatus status;   // 0 finished, 1 canceled, 2 terminated, 3 active
    <ret> result;            // the function's return type
    <params + hoisted locals>
};

void Cxo_<f>__step(struct Cxo_<f> *__cx_coro);  // resumes once
struct Cxo_<f> <f>(<params>);                   // returns a fresh promise
```

Any status but `active` means the coroutine is done, which is what completes the
`await`. `await ( p )` lowers to `while (p.status == CX_CORO_ACTIVE)
Cxo_<f>__step(&p);`, so a caller is an ordinary C loop — no threads, no
scheduler, fully deterministic.

## Notes

* `await` takes a promise *variable* (`auto p = f(); await ( p );`), because the
  promise must outlive the suspensions. `await ( f() )` is rejected.
* `await` is a statement; `await ( a || b )` / `await ( a && b )` are the any-of
  and all-of forms (left to right, no C short-circuit).
* `||` completes when the first side does and leaves the other side `active` —
  it is not a race and does not cancel anything. Await it later, or cancel it
  explicitly with `terminate p;`. A canceled coroutine never reaches its
  `return`, so its `result` stays zeroed.
* Only `*.cx` files under `tests/golden/` are picked up by `make test`; this
  directory is a standalone, *runnable* example.