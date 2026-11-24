/* Cx feature: `sm` state machines.
 *
 * The verbatim `sm` body is captured by the lexer (`SMCAP`) and parsed here
 * into `<M>__State`/`<M>__Event` enums, the machine struct, the callback
 * typedefs and the `init`/`reset`/`get_state`/`process_event` functions. The
 * `#[str]` name helpers live in the sibling `str` feature.
 *
 * Two shapes are supported:
 *   - **flat** — `Src -> Dst : Event [G] / A` rows only. Emitted as a single
 *     `state` field and preserved byte-for-byte (see `tests/reference-output/`).
 *   - **hierarchical** — `state Name:` composite sections and `| { … }` parallel
 *     regions. Emitted with an active-state bitset and a deepest-first,
 *     bubble-up dispatcher (parallel regions all receive the event). */
#include "cx/cx.h"
#include "fsm_feature.h"
#include "fsm_parser.h"

#include <ctype.h>
#include <string.h>

/* -------------------------------------------------------------- parser hook */

/* Register the machine name as a type (so `Name m;` is a valid declaration) and
 * build the `CX_NODE_FSM` node carrying the verbatim transition body. `sm Name;`
 * (a body-less reference) leaves `body` empty; the definition is then taken from
 * an imported `.hx` at codegen time (see `cx_fsm_body`). */
CxNode *cx_fsm_decl(CxParseCtx *ctx, const char *name, const char *body,
                    CxSpan span) {
    cx_typeset_add(&ctx->types, name);
    CxNode *n = cx_node_new(ctx->arena, CX_NODE_FSM, span);
    n->name = (char *)name;
    n->type = (char *)(body ? body : "");
    return n;
}

static void fsm_names_add(CxArena *a, FsmNames *v, const char *name) {
    if (!name || !*name) return;
    for (int i = 0; i < v->len; i++)
        if (strcmp(v->names[i], name) == 0) return;
    if (v->len == v->cap) {
        int cap = v->cap ? v->cap * 2 : 8;
        const char **items =
            (const char **)cx_arena_alloc(a, sizeof(char *) * (size_t)cap);
        if (!items) return;
        if (v->names && v->len)
            memcpy(items, v->names, sizeof(char *) * (size_t)v->len);
        v->names = items;
        v->cap = cap;
    }
    v->names[v->len++] = cx_arena_strdup(a, name);
}

static const char *fsm_skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

/* Read a state/event name: an identifier, or a bracketed pseudo-state
 * `[*]`/`[any]`/`[current]` (returned as "*"/"any"/"current"). */
static const char *fsm_read_name(CxArena *a, const char **pp) {
    const char *p = fsm_skip_ws(*pp);
    char buf[128];
    int n = 0;
    if (*p == '[') {
        p++;
        p = fsm_skip_ws(p);
        while (*p && *p != ']' && n < (int)sizeof buf - 1) buf[n++] = *p++;
        while (n > 0 && (buf[n - 1] == ' ' || buf[n - 1] == '\t')) n--;
        buf[n] = '\0';
        if (*p == ']') p++;
        *pp = p;
        if (strcmp(buf, "*") == 0) return "*";
        if (strcmp(buf, "any") == 0) return "any";
        if (strcmp(buf, "current") == 0) return "current";
        return cx_arena_strdup(a, buf);
    }
    while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
           (*p >= '0' && *p <= '9') || *p == '_') {
        if (n < (int)sizeof buf - 1) buf[n++] = *p;
        p++;
    }
    buf[n] = '\0';
    *pp = p;
    return cx_arena_strdup(a, buf);
}

/* Copy `src` with line and block comments replaced by a space, so the
 * transition scanner never mistakes comment text for a transition. */
static char *fsm_strip_comments(CxArena *a, const char *src) {
    CxBuf b;
    cx_buf_init(&b);
    for (const char *p = src; *p;) {
        if (p[0] == '/' && p[1] == '/') { /* line comment */
            while (*p && *p != '\n') p++;
            cx_buf_putc(&b, ' ');
            continue;
        }
        if (p[0] == '/' && p[1] == '*') { /* block comment */
            p += 2;
            while (*p && !(p[0] == '*' && p[1] == '/')) p++;
            if (*p) p += 2;
            cx_buf_putc(&b, ' ');
            continue;
        }
        cx_buf_putc(&b, *p++);
    }
    char *r = cx_arena_strdup(a, b.data ? b.data : "");
    cx_buf_free(&b);
    return r;
}

/* ============================================================ flat model ==== */

static FsmTrans *fsm_new_trans(CxArena *a, Fsm *f) {
    if (f->ntrans == f->tcap) {
        int cap = f->tcap ? f->tcap * 2 : 8;
        FsmTrans *items =
            (FsmTrans *)cx_arena_alloc(a, sizeof(FsmTrans) * (size_t)cap);
        if (!items) return NULL;
        if (f->trans && f->ntrans)
            memcpy(items, f->trans, sizeof(FsmTrans) * (size_t)f->ntrans);
        f->trans = items;
        f->tcap = cap;
    }
    FsmTrans *t = &f->trans[f->ntrans++];
    memset(t, 0, sizeof *t);
    return t;
}

/* Parse the captured `sm` body into `f`. Sub-state blocks (`State { … }`) are
 * flattened: their transitions are treated as ordinary top-level transitions. */
