#ifndef COMPILER_AST_BUILDER_H
#define COMPILER_AST_BUILDER_H

#include "../parser/parse_tree.h"
#include "../core/compilation.h"

typedef struct Program Program;

/* The tree and its token owner must outlive the resulting arena-owned AST. */
Program *buildCompilerAst(Compilation *c, pTree *tree);

#endif
