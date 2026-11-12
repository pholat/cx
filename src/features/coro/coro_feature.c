/* Cx feature: `#[coro]` coroutines.
 *
 * A coroutine is a function marked `#[coro]`. It becomes a *promise* struct
 *
 *     struct Cxo_<fn> {
 *         void *resume;            // &&label of the next resume point
 *         volatile int cancel;     // external cancel flag (`terminate p;`)
 *         Cx__CoroStatus status;   // finished / canceled / terminated / active
 *         <ret> result;            // the function's return type
 *         <params + hoisted locals>
 *     };
 *
 * plus two functions:
 *
 *     void Cxo_<fn>__step(struct Cxo_<fn> *__cx_coro);   // resumes once
 *     struct Cxo_<fn> <mangled fn>(<params>);            // returns a fresh promise
 *
 * The step body is lowered with the GCC labels-as-values extension: a resume
 * point stores `&&label` and returns, and the entry does `goto *resume`. Because
 * the frame is gone between resumes, every local whose live range spans a
 * suspension is hoisted into the promise struct (parameters are hoisted too);
 * identifiers naming a hoisted local are marked so codegen emits
 * `__cx_coro->name`. RAII falls out of the same rule: a hoisted local loses its
 * `cleanup` attribute and gets one explicit `<T>__dtor(&__cx_coro->f)` at each
 * coroutine exit; a local whose scope holds no suspension keeps normal RAII.
 *
 * `await (p)` drives `p` to completion (a `while` loop of steps), `await (a || b)`
 * is any-of and `await (a && b)` all-of, both deterministic left-to-right. */
#include "cx/cx.h"
#include "coro_feature.h"
#include "coro_parser.h"

#include <string.h>

/* The context parameter of a step function, and the promise type prefix. */
#define CORO_CTX "__cx_coro"
#define CORO_PREFIX "Cxo_"
/* Bookkeeping field names; a hoisted local never takes one of these. */
#define CORO_BOOKKEEPING 3 /* resume, cancel, status */

/* -------------------------------------------------------------- parser hook */

CxNode *cx_coro_stmt(CxParseCtx *ctx, CxNodeKind kind, CxNode *expr,
                     CxSpan span) {
    CxNode *n = cx_node_new(ctx->arena, kind, span);
    if (!n) return NULL;
    if (kind == CX_NODE_CORO_AWAIT) n->lhs = expr; /* the awaited expression */
    else n->init = expr;                           /* yielded value / promise */
    return n;
}

/* ------------------------------------------------------------------ helpers */

static int has_attr(const CxNode *n, const char *name) {
    if (!n || !name) return 0;
    for (int i = 0; i < n->attrs.len; i++)
        if (n->attrs.items[i]->name && !strcmp(n->attrs.items[i]->name, name))
            return 1;
    return 0;
}

int cx_coro_is_coro(const CxNode *fn) {
    return fn && fn->kind == CX_NODE_FUNCTION && fn->promise != NULL;
}

/* `Cxo_<mangled fn>`: the promise/context type of a coroutine. */
static char *promise_type(CxArena *a, const char *ns, const char *name) {
    return cx_arena_printf(a, CORO_PREFIX "%s", cx_mangle(a, ns, name));
}

/* The step function of a promise type (derivable from the type alone). */
static char *step_fn(CxArena *a, const char *promise) {
    return cx_arena_printf(a, "%s__step", promise);
}

static int is_promise_type(const char *type) {
    return type && strncmp(type, CORO_PREFIX, strlen(CORO_PREFIX)) == 0;
}

/* A promise with a real `result` field (i.e. a non-`void` return type). */
static int has_result(const CxNode *fn) {
    return fn && fn->type && strcmp(fn->type, "void") != 0;
}

/* Append one field to a synthetic promise struct. `shape` carries the
 * declarator form (function-pointer fields) when there is one. */
static CxNode *add_field(CxArena *a, CxNode *ctx, const char *type,
                         const char *name, const CxNode *shape) {
    CxNode *vd = cx_node_new(a, CX_NODE_VAR_DECL, ctx->span);
    if (!vd) return NULL;
    vd->type = cx_arena_strdup(a, type ? type : "int");
    CxNode *d = cx_node_new(a, CX_NODE_EMPTY, ctx->span);
    d->name = cx_arena_strdup(a, name);
    if (shape) {
        d->is_funcptr = shape->is_funcptr;
        d->params = shape->params;
    }
    cx_vec_push(a, &vd->children, d);
    cx_vec_push(a, &ctx->children, vd);
    return vd;
}

/* ------------------------------------------------ semantic (collect) hook */

/* Register the promise struct of a `#[coro]` function and make the function's
 * symbol type the promise type, so `auto p = foo();` infers it. */
