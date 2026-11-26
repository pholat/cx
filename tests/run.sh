#!/bin/sh
# Transpile every golden input and compile the result with the host compiler.
# Headers (.hx) are produced first so importing sources can #include them.
#
# Layout: `tests/golden/*.cx` / `*.hx` are single-file cases; a directory under
# `tests/golden/` (other than `std/`, which holds modules) is one multi-file
# case, e.g. `tests/golden/import_diamond/` — every header in it is built, then
# every source. `*.fail.<ext>` inputs are negative tests and are never built by
# the regular passes: `x.fail.cx` must fail, and when a sibling `x.fail.err`
# exists its content is the expected stderr byte-for-byte.
#
# Usage:
#   sh tests/run.sh                 transpile + compile every golden input
#   sh tests/run.sh save            write every cx output to tests/reference-output/
#   sh tests/run.sh compare         diff every cx output against tests/reference-output/
#
# `save` / `compare` capture `cx build <src>` stdout (paths relative to the repo
# root), so a single case can be checked by hand, e.g.
#   ./cx build tests/golden/hello.cx | diff tests/reference-output/hello.c - && echo ok
set -e

root=$(cd "$(dirname "$0")/.." && pwd)
cd "$root"

cx="$root/cx"
golden="tests/golden"
ref="tests/reference-output"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Normalise the mode argument.
mode=${1:-run}
case "$mode" in
    run|save|compare) ;;
    --save-ref)    mode=save ;;
    --compare-ref) mode=compare ;;
    *) echo "unknown option: $mode" >&2; exit 2 ;;
esac

[ -x "$cx" ] || { echo "cx binary not found; run 'make' first" >&2; exit 1; }

# Reference stem for an input: its path under tests/golden without extension
# (`tests/golden/import_diamond/base.hx` -> `import_diamond/base`).
stem() { p=${1#"$golden/"}; printf '%s' "${p%.*}"; }

fail=0
# Save or compare one input's `cx build` stdout.  $1=src $2=stem $3=ext
check_ref() {
    case "$mode" in
    save)
        mkdir -p "$ref/$(dirname "$2")"
        "$cx" build "$1" > "$ref/$2.$3"
        echo "  saved $2.$3"
        ;;
    compare)
        if ! "$cx" build "$1" > "$tmp/cmp.out" 2>"$tmp/cmp.err"; then
            echo "  $2.$3: cx failed"; cat "$tmp/cmp.err" >&2; fail=1
        elif diff -u "$ref/$2.$3" "$tmp/cmp.out" > "$tmp/cmp.diff"; then
            echo "  $2.$3: ok"
        else
            echo "  $2.$3: DIFFERS"; cat "$tmp/cmp.diff"; fail=1
        fi
        ;;
    esac
    return 0
}

# --- reference catalog: save / compare --------------------------------------
if [ "$mode" = save ] || [ "$mode" = compare ]; then
    if [ "$mode" = save ]; then
        rm -rf "$ref"
        mkdir -p "$ref"
    elif [ ! -d "$ref" ]; then
        echo "no reference catalog at $ref; run 'sh tests/run.sh save' first" >&2
        exit 1
    fi

    # Headers first (top-level, `std/`, and multi-file case directories), then
    # sources.
    for src in "$golden"/*.hx "$golden"/*/*.hx; do
        [ -e "$src" ] || continue
        case "$src" in *.fail.hx) continue ;; esac
        check_ref "$src" "$(stem "$src")" h
    done
    for src in "$golden"/*.cx "$golden"/*/*.cx; do
        [ -e "$src" ] || continue
        case "$src" in *.fail.cx) continue ;; esac
        check_ref "$src" "$(stem "$src")" c
    done

    if [ "$mode" = save ]; then
        echo "reference: saved to $ref"
    elif [ "$fail" -ne 0 ]; then
        echo "reference: MISMATCH" >&2
        exit 1
    else
        echo "reference: OK"
    fi
    exit 0
fi

# --- default: transpile + compile -------------------------------------------
CC=${CC:-cc}
inc_klib="-I$root/submodules/klib"

# 1. Build every header (top-level, `std/`, and case directories) first, so a
#    header that imports another one has it on disk when it is syntax-checked.
for src in "$golden"/*.hx "$golden"/*/*.hx; do
    [ -e "$src" ] || continue
    case "$src" in *.fail.hx) continue ;; esac
    name=$(stem "$src")
    echo "== $name (header)"
    mkdir -p "$tmp/$(dirname "$name")"
    "$cx" build "$src" -o "$tmp/$name.h"
