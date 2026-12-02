# Cx — Language reference

> **Single source for the implemented language surface.** Every rule below is
> stated as *syntax → lowers to*, with notes. Plain C is not repeated; this file
> documents what Cx adds on top of it.
>
> Related docs: [`technical.md`](./technical.md) (implementation map, codegen
> passes, gotchas), [`macro-rules.md`](./macro-rules.md) (full `macro_rules!`
> reference), [`generics.md`](./generics.md) (trait design rationale),
> [`roadmap.md`](./roadmap.md) (pending work),
> [`required-features.md`](./required-features.md) (remaining low-level C gaps).

**The core of the language.** Namespaces (§1), static traits (§9) and state
machines (§17) are what Cx is built around: `cx features` lists them first, as
the `core` group, ahead of everything else. The rest of this file is sugar that
can be left out per file.

Doc filenames are **lowercase kebab-case**.

## 1. `namespace` — qualified names

```cxc
namespace aa::bb {
    int f() { return 0; }
}
```

→ `int aa__bb__f(void) { return 0; }`

- A namespace body may hold any declaration. Declared names are mangled by
  joining the namespace path and the name with `__`: the language-level `::`
  becomes `__`, so `aa::bb` + `f` is `aa__bb__f`.
- A namespace is a name-mangling device rather than a scope object: a path may
  be written more than once and the names simply accumulate in the same
  `aa__bb__…` space.
- Names at file scope are not mangled.

## 2. Structs, constructors and destructors

```cxc
struct Buf {
    char *p;
    int n;

    Buf(int n_) {
        p = alloc(n_);
        n = n_;
    }

    ~Buf() {
        release(p);
    }
};
```

→

```c
struct Buf { char *p; int n; };
void Buf__ctor(struct Buf *self, int n_);
void Buf__dtor(struct Buf *self);
/* … `Buf__ctor` / `Buf__dtor` bodies … */
```

- A constructor is `Type(params) { … }` and a destructor is `~Type() { … }`,
  declared **inside** the struct; both names must equal the struct's.
- They lower to `void Type__ctor(struct Type *self, params)` and
  `void Type__dtor(struct Type *self)`.
- A destructor may be declared **without a body** — `~Type();`. This is the
  paired `.hx`/`.cx` idiom: the header declares the API (the ctor/dtor
  prototypes) and the `.cx` provides the bodies (`~Type() { … }`); the emitter
  never emits a definition for a body-less ctor/dtor. See
  `tests/golden/ool.hx` (declares `~Counter();`) with `ool.cx` (defines it).
  A constructor has **no** body-less form — after a type name, `(` is ambiguous
  with a function-pointer member `T (*fp)(…)` — so a header writes
  `Counter(int v) { }` as the placeholder; only the `.cx`'s body is emitted.
- Nested struct definitions are supported:
  `struct Outer { struct Inner { … }; … };`. Nested types are mangled through
  the enclosing path (`Outer::Inner` → `Outer__Inner`) and emitted before the
  embedder.
- Embedded (non-pointer) members of a struct type are wired into the enclosing
  ctor/dtor:
  - the constructor calls `<Field>__ctor(&self->field)` for members with a
    **zero-arg** constructor, before the body (declaration order);
  - the destructor calls `<Field>__dtor(&self->field)` for members with a
    destructor, after the body (reverse order).
- Pointer fields are never auto-constructed/destructed.

## 3. RAII

- A local whose type has a destructor is emitted with
  `__attribute__((cleanup(Type__dtor)))`, so the destructor runs on every scope
  exit (`return`, `break`, `continue`, `goto`, or falling off the block).
- Constructor calls: `T v(args);` and `T v = T(args);` both lower to
  `T v [cleanup]; T__ctor(&v, args);`.
- `#[cleanup(fn)] struct T { … }` makes a struct RAII-managed by calling `fn`
  at scope exit instead of the generated `Type__dtor`.
- `T v;` does **not** call a zero-arg constructor. Only `T v(args);` /
  `T v = T(args);` construct.
- There is **no move semantics**: returning an RAII local by value runs its
  destructor, so factories returning destructible handles are unsafe.
- If a struct embeds a destructible member but declares no `~T()`, the member
  destructors are not called (there is no hook).
- `#[ctor]` / `#[dtor]` attributes are rejected; the inline syntax is the only
  spelling.

## 4. Types and declarations

- A type is a **single token**: a built-in (`void char short int long float
  double unsigned signed _Bool bool size_t ptrdiff_t`) or any struct name.
- The C spelling of a struct type is **also** accepted: `struct T x;` /
  `struct T *p;` mean exactly `T x;` / `T *p;` when `T` is a Cx struct. The
  keyword is kept in the output (a struct that comes from an `#include`d header
  needs its tag) and the tag is mangled when `T` is a Cx struct, so
  `struct T *p;` inside `namespace ns` emits `struct ns__T *p;`. `struct T` also
  works in a cast and in `sizeof` (`(struct T *)p`, `sizeof(struct T)`).
  `T x;` stays the idiomatic Cx form (`declarations.struct_type_spelling`).
