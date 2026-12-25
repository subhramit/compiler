#include "semantic.h"
#include "../ast/ast.h"
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Compilation *memory;
    Program *program;
    Fn *current;
    int depth;
} Semantic;

struct ValidatedProgram {
    const Program *program;
};

static void enter(Semantic *c, int line) {
    if (++c->depth > CC_MAX_DEPTH)
        compilationFail(c->memory, line, "nesting exceeds compiler limit (%d)", CC_MAX_DEPTH);
}
static void leave(Semantic *c) {
    --c->depth;
}

static Ty *findType(Semantic *c, const char *name) {
    Ty *t;
    for (t = c->program->types; t; t = t->next)
        if (!strcmp(t->name, name))
            return t;
    return NULL;
}

static void checkDefinitions(Semantic *c) {
    Ty *t, *old;
    Fn *f, *previous;
    for (t = c->program->types; t; t = t->next) {
        Field *field, *prior;
        for (old = c->program->types; old != t; old = old->next)
            if (!strcmp(old->name, t->name))
                compilationFail(c->memory, t->line, "duplicate type or alias '%s'", t->name);
        for (field = t->fields; field; field = field->next)
            for (prior = t->fields; prior != field; prior = prior->next)
                if (!strcmp(prior->name, field->name))
                    compilationFail(c->memory, field->line, "duplicate field '%s' in '%s'",
                                    field->name, t->name);
    }
    for (f = c->program->functions; f; f = f->next)
        for (previous = c->program->functions; previous != f; previous = previous->next)
            if (!strcmp(previous->name, f->name))
                compilationFail(c->memory, f->line, "duplicate function '%s'", f->name);
}

static Ty *resolve(Semantic *c, Ty *t);
static Ty *resolveRef(Semantic *c, RefTy *r) {
    Ty *t = r->type;
    if (!t) {
        t = findType(c, r->name);
        if (!t)
            compilationFail(c->memory, r->line, "unknown type '%s'", r->name);
        t = resolve(c, t);
        if (r->kind >= 0 && t->kind != r->kind)
            compilationFail(c->memory, r->line, "'%s' is not a %s type", r->name,
                            r->kind == TY_RECORD ? "record" : "union");
        r->type = t;
    }
    return t;
}

static Ty *resolve(Semantic *c, Ty *t) {
    Field *f;
    int slots;
    if (t->state == 2)
        return t->canonical;
    if (t->state == 1)
        compilationFail(c->memory, t->line, "cyclic alias or by-value type involving '%s'",
                        t->name);
    enter(c, t->line);
    t->state = 1;
    if (t->kind == TY_ALIAS)
        t->canonical = resolveRef(c, &t->target);
    else {
        t->canonical = t;
        slots = t->kind == TY_UNION ? 2 : 0;
        for (f = t->fields; f; f = f->next) {
            f->type = resolveRef(c, &f->ref);
            f->offset = slots;
            if (f->type->height >= CC_MAX_DEPTH)
                compilationFail(c->memory, t->line,
                                "constructed type nesting exceeds compiler limit (%d)",
                                CC_MAX_DEPTH);
            if (f->type->height + 1 > t->height)
                t->height = f->type->height + 1;
            if (f->type->slots > CC_MAX_SLOTS - slots)
                compilationFail(c->memory, t->line, "type '%s' is too large", t->name);
            slots += f->type->slots;
            if (f->type->kind == TY_UNION || f->type->containsUnion)
                t->containsUnion = 1;
            if (t->kind == TY_RECORD && !strcmp(f->name, "tagvalue"))
                t->tag = f;
            if (t->kind == TY_RECORD && f->type->kind == TY_UNION) {
                if (t->variant)
                    compilationFail(c->memory, t->line,
                                    "record '%s' has multiple unions sharing one tagvalue",
                                    t->name);
                t->variant = f;
            }
            if (t->kind == TY_UNION && (f->type->kind == TY_UNION || f->type->containsUnion))
                compilationFail(
                    c->memory, f->line,
                    "union '%s' contains another union; nested union layouts are unsupported",
                    t->name);
        }
        t->slots = slots;
        if (t->variant &&
            (!t->tag || (t->tag->type->kind != TY_INT && t->tag->type->kind != TY_REAL)))
            compilationFail(c->memory, t->line,
                            "variant record '%s' requires a primitive sibling field named tagvalue",
                            t->name);
    }
    t->state = 2;
    leave(c);
    return t->canonical;
}

