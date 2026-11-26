#!/usr/bin/env python3
"""Generate `src/caps/caps_gen.h` from the grammar.

`cx features` / `cx features --json` must answer "will this construct parse?"
without a probe loop, and it must not drift the moment the grammar changes.
So every entry is derived here from `grammar/parser.y` and `grammar/lexer.l`
rather than written by hand:

  supported = the grammar has the rule for it, unless the rule is tagged
              `UNSUPPORTED <feature id>` (i.e. the parser recognises the
              construct only to reject it), in which case it is not.

The tag is the single source of truth on both sides: it lives next to the rule
that emits the diagnostic, and it is what this script reads, so the document and
the diagnostic cannot disagree. The grammar's identity (a hash of both files) is
embedded too, and `tests/caps/check.sh` re-runs this script and diffs the result,
so a grammar edit that is not reflected in the document fails a test.

Usage:  python3 tools/gen_caps.py > src/caps/caps_gen.h
"""

import hashlib
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(rel):
    with open(os.path.join(ROOT, rel), "r", encoding="utf-8") as fh:
        return fh.read()


LEXER = read("grammar/lexer.l")
PARSER = read("grammar/parser.y")
GRAMMAR = LEXER + "\n" + PARSER


def in_lexer(pattern):
    """Does the lexer have a rule matching `pattern`?"""
    return re.search(pattern, LEXER, re.M) is not None


def in_parser(pattern):
    """Does the grammar have a rule matching `pattern`?"""
    return re.search(pattern, PARSER, re.M) is not None


def unsupported(feature_id):
    """Is the construct tagged `UNSUPPORTED <feature_id>` in the grammar?"""
    return re.search(r"UNSUPPORTED[ \t]+" + re.escape(feature_id), GRAMMAR) is not None


entries = []  # (id, JSON value string, diagnostic, detail)


def add(feature_id, present, detail):
    """A boolean construct: `present` when the grammar has the rule (and has not
    tagged it UNSUPPORTED)."""
    supported = bool(present) and not unsupported(feature_id)
    entries.append((feature_id, "true" if supported else "false",
                    1 if unsupported(feature_id) else 0, detail))


def add_raw(feature_id, value, diagnostic, detail):
    """An entry whose value is not a plain boolean (e.g. the list of accepted
    compound-assignment operators)."""
    entries.append((feature_id, value, diagnostic, detail))


# --------------------------------------------------------------------- lexer
add("lexer.string_literal", in_lexer(r"return STRING_LITERAL"),
    "double-quoted string literals are lexed")
add("lexer.string_escape", in_lexer(r'\[\^"\\\\\]'),
    r"\ escapes inside a string literal are lexed")
add("lexer.int_literal", in_lexer(r"return INT_LITERAL"),
    "decimal integer literals are lexed")
add("lexer.hex_literal", in_lexer(r"0\[xX\]"),
    "0x... hex integer literals are lexed and passed through as written")
add("lexer.octal_literal", in_lexer(r"\{DIGIT\}\+"),
    "0... is lexed as an integer and passed through, so C reads it as octal")
add("lexer.int_suffix", in_lexer(r"\{DIGIT\}\+\[uUlL\]"),
    "integer suffixes (4U, 1L, 0xFFu) are lexed and passed through")
# The char-literal rule starts at column 0 with the pattern `'(\\.`, so the
# probe is that literal prefix (escaped) rather than a hand-written regex.
add("lexer.char_literal", in_lexer("^" + re.escape("'(\\\\.")),
    "character literals 'c' (with escapes) are lexed and passed through as int")
add("lexer.float_literal", in_lexer(r"\{DIGIT\}\+\\\.\{DIGIT\}"),
    "floating-point literals (3.5, 1e3, 2.0f) are lexed and typed double")

# --------------------------------------------------------------- expressions
# The compound-assignment family the lexer knows, split into the supported set
# (accepted) and the bitwise/shift set (recognised only to name the feature).
COMPOUND = ["+=", "-=", "*=", "/=", "%="]
BITWISE = ["|=", "&=", "^=", "<<=", ">>="]


def lexes_op(op):
    return in_lexer(re.escape('"%s"' % op))


compound = [op for op in COMPOUND if lexes_op(op)]
bitwise_ok = all(lexes_op(op) for op in BITWISE) and not unsupported(
    "expressions.bitwise_compound_assign")
add_raw("expressions.compound_assign", json.dumps(compound + (BITWISE if bitwise_ok else [])),
        0, "compound assignment operators the parser accepts")
add("expressions.bitwise_compound_assign", bitwise_ok,
    "|= &= ^= <<= >>= are parsed and emitted as written")
add("expressions.conditional", in_parser(r"'\?'"),
    "the `c ? a : b` conditional is parsed")
add("expressions.comma", in_parser(r"expr ',' expr"),
    "the comma operator is not parsed")

# ---------------------------------------------------------------- statements
for feature_id, pattern, detail in [
    ("statements.if_else", r'"if"', "if / else"),
    ("statements.while", r'"while"', "while"),
    ("statements.do_while", r'"do"', "do ... while"),
    ("statements.for", r'"for"', "for"),
    ("statements.switch", r'"switch"', "switch / case / default"),
    ("statements.goto_label", r'"goto"', "goto and labels"),
    ("statements.break_continue", r'"break"', "break / continue"),
    ("statements.return", r'"return"', "return"),
]:
    add(feature_id, in_lexer(pattern), detail)

for_rule = re.search(r"FOR '\(.*?'\)' stmt", PARSER, re.S)
for_rule = for_rule.group(0) if for_rule else ""
add("statements.declaration_in_for_init", "one_decl" in for_rule or "var_decl" in for_rule,
    "for (int i = 0; ...) — the for-init clause takes an expression, not a declaration")
add("statements.for_postfix_incr", "expr_opt" in for_rule and in_parser(r"expr INC %prec POSTFIX"),
    "i++ is accepted in a for-increment clause")

# -------------------------------------------------------------- declarations
add("declarations.file_scope_var", in_parser(r"\|\s*var_decl"),
    "int x = 1; at file scope")
add("declarations.const", in_lexer(r'"const"'),
    "the const qualifier")
add("declarations.typedef_written_in_cx", in_lexer(r'"typedef"'),
    "typedef T name; written in cx registers the name as a type")
add("declarations.array_type", in_parser(r"declarator '\['"),
    "T x[N] / T x[] array declarators, array parameters and array fields")
add("declarations.anonymous_struct_typedef", in_parser(r"TYPEDEF STRUCT"),
    "typedef struct { ... } T; — name the struct and add a separate typedef")
add("declarations.void_param_list", in_parser(r"^\s*\| VOID\s*$"),
    "f(void) — a zero-parameter list is spelled f()")
add("declarations.struct_type_spelling", in_parser(r"STRUCT TYPE_NAME"),
    "the C `struct T x` spelling is accepted; `T x` stays the Cx form")
add("declarations.storage_class", in_lexer(r'"static"'),
    "static / extern / inline storage-class keywords")
add("declarations.c_typedef_from_include", in_lexer(r"prelude[^\n]*cx_typeset_add"),
    "a type from an #include'd header is not known to cx; declare types in cx "
    "or keep them in raw")

# --------------------------------------------------------------------- emit
digest = hashlib.sha256(GRAMMAR.encode("utf-8")).hexdigest()[:16]


def cstr(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


out = sys.stdout
out.write("/* Generated by tools/gen_caps.py from grammar/{lexer.l,parser.y}.\n")
out.write(" * Do not edit: run `python3 tools/gen_caps.py > src/caps/caps_gen.h`.\n")
out.write(" * `tests/caps/check.sh` fails when this file is stale. */\n")
out.write('#define CX_CAPS_GRAMMAR_HASH "sha256:%s"\n\n' % digest)
out.write("static const CxCap cx_caps_generated[] = {\n")
for feature_id, value, diagnostic, detail in entries:
    out.write("    {%s, %s, %d, %s},\n"
              % (cstr(feature_id), cstr(value), diagnostic, cstr(detail)))
out.write("};\n")
