#ifndef LEXER_LEXEME_TABLE_H
#define LEXER_LEXEME_TABLE_H

#include "token.h"

typedef struct LexemeTable LexemeTable;

LexemeTable *lexemeTableCreate(void);
/* Entries are keyed by lexeme and remain at stable addresses until destruction. */
SymbolTableEntry *lexemeTableIntern(LexemeTable *table, const SymbolTableEntry *entry);
/* Stores a distinct entry without replacing an earlier entry with the same key. */
SymbolTableEntry *lexemeTableInsert(LexemeTable *table, const SymbolTableEntry *entry);
void lexemeTableDestroy(LexemeTable *table);

#endif
