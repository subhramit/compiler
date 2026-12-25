#ifndef LEXER_H
#define LEXER_H

#include <stdio.h>
#include "token.h"

/* The stream is borrowed and remains open. Free the result with freeTokenList. */
linkedList *getAllTokens(FILE *input);
void removeComments(const char *source);
void printTokensOnConsole(const linkedList *tokens);

#endif
