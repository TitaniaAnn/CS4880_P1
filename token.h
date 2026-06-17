#ifndef TOKEN_H               /* include guard: prevents this header from   */
#define TOKEN_H               /* being processed twice in one translation   */
                              /* unit (which would redefine the types).     */

/* The set of token groups the lexer can produce.  The enumerators count
   from 0 (IDTk == 0, IntTk == 1, ...), which lets each value double as an
   index into the tokenNames[] string table in lexer.c. */
typedef enum {
    IDTk,      /* identifier:           begins with 'x', e.g. x1, xyz       */
    IntTk,     /* integer literal:      decimal digits only, e.g. 2, 2345   */
    KWTk,      /* keyword:              go, loop, program, ... (12 reserved) */
    OpTk,      /* multi-char operator:  ?le ?ge ?lt ?gt ?ne ?eq  **  //      */
    OpDelTk,   /* single-char op/delim: + - : ; = ( ) { } [ ]               */
    EOFTk      /* sentinel returned once the input is exhausted             */
} tokenID;

/* Printable names for each group, defined in lexer.c.  Declared extern here
   so every file that includes token.h can reference it.  Index it with a
   tokenID: tokenNames[IDTk] == "IDTk". */
extern const char * const tokenNames[];

/* Longest token instance we store: 8 significant characters (the spec's max
   for identifiers and integers) plus one byte for the NUL terminator. */
#define TOKEN_INSTANCE_MAX 9

/* A single token: the three-part triplet the spec calls for. */
typedef struct {
    tokenID  id;                            /* which group (see enum above) */
    char     instance[TOKEN_INSTANCE_MAX];  /* the exact characters + NUL;
                                               stored by value so the Token
                                               owns its text and copies freely */
    int      lineNumber;                    /* 1-based source line of the token */
} Token;

#endif /* TOKEN_H */