void fsm_parse(CxArena *a, const char *body, Fsm *f) {
    memset(f, 0, sizeof *f);
    f->arena = a;
    const char *p = body ? fsm_strip_comments(a, body) : "";
    for (;;) {
        p = fsm_skip_ws(p);
        if (!*p) break;
        if (*p == '}') { p++; continue; }
        if (*p == '|') p++; /* parallel-state marker */
        p = fsm_skip_ws(p);

        const char *src = fsm_read_name(a, &p);
        if (!src || !*src) { p++; continue; }
        p = fsm_skip_ws(p);
        if (*p == '{') { p++; continue; } /* block header: `State {` */
        if (!(p[0] == '-' && p[1] == '>')) { p++; continue; }
        p += 2;
        const char *dst = fsm_read_name(a, &p);
        p = fsm_skip_ws(p);

        FsmTrans *t = fsm_new_trans(a, f);
        if (!t) return;
        t->src = src;
        t->dst = dst;

        if (*p == ':') {
            p++;
            t->event = fsm_read_name(a, &p);
            fsm_names_add(a, &f->events, t->event);
            p = fsm_skip_ws(p);
        }
        if (*p == '[') {
            p++;
            for (;;) {
                p = fsm_skip_ws(p);
                if (*p == ']') { p++; break; }
                if (!*p) break;
                const char *g = fsm_read_name(a, &p);
                if (t->nguards < FSM_MAX) t->guards[t->nguards++] = g;
                fsm_names_add(a, &f->guards, g);
                p = fsm_skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p == ']') { p++; break; }
            }
            p = fsm_skip_ws(p);
        }
        if (*p == '/') {
            p++;
            for (;;) {
                p = fsm_skip_ws(p);
                if (!*p) break;
                const char *ac = fsm_read_name(a, &p);
                if (!ac || !*ac) break;
                if (t->nactions < FSM_MAX) t->actions[t->nactions++] = ac;
                fsm_names_add(a, &f->actions, ac);
                p = fsm_skip_ws(p);
                if (*p == ',') { p++; continue; }
                break;
            }
        }
        if (strcmp(src, "*") != 0 && strcmp(src, "any") != 0 &&
            strcmp(src, "current") != 0)
            fsm_names_add(a, &f->states, src);
        if (strcmp(dst, "*") != 0 && strcmp(dst, "any") != 0 &&
            strcmp(dst, "current") != 0)
            fsm_names_add(a, &f->states, dst);
    }
}

/* ===================================================== hierarchical model === */

/* A token is the word `w` when `p` starts with `w` and the next char is not an
 * identifier char. */
static int fsm_word_is(const char *p, const char *w) {
    size_t n = strlen(w);
    if (strncmp(p, w, n) != 0) return 0;
    char c = p[n];
    return !(isalnum((unsigned char)c) || c == '_');
}

/* `state Name:` — the substate-section header. `state` as a transition source is
 * not a declaration (the next non-space char is not an identifier). */
static int fsm_is_state_decl(const char *p) {
    if (!fsm_word_is(p, "state")) return 0;
    p = fsm_skip_ws(p + 5);
    if (!(isalpha((unsigned char)*p) || *p == '_')) return 0;
    while (isalnum((unsigned char)*p) || *p == '_') p++;
    p = fsm_skip_ws(p);
    return *p == ':';
}

int fsm_is_hierarchical(const char *body) {
    if (!body || !*body) return 0;
    for (const char *p = body; *p;) {
        if (p[0] == '/' && p[1] == '/') { /* line comment */
            while (*p && *p != '\n') p++;
            continue;
        }
        if (p[0] == '/' && p[1] == '*') { /* block comment */
            p += 2;
            while (*p && !(p[0] == '*' && p[1] == '/')) p++;
            if (*p) p += 2;
            continue;
        }
        if (*p == '|') return 1;
        if ((p == body || !(isalnum((unsigned char)p[-1]) || p[-1] == '_')) &&
            fsm_word_is(p, "state"))
            return 1;
        p++;
    }
    return 0;
}

static int fsm_node_new(FsmH *f, const char *name, int parent, FsmKind kind) {
    if (f->nnodes >= FSM_MAX_NODES) return -1;
    int i = f->nnodes++;
    f->nodes[i].name = name;
    f->nodes[i].parent = parent;
    f->nodes[i].kind = kind;
    return i;
}

static FsmTransH *fsm_trans_h_new(FsmH *f) {
    if (f->ntrans >= FSM_MAX_TRANS) return NULL;
    FsmTransH *t = &f->trans[f->ntrans++];
    memset(t, 0, sizeof *t);
    return t;
}

static void fsm_parse_items(FsmH *f, const char **pp, int scope, int stop_brace,
                            int stop_state);

/* `state Name:` — a composite. Its body is either a brace-delimited section, a
 * `| { … } | { … }` parallel-region list, or a run of substate items ending at
 * the next sibling `state` (or the enclosing `}`). */
static const char *fsm_parse_composite(FsmH *f, const char *p, int parent) {
    CxArena *a = f->arena;
    p = fsm_skip_ws(p + 5);
    char buf[128];
    int n = 0;
    while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
           (*p >= '0' && *p <= '9') || *p == '_') {
        if (n < (int)sizeof buf - 1) buf[n++] = *p;
        p++;
    }
    buf[n] = '\0';
    const char *name = cx_arena_strdup(a, buf);
    p = fsm_skip_ws(p);
    if (*p == ':') p++;
    p = fsm_skip_ws(p);

    int node = fsm_node_new(f, name, parent, FSM_SEQ);
    if (node < 0) return p;

    if (*p == '{') {
        p++;
        fsm_parse_items(f, &p, node, 1, 0);
        if (*p == '}') p++;
        return p;
    }
    if (*p == '|') {
        f->nodes[node].kind = FSM_PARALLEL;
        for (;;) {
            p = fsm_skip_ws(p);
            if (*p != '|') break;
            p = fsm_skip_ws(p + 1);
            if (*p != '{') break; /* tolerate a malformed region */
            p++;
            int region = fsm_node_new(f, "", node, FSM_SEQ);
            fsm_parse_items(f, &p, region, 1, 0);
            if (*p == '}') p++;
        }
        return p;
    }
    fsm_parse_items(f, &p, node, 1, 1);
    return p;
}

/* `Src -> Dst : Event [G, …] / A, …` — recorded with raw names; the names are
 * resolved to node indices once the whole tree is known. */
