#!/bin/sh
# Capability document tests (`make test` runs this through tests/run.sh; use
# `make caps-test` for the inner loop).
#
#   1. src/caps/caps_gen.h is exactly what tools/gen_caps.py derives from
#      grammar/{lexer.l,parser.y} — so a grammar edit that is not reflected in
#      the capability document fails here instead of drifting silently;
#   2. `cx features` and `cx features --json` print the same table;
#   3. every feature id the document says is diagnosed, is: a probe using the
#      construct fails `cx check` (stdout empty) with a diagnostic naming the id.
set -e

root=$(cd "$(dirname "$0")/../.." && pwd)
cd "$root"
cx="$root/cx"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

[ -x "$cx" ] || { echo "cx binary not found; run 'make' first" >&2; exit 1; }

# 1. The generated table is in sync with the grammar. --------------------------
python3 tools/gen_caps.py > "$tmp/caps_gen.h"
if ! diff -u src/caps/caps_gen.h "$tmp/caps_gen.h"; then
    echo "caps: src/caps/caps_gen.h is stale — regenerate it:" >&2
    echo "    python3 tools/gen_caps.py > src/caps/caps_gen.h" >&2
    exit 1
fi
echo "caps: the generated table matches the grammar"

# 2. The human report and `--json` are the same facts. ------------------------
"$cx" features > "$tmp/features.txt"
"$cx" features --json > "$tmp/features.json"
python3 - "$tmp/features.json" "$tmp/features.txt" "$tmp/diag_ids" <<'PY'
import json
import sys

data = json.load(open(sys.argv[1]))
text = open(sys.argv[2]).read()
META = {"version", "grammar", "core_features", "diagnostics", "known_crashes"}

keys = 0
for group, body in data.items():
    if group in META:
        continue
    if not isinstance(body, dict):
        print("caps: group '%s' is not an object" % group, file=sys.stderr)
        sys.exit(1)
    for key in body:
        keys += 1
        if key not in text:
            print("caps: '%s.%s' is in --json but not in the human report"
                  % (group, key), file=sys.stderr)
            sys.exit(1)
if keys == 0:
    print("caps: --json has no capability groups", file=sys.stderr)
    sys.exit(1)

# A diagnosed id must name an unsupported entry, and appear in the report.
for fq in data["diagnostics"]:
    group, _, key = fq.partition(".")
    if data.get(group, {}).get(key) is not False:
        print("caps: '%s' is listed as diagnosed but is not 'false'" % fq,
              file=sys.stderr)
        sys.exit(1)
    if fq not in text:
        print("caps: '%s' is diagnosed but the human report omits it" % fq,
              file=sys.stderr)
        sys.exit(1)

# The core ids must exist, be supported, and be named in the report.
if not data.get("core_features"):
    print("caps: --json names no core features", file=sys.stderr)
    sys.exit(1)
for fq in data["core_features"]:
    group, _, key = fq.partition(".")
    if data.get(group, {}).get(key) is not True:
        print("caps: core feature '%s' is not a supported entry" % fq,
              file=sys.stderr)
        sys.exit(1)
    if key not in text:
        print("caps: core feature '%s' is missing from the human report" % fq,
              file=sys.stderr)
        sys.exit(1)

with open(sys.argv[3], "w") as out:
    for fq in data["diagnostics"]:
        out.write(fq + "\n")
print("caps: %d keys, %d diagnosed features; --json and the human report agree"
      % (keys, len(data["diagnostics"])))
PY

# 3. Every feature the document says is supported is accepted. ---------------
# One probe per id (single line: "<id> <source>"): `cx check` must accept it
# silently, and the id must be documented as supported, so the loop also proves
# the document and the parser agree in the *positive* direction — a construct
# that stops parsing fails here instead of at a user's build. A diagnosed
# feature gets a second table below, with the same contract in reverse.
cat > "$tmp/supported" <<'SUPPORTED'
core.namespace namespace a { int x; }
core.trait trait T { int f(self); }
core.sm sm M { [*] -> done : go }
language.attributes #[inline] int f() { return 1; }
language.macro_rules macro_rules! none { () => { }; }
language.raii struct S { S() { } ~S() { } };
language.methods trait T { int f(self); } struct S { int x; implements T { int f(self) { return self->x; } } };
language.auto auto f() { return 1; }
language.enum_str #[str] enum Color { Red, Green = 4, Blue };
language.cast int f() { return cast[int](1); }
language.coro #[coro] int w() { yield 1; }
language.raw_block raw { int x; }
language.c_macro_passthrough FOO!(1);
language.import import "macro_lib.hx";
language.include #include <stddef.h>
lexer.hex_literal int f() { return 0x02; }
lexer.int_suffix int f() { return 4U; }
lexer.char_literal int f() { return 'a'; }
lexer.float_literal int f() { return 3.5; }
expressions.bitwise_compound_assign void f() { int x = 0; x |= 1; x &= 1; x ^= 1; x <<= 1; x >>= 1; }
declarations.array_type void f() { int a[4]; int b[]; int m[2][3]; (void)a; (void)b; (void)m; }
declarations.struct_type_spelling struct S { int x; };
SUPPORTED