static int coro_collect(BuildCtx *c, CxNode *node, const char *ns,
                        const char *file) {
    if (!has_attr(node, "coro") || node->promise) return 0;
    if (node->kind != CX_NODE_FUNCTION) {
        cx_error(c->diags, node->span,
                 "`#[coro]` is only valid on a function");
        return 0;
    }

    char *ptype = promise_type(c->arena, ns, node->name);
    CxNode *ctx = cx_node_new(c->arena, CX_NODE_STRUCT, node->span);
    ctx->name = ptype;
    ctx->promise = node; /* marks the synthetic promise struct */
    node->promise = ctx;

    add_field(c->arena, ctx, "void *", "resume", NULL);
    add_field(c->arena, ctx, "volatile int", "cancel", NULL);
    add_field(c->arena, ctx, "Cx__CoroStatus", "status", NULL);

    CxSymbol *st = symbol_new(c->arena, ctx, NULL, CX_NODE_STRUCT, file);
    table_push(c->table, st);

    for (int i = 0; i < c->table->len; i++)
        if (c->table->items[i]->decl == node) {
            c->table->items[i]->type = ptype; /* the call yields a promise */
            break;
        }
    return 1;
}

/* ------------------------------------------------------------- the lowering */

typedef struct {
    const char *name;  /* local/parameter name as written */
    const char *field; /* context field, or NULL when it stayed on the stack */
    const char *type;  /* declared type */
} Bind;

typedef struct {
    BuildCtx *c;
    CxNode   *fn;  /* the function being lowered */
    CxNode   *ctx; /* its promise struct (coroutines only) */
    Bind     *sc;  /* scope: parameters + locals, innermost last */
    int       slen, scap;
    int       label;   /* resume-label counter (deterministic names) */
    int       in_coro; /* 1 inside a `#[coro]` body (hoist + cancel checks) */
} Coro;

static CxArena *ar(Coro *p) { return p->c->arena; }

static void push_bind(Coro *p, const char *name, const char *field,
                      const char *type) {
    if (!name) return;
    if (p->slen == p->scap) {
        int cap = p->scap ? p->scap * 2 : 16;
        Bind *items = (Bind *)cx_arena_alloc(ar(p), sizeof(Bind) * (size_t)cap);
        if (!items) return;
        if (p->sc && p->slen) memcpy(items, p->sc, sizeof(Bind) * (size_t)p->slen);
        p->sc = items;
        p->scap = cap;
    }
    p->sc[p->slen].name = name;
    p->sc[p->slen].field = field;
    p->sc[p->slen].type = type;
    p->slen++;
}

/* Innermost binding for `name`, or NULL when it is not a local/parameter. */
static const Bind *lookup_bind(const Coro *p, const char *name) {
    if (!p || !name) return NULL;
    for (int i = p->slen - 1; i >= 0; i--)
        if (p->sc[i].name && !strcmp(p->sc[i].name, name)) return &p->sc[i];
    return NULL;
}

static int field_reserved(const char *name) {
    return !strcmp(name, "resume") || !strcmp(name, "cancel") ||
           !strcmp(name, "status") || !strcmp(name, "result");
}

static int field_exists(const CxNode *ctx, const char *name) {
    for (int i = 0; i < ctx->children.len; i++) {
        CxNode *f = ctx->children.items[i];
        if (f->kind != CX_NODE_VAR_DECL) continue;
        for (int k = 0; k < f->children.len; k++)
            if (f->children.items[k]->name &&
                !strcmp(f->children.items[k]->name, name))
                return 1;
    }
    return 0;
}

/* A context field name for `name`, renamed when it would collide with the
 * bookkeeping fields or an already-hoisted local (block shadowing). */
static char *unique_field(Coro *p, const char *name) {
    if (!field_reserved(name) && !field_exists(p->ctx, name))
        return cx_arena_strdup(ar(p), name);
    for (int n = 2;; n++) {
        char *f = cx_arena_printf(ar(p), "%s__%d", name, n);
        if (!field_reserved(f) && !field_exists(p->ctx, f)) return f;
    }
}

/* ------------------------------------------------------- context expressions */

static CxNode *mk(Coro *p, CxNodeKind kind) {
    return cx_node_new(ar(p), kind, p->fn->span);
}

static CxNode *idn(Coro *p, const char *name) {
    CxNode *e = mk(p, CX_NODE_EXPR_IDENT);
    e->name = (char *)name;
    return e;
}

/* `__cx_coro->field` */
static CxNode *ctxf(Coro *p, const char *field) {
    CxNode *e = mk(p, CX_NODE_EXPR_ARROW);
    e->lhs = idn(p, CORO_CTX);
    e->name = (char *)field;
    return e;
}

