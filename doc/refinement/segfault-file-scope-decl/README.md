# Bug: a file-scope declaration segfaults `cx build`

Roadmap: *Diagnostics, docs and tooling* → **Bug — file-scope declaration
segfaults**. Root cause is already written down in
[`../../roadmap.md`](../../roadmap.md) § *Refinement → Tooling / infrastructure*
(`collect.c` passes `n->name` to `symbol_new`, but a declaration's name lives on
its declarator child).

## What happened

The session's first working-source attempt ended in `rc=139` with no output at
all. Four variants were then tested in a loop:

```
[uint32_t s_counter = 0;]   rc=139
[uint32_t s_counter;]       rc=139
[struct Blob s_blob;]       rc=1
[struct Blob s_blob = {0};] rc=1
```

The two `struct` forms report a normal parse error (`syntax error, unexpected
TYPE_NAME, expecting IDENT`); the two plain-C forms crash. A crash cannot be
distinguished from a bad source by the caller, so the session concluded "no
file-scope state" and moved every buffer, register poke and `SystemCoreClock`
into `raw { }` blocks owned by accessor functions — a workaround for what is
really a NULL dereference.

## Files

| file | origin | status in the session |
| :-- | :-- | :-- |
| `global_int.cx` | `tg.cx`, built by `printf 'import "probe.hx";\n\n%s\n\nint entry() { return 0; }\n'` | status 139 |
| `global_ptr.cx` | `/tmp/cxprobe/t3.cx` | status 139 |
| `global_ptr_from_raw.cx` | `/tmp/cxprobe/t1.cx` | status 139 |
| `ok_raw_only.cx` | `/tmp/cxprobe/t2.cx` | status 0, generated C printed |
| `probe.hx` | `/tmp/cxprobe/probe.hx` | shared header so the imports resolve |

`ok_raw_only.cx` is the contrast: the same buffer, declared inside `raw { }`,
transpiles. That is the shape the target ended up using everywhere.

## What to expect when fixed

A diagnostic for a form the parser does not support, not a signal. `int x = 1;`
is valid C, and a transpiler that advertises C compatibility must either accept
it or say why not.
