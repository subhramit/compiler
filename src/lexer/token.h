#ifndef LEXER_TOKEN_H
#define LEXER_TOKEN_H

#define TOKEN_LEXEME_CAPACITY 256

typedef enum Token {
    ASSIGNOP,
    COMMENT,
    FIELDID,
    ID,
    NUM,
    RNUM,
    FUNID,
    RUID,
    WITH,
    PARAMETERS,
    END,
    WHILE,
    UNION,
    ENDUNION,
    DEFINETYPE,
    AS,
    TYPE,
    MAIN,
    GLOBAL,
    PARAMETER,
    LIST,
    SQL,
    SQR,
    INPUT,
    OUTPUT,
    INT,
    REAL,
    COMMA,
    SEM,
    COLON,
    DOT,
    ENDWHILE,
    OP,
    CL,
    IF,
    THEN,
    ENDIF,
    READ,
    WRITE,
    RETURN,
    PLUS,
    MINUS,
    MUL,
    DIV,
    CALL,
    RECORD,
    ENDRECORD,
    ELSE,
    AND,
    OR,
    NOT,
    LT,
    LE,
    EQ,
    GT,
    GE,
    NE,
    EPS,
    DOLLAR, // End of File marker
    LEXICAL_ERROR,
    ID_LENGTH_EXC,
    FUN_LENGTH_EXC,
    TK_NOT_FOUND
} Token;

extern const char *const tokenToString[TK_NOT_FOUND];

typedef struct SymbolTableEntry {
    char lexeme[TOKEN_LEXEME_CAPACITY];
    Token tokenType;
    double valueIfNumber;
} SymbolTableEntry;

typedef struct llnode {
    SymbolTableEntry *STE;
    int lineNumber;
    struct llnode *next;
} tokenInfo;

struct TokenListOwner;
typedef struct linkedList {
    int count;
    tokenInfo *head, *tail;
    struct TokenListOwner *owner;
} linkedList;

/* Owns all nodes and interned entries. STE pointers expire only at this call. */
void freeTokenList(linkedList *list);

#endif