static CxNode *dotf(Coro *p, CxNode *obj, const char *field) {
    CxNode *e = mk(p, CX_NODE_EXPR_FIELD);
    e->lhs = obj;
    e->name = (char *)field;
    return e;
}

static CxNode *asgn(Coro *p, CxNode *lhs, CxNode *rhs) {
    CxNode *e = mk(p, CX_NODE_EXPR_ASSIGN);
    e->name = "=";
    e->lhs = lhs;
    e->rhs = rhs;
    return e;
}

static CxNode *bin(Coro *p, const char *op, CxNode *lhs, CxNode *rhs) {
    CxNode *e = mk(p, CX_NODE_EXPR_BINARY);
    e->name = (char *)op;
    e->lhs = lhs;
    e->rhs = rhs;
    return e;
}

static CxNode *un(Coro *p, const char *op, CxNode *x) {
    CxNode *e = mk(p, CX_NODE_EXPR_UNARY);
    e->name = (char *)op;
    e->lhs = x;
    return e;
}

static CxNode *num(Coro *p, const char *v) {
    CxNode *e = mk(p, CX_NODE_EXPR_INT);
    e->name = (char *)v;
    return e;
}

static CxNode *calln(Coro *p, const char *fn, CxNode *arg) {
    CxNode *e = mk(p, CX_NODE_EXPR_CALL);
    e->name = (char *)fn;
    if (arg) cx_vec_push(ar(p), &e->children, arg);
    return e;
}

static CxNode *xstmt(Coro *p, CxNode *expr) {
    CxNode *s = mk(p, CX_NODE_EXPR_STMT);
    s->lhs = expr;
    return s;
}

static CxNode *blk(Coro *p, CxVec stmts) {
    CxNode *b = mk(p, CX_NODE_BLOCK);
    b->children = stmts;
    return b;
}

static CxNode *whilen(Coro *p, CxNode *cond, CxNode *body) {
    CxNode *w = mk(p, CX_NODE_WHILE);
    w->cond = cond;
    w->body = body;
    return w;
}

static CxNode *ifn(Coro *p, CxNode *cond, CxNode *then) {
    CxNode *i = mk(p, CX_NODE_IF);
    i->cond = cond;
    i->then = then;
    return i;
}

static CxNode *brk(Coro *p) { return mk(p, CX_NODE_BREAK); }

static CxNode *retn(Coro *p) { return mk(p, CX_NODE_RETURN); }

static void vec_push(Coro *p, CxVec *v, CxNode *n) {
    cx_vec_push(ar(p), v, n);
}

/* `__cx_coro->status = <constant>;` */
static CxNode *status_stmt(Coro *p, const char *constant) {
    return xstmt(p, asgn(p, ctxf(p, "status"), idn(p, constant)));
}

/* `__cx_coro->resume = 0;` */
static CxNode *clear_resume(Coro *p) {
    return xstmt(p, asgn(p, ctxf(p, "resume"), num(p, "0")));
}

/* -------------------------------------------------------------- exit paths */

/* `<T>__dtor(&__cx_coro->field);` for every hoisted object, reverse order. */
static void push_dtors(Coro *p, CxVec *out) {
    for (int i = p->ctx->children.len - 1; i >= 0; i--) {
        CxNode *f = p->ctx->children.items[i];
        if (f->kind != CX_NODE_VAR_DECL || !f->type || strchr(f->type, '*'))
            continue;
        char *dtor = cx_raii_dtor_name(ar(p), p->c->table, f->type);
        if (!dtor) continue;
        for (int k = f->children.len - 1; k >= 0; k--) {
            CxNode *d = f->children.items[k];
            if (field_reserved(d->name)) continue; /* bookkeeping / result */
            vec_push(p, out, xstmt(p, calln(p, dtor, un(p, "&", ctxf(p, d->name)))));
        }
    }
}

/* The statements that end the coroutine with `status` (and, when `value` is
 * given, publish it as the result). Wrapped in a block so it can replace a
 * single statement. */
static CxNode *lower_exit(Coro *p, const char *status, CxNode *value) {
    CxVec v = cx_vec_empty();
    if (value) {
        if (has_result(p->fn))
            vec_push(p, &v, xstmt(p, asgn(p, ctxf(p, "result"), value)));
        else
            cx_error(p->c->diags, value->span,
                     "`#[coro]` function '%s' returns void; it cannot yield or "
                     "return a value", p->fn->name);
    }
    vec_push(p, &v, status_stmt(p, status));
    vec_push(p, &v, clear_resume(p));
    push_dtors(p, &v);
    vec_push(p, &v, retn(p));
    return blk(p, v);
}

/* --------------------------------------------------------------- lowering */

static void lower_block(Coro *p, CxNode *b);
static CxNode *lower_stmt(Coro *p, CxNode *s);

