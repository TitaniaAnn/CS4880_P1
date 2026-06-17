#define _POSIX_C_SOURCE 200809L  /* opt into the POSIX 2008 library surface
                                    (e.g. a well-defined snprintf) under -std=c11 */
#include <stdio.h>               /* FILE, fopen, fprintf, printf, snprintf */
#include <stdlib.h>              /* exit, EXIT codes */
#include <string.h>             /* (kept for parity with lexer.c; string ops) */

#include "token.h"             /* Token, tokenID, tokenNames[] */
#include "lexer.h"             /* lexer_init, getNextToken */

/* Print a message to stderr and abort with a failure status.  Used for the
   "can't even start" problems (bad usage, missing input file) — distinct from
   lexical errors, which the lexer reports on its own. */
static void exitError(const char *msg)
{
    fprintf(stderr, "%s\n", msg);
    exit(1);
}

int main(int argc, char *argv[])
{
    FILE  *in = NULL;            /* the stream we hand to the lexer */
    Token  t;                    /* each token as it comes back */

    /* Accept at most one argument (the basename).  More than that is misuse. */
    if (argc > 2)
        exitError("Usage: P1 [basename]");

    if (argc == 1) {
        /* No filename given: read the source from standard input.  Supports
           both `P1 < file.ext` (redirection) and interactive typing. */
        in = stdin;
    } else {
        /* One argument: treat it as a basename and append the ".ext"
           extension automatically — so you invoke `P1 P1_test1`, not
           `P1 P1_test1.ext`.  snprintf bounds the write to avoid overflow. */
        char infile[512];
        snprintf(infile, sizeof(infile), "%s.ext", argv[1]);
        in = fopen(infile, "r");
        if (!in) {
            /* File didn't open (most often: not found).  Report and exit. */
            char msg[560];
            snprintf(msg, sizeof(msg),
                     "Error: cannot open input file '%s'", infile);
            exitError(msg);
        }
    }

    lexer_init(in);             /* bind the lexer to the chosen stream */

    /* Pull tokens one at a time until EOFTk, printing each.  A do/while is
       used so the EOFTk sentinel itself is printed before the loop ends. */
    do {
        t = getNextToken();
        if (t.id == EOFTk) {
            printf("EOFTk\n");                      /* final marker line */
        } else {
            /* Look up the group name by enum value and print the triplet. */
            printf("Group=%s Instance=%s Line=%d\n",
                   tokenNames[t.id], t.instance, t.lineNumber);
        }
    } while (t.id != EOFTk);

    /* Close the file we opened — but never close stdin, which we don't own. */
    if (in != stdin)
        fclose(in);

    return 0;                   /* success */
}
