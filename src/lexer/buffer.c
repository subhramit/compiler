#include "buffer.h"
#include <stdbool.h>
#include <stdlib.h>

enum { HALF_SIZE = 256, TWIN_SIZE = 2 * HALF_SIZE };

struct LexerBuffer {
    FILE *input;
    char bytes[TWIN_SIZE];
    int forward;
    bool replayBoundary;
};

LexerBuffer *lexerBufferCreate(FILE *input) {
    LexerBuffer *buffer = calloc(1, sizeof(*buffer));
    if (buffer) {
        buffer->input = input;
        buffer->forward = TWIN_SIZE - 1;
    }
    return buffer;
}

void lexerBufferDestroy(LexerBuffer *buffer) {
    free(buffer);
}

static void fillHalf(LexerBuffer *buffer, int start) {
    char *half = buffer->bytes + start;
    size_t count = fread(half, 1, HALF_SIZE, buffer->input);
    /* Physical EOF alone uses NUL; embedded source NUL is an invalid character. */
    for (size_t i = 0; i < count; ++i)
        if (half[i] == '\0')
            half[i] = '\1';
    if (count < HALF_SIZE)
        half[count] = '\0';
}

int lexerBufferNext(LexerBuffer *buffer) {
    bool boundary = buffer->forward == HALF_SIZE - 1 || buffer->forward == TWIN_SIZE - 1;
    if (boundary && !buffer->replayBoundary) {
        int start = buffer->forward == HALF_SIZE - 1 ? HALF_SIZE : 0;
        if (feof(buffer->input))
            buffer->bytes[start] = '\0';
        else
            fillHalf(buffer, start);
    }
    /* Double retraction can replay a character before the loaded boundary.
     * Do not permit a refill until that boundary itself has been replayed. */
    if (boundary)
        buffer->replayBoundary = false;
    buffer->forward = (buffer->forward + 1) % TWIN_SIZE;
    return (unsigned char)buffer->bytes[buffer->forward];
}

void lexerBufferRetract(LexerBuffer *buffer, int count) {
    buffer->forward = (buffer->forward - count + TWIN_SIZE) % TWIN_SIZE;
    if (buffer->forward == HALF_SIZE - 1 || buffer->forward == TWIN_SIZE - 1 ||
        (count == 2 && (buffer->forward == HALF_SIZE - 2 || buffer->forward == TWIN_SIZE - 2)))
        buffer->replayBoundary = true;
}

size_t lexerBufferMark(const LexerBuffer *buffer) {
    return (size_t)((buffer->forward + 1) % TWIN_SIZE);
}

size_t lexerBufferLength(const LexerBuffer *buffer, size_t mark) {
    return ((size_t)buffer->forward + TWIN_SIZE - mark) % TWIN_SIZE + 1;
}

void lexerBufferCopy(const LexerBuffer *buffer, size_t mark, char *lexeme, size_t capacity) {
    if (!capacity)
        return;
    size_t length = lexerBufferLength(buffer, mark);
    if (length >= capacity)
        length = capacity - 1;
    for (size_t i = 0; i < length; ++i)
        lexeme[i] = buffer->bytes[(mark + i) % TWIN_SIZE];
    lexeme[length] = '\0';
}