/* Rewrite identifiers naming a hoisted local to `__cx_coro->field`. */
static void lower_expr(Coro *p, CxNode *e) {
    if (!e) return;
    if (e->kind == CX_NODE_EXPR_IDENT) {
        const Bind *b = lookup_bind(p, e->name);
        if (b && b->field) {
            e->name = (char *)b->field;
            e->hoisted = 1;
        }
        return;
    }
    lower_expr(p, e->lhs);
    lower_expr(p, e->rhs);
    lower_expr(p, e->init);
    lower_expr(p, e->cond);
    lower_expr(p, e->then);
    lower_expr(p, e->els);
    lower_expr(p, e->incr);
    lower_expr(p, e->body);
    for (int i = 0; i < e->children.len; i++) lower_expr(p, e->children.items[i]);
}

/* Does `n` (or anything nested) suspend the coroutine? Used for the live-range
 * rule: a local whose remaining scope holds a suspension is hoisted. */
static int suspends(const CxNode *n) {
    if (!n) return 0;
    if (n->kind == CX_NODE_CORO_YIELD || n->kind == CX_NODE_CORO_AWAIT) return 1;
    if (suspends(n->lhs) || suspends(n->rhs) || suspends(n->init) ||
        suspends(n->body) || suspends(n->cond) || suspends(n->then) ||
        suspends(n->els) || suspends(n->incr))
        return 1;
    for (int i = 0; i < n->children.len; i++)
        if (suspends(n->children.items[i])) return 1;
    return 0;
}

/* The initialization statement of a hoisted local: `__cx_coro->f = init;`, or
 * `T__ctor(&__cx_coro->f, args);` when the initializer is a constructor call. */
static CxNode *hoist_init(Coro *p, const char *field, CxNode *init) {
    CxNode *lhs = ctxf(p, field);
    if (init->kind == CX_NODE_EXPR_CALL && !init->lhs && init->name) {
        CxSymbol *st = cx_sema_find_struct(p->c->table, init->name);
        if (st && st->ctor) {
            CxNode *call = mk(p, CX_NODE_EXPR_CALL);
            call->name = cx_arena_printf(ar(p), "%s__ctor",
                                         cx_mangle(ar(p), st->ns, st->name));
            cx_vec_push(ar(p), &call->children, un(p, "&", lhs));
            for (int i = 0; i < init->children.len; i++)
                cx_vec_push(ar(p), &call->children, init->children.items[i]);
            return xstmt(p, call);
        }
    }
    return xstmt(p, asgn(p, lhs, init));
}

/* One side of an `await`: the promise variable and its promise type. */
typedef struct {
    CxNode     *ref;  /* a reference to the variable (hoist-aware) */
    const char *type; /* its promise type */
} OpRef;

/* Resolve an `await` operand to a promise variable. Only a plain variable is
 * supported (a promise has to outlive the suspension). */
static int op_ref(Coro *p, CxNode *op, OpRef *out) {
    if (!op || op->kind != CX_NODE_EXPR_IDENT || !op->name) return 0;
    const Bind *b = lookup_bind(p, op->name);
    CxNode *ref = NULL;
    const char *type = NULL;
    if (b) {
        type = b->type;
        ref = mk(p, CX_NODE_EXPR_IDENT);
        ref->name = (char *)(b->field ? b->field : b->name);
        ref->hoisted = b->field != NULL;
    } else {
        CxSymbol *g = cx_sema_find_symbol(p->c->table, op->name);
        if (g && g->type) {
            type = g->type;
            ref = idn(p, op->name);
        }
    }
    if (!ref || !is_promise_type(type)) return 0;
    out->ref = ref;
    out->type = type;
    return 1;
}

/* `if (__cx_coro->cancel) { …canceled…; <kids>.cancel = 1; return; }` — the
 * cancel check every resume point performs, including while blocked on `await`.
 * NULL outside a coroutine (a plain caller has no context to check). */
static CxNode *cancel_check(Coro *p, OpRef *kids, int nkids) {
    if (!p->in_coro) return NULL;
    CxVec v = cx_vec_empty();
    vec_push(p, &v, status_stmt(p, "CX_CORO_CANCELED"));
    vec_push(p, &v, clear_resume(p));
    for (int i = 0; i < nkids; i++)
        vec_push(p, &v,
                 xstmt(p, asgn(p, dotf(p, kids[i].ref, "cancel"), num(p, "1"))));
    vec_push(p, &v, retn(p));
    return ifn(p, ctxf(p, "cancel"), blk(p, v));
}

/* `while (p.status == CX_CORO_ACTIVE) { <cancel check>; <p>__step(&p); }` */
static CxNode *await_one(Coro *p, OpRef *side) {
    CxVec body = cx_vec_empty();
    CxNode *check = cancel_check(p, side, 1);
    if (check) vec_push(p, &body, check);
    vec_push(p, &body, xstmt(p, calln(p, step_fn(ar(p), side->type),
                                      un(p, "&", side->ref))));
    return whilen(p, bin(p, "==", dotf(p, side->ref, "status"),
                         idn(p, "CX_CORO_ACTIVE")),
                  blk(p, body));
}

