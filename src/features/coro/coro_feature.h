#ifndef CX_CORO_FEATURE_H
#define CX_CORO_FEATURE_H

#include "../feature.h"

/* `#[coro]` coroutines: `yield`, `await`, `terminate`.
 *
 * A `#[coro]` function becomes a *promise* struct (its resumable context) plus a
 * step function (the lowered body, resumed through `&&label` / `goto *`) and an
 * init function (the user-facing call, returning the promise). Locals and
 * parameters whose live range spans a suspension are hoisted into the context;
 * `cx_coro_pass` performs that hoist and lowers `await`/`terminate`/`return`.
 * Named constants come from a `CX_CORO_*` status enum emitted in the preamble. */

/* True when `fn` is a `#[coro]` function (its promise struct was built). */
int cx_coro_is_coro(const CxNode *fn);

/* Run the coroutine pass over a translation unit: build the promise structs
 * (already registered as symbols by `collect`), hoist resume-spanning locals and
 * lower the coroutine statements. Run after `auto` inference / receiver
 * resolution, before the check passes. */
void cx_coro_pass(BuildCtx *c, CxNode *tu);

extern const CxFeature cx_feature_coro;

#endif /* CX_CORO_FEATURE_H */