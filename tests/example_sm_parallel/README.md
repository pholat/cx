# Runnable nested, parallel state-machine example

A split, runnable example of the Cx **`sm`** (state machine) syntax with
**nested** (`state run:`) and **parallel** (`| { … }`) states: `sm.hx` declares
the machine, `sm.cx` supplies its implementation (a body-less `sm Machine;`
reference — the transition table is written once, in the header), `calls.cx`
holds the callbacks, and `example_sm_parallel.cx` wires the app. The build
writes all generated files into `build/`.

```text
example_sm_parallel.cx + calls.cx + sm.cx + calls.hx + sm.hx  --cx build-->  build/example_sm_parallel.c + build/calls.c + build/sm.c  --cc-->  build/example_sm_parallel.out
```

## Build & run

```sh
make            # build the generated headers, C files and build/example_sm_parallel.out
make run        # build then execute
make c          # build the generated C files only
```

`cx` must be built first (`make` in the repository root).

Expected output:

```text
machine with can_stop() = 1:
  send start (enter composite run, both regions active):
    action log_start: entry -> run (start)
  send play (region 1 -> playing):
    action log_play: entry -> playing (play)
  send capture (region 2 -> listening):
    action log_capture: entry -> listening (capture)
  send stop (guard = 1):
    guard can_stop: playing -> entry (stop) -> 1
    action log_stopped: playing -> entry (stop)
    action log_done: listening -> entry (stop)
  send finish (leave composite run):
    action log_finish: run -> entry (finish)
    action log_finish: run -> entry (finish)
  send stop in entry (unmatched -> [any]):
    action log_unexpected: entry -> entry (stop)
  final state = entry

machine with can_stop() = 0 (guard fails, so the fallback runs):
  send start (enter composite run, both regions active):
    action log_start: entry -> run (start)
  send play (region 1 -> playing):
    action log_play: entry -> playing (play)
  send capture (region 2 -> listening):
    action log_capture: entry -> listening (capture)
  send stop (guard = 0):
    guard can_stop: playing -> entry (stop) -> 0
    action log_wont_stop: playing -> entry (stop)
    action log_done: listening -> entry (stop)
  send finish (leave composite run):
    action log_finish: run -> entry (finish)
    action log_finish: run -> entry (finish)
  send stop in entry (unmatched -> [any]):
    action log_unexpected: entry -> entry (stop)
  final state = entry
```

## What it demonstrates

| Feature | Showed by |
| :-- | :-- |
| `sm` machine | `sm Machine { … }` with `[*]` entry, `[any]` fallback and `[current]` |
| composite state | `state run:` — a named state that is a member of `Machine::State` and contains substates |
| parallel regions | the two `\| { … }` blocks under `run`; both are active at once, so one event reaches each |
| nested dispatch | an event is tried deepest-first and bubbles up through the parents, so `run` can handle an event its active substates did not |
| Cx-qualified enums | `Machine::State` / `Machine::Event` in callback signatures; `Machine::event::start` for events |
| `#[str]` names | explicit `#[str] enum Machine::State;` / `#[str] enum Machine::Event;` markers opt in to `Machine::State::c_str(...)` / `Machine::Event::c_str(...)`, used in the `printf` lines (names, not numbers) |
| guards + actions | assigned on the struct (`m.guard_can_stop = can_stop;`) |
| first matching transition | region 1 has two `stop` rows (a guarded one, then an unguarded fallback): exactly one of `log_stopped` / `log_wont_stop` runs |
| full callback context | every guard/action gets the machine, the **`from`** state, the **`to`** state and the **event** (all typed enums); `m->ctx` is the `void *` user context |
| C interop | `#include <stdio.h>` + `printf`, `#[export("main")]` for the C `main` |

## Notes

* `sm.hx` declares the machine (enums, struct, prototypes) and `sm.cx`
  implements it: it `import`s the header and repeats only the `sm Machine;`
  reference, so the transition table lives in one place. `calls.cx` contains the
  callbacks. `make` writes the generated headers, C files and executable into
  `build/`.
* A hierarchical machine adds `unsigned long long active`, an **active-state
  bitset** (one bit per state), since parallel regions can be active at once.
  `get_state()` returns a *representative* active state (the most recently
  entered named state), not the full set.
* **Parallel dispatch is per region.** `send finish` prints `log_finish` twice
  because both regions are active and each bubbles the event up to the composite
  `run`, which handles it. Likewise `send stop` prints one action per region
  (`log_stopped` for region 1, `log_done` for region 2).
* The guard `can_stop` gates only region 1's `playing -> [*] : stop [can_stop]`:
  when it fails, control falls through to region 1's unguarded
  `playing -> [*] : stop` fallback (`log_wont_stop`), so exactly one of the two
  runs — the documented **first matching transition** rule, identical to a flat
  machine. Region 2 still reacts to the same event independently. The
  `[any] -> [current]` row logs the final `stop` once the machine is back in the
  top-level entry, where nothing else matches.
* The `#[str] enum Machine::State;` / `Machine::Event;` markers appear in both
  `sm.hx` (they make the header declare the `c_str` prototypes) and `sm.cx` (they
  emit the definitions), since a header can't hold a definition.
* The machine's generated C names use cx-style `__` sub-namespacing, but the
  `.cx` file uses the Cx spellings: states `Machine::State`
  (`Machine__State`), events `Machine::Event` (`Machine__Event`), event
  constants `Machine::event::<e>` (`Machine__event__<e>`), states
  `Machine::state::<s>` (`Machine__state__<s>`), guard/action fields
  `guard_<g>` / `action_<a>`, and the API `Machine__init` / `__reset` /
  `__get_state` / `__process_event`.
* `m.init(&allowed)`, `m.process_event(…)` and `m.get_state()` are `.`-method
  calls; the transpiler lowers them to the associated `Machine__…` functions.
* Events are enum constants and cannot be assigned; only guards and actions are
  assignable callbacks.
