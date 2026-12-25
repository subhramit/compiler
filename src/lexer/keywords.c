#include "keywords.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

enum { ALPHABET_SIZE = 26 };

typedef struct KeywordNode {
    struct KeywordNode *children[ALPHABET_SIZE];
    Token type;
    bool terminal;
} KeywordNode;

struct KeywordTable {
    KeywordNode root;
};

static const struct {
    const char *word;
    Token type;
} keywords[] = {
    {"with", WITH},
    {"parameters", PARAMETERS},
    {"end", END},
    {"while", WHILE},
    {"union", UNION},
    {"endunion", ENDUNION},
    {"definetype", DEFINETYPE},
    {"as", AS},
    {"type", TYPE},
    {"global", GLOBAL},
    {"parameter", PARAMETER},
    {"list", LIST},
    {"input", INPUT},
    {"output", OUTPUT},
    {"int", INT},
    {"real", REAL},
    {"endwhile", ENDWHILE},
    {"if", IF},
    {"then", THEN},
    {"endif", ENDIF},
    {"read", READ},
    {"write", WRITE},
    {"return", RETURN},
    {"call", CALL},
    {"record", RECORD},
    {"endrecord", ENDRECORD},
    {"else", ELSE},
};

static bool insertKeyword(KeywordTable *table, const char *word, Token type) {
    KeywordNode *node = &table->root;
    for (; *word; ++word) {
        int index = *word - 'a';
        if (!node->children[index]) {
            node->children[index] = calloc(1, sizeof(*node->children[index]));
            if (!node->children[index])
                return false;
        }
        node = node->children[index];
    }
    node->terminal = true;
    node->type = type;
    return true;
}

KeywordTable *keywordTableCreate(void) {
    KeywordTable *table = calloc(1, sizeof(*table));
    if (!table)
        return NULL;
    for (size_t i = 0; i < sizeof(keywords) / sizeof(keywords[0]); ++i) {
        if (!insertKeyword(table, keywords[i].word, keywords[i].type)) {
            keywordTableDestroy(table);
            return NULL;
        }
    }
    return table;
}

Token keywordTableLookup(const KeywordTable *table, const char *word) {
    const KeywordNode *node = &table->root;
    for (; *word; ++word) {
        if (*word < 'a' || *word > 'z')
            return TK_NOT_FOUND;
        node = node->children[*word - 'a'];
        if (!node)
            return TK_NOT_FOUND;
    }
    return node->terminal ? node->type : TK_NOT_FOUND;
}

static void destroyChildren(KeywordNode *node) {
    for (int i = 0; i < ALPHABET_SIZE; ++i) {
        KeywordNode *child = node->children[i];
        if (child) {
            destroyChildren(child);
            free(child);
        }
    }
}

void keywordTableDestroy(KeywordTable *table) {
    if (!table)
        return;
    destroyChildren(&table->root);
    free(table);
}
