#define _POSIX_C_SOURCE 200809L  /* see P1.c: opt into POSIX 2008 library */
#include <stdio.h>               /* FILE, fgetc, ungetc, fprintf, snprintf */
#include <stdlib.h>              /* exit */
#include <string.h>             /* strcmp, strncpy */
#include <ctype.h>             /* isspace, isalpha, isdigit (character tests) */

#include "lexer.h"
#include "token.h"

/* Printable group names, in the SAME order as the tokenID enum so that
   tokenNames[id] gives the right string.  Keep this in sync with the enum. */
const char * const tokenNames[] = {
    "IDTk", "IntTk", "KWTk", "OpTk", "OpDelTk", "EOFTk"
};

/* ---- scanner state (file-private) ---------------------------------------- */
static FILE *src     = NULL;    /* the stream we read characters from */
static int   lineNum = 1;       /* current line, 1-based; advanced in nextChar */

void lexer_init(FILE *fp)
{
    src     = fp;               /* remember the stream */
    lineNum = 1;                /* restart line counting from the top */
}

/* Read one character and keep the line counter current.  This is the ONLY
   place lineNum increases, so the count can never drift out of sync. */
static int nextChar(void)
{
    int c = fgetc(src);
    if (c == '\n')
        lineNum++;
    return c;                   /* may be EOF; callers check where it matters */
}

/* Un-read one character (one-character lookahead).  Mirrors nextChar exactly:
   if we push a newline back, undo its line increment too, so lineNum stays
   correct.  Used to "return" the char that ended a multi-char token. */
static void pushBack(int c)
{
    if (c == '\n')
        lineNum--;
    ungetc(c, src);
}

/* Report a lexical error in the required format and stop the program.
   Centralized so every error site is one call and the wording is uniform. */
static void lexError(const char *detail)
{
    fprintf(stderr, "LEXICAL ERROR: %s line %d\n", detail, lineNum);
    exit(1);
}

/* The 12 reserved words, NULL-terminated so isKeyword can loop without a
   separate count. */
static const char * const keywords[] = {
    "go", "og", "loop", "int", "exit", "scan",
    "output", "cond", "then", "set", "func", "program",
    NULL
};

/* Return 1 if s exactly matches a reserved word, else 0.  A linear scan is
   plenty fast for 12 short strings and keeps the logic obvious. */
static int isKeyword(const char *s)
{
    int i;
    for (i = 0; keywords[i] != NULL; i++)
        if (strcmp(s, keywords[i]) == 0)
            return 1;
    return 0;
}

/* Return 1 if c is a one-character operator or delimiter.  Note '=' is a
   valid standalone operator in this language. */
static int isSingleCharOp(int c)
{
    return c == '+' || c == '-' || c == ':' || c == ';' ||
           c == '=' || c == '(' || c == ')' || c == '{' ||
           c == '}' || c == '[' || c == ']';
}

/* Build a Token value: set the group and line, then copy the instance text
   with a bounded strncpy and force a NUL terminator (so an over-long source
   string can never leave instance unterminated). */
static Token makeToken(tokenID id, const char *instance, int line)
{
    Token t;
    t.id         = id;
    t.lineNumber = line;
    strncpy(t.instance, instance, TOKEN_INSTANCE_MAX - 1);
    t.instance[TOKEN_INSTANCE_MAX - 1] = '\0';
    return t;
}

/* Scan and return the next token.  Strategy: read one character, decide from
   it what kind of token is starting, then consume exactly that token. */
Token getNextToken(void)
{
    int  c;
    int  tokenLine;             /* line where the current token begins */
    char buf[TOKEN_INSTANCE_MAX];
    int  len;

restart:
    /* Skip any run of whitespace.  If we hit end-of-input here (between
       tokens), that's the clean stopping point: hand back the EOF sentinel. */
    do {
        c = nextChar();
        if (c == EOF)
            return makeToken(EOFTk, "", lineNum);
    } while (isspace(c));

    /* Snapshot the line AFTER skipping whitespace, so the token is attributed
       to the line of its first real character (not the preceding blank space). */
    tokenLine = lineNum;

    /* ---- Comment: @...@ — consumed silently, produces no token ----------- */
    if (c == '@') {
        int c2;
        while (1) {
            c2 = nextChar();
            if (c2 == EOF)
                lexError("unterminated comment");       /* no closing @ */
            if (isspace(c2))
                lexError("whitespace inside comment");   /* spec lets us forbid this */
            if (c2 == '@')
                break;                                   /* found the closer */
        }
        /* Jump back to the top instead of calling getNextToken() recursively:
           a label+goto uses O(1) stack even for many comments in a row. */
        goto restart;
    }

    /* ---- Letter: keyword or identifier ----------------------------------- */
    if (isalpha(c)) {
        len = 0;
        buf[len++] = (char)c;                /* keep the first letter */
        while (1) {
            int c2 = nextChar();
            /* identifiers continue with letters, digits, and underscores */
            if (isalpha(c2) || isdigit(c2) || c2 == '_') {
                if (len < TOKEN_INSTANCE_MAX - 1)
                    buf[len++] = (char)c2;
                else {
                    buf[len] = '\0';
                    lexError("identifier or keyword exceeds 8 characters");
                }
            } else {
                pushBack(c2);                /* not part of the word: give it back */
                break;
            }
        }
        buf[len] = '\0';

        if (isKeyword(buf))                  /* reserved word wins over identifier */
            return makeToken(KWTk, buf, tokenLine);

        if (buf[0] != 'x') {                 /* identifiers MUST start with 'x' */
            char msg[64];
            snprintf(msg, sizeof(msg), "invalid identifier '%s'", buf);
            lexError(msg);
        }
        return makeToken(IDTk, buf, tokenLine);
    }

    /* ---- Digit: integer literal ------------------------------------------ */
    if (isdigit(c)) {
        len = 0;
        buf[len++] = (char)c;
        while (1) {
            int c2 = nextChar();
            if (isdigit(c2)) {               /* integers are digits only */
                if (len < TOKEN_INSTANCE_MAX - 1)
                    buf[len++] = (char)c2;
                else {
                    buf[len] = '\0';
                    lexError("integer exceeds 8 digits");
                }
            } else {
                pushBack(c2);                /* non-digit ends the number */
                break;
            }
        }
        buf[len] = '\0';
        return makeToken(IntTk, buf, tokenLine);
    }

    /* ---- '?': a comparison operator ?le ?ge ?lt ?gt ?ne ?eq --------------- */
    if (c == '?') {
        int c2 = nextChar();
        int c3;
        if (c2 == EOF)
            lexError("bare '?' at end of input");
        c3 = nextChar();
        if (c3 == EOF)
            lexError("incomplete operator after '?'");
        buf[0] = '?';                        /* assemble the 3-char candidate */
        buf[1] = (char)c2;
        buf[2] = (char)c3;
        buf[3] = '\0';
        if (strcmp(buf, "?le") == 0 || strcmp(buf, "?ge") == 0 ||
            strcmp(buf, "?lt") == 0 || strcmp(buf, "?gt") == 0 ||
            strcmp(buf, "?ne") == 0 || strcmp(buf, "?eq") == 0)
            return makeToken(OpTk, buf, tokenLine);
        {                                    /* anything else isn't a real op */
            char msg[32];
            snprintf(msg, sizeof(msg), "unknown operator '%s'", buf);
            lexError(msg);
        }
    }

    /* ---- '*': only valid doubled, as '**' -------------------------------- */
    if (c == '*') {
        int c2 = nextChar();
        if (c2 == '*')
            return makeToken(OpTk, "**", tokenLine);
        pushBack(c2);                        /* not '**': return the lookahead */
        lexError("bare '*' is not a valid token");
    }

    /* ---- '/': only valid doubled, as '//' -------------------------------- */
    if (c == '/') {
        int c2 = nextChar();
        if (c2 == '/')
            return makeToken(OpTk, "//", tokenLine);
        pushBack(c2);
        lexError("bare '/' is not a valid token");
    }

    /* ---- Single-character operators and delimiters ----------------------- */
    if (isSingleCharOp(c)) {
        buf[0] = (char)c;
        buf[1] = '\0';
        return makeToken(OpDelTk, buf, tokenLine);
    }

    /* ---- Anything else is outside the alphabet: an error ----------------- */
    {
        char msg[32];
        snprintf(msg, sizeof(msg), "unexpected character '%c'", (char)c);
        lexError(msg);
    }

    /* Unreachable: every path above either returns or calls lexError (which
       exits).  This return exists only because lexError isn't marked
       _Noreturn, so the compiler can't prove control never falls through. */
    return makeToken(EOFTk, "", lineNum);
}