static void checkSymbols(Semantic *c) {
    Sym *s, *p;
    Fn *f;
    for (s = c->program->globals; s; s = s->next) {
        for (p = c->program->globals; p != s; p = p->next)
            if (!strcmp(p->name, s->name))
                compilationFail(c->memory, s->line, "duplicate global '%s'", s->name);
        s->type = resolveRef(c, &s->ref);
        if (s->type->kind == TY_UNION)
            compilationFail(c->memory, s->line, "standalone union '%s' lacks a sibling tagvalue",
                            s->name);
    }
    for (f = c->program->functions; f; f = f->next) {
        for (s = f->symbols; s; s = s->next) {
            for (p = c->program->globals; p; p = p->next)
                if (!strcmp(p->name, s->name))
                    compilationFail(c->memory, s->line, "local or parameter '%s' shadows a global",
                                    s->name);
            for (p = f->symbols; p != s; p = p->next)
                if (!strcmp(p->name, s->name))
                    compilationFail(c->memory, s->line, "duplicate variable or parameter '%s'",
                                    s->name);
            s->type = resolveRef(c, &s->ref);
            if (s->type->kind == TY_UNION)
                compilationFail(c->memory, s->line,
                                "standalone union '%s' lacks a sibling tagvalue", s->name);
            s->offset = f->slots;
            if (s->type->slots > CC_MAX_SLOTS - f->slots)
                compilationFail(c->memory, s->line, "function scope is too large");
            f->slots += s->type->slots;
        }
    }
}

static Sym *lookup(Semantic *c, const char *name, int line) {
    Sym *s;
    for (s = c->current->symbols; s; s = s->next)
        if (!strcmp(s->name, name))
            return s;
    for (s = c->program->globals; s; s = s->next)
        if (!strcmp(s->name, name))
            return s;
    compilationFail(c->memory, line, "undeclared variable '%s' in '%s'", name, c->current->name);
    return NULL;
}

static int primitive(Ty *t) {
    return t->kind == TY_INT || t->kind == TY_REAL;
}

static void bindVar(Semantic *c, Expr *e) {
    Path *p;
    Ty *t;
    int offset = 0;
    if (e->kind != EX_VAR)
        compilationFail(c->memory, e->line, "destination must be a variable or record field");
    e->sym = lookup(c, e->text, e->line);
    t = e->sym->type;
    for (p = e->path; p; p = p->next) {
        Field *f;
        if (primitive(t))
            compilationFail(c->memory, p->line, "field '%s' selected from a primitive", p->name);
        for (f = t->fields; f; f = f->next)
            if (!strcmp(f->name, p->name))
                break;
        if (!f)
            compilationFail(c->memory, p->line, "type '%s' has no field '%s'", t->name, p->name);
        p->field = f;
        offset += f->offset;
        t = f->type;
    }
    e->type = t;
    e->offset = offset;
}

/* Union slots carry aggregate-initialization and tag-synchronization bits.
 * Branch intersection can prove a variant initialized even when branches choose
 * different members. A synchronized tag also permits safe partial updates of a
 * copied variant: a successful member check proves its storage is unchanged.
 */
static int initialized(Ty *t, const unsigned char *bits) {
    Field *f;
    if (primitive(t) || t->kind == TY_UNION)
        return bits[0] != 0;
    for (f = t->fields; f; f = f->next)
        if (!initialized(f->type, bits + f->offset))
            return 0;
    return 1;
}

/* A whole variant value guarantees its active member, not every overlapping
 * member. Keep those leaf proofs unknown until individual fields are written.
 */
static void setInitialized(Ty *t, unsigned char *bits) {
    Field *f;
    if (primitive(t)) {
        bits[0] = 1;
        return;
    }
    if (t->kind == TY_UNION) {
        memset(bits, 0, (size_t)t->slots);
        bits[0] = bits[1] = 1;
        return;
    }
    for (f = t->fields; f; f = f->next)
        setInitialized(f->type, bits + f->offset);
}

static void needRef(Semantic *c, Expr *e, unsigned char *bits, int readValue) {
    Path *p;
    Ty *t = e->sym->type;
    int off = e->sym->offset, covered = 0;
    if (e->sym->global)
        return;
    for (p = e->path; p; p = p->next) {
        Field *f = p->field;
        if (t->kind == TY_RECORD && f->type->kind == TY_UNION) {
            if (!initialized(t->tag->type, bits + off + t->tag->offset))
                compilationFail(c->memory, e->line, "tagvalue for '%s' may be uninitialized",
                                e->text);
        }
        if (t->kind == TY_UNION && bits[off])
            covered = 1;
        off += f->offset;
        t = f->type;
    }
    if (readValue && !covered && !initialized(e->type, bits + e->sym->offset + e->offset))
        compilationFail(c->memory, e->line, "variable or field '%s' may be uninitialized", e->text);
}

