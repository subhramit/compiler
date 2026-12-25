#ifndef LEXER_BUFFER_H
#define LEXER_BUFFER_H

#include <stddef.h>
#include <stdio.h>

typedef struct LexerBuffer LexerBuffer;

/* The buffer borrows input. Marks are circular positions, valid for one lexeme. */
LexerBuffer *lexerBufferCreate(FILE *input);
void lexerBufferDestroy(LexerBuffer *buffer);
int lexerBufferNext(LexerBuffer *buffer);
void lexerBufferRetract(LexerBuffer *buffer, int count);
size_t lexerBufferMark(const LexerBuffer *buffer);
size_t lexerBufferLength(const LexerBuffer *buffer, size_t mark);
void lexerBufferCopy(const LexerBuffer *buffer, size_t mark, char *lexeme, size_t capacity);

#endif