static const char *fsm_parse_transition(FsmH *f, const char *p, int scope) {
    CxArena *a = f->arena;
    const char *src = fsm_read_name(a, &p);
    if (!src) { p++; return p; }
    p = fsm_skip_ws(p);
    if (!(p[0] == '-' && p[1] == '>')) return p;
    p += 2;
    const char *dst = fsm_read_name(a, &p);
    p = fsm_skip_ws(p);

    FsmTransH *t = fsm_trans_h_new(f);
    if (!t) return p;
    t->src = -1; /* sentinel; replaced during resolution */
    t->dst = -1;
    t->scope = scope;
    /* stash the raw names in the events/actions-unused fields via a side list */
    t->event = NULL;

    /* We need the names later; keep them in the guard/action-free slots. */
    t->guards[0] = src;
    t->actions[0] = dst;

    if (*p == ':') {
        p++;
        t->event = fsm_read_name(a, &p);
        fsm_names_add(a, &f->events, t->event);
        p = fsm_skip_ws(p);
    }
    if (*p == '[') {
        p++;
        for (;;) {
            p = fsm_skip_ws(p);
            if (*p == ']') { p++; break; }
            if (!*p) break;
            const char *g = fsm_read_name(a, &p);
            if (t->nguards < FSM_MAX - 1) t->guards[1 + t->nguards] = g;
            t->nguards++;
            fsm_names_add(a, &f->guards, g);
            p = fsm_skip_ws(p);
            if (*p == ',') { p++; continue; }
            if (*p == ']') { p++; break; }
        }
        p = fsm_skip_ws(p);
    }
    if (*p == '/') {
        p++;
        for (;;) {
            p = fsm_skip_ws(p);
            if (!*p) break;
            const char *ac = fsm_read_name(a, &p);
            if (!ac || !*ac) break;
            if (t->nactions < FSM_MAX - 1) t->actions[1 + t->nactions] = ac;
            t->nactions++;
            fsm_names_add(a, &f->actions, ac);
            p = fsm_skip_ws(p);
            if (*p == ',') { p++; continue; }
            break;
        }
    }
    return p;
}

static void fsm_parse_items(FsmH *f, const char **pp, int scope, int stop_brace,
                            int stop_state) {
    const char *p = *pp;
    for (;;) {
        p = fsm_skip_ws(p);
        if (!*p) break;
        if (*p == '}') {
            if (stop_brace) break;
            p++;
            continue;
        }
        if (*p == '|') { p++; continue; }
        if (stop_state && fsm_is_state_decl(p)) break;
        if (fsm_is_state_decl(p)) {
            p = fsm_parse_composite(f, p, scope);
            continue;
        }
        p = fsm_parse_transition(f, p, scope);
    }
    *pp = p;
}

static int fsm_find_node(FsmH *f, const char *name) {
    if (!name || !*name) return -1;
    for (int i = 0; i < f->nnodes; i++)
        if (f->nodes[i].name && !strcmp(f->nodes[i].name, name)) return i;
    return -1;
}

static int fsm_find_or_add(FsmH *f, const char *name, int scope) {
    if (!name || !*name) return -1;
    if (!strcmp(name, "*") || !strcmp(name, "any") || !strcmp(name, "current"))
        return -1;
    int i = fsm_find_node(f, name);
    if (i >= 0) return i;
    return fsm_node_new(f, name, scope, FSM_SIMPLE);
}

void fsm_parse_h(CxArena *a, const char *body, FsmH *f) {
    memset(f, 0, sizeof *f);
    f->arena = a;
    f->nnodes = 0;
    fsm_node_new(f, NULL, -1, FSM_SEQ); /* node 0: the machine root scope */

    char *clean = body ? fsm_strip_comments(a, body) : cx_arena_strdup(a, "");
    const char *p = clean;
    fsm_parse_items(f, &p, 0, 0, 0);

    /* Resolve raw transition names against the tree (auto-declaring any state
     * referenced but never introduced by a `state` section). */
    for (int i = 0; i < f->ntrans; i++) {
        FsmTransH *t = &f->trans[i];
        const char *src = t->guards[0];
        const char *dst = t->actions[0];
        if (src && !strcmp(src, "*")) t->src = -1;
        else if (src && (!strcmp(src, "any") || !strcmp(src, "current"))) {
            t->src = -2;
            t->is_any = !strcmp(src, "any");
        } else t->src = fsm_find_or_add(f, src, t->scope);

        if (dst && !strcmp(dst, "*")) t->dst = -1;
        else if (dst && (!strcmp(dst, "current") || !strcmp(dst, "any")))
            t->dst = -2;
        else t->dst = fsm_find_or_add(f, dst, t->scope);
    }

    /* Public state list + per-node public enum values (entry = 0). */
    int val = 0;
    for (int i = 0; i < f->nnodes; i++) {
        f->pub[i] = -1;
        if (i == 0 || !f->nodes[i].name || !*f->nodes[i].name) continue;
        f->pub[i] = ++val;
        fsm_names_add(a, &f->states, f->nodes[i].name);
    }
}

/* ============================================================ name helpers == */

/* The C prefix of a machine (`Machine`, or `ns__Machine` in a namespace). */
static const char *fsm_prefix(Emit *e, const char *ns, const char *name) {
    return cx_mangle(e->arena, ns, name);
}

/* The body of the `sm <name>` definition known to `sema`, preferring one with a
 * non-empty body (a body-less `sm Name;` reference yields an empty body). */
const char *cx_fsm_body(const CxSymbolTable *sema, const char *name) {
    if (!sema || !name) return NULL;
    const char *found = NULL;
    for (int i = 0; i < sema->len; i++) {
        CxSymbol *s = sema->items[i];
        if (s->kind != CX_NODE_FSM || !s->name || strcmp(s->name, name) != 0)
            continue;
        if (s->decl && s->decl->type && s->decl->type[0]) return s->decl->type;
        if (s->decl && s->decl->type) found = s->decl->type;
    }
    return found;
}

/* Resolve the body a node should be emitted from: its own, or the definition an
 * imported `.hx` provides for a body-less `sm Name;`. */
static const char *fsm_body_of(Emit *e, CxNode *n) {
    if (n->type && n->type[0]) return n->type;
    return cx_fsm_body(e->sema, n->name);
}

const char *cx_fsm_cname(Emit *e, const char *name) {
    if (!e || !e->sema || !name) return NULL;
    for (int i = 0; i < e->sema->len; i++) {
        CxSymbol *s = e->sema->items[i];
        if (s->kind != CX_NODE_FSM || !s->name || !*s->name) continue;
        size_t n = strlen(s->name);
        if (strncmp(name, s->name, n) != 0 || name[n] != '_' || name[n + 1] != '_')
            continue;
        if (!s->ns || !*s->ns) return name; /* global: unchanged */
        char *pre = cx_mangle(e->arena, s->ns, s->name);
        return cx_arena_printf(e->arena, "%s%s", pre, name + n);
    }
    return NULL;
}

/* Public state/event names of a machine body (used by the `#[str]` helpers). */
void fsm_public_names(CxArena *a, const char *body, FsmNames *states,
                      FsmNames *events) {
    memset(states, 0, sizeof *states);
    memset(events, 0, sizeof *events);
    if (fsm_is_hierarchical(body)) {
        FsmH f;
        fsm_parse_h(a, body, &f);
        for (int i = 0; i < f.states.len; i++)
            fsm_names_add(a, states, f.states.names[i]);
        for (int i = 0; i < f.events.len; i++)
            fsm_names_add(a, events, f.events.names[i]);
    } else {
        Fsm f;
        fsm_parse(a, body, &f);
        for (int i = 0; i < f.states.len; i++)
            fsm_names_add(a, states, f.states.names[i]);
        for (int i = 0; i < f.events.len; i++)
            fsm_names_add(a, events, f.events.names[i]);
    }
}

