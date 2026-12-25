#include "token.h"
#include "token_internal.h"
#include "lexeme_table.h"
#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const tokenToString[TK_NOT_FOUND] = {
    [ASSIGNOP] = "TK_ASSIGNOP",
    [COMMENT] = "TK_COMMENT",
    [FIELDID] = "TK_FIELDID",
    [ID] = "TK_ID",
    [NUM] = "TK_NUM",
    [RNUM] = "TK_RNUM",
    [FUNID] = "TK_FUNID",
    [RUID] = "TK_RUID",
    [WITH] = "TK_WITH",
    [PARAMETERS] = "TK_PARAMETERS",
    [END] = "TK_END",
    [WHILE] = "TK_WHILE",
    [UNION] = "TK_UNION",
    [ENDUNION] = "TK_ENDUNION",
    [DEFINETYPE] = "TK_DEFINETYPE",
    [AS] = "TK_AS",
    [TYPE] = "TK_TYPE",
    [MAIN] = "TK_MAIN",
    [GLOBAL] = "TK_GLOBAL",
    [PARAMETER] = "TK_PARAMETER",
    [LIST] = "TK_LIST",
    [SQL] = "TK_SQL",
    [SQR] = "TK_SQR",
    [INPUT] = "TK_INPUT",
    [OUTPUT] = "TK_OUTPUT",
    [INT] = "TK_INT",
    [REAL] = "TK_REAL",
    [COMMA] = "TK_COMMA",
    [SEM] = "TK_SEM",
    [IF] = "TK_IF",
    [COLON] = "TK_COLON",
    [DOT] = "TK_DOT",
    [ENDWHILE] = "TK_ENDWHILE",
    [OP] = "TK_OP",
    [CL] = "TK_CL",
    [THEN] = "TK_THEN",
    [ENDIF] = "TK_ENDIF",
    [READ] = "TK_READ",
    [WRITE] = "TK_WRITE",
    [RETURN] = "TK_RETURN",
    [PLUS] = "TK_PLUS",
    [MINUS] = "TK_MINUS",
    [MUL] = "TK_MUL",
    [DIV] = "TK_DIV",
    [CALL] = "TK_CALL",
    [RECORD] = "TK_RECORD",
    [ENDRECORD] = "TK_ENDRECORD",
    [ELSE] = "TK_ELSE",
    [AND] = "TK_AND",
    [OR] = "TK_OR",
    [NOT] = "TK_NOT",
    [LT] = "TK_LT",
    [LE] = "TK_LE",
    [EQ] = "TK_EQ",
    [GT] = "TK_GT",
    [GE] = "TK_GE",
    [NE] = "TK_NE",
    [EPS] = "TK_EPS",
    [DOLLAR] = "TK_DOLLAR",
    [LEXICAL_ERROR] = "LEXICAL_ERROR",
    [ID_LENGTH_EXC] = "IDENTIFIER_LENGTH_EXCEEDED",
    [FUN_LENGTH_EXC] = "FUNCTION_NAME_LENGTH_EXCEEDED",
};

struct TokenListOwner {
    LexemeTable *lexemes;
};

linkedList *tokenListCreate(void) {
    linkedList *list = calloc(1, sizeof(*list));
    if (!list)
        return NULL;
    list->owner = calloc(1, sizeof(*list->owner));
    if (!list->owner) {
        free(list);
        return NULL;
    }
    list->owner->lexemes = lexemeTableCreate();
    if (!list->owner->lexemes) {
        freeTokenList(list);
        return NULL;
    }
    return list;
}

static tokenInfo *appendToken(linkedList *list, const char *lexeme, Token type, int lineNumber,
                              bool reuseEntry) {
    SymbolTableEntry entry = {0};
    snprintf(entry.lexeme, sizeof(entry.lexeme), "%s", lexeme);
    if (type == ID && strlen(lexeme) > 20)
        type = ID_LENGTH_EXC;
    if (type == FUNID && strlen(lexeme) > 30)
        type = FUN_LENGTH_EXC;
    if (type == NUM || type == RNUM) {
        errno = 0;
        entry.valueIfNumber = strtod(lexeme, NULL);
        if (errno == ERANGE || !isfinite(entry.valueIfNumber))
            type = LEXICAL_ERROR;
    }
    entry.tokenType = type;
    SymbolTableEntry *interned = reuseEntry ? lexemeTableIntern(list->owner->lexemes, &entry)
                                            : lexemeTableInsert(list->owner->lexemes, &entry);
    if (!interned)
        return NULL;
    tokenInfo *node = malloc(sizeof(*node));
    if (!node)
        return NULL;
    node->STE = interned;
    node->lineNumber = lineNumber;
    node->next = NULL;
    if (list->tail)
        list->tail->next = node;
    else
        list->head = node;
    list->tail = node;
    ++list->count;
    return node;
}

tokenInfo *tokenListAppend(linkedList *list, const char *lexeme, Token type, int lineNumber) {
    return appendToken(list, lexeme, type, lineNumber, true);
}

tokenInfo *tokenListAppendFresh(linkedList *list, const char *lexeme, Token type, int lineNumber) {
    return appendToken(list, lexeme, type, lineNumber, false);
}

void freeTokenList(linkedList *list) {
    if (!list)
        return;
    tokenInfo *node = list->head;
    while (node) {
        tokenInfo *next = node->next;
        free(node);
        node = next;
    }
    if (list->owner) {
        lexemeTableDestroy(list->owner->lexemes);
        free(list->owner);
    }
    free(list);
}
