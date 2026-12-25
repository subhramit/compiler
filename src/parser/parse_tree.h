#ifndef PARSE_TREE_H
#define PARSE_TREE_H

#include "grammar_symbols.h"
#include "../lexer/token.h"

typedef struct pTreeNode {
    grammarSymbol *symbol;
    SymbolTableEntry *ste;
    struct pTreeNode **children;
    int capacity, size, lineNumber;
} pTreeNode;

typedef struct pTree {
    pTreeNode *root;
    /* Owns source STEs and their intern pool until freeParseTree(). */
    linkedList *tokens;
    /* Epsilon leaves borrow this tree-local entry, never a lexer global. */
    SymbolTableEntry epsilon;
} pTree;

/* Frees all nodes, symbols, child arrays, tokens and source STEs. NULL is safe. */
void freeParseTree(pTree *tree);
/* Quiet on success; returns zero on success, nonzero on output failure. */
int printParseTree(const pTree *tree, const char *path);

#endif
