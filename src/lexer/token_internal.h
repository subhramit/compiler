#ifndef LEXER_TOKEN_INTERNAL_H
#define LEXER_TOKEN_INTERNAL_H

#include "token.h"

linkedList *tokenListCreate(void);
/* Interns the entry and appends a node; NULL leaves the list safe to destroy. */
tokenInfo *tokenListAppend(linkedList *list, const char *lexeme, Token type, int lineNumber);
/* Recovery may require a distinct error entry despite a shared truncated spelling. */
tokenInfo *tokenListAppendFresh(linkedList *list, const char *lexeme, Token type, int lineNumber);

#endif