# The one probe that needs a second file: `import` resolves relative to the
# source's directory, so the imported header lives next to the probe.
printf 'int lib_var;\n' > "$tmp/macro_lib.hx"

python3 - "$tmp/features.json" "$tmp/supported" <<'PY'
import json
import sys

data = json.load(open(sys.argv[1]))
for line in open(sys.argv[2]):
    fq = line.split()[0] if line.strip() else ""
    if not fq:
        continue
    group, _, key = fq.partition(".")
    if data.get(group, {}).get(key) is False:
        print("caps: '%s' has a probe but is documented as unsupported" % fq,
              file=sys.stderr)
        sys.exit(1)
PY

while read -r id probe; do
    [ -n "$id" ] || continue
    if [ -z "$probe" ]; then
        echo "caps: no probe for supported feature '$id' — add one to" >&2
        echo "      tests/caps/check.sh (a line: '$id <source>')" >&2
        exit 1
    fi
    printf '%s\n' "$probe" > "$tmp/probe.cx"
    if ! "$cx" check "$tmp/probe.cx" > "$tmp/probe.out" 2> "$tmp/probe.err"; then
        echo "caps: '$id' is documented as supported, but this was rejected:" >&2
        printf '      %s\n' "$probe" >&2
        cat "$tmp/probe.err" >&2
        exit 1
    fi
    if [ -s "$tmp/probe.out" ]; then
        echo "caps: 'cx check' wrote to stdout" >&2
        cat "$tmp/probe.out" >&2
        exit 1
    fi
    echo "  $id: accepted"
done < "$tmp/supported"

# 4. Every diagnosed feature id is really diagnosed. ---------------------------
# One probe per id (single line: "<id> <source>"); a new diagnosed feature must
# bring its probe too, which the loop below enforces. Empty today: every
# construct the document used to list as rejected now parses.
cat > "$tmp/probes" <<'PROBES'
PROBES

while read -r id probe; do
    [ -n "$id" ] || continue
    if [ -z "$probe" ]; then
        echo "caps: no probe for diagnosed feature '$id' — add one to" >&2
        echo "      tests/caps/check.sh (a line: '$id <source>')" >&2
        exit 1
    fi
    printf '%s\n' "$probe" > "$tmp/probe.cx"
    if "$cx" check "$tmp/probe.cx" > "$tmp/probe.out" 2> "$tmp/probe.err"; then
        echo "caps: '$id' is documented as rejected, but this parsed:" >&2
        printf '      %s\n' "$probe" >&2
        exit 1
    fi
    if [ -s "$tmp/probe.out" ]; then
        echo "caps: 'cx check' wrote to stdout" >&2
        cat "$tmp/probe.out" >&2
        exit 1
    fi
    if ! grep -q "$id" "$tmp/probe.err"; then
        echo "caps: the diagnostic for '$id' does not name it:" >&2
        cat "$tmp/probe.err" >&2
        exit 1
    fi
    echo "  $id: diagnosed"
done < "$tmp/diag_ids"

# `cx check` is parse-only: a clean file exits 0 and says nothing on stdout.
"$cx" check tests/golden/hello.cx > "$tmp/ok.out" 2> "$tmp/ok.err" || {
    echo "caps: 'cx check' rejected tests/golden/hello.cx" >&2
    cat "$tmp/ok.err" >&2
    exit 1
}
[ ! -s "$tmp/ok.out" ] || { echo "caps: 'cx check' wrote to stdout" >&2; exit 1; }

echo "caps: OK"