done

# 2. Syntax-check the generated headers (each with its own directory on the
#    include path, so `#include "base.h"` resolves).
for h in "$tmp"/*.h "$tmp"/*/*.h; do
    [ -e "$h" ] || continue
    $CC -std=gnu11 -Wall -Wextra -I"$(dirname "$h")" -I"$tmp" $inc_klib \
        -fsyntax-only -x c "$h"
done

# 3. Transpile every source (`*.fail.cx` are negative tests, checked below).
for src in "$golden"/*.cx "$golden"/*/*.cx; do
    [ -e "$src" ] || continue
    case "$src" in *.fail.cx) continue ;; esac
    name=$(stem "$src")
    echo "== $name"
    mkdir -p "$tmp/$(dirname "$name")"
    "$cx" build "$src" -o "$tmp/$name.c"
done

# 4. Negative tests: `cx build` must report an error, exit non-zero, keep
#    stdout empty (diagnostics are stderr only) and end with the failure
#    summary. With a sibling `x.fail.err` the whole stderr is compared.
for src in "$golden"/*.fail.cx "$golden"/*/*.fail.cx; do
    [ -e "$src" ] || continue
    echo "== $(basename "$src") (expected error)"
    if "$cx" build "$src" >"$tmp/neg.out" 2>"$tmp/neg.err"; then
        echo "expected '$src' to fail, but it succeeded" >&2
        exit 1
    fi
    if [ -s "$tmp/neg.out" ]; then
        echo "diagnostics leaked to stdout for '$src':" >&2
        cat "$tmp/neg.out" >&2
        exit 1
    fi
    if ! tail -n1 "$tmp/neg.err" | \
         grep -qE '^cx: ([0-9]+ error\(s\)|build failed) — no output written$'; then
        echo "missing the failure summary for '$src':" >&2
        cat "$tmp/neg.err" >&2
        exit 1
    fi
    expected=${src%.cx}.err
    if [ -e "$expected" ]; then
        if ! diff -u "$expected" "$tmp/neg.err"; then
            echo "stderr does not match '$expected'" >&2
            exit 1
        fi
    elif ! grep -qE "does not implement trait|does not name a method" \
              "$tmp/neg.err"; then
        echo "unexpected diagnostic for '$src':" >&2
        cat "$tmp/neg.err" >&2
        exit 1
    fi
done

# 5. `cx build` failure contract, the part a pipeline can observe: a failing
#    build leaves no `-o` artefact (a stale one from an earlier run is removed)
#    and a successful one writes the file and nothing to stdout.
echo "== cli failure contract"
stale="$tmp/cli-artefact" # deliberately not `*.c`: kept out of the compile pass
printf 'stale output from an earlier build\n' > "$stale"
if "$cx" build "$golden/import_diagnostic/entry.fail.cx" -o "$stale" \
        >"$tmp/cli.out" 2>"$tmp/cli.err"; then
    echo "expected the broken import to fail" >&2
    exit 1
fi
[ ! -s "$tmp/cli.out" ] || { echo "diagnostics leaked to stdout" >&2; exit 1; }
[ ! -e "$stale" ] || { echo "a stale -o artefact was left behind" >&2; exit 1; }
tail -n1 "$tmp/cli.err" | grep -q "no output written" || {
    echo "missing the failure summary" >&2; cat "$tmp/cli.err" >&2; exit 1; }
if ! "$cx" build "$golden/global_var.cx" -o "$stale" \
        >"$tmp/cli.out" 2>"$tmp/cli.err" || [ ! -s "$stale" ] ||
        [ -s "$tmp/cli.out" ]; then
    echo "a successful build must write -o and nothing to stdout" >&2
    cat "$tmp/cli.err" >&2
    exit 1
fi

# 6. Compile each generated source (no linkage; imports resolve via -I).
for c in "$tmp"/*.c "$tmp"/*/*.c; do
    [ -e "$c" ] || continue
    $CC -std=gnu11 -Wall -Wextra -I"$(dirname "$c")" -I"$tmp" $inc_klib \
        -c "$c" -o "${c%.c}.o"
done

# 7. Capability document: the generated table matches the grammar, `cx features`
#    and `cx features --json` agree, and every diagnosed feature id is diagnosed.
echo "== capability document"
sh tests/caps/check.sh

echo "golden: OK"
