#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "token.h"
#include "lexer.h"

static void exitError(const char *msg)
{
    fprintf(stderr, "%s\n", msg);
    exit(1);
}

int main(int argc, char *argv[])
{
    FILE  *in = NULL;
    Token  t;

    if (argc > 2)
        exitError("Usage: P1 [basename]");

    if (argc == 1) {
        in = stdin;
    } else {
        char infile[512];
        snprintf(infile, sizeof(infile), "%s.ext", argv[1]);
        in = fopen(infile, "r");
        if (!in) {
            char msg[560];
            snprintf(msg, sizeof(msg),
                     "Error: cannot open input file '%s'", infile);
            exitError(msg);
        }
    }

    lexer_init(in);

    do {
        t = getNextToken();
        if (t.id == EOFTk) {
            printf("EOFTk\n");
        } else {
            printf("Group=%s Instance=%s Line=%d\n",
                   tokenNames[t.id], t.instance, t.lineNumber);
        }
    } while (t.id != EOFTk);

    if (in != stdin)
        fclose(in);

    return 0;
}