/* The guard/action member names of a machine body (for LSP completion of the
 * machine struct's `guard_<g>` / `action_<a>` fields). */
void fsm_member_names(CxArena *a, const char *body, FsmNames *guards,
                      FsmNames *actions) {
    memset(guards, 0, sizeof *guards);
    memset(actions, 0, sizeof *actions);
    if (fsm_is_hierarchical(body)) {
        FsmH f;
        fsm_parse_h(a, body, &f);
        for (int i = 0; i < f.guards.len; i++)
            fsm_names_add(a, guards, f.guards.names[i]);
        for (int i = 0; i < f.actions.len; i++)
            fsm_names_add(a, actions, f.actions.names[i]);
    } else {
        Fsm f;
        fsm_parse(a, body, &f);
        for (int i = 0; i < f.guards.len; i++)
            fsm_names_add(a, guards, f.guards.names[i]);
        for (int i = 0; i < f.actions.len; i++)
            fsm_names_add(a, actions, f.actions.names[i]);
    }
}

/* ============================================================ flat emit ===== */

/* The machine's generated C names are all prefixed with the machine's name and
 * use cx-style `__` sub-namespacing: states `<M>__state__<s>`, events
 * `<M>__event__<e>`, guard/action struct fields `guard_<g>` / `action_<a>` and
 * the API `<M>__init` etc. Events are enum members (not assignable); only
 * guards and actions are assignable callbacks. */
static void emit_fsm_def_flat(Emit *e, CxNode *n, const char *ns,
                              const char *body) {
    Fsm f;
    fsm_parse(e->arena, body, &f);
    const char *m = fsm_prefix(e, ns, n->name);
    cx_emit_line(e->out, n->span.first_line, e->file);

    ind(e);
    cx_buf_printf(e->out, "typedef enum %s__State {\n", m);
    e->indent++;
    ind(e);
    cx_buf_printf(e->out, "%s__state__entry = 0", m);
    for (int i = 0; i < f.states.len; i++) {
        cx_buf_puts(e->out, ",\n");
        ind(e);
        cx_buf_printf(e->out, "%s__state__%s", m, f.states.names[i]);
    }
    cx_buf_putc(e->out, '\n');
    e->indent--;
    ind(e);
    cx_buf_printf(e->out, "} %s__State;\n", m);

    ind(e);
    cx_buf_printf(e->out, "typedef enum %s__Event {\n", m);
    e->indent++;
    if (f.events.len == 0) {
        ind(e);
        cx_buf_printf(e->out, "%s__event__none = 0\n", m);
    }
    for (int i = 0; i < f.events.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "%s__event__%s", m, f.events.names[i]);
        if (i + 1 < f.events.len) cx_buf_putc(e->out, ',');
        cx_buf_putc(e->out, '\n');
    }
    e->indent--;
    ind(e);
    cx_buf_printf(e->out, "} %s__Event;\n", m);

    ind(e);
    cx_buf_printf(e->out, "typedef struct %s %s;\n", m, m);
    ind(e);
    cx_buf_printf(e->out,
                  "typedef int (*%s__Guard)(%s *m, %s__State from, "
                  "%s__State to, %s__Event event);\n",
                  m, m, m, m, m);
    ind(e);
    cx_buf_printf(e->out,
                  "typedef void (*%s__Action)(%s *m, %s__State from, "
                  "%s__State to, %s__Event event);\n",
                  m, m, m, m, m);

    ind(e);
    cx_buf_printf(e->out, "struct %s {\n", m);
    e->indent++;
    ind(e);
    cx_buf_printf(e->out, "%s__State state;\n", m);
    ind(e);
    cx_buf_puts(e->out, "void *ctx; /* user context */\n");
    for (int i = 0; i < f.guards.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "%s__Guard guard_%s;\n", m, f.guards.names[i]);
    }
    for (int i = 0; i < f.actions.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "%s__Action action_%s;\n", m, f.actions.names[i]);
    }
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "};\n\n");
}

/* Emit the C expression for a transition endpoint state. `any`/`current` mean
 * "the machine's current state"; `*` is the entry pseudo-state. */
static void fsm_emit_state_expr(Emit *e, const char *m, const char *st) {
    if (!st || strcmp(st, "any") == 0 || strcmp(st, "current") == 0)
        cx_buf_puts(e->out, "m->state");
    else if (strcmp(st, "*") == 0)
        cx_buf_printf(e->out, "%s__state__entry", m);
    else
        cx_buf_printf(e->out, "%s__state__%s", m, st);
}

static void fsm_emit_dst(Emit *e, const char *m, const FsmTrans *t) {
    if (strcmp(t->dst, "current") == 0 || strcmp(t->dst, "any") == 0) return;
    if (strcmp(t->dst, "*") == 0) {
        ind(e);
        cx_buf_printf(e->out, "m->state = %s__state__entry;\n", m);
        return;
    }
    ind(e);
    cx_buf_printf(e->out, "m->state = %s__state__%s;\n", m, t->dst);
}

static void fsm_emit_actions(Emit *e, const char *m, const FsmTrans *t) {
    for (int i = 0; i < t->nactions; i++) {
        ind(e);
        cx_buf_printf(e->out, "if (m->action_%s) m->action_%s(m, ",
                      t->actions[i], t->actions[i]);
        fsm_emit_state_expr(e, m, t->src);
        cx_buf_puts(e->out, ", ");
        fsm_emit_state_expr(e, m, t->dst);
        cx_buf_puts(e->out, ", event);\n");
    }
}