/* `await (a || b)` — step both, left to right, and stop as soon as one is done.
 * The other side is left untouched (still `active`), so it can be awaited later;
 * canceling it is the explicit `terminate p;`. (A *race* that abandons the loser
 * is a scheduling policy for the caller, not `||` semantics.) */
static CxNode *await_any(Coro *p, OpRef *a, OpRef *b) {
    CxVec body = cx_vec_empty();
    OpRef both[2] = {*a, *b};
    CxNode *check = cancel_check(p, both, 2);
    if (check) vec_push(p, &body, check);
    vec_push(p, &body, ifn(p, bin(p, "==", dotf(p, a->ref, "status"),
                                  idn(p, "CX_CORO_ACTIVE")),
                           xstmt(p, calln(p, step_fn(ar(p), a->type),
                                          un(p, "&", a->ref)))));
    vec_push(p, &body, ifn(p, bin(p, "!=", dotf(p, a->ref, "status"),
                                  idn(p, "CX_CORO_ACTIVE")),
                           brk(p)));
    vec_push(p, &body, ifn(p, bin(p, "==", dotf(p, b->ref, "status"),
                                  idn(p, "CX_CORO_ACTIVE")),
                           xstmt(p, calln(p, step_fn(ar(p), b->type),
                                          un(p, "&", b->ref)))));
    vec_push(p, &body, ifn(p, bin(p, "!=", dotf(p, b->ref, "status"),
                                  idn(p, "CX_CORO_ACTIVE")),
                           brk(p)));
    CxNode *cond = bin(p, "&&",
                       bin(p, "==", dotf(p, a->ref, "status"),
                           idn(p, "CX_CORO_ACTIVE")),
                       bin(p, "==", dotf(p, b->ref, "status"),
                           idn(p, "CX_CORO_ACTIVE")));
    return whilen(p, cond, blk(p, body));
}

/* `await (a && b)` — drive both to completion, in order. */
static CxNode *await_all(Coro *p, OpRef *a, OpRef *b) {
    CxVec v = cx_vec_empty();
    vec_push(p, &v, await_one(p, a));
    vec_push(p, &v, await_one(p, b));
    return blk(p, v);
}

/* `await ( … );` */
static CxNode *lower_await(Coro *p, CxNode *s) {
    CxNode *e = s->lhs;
    OpRef a, b;

    if (e && e->kind == CX_NODE_EXPR_BINARY && e->name &&
        (!strcmp(e->name, "||") || !strcmp(e->name, "&&"))) {
        if (!op_ref(p, e->lhs, &a) || !op_ref(p, e->rhs, &b)) {
            cx_error(p->c->diags, s->span,
                     "`await (%s)` needs two promise variables", e->name);
            return s;
        }
        return !strcmp(e->name, "||") ? await_any(p, &a, &b)
                                      : await_all(p, &a, &b);
    }
    if (!op_ref(p, e, &a)) {
        cx_error(p->c->diags, s->span,
                 "`await` needs a promise variable (e.g. `auto c = foo();` then "
                 "`await (c);`)");
        return s;
    }
    CxVec out = cx_vec_empty();
    vec_push(p, &out, await_one(p, &a));
    return blk(p, out);
}

