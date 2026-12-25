#ifndef COMPILER_COMPILATION_H
#define COMPILER_COMPILATION_H

#include <setjmp.h>
#include <stddef.h>
#include <stdio.h>

typedef struct CompilationBlock CompilationBlock;
typedef struct CompilationStream CompilationStream;

/* Per-invocation ownership and diagnostics only; stage cursors live privately. */
typedef struct Compilation {
    jmp_buf abort;
    CompilationBlock *blocks;
    CompilationStream *streams;
} Compilation;

_Noreturn void compilationFail(Compilation *c, int line, const char *format, ...);
void *compilationAlloc(Compilation *c, size_t n);
char *compilationFormat(Compilation *c, const char *format, ...);
/* Registered streams are closed even when a stage exits through compilationFail. */
FILE *compilationScratch(Compilation *c);
void compilationCloseScratch(Compilation *c, FILE *stream);
void compilationRelease(Compilation *c);

#endif