static void fsm_emit_transitions(Emit *e, const char *m, const Fsm *f,
                                 const char *src) {
    for (int i = 0; i < f->ntrans; i++) {
        const FsmTrans *t = &f->trans[i];
        if (strcmp(t->src, src) != 0) continue;

        ind(e);
        if (t->event)
            cx_buf_printf(e->out, "if (event == %s__event__%s) {\n", m,
                          t->event);
        else
            cx_buf_puts(e->out, "{\n");
        e->indent++;
        if (t->nguards > 0) {
            ind(e);
            cx_buf_puts(e->out, "if (");
            for (int g = 0; g < t->nguards; g++) {
                if (g) cx_buf_puts(e->out, " && ");
                cx_buf_printf(e->out, "m->guard_%s && m->guard_%s(m, ",
                              t->guards[g], t->guards[g]);
                fsm_emit_state_expr(e, m, t->src);
                cx_buf_puts(e->out, ", ");
                fsm_emit_state_expr(e, m, t->dst);
                cx_buf_puts(e->out, ", event)");
            }
            cx_buf_puts(e->out, ") {\n");
            e->indent++;
            fsm_emit_actions(e, m, t);
            fsm_emit_dst(e, m, t);
            ind(e);
            cx_buf_puts(e->out, "return;\n");
            e->indent--;
            ind(e);
            cx_buf_puts(e->out, "}\n");
        } else {
            fsm_emit_actions(e, m, t);
            fsm_emit_dst(e, m, t);
            ind(e);
            cx_buf_puts(e->out, "return;\n");
        }
        e->indent--;
        ind(e);
        cx_buf_puts(e->out, "}\n");
    }
}

static void emit_fsm_protos_hdr(Emit *e, const char *m) {
    ind(e);
    cx_buf_printf(e->out, "void %s__init(%s *m, void *ctx);\n", m, m);
    ind(e);
    cx_buf_printf(e->out, "void %s__reset(%s *m);\n", m, m);
    ind(e);
    cx_buf_printf(e->out, "%s__State %s__get_state(%s *m);\n", m, m, m);
    ind(e);
    cx_buf_printf(e->out, "void %s__process_event(%s *m, %s__Event event);\n",
                  m, m, m);
}

static void emit_fsm_funcs_flat(Emit *e, CxNode *n, const char *ns,
                                const char *body) {
    Fsm f;
    fsm_parse(e->arena, body, &f);
    const char *m = fsm_prefix(e, ns, n->name);

    ind(e);
    cx_buf_printf(e->out, "void %s__init(%s *m, void *ctx) {\n", m, m);
    e->indent++;
    ind(e);
    cx_buf_printf(e->out, "m->state = %s__state__entry;\n", m);
    ind(e);
    cx_buf_puts(e->out, "m->ctx = ctx;\n");
    for (int i = 0; i < f.guards.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "m->guard_%s = 0;\n", f.guards.names[i]);
    }
    for (int i = 0; i < f.actions.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "m->action_%s = 0;\n", f.actions.names[i]);
    }
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n\n");

    ind(e);
    cx_buf_printf(e->out, "void %s__reset(%s *m) {\n", m, m);
    e->indent++;
    ind(e);
    cx_buf_printf(e->out, "m->state = %s__state__entry;\n", m);
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n\n");

    ind(e);
    cx_buf_printf(e->out, "%s__State %s__get_state(%s *m) {\n", m, m, m);
    e->indent++;
    ind(e);
    cx_buf_puts(e->out, "return m->state;\n");
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n\n");

    ind(e);
    cx_buf_printf(e->out, "void %s__process_event(%s *m, %s__Event event) {\n",
                  m, m, m);
    e->indent++;
    for (int i = 0; i < f.states.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "if (m->state == %s__state__%s) {\n", m,
                      f.states.names[i]);
        e->indent++;
        fsm_emit_transitions(e, m, &f, f.states.names[i]);
        e->indent--;
        ind(e);
        cx_buf_puts(e->out, "}\n");
    }
    {
        int entry = 0;
        for (int i = 0; i < f.ntrans; i++)
            if (strcmp(f.trans[i].src, "*") == 0) entry = 1;
        if (entry) {
            ind(e);
            cx_buf_printf(e->out, "if (m->state == %s__state__entry) {\n", m);
            e->indent++;
            fsm_emit_transitions(e, m, &f, "*");
            e->indent--;
            ind(e);
            cx_buf_puts(e->out, "}\n");
        }
    }
    fsm_emit_transitions(e, m, &f, "any");
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n\n");
}

/* ==================================================== hierarchical emit ===== */

static void emit_fsm_def_h(Emit *e, FsmH *f, const char *m, CxNode *n) {
    cx_emit_line(e->out, n->span.first_line, e->file);

    ind(e);
    cx_buf_printf(e->out, "typedef enum %s__State {\n", m);
    e->indent++;
    ind(e);
    cx_buf_printf(e->out, "%s__state__entry = 0", m);
    for (int i = 0; i < f->nnodes; i++) {
        if (f->pub[i] < 0) continue;
        cx_buf_puts(e->out, ",\n");
        ind(e);
        cx_buf_printf(e->out, "%s__state__%s", m, f->nodes[i].name);
    }
    cx_buf_putc(e->out, '\n');
    e->indent--;
    ind(e);
    cx_buf_printf(e->out, "} %s__State;\n", m);

    ind(e);
    cx_buf_printf(e->out, "typedef enum %s__Event {\n", m);
    e->indent++;
    if (f->events.len == 0) {
        ind(e);
        cx_buf_printf(e->out, "%s__event__none = 0\n", m);
    }
    for (int i = 0; i < f->events.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "%s__event__%s", m, f->events.names[i]);
        if (i + 1 < f->events.len) cx_buf_putc(e->out, ',');
        cx_buf_putc(e->out, '\n');
    }
    e->indent--;
    ind(e);
    cx_buf_printf(e->out, "} %s__Event;\n", m);

    ind(e);
    cx_buf_printf(e->out, "typedef struct %s %s;\n", m, m);
    ind(e);
    cx_buf_printf(e->out,
                  "typedef int (*%s__Guard)(%s *m, %s__State from, "
                  "%s__State to, %s__Event event);\n",
                  m, m, m, m, m);
    ind(e);
    cx_buf_printf(e->out,
                  "typedef void (*%s__Action)(%s *m, %s__State from, "
                  "%s__State to, %s__Event event);\n",
                  m, m, m, m, m);

    ind(e);
    cx_buf_printf(e->out, "struct %s {\n", m);
    e->indent++;
    ind(e);
    cx_buf_printf(e->out, "%s__State state;\n", m);
    ind(e);
    cx_buf_puts(e->out, "unsigned long long active; /* active-state bitset */\n");
    ind(e);
    cx_buf_puts(e->out, "void *ctx; /* user context */\n");
    for (int i = 0; i < f->guards.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "%s__Guard guard_%s;\n", m, f->guards.names[i]);
    }
    for (int i = 0; i < f->actions.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "%s__Action action_%s;\n", m, f->actions.names[i]);
    }
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "};\n\n");
}

