/* Tree normalization and AST construction. Keep the established terminal
 * normalization local until a direct production walk can be validated separately.
 * This preserves associativity, diagnostics, and malformed-tree handling without
 * coupling the semantic checker or backend to parser implementation details. */
#include "ast_builder.h"
#include "ast.h"
#include <string.h>

typedef struct Lex Lex;
struct Lex {
    Token tok;
    const char *text;
    int line;
    Lex *next;
};
typedef struct {
    Compilation *memory;
    Program *program;
    Lex *tokens, *tokenTail, *at;
    Ty *typeTail;
    Sym *globalTail;
    Fn *fnTail;
    int nextType, nextFn, depth;
} AstBuilder;

static void enter(AstBuilder *c, int line) {
    if (++c->depth > CC_MAX_DEPTH)
        compilationFail(c->memory, line, "nesting exceeds compiler limit (%d)", CC_MAX_DEPTH);
}
static void leave(AstBuilder *c) {
    --c->depth;
}

static void flatten(AstBuilder *c, pTreeNode *node) {
    typedef struct Pending {
        pTreeNode *node;
        struct Pending *next;
    } Pending;
    Pending *stack = (Pending *)compilationAlloc(c->memory, sizeof(*stack));
    stack->node = node;
    /* Grammar list productions are right-recursive, not semantic nesting. */
    while (stack) {
        int i;
        Lex *l;
        node = stack->node;
        stack = stack->next;
        if (!node || !node->symbol)
            compilationFail(c->memory, 0, "incomplete parse tree");
        if (node->symbol->isNonTerminal) {
            if (node->size < 1 || !node->children)
                compilationFail(c->memory, node->lineNumber, "incomplete parse tree");
            for (i = node->size - 1; i >= 0; --i) {
                Pending *p = (Pending *)compilationAlloc(c->memory, sizeof(*p));
                p->node = node->children[i];
                p->next = stack;
                stack = p;
            }
        } else if (node->symbol->tOrNt.t != EPS && node->symbol->tOrNt.t != DOLLAR) {
            if (!node->ste)
                compilationFail(c->memory, node->lineNumber, "terminal lacks token information");
            l = (Lex *)compilationAlloc(c->memory, sizeof(*l));
            l->tok = node->symbol->tOrNt.t;
            l->text = node->ste->lexeme;
            l->line = node->lineNumber;
            if (c->tokenTail)
                c->tokenTail->next = l;
            else
                c->tokens = l;
            c->tokenTail = l;
        }
    }
}

static Token peek(AstBuilder *c) {
    return c->at ? c->at->tok : DOLLAR;
}
static Lex *take(AstBuilder *c, Token t) {
    Lex *l = c->at;
    if (!l || l->tok != t)
        compilationFail(c->memory, l ? l->line : 0,
                        "malformed parse tree: expected token %d, found %s", (int)t,
                        l ? l->text : "end of tree");
    c->at = l->next;
    return l;
}
static int accept(AstBuilder *c, Token t) {
    if (peek(c) != t)
        return 0;
    take(c, t);
    return 1;
}

static RefTy parseType(AstBuilder *c, int field) {
    RefTy r;
    Lex *l = c->at;
    memset(&r, 0, sizeof(r));
    r.kind = -1;
    r.line = l ? l->line : 0;
    if (accept(c, INT)) {
        r.type = &c->program->integer;
        return r;
    }
    if (accept(c, REAL)) {
        r.type = &c->program->real;
        return r;
    }
    if (!field && (peek(c) == RECORD || peek(c) == UNION)) {
        r.kind = take(c, peek(c))->tok == RECORD ? TY_RECORD : TY_UNION;
    }
    r.name = take(c, RUID)->text;
    return r;
}

static Ty *newType(AstBuilder *c, Lex *name, int kind) {
    Ty *t = (Ty *)compilationAlloc(c->memory, sizeof(*t));
    t->name = name->text;
    t->line = name->line;
    t->kind = kind;
    t->id = ++c->nextType;
    if (c->typeTail)
        c->typeTail->next = t;
    else
        c->program->types = t;
    c->typeTail = t;
    return t;
}

static void parseTypes(AstBuilder *c) {
    while (peek(c) == RECORD || peek(c) == UNION || peek(c) == DEFINETYPE) {
        Ty *t;
        if (accept(c, DEFINETYPE)) {
            int k = peek(c) == RECORD ? TY_RECORD : TY_UNION;
            RefTy r;
            Lex *name;
            if (peek(c) != RECORD && peek(c) != UNION)
                take(c, RECORD);
            take(c, peek(c));
            memset(&r, 0, sizeof(r));
            name = take(c, RUID);
            r.name = name->text;
            r.line = name->line;
            r.kind = k;
            take(c, AS);
            t = newType(c, take(c, RUID), TY_ALIAS);
            t->target = r;
        } else {
            Token start = take(c, peek(c))->tok;
            int count = 0;
            t = newType(c, take(c, RUID), start == RECORD ? TY_RECORD : TY_UNION);
            while (accept(c, TYPE)) {
                Field *f = (Field *)compilationAlloc(c->memory, sizeof(*f));
                Lex *name;
                f->ref = parseType(c, 1);
                take(c, COLON);
                name = take(c, FIELDID);
                f->name = name->text;
                f->line = name->line;
                f->id = ++count;

                take(c, SEM);
                if (t->tail)
                    t->tail->next = f;
                else
                    t->fields = f;
                t->tail = f;
            }
            if (count < 2)
                compilationFail(c->memory, t->line, "type '%s' needs at least two fields", t->name);
            take(c, start == RECORD ? ENDRECORD : ENDUNION);
        }
    }
}

