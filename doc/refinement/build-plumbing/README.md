# Refinement: transpile-step plumbing friction

Roadmap: *Diagnostics, docs and tooling* → **Refinement — build plumbing
friction**.

All four items are from wiring a Meson target that transpiles `.cx`/`.hx` with
`cx` and compiles the result for `arm-none-eabi-gcc`. None is wrong in
isolation; together they are a page of boilerplate every consumer of `cx`
re-derives, and each one cost a configure/build cycle to discover.

## 1. `custom_target` output cannot contain a path segment

```
target-cx/meson.build:23:10: ERROR: custom_target keyword argument "output"
Output 'autogen/generated_types.c' must not contain a path segment.
```

The natural layout (generated sources in a subdirectory of the build dir) cannot
be expressed, so generated files land flat next to the transpiled `.c` files and
every consumer has to reconcile the two naming schemes.

## 2. A relative `find_program` path does not resolve

```
Program ../cx/cx found: NO
target-cx/meson.build:43:5: ERROR: Program '../cx/cx' not found or not executable
```

`../cx/cx` is relative to the *current working directory*, not the source root.
The fix in the session was `meson.project_source_root() / '..' / 'cx' / 'cx'`
plus a `cx_bin` option — three lines of glue that every consumer will write.

## 3. Generated `sm` guards always warn

```
usb.cx: In function 'has_rx':
usb.cx:249:32: warning: unused parameter 'from' [-Wunused-parameter]
usb.cx:249:49: warning: unused parameter 'to' [-Wunused-parameter]
usb.cx:249:64: warning: unused parameter 'event' [-Wunused-parameter]
```

A guard is `int (*)(Machine *m, Machine::State from, Machine::State to,
Machine::Event event)` by construction, and almost every guard reads only `m`.
The target had to add `-Wno-unused-parameter` to its own `c_args` after a clean
build had already been reached, because the warnings only appeared when the
`sm` sources were compiled for the first time.

## 4. A paired `.hx`/`.cx` includes its own header twice

Generated `frame_parser.c` begins:

```c
#include "frame_parser.h"
#include "base.h"
#include "frame_parser.h"
```

i.e. the pairing emit plus the `import "frame_parser.hx";` in the `.cx`. Harmless
under an include guard, noisy in a diff, and it hides a real duplicate if one
ever appears.

## 5. Link-time noise

Every build prints eight newlib warnings:

```
warning: _close is not implemented and will always fail
… _fstat … _getpid … _isatty … _kill … _lseek … _read … _write
```

They are expected with `-nostdlib -lnosys` plus a handful of stubs, but they
bury the one line that matters. The session filtered them on every compile with
`grep -E 'error|FAILED|Memory region|FLASH:|RAM:'`.

## Suggested expectations

- A documented `cx-transpile` Meson snippet (the rule, the `-I` set, the flag
  list) in [`../../integration.md`](../../integration.md) — or a
  `meson.build`/`CMakeLists.txt` fragment the consumer can include.
- Generated `sm` callbacks either cast the unused parameters in the emitted
  body, or the generated header carries the pragma.
- One include per header in the paired emit.
- `custom_target` guidance: emit flat names (`cx_<name>.c`) so a subdirectory is
  not needed.
