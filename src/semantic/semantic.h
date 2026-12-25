#ifndef COMPILER_SEMANTIC_H
#define COMPILER_SEMANTIC_H

#include "../core/compilation.h"
#include "validated_program.h"

/* Resolves types, binds names, and proves definite initialization, or fails. */
const ValidatedProgram *validateCompilerProgram(Compilation *c, Program *program);

#endif