- **Arrays** are declared with a declarator: `T x[N]`, `T x[]` (for a
  string-initialised `char` array, or an incomplete type), and multiple
  dimensions `T m[2][3]`. They work on locals, file-scope variables, struct
  fields (`int samples[4];`), parameters (`int xs[]` decays as in C) and in a
  typedef (`typedef int Row[4];`). The dimensions are ordinary expressions, so
  `int a[n];` (a VLA) passes through as written.
- An **array of a destructible struct gets no automatic teardown**: RAII is
  installed with `__attribute__((cleanup(fn)))`, which runs on a variable, and
  an array is not a single object. Declare the array of pointers, or call the
  destructors explicitly (the same rule applies to arrays of trait-implementing
  structs, whose vtables are installed per object).
- A parameter list must name every parameter; C's `(void)` spelling of an empty
  list is not accepted — write `f()`. See §14 for the whole negative list.
- Pointers: `T *`. Function pointers: `T (*name)(params)` — the parameter list
  may be empty or unnamed, e.g. `int (*cmp)(int, int)`.
- Multiple words concatenate into one type (`unsigned int`, `long long`,
  `const char *`); `const` / `volatile` are seeded as type words.
- `typedef <type> <declarator>;` defines an alias (including function pointers
  and arrays: `typedef int Row[4];`), registers the name as a type, and emits the
  alias verbatim.
- Multiple declarators share one type: `int a, b = 2, c;` (each with its own
  optional initializer). A struct field list may do the same: `int x, y;`.
- A declaration is allowed at **file scope** as well as in a block
  (`int counter = 1;`, `int *p;`, `int a, b = 2;`). Each declarator becomes a
  global symbol of the declared type; the emitted C is the declaration itself,
  in the globals pass after the function bodies. A file-scope name keeps its
  **bare** C name even inside a `namespace` (see
  [`roadmap.md`](./roadmap.md) § *Tooling / infrastructure*), so it must be
  unique across the program. File-scope constructor calls are not supported
  (emitted as a comment).
- `auto x = expr;` infers from the initializer: a call's return type (including
  an `auto` function), a constructor call, a literal (`int` for an integer or
  character literal, `double` for a float), a string, a paren, a cast, a
  function parameter, a comparison/logical operand (`int`), a binary operand,
  or a global's type. The callee's return type must be known to cx: a function
  seen only in an `#include`d header is not, so `auto x = <C function>();`
  reports *cannot infer type for 'auto'* — write the type out.
- `auto` may be a **function return type**: `auto f(params) { return …; }`
  infers from the first `return expr;` and rewrites the function's symbol, so
  callers — including `auto` at the call site — see the resolved type. Inference
  is conservative: a returned local cannot be inferred (locals are not in the
  symbol table).
- **Multiple value unpacking**: `auto [a, b] = f();` declares `a` and `b` from
  the struct `f` returns, taking the fields in declaration order; `auto [a, c] =
  f()=>[a, c];` selects fields by name. It lowers to a temporary of the returned
  struct plus one typed declaration per target (`<FieldType> a = tmp.<field>;`).
- A bare identifier that names a function is emitted with its mangled name, so
  Cx functions can be passed as callbacks.

## 5. Expressions

Supported operators: `+ - * / %`, comparisons `== != < > <= >=`, logical
`&& || !`, bitwise `& | ^ ~ << >>`, increment/decrement `++ --` (prefix and
postfix), assignment `=` and the whole compound family `+= -= *= /= %= |= &= ^=
<<= >>=`, the conditional `cond ? a : b` (right-associative; binds tighter than
`=` and looser than `||`), unary `-`, casts `(T)expr`, `sizeof(...)` /
`sizeof expr`, field access `.` and `->`, subscript `[]`, address-of `&`,
dereference `*`, calls, and parentheses.

Literals pass through to the generated C **as written**: a decimal (`42`) or
octal (`052`) integer, a hex integer (`0x02`, `0xFFu`), an integer suffix (`4U`,
`1L`), a character literal with escapes (`'a'`, `'\n'`, `'\\'`) and a
floating-point literal (`3.5`, `.5`, `1e3`, `2.0f`, `1.`). Integer and character
literals are typed `int` for `auto` inference; a float literal is typed
`double`, so `auto half = 0.5f;` gives a `double` variable — write `float half =
0.5f;` to keep the single-precision type. The comma operator is the remaining
gap (§14). `cx features --json` answers all of this from one table.

### Associated calls — `Type::method(…)`

```cxc
Point p = Point::new(3, 4);
int x = Point::get_x(&p);
```

→ `struct Point p = Point__new(3, 4);`
  `int x = Point__get_x(&p);`

- `Type::name(args)` in expression position lowers to a call of the plain
  function `Type__name` (resolved and mangled like any other call).
- This is the explicit spelling of an associated function. The `.`/`->` form is
  sugar over it when the receiver's type is known.

### Receiver methods — `recv.method(…)`

```cxc
p.get_x();     // p is a Point
q->get_y();    // q is a Point *
```

→ `Point__get_x(&p);`
  `Point__get_y(q);`

- `recv.method(args)` and `recv->method(args)` resolve `recv`'s type from a
  **block-scoped** environment (function parameters and locals; also globals)
  and lower to `Type__method(&recv, args)`. A **pointer** receiver is passed
  through unchanged.
- Inside a constructor, destructor, or `implements` method body, `self` is bound
  to the enclosing struct as a pointer (`<Struct> *`), so `self.method(x)`
  lowers to `Type__method(self, x)`.
