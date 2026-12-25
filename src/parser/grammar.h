#ifndef PARSER_GRAMMAR_H
#define PARSER_GRAMMAR_H

#include <stddef.h>
#include "grammar_symbols.h"

/* Parser-internal owned context. Rule/symbol views expire at grammarFree(). */
typedef struct Grammar Grammar;
typedef struct GrammarRule GrammarRule;

/* Loads cwd-relative grammar first, then COMPILER_ROOT, and builds its tables. */
Grammar *grammarCreate(void);
void grammarFree(Grammar *grammar);
const GrammarRule *grammarLookup(const Grammar *grammar, NonTerminal nt, Token token);
bool grammarFollows(const Grammar *grammar, NonTerminal nt, Token token);
size_t grammarRuleSize(const GrammarRule *rule);
const grammarSymbol *grammarRuleSymbol(const GrammarRule *rule, size_t index);

#endif
