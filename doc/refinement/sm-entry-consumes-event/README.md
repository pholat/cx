# `sm`: the entry pseudo-state swallows the first event

Roadmap: *Diagnostics, docs and tooling* → **`sm`: the entry pseudo-state
swallows the first event**. Class: undocumented semantics, not a crash.

## The generated shape

`Name__init()` leaves the machine in `Name__state__entry`. Then
`Name__process_event()` ends with an unconditional block — see
[`generated_entry_block.c`](./generated_entry_block.c), transcribed from the
session's generated `fp.c`:

```c
    if (m->state == Fp__state__entry) {
        {
            m->state = Fp__state__wait_stx;
            return;
        }
    }
```

No `event ==` test, and it sits *after* every other state's transitions. So an
event dispatched while the machine is in `entry` is consumed by the entry move:
the machine advances to the entry target's state and the event goes no further.

[`../../language.md`](../../language.md) §17 describes `[*]` as "the entry
pseudo-state of the enclosing scope" and lists the transition syntax, but never
says what happens to the event that triggers the first move.

## Where it bit

The target's machine was written as:

```cxc
sm Usb {
    [*] -> boot
    boot -> service : tick / boot_hardware
    ...
}
```

The first `tick` is spent moving `entry → boot`. `boot_hardware` therefore runs
on the *second* tick. Nothing hangs, but the machine needs two wake-ups to boot
and the author cannot tell from §17 that this is expected.

The session wrote it down as "`[*] -> s` eats the triggering event" after
reading the generated C.

## Why it is not visible in the simple example

[`sm.hx`](./sm.hx) (verbatim from `tests/example_sm`) guards its entry
transition with an event — `[*] -> playing : start` — so the first event
(`finish`) is handled by `[any] -> [current]` and nothing is lost:

```
machine with can_stop() = 1:
  entry - send finish (no [*] handler):
    action log_unexpected: entry -> entry (finish)
  send start:
    action log_play: entry -> playing (start)
```

An unguarded, event-less `[*] -> boot` is the form where the cost appears, and
that form is not exercised by any example.

## Two ways to close it

- **Fire the entry transition from `init()`**, so the machine is in its first
  real state before any event arrives and no event is spent. This changes
  `[*]`-with-guard semantics (a guard that reads state has to be evaluated at
  init time) — needs a decision.
- **Keep the behaviour and document it** in §17, with the generated block above,
  so `[*] -> boot` is read as "the first event costs one wake-up".