- An unresolved receiver — a C function-pointer field, an unknown type — is
  emitted verbatim as `recv.method(args)`, so it still compiles as a C call.
- The grammar distinguishes a method call from a field access by the `(` after
  the member; a `.`/`->` member with no `(` is always a field access.
- **Chained and computed receivers** lower too: the receiver is resolved first,
  so `a.b().c()` uses the return type of `A__b`, and `make().m()` /
  `arr[i].m()` / `(expr).m()` resolve through the call return type, struct
  member type, element type, parentheses or cast. When the receiver type cannot
  be inferred the call is left verbatim.

### `cast[T](expr)`

```cxc
int  n = cast[int](d);      // d is a double
char *p = cast[char *](q);  // q is an int *
```

→ `int n = (int)d;`
  `char *p = (char *)q;`

- `cast[type](expr)` is readable sugar for the C cast `(T)expr`; it lowers to
  the same `CX_NODE_EXPR_CAST`, so `auto` inference and receiver typing treat it
  identically. (The `#[cast]` attribute spelling is not provided — attributes
  attach to declarations, not expressions.)

## 6. Statements

Expression statements, `return`, blocks, `if`/`else`, `while`,
`do … while (cond);` (a single-statement body is emitted wrapped in braces),
`for (init; cond; incr)` (each clause optional; **no declaration-in-init**),
`break`, `continue`, `switch`/`case`/`default`, `goto` and labels (`name:`),
plus the coroutine statements `yield`, `await ( … );` and `terminate` (§18).

## 7. Preprocessor and `#line`

- Cx does **not** run the C preprocessor. A line beginning with `#` (`#include`,
  `#define`, …) is captured as the **prelude** and emitted verbatim at the top
  of the generated C (before the include guard, for a `.hx`).
- Generated C carries `#line N "file.cx"` directives so compiler diagnostics
  and GDB backtraces point back at the Cx source.

## 8. C interop

### `raw { … }`

A verbatim C block, captured with balanced braces and emitted unchanged.
Allowed at file scope, as a struct member, and as a statement. Use it for
macro-generated types (`klist_t(IntList)`), instantiations, or any C the Cx
parser cannot read.

```cxc
raw {
    #define CX_NOFREE(p) ((void)(p))
}
```

### `NAME!( … )` — C-macro invocation passthrough

```cxc
KLIST_INIT!(IntList, int, cx_nofree);
```

→ `KLIST_INIT(IntList, int, cx_nofree);`

- `NAME!(…)` whose `NAME` is **not** a `macro_rules!` macro is a **C macro**
  invocation. The balanced argument list is captured textually and emitted
  verbatim as `NAME(args)`.
- The arguments may be types or concatenated identifiers, which Cx expressions
  cannot spell.
- Allowed at file scope and statement position (not in expressions yet).
- Without a trailing `!(…)`, `NAME` stays a normal identifier.

## 9. Static traits — `trait` / `implements`

```cxc
trait Iterable {
    int len(self);
    int at(self, int i);
};

struct Row {
    int *cells;
    int n;

    implements Iterable {
        int len(self)        { return self->n; }
        int at(self, int i)  { return self->cells[i]; }
    }
};
```

→

```c
struct Iterable__vtable { int (*len)(void *); int (*at)(void *, int); };

struct Row { int *cells; int n; const struct Iterable__vtable *Iterable; };

static int Row__Iterable__len(void *self_);
static int Row__Iterable__at(void *self_, int i);
static const struct Iterable__vtable Row__Iterable__table = { … };
/* installed by `Row__ctor`: `self->Iterable = &Row__Iterable__table;` */
```

- One **static vtable type** per trait (`struct <Trait>__vtable`), shared by all
  implementers; the receiver slot is `void *`.
- One **static table** and one **static impl method per member**, named
  `Type__Trait__method`, per implementing struct.
- The struct carries a **pointer field named after the trait** (`Iterable`),
  installed by its constructor — so dispatch is explicit: `r.Iterable->len(&r)`.
  There is no hidden global type id.
- A default-constructed local `T v;` gets the table pointer by an assignment
  emitted right after the declaration; globals use a designated initializer.
- `self` is a keyword receiver; a struct may implement several traits.
- Conformance is **explicit and static**: sema checks that every required method
  is present with a matching signature (the `self` receiver is ignored). No
  structural/duck typing, no inheritance, no class vtables.
- A trait declares **method signatures only** — no associated types/constants
  and no supertraits (those are considered extensions).
- There is no postfix-call syntax yet, so reaching the table uses a
  function-pointer local: `int (*len)(void *) = r.T; len(&r);`.

Design rationale and open questions: [`generics.md`](./generics.md).

## 10. Attributes — `#[…]`

```cxc
#[inline]  int fast(void);
#[noreturn] void die(void);
#[export("c_api_name")] int api(void);
#[repr(packed)] struct P { char c; int i; };
```

- `#[name]` / `#[name(args)]` may precede an external declaration or a struct
  member; they stack, one per `#[…]`, and the argument text is captured
  verbatim.
- **Leading specifiers**: `#[inline]` → `inline`, `#[noreturn]` → `_Noreturn`.
- **`#[export("name")]`** — the function is emitted *and called* under the plain
  C name `name` (no namespace mangling).
