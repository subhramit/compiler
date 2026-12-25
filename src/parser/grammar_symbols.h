#ifndef GRAMMAR_SYMBOLS_H
#define GRAMMAR_SYMBOLS_H

#include <stdbool.h>
#include "../lexer/token.h"

typedef enum NonTerminal {
    program,
    otherFunctions,
    mainFunction,
    stmts,
    stmt,
    function,
    input_par,
    output_par,
    parameter_list,
    dataType,
    remaining_list,
    primitiveDatatype,
    constructedDatatype,
    typeDefinitions,
    actualOrRedefined,
    typeDefinition,
    declarations,
    declaration,
    otherStmts,
    returnStmt,
    definetypestmt,
    fieldDefinition,
    fieldType,
    fieldDefinitions,
    moreFields,
    global_or_not,
    assignmentStmt,
    iterativeStmt,
    conditionalStmt,
    elsePart,
    ioStmt,
    funCallStmt,
    SingleOrRecId,
    option_single_constructed,
    oneExpansion,
    moreExpansions,
    arithmeticExpression,
    expPrime,
    term,
    termPrime,
    factor,
    highPrecedenceOperators,
    lowPrecedenceOperators,
    outputParameters,
    inputParameters,
    idList,
    booleanExpression,
    var,
    logicalOp,
    relationalOp,
    optionalReturn,
    more_ids,
    A,
    NT_NOT_FOUND
} NonTerminal;

typedef struct grammarSymbol {
    bool isNonTerminal;
    union {
        NonTerminal nt;
        Token t;
    } tOrNt;
} grammarSymbol;

extern const char *const nonTerminalToString[NT_NOT_FOUND];

#endif
