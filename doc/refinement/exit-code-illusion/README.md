# Bug: success and failure look the same in a pipeline

Roadmap: *Diagnostics, docs and tooling* → **Bug — success and failure look the
same in a pipeline**.

## What happened

`cx build` exits 1 on a parse error — but only when it is not piped. The session
wrapped almost every invocation as

```sh
timeout 20 ../cx/cx build x.cx -o x.c 2>&1 | head -3; echo "[done rc=$?]"
```

which reports `head`'s status. Both forms appear in the transcript:

| command | printed |
| :-- | :-- |
| `cx build fp.hx -o fp.h; echo "hx rc=$?"; cx build fp.cx -o fp.c; echo "cx rc=$?"` | `hx rc=1`, `cx rc=1` |
| `cx build c9.cx -o c9.c 2>&1\|head -3; echo "[single-line rc=$?]"` | `c9.cx:7:25: error: syntax error…` then `rc=0` |
| `cx build c8.cx -o c8.c 2>&1\|head -3; echo "[defines-first rc=$?]"` | error line then `rc=0` |
| `cx build c3.cx -o c3.c 2>&1\|head -3; echo "[no-import done]"` | error line, no status at all |
| `cx build probe.cx -o probe.c; echo "rc=$?"` (unpiped) | `rc=139` — correct |

So the tool's status is right and the caller's idiom hides it. What is missing is
a signal that cannot be misread: an `error:` line and a zero status arriving
together is exactly the ambiguity that made the session re-check whether an
output file had been produced, more than once.

## Related observation

A bisection harness in the session captured `capture_output().stdout` only and
printed `FAIL … []` for ten consecutive failing prefixes — because the
diagnostics go to stderr. Any consumer that reads one stream gets silence on
failure.

## Suggested expectations

- Diagnostics on `stderr` only; nothing on `stdout` except generated code.
- A final line on failure, e.g. `cx: 3 error(s), no output written`.
- Never create or leave `-o` on failure (the session never observed a partial
  output, so this only needs stating and testing).
- [`../../integration.md`](../../integration.md) showing the unpiped invocation
  (`cx build x.cx -o x.c; echo $?`) so scripts copy the right shape.