- **`#[cleanup(fn)]`** on a struct — see §3.
- **`#[coro]`** on a function — see §18.
- **Passed through** as `__attribute__((…))`: `#[packed]` / `#[repr(packed)]`,
  `#[aligned(n)]`, `#[deprecated]`, `#[unused]`, `#[warn_unused_result]`,
  `#[naked]`, `#[section(…)]`, and any other name (unknown names become a raw C
  attribute).
- `#[test]` is ignored in the C output.
- `#[ctor]` / `#[dtor]` are errors — see §3.
- Attributes attach to a declaration (an external declaration or a struct
  member), not to statements.

## 11. Declarative macros — `macro_rules!`

```cxc
macro_rules! define_pair {
    ($name:ident, $t:ty) => {
        struct $name { $t a; $t b; };
    };
};

define_pair!(Point2, int);
```

→ `struct Point2 { int a; int b; };`

- A macro has one or more `(pattern) => { transcription }` rules; a pattern
  matches a token tree with metavariables and repetition.
- **Fragments**: `$x:ident`, `$x:field`, `$x:tt`, `$x:item`, `$x:block`, `$x:lit`,
  `$x:path`, `$x:ty`, `$x:expr`, `$x:stmt`, and `$x:method` (a qualified
  `Trait::member` reference). `$x:expr` / `$x:ty` capture to the next top-level
  `,` / `;`; `$x:item` captures a balanced group or a `;`-terminated run;
  `$x:block` captures a `{ … }`.
- **Repetition**: `$( … )*` / `$( … )+`, optionally with a separator
  (`$( … ),*`). Repetitions nest (`$( $( … )* )*`); each metavariable capture
  records the index path that reaches it. `##` concatenates tokens.
- `$name::method` in a transcription is the public spelling of the internal
  `Name__method` name; the expander records the origin so the LSP can jump from
  a generated method to the macro body.
- **`requires`**: an optional clause between the pattern and `=>` binds traits to
  metavariables — `($x:expr) requires $x: Iterable => { … }`, or several
  `requires $k: Hashable + Equatable, $v: Clone`. It is **checked** after the
  AST is built:
  - a **struct** binding must `implements` the trait;
  - a **primitive** binding (`int`, `unsigned int`, `const char`, …) satisfies
    the built-in capability traits `Hashable`, `Equatable`, `Comparable`,
    `Ordered` (and is an error otherwise);
  - an `ident`/`path` binding that is not a struct must name a method of the
    trait;
  - anything else (a C type Cx does not know) is not checkable and is skipped.
- Expansion is **textual, before parsing** (up to 64 passes), so a macro can
  generate types *and* functions; definitions are hoisted (an invocation may
  precede its definition), and `cx expand` prints the result for debugging.
- Macros may cross `import` boundaries: before expanding a source, the macro
  pass collects `macro_rules!` definitions from the files it imports
  (recursively, cycle-bounded).
- Trait members are reached in a transcription through the field named after the
  trait: `($x).Iterable->len`.
- The std catalog module `std/std.hx` provides `for!`: a `for`-over-containers
  lowering over `.len()` / `.at(i)` that binds each element with `auto`
  (`for!(x, seq, { … })`).

Full reference: [`macro-rules.md`](./macro-rules.md).

## 12. Headers and imports

`cx build foo.hx -o foo.h` emits a **declaration-only** header: an include
guard, typedefs, struct definitions, and prototypes (functions, constructors,
destructors) — no definitions. Pair it with a `.cx` that provides the `.c`
symbols, so hand-written C can `#include "foo.h"` and link `foo.c`.

A `.cx` can pull in another module with `import "mod.hx";`:

- the target is parsed, sharing the type-name set, so its types are visible to
  the importer;
- its declarations are merged into the symbol table for resolution only (never
  emitted);
- the generated C gets `#include "mod.h"`.

Imports are declaration-only. Paths resolve relative to the importing file.
**Each resolved path is imported once per build**: a module reached a second time
— through another sibling (two headers that both `import` a common third, a
"diamond") or through a cycle — is a no-op rather than a re-parse. Modules may
live in subdirectories — `import "std/std.hx";` generates `#include "std/std.h"`.