static void markRef(Expr *e, unsigned char *bits) {
    Path *p;
    Ty *t = e->sym->type;
    int off = e->sym->offset;
    Field *members[CC_MAX_DEPTH];
    int bases[CC_MAX_DEPTH], preserved[CC_MAX_DEPTH], n = 0, i;
    if (e->sym->global)
        return;
    /* Entering a different member invalidates proofs about old union storage. */
    for (p = e->path; p; p = p->next) {
        Field *f = p->field;
        if (t->kind == TY_RECORD && t->variant && f == t->tag)
            bits[off + t->variant->offset + 1] = 0;
        if (t->kind == TY_UNION) {
            Field *other;
            preserved[n] = bits[off] && bits[off + 1];
            bases[n] = off;
            members[n++] = f;
            for (other = t->fields; other; other = other->next)
                if (other != f)
                    memset(bits + off + other->offset, 0, (size_t)other->type->slots);
            bits[off] = 0;
            bits[off + 1] = 1;
        }
        off += f->offset;
        t = f->type;
    }
    setInitialized(t, bits + off);
    for (i = n - 1; i >= 0; --i) {
        Field *f = members[i];
        bits[bases[i]] =
            (unsigned char)(preserved[i] || initialized(f->type, bits + bases[i] + f->offset));
    }
}

static Ty *checkExpr(Semantic *c, Expr *e, unsigned char *bits) {
    Ty *a, *b;
    int op;
    enter(c, e->line);
    if (e->kind == EX_VAR) {
        bindVar(c, e);
        needRef(c, e, bits, 1);
    } else if (e->kind == EX_INT) {
        char *end;
        uintmax_t value;
        errno = 0;
        value = strtoumax(e->text, &end, 10);
        if (errno || *end || value > INT64_MAX)
            compilationFail(c->memory, e->line, "integer literal exceeds int64_t range: %s",
                            e->text);
        e->type = &c->program->integer;
    } else if (e->kind == EX_REAL) {
        char *end;
        double value;
        errno = 0;
        value = strtod(e->text, &end);
        if (errno || *end || !isfinite(value))
            compilationFail(c->memory, e->line, "real literal outside double range: %s", e->text);
        e->type = &c->program->real;
    } else if (e->kind == EX_NOT) {
        checkExpr(c, e->left, bits);
        e->type = &c->program->integer;
    } else {
        a = checkExpr(c, e->left, bits);
        b = checkExpr(c, e->right, bits);
        op = e->op;
        if (op == AND || op == OR)
            e->type = &c->program->integer;
        else if (op == LT || op == LE || op == EQ || op == GT || op == GE || op == NE) {
            if (!primitive(a) || a != b)
                compilationFail(c->memory, e->line, "comparison requires matching primitive types");
            e->type = &c->program->integer;
        } else if (primitive(a) && primitive(b)) {
            if (a != b)
                compilationFail(c->memory, e->line,
                                "arithmetic operands must have identical primitive types");
            e->type = a;
        } else if ((op == PLUS || op == MINUS) && a == b && a->kind == TY_RECORD) {
            if (a->containsUnion)
                compilationFail(c->memory, e->line, "arithmetic on variant records is not defined");
            e->type = a;
        } else if ((op == MUL || op == DIV) && a->kind == TY_RECORD && primitive(b)) {
            if (a->containsUnion)
                compilationFail(c->memory, e->line, "arithmetic on variant records is not defined");
            e->type = a;
        } else if (op == MUL && primitive(a) && b->kind == TY_RECORD) {
            if (b->containsUnion)
                compilationFail(c->memory, e->line, "arithmetic on variant records is not defined");
            e->type = b;
        } else
            compilationFail(c->memory, e->line,
                            "incompatible arithmetic operand types '%s' and '%s'", a->name,
                            b->name);
    }
    leave(c);
    return e->type;
}

static Fn *findFunction(Semantic *c, const char *name) {
    Fn *f;
    for (f = c->program->functions; f; f = f->next)
        if (!strcmp(f->name, name))
            return f;
    return NULL;
}

