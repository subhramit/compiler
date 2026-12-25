#ifndef PARSER_H
#define PARSER_H

#include "parse_tree.h"

/* Parses a file path. Returns NULL on any frontend/file error and adds errors
 * to *errors when non-NULL. Diagnostics always go to stderr. Each call owns
 * its grammar/tables; successful trees own their tokens and remain valid
 * across further parses. Release the result with freeParseTree().
 * Grammar lookup: src/parser/grammar.txt in cwd, then COMPILER_ROOT if defined.
 */
pTree *parseSourceFile(const char *input, int *errors);

/* Legacy status/output-file facade. */
void parseInputSourceCode(const char *input, const char *output);

#endif
