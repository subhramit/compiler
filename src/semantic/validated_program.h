#ifndef COMPILER_VALIDATED_PROGRAM_H
#define COMPILER_VALIDATED_PROGRAM_H

typedef struct Program Program;
typedef struct ValidatedProgram ValidatedProgram;

/* Only semantic analysis constructs this handle. Consumers see resolved data,
 * never the AST-builder cursor or semantic checking operations. */
const Program *validatedProgramData(const ValidatedProgram *program);

#endif
