#include "compilation.h"
#include <stdarg.h>
#include <stdlib.h>

struct CompilationBlock {
    CompilationBlock *next;
    void *ptr;
};
struct CompilationStream {
    CompilationStream *next;
    FILE *file;
};

_Noreturn void compilationFail(Compilation *c, int line, const char *format, ...) {
    va_list ap;
    fprintf(stderr, "compiler: ");
    if (line > 0)
        fprintf(stderr, "line %d: ", line);
    va_start(ap, format);
    vfprintf(stderr, format, ap);
    va_end(ap);
    fputc('\n', stderr);
    longjmp(c->abort, 1);
}

void *compilationAlloc(Compilation *c, size_t n) {
    CompilationBlock *b = (CompilationBlock *)malloc(sizeof(*b));
    void *p = calloc(1, n ? n : 1);
    if (!b || !p) {
        free(b);
        free(p);
        compilationFail(c, 0, "out of memory");
    }
    b->ptr = p;
    b->next = c->blocks;
    c->blocks = b;
    return p;
}

char *compilationFormat(Compilation *c, const char *format, ...) {
    va_list ap, copy;
    int n;
    char *p;
    va_start(ap, format);
    va_copy(copy, ap);
    n = vsnprintf(NULL, 0, format, copy);
    va_end(copy);
    if (n < 0) {
        va_end(ap);
        compilationFail(c, 0, "formatting error");
    }
    p = (char *)compilationAlloc(c, (size_t)n + 1);
    vsnprintf(p, (size_t)n + 1, format, ap);
    va_end(ap);
    return p;
}

FILE *compilationScratch(Compilation *c) {
    CompilationStream *s = compilationAlloc(c, sizeof(*s));
    s->next = c->streams;
    c->streams = s;
    s->file = tmpfile();
    if (!s->file)
        compilationFail(c, 0, "cannot create assembly staging stream");
    return s->file;
}

void compilationCloseScratch(Compilation *c, FILE *stream) {
    CompilationStream *s;
    for (s = c->streams; s; s = s->next)
        if (s->file == stream) {
            s->file = NULL;
            fclose(stream);
            return;
        }
}

void compilationRelease(Compilation *c) {
    CompilationStream *s;
    CompilationBlock *b;
    for (s = c->streams; s; s = s->next)
        if (s->file)
            fclose(s->file);
    c->streams = NULL;
    while ((b = c->blocks) != NULL) {
        c->blocks = b->next;
        free(b->ptr);
        free(b);
    }
}
