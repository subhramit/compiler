#include "grammar.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_GRAMMAR_RULES 100
#define MAX_RULE_LENGTH 512
#define TOKEN_NAME_CAPACITY 50

typedef struct TokenSet {
    bool contains[TK_NOT_FOUND];
} TokenSet;

struct GrammarRule {
    NonTerminal lhs;
    grammarSymbol *rhs;
    size_t size;
};

struct Grammar {
    GrammarRule rules[MAX_GRAMMAR_RULES];
    size_t size;
    TokenSet first[NT_NOT_FOUND];
    TokenSet follow[NT_NOT_FOUND];
    const GrammarRule *table[NT_NOT_FOUND][TK_NOT_FOUND];
};

static NonTerminal findNonTerminal(const char *name) {
    for (int i = 0; i < NT_NOT_FOUND; ++i) {
        if (strcmp(nonTerminalToString[i], name) == 0)
            return (NonTerminal)i;
    }
    return NT_NOT_FOUND;
}

static Token findToken(const char *name) {
    for (int i = 0; i < TK_NOT_FOUND; ++i) {
        if (strncmp(tokenToString[i], "TK_", 3) == 0 && strcmp(tokenToString[i] + 3, name) == 0)
            return (Token)i;
    }
    return TK_NOT_FOUND;
}

/* Unlike strtok, this keeps all scanning state within the current load. */
static char *nextWord(char **cursor) {
    char *word = *cursor + strspn(*cursor, " \t\n\r");
    if (!*word) {
        *cursor = word;
        return NULL;
    }
    char *end = word + strcspn(word, " \t\n\r");
    if (*end)
        *end++ = '\0';
    *cursor = end;
    return word;
}

static bool readGrammar(Grammar *grammar) {
    FILE *fp = fopen("src/parser/grammar.txt", "r");
#ifdef COMPILER_ROOT
    if (!fp)
        fp = fopen(COMPILER_ROOT "/src/parser/grammar.txt", "r");
#endif
    if (!fp) {
        fprintf(stderr, "Could not open src/parser/grammar.txt (cwd or COMPILER_ROOT)\n");
        return false;
    }
    char buffer[MAX_RULE_LENGTH];
    while (fgets(buffer, sizeof(buffer), fp)) {
        char *cursor = buffer;
        char *word = nextWord(&cursor);
        if (!word)
            continue;
        if (grammar->size == MAX_GRAMMAR_RULES || findNonTerminal(word) == NT_NOT_FOUND) {
            fprintf(stderr, "Invalid grammar rule or too many grammar rules\n");
            fclose(fp);
            return false;
        }
        GrammarRule *rule = &grammar->rules[grammar->size++];
        rule->lhs = findNonTerminal(word);
        while ((word = nextWord(&cursor)) != NULL) {
            grammarSymbol symbol;
            symbol.isNonTerminal = word[0] == '<';
            if (symbol.isNonTerminal) {
                symbol.tOrNt.nt = findNonTerminal(word);
            } else {
                if (strlen(word) + sizeof("TK_") > TOKEN_NAME_CAPACITY) {
                    fprintf(stderr, "Grammar token name is too long\n");
                    fclose(fp);
                    return false;
                }
                symbol.tOrNt.t = findToken(word);
            }
            if ((symbol.isNonTerminal && symbol.tOrNt.nt == NT_NOT_FOUND) ||
                (!symbol.isNonTerminal && symbol.tOrNt.t == TK_NOT_FOUND)) {
                fprintf(stderr, "Unknown grammar symbol: %s\n", word);
                fclose(fp);
                return false;
            }
            grammarSymbol *rhs = realloc(rule->rhs, (rule->size + 1) * sizeof(*rhs));
            if (!rhs) {
                fprintf(stderr, "Could not allocate memory for rhs grammar symbol\n");
                fclose(fp);
                return false;
            }
            rule->rhs = rhs;
            rule->rhs[rule->size++] = symbol;
        }
        if (!rule->size) {
            fprintf(stderr, "Grammar rule has an empty RHS\n");
            fclose(fp);
            return false;
        }
    }
    bool success = !ferror(fp) && grammar->size > 0;
    if (fclose(fp) != 0)
        success = false;
    return success;
}

static bool addToken(TokenSet *set, Token token) {
    if (set->contains[token])
        return false;
    set->contains[token] = true;
    return true;
}

