#include "lexer.h"
#include "buffer.h"
#include "keywords.h"
#include "token_internal.h"
#include <ctype.h>
#include <stdbool.h>

typedef struct LexerContext {
    LexerBuffer *buffer;
    KeywordTable *keywords;
    linkedList *tokens;
    int lineNumber;
} LexerContext;

static tokenInfo *emitToken(LexerContext *context, const char *lexeme, Token type) {
    return tokenListAppend(context->tokens, lexeme, type, context->lineNumber);
}

/* State numbers retain the language DFA's transitions; resource management and
 * token construction are deliberately outside the transition graph. */
static tokenInfo *getNextToken(LexerContext *context) {
    size_t beginPtr = lexerBufferMark(context->buffer);
    int state = 0;
    int ch;
    char lexeme[TOKEN_LEXEME_CAPACITY];

    for (; true;) {
        if (state != 0 && state != 65 &&
            lexerBufferLength(context->buffer, beginPtr) >= TOKEN_LEXEME_CAPACITY) {
            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            do {
                ch = lexerBufferNext(context->buffer);
            } while (isalnum((unsigned char)ch) || ch == '.');
            lexerBufferRetract(context->buffer, 1);
            /* Truncation can share a spelling with a valid 255-byte lexeme.
             * Recovery must still produce an error, without replacing it. */
            return tokenListAppendFresh(context->tokens, lexeme, LEXICAL_ERROR,
                                        context->lineNumber);
        }
        switch (state) {
        case 0:
            ch = lexerBufferNext(context->buffer);

            if (ch == '\n') {
                ++(context->lineNumber);
                beginPtr = lexerBufferMark(context->buffer);
            } else if (ch == ' ' || ch == '\t' || ch == '\r') {
                beginPtr = lexerBufferMark(context->buffer);
            } else if (isdigit(ch))
                state = 5;
            else if (ch == '%')
                state = 65;
            else if (ch == '>')
                state = 56;
            else if (ch == '<')
                state = 53;
            else if (ch == '=')
                state = 68;
            else if (ch == '_')
                state = 69;
            else if (ch == '/')
                state = 45;
            else if (ch == '@')
                state = 73;
            else if (ch == '*')
                state = 44;
            else if (ch == '#')
                state = 75;
            else if (ch == '[')
                state = 23;
            else if (ch == ']')
                state = 24;
            else if (ch == ',')
                state = 29;
            else if (ch == ':')
                state = 31;
            else if (ch == ';')
                state = 30;
            else if (ch == '+')
                state = 42;
            else if (ch == ')')
                state = 35;
            else if (ch == '-')
                state = 43;
            else if (ch == '(')
                state = 34;
            else if (ch == '&')
                state = 76;
            else if (ch == '~')
                state = 52;
            else if (ch == '!')
                state = 78;
            else if (ch == 'a' || (ch > 'd' && ch <= 'z'))
                state = 3;
            else if (ch >= 'b' && ch <= 'd')
                state = 79;
            else if (ch == '.')
                state = 59;
            else if (ch == '\0') {
                lexeme[0] = ch;
                return emitToken(context, lexeme, DOLLAR);
            } else {
                lexeme[0] = ch;
                lexeme[1] = '\0';
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }
            break;

        case 1:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, ASSIGNOP);

        case 3:
            ch = lexerBufferNext(context->buffer);

            if (!islower(ch)) {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));

                Token type = keywordTableLookup(context->keywords, lexeme);
                return emitToken(context, lexeme, type == TK_NOT_FOUND ? FIELDID : type);
            }

            break;

        case 4:
            ch = lexerBufferNext(context->buffer);

            if (ch < '2' || ch > '7') {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));

                return emitToken(context, lexeme, ID);
            }
            if (lexerBufferLength(context->buffer, beginPtr) > 20) {
                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                lexeme[20] = '.';
                lexeme[21] = '.';
                lexeme[22] = '.';
                lexeme[23] = '\0';
                tokenInfo *idExTok = emitToken(context, lexeme, ID_LENGTH_EXC);
                ch = lexerBufferNext(context->buffer);
                for (; ch >= '2' && ch <= '7'; ch = lexerBufferNext(context->buffer))
                    ;
                lexerBufferRetract(context->buffer, 1);
                return idExTok;
            }

            break;

        case 5:
            ch = lexerBufferNext(context->buffer);

            if (ch == '.') {
                state = 60;
            } else if (!isdigit(ch)) {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, NUM);
            }

            break;

        case 6:
            ch = lexerBufferNext(context->buffer);

            if (ch == 'E')
                state = 62;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, RNUM);
            }

            break;

        case 7:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, RNUM);

        case 8:
            ch = lexerBufferNext(context->buffer);

            if (isdigit(ch))
                state = 81;
            else if (!isalpha(ch)) {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, FUNID);
            }
            if (lexerBufferLength(context->buffer, beginPtr) > 30) {
                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                lexeme[30] = '.';
                lexeme[31] = '.';
                lexeme[32] = '.';
                lexeme[33] = '\0';
                tokenInfo *fnExTok = emitToken(context, lexeme, FUN_LENGTH_EXC);
                ch = lexerBufferNext(context->buffer);
                for (; isalnum(ch); ch = lexerBufferNext(context->buffer))
                    ;
                lexerBufferRetract(context->buffer, 1);
                return fnExTok;
            }

            break;

        case 9:
            ch = lexerBufferNext(context->buffer);

            if (!islower(ch)) {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, RUID);
            }

            break;

        case 19:
            ch = lexerBufferNext(context->buffer);

            if (isalpha(ch))
                state = 8;
            else if (isdigit(ch))
                state = 81;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, MAIN);
            }

            break;

        case 23:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, SQL);

        case 24:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, SQR);

        case 29:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, COMMA);

        case 30:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, SEM);

        case 31:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, COLON);

        case 34:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, OP);

        case 35:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, CL);

        case 42:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, PLUS);

        case 43:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, MINUS);

        case 44:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, MUL);

        case 45:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, DIV);

        case 50:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, AND);

        case 51:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, OR);

        case 52:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, NOT);

        case 53:
            ch = lexerBufferNext(context->buffer);

            if (ch == '-')
                state = 66;
            else if (ch == '=')
                state = 54;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LT);
            }

            break;

        case 54:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, LE);

        case 55:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, EQ);

        case 56:
            ch = lexerBufferNext(context->buffer);

            if (ch == '=')
                state = 57;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, GT);
            }

            break;

        case 57:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, GE);

        case 58:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, NE);

        case 59:

            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            return emitToken(context, lexeme, DOT);

        case 60:
            ch = lexerBufferNext(context->buffer);

            if (isdigit(ch))
                state = 61;

            else {
                lexerBufferRetract(context->buffer, 2);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, NUM);
            }

            break;

        case 61:
            ch = lexerBufferNext(context->buffer);

            if (isdigit(ch))
                state = 6;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 62:
            ch = lexerBufferNext(context->buffer);

            if (isdigit(ch))
                state = 64;
            else if (ch == '+' || ch == '-')
                state = 63;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 63:
            ch = lexerBufferNext(context->buffer);

            if (isdigit(ch))
                state = 64;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 64:
            ch = lexerBufferNext(context->buffer);

            if (isdigit(ch))
                state = 7;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 65:
            lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
            tokenInfo *cmntTok = emitToken(context, lexeme, COMMENT);

            do {
                ch = lexerBufferNext(context->buffer);
            } while (ch != '\n' && ch != '\0');
            if (ch == '\n')
                ++(context->lineNumber);
            else {
                lexerBufferRetract(context->buffer, 1);
            }
            return cmntTok;

        case 66:
            ch = lexerBufferNext(context->buffer);

            if (ch == '-')
                state = 67;
            else {
                lexerBufferRetract(context->buffer, 2);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LT);
            }

            break;

        case 67:
            ch = lexerBufferNext(context->buffer);

            if (ch == '-')
                state = 1;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 68:
            ch = lexerBufferNext(context->buffer);

            if (ch == '=')
                state = 55;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 69:
            ch = lexerBufferNext(context->buffer);

            if (ch == 'm')
                state = 70;
            else if (isalpha(ch))
                state = 8;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 70:
            ch = lexerBufferNext(context->buffer);

            if (isdigit(ch))
                state = 81;
            else if (ch == 'a')
                state = 71;
            else if (isalpha(ch))
                state = 8;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, FUNID);
            }

            break;

        case 71:
            ch = lexerBufferNext(context->buffer);

            if (isdigit(ch))
                state = 81;
            else if (ch == 'i')
                state = 72;
            else if (isalpha(ch))
                state = 8;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, FUNID);
            }

            break;

        case 72:
            ch = lexerBufferNext(context->buffer);

            if (isdigit(ch))
                state = 81;
            else if (ch == 'n')
                state = 19;
            else if (isalpha(ch))
                state = 8;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, FUNID);
            }

            break;

        case 73:
            ch = lexerBufferNext(context->buffer);

            if (ch == '@')
                state = 74;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 74:
            ch = lexerBufferNext(context->buffer);

            if (ch == '@')
                state = 51;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 75:
            ch = lexerBufferNext(context->buffer);

            if (islower(ch))
                state = 9;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 76:
            ch = lexerBufferNext(context->buffer);

            if (ch == '&')
                state = 77;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 77:
            ch = lexerBufferNext(context->buffer);

            if (ch == '&')
                state = 50;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 78:
            ch = lexerBufferNext(context->buffer);

            if (ch == '=')
                state = 58;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, LEXICAL_ERROR);
            }

            break;

        case 79:
            ch = lexerBufferNext(context->buffer);

            if (islower(ch))
                state = 3;
            else if (ch >= '2' && ch <= '7')
                state = 80;
            else {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                Token type = keywordTableLookup(context->keywords, lexeme);
                return emitToken(context, lexeme, type == TK_NOT_FOUND ? FIELDID : type);
            }

            break;

        case 80:
            ch = lexerBufferNext(context->buffer);

            if (ch >= '2' && ch <= '7')
                state = 4;
            else if (ch < 'b' || ch > 'd') {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, ID);
            }
            if (lexerBufferLength(context->buffer, beginPtr) > 20) {
                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                lexeme[20] = '.';
                lexeme[21] = '.';
                lexeme[22] = '.';
                lexeme[23] = '\0';
                tokenInfo *idExTok = emitToken(context, lexeme, ID_LENGTH_EXC);
                ch = lexerBufferNext(context->buffer);
                for (; (ch >= 'b' && ch <= 'd') || (ch >= '2' && ch <= '7');
                     ch = lexerBufferNext(context->buffer))
                    ;
                lexerBufferRetract(context->buffer, 1);
                return idExTok;
            }

            break;

        case 81:
            ch = lexerBufferNext(context->buffer);

            if (!isdigit(ch)) {
                lexerBufferRetract(context->buffer, 1);

                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                return emitToken(context, lexeme, FUNID);
            }
            if (lexerBufferLength(context->buffer, beginPtr) > 30) {
                lexerBufferCopy(context->buffer, beginPtr, lexeme, sizeof(lexeme));
                lexeme[30] = '.';
                lexeme[31] = '.';
                lexeme[32] = '.';
                lexeme[33] = '\0';
                tokenInfo *fnExTok = emitToken(context, lexeme, FUN_LENGTH_EXC);
                ch = lexerBufferNext(context->buffer);
                for (; isdigit(ch); ch = lexerBufferNext(context->buffer))
                    ;
                lexerBufferRetract(context->buffer, 1);
                return fnExTok;
            }

            break;

        default:
            printf("Invalid state in lexer/dfa\n");
            return NULL;
        }
    }
}

linkedList *getAllTokens(FILE *input) {
    if (!input) {
        fprintf(stderr, "Error: null input file for lexer\n");
        return NULL;
    }
    LexerContext context = {0};
    context.lineNumber = 1;
    context.buffer = lexerBufferCreate(input);
    context.keywords = keywordTableCreate();
    context.tokens = tokenListCreate();
    bool success = context.buffer && context.keywords && context.tokens;
    while (success) {
        tokenInfo *node = getNextToken(&context);
        if (!node) {
            success = false;
            break;
        }
        if (node->STE->tokenType == DOLLAR)
            break;
    }
    lexerBufferDestroy(context.buffer);
    keywordTableDestroy(context.keywords);
    if (!success) {
        freeTokenList(context.tokens);
        return NULL;
    }
    return context.tokens;
}
