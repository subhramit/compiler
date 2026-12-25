#ifndef COMPILER_CODEGEN_X86_64_H
#define COMPILER_CODEGEN_X86_64_H

#include "../core/compilation.h"
#include "../semantic/validated_program.h"

/* Borrows output. Temporary staging streams belong to the compilation. */
void emitX86_64Program(Compilation *c, const ValidatedProgram *program, FILE *output);

#endif
