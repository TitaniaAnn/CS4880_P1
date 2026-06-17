# P1 — Lexical Analyzer: Code Walkthrough

A guided tour of the P1 codebase: what each file does, how a token is produced
from raw bytes, and why the design choices were made. Line references are
clickable in the IDE.

> A richly styled standalone version of this document is also available in
> [P1_walkthrough.html](P1_walkthrough.html). This Markdown file is the
> diff-friendly companion kept in sync with the source.

---

## 1. What this program does

P1 is the **lexical analyzer** (scanner) — the first stage of the P1→P4
compiler pipeline. It reads source text (from a file or stdin) and emits a flat
stream of **tokens**, one per line, ending with an `EOFTk` marker:

```
Group=IntTk Instance=2 Line=1
EOFTk
```

Each token answers three questions: *what kind* of lexeme it is (`Group`), the
*exact characters* that formed it (`Instance`), and *where* it appeared (`Line`).
Whitespace separates tokens but is never itself a token; comments (`@...@`) are
consumed silently. Any character or sequence that fits no rule is a **lexical
error** — printed to stderr as `LEXICAL ERROR: <detail> line <n>` followed by an
immediate exit.

---

## 2. Build & run

```bash
make                       # build ./P1 (or P1.exe under MSYS2/Git Bash)
make clean                 # remove *.o and the executable

# manual build (no make):
gcc -Wall -Wextra -pedantic -std=c11 -g -o P1 P1.c lexer.c

# run modes:
./P1 P1_test1              # opens P1_test1.ext  (extension appended automatically)
./P1 < P1_test1.ext        # reads from stdin
./P1                       # reads from stdin interactively (Ctrl+D / Ctrl+Z to end)
```

Build settings live in [Makefile](Makefile): `-Wall -Wextra -pedantic -std=c11 -g`.
The code compiles warning-free under those flags.

---

## 3. Module map

The project follows the two-module pattern established in P0: a reusable engine
plus a thin driver.

| File | Role |
|---|---|
| [token.h](token.h) | Data definitions — the `tokenID` enum and the `Token` struct. Shared by every module. |
| [lexer.h](lexer.h) | Public interface — declares `lexer_init()` and `getNextToken()`. |
| [lexer.c](lexer.c) | The scanning engine — all classification logic and error reporting. |
| [P1.c](P1.c) | The driver — `main()`: opens input, loops on `getNextToken()`, prints each token. |

Dependency direction: `P1.c → lexer.h → token.h`, and `lexer.c → lexer.h, token.h`.
Only `lexer.c` and `P1.c` are compiled into objects; the headers are pure
declarations.

---

## 4. `token.h` — the data structures

### The `tokenID` enum — [token.h:4-11](token.h#L4-L11)

```c
typedef enum {
    IDTk,      /* identifier:           starts with x, e.g. x1, xyz */
    IntTk,     /* integer literal:      digits only,    e.g. 2, 2345 */
    KWTk,      /* keyword:              go, loop, program, ... */
    OpTk,      /* multi-char operator:  ?le ?ge ?lt ?gt ?ne ?eq ** // */
    OpDelTk,   /* single-char op/delim: + - : ; = ( ) { } [ ] */
    EOFTk      /* end of input sentinel */
} tokenID;
```

Six groups. The values count from 0, which matters because they double as
indices into the `tokenNames[]` string table (Section 5). The spec permits any
naming, but the choice to split operators into `OpTk` (multi-char) vs `OpDelTk`
(single-char) is the one substantive grouping decision — see Section 12.

### The `Token` struct — [token.h:17-21](token.h#L17-L21)

```c
typedef struct {
    tokenID  id;                          /* which group */
    char     instance[TOKEN_INSTANCE_MAX];/* the literal characters + NUL */
    int      lineNumber;                  /* 1-based source line */
} Token;
```