A diagnostic raised while parsing an import names **the imported file** (with
that file's line and column), never the importer: the parser switches the
reported file for the duration of the nested parse. The editor behaves the same
way — `cx lsp` publishes a diagnostic only under the document it belongs to.

**Paired `.hx`/`.cx` model.** When a `.cx` is built and a sibling `.hx` with the
same basename exists (`foo.cx` ⇄ `foo.hx`), the transpiler pairs them: the
generated `foo.c` starts with `#include "foo.h"` and skips the declarations the
header already provides (preamble, typedefs, struct definitions). Only the
definitions are emitted. The header is the single source of the type shape.

## 13. Name mangling

| Cx | C |
| :-- | :-- |
| `namespace a::b { void f(); }` | `a__b__f` |
| `struct Foo` (global) | `struct Foo` |
| `struct Foo` in `ns` | `struct ns__Foo` |
| nested `Outer::Inner` | `Outer__Inner` |
| `~Foo()` / `Foo()` in `ns` | `ns__Foo__dtor` / `ns__Foo__ctor` |
| `implements T` method `m` in `Foo` | `Foo__T__m` (static) |
| per-type trait table | `Foo__T__table` (static const) |
| trait vtable type `trait T` | `struct T__vtable` |

`__` is the reserved separator: do not use `__` in your own Cx identifiers.

## 14. What is *not* an extension

Cx accepts plain C declarations, statements and expressions (structs, enums,
typedefs, functions, file-scope variable declarations, `if`/`else`, `while`,
`do … while`, `for`, `switch`/`case`/`default`, `goto`/labels, the conditional
`?:`, casts, `sizeof`, pointer and array declarators, the `struct T x` spelling,
hex/suffixed/character/floating-point literals, the full compound-assignment
family, subscript `[]`, function-pointer declarators, …). It is **not** a
superset of C, though: a few C spellings are rejected on purpose. This table is
the negative list, in one place; the authoritative, machine-readable copy is
`cx features --json` (generated from the grammar, see
[`cli.md`](./cli.md)), and each construct it lists under
`diagnostics` names its own feature id in the diagnostic:

| not accepted | feature id | write instead |
| :-- | :-- | :-- |
| `typedef struct { … } T;` | `declarations.anonymous_struct_typedef` | `struct T { … };` then `typedef T U;` |
| `f(void)` | `declarations.void_param_list` | `f()` |
| the comma operator (`a = 1, b = 2`) | `expressions.comma` | separate statements |
| `for (int i = 0; …)` | `statements.declaration_in_for_init` | declare `i` before the loop |
| a type from an `#include`d header (`uint8_t`, `size_t`) | `declarations.c_typedef_from_include` | declare types in cx, or keep them in `raw` |
| `static` / `extern` / `inline` | `declarations.storage_class` | `#[inline]`; `raw` for linkage |

Structural points that are not about a single construct:

- A `struct` / `typedef` declaration requires a trailing `;`.
- An **array of a destructible struct** gets no automatic teardown (RAII runs on
  a variable, not on an array — see §4).
- A constructor/destructor is declared inside the struct; `#[ctor]` / `#[dtor]`
  are rejected. A body-less *constructor* declaration (`Counter(int);`) is not
  accepted — see [`technical.md`](./technical.md) §7.
- A file-scope `raw { … }` in a `.cx` that has a paired `.hx` is **dropped**
  (the header owns the declarations); declare state in the header, or in the
  `.cx` without a paired `.hx`.
- Names of locals/parameters are not offered by the *general* completion list —
  they are not in the symbol table — but they do drive receiver-type features.

[`required-features.md`](./required-features.md) groups the same gaps by theme,
with the klib/C-interop notes.

## 15. Keyword style

Cx-introduced keywords are **lowercase full words** — no abbreviations
(`implements`, not `impl`; `function`, not `func`). Existing **C keywords** keep
their C spelling (`return`, `struct`, `typedef`, `sizeof`, `const`, …), since C
compatibility is a goal. `yield`, `await` and `terminate` (§18) follow the
lowercase-full-word rule; `coro` is not a keyword — it is only spelled inside
the `#[coro]` attribute (§10). `sm` is always followed by a machine name (and a
`{` body, or `;` for a reference) (§17); inside an `sm` body `state` and `|` are
structural and not reserved elsewhere.

## 16. Enums and `#[str]`

```cxc
#[str]
enum Color {
    Red,
    Green = 4,
    Blue,
};

const char *name(Color c) { return Color::c_str(c); }
```

→

```c
typedef enum Color { Color__Red, Color__Green = 4, Color__Blue } Color;
const char *Color__c_str(Color v);   /* prototyped in phase 2 */
```

- An enum is `enum E { A, B = 2, … };`. Its name is registered as a type (so
  `E v;` parses). Members are emitted with the *bare* enum name as a prefix
  (`E__A`), so `E::A` (the `Type::member` spelling, lowered to `E__A`) resolves.
- The C tag and typedef are namespace-mangled (`ns__E`) just like a struct, so
  the enum can be used as a type in a namespace.
- **`#[str]`** makes codegen emit `E__c_str(E v)`, a `switch` returning each
  enumerator's spelling (`"Red"`, …) with a `""` fallback. It is a front-end
  attribute, never emitted as a C attribute.

## 17. State machines — `sm`

```cxc
sm Machine {
    [*] -> playing : start / log_play
    playing -> done : finish [can_stop] / log_stopped
    playing -> done : finish / log_wont_stop   // fallback when the guard fails
    done -> [*] / log_done
    [any] -> [current] / log_unexpected
}

// opt in to the `c_str` name helpers for the generated enums
#[str] enum Machine::State;
#[str] enum Machine::Event;

int  can_stop(Machine *m, Machine::State from, Machine::State to,
              Machine::Event event) { return *(int *)m->ctx; }
void log_play(Machine *m, Machine::State from, Machine::State to,
              Machine::Event event) {
    printf("%s -> %s (%s)\n", Machine::State::c_str(from),
           Machine::State::c_str(to), Machine::Event::c_str(event));
}

int run() {
    int allowed = 1;
    Machine m;
    m.init(&allowed);                 // lowers to Machine__init(&m, &allowed)
    m.guard_can_stop = can_stop;      // guards/actions are assignable …
    m.action_log_play = log_play;
    m.process_event(Machine::event::start);   // … events are enum constants
    return m.get_state();             // returns Machine::State
}
```

A `sm Name { … }` block is captured verbatim (like `raw { … }`) and expanded by
codegen. The machine is **flat** when its body only holds `Src -> Dst` rows, and
**hierarchical** when it uses `state Name:` sections and/or `| { … }` parallel
regions (below). A body-less `sm Name;` is a **reference** to a machine declared
in an imported `.hx` (see *paired `.hx`/`.cx`*). Generated C uses cx-style `__`
sub-namespacing off the machine name (nothing else in the body is a keyword —
`state` and `|` are only meaningful in this position):

- `Name__State` / `Name__Event` enums; their values are
  `Name__state__<s>` (incl. `Name__state__entry`) and `Name__event__<e>`. In Cx
  the types are written with the qualified spelling `Name::State` / `Name::Event`
  (and can be used in callback signatures); events as `Name::event::<e>`,
  states as `Name::state::<s>`. Every named state — simple or composite — gets a
  member; hierarchical machines may also carry an anonymous region between two
  named states.
- `#[str] enum Name::State;` / `#[str] enum Name::Event;` opt in to the `c_str`
  name helpers, emitted after the machine declaration (before the functions):
  `Name::State::c_str(v)` / `Name::Event::c_str(v)` return the state/event
  spelling (e.g. `"playing"`), with `""` as a fallback. Without the marker no
  helper is generated.
- `Name__Guard` = `int (*)(Name *m, Name__State from, Name__State to,
  Name__Event event)` and `Name__Action` = `void (*)(…)` with the same
  parameters. A callback always receives the **typed** machine, the `from` state
  (exited), the `to` state (entered) and the event — never bare integers. The
  *user* context is the machine's `void *ctx` field (set by `init`).
- `struct Name { Name__State state; void *ctx; Name__Guard guard_<g>; …;
  Name__Action action_<a>; … };` — one field per guard/action, **no fields for
  events** (events are enum constants and are not assignable). A hierarchical
  machine adds `unsigned long long active;`, an **active-state bitset** (one bit
  per state), since parallel regions can be active at once.
- `Name__init(&m, ctx)`, `Name__reset(&m)`, `Name__get_state(&m)` and
  `Name__process_event(&m, event)` — the event is a `Name__Event` and
  `get_state` returns a `Name__State` (not an `int`). All four are also reachable
  as `.`-method calls (`m.init(ctx)`, `m.process_event(ev)`, `m.get_state()`).
  On a hierarchical machine `get_state` returns a *representative* active state
  (the most recently entered named state) — read `active` for the full set.

Transition syntax:

- `Src -> Dst : Event [Guard1, Guard2] / Action1, Action2` — the event and the
  guard/action lists are optional (`/` may be omitted).
- `[*]` is the entry pseudo-state of the enclosing scope (`Name__state__entry`
  at the top level; the scope's entry when nested); `[any]` matches any state and
  is evaluated **last**, as a fallback; `[current]` as a destination keeps the
  current state.
- A state machine follows the **first matching transition** rule: transitions are
  tried in definition order, and a failed guard chain falls through to the next.
  This holds in a hierarchical machine too: the transitions declared on one
  source are alternatives, not parallel branches, so a guarded transition and a
  later same-event fallback never both fire.
- A guard chain `g1, g2` requires `g1 && g1(m, event) && g2 && g2(m, event)` —
  an **unregistered** (NULL) guard counts as `false`, so the transition does not
  fire. Actions are called in order; an unregistered action is skipped.
- Event constants are written `Name::event::<e>` (lowered to
  `Name__event__<e>`); the machine type itself is registered as a type, so
  `Name m;` works.

### Nested and parallel states

```cxc
sm Machine {
    [*] -> run : run / log_run
    state run:
    | {                                    // parallel region 1
        [*] -> playing : play / log_play
        playing -> [*] : done [can_stop] / log_done
    }
    | {                                    // parallel region 2
        [*] -> listening : capture / log_capture
        listening -> [*] : done / log_done
    }
}
```

- `state Name:` opens a **composite** state; it is named (`run`), so it is an
  ordinary member of `Machine::State`, and its substates are members too
  (`playing`, `listening`).
- The section body is one of: a brace section `{ … }`, a `| { … } | { … }`
  **parallel-region list**, or a run of substate rows that ends at the next
  sibling `state` (or the enclosing `}`). Sections nest, so composites compose.
- **Parallel** (`| …`): every region is active while the composite is active,
  and a dispatched event reaches each active region.
- **Dispatch.** Transition sources are tried deepest-first and **bubble up**
  through the ancestors, so a composite can handle an event its active substate
  did not. `[any]` runs only if nothing matched.
- `[*]` names the enclosing scope's entry; `X -> [*]` returns to that scope's
  entry (exits its active children).
- State names must be **unique machine-wide** (the resolver looks a name up by
  spelling); a referenced-but-undeclared name is auto-created as a simple state.

### Paired `.hx` / `.cx`

Following the header/implementation split (§12), the machine can be declared in
the `.hx` and implemented in the `.cx` without repeating the transition table:

```cxc
// foo.hx — the declaration
sm Machine {
    [*] -> idle : start / log_start
    idle -> running : go / log_go
}
void log_start(Machine *m, Machine::State from, Machine::State to,
               Machine::Event event);

// foo.cx — the implementation
import "foo.hx";
sm Machine;                              // emit the bodies here
void log_start(Machine *m, Machine::State from, Machine::State to,
               Machine::Event event) { … }
```

The bare `sm Machine;` emits only the generated function bodies (using the
table from the imported header). If you also want the `c_str` helpers defined in
the `.cx`, repeat the `#[str] enum Machine::State;` / `Machine::Event;` markers
there — a header cannot hold definitions.

### Namespaces

A machine declared inside a `namespace` keeps the Cx spelling bare (`Machine`,
`Machine::State`, `Machine::event::start`) but every generated C name carries
the namespace prefix: `app__Machine__State`, `app__Machine__init`,
`app__Machine__event__start`. Two namespaces can therefore each declare a
machine named `Machine`, and `.`-method calls / `Name::event::…` resolve as
usual.

### Editor support

Completion after a machine receiver (`m.` / `m->`) offers the API
(`init`/`reset`/`get_state`/`process_event`) and the fields (`state`, `ctx`,
`guard_<g>`, `action_<a>`), so the `wire(m)` boilerplate completes.

> Per-state `entry` / `exit` hooks and the planned trait interfaces for
> transitions are **not** generated yet — see [`roadmap.md`](./roadmap.md).

## 18. Coroutines — `#[coro]`

```cxc
struct work {
    int a;
    int b;

    work(int ra, int rb) {
        a = ra;
        b = rb;
    }
};

#[coro]
auto foo()
{
    int i = 0;
    for (i = 0; i < 3; ++i) {
        printf("attempt %d: not finished yet...\n", i);
        yield;                  // suspend; the promise stays `active`
    }
    work w(1, 2);               // `w` is live across the yields, so the
    return w;                   //   promise carries it, not the stack
}

#[coro]
auto inner()
{
    yield;
    return 41;
}

#[coro]
auto outer()
{
    auto c = inner();           // a promise, hoisted like any local
    await ( c );                // drive the sub-coroutine to completion
    return c.result + 1;        // a finished coro's `result` is readable
}

int main()
{
    auto coro = foo();          // `foo()` hands back a promise, not the result
    await ( coro );
    printf("coro result: %d %d\n", coro.result.a, coro.result.b);

    auto o = outer();
    await ( o );
    printf("stacked result: %d\n", o.result);
    return 0;
}
```

→ (abridged)

```c
#ifndef CX_CORO_STATUS
#define CX_CORO_STATUS
typedef enum {
    CX_CORO_FINISHED = 0, CX_CORO_CANCELED,
    CX_CORO_TERMINATED, CX_CORO_ACTIVE
} Cx__CoroStatus;
#endif

struct Cxo_foo {
    void * resume;              /* where to continue (`&&label`) */
    volatile int cancel;        /* `terminate p;` sets this */
    Cx__CoroStatus status;
    struct work result;         /* the function's return type */
    int i;                      /* hoisted local */
};
struct Cxo_inner { /* … int result; */ };
struct Cxo_outer { /* … int result; struct Cxo_inner c; */ };

void Cxo_foo__step(struct Cxo_foo *__cx_coro);
struct Cxo_foo foo(void);

void Cxo_foo__step(struct Cxo_foo *__cx_coro)
{
    if (__cx_coro->cancel) { __cx_coro->status = CX_CORO_CANCELED; __cx_coro->resume = 0; return; }
    if (__cx_coro->resume) goto *__cx_coro->resume;
    __cx_coro->i = 0;
    for (__cx_coro->i = 0; __cx_coro->i < 3; ++__cx_coro->i) {
        printf("attempt %d: not finished yet...\n", __cx_coro->i);
        __cx_coro->resume = &&__cx_resume_1;
        return;
__cx_resume_1:;
        if (__cx_coro->cancel) { __cx_coro->status = CX_CORO_CANCELED; __cx_coro->resume = 0; return; }
    }
    struct work w;
    work__ctor(&w, 1, 2);
    {
        __cx_coro->result = w;
        __cx_coro->status = CX_CORO_FINISHED;
        __cx_coro->resume = 0;
        return;
    }
}
```

- **`#[coro]` on a function** makes it a coroutine: the function *returns a
  promise* (`struct Cxo_<mangled fn>`) instead of the declared type, and a step
  function (`Cxo_<fn>__step`) resumes the body. `auto` still infers the
  **result** — `auto foo()` becomes a promise whose `result` field is the type
  of the returned expression. Callers write `auto p = foo();`; the promise type
  has no Cx spelling. `#[coro]` anywhere but on a function is an error.
- The **promise** is the coroutine's context: `resume` (the `&&label` to jump
  to), `cancel` (a `volatile` flag), `status`, then `result` — present only when
  the function is not `void` — then the parameters and the hoisted locals, in
  declaration order. A field name that collides with the four bookkeeping names,
  or with an already-hoisted local of an inner block, is emitted as `name__2`.
- **Statements** available inside a coroutine:
  - `yield;` / `yield expr;` — suspend. Status stays `active`, so the `await`
    that drives the promise keeps stepping it. `yield expr;` publishes the value
    into `result` immediately (a later `yield` overwrites it).
  - `return expr;` — finish, publishing `result` and setting status `finished`.
    A coroutine with more to do after the last statement gets an implicit
    `status = finished; resume = 0; return;` appended.
  - `terminate;` — return as-is with status `terminated`.
  - `terminate p;` — the **external cancel**: sets `p.cancel = 1` on another
    promise. Unlike `yield` and a bare `terminate;`, it is also valid outside a
    coroutine.
  - `await ( p );` — drive the promise `p` to completion. Also valid in a plain
    function (a caller is an ordinary loop, no scheduler).
- **`await` forms.** `await ( p );` is
  `while (p.status == CX_CORO_ACTIVE) { …; Cxo_x__step(&p); }`.
  `await ( a || b );` (any-of) steps `a` and `b` alternately, left to right, and
  stops as soon as one is done — the other is left `active`, so it can be
  awaited later or dropped. `await ( a && b );` (all-of) drives `a` to
  completion, then `b`. Both are lowered to plain loops, so there is **no C
  short-circuit**: exactly the wanted any/all semantics.
- **Cancellation is checked at every resume point**: at the step entry, after
  each `yield`'s resume label, and on every `await` iteration (a coroutine
  blocked on `await` never reaches a `yield`). The flag is `volatile`, so an ISR
  may set it. Canceling sets status `canceled`, clears `resume`, and marks every
  promise the coroutine was driving `cancel = 1` in turn. A canceled coroutine
  never reaches its `return`, so its `result` keeps its last value (zeroed if it
  never returned).