static void checkStatements(Semantic *c, Stmt *s, unsigned char *bits) {
    for (; s; s = s->next) {
        enter(c, s->line);
        if (s->kind == ST_ASSIGN) {
            Ty *r = checkExpr(c, s->right, bits);
            bindVar(c, s->left);
            needRef(c, s->left, bits, 0);
            if (s->left->type != r)
                compilationFail(c->memory, s->line,
                                "assignment requires identical types (got '%s', expected '%s')",
                                r->name, s->left->type->name);
            markRef(s->left, bits);
        } else if (s->kind == ST_READ) {
            bindVar(c, s->left);
            needRef(c, s->left, bits, 0);
            markRef(s->left, bits);
        } else if (s->kind == ST_WRITE) {
            if (s->left->kind == EX_VAR) {
                bindVar(c, s->left);
                needRef(c, s->left, bits, 1);
            } else
                checkExpr(c, s->left, bits);
        } else if (s->kind == ST_CALL) {
            Fn *f = findFunction(c, s->callee);
            Arg *a;
            Sym *p;
            if (!f)
                compilationFail(c->memory, s->line, "unknown function '%s'", s->callee);
            if (f->id >= c->current->id || f->main)
                compilationFail(c->memory, s->line,
                                "call to '%s' must target an earlier function (no recursion)",
                                s->callee);
            s->called = f;
            for (a = s->inputs, p = f->inputs; a && p; a = a->next, p = p->paramNext)
                if (checkExpr(c, a->expr, bits) != p->type)
                    compilationFail(c->memory, a->expr->line, "input type mismatch in call to '%s'",
                                    f->name);
            if (a || p)
                compilationFail(c->memory, s->line, "input arity mismatch in call to '%s'",
                                f->name);
            for (a = s->outputs, p = f->outputs; a && p; a = a->next, p = p->paramNext) {
                bindVar(c, a->expr);
                if (a->expr->type != p->type)
                    compilationFail(c->memory, a->expr->line,
                                    "output type mismatch in call to '%s'", f->name);
            }
            if (a || p)
                compilationFail(c->memory, s->line, "output arity mismatch in call to '%s'",
                                f->name);
            for (a = s->outputs; a; a = a->next)
                markRef(a->expr, bits);
        } else {
            unsigned char *branch, *other;
            int i, n = c->current->slots;
            branch = (unsigned char *)compilationAlloc(c->memory, (size_t)n);
            if (s->kind == ST_IF) {
                checkExpr(c, s->left, bits);
                memcpy(branch, bits, (size_t)n);
                checkStatements(c, s->body, branch);
                other = (unsigned char *)compilationAlloc(c->memory, (size_t)n);
                memcpy(other, bits, (size_t)n);
                checkStatements(c, s->other, other);
                for (i = 0; i < n; ++i)
                    bits[i] = (unsigned char)(branch[i] && other[i]);
            } else {
                int changed;
                /* Zero iterations add no facts. Union member switches can
                 * remove facts, so solve the loop invariant to a fixed point,
                 * checking reads again under the weaker back-edge state.
                 */
                do {
                    changed = 0;
                    checkExpr(c, s->left, bits);
                    memcpy(branch, bits, (size_t)n);
                    checkStatements(c, s->body, branch);
                    for (i = 0; i < n; ++i) {
                        unsigned char value = (unsigned char)(bits[i] && branch[i]);
                        if (value != bits[i])
                            changed = 1;
                        bits[i] = value;
                    }
                } while (changed);
            }
        }
        leave(c);
    }
}

static void checkFunctions(Semantic *c) {
    Fn *f;
    for (f = c->program->functions; f; f = f->next) {
        Sym *s;
        Arg *a;
        unsigned char *bits = (unsigned char *)compilationAlloc(c->memory, (size_t)f->slots);
        c->current = f;
        for (s = f->inputs; s; s = s->paramNext)
            setInitialized(s->type, bits + s->offset);
        checkStatements(c, f->body, bits);
        for (s = f->outputs, a = f->returns; s && a; s = s->paramNext, a = a->next) {
            if (checkExpr(c, a->expr, bits) != s->type)
                compilationFail(c->memory, a->expr->line, "return type mismatch for output '%s'",
                                s->name);
        }
        if (s || a)
            compilationFail(c->memory, f->line,
                            "return arity does not match output parameters in '%s'", f->name);
        for (s = f->outputs; s; s = s->paramNext)
            if (!initialized(s->type, bits + s->offset))
                compilationFail(c->memory, s->line,
                                "output '%s' is not definitely initialized on every path", s->name);
    }
    c->current = NULL;
}

const ValidatedProgram *validateCompilerProgram(Compilation *memory, Program *program) {
    Semantic semantic = {0};
    Semantic *c = &semantic;
    Ty *t;
    ValidatedProgram *validated;
    c->memory = memory;
    c->program = program;
    checkDefinitions(c);
    for (t = program->types; t; t = t->next)
        resolve(c, t);
    checkSymbols(c);
    checkFunctions(c);
    validated = compilationAlloc(memory, sizeof(*validated));
    validated->program = program;
    return validated;
}

const Program *validatedProgramData(const ValidatedProgram *program) {
    return program->program;
}