static Sym *newSym(AstBuilder *c, Fn *fn, RefTy r, Lex *name, int mode, int global) {
    Sym *s = (Sym *)compilationAlloc(c->memory, sizeof(*s));
    s->name = name->text;
    s->line = name->line;
    s->ref = r;
    s->id = ++c->program->symbolCount;
    s->mode = mode;
    s->global = global;
    if (global) {
        if (c->globalTail)
            c->globalTail->next = s;
        else
            c->program->globals = s;
        c->globalTail = s;
    } else {
        if (fn->tail)
            fn->tail->next = s;
        else
            fn->symbols = s;
        fn->tail = s;
    }
    if (mode == 1) {
        if (fn->inTail)
            fn->inTail->paramNext = s;
        else
            fn->inputs = s;
        fn->inTail = s;
    } else if (mode == 2) {
        if (fn->outTail)
            fn->outTail->paramNext = s;
        else
            fn->outputs = s;
        fn->outTail = s;
    }
    return s;
}

static void parseParams(AstBuilder *c, Fn *fn, int mode) {
    take(c, mode == 1 ? INPUT : OUTPUT);
    take(c, PARAMETER);
    take(c, LIST);
    take(c, SQL);
    do {
        RefTy r = parseType(c, 0);
        newSym(c, fn, r, take(c, ID), mode, 0);
    } while (accept(c, COMMA));
    take(c, SQR);
}

static Expr *expression(AstBuilder *c);
static Expr *boolean(AstBuilder *c);
static Stmt *statements(AstBuilder *c);

static Expr *nodeExpr(AstBuilder *c, int kind, int line) {
    Expr *e = (Expr *)compilationAlloc(c->memory, sizeof(*e));
    e->kind = kind;
    e->line = line;
    return e;
}

static Expr *variable(AstBuilder *c) {
    Lex *l = c->at;
    Expr *e;
    if (peek(c) == NUM || peek(c) == RNUM) {
        take(c, l->tok);
        e = nodeExpr(c, l->tok == NUM ? EX_INT : EX_REAL, l->line);
        e->text = l->text;
        return e;
    }
    l = take(c, ID);
    e = nodeExpr(c, EX_VAR, l->line);
    e->text = l->text;
    {
        Path **tail = &e->path;
        while (accept(c, DOT)) {
            Path *p = (Path *)compilationAlloc(c->memory, sizeof(*p));
            l = take(c, FIELDID);
            p->name = l->text;
            p->line = l->line;
            *tail = p;
            tail = &p->next;
        }
    }
    return e;
}

static Expr *factorExpr(AstBuilder *c) {
    Expr *e;
    enter(c, c->at ? c->at->line : 0);
    if (accept(c, OP)) {
        e = expression(c);
        take(c, CL);
    } else
        e = variable(c);
    leave(c);
    return e;
}

static Expr *binaryExpr(AstBuilder *c, Expr *left, Token op, Expr *right) {
    Expr *e = nodeExpr(c, EX_BINARY, left->line);
    e->left = left;
    e->right = right;
    e->op = op;
    return e;
}

static Expr *termExpr(AstBuilder *c) {
    Expr *e = factorExpr(c);
    while (peek(c) == MUL || peek(c) == DIV) {
        Token op = take(c, peek(c))->tok;
        Expr *r = factorExpr(c);
        e = binaryExpr(c, e, op, r);
    }
    return e;
}

static Expr *expression(AstBuilder *c) {
    Expr *e = termExpr(c);
    while (peek(c) == PLUS || peek(c) == MINUS) {
        Token op = take(c, peek(c))->tok;
        Expr *r = termExpr(c);
        e = binaryExpr(c, e, op, r);
    }
    return e;
}

static Expr *boolean(AstBuilder *c) {
    Expr *e, *r;
    Token op;
    enter(c, c->at ? c->at->line : 0);
    if (accept(c, NOT)) {
        e = nodeExpr(c, EX_NOT, c->at ? c->at->line : 0);
        take(c, OP);
        e->left = boolean(c);
        take(c, CL);
    } else if (accept(c, OP)) {
        e = boolean(c);
        take(c, CL);
        if (peek(c) != AND && peek(c) != OR)
            take(c, AND);
        op = take(c, peek(c))->tok;
        take(c, OP);
        r = boolean(c);
        take(c, CL);
        e = binaryExpr(c, e, op, r);
    } else {
        e = variable(c);
        op = peek(c);
        if (op != LT && op != LE && op != EQ && op != GT && op != GE && op != NE)
            take(c, EQ);
        take(c, op);
        r = variable(c);
        e = binaryExpr(c, e, op, r);
    }
    leave(c);
    return e;
}