- **Hoisting — locals whose live range spans a suspension live in the promise.**
  `resume` is a *code* address: after a `yield`'s `return` the frame is gone, so
  resuming jumps into code whose stack locals no longer exist. Stackful
  coroutines would need a per-coroutine stack (`setjmp`/`longjmp`, `ucontext`),
  which is non-portable and too costly for embedded, so the transpiler hoists:
  - **parameters** are always live across the whole body, so every parameter is
    a promise field;
  - a **local** is hoisted when its remaining block scope (to the end of the
    enclosing block, nested blocks included) contains a `yield`/`await`; a local
    declared *after* the last suspension stays on the stack (its initializer may
    still read a hoisted one);
  - a hoisted local is only ever touched through `__cx_coro->field`, so the
    `await`/`yield` loops and the `for`/`while`/`switch` bodies are plain Cx —
    the body lowers to a resumable function, not to a state machine.
- **RAII across a suspension falls out of hoisting.** A hoisted destructible
  object has no C local and no `cleanup` attribute: its constructor runs once
  (on the first step) and a single `<Type>__dtor(&__cx_coro->field)` is emitted
  at the coroutine's exit, in reverse field order. A local whose scope holds no
  suspension keeps normal RAII — its destructor runs before the `yield`-return.
- A **`void` coroutine** has no `result` field, so `yield expr;` / `return
  expr;` are errors; `terminate;` or a bare `return;` is how it ends.
