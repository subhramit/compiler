#include "parse_tree_internal.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

pTreeNode *parseTreeNodeCreate(const grammarSymbol *symbol) {
    pTreeNode *node = calloc(1, sizeof(*node));
    if (!node)
        return NULL;
    node->symbol = malloc(sizeof(*node->symbol));
    if (!node->symbol) {
        free(node);
        return NULL;
    }
    *node->symbol = *symbol;
    node->lineNumber = -1;
    return node;
}

bool parseTreeAppendChild(pTreeNode *parent, pTreeNode *child) {
    if (parent->size == parent->capacity) {
        if (parent->capacity > INT_MAX / 2)
            return false;
        int capacity = parent->capacity ? parent->capacity * 2 : 10;
        if ((size_t)capacity > SIZE_MAX / sizeof(pTreeNode *))
            return false;
        pTreeNode **children = realloc(parent->children, (size_t)capacity * sizeof(pTreeNode *));
        if (!children)
            return false;
        parent->children = children;
        parent->capacity = capacity;
    }
    parent->children[parent->size++] = child;
    return true;
}

void parseTreeNodeFree(pTreeNode *node) {
    if (!node)
        return;
    for (int i = 0; i < node->size; ++i)
        parseTreeNodeFree(node->children[i]);
    free(node->children);
    free(node->symbol);
    free(node);
}

void freeParseTree(pTree *tree) {
    if (!tree)
        return;
    parseTreeNodeFree(tree->root);
    freeTokenList(tree->tokens);
    free(tree);
}

static void printTreeNode(const pTreeNode *node, const pTreeNode *parent, FILE *fp) {
    fprintf(fp, "%*s ", 32, !node->symbol->isNonTerminal ? node->ste->lexeme : "-----");
    fprintf(fp, "%*d ", 12, node->lineNumber);
    fprintf(fp, "%*s ", 16,
            node->symbol->isNonTerminal ? "-----" : tokenToString[node->ste->tokenType]);
    if (!node->symbol->isNonTerminal &&
        (node->ste->tokenType == NUM || node->ste->tokenType == RNUM)) {
        if (node->ste->tokenType == NUM)
            fprintf(fp, "%20.0f ", node->ste->valueIfNumber);
        else
            fprintf(fp, "%20.2lf ", node->ste->valueIfNumber);
    } else {
        fprintf(fp, "%*s ", 20, "Not number ");
    }
    fprintf(fp, "%*s ", 30, parent ? nonTerminalToString[parent->symbol->tOrNt.nt] : "ROOT");
    fprintf(fp, "%*s ", 12, node->symbol->isNonTerminal ? "NO" : "YES");
    fprintf(fp, "%*s ", 30,
            node->symbol->isNonTerminal ? nonTerminalToString[node->symbol->tOrNt.nt] : "-----");
    fprintf(fp, "\n");
}

static void inorderTraverse(const pTreeNode *node, const pTreeNode *parent, FILE *fp) {
    if (!node)
        return;
    if (node->size)
        inorderTraverse(node->children[0], node, fp);
    printTreeNode(node, parent, fp);
    for (int i = 1; i < node->size; ++i)
        inorderTraverse(node->children[i], node, fp);
}

int printParseTree(const pTree *tree, const char *path) {
    if (!tree || !tree->root || !path) {
        fprintf(stderr, "Could not print parse tree: null tree or output path\n");
        return 1;
    }
    FILE *fp = fopen(path, "w");
    if (!fp) {
        fprintf(stderr, "Could not open file for printing parse tree\n");
        return 1;
    }
    fprintf(fp, "%*s %*s %*s %*s %*s %*s %*s\n\n", 32, "lexeme", 12, "lineNumber", 16, "tokenName",
            20, "valueIfNumber", 30, "parentNodeSymbol", 12, "isLeafNode", 30, "nodeSymbol");
    inorderTraverse(tree->root, NULL, fp);
    bool failed = ferror(fp) != 0;
    if (fclose(fp) != 0)
        failed = true;
    if (failed)
        fprintf(stderr, "Could not write file for printing parse tree\n");
    return failed ? 1 : 0;
}