static Arg *idArgs(AstBuilder *c) {
    Arg *head = NULL, **tail = &head;
    take(c, SQL);
    do {
        Lex *l = take(c, ID);
        Arg *a = (Arg *)compilationAlloc(c->memory, sizeof(*a));
        a->expr = nodeExpr(c, EX_VAR, l->line);
        a->expr->text = l->text;
        *tail = a;
        tail = &a->next;
    } while (accept(c, COMMA));
    take(c, SQR);
    return head;
}

static Stmt *statement(AstBuilder *c) {
    Stmt *s = (Stmt *)compilationAlloc(c->memory, sizeof(*s));
    s->line = c->at ? c->at->line : 0;
    enter(c, s->line);
    if (peek(c) == ID) {
        s->kind = ST_ASSIGN;
        s->left = variable(c);
        take(c, ASSIGNOP);
        s->right = expression(c);
        take(c, SEM);
    } else if (peek(c) == READ || peek(c) == WRITE) {
        s->kind = take(c, peek(c))->tok == READ ? ST_READ : ST_WRITE;
        take(c, OP);
        s->left = variable(c);
        take(c, CL);
        take(c, SEM);
    } else if (peek(c) == CALL || peek(c) == SQL) {
        s->kind = ST_CALL;
        if (peek(c) == SQL) {
            s->outputs = idArgs(c);
            take(c, ASSIGNOP);
        }
        take(c, CALL);
        s->callee = take(c, FUNID)->text;
        take(c, WITH);
        take(c, PARAMETERS);
        s->inputs = idArgs(c);
        take(c, SEM);
    } else if (accept(c, WHILE)) {
        s->kind = ST_WHILE;
        take(c, OP);
        s->left = boolean(c);
        take(c, CL);
        s->body = statements(c);
        take(c, ENDWHILE);
        if (!s->body)
            compilationFail(c->memory, s->line, "empty loop in parse tree");
    } else if (accept(c, IF)) {
        s->kind = ST_IF;
        take(c, OP);
        s->left = boolean(c);
        take(c, CL);
        take(c, THEN);
        s->body = statements(c);
        if (accept(c, ELSE))
            s->other = statements(c);
        take(c, ENDIF);
        if (!s->body)
            compilationFail(c->memory, s->line, "empty conditional in parse tree");
    } else
        compilationFail(c->memory, s->line, "unexpected statement token '%s'",
                        c->at ? c->at->text : "end of tree");
    leave(c);
    return s;
}

static Stmt *statements(AstBuilder *c) {
    Stmt *head = NULL, **tail = &head;
    while (peek(c) == ID || peek(c) == READ || peek(c) == WRITE || peek(c) == CALL ||
           peek(c) == SQL || peek(c) == WHILE || peek(c) == IF) {
        Stmt *s = statement(c);
        *tail = s;
        tail = &s->next;
    }
    return head;
}

static void parseFunction(AstBuilder *c, int mainFn) {
    Lex *name = take(c, mainFn ? MAIN : FUNID);
    Fn *f = (Fn *)compilationAlloc(c->memory, sizeof(*f));
    f->name = name->text;
    f->line = name->line;
    f->main = mainFn;
    f->id = ++c->nextFn;

    if (c->fnTail)
        c->fnTail->next = f;
    else
        c->program->functions = f;
    c->fnTail = f;
    if (!mainFn) {
        parseParams(c, f, 1);
        if (peek(c) == OUTPUT)
            parseParams(c, f, 2);
        take(c, SEM);
    }
    parseTypes(c);
    while (accept(c, TYPE)) {
        RefTy r = parseType(c, 0);
        Lex *l;
        int global = 0;
        take(c, COLON);
        l = take(c, ID);
        if (accept(c, COLON)) {
            take(c, GLOBAL);
            global = 1;
        }
        take(c, SEM);
        newSym(c, f, r, l, 0, global);
    }
    f->body = statements(c);
    take(c, RETURN);
    if (peek(c) == SQL)
        f->returns = idArgs(c);
    take(c, SEM);
    take(c, END);
}

Program *buildCompilerAst(Compilation *memory, pTree *tree) {
    AstBuilder builder = {0};
    AstBuilder *c = &builder;
    c->memory = memory;
    c->program = compilationAlloc(memory, sizeof(*c->program));
    c->program->integer.name = "int";
    c->program->integer.kind = TY_INT;
    c->program->integer.slots = 1;
    c->program->integer.state = 2;
    c->program->integer.canonical = &c->program->integer;
    c->program->real.name = "real";
    c->program->real.kind = TY_REAL;
    c->program->real.slots = 1;
    c->program->real.state = 2;
    c->program->real.canonical = &c->program->real;
    flatten(c, tree->root);
    c->at = c->tokens;
    while (peek(c) == FUNID)
        parseFunction(c, 0);
    parseFunction(c, 1);
    if (c->at)
        compilationFail(c->memory, c->at->line, "tokens after main function");
    return c->program;
}
