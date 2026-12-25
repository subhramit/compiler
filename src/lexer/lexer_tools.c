#include "lexer.h"
#include <string.h>

void removeComments(const char *testcaseFile) {
    FILE *inputfile =
        fopen(testcaseFile,
              "r"); //should be changed to "rb" if our language has a different file extension

    if (inputfile == NULL) {
        printf("Error opening the specified file!\n");
        return;
    }

    char buf[4096]; //buffer to temporarily hold lines

    char *commentSym;

    while (fgets(buf, sizeof(buf), inputfile) != NULL) { //loop through each line

        commentSym = strchr(buf, '%'); //strchr finds the position of % in the line
        if (commentSym != NULL) {      //not a null pointer means % found
            *commentSym = '\n';        //change line
            *(commentSym + 1) = '\0';  //truncate the rest of the line
        }
        printf("%s", buf);
    }

    fclose(inputfile);
}

void printTokensOnConsole(const linkedList *theListOfTokens) {
    // Prints the list on tokens retrieved from lexer on the console
    if (!theListOfTokens)
        return;
    const tokenInfo *tmp = theListOfTokens->head;
    for (int i = 0; i < theListOfTokens->count && tmp; i++) {
        const char *tms;
        if (tmp->STE->tokenType < LEXICAL_ERROR)
            tms = tokenToString[tmp->STE->tokenType];
        else if (tmp->STE->tokenType == LEXICAL_ERROR)
            tms = "Unrecognized pattern";
        else if (tmp->STE->tokenType == ID_LENGTH_EXC)
            tms = "Identifier length exceeded 20";
        else if (tmp->STE->tokenType == FUN_LENGTH_EXC)
            tms = "Function name length exceeded 30";
        else
            tms = "";
        printf("Line No: %*d \t Lexeme: %*s \t Token: %*s \n", 5, tmp->lineNumber, 35,
               tmp->STE->lexeme, 35, tms);
        tmp = tmp->next;
    }
}