static CxNode *lower_stmt(Coro *p, CxNode *s) {
    if (!s) return NULL;
    switch (s->kind) {
    case CX_NODE_BLOCK:
        lower_block(p, s);
        return s;
    case CX_NODE_IF:
        lower_expr(p, s->cond);
        s->then = lower_stmt(p, s->then);
        s->els = lower_stmt(p, s->els);
        return s;
    case CX_NODE_WHILE:
    case CX_NODE_DO:
        lower_expr(p, s->cond);
        s->body = lower_stmt(p, s->body);
        return s;
    case CX_NODE_FOR:
        lower_expr(p, s->lhs);
        lower_expr(p, s->cond);
        lower_expr(p, s->incr);
        s->body = lower_stmt(p, s->body);
        return s;
    case CX_NODE_SWITCH:
        lower_expr(p, s->cond);
        s->body = lower_stmt(p, s->body);
        return s;
    case CX_NODE_CASE:
        lower_expr(p, s->lhs);
        s->body = lower_stmt(p, s->body);
        return s;
    case CX_NODE_DEFAULT:
    case CX_NODE_LABEL:
        s->body = lower_stmt(p, s->body);
        return s;
    case CX_NODE_RETURN:
        lower_expr(p, s->init);
        /* Inside a coroutine a `return` ends it (status + dtors + resume clear);
         * in a plain function it stays an ordinary return. */
        return p->in_coro ? lower_exit(p, "CX_CORO_FINISHED", s->init) : s;
    case CX_NODE_CORO_YIELD:
        if (!p->in_coro) {
            cx_error(p->c->diags, s->span,
                     "`yield` is only valid inside a `#[coro]` function");
            return NULL;
        }
        lower_expr(p, s->init);
        if (s->init && !has_result(p->fn)) {
            cx_error(p->c->diags, s->init->span,
                     "`#[coro]` function '%s' returns void; `yield` cannot "
                     "carry a value", p->fn->name);
            s->init = NULL;
        }
        s->name = cx_arena_printf(ar(p), "__cx_resume_%d", ++p->label);
        return s;
    case CX_NODE_CORO_TERMINATE:
        if (s->init) { /* `terminate <promise>;` — external cancel */
            lower_expr(p, s->init);
            return s;
        }
        if (!p->in_coro) {
            cx_error(p->c->diags, s->span,
                     "`terminate` is only valid inside a `#[coro]` function; "
                     "use `terminate <promise>;` to cancel one");
            return NULL;
        }
        return lower_exit(p, "CX_CORO_TERMINATED", NULL);
    case CX_NODE_CORO_AWAIT:
        return lower_await(p, s);
    default:
        lower_expr(p, s);
        return s;
    }
}

static void lower_block(Coro *p, CxNode *b) {
    int save = p->slen;
    CxVec out = cx_vec_empty();
    for (int i = 0; i < b->children.len; i++) {
        CxNode *st = b->children.items[i];
        if (st->kind != CX_NODE_VAR_DECL) {
            CxNode *r = lower_stmt(p, st);
            if (r) vec_push(p, &out, r);
            continue;
        }
        /* Hoist only when the local's remaining scope suspends: everything from
         * here to the end of this block (nested blocks included) is scanned. */
        int hoist = 0;
        for (int k = i; p->in_coro && k < b->children.len && !hoist; k++)
            hoist = suspends(b->children.items[k]);

        if (!hoist) {
            for (int k = 0; k < st->children.len; k++)
                if (st->children.items[k]->name)
                    push_bind(p, st->children.items[k]->name, NULL, st->type);
            /* Still a stack local, but its initializer may read a hoisted one. */
            lower_expr(p, st);
            vec_push(p, &out, st);
            continue;
        }
        for (int k = 0; k < st->children.len; k++) {
            CxNode *d = st->children.items[k];
            if (!d->name) continue;
            char *field = unique_field(p, d->name);
            add_field(ar(p), p->ctx, st->type, field, d);
            CxNode *initstmt = NULL;
            if (d->init) {
                lower_expr(p, d->init); /* the local is not in scope yet */
                initstmt = hoist_init(p, field, d->init);
            }
            push_bind(p, d->name, field, st->type);
            if (initstmt) vec_push(p, &out, initstmt);
        }
    }
    b->children = out;
    p->slen = save;
}

/* Lower a body that is *not* a coroutine: only `await` needs rewriting (into a
 * step loop), and `yield`/`terminate` are rejected. `await` works here because a
 * plain function may drive a promise to completion. */
static void lower_plain(BuildCtx *c, CxNode *fn) {
    if (!fn || !fn->body) return;
    Coro p;
    memset(&p, 0, sizeof p);
    p.c = c;
    p.fn = fn;
    for (int i = 0; i < fn->params.len; i++) {
        CxNode *prm = fn->params.items[i];
        if (prm->name && prm->type) push_bind(&p, prm->name, NULL, prm->type);
    }
    lower_block(&p, fn->body);
}

static void lower_coro(BuildCtx *c, CxNode *fn) {
    Coro p;
    memset(&p, 0, sizeof p);
    p.c = c;
    p.fn = fn;
    p.ctx = fn->promise;
    p.in_coro = 1;

    if (has_result(fn) && !field_exists(p.ctx, "result"))
        add_field(c->arena, p.ctx, fn->type, "result", NULL);
    /* Parameters are live across the whole body, so they live in the context. */
    for (int i = 0; i < fn->params.len; i++) {
        CxNode *prm = fn->params.items[i];
        if (!prm->name || !prm->type) continue;
        char *f = unique_field(&p, prm->name);
        add_field(c->arena, p.ctx, prm->type, f, prm);
        push_bind(&p, prm->name, f, prm->type);
    }
    if (!fn->body) return; /* a declaration only (e.g. in a `.hx`) */

    lower_block(&p, fn->body);
    cx_vec_push(c->arena, &fn->body->children,
                lower_exit(&p, "CX_CORO_FINISHED", NULL));
}

