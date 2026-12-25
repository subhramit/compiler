#ifndef PARSE_TREE_INTERNAL_H
#define PARSE_TREE_INTERNAL_H

#include "parse_tree.h"

/* Parser-only construction helpers. Nodes copy symbols; appending transfers
 * ownership only on success. Tree nodes borrow STEs from their owning tree. */
pTreeNode *parseTreeNodeCreate(const grammarSymbol *symbol);
bool parseTreeAppendChild(pTreeNode *parent, pTreeNode *child);
void parseTreeNodeFree(pTreeNode *node);

#endif