`TOKEN_INSTANCE_MAX` is `9` — [token.h:15](token.h#L15) — exactly **8 significant
characters plus a NUL terminator**, which is the maximum length the spec allows
for identifiers and integers. The instance is stored **by value** (a fixed array,
not a pointer), so a `Token` is fully self-contained and can be returned and
copied freely with no ownership concerns.

---

## 5. `lexer.h` — the public interface

Two functions, declared in [lexer.h](lexer.h):

- `void lexer_init(FILE *fp)` — [lexer.h:9](lexer.h#L9): bind the scanner to an
  open stream and reset the line counter. **Must be called once** before scanning.
- `Token getNextToken(void)` — [lexer.h:13](lexer.h#L13): return the next token;
  silently skip comments; on lexical error, print and exit.

This is the entire contract the driver depends on. Everything else in `lexer.c`
is `static` (file-private).

---

## 6. `lexer.c` — the scanning engine

### The `tokenNames[]` array — [lexer.c:10-12](lexer.c#L10-L12)

```c
const char * const tokenNames[] = {
    "IDTk", "IntTk", "KWTk", "OpTk", "OpDelTk", "EOFTk"
};
```

Listed in **exactly the same order** as the enum, so `tokenNames[t.id]` yields
the printable group name. (`const char * const` = an immutable array of
immutable strings.) Keep this in lock-step with the enum if you ever add a group.

### Module-level state — [lexer.c:14-15](lexer.c#L14-L15)

```c
static FILE *src     = NULL;   /* the stream we read from */
static int   lineNum = 1;      /* current line, 1-based */
```

The scanner keeps its own state rather than threading it through every call —
simple and sufficient for a single-input-stream tool.

### `lexer_init()` — [lexer.c:17-21](lexer.c#L17-L21)

Stores the stream and sets `lineNum = 1`. Resetting here (rather than at the
declaration only) means the scanner could in principle be re-pointed at a new
file mid-run.

### Character I/O: `nextChar()` and `pushBack()` — [lexer.c:23-36](lexer.c#L23-L36)

```c
static int nextChar(void) {
    int c = fgetc(src);
    if (c == '\n') lineNum++;
    return c;
}
static void pushBack(int c) {
    if (c == '\n') lineNum--;
    ungetc(c, src);
}
```

This pair is the heart of the **char-by-char** approach (rather than the spec's
suggested `scanf("%s")`). `nextChar()` is the *only* place lines are counted, so
the count can never drift. `pushBack()` mirrors it precisely: if you un-read a
newline, the line counter is decremented too, keeping it consistent. This
one-character lookahead is what lets the scanner split run-together tokens like
`x+23` into `x`, `+`, `23` — see the digit/letter branches below.

### `lexError()` — [lexer.c:38-42](lexer.c#L38-L42)

Prints `LEXICAL ERROR: <detail> line <n>` to **stderr** and calls `exit(1)`.
Centralizing this means every error site is one line and the format is
guaranteed uniform.

### Keyword table and `isKeyword()` — [lexer.c:44-57](lexer.c#L44-L57)

A `NULL`-terminated array of the 12 reserved words and a linear `strcmp` scan.
Linear search over 12 short strings is trivially fast and keeps the code obvious.
Keywords are matched **before** falling back to the identifier rule (Section
"Letter branch").

### `isSingleCharOp()` — [lexer.c:59-64](lexer.c#L59-L64)

A predicate listing the single-character operators and delimiters:
`+ - : ; = ( ) { } [ ]`. Note `=` is included — it is a valid standalone operator
in this language.

### `makeToken()` — [lexer.c:66-74](lexer.c#L66-L74)

A constructor that fills an `id`, copies the instance with bounded
`strncpy` (always NUL-terminating at `TOKEN_INSTANCE_MAX - 1`), and records the
line. Every successful return from the scanner flows through here.

### `getNextToken()` — the dispatcher — [lexer.c:76-222](lexer.c#L76-L222)

This is the core. It reads one character, decides what kind of token is
beginning based on that lead character, and consumes exactly the right amount of
input. Walk through it branch by branch:

**Whitespace skip + EOF** — [lexer.c:83-89](lexer.c#L83-L89). A `do/while` loop
pulls characters until a non-space appears. If `EOF` arrives here, it returns the
`EOFTk` sentinel — the loop's only non-error exit at top of token.

**Capture the token's line** — [lexer.c:92](lexer.c#L92). `tokenLine` is snapped
*after* skipping whitespace, so a token is attributed to the line where its
first real character sits — not where the preceding whitespace began.

**Comment `@...@`** — [lexer.c:95-109](lexer.c#L95-L109). On `@`, consume until
the closing `@`. `EOF` first → "unterminated comment"; whitespace inside →
"whitespace inside comment" (an intentional simplification the spec explicitly
permits). When closed, it does **not** recurse — it `goto restart`, which is O(1)
stack space no matter how many comments appear back-to-back. Comments produce
**no token**.

**Letter → keyword or identifier** — [lexer.c:112-140](lexer.c#L112-L140).
Accumulate letters/digits/underscores into `buf`. If the run would exceed 8
significant chars, error. Then: if it matches a keyword → `KWTk`; else it must
start with `x` (the identifier rule) or it's an "invalid identifier" error; valid
→ `IDTk`. The non-identifier character that stopped the run is `pushBack`'d so the
next call sees it.

**Digit → integer** — [lexer.c:143-162](lexer.c#L143-L162). Accumulate digits
(max 8), `pushBack` the first non-digit, return `IntTk`. Because a non-digit
simply ends the number, `x+23`'s `23` and `2+55`'s parts split cleanly.

**`?` → comparison operator** — [lexer.c:165-186](lexer.c#L165-L186). Reads
exactly two more characters to form a 3-char candidate, then matches it against
the six legal forms (`?le ?ge ?lt ?gt ?ne ?eq`) → `OpTk`; anything else →
"unknown operator" error. `EOF` mid-operator is its own error message.

**`*` and `/`** — [lexer.c:189-204](lexer.c#L189-L204). Each must double: `**`
and `//` are the only legal forms → `OpTk`. A lone `*` or `/` is an error (the
non-matching second char is pushed back first).

**Single-char op / delimiter** — [lexer.c:207-211](lexer.c#L207-L211). If the lead
char passes `isSingleCharOp()`, emit a one-char `OpDelTk`.

**Catch-all error** — [lexer.c:214-218](lexer.c#L214-L218). Any character that
matched no rule → "unexpected character" error. This enforces the spec's "no
other characters allowed."

**Unreachable return** — [lexer.c:221](lexer.c#L221). A final `return` exists only
to satisfy the compiler: `lexError()` calls `exit()` but isn't marked
`_Noreturn`, so the compiler can't prove control never reaches the end of the
function. This line is never executed.

---

## 7. `P1.c` — the driver

### `exitError()` — [P1.c:9-13](P1.c#L9-L13)

Prints a message to stderr and exits `1`. Used for **usage/file-open** failures
(distinct from `lexError`, which handles *lexical* failures inside the scanner).

### `main()` — argument handling — [P1.c:15-35](P1.c#L15-L35)

```
argc > 2   → "Usage: P1 [basename]"      (exit 1)
argc == 1  → read from stdin
argc == 2  → open "<argv[1]>.ext"        (file-not-found → exit 1)
```

The `.ext` extension is appended automatically with a bounds-safe `snprintf` into
a fixed buffer — so you invoke `P1 P1_test1`, **not** `P1 P1_test1.ext`. This
mirrors the P0 convention exactly.

### The print loop — [P1.c:39-47](P1.c#L39-L47)

A `do/while` that calls `getNextToken()`, prints `EOFTk` alone for the sentinel
or `Group=... Instance=... Line=...` otherwise, and stops after the `EOFTk`. The
stream is closed afterward unless it was stdin — [P1.c:49-50](P1.c#L49-L50).

---

## 8. Token classification reference

| Lead char | Rule | Result group | Error cases |
|---|---|---|---|
| letter | run of letter/digit/`_`, ≤8; keyword match wins; else must start with `x` | `KWTk` / `IDTk` | >8 chars; doesn't start with `x` |
| digit | run of digits, ≤8 | `IntTk` | >8 digits |
| `@` | scan to closing `@` | *(no token)* | EOF before `@`; whitespace inside |
| `?` | exactly `?le/?ge/?lt/?gt/?ne/?eq` | `OpTk` | EOF mid-op; unknown 3-char form |
| `*` | must be `**` | `OpTk` | lone `*` |
| `/` | must be `//` | `OpTk` | lone `/` |
| `+ - : ; = ( ) { } [ ]` | single char | `OpDelTk` | — |
| anything else | — | — | "unexpected character" |
| EOF at token start | — | `EOFTk` | — |

---

## 9. Lifecycle of one token

Tracing `x1` from the input `x1 2`:

1. `main()` calls `getNextToken()` — [P1.c:40](P1.c#L40).
2. Whitespace loop reads `x` (not space), exits — [lexer.c:85-89](lexer.c#L85-L89).
3. `tokenLine = lineNum` (1) — [lexer.c:92](lexer.c#L92).
4. `isalpha('x')` true → letter branch — [lexer.c:112](lexer.c#L112).
5. Accumulate `x`, then `1`; next char is space → `pushBack` it, stop — [lexer.c:115-128](lexer.c#L115-L128).
6. `buf = "x1"`; not a keyword; starts with `x` → `makeToken(IDTk, "x1", 1)` — [lexer.c:139](lexer.c#L139).
7. Back in `main()`: prints `Group=IDTk Instance=x1 Line=1` — [P1.c:44-45](P1.c#L44-L45).

The pushed-back space is then skipped on the next call, and `2` becomes an
`IntTk`, then EOF yields `EOFTk` and the loop ends.

---

## 10. Error handling at a glance

| Kind | Where | Function | Output stream | Exit |
|---|---|---|---|---|
| Usage / file-not-found | [P1.c](P1.c) | `exitError()` | stderr | 1 |
| Lexical (bad char, bad op, oversize token, bad comment) | [lexer.c](lexer.c) | `lexError()` | stderr | 1 |
| Normal completion | — | — | — | 0 |

Errors always go to **stderr** and set exit code **1**; valid runs exit **0** —
so an automated grader can distinguish success from failure by exit status alone.

---

## 11. Test files & expected output

| File | Content | Exercises |
|---|---|---|
| [P1_test1.ext](P1_test1.ext) | `2` | single integer + `EOFTk` |
| [P1_test2.ext](P1_test2.ext) | all identifiers, integers, all 12 keywords, all operators | full token set across 4 lines (line numbers verified) |
| [P1_test3.ext](P1_test3.ext) | `2 x+23 xyz:=2+55;` | **boundary detection** — run-together tokens split correctly |
| [P1_test4.ext](P1_test4.ext) | `x1 @comment@ 3` | comment consumed silently; surrounding tokens unaffected |

All four produce output matching the Testing spec. Edge cases verified manually:
missing file, illegal character, lone `*`/`/`, identifier not starting with `x`,
over-length token, unterminated comment, and multi-line line-number tracking.

---

## 12. Design decisions

- **Char-by-char reader over `scanf("%s")`.** The spec's easiest option assumes
  whitespace separates every token; this scanner reads one character at a time
  with `nextChar`/`pushBack`, so it correctly tokenizes run-together input
  (`x+23` → `x`,`+`,`23`). More capable, and required for `P1_test3`.

- **Operators split into `OpTk` (multi-char) and `OpDelTk` (single-char).** The
  spec lets groups vary; this split makes the multi-character operators visually
  distinct in the output. Purely a presentation choice.

- **`goto restart` for comments instead of recursion.** Consecutive comments
  consume O(1) stack rather than one frame per comment — see
  [lexer.c:106-108](lexer.c#L106-L108).

- **Instance stored by value (`char[9]`).** A `Token` owns its characters, so it
  can be returned and copied with no allocation or lifetime bookkeeping.

- **Over-length tokens are a hard error**, not silently truncated. The spec says
  you *may assume* no token exceeds 8 chars; erroring is the stricter, safer
  reading.

- **Comment-internal whitespace is rejected.** The spec's base rule is "any
  characters," but it explicitly permits assuming no internal whitespace; this
  scanner takes that simplification and reports it as an error if violated.
