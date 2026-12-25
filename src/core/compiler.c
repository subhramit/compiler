/* Public orchestration; stage state never escapes its owning module. */
#include "compiler.h"
#include "../parser/parse_tree.h"
#include "../ast/ast_builder.h"
#include "../codegen/codegen_x86_64.h"
#include "../semantic/semantic.h"
#include <stdlib.h>

static int compileProgram(pTree *tree, FILE *output, int emitting) {
    Compilation *c = calloc(1, sizeof(*c));
    volatile int result = 1;
    if (!c) {
        fputs("compiler: out of memory\n", stderr);
        return 1;
    }
    /* Ownership metadata is heap-resident: it remains defined across longjmp. */
    if (!setjmp(c->abort)) {
        Program *program;
        const ValidatedProgram *validated;
        if (!tree || !tree->root || (emitting && !output))
            compilationFail(c, 0,
                            "compiler requires a parse tree and, for emission, an output stream");
        program = buildCompilerAst(c, tree);
        validated = validateCompilerProgram(c, program);
        if (emitting)
            emitX86_64Program(c, validated, output);
        result = 0;
    }
    compilationRelease(c);
    free(c);
    return result;
}

int emitAssemblyProgram(pTree *tree, FILE *output) {
    return compileProgram(tree, output, 1);
}

int checkProgram(pTree *tree) {
    return compileProgram(tree, NULL, 0);
}