/* Node tables + the enter/clear/leaf helpers the dispatcher uses. */
static void emit_fsm_tables_h(Emit *e, FsmH *f, const char *m) {
    int first[FSM_MAX_NODES], next[FSM_MAX_NODES], last[FSM_MAX_NODES];
    for (int i = 0; i < f->nnodes; i++) {
        first[i] = next[i] = last[i] = -1;
    }
    for (int i = 1; i < f->nnodes; i++) {
        int p = f->nodes[i].parent;
        if (p < 0) continue;
        if (first[p] < 0) first[p] = i;
        else next[last[p]] = i;
        last[p] = i;
    }

    ind(e);
    cx_buf_printf(e->out, "static const signed char %s__parent[%d] = {", m,
                  f->nnodes);
    for (int i = 0; i < f->nnodes; i++)
        cx_buf_printf(e->out, "%s%d", i ? "," : "", f->nodes[i].parent);
    cx_buf_puts(e->out, "};\n");

    ind(e);
    cx_buf_printf(e->out, "static const signed char %s__first[%d] = {", m,
                  f->nnodes);
    for (int i = 0; i < f->nnodes; i++)
        cx_buf_printf(e->out, "%s%d", i ? "," : "", first[i]);
    cx_buf_puts(e->out, "};\n");

    ind(e);
    cx_buf_printf(e->out, "static const signed char %s__next[%d] = {", m,
                  f->nnodes);
    for (int i = 0; i < f->nnodes; i++)
        cx_buf_printf(e->out, "%s%d", i ? "," : "", next[i]);
    cx_buf_puts(e->out, "};\n");

    ind(e);
    cx_buf_printf(e->out, "static const signed char %s__kind[%d] = {", m,
                  f->nnodes);
    for (int i = 0; i < f->nnodes; i++)
        cx_buf_printf(e->out, "%s%d", i ? "," : "", (int)f->nodes[i].kind);
    cx_buf_puts(e->out, "};\n");

    ind(e);
    cx_buf_printf(e->out, "static const signed char %s__pub[%d] = {", m,
                  f->nnodes);
    for (int i = 0; i < f->nnodes; i++)
        cx_buf_printf(e->out, "%s%d", i ? "," : "", f->pub[i]);
    cx_buf_puts(e->out, "};\n");

    /* Emit the runtime helpers only when the machine uses them (a machine with
     * no `[*]` target has no `to_entry`, and one with no real target no
     * `enter`/`clear`), so no `-Wunused-function` fires. */
    int need_to_entry = 0, need_enter = 0;
    for (int i = 0; i < f->ntrans; i++) {
        if (f->trans[i].dst == -1) need_to_entry = 1;
        if (f->trans[i].dst >= 0) need_enter = 1;
    }
    int need_clear = need_enter || need_to_entry;

    if (need_clear) {
    ind(e);
    cx_buf_printf(e->out, "static void %s__clear(%s *m, int s) {\n", m, m);
    e->indent++;
    ind(e);
    cx_buf_puts(e->out, "m->active &= ~(1ULL << s);\n");
    ind(e);
    cx_buf_printf(e->out,
                  "for (int c = %s__first[s]; c != -1; c = %s__next[c]) "
                  "%s__clear(m, c);\n",
                  m, m, m);
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n");
    }

    if (need_enter) {
    ind(e);
    cx_buf_printf(e->out, "static void %s__enter(%s *m, int s) {\n", m, m);
    e->indent++;
    ind(e);
    cx_buf_puts(e->out, "m->active |= (1ULL << s);\n");
    ind(e);
    cx_buf_printf(e->out, "if (%s__kind[s] == 2)\n", m);
    e->indent++;
    ind(e);
    cx_buf_printf(e->out,
                  "for (int r = %s__first[s]; r != -1; r = %s__next[r]) "
                  "m->active |= (1ULL << r);\n",
                  m, m);
    e->indent--;
    ind(e);
    cx_buf_printf(e->out, "if (%s__pub[s] >= 0) m->state = (%s__State)%s__pub[s];\n",
                  m, m, m);
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n");
    }

    if (need_to_entry) {
    ind(e);
    cx_buf_printf(e->out, "static void %s__to_entry(%s *m, int scope) {\n", m,
                  m);
    e->indent++;
    ind(e);
    cx_buf_printf(e->out,
                  "for (int c = %s__first[scope]; c != -1; c = %s__next[c]) "
                  "%s__clear(m, c);\n",
                  m, m, m);
    ind(e);
    cx_buf_printf(e->out,
                  "m->state = %s__pub[scope] >= 0 ? (%s__State)%s__pub[scope] : "
                  "%s__state__entry;\n",
                  m, m, m, m);
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n");
    }

    ind(e);
    cx_buf_printf(e->out, "static int %s__is_leaf(%s *m, int s) {\n", m, m);
    e->indent++;
    ind(e);
    cx_buf_printf(e->out,
                  "for (int c = %s__first[s]; c != -1; c = %s__next[c]) "
                  "if (m->active & (1ULL << c)) return 0;\n",
                  m, m);
    ind(e);
    cx_buf_puts(e->out, "return 1;\n");
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n\n");
}

static int fsm_src_value(FsmH *f, const FsmTransH *t) {
    if (t->src < 0) return 0;
    return f->pub[t->src] >= 0 ? f->pub[t->src] : 0;
}