- **Paired `.hx`/`.cx`.** The promise layout depends on the body (the hoisted
  locals), so a body-less `#[coro]` declaration in the header forward-declares
  `struct Cxo_<fn>;` and the `.cx` defines it, right before its prototypes.
- **Compiler requirement.** Resume points are GCC/Clang **computed goto**
  (`&&label` / `goto *ptr`), so the generated C needs a GNU-compatible compiler
  (`-std=gnu11` or later). MSVC is not supported, and a non-GNU/Clang compiler
  would need the compiler kind passed to `cx` (not implemented).

**Diagnostics** — rejected with an error, all from the coroutine pass:
`#[coro]` on a non-function; `yield` outside a `#[coro]` function; a bare
`terminate;` outside a coroutine (`terminate p;` is the cancel form and is
fine); `yield`/`return` carrying a value in a `void` coroutine; `await` whose
operand is not a promise variable; `await (a || b)` / `await (a && b)` with an
operand that is not a promise variable. `tests/golden/coro.cx` is the positive
test.

**Limitations.**

- `await` is a **statement**, not an expression, and its operand must be a
  promise **variable** — the promise has to outlive the suspensions, so
  `await (foo());` is rejected (write `auto p = foo(); await ( p );`).
- `||` / `&&` take exactly **two** promise variables; a longer chain is not
  folded into one combinator.
- There is no **race** that abandons the loser: `||` leaves it `active` for a
  later `await`, and abandoning it is the explicit `terminate p;`.
- The promise type is **TU-local** (its layout is known only where the body is),
  so sharing a coroutine across TUs goes through the paired `.hx`/`.cx` model.
- **No move semantics** (see §2 and `technical.md` §7): `result` is a plain
  assignment at the coroutine's exit, so a `result` of a destructible-by-value
  type is fragile, and an RAII local returned **by value** from a coroutine is
  broken — the existing no-move rule, not a coroutine rule.
- Only the `#[coro]` attribute spelling exists; a bare `coro` prefix, `await` in
  expression position and promise-returning `await` operands are on the
  [`roadmap.md`](./roadmap.md).

A runnable end-to-end example (all-of/any-of, a struct result, cancel, a hoisted
local) lives in `tests/example_coro/` (`make run`); `tests/golden/coro.cx` is the
golden test that covers stacking, `terminate;`, RAII across a suspension and the
cancel paths.