/* Walk the tree: lower every coroutine body (and every plain body, for `await`). */
static void walk_coro(BuildCtx *c, CxNode *n) {
    if (!n) return;
    switch (n->kind) {
    case CX_NODE_TRANSLATION_UNIT:
    case CX_NODE_NAMESPACE:
        for (int i = 0; i < n->children.len; i++)
            walk_coro(c, n->children.items[i]);
        return;
    case CX_NODE_STRUCT:
        for (int i = 0; i < n->children.len; i++)
            if (n->children.items[i]->kind != CX_NODE_VAR_DECL)
                walk_coro(c, n->children.items[i]);
        return;
    case CX_NODE_CONSTRUCTOR:
    case CX_NODE_DESTRUCTOR:
    case CX_NODE_IMPL_METHOD:
        lower_plain(c, n);
        return;
    case CX_NODE_FUNCTION:
        if (n->promise) lower_coro(c, n);
        else lower_plain(c, n);
        return;
    default:
        return;
    }
}

/* Append every coroutine's promise struct to the tree, so codegen emits the
 * type in its struct phase (the symbol already exists for typing). */
static void collect_promises(CxArena *a, CxNode *n, CxVec *out) {
    if (!n) return;
    if (n->kind == CX_NODE_TRANSLATION_UNIT || n->kind == CX_NODE_NAMESPACE) {
        for (int i = 0; i < n->children.len; i++)
            collect_promises(a, n->children.items[i], out);
        return;
    }
    if (cx_coro_is_coro(n)) cx_vec_push(a, out, n->promise);
}

void cx_coro_pass(BuildCtx *c, CxNode *tu) {
    walk_coro(c, tu);
    if (!tu || tu->kind != CX_NODE_TRANSLATION_UNIT) return;
    /* Appended after the walk, so `collect` (which already ran) never sees the
     * synthetic structs and cannot register them under a namespace. */
    CxVec promises = cx_vec_empty();
    collect_promises(c->arena, tu, &promises);
    for (int i = 0; i < promises.len; i++)
        cx_vec_push(c->arena, &tu->children, promises.items[i]);
}

/* ---------------------------------------------------------------- codegen */

/* The `CX_CORO_*` status enum, emitted once per translation unit (and guarded,
 * so a paired `.h`/`.c` pair that both request it still compiles). */
static void emit_status(Emit *e) {
    if (e->coro_status) return;
    e->coro_status = 1;
    cx_buf_puts(e->out, "#ifndef CX_CORO_STATUS\n#define CX_CORO_STATUS\n"
                        "typedef enum {\n"
                        "    CX_CORO_FINISHED = 0, CX_CORO_CANCELED,\n"
                        "    CX_CORO_TERMINATED, CX_CORO_ACTIVE\n"
                        "} Cx__CoroStatus;\n"
                        "#endif\n");
}

static void emit_params(Emit *e, CxNode *fn) {
    cx_buf_putc(e->out, '(');
    if (fn->params.len == 0) cx_buf_puts(e->out, "void");
    for (int i = 0; i < fn->params.len; i++) {
        if (i) cx_buf_puts(e->out, ", ");
        emit_decl(e, fn->params.items[i]);
    }
    cx_buf_putc(e->out, ')');
}

/* `yield;` / `yield expr;` — store the resume label, return, and check cancel
 * at the resume point (the flag is `volatile`, so an ISR may set it). */
static void emit_yield(Emit *e, CxNode *n) {
    ind(e);
    cx_buf_printf(e->out, "%s->resume = &&%s;\n", CORO_CTX,
                  n->name ? n->name : "__cx_resume");
    if (n->init) {
        ind(e);
        cx_buf_printf(e->out, "%s->result = ", CORO_CTX);
        emit_expr(e, n->init);
        cx_buf_puts(e->out, ";\n");
    }
    ind(e);
    cx_buf_puts(e->out, "return;\n");
    cx_buf_printf(e->out, "%s:;\n", n->name ? n->name : "__cx_resume");
    ind(e);
    cx_buf_printf(e->out,
                  "if (%s->cancel) { %s->status = CX_CORO_CANCELED; "
                  "%s->resume = 0; return; }\n",
                  CORO_CTX, CORO_CTX, CORO_CTX);
}

/* `terminate <promise>;` — the external cancel: set the flag the step checks. */
static void emit_cancel_promise(Emit *e, CxNode *n) {
    ind(e);
    emit_expr(e, n->init);
    cx_buf_puts(e->out, ".cancel = 1;\n");
}