static void emit_fsm_h_transition(Emit *e, FsmH *f, const char *m,
                                  const FsmTransH *t, int entry_src) {
    ind(e);
    if (t->event)
        cx_buf_printf(e->out, "if (event == %s__event__%s) {\n", m, t->event);
    else
        cx_buf_puts(e->out, "{\n");
    e->indent++;

    int from = fsm_src_value(f, t);
    int close = 0;
    if (t->nguards > 0) {
        ind(e);
        cx_buf_puts(e->out, "if (");
        for (int g = 0; g < t->nguards; g++) {
            if (g) cx_buf_puts(e->out, " && ");
            cx_buf_printf(e->out, "m->guard_%s && m->guard_%s(m, (%s__State)%d, ",
                          t->guards[1 + g], t->guards[1 + g], m, from);
            if (t->dst == -1)
                cx_buf_printf(e->out, "%s__state__entry", m);
            else if (t->dst == -2)
                cx_buf_puts(e->out, "m->state");
            else
                cx_buf_printf(e->out, "(%s__State)%d", m, f->pub[t->dst]);
            cx_buf_puts(e->out, ", event)");
        }
        cx_buf_puts(e->out, ") {\n");
        e->indent++;
        close = 1;
    }
    for (int i = 0; i < t->nactions; i++) {
        ind(e);
        cx_buf_printf(e->out, "if (m->action_%s) m->action_%s(m, (%s__State)%d, ",
                      t->actions[1 + i], t->actions[1 + i], m, from);
        if (t->dst == -1)
            cx_buf_printf(e->out, "%s__state__entry", m);
        else if (t->dst == -2)
            cx_buf_puts(e->out, "m->state");
        else
            cx_buf_printf(e->out, "(%s__State)%d", m, f->pub[t->dst]);
        cx_buf_puts(e->out, ", event);\n");
    }
    /* state change */
    if (t->dst == -1) {
        ind(e);
        cx_buf_printf(e->out, "%s__to_entry(m, %d);\n", m, t->scope);
        ind(e);
        cx_buf_puts(e->out, "done = 1;\n");
    } else if (t->dst == -2) {
        ind(e);
        cx_buf_puts(e->out, "done = 1;\n");
    } else {
        if (!entry_src) {
            ind(e);
            cx_buf_printf(e->out, "%s__clear(m, src);\n", m);
        }
        ind(e);
        cx_buf_printf(e->out, "%s__enter(m, %d);\n", m, t->dst);
        ind(e);
        cx_buf_puts(e->out, "done = 1;\n");
    }
    if (close) {
        e->indent--;
        ind(e);
        cx_buf_puts(e->out, "}\n");
    }
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n");
}

/* Does node `k` have at least one transition declared on it (explicit source or
 * its own `[*]` entry transitions)? */
static int fsm_node_has_trans(FsmH *f, int k) {
    for (int i = 0; i < f->ntrans; i++)
        if (f->trans[i].src == k ||
            (f->trans[i].src == -1 && f->trans[i].scope == k))
            return 1;
    return 0;
}

static void emit_fsm_funcs_h(Emit *e, FsmH *f, const char *m, CxNode *n) {
    emit_fsm_tables_h(e, f, m);

    ind(e);
    cx_buf_printf(e->out, "void %s__init(%s *m, void *ctx) {\n", m, m);
    e->indent++;
    ind(e);
    cx_buf_puts(e->out, "m->active = 1ULL; /* the machine root */\n");
    ind(e);
    cx_buf_printf(e->out, "m->state = %s__state__entry;\n", m);
    ind(e);
    cx_buf_puts(e->out, "m->ctx = ctx;\n");
    for (int i = 0; i < f->guards.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "m->guard_%s = 0;\n", f->guards.names[i]);
    }
    for (int i = 0; i < f->actions.len; i++) {
        ind(e);
        cx_buf_printf(e->out, "m->action_%s = 0;\n", f->actions.names[i]);
    }
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n\n");

    ind(e);
    cx_buf_printf(e->out, "void %s__reset(%s *m) {\n", m, m);
    e->indent++;
    ind(e);
    cx_buf_puts(e->out, "m->active = 1ULL;\n");
    ind(e);
    cx_buf_printf(e->out, "m->state = %s__state__entry;\n", m);
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n\n");

    ind(e);
    cx_buf_printf(e->out, "%s__State %s__get_state(%s *m) {\n", m, m, m);
    e->indent++;
    ind(e);
    cx_buf_puts(e->out, "return m->state;\n");
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n\n");

    ind(e);
    cx_buf_printf(e->out, "void %s__process_event(%s *m, %s__Event event) {\n",
                  m, m, m);
    e->indent++;
    ind(e);
    cx_buf_puts(e->out, "unsigned long long snap = m->active;\n");
    ind(e);
    cx_buf_puts(e->out, "int fired = 0;\n");
    ind(e);
    cx_buf_printf(e->out, "for (int leaf = 0; leaf < %d; leaf++) {\n", f->nnodes);
    e->indent++;
    ind(e);
    cx_buf_puts(e->out, "if (!(snap & (1ULL << leaf))) continue;\n");
    ind(e);
    cx_buf_printf(e->out, "if (!%s__is_leaf(m, leaf)) continue;\n", m);
    ind(e);
    cx_buf_puts(e->out, "int done = 0;\n");
    ind(e);
    cx_buf_printf(e->out,
                  "for (int src = leaf; src != -1 && !done; src = %s__parent[src]) "
                  "{\n",
                  m);
    e->indent++;
    ind(e);
    cx_buf_puts(e->out, "switch (src) {\n");
    e->indent++;
    for (int k = 0; k < f->nnodes; k++) {
        if (!fsm_node_has_trans(f, k)) continue;
        ind(e);
        cx_buf_printf(e->out, "case %d: {\n", k);
        e->indent++;
        /* The transitions declared on one source are alternatives, not parallel
         * branches: a fired one ends the `case`, so a later candidate is only
         * tried when the guard chain of the earlier one failed — the same
         * first-matching-transition rule a flat machine gets from its `return`.
         * `done` also stops the parent bubbling (see the `for (src = …)` loop),
         * so it must be checked *inside* the case, before the bookkeeping. */
        int idx[FSM_MAX_TRANS];
        int nidx = 0;
        for (int i = 0; i < f->ntrans; i++) {
            const FsmTransH *t = &f->trans[i];
            if ((t->src == k && t->src >= 0) || (t->src == -1 && t->scope == k))
                idx[nidx++] = i;
        }
        for (int j = 0; j < nidx; j++) {
            const FsmTransH *t = &f->trans[idx[j]];
            emit_fsm_h_transition(e, f, m, t, t->src == -1);
            if (j + 1 < nidx) {
                ind(e);
                cx_buf_puts(e->out, "if (done) break; /* a fired transition ends "
                                    "the case */\n");
            }
        }
        ind(e);
        cx_buf_puts(e->out, "break;\n");
        e->indent--;
        ind(e);
        cx_buf_puts(e->out, "}\n");
    }
    ind(e);
    cx_buf_puts(e->out, "default: break;\n");
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n");
    ind(e);
    cx_buf_puts(e->out, "if (done) fired = 1;\n");
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n");
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n");

    /* `[any]` fallback: runs only when nothing else matched. Emitted only when
     * the machine actually declares one. */
    int any_idx[FSM_MAX_TRANS];
    int nany = 0;
    for (int i = 0; i < f->ntrans; i++)
        if (f->trans[i].src == -2) any_idx[nany++] = i;
    if (nany) {
    /* Sibling `[any]` rows are alternatives too, but there is no `case` to end:
     * from the second row on each is wrapped in `if (!fired)` and a matching row
     * sets `fired`, so at most one of them runs. A single row keeps the legacy
     * shape (nothing can follow it). */
    int multi = (nany > 1);
    ind(e);
    cx_buf_puts(e->out, "if (!fired) {\n");
    e->indent++;
    for (int j = 0; j < nany; j++) {
        const FsmTransH *t = &f->trans[any_idx[j]];
        int alt = multi && j > 0;
        if (alt) {
            ind(e);
            cx_buf_puts(e->out, "if (!fired) {\n");
            e->indent++;
        }
        ind(e);
        if (t->event)
            cx_buf_printf(e->out, "if (event == %s__event__%s) {\n", m, t->event);
        else
            cx_buf_puts(e->out, "{\n");
        e->indent++;
        int close = 0;
        if (t->nguards > 0) {
            ind(e);
            cx_buf_puts(e->out, "if (");
            for (int g = 0; g < t->nguards; g++) {
                if (g) cx_buf_puts(e->out, " && ");
                cx_buf_printf(e->out,
                              "m->guard_%s && m->guard_%s(m, m->state, m->state, "
                              "event)",
                              t->guards[1 + g], t->guards[1 + g]);
            }
            cx_buf_puts(e->out, ") {\n");
            e->indent++;
            close = 1;
        }
        for (int a = 0; a < t->nactions; a++) {
            ind(e);
            cx_buf_printf(e->out,
                          "if (m->action_%s) m->action_%s(m, m->state, m->state, "
                          "event);\n",
                          t->actions[1 + a], t->actions[1 + a]);
        }
        if (t->dst == -1) {
            ind(e);
            cx_buf_printf(e->out, "%s__to_entry(m, %d);\n", m, t->scope);
        } else if (t->dst >= 0) {
            ind(e);
            cx_buf_printf(e->out, "m->active = 1ULL;\n");
            ind(e);
            cx_buf_printf(e->out, "%s__enter(m, %d);\n", m, t->dst);
        }
        if (multi) {
            ind(e);
            cx_buf_puts(e->out, "fired = 1; /* a fired `[any]` row ends the "
                                "fallback list */\n");
        }
        if (close) {
            e->indent--;
            ind(e);
            cx_buf_puts(e->out, "}\n");
        }
        e->indent--;
        ind(e);
        cx_buf_puts(e->out, "}\n");
        if (alt) {
            e->indent--;
            ind(e);
            cx_buf_puts(e->out, "}\n");
        }
    }
    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n");
    }

    e->indent--;
    ind(e);
    cx_buf_puts(e->out, "}\n\n");
    (void)n;
}

