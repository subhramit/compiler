#ifndef LEXER_KEYWORDS_H
#define LEXER_KEYWORDS_H

#include "token.h"

typedef struct KeywordTable KeywordTable;

KeywordTable *keywordTableCreate(void);
Token keywordTableLookup(const KeywordTable *table, const char *word);
void keywordTableDestroy(KeywordTable *table);

#endif
