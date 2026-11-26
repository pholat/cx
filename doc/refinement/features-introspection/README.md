# Tooling: `cx features --json`

Roadmap: *Diagnostics, docs and tooling* → **Tooling — `cx features --json`**.

## The gap

`cx --help` is the whole discoverable surface:

```
Cx 0.1.0 - C extension transpiler

usage:
  cx build  <file.cx|file.hx> [-o <out.c>] [-g]
  cx expand <file.cx|file.hx>
  cx dump   <file.cx|file.hx>
  cx compdb <dir|file.c>... [--include DIR]... [--cc CC] [--std STD]
  cx new-feature <name>
  cx lsp
  cx --version
```

Nothing answers "will this construct parse?". The session answered it 60-odd
times by writing a probe file and compiling it — see
[`../limits-undocumented/`](../limits-undocumented/), where the cost is
enumerated.

## What would have replaced the probing

A stable, versioned, machine-readable capability document:

```
$ cx features --json
{
  "version": "0.1.0",
  "statements": { "for_no_decl_in_init": true, "for_incr_postfix": false, ... },
  "expressions": { "compound_assign": ["+=", "-=", "*=", "/=", "%="],
                   "conditional": true, "comma": false, ... },
  "lexer": { "hex_literal": false, "int_suffix": false, "char_escape": ... },
  "declarations": { "file_scope_var": false, "array_type": false,
                    "anonymous_struct_typedef": false, "void_param_list": false },
  "known_crashes": ["file-scope var declaration (collect.c)"]
}
```

The list must be derived from the grammar/lexer tables rather than
hand-maintained, otherwise it drifts the moment a construct is added.

Second, cheaper half: `cx check <file>` — parse only, exit status only, no
output. That is the primitive a probe loop needs; today it is `cx build -o
/dev/null` plus quoting, and `-o` has to be writable.

## Acceptance sketch

- `cx features` (human) and `cx features --json` (stable keys) print the same
  facts.
- A construct listed as unsupported produces, when used, a diagnostic naming the
  same feature id.
- The document is generated from the parser tables, and a test fails when a
  grammar change is not reflected.