static void emit_step_def(Emit *e, CxNode *fn, const char *ptype,
                          const char *step) {
    cx_emit_line(e->out, fn->span.first_line, e->file);
    ind(e);
    cx_buf_printf(e->out, "void %s(struct %s *%s)\n", step, ptype, CORO_CTX);
    cx_buf_puts(e->out, "{\n");
    e->indent++;
    ind(e);
    cx_buf_printf(e->out,
                  "if (%s->cancel) { %s->status = CX_CORO_CANCELED; "
                  "%s->resume = 0; return; }\n",
                  CORO_CTX, CORO_CTX, CORO_CTX);
    ind(e);
    cx_buf_printf(e->out, "if (%s->resume) goto *%s->resume;\n", CORO_CTX,
                  CORO_CTX);
    for (int i = 0; fn->body && i < fn->body->children.len; i++)
        emit_stmt(e, fn->body->children.items[i]);
    e->indent--;
    cx_buf_puts(e->out, "}\n\n");
}

/* The user-facing function: build a fresh promise and copy the parameters in. */
static void emit_init_def(Emit *e, CxNode *fn, const char *ptype,
                          const char *name) {
    cx_emit_line(e->out, fn->span.first_line, e->file);
    ind(e);
    cx_buf_printf(e->out, "struct %s %s", ptype, name);
    emit_params(e, fn);
    cx_buf_puts(e->out, "\n{\n");
    e->indent++;
    ind(e);
    cx_buf_printf(e->out, "struct %s __cx_ctx = {0};\n", ptype);
    ind(e);
    cx_buf_puts(e->out, "__cx_ctx.status = CX_CORO_ACTIVE;\n");

    /* Parameter fields follow the bookkeeping ones (and `result`), in order. */
    int base = CORO_BOOKKEEPING + (has_result(fn) ? 1 : 0);
    for (int i = 0; i < fn->params.len; i++) {
        CxNode *prm = fn->params.items[i];
        if (!prm->name) continue;
        int idx = base + i;
        CxNode *f = idx < fn->promise->children.len
                        ? fn->promise->children.items[idx]
                        : NULL;
        const char *field = (f && f->kind == CX_NODE_VAR_DECL &&
                             f->children.len > 0)
                                ? f->children.items[0]->name
                                : prm->name;
        ind(e);
        cx_buf_printf(e->out, "__cx_ctx.%s = %s;\n", field, prm->name);
    }
    ind(e);
    cx_buf_puts(e->out, "return __cx_ctx;\n");
    e->indent--;
    cx_buf_puts(e->out, "}\n");
}

static int coro_emit(Emit *e, CxNode *n, const char *ns, int phase) {
    /* The synthetic promise struct. Its layout depends on the body (the hoisted
     * locals), so it is defined by the file that holds that body: a body-less
     * declaration only forward-declares it. In a paired `.c` the struct phases
     * are skipped, so the owning function emits it right before its prototypes
     * instead (see below), and the struct node itself then emits nothing. */
    if (n->kind == CX_NODE_STRUCT && n->promise) {
        int defined_here = n->promise->body != NULL;
        if (phase == 1) {
            if (!defined_here) {
                ind(e);
                cx_buf_printf(e->out, "struct %s;\n", n->name);
                return 1;
            }
            emit_status(e);
            return 0; /* an ordinary struct: core emits the definition */
        }
        if (phase == 2 && e->skip_types)
            return defined_here ? 1 : 0; /* already/only emitted by its function */
        return 0;
    }
    if (n->kind == CX_NODE_FUNCTION && n->promise) {
        const char *ptype = n->promise->name;
        CxSymbol *sym = cx_sema_find_function(e->sema, n->name);
        char *mangled = (sym && sym->export_name)
                            ? sym->export_name
                            : cx_mangle(e->arena, ns, n->name);
        char *step = step_fn(e->arena, ptype);
        if (phase == 2) {
            emit_status(e);
            /* Paired `.c`: the header cannot know the promise layout. */
            if (e->skip_types && n->body) emit_struct_pass(e, n->promise, NULL, 1);
            cx_emit_line(e->out, n->span.first_line, e->file);
            ind(e);
            cx_buf_printf(e->out, "void %s(struct %s *%s);\n", step, ptype,
                          CORO_CTX);
            ind(e);
            cx_buf_printf(e->out, "struct %s %s", ptype, mangled);
            emit_params(e, n);
            cx_buf_puts(e->out, ";\n");
            return 1;
        }
        if (phase == 4) {
            if (!n->body) return 1; /* declared here, defined in the paired .cx */
            emit_step_def(e, n, ptype, step);
            emit_init_def(e, n, ptype, mangled);
            return 1;
        }
        return 0;
    }
    if (phase != 4) return 0;
    if (n->kind == CX_NODE_CORO_YIELD) {
        emit_yield(e, n);
        return 1;
    }
    if (n->kind == CX_NODE_CORO_TERMINATE && n->init) {
        emit_cancel_promise(e, n);
        return 1;
    }
    return 0;
}

const CxFeature cx_feature_coro = {"coro", coro_collect, coro_emit};