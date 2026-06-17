#ifndef LEXER_H               /* include guard (see token.h for the idiom) */
#define LEXER_H

#include <stdio.h>            /* for FILE, used in the lexer_init prototype */
#include "token.h"           /* for the Token type returned by getNextToken */

/* Associate the lexer with an open FILE and reset the line counter to 1.
   Must be called once before the first getNextToken().  The caller retains
   ownership of fp (the lexer never closes it). */
void  lexer_init(FILE *fp);

/* Return the next token from the source.  Whitespace and comments are skipped
   internally, so every call yields a real token (or EOFTk at end of input).
   On a lexical error it prints to stderr and exits the process. */
Token getNextToken(void);

#endif /* LEXER_H */
