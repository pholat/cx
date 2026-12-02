/* The capability document (`cx features`, `cx features --json`).
 *
 * The table itself is generated from the grammar — see `include/cx/caps.h` and
 * `tools/gen_caps.py`; this file only groups it, prints it, and turns a feature
 * id into a diagnostic. */
#include "cx/caps.h"

#include <string.h>

#include "cx/cx.h" /* CX_VERSION */

#include "caps_gen.h" /* CX_CAPS_GRAMMAR_HASH, cx_caps_generated[] */

static int table_count(void) {
    return (int)(sizeof cx_caps_generated / sizeof cx_caps_generated[0]);
}

const CxCap *cx_caps_table(int *count) {
    if (count) *count = table_count();
    return cx_caps_generated;
}

const char *cx_caps_grammar_hash(void) { return CX_CAPS_GRAMMAR_HASH; }

const char *cx_caps_version(void) { return CX_VERSION; }

/* The key part of "group.key". */
static const char *cap_key(const char *id) {
    const char *dot = strchr(id, '.');
    return dot ? dot + 1 : id;
}

/* The group part of "group.key" (`length` bytes into `id`). */
static size_t cap_group_len(const char *id) {
    const char *dot = strchr(id, '.');
    return dot ? (size_t)(dot - id) : strlen(id);
}

const CxCap *cx_caps_find(const char *id) {
    if (!id) return NULL;
    for (int i = 0; i < table_count(); i++)
        if (strcmp(cx_caps_generated[i].id, id) == 0) return &cx_caps_generated[i];
    /* A bare key ("hex_literal") is accepted when it is unambiguous. */
    if (!strchr(id, '.')) {
        const CxCap *hit = NULL;
        for (int i = 0; i < table_count(); i++)
            if (strcmp(cap_key(cx_caps_generated[i].id), id) == 0) {
                if (hit) return NULL;
                hit = &cx_caps_generated[i];
            }
        return hit;
    }
    return NULL;
}

int cx_caps_supported(const char *id) {
    const CxCap *cap = cx_caps_find(id);
    if (!cap) return 1; /* unknown is not a rejection */
    return strcmp(cap->value, "false") != 0 && strcmp(cap->value, "[]") != 0;
}

void cx_caps_diag(CxDiagList *diags, CxSpan span, const char *id,
                  const char *what) {
    if (!diags) return;
    cx_error(diags, span, "%s is not supported (feature '%s')", what, id);
}

/* ------------------------------------------------------------------- text */

/* The `core` entries, comma-separated: "namespace, trait, sm". Named from the
 * table so the preamble and the rows cannot disagree. */
static void core_names(CxBuf *out, const CxCap *table, int n) {
    int first = 1;
    for (int i = 0; i < n; i++) {
        if (!table[i].core) continue;
        cx_buf_printf(out, "%s%s", first ? "" : ", ", cap_key(table[i].id));
        first = 0;
    }
}

void cx_caps_text(CxBuf *out) {
    int n = 0;
    const CxCap *table = cx_caps_table(&n);
    cx_buf_printf(out, "Cx %s — capability report (grammar %s)\n",
                  cx_caps_version(), cx_caps_grammar_hash());
    cx_buf_puts(out, "Core features of Cx — ");
    core_names(out, table, n);
    cx_buf_puts(out,
                " — are part of the language, not optional extensions;\n"
                "they head the list below.\n");
    cx_buf_puts(out, "Each key is the feature id a diagnostic names; "
                     "`cx features --json` is the same table.\n");

    const char *group = NULL;
    size_t group_len = 0;
    for (int i = 0; i < n; i++) {
        const CxCap *cap = &table[i];
        size_t len = cap_group_len(cap->id);
        if (!group || group_len != len || strncmp(group, cap->id, len) != 0) {
            group = cap->id;
            group_len = len;
            cx_buf_printf(out, "\n%.*s\n", (int)len, cap->id);
        }
        const char *value = strcmp(cap->value, "true") == 0 ? "yes"
                          : strcmp(cap->value, "false") == 0 ? "no"
                                                             : cap->value;
        const char *detail = cap->detail ? cap->detail : "";
        if (cap->diagnostic)
            cx_buf_printf(out, "  %-34s %-36s %s  [names '%s']\n",
                          cap_key(cap->id), value, detail, cap->id);
        else
            cx_buf_printf(out, "  %-34s %-36s %s\n",
                          cap_key(cap->id), value, detail);
    }

    cx_buf_puts(out, "\nknown_crashes\n  (none)\n");
}

/* ------------------------------------------------------------------- json */

void cx_caps_json(CxBuf *out) {
    int n = 0;
    const CxCap *table = cx_caps_table(&n);

    cx_buf_puts(out, "{\n");
    cx_buf_printf(out, "  \"version\": \"%s\",\n", cx_caps_version());
    cx_buf_printf(out, "  \"grammar\": \"%s\",\n", cx_caps_grammar_hash());

    /* The core ids first, so a consumer can assert "this is Cx" without
     * pattern-matching the group names. */
    cx_buf_puts(out, "  \"core_features\": [");
    int first_core = 1;
    for (int i = 0; i < n; i++) {
        if (!table[i].core) continue;
        cx_buf_printf(out, "%s\"%s\"", first_core ? "" : ", ", table[i].id);
        first_core = 0;
    }
    cx_buf_puts(out, "],\n");

    /* The table is grouped and ordered, so a group change closes the previous
     * object and opens the next one. */
    const char *group = NULL;
    size_t group_len = 0;
    for (int i = 0; i < n; i++) {
        const CxCap *cap = &table[i];
        size_t len = cap_group_len(cap->id);
        if (!group || group_len != len || strncmp(group, cap->id, len) != 0) {
            if (group) cx_buf_puts(out, "\n  },\n");
            group = cap->id;
            group_len = len;
            cx_buf_printf(out, "  \"%.*s\": {\n", (int)len, cap->id);
        } else {
            cx_buf_puts(out, ",\n");
        }
        cx_buf_printf(out, "    \"%s\": %s", cap_key(cap->id), cap->value);
    }
    if (group) cx_buf_puts(out, "\n  },\n");

    cx_buf_puts(out, "  \"diagnostics\": [");
    int first = 1;
    for (int i = 0; i < n; i++) {
        if (!table[i].diagnostic) continue;
        cx_buf_printf(out, "%s\n    \"%s\"", first ? "" : ",", table[i].id);
        first = 0;
    }
    cx_buf_puts(out, first ? "],\n" : "\n  ],\n");
    cx_buf_puts(out, "  \"known_crashes\": []\n");
    cx_buf_puts(out, "}\n");
}
