#include "parser.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "../lexer/lexer.h"
#include "grammar.h"
#include "parse_tree_internal.h"

/* This stack only borrows nodes owned by the tree being constructed. */
typedef struct ParseStack {
    pTreeNode **nodes;
    size_t size;
    size_t capacity;
} ParseStack;

static bool stackPush(ParseStack *stack, pTreeNode *node) {
    if (stack->size == stack->capacity) {
        if (stack->capacity > SIZE_MAX / 2 / sizeof(pTreeNode *))
            return false;
        size_t capacity = stack->capacity ? stack->capacity * 2 : 32;
        pTreeNode **nodes = realloc(stack->nodes, capacity * sizeof(pTreeNode *));
        if (!nodes)
            return false;
        stack->nodes = nodes;
        stack->capacity = capacity;
    }
    stack->nodes[stack->size++] = node;
    return true;
}

static pTreeNode *stackTop(const ParseStack *stack) {
    return stack->nodes[stack->size - 1];
}

static void stackPop(ParseStack *stack) {
    --stack->size;
}

static void parseError(int *errors, int line, const char *message, const char *lexeme,
                       const char *expected) {
    ++(*errors);
    fprintf(stderr, "Line %d: %s \"%s\" (expected %s)\n", line, message, lexeme, expected);
}

/* Borrows tokens here. The caller transfers ownership only after all frontend
 * checks succeed; every failed parse leaves the token list with the caller. */
static pTree *parseTokens(const Grammar *grammar, const linkedList *tokens, int *errors) {
    const tokenInfo *input = tokens->head;
    pTree *tree = calloc(1, sizeof(*tree));
    if (!tree) {
        parseError(errors, 0, "Cannot allocate parse tree", "", "memory");
        return NULL;
    }
    grammarSymbol rootSymbol = {.isNonTerminal = true, .tOrNt.nt = program};
    tree->root = parseTreeNodeCreate(&rootSymbol);
    if (!tree->root) {
        freeParseTree(tree);
        parseError(errors, 0, "Cannot allocate root symbol", "", "memory");
        return NULL;
    }
    tree->epsilon = (SymbolTableEntry){"EPSILON", EPS, 0};
    ParseStack stack = {0};
    int line = 1;
    bool sawEOF = false;
    if (!stackPush(&stack, tree->root))
        goto allocationFailure;

    while (input) {
        Token token = input->STE->tokenType;
        line = input->lineNumber;
        if (token == COMMENT) {
            input = input->next;
            continue;
        }
        if (token >= LEXICAL_ERROR) {
            parseError(errors, line, "Lexical error", input->STE->lexeme,
                       token == ID_LENGTH_EXC    ? "identifier length <= 20"
                       : token == FUN_LENGTH_EXC ? "function name length <= 30"
                                                 : "valid token");
            input = input->next;
            continue;
        }
        if (sawEOF) {
            parseError(errors, line, "Token after EOF", input->STE->lexeme, "end of input");
            input = input->next;
            continue;
        }
        if (!stack.size) {
            if (token == DOLLAR)
                sawEOF = true;
            else
                parseError(errors, line, "Trailing token", input->STE->lexeme, "EOF");
            input = input->next;
            continue;
        }
        pTreeNode *current = stackTop(&stack);
        const grammarSymbol *symbol = current->symbol;
        current->lineNumber = line;
        if (!symbol->isNonTerminal && symbol->tOrNt.t == EPS) {
            current->ste = &tree->epsilon;
            stackPop(&stack);
        } else if (!symbol->isNonTerminal) {
            if (symbol->tOrNt.t == token) {
                current->ste = input->STE;
                input = input->next;
            } else {
                parseError(errors, line, "Unexpected token", input->STE->lexeme,
                           tokenToString[symbol->tOrNt.t]);
            }
            stackPop(&stack);
        } else {
            const GrammarRule *rule = grammarLookup(grammar, symbol->tOrNt.nt, token);
            if (!rule) {
                parseError(errors, line, "Invalid token", input->STE->lexeme,
                           nonTerminalToString[symbol->tOrNt.nt]);
                if (token == DOLLAR || grammarFollows(grammar, symbol->tOrNt.nt, token))
                    stackPop(&stack);
                else
                    input = input->next;
                continue;
            }
            stackPop(&stack);
            for (size_t i = 0; i < grammarRuleSize(rule); ++i) {
                pTreeNode *child = parseTreeNodeCreate(grammarRuleSymbol(rule, i));
                if (!child)
                    goto allocationFailure;
                if (!parseTreeAppendChild(current, child)) {
                    parseTreeNodeFree(child);
                    goto allocationFailure;
                }
            }
            for (int i = current->size - 1; i >= 0; --i) {
                if (!stackPush(&stack, current->children[i]))
                    goto allocationFailure;
            }
        }
    }
    if (!sawEOF)
        parseError(errors, line, "Missing EOF marker", "", "EOF");
    while (stack.size) {
        pTreeNode *current = stackTop(&stack);
        parseError(errors, line, "Unexpected end of input", "",
                   current->symbol->isNonTerminal ? nonTerminalToString[current->symbol->tOrNt.nt]
                                                  : tokenToString[current->symbol->tOrNt.t]);
        stackPop(&stack);
    }
    free(stack.nodes);
    return tree;

allocationFailure:
    parseError(errors, line, "Cannot allocate parse tree node", "", "memory");
    free(stack.nodes);
    freeParseTree(tree);
    return NULL;
}

pTree *parseSourceFile(const char *input, int *errors) {
    int count = 0;
    FILE *fp = input ? fopen(input, "rb") : NULL;
    if (!fp) {
        parseError(&count, 0, "Cannot open input file", input ? input : "(null)", "readable file");
        if (errors)
            *errors += count;
        return NULL;
    }
    linkedList *tokens = getAllTokens(fp);
    if (ferror(fp))
        parseError(&count, 0, "Cannot read input file", input, "readable file");
    fclose(fp);

    Grammar *grammar = grammarCreate();
    pTree *tree = NULL;
    if (!grammar)
        parseError(&count, 0, "Cannot load grammar", "", "grammar file");
    else if (!tokens)
        parseError(&count, 0, "Lexer failed", "", "token list");
    else
        tree = parseTokens(grammar, tokens, &count);
    grammarFree(grammar);
    if (count) {
        freeParseTree(tree);
        tree = NULL;
    }
    if (tree)
        tree->tokens = tokens;
    else
        freeTokenList(tokens);
    if (errors)
        *errors += count;
    return tree;
}

void parseInputSourceCode(const char *input, const char *output) {
    int errors = 0;
    pTree *tree = parseSourceFile(input, &errors);
    if (tree) {
        printf("\nParsing successful! No syntax errors! The input is syntactically correct!\n");
        if (printParseTree(tree, output) == 0)
            printf("Printing parse tree completed...\n");
        freeParseTree(tree);
    } else {
        FILE *fp = output ? fopen(output, "w") : NULL;
        if (!fp) {
            fprintf(stderr, "Could not open file for printing parse tree\n");
            return;
        }
        fputs("There were syntax errors in the input file. Not printing the parse tree!\n"
              "Check the console for error details.",
              fp);
        bool failed = ferror(fp) != 0;
        if (fclose(fp) != 0)
            failed = true;
        if (failed)
            fprintf(stderr, "Could not write file for printing parse tree\n");
    }
}
