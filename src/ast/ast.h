#ifndef COMPILER_AST_H
#define COMPILER_AST_H

#include "../lexer/token.h"

#define CC_MAX_DEPTH 256
#define CC_MAX_SLOTS 1048576

typedef struct Ty Ty;
typedef struct Field Field;
typedef struct RefTy RefTy;
typedef struct Sym Sym;
typedef struct Fn Fn;
typedef struct Expr Expr;
typedef struct Stmt Stmt;
typedef struct Arg Arg;
typedef struct Path Path;
typedef struct Program Program;

/* Arena-owned data shared by stages. Names and literal text borrow tree STEs.
 * Semantic analysis fills canonical types, bindings, and initialization offsets;
 * those offsets are proofs, not the backend's physical storage layout. */
enum { TY_INT, TY_REAL, TY_RECORD, TY_UNION, TY_ALIAS };
struct RefTy {
    const char *name;
    int kind, line;
    Ty *type;
};
struct Field {
    const char *name;
    RefTy ref;
    Ty *type;
    int id, offset, line;
    Field *next;
};
struct Ty {
    const char *name;
    int kind, id, line, state, slots, height;
    int containsUnion;
    Field *fields, *tail, *tag, *variant;
    RefTy target;
    Ty *canonical, *next;
};
struct Sym {
    const char *name;
    RefTy ref;
    Ty *type;
    int id, line, global, mode, offset;
    Sym *next, *paramNext;
};
struct Path {
    const char *name;
    Field *field;
    Path *next;
    int line;
};
enum { EX_VAR, EX_INT, EX_REAL, EX_BINARY, EX_NOT };
struct Expr {
    int kind, line;
    Token op;
    const char *text;
    Expr *left, *right;
    Path *path;
    Sym *sym;
    Ty *type;
    int offset;
};
struct Arg {
    Expr *expr;
    Arg *next;
};
enum { ST_ASSIGN, ST_READ, ST_WRITE, ST_CALL, ST_IF, ST_WHILE };
struct Stmt {
    int kind, line;
    Expr *left, *right;
    Stmt *body, *other, *next;
    const char *callee;
    Fn *called;
    Arg *inputs, *outputs;
};
struct Fn {
    const char *name;
    int id, line, main, slots;
    Sym *symbols, *tail, *inputs, *inTail, *outputs, *outTail;
    Stmt *body;
    Arg *returns;
    Fn *next;
};
struct Program {
    Ty integer, real, *types;
    Sym *globals;
    Fn *functions;
    int symbolCount;
};

#endif
