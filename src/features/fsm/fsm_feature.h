#ifndef CX_FSM_FEATURE_H
#define CX_FSM_FEATURE_H

#include "../feature.h"

#define FSM_MAX 16

/* ------------------------------------------------------- flat (legacy) model */

typedef struct {
    const char *src;   /* state name, or "*"/"any"/"current" */
    const char *dst;
    const char *event; /* NULL: unconditional */
    const char *guards[FSM_MAX];
    int         nguards;
    const char *actions[FSM_MAX];
    int         nactions;
} FsmTrans;

typedef struct {
    const char **names;
    int          len;
    int          cap;
} FsmNames;

typedef struct {
    CxArena  *arena;
    FsmNames  states;
    FsmNames  events;
    FsmNames  guards;
    FsmNames  actions;
    FsmTrans *trans;
    int       ntrans;
    int       tcap;
} Fsm;

/* ------------------------------------------------------- hierarchical model */

/* A node is a state or an anonymous parallel *region*. The root (index 0) is the
 * machine's top scope; its children are the top-level states. A composite holds
 * either one sequential scope (its substates) or N parallel regions, each of
 * which is a sequential scope again — so nesting and parallelism compose. */
typedef enum { FSM_SIMPLE = 0, FSM_SEQ = 1, FSM_PARALLEL = 2 } FsmKind;

#define FSM_MAX_NODES 64
#define FSM_MAX_TRANS 128

typedef struct {
    const char *name; /* NULL/"" for an anonymous region */
    int         parent;
    FsmKind     kind;
} FsmNode;

typedef struct {
    int         src;      /* node index, or -1 when the source is `[*]` */
    int         dst;      /* node index, or -1 for `[*]`, -2 for `[current]` */
    int         scope;    /* node index of the scope the transition is declared in */
    const char *event;    /* NULL: unconditional */
    int         is_any;   /* source was `[any]` */
    const char *guards[FSM_MAX];
    int         nguards;
    const char *actions[FSM_MAX];
    int         nactions;
} FsmTransH;

typedef struct {
    CxArena   *arena;
    FsmNode   nodes[FSM_MAX_NODES];
    int       nnodes;
    FsmTransH trans[FSM_MAX_TRANS];
    int       ntrans;
    FsmNames  states; /* named (public) states, in declaration order */
    FsmNames  events;
    FsmNames  guards;
    FsmNames  actions;
    int       pub[FSM_MAX_NODES]; /* public enum value per node, or -1 */
    int       force_flat;         /* set when the machine has no hierarchy */
} FsmH;

/* Parse the captured `sm` body into `f` (sub-state blocks are flattened). */
void fsm_parse(CxArena *a, const char *body, Fsm *f);

/* Does the body use nested/parallel states (`state …` / `| { … }`)? */
int  fsm_is_hierarchical(const char *body);

/* Parse a hierarchical body. `fsm_parse_h` fills the node tree, the public
 * state/event/guard/action lists and the resolved transitions. */
void fsm_parse_h(CxArena *a, const char *body, FsmH *f);

/* The public state/event names of a machine body (for the `#[str]` helpers),
 * whichever model the body uses. */
void fsm_public_names(CxArena *a, const char *body, FsmNames *states,
                      FsmNames *events);

/* The guard/action member names of a machine body (for LSP completion of the
 * machine struct's `guard_<g>` / `action_<a>` fields). */
void fsm_member_names(CxArena *a, const char *body, FsmNames *guards,
                      FsmNames *actions);

/* The machine's `<M>__State`/`<M>__Event` enums, struct/typedefs and API. */
void emit_fsm_def(Emit *e, CxNode *n, const char *ns);
void emit_fsm_protos(Emit *e, CxNode *n, const char *ns);
void emit_fsm_funcs(Emit *e, CxNode *n, const char *ns);

/* Namespace-aware spelling of a machine-derived C name: given `Machine__State`,
 * `Machine__event__start`, `Machine__init`, … return the name with the machine
 * prefix qualified to its namespace (`aa__Machine__…`); NULL when `name` is not
 * derived from a known machine. */
const char *cx_fsm_cname(Emit *e, const char *name);

/* The body of the `sm <name>` definition known to `sema` (preferring a
 * non-empty body), or NULL. Used by a body-less `sm Name;` declaration and by
 * the `#[str]` helpers. */
const char *cx_fsm_body(const CxSymbolTable *sema, const char *name);

extern const CxFeature cx_feature_fsm;

#endif /* CX_FSM_FEATURE_H */
