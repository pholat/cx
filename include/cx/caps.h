#ifndef CX_CAPS_H
#define CX_CAPS_H

#include "cx/buf.h"
#include "cx/diag.h"
#include "cx/span.h"

/* The capability document — "what does this cx accept?".
 *
 * `cx --help` lists the subcommands; nothing there answers "will this construct
 * parse?", so the answer had to be learned by probing (`write a file, run
 * `cx build`, read the error`, once per construct). This table is the same
 * answer, machine-readable: one entry per construct, in its group, with a
 * stable key that doubles as the feature id in a diagnostic.
 *
 * The table opens with Cx's own constructs: the `core` group — namespaces,
 * static traits and `sm`, which are what the language is built around — then
 * the `language` group (RAII, attributes, `macro_rules!`, …), and only then
 * the C surface this front end accepts.
 *
 * The table is *generated* from `grammar/parser.y`, `grammar/lexer.l` and the
 * feature registry (`tools/gen_caps.py` -> `src/caps/caps_gen.h`), so it cannot
 * drift: a construct recognised only in order to be rejected is tagged
 * `UNSUPPORTED <feature id>` in the grammar itself, which is exactly what the
 * entry reports. `tests/caps/check.sh` fails when the generated table is stale
 * after a grammar change. */
typedef struct {
    const char *id;         /* "lexer.hex_literal" — stable key (group.key) */
    const char *value;      /* JSON value: "true", "false" or an array */
    int         diagnostic; /* 1 when using it reports a diagnostic naming `id` */
    int         core;       /* 1 for the features Cx is built around: the
                             * `core` group, named in the report's preamble and
                             * listed under `core_features` in
                             * `cx features --json` */
    const char *detail;     /* one-line human hint (`cx features`) */
} CxCap;

/* The generated table, in declaration order (grouped, stable). */
const CxCap *cx_caps_table(int *count);

/* The grammar the table was generated from (`sha256:...`), and the cx version.
 * Both go into the document so a consumer can pin the surface it probed. */
const char *cx_caps_grammar_hash(void);
const char *cx_caps_version(void);

/* Look up "group.key", or a bare key when it is unambiguous. NULL if unknown. */
const CxCap *cx_caps_find(const char *id);

/* 1 when `id` names a supported construct (an unknown id counts as supported:
 * a construct the table does not know is not a rejection). */
int cx_caps_supported(const char *id);

/* Print the document. `cx features` / `cx features --json`. */
void cx_caps_text(CxBuf *out);
void cx_caps_json(CxBuf *out);

/* Report an unsupported construct. The message names the feature id so the
 * reader can look the row up in `cx features --json` (and a capability loop can
 * match on it). */
void cx_caps_diag(CxDiagList *diags, CxSpan span, const char *id,
                  const char *what);

#endif /* CX_CAPS_H */
