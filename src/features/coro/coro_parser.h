#ifndef CX_CORO_PARSER_H
#define CX_CORO_PARSER_H

#include "cx/ast.h"
#include "cx/parser.h"

/* Parser hook for the coroutine statements (called from `grammar/parser.y`):
 * build a `CX_NODE_CORO_YIELD` / `_AWAIT` / `_TERMINATE` node. `expr` is the
 * yielded value, the awaited expression or the promise to cancel (NULL for the
 * operand-less forms). */
CxNode *cx_coro_stmt(CxParseCtx *ctx, CxNodeKind kind, CxNode *expr,
                     CxSpan span);

#endif /* CX_CORO_PARSER_H */