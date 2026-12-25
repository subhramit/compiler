#include "lexeme_table.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct LexemeTable {
    size_t size;
    size_t capacity;
    SymbolTableEntry **entries;
};

LexemeTable *lexemeTableCreate(void) {
    return calloc(1, sizeof(LexemeTable));
}

SymbolTableEntry *lexemeTableIntern(LexemeTable *table, const SymbolTableEntry *entry) {
    for (size_t i = 0; i < table->size; ++i)
        if (!strcmp(table->entries[i]->lexeme, entry->lexeme))
            return table->entries[i];
    return lexemeTableInsert(table, entry);
}

SymbolTableEntry *lexemeTableInsert(LexemeTable *table, const SymbolTableEntry *entry) {
    if (table->size == table->capacity) {
        if (table->capacity > SIZE_MAX / 2 / sizeof(SymbolTableEntry *))
            return NULL;
        size_t capacity = table->capacity ? table->capacity * 2 : 16;
        SymbolTableEntry **entries = realloc(table->entries, capacity * sizeof(SymbolTableEntry *));
        if (!entries)
            return NULL;
        table->entries = entries;
        table->capacity = capacity;
    }
    SymbolTableEntry *interned = malloc(sizeof(*interned));
    if (!interned)
        return NULL;
    *interned = *entry;
    table->entries[table->size++] = interned;
    return interned;
}

void lexemeTableDestroy(LexemeTable *table) {
    if (!table)
        return;
    for (size_t i = 0; i < table->size; ++i)
        free(table->entries[i]);
    free(table->entries);
    free(table);
}