static bool mergeTokens(TokenSet *target, const TokenSet *source, bool includeEpsilon) {
    bool changed = false;
    for (int i = 0; i < TK_NOT_FOUND; ++i) {
        if ((includeEpsilon || i != EPS) && source->contains[i])
            changed |= addToken(target, (Token)i);
    }
    return changed;
}

static TokenSet firstOfSequence(const Grammar *grammar, const GrammarRule *rule, size_t start) {
    TokenSet result = {{false}};
    for (size_t i = start; i < rule->size; ++i) {
        const grammarSymbol *symbol = &rule->rhs[i];
        if (!symbol->isNonTerminal) {
            addToken(&result, symbol->tOrNt.t);
            return result;
        }
        const TokenSet *first = &grammar->first[symbol->tOrNt.nt];
        mergeTokens(&result, first, false);
        if (!first->contains[EPS])
            return result;
    }
    addToken(&result, EPS);
    return result;
}

static void computeFirst(Grammar *grammar) {
    bool changed;
    do {
        changed = false;
        for (size_t i = 0; i < grammar->size; ++i) {
            const GrammarRule *rule = &grammar->rules[i];
            TokenSet first = firstOfSequence(grammar, rule, 0);
            changed |= mergeTokens(&grammar->first[rule->lhs], &first, true);
        }
    } while (changed);
}

static void computeFollow(Grammar *grammar) {
    addToken(&grammar->follow[program], DOLLAR);
    bool changed;
    do {
        changed = false;
        for (size_t i = 0; i < grammar->size; ++i) {
            const GrammarRule *rule = &grammar->rules[i];
            for (size_t j = 0; j < rule->size; ++j) {
                const grammarSymbol *symbol = &rule->rhs[j];
                if (!symbol->isNonTerminal)
                    continue;
                TokenSet *follow = &grammar->follow[symbol->tOrNt.nt];
                TokenSet first = firstOfSequence(grammar, rule, j + 1);
                changed |= mergeTokens(follow, &first, false);
                if (first.contains[EPS])
                    changed |= mergeTokens(follow, &grammar->follow[rule->lhs], true);
            }
        }
    } while (changed);
}

static void buildTable(Grammar *grammar) {
    for (size_t i = 0; i < grammar->size; ++i) {
        const GrammarRule *rule = &grammar->rules[i];
        TokenSet first = firstOfSequence(grammar, rule, 0);
        for (int token = 0; token < TK_NOT_FOUND; ++token) {
            if (!first.contains[token] &&
                !(first.contains[EPS] && grammar->follow[rule->lhs].contains[token]))
                continue;
            if (grammar->table[rule->lhs][token])
                fprintf(
                    stderr,
                    "\nMultiple defined entries in parse table detected! (Overwriting the rule!)\n");
            grammar->table[rule->lhs][token] = rule;
        }
    }
}

Grammar *grammarCreate(void) {
    Grammar *grammar = calloc(1, sizeof(*grammar));
    if (!grammar) {
        fprintf(stderr, "Could not allocate memory for grammar\n");
        return NULL;
    }
    if (!readGrammar(grammar)) {
        grammarFree(grammar);
        return NULL;
    }
    computeFirst(grammar);
    computeFollow(grammar);
    buildTable(grammar);
    return grammar;
}

void grammarFree(Grammar *grammar) {
    if (!grammar)
        return;
    for (size_t i = 0; i < grammar->size; ++i)
        free(grammar->rules[i].rhs);
    free(grammar);
}

const GrammarRule *grammarLookup(const Grammar *grammar, NonTerminal nt, Token token) {
    if ((unsigned)nt >= NT_NOT_FOUND || (unsigned)token >= TK_NOT_FOUND)
        return NULL;
    return grammar->table[nt][token];
}

bool grammarFollows(const Grammar *grammar, NonTerminal nt, Token token) {
    return (unsigned)nt < NT_NOT_FOUND && (unsigned)token < TK_NOT_FOUND &&
           grammar->follow[nt].contains[token];
}

size_t grammarRuleSize(const GrammarRule *rule) {
    return rule->size;
}

const grammarSymbol *grammarRuleSymbol(const GrammarRule *rule, size_t index) {
    return index < rule->size ? &rule->rhs[index] : NULL;
}