/* ========================================================= codegen hook ===== */

void emit_fsm_def(Emit *e, CxNode *n, const char *ns) {
    const char *body = fsm_body_of(e, n);
    if (!body || !body[0]) return; /* body-less `sm Name;`: the header has it */
    if (fsm_is_hierarchical(body)) {
        FsmH f;
        fsm_parse_h(e->arena, body, &f);
        emit_fsm_def_h(e, &f, fsm_prefix(e, ns, n->name), n);
        return;
    }
    emit_fsm_def_flat(e, n, ns, body);
}

void emit_fsm_protos(Emit *e, CxNode *n, const char *ns) {
    const char *m = fsm_prefix(e, ns, n->name);
    emit_fsm_protos_hdr(e, m);
}

void emit_fsm_funcs(Emit *e, CxNode *n, const char *ns) {
    const char *body = fsm_body_of(e, n);
    if (!body || !body[0]) return; /* nothing to define */
    const char *m = fsm_prefix(e, ns, n->name);
    if (fsm_is_hierarchical(body)) {
        FsmH f;
        fsm_parse_h(e->arena, body, &f);
        emit_fsm_funcs_h(e, &f, m, n);
        return;
    }
    emit_fsm_funcs_flat(e, n, ns, body);
}

/* Codegen: enums/struct/typedefs in phase 1, prototypes in phase 2, bodies in
 * phase 4. */
static int fsm_emit(Emit *e, CxNode *n, const char *ns, int phase) {
    if (n->kind != CX_NODE_FSM) return 0;
    if (phase == 1) { emit_fsm_def(e, n, ns); return 1; }
    if (phase == 2) { emit_fsm_protos(e, n, ns); return 1; }
    if (phase == 4) { emit_fsm_funcs(e, n, ns); return 1; }
    return 0;
}

/* Sema: register the machine's type, and its generated API as *function*
 * symbols so `.`-method calls (`m.init(ctx)`, `m.process_event(ev)`, …) lower
 * to the associated calls. The symbol names stay bare (the machine's namespace
 * mangling is applied at emit time); `get_state` returns the machine's
 * `__State` enum (not an int). */
static int fsm_collect(BuildCtx *c, CxNode *n, const char *ns,
                       const char *file) {
    if (n->kind != CX_NODE_FSM) return 0;
    CxSymbol *s = symbol_new(c->arena, n, ns, CX_NODE_FSM, file);
    table_push(c->table, s);
    static const char *const methods[] = {"init", "reset", "get_state",
                                          "process_event"};
    for (int i = 0; i < 4; i++) {
        CxSymbol *fn = (CxSymbol *)cx_arena_alloc(c->arena, sizeof(CxSymbol));
        if (!fn) break;
        memset(fn, 0, sizeof *fn);
        fn->name = cx_arena_printf(c->arena, "%s__%s", n->name, methods[i]);
        fn->ns = NULL;
        fn->qualified = fn->name;
        fn->type = (strcmp(methods[i], "get_state") == 0)
                       ? cx_arena_printf(c->arena, "%s__State", n->name)
                       : (char *)"void";
        fn->kind = CX_NODE_FUNCTION;
        fn->span = n->span;
        fn->file = file;
        fn->decl = n;
        table_push(c->table, fn);
    }
    return 1;
}

const CxFeature cx_feature_fsm = {"sm", fsm_collect, fsm_emit};
