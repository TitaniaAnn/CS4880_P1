# P1 Lexical Analyzer — Code Walkthrough & Review

CS 4880 Compiler Design — Project 1

This document walks through the structure and logic of the P1 lexer, verifies its
behavior against the assignment specification, and records review findings.

---

## 1. Architecture at a glance

The project is cleanly separated into a driver, a lexer module, and shared type
declarations:

| File        | Role                                                                 |
|-------------|----------------------------------------------------------------------|
| `token.h`   | `tokenID` enum, `Token` struct, `tokenNames[]` declaration, buffer size |
| `lexer.h`   | Public interface: `lexer_init()` and `getNextToken()`                |
| `lexer.c`   | Scanner implementation, keyword table, error reporting              |
| `P1.c`      | `main`: argument handling, file/stdin selection, output loop        |
| `Makefile`  | Builds `P1` with `-Wall -Wextra -pedantic -std=c11 -g`              |

This mirrors the "distribute across multiple sources for proper architecture"
guidance in the Implementation Suggestions, and the `tokenID` enum +
`tokenNames[]` parallel-array pattern is exactly the printing scheme the
suggestions recommend (`tokenNames[tokenID]`).

### The Token triplet

```c
typedef struct {
    tokenID  id;                         /* IDTk, IntTk, KW_tk, OpTk, OpDelTk, EOFTk */
    char     instance[TOKEN_INSTANCE_MAX]; /* 8 significant chars + NUL */
    int      lineNumber;
} Token;
```

This is the `{tokenID, tokenInstance, line#}` triplet the spec asks for, with the
enumeration representation (the "better" option per the suggestions).

---

## 2. Control flow

### Driver (`P1.c`)

1. Reject more than one argument (`Usage: P1 [basename]`).
2. With no argument, read from `stdin`; with one, open `<basename>.ext`.
3. Call `lexer_init()`, then loop calling `getNextToken()`, printing
   `Group=<name> Instance=<value> Line=<n>` until `EOFTk`, which prints as a bare
   `EOFTk` line.

This matches the invocation contract in the Testing PDF:
`P1 P1_test` opens `P1_test.ext` (and fails if absent), and `P1 < file.ext`
reads redirected stdin.

### Scanner (`getNextToken`)

The scanner is a hand-written, single-character-lookahead recognizer driven by the
first significant character:

1. **Skip whitespace** via `nextChar()`, returning `EOFTk` at end of input.
2. **Capture `tokenLine`** — the line where the current token begins.
3. **Dispatch on the first character:**
   - `@` → consume a comment, then `goto restart` (see note below).
   - letter → accumulate identifier/keyword, then classify.
   - digit → accumulate integer.
   - `?` → read exactly two more chars, match against the six relational ops.
   - `*` → must be `**`.
   - `/` → must be `//`.
   - single-char operator/delimiter → emit `OpDelTk`.
   - anything else → lexical error.

Two helpers maintain the line counter so it stays correct across pushback:

```c
static int  nextChar(void) { int c = fgetc(src); if (c=='\n') lineNum++; return c; }
static void pushBack(int c) { if (c=='\n') lineNum--; ungetc(c, src); }
```

Only one character of lookahead is ever pushed back, which respects the single-char
guarantee of `ungetc`.

#### Comment handling and the `goto`

Comments (`@...@`) produce no token. After consuming one, the scanner uses
`goto restart` rather than recursing into `getNextToken()`. The inline comment
explains the rationale well: recursion would grow the stack once per consecutive
comment, whereas the label is O(1) space. This is a legitimate and idiomatic use
of `goto` for a tail-restart in C.

#### Keyword vs. identifier

Letters are accumulated into a buffer, then:
- if the lexeme matches the keyword table → `KW_tk`;
- else if it starts with `x` → `IDTk`;
- else → lexical error (identifiers must begin with `x`).

Checking keywords *before* the `x`-prefix rule is correct: keywords like `go`,
`loop`, etc. do not start with `x` and must not be rejected as bad identifiers.

---

## 3. Specification conformance

| Spec requirement                                             | Status |
|-------------------------------------------------------------|--------|
| Case sensitive                                              | ✅ uppercase `Xabc` rejected |
| Identifiers start with `x`, `[A-Za-z0-9_]`, ≤ 8 significant | ✅ |
| Keywords: the 12 reserved words                            | ✅ all recognized |
| Operators `?le ?ge ?lt ?gt ?ne ?eq ** //`                  | ✅ `OpTk` |
| Delimiters `: ; + - = ( ) { } [ ]`                         | ✅ `OpDelTk` |
| Integers, decimal only, ≤ 8 significant                    | ✅ |
| Comments `@...@`, no token produced                        | ✅ |
| `LEXICAL ERROR: <detail> line <n>` + exit                  | ✅ (see findings) |

The spec explicitly allows the operator/delimiter grouping to vary
("groups can be different"); classifying single characters as `OpDelTk` and
multi-character operators as `OpTk` is a reasonable, self-consistent split.

### Verification performed

Built clean with no warnings under `-Wall -Wextra -pedantic -std=c11`. All four
required test files reproduce the outputs shown in the Testing PDF:

- `P1_test1.ext` → `IntTk 2` / `EOFTk`.
- `P1_test2.ext` → all identifiers, integers, keywords, and operators/delimiters
  on the correct lines.
- `P1_test3.ext` → spaceless `2 x+23 xyz:=2+55;` splits into the expected token
  stream (the lexer does not require whitespace between tokens).
- `P1_test4.ext` → the `@comment@` is dropped, leaving `IDTk x1` and `IntTk 3`.

Additional manual checks pass as expected: empty input → `EOFTk`; non-`x`
identifier, uppercase identifier, leading `_`, illegal `#`, bare `*`, bare `/`,
unknown `?xy`, and 9-character identifier all raise `LEXICAL ERROR` and exit 1; an
exactly-8-character identifier is accepted.

---

## 4. Review findings

### Strengths

- Clear module boundaries and a small, readable public interface.
- Correct line tracking through pushback via the `nextChar`/`pushBack` pair.
- Defensive buffer handling: `makeToken` always NUL-terminates with `strncpy`
  bounded by `TOKEN_INSTANCE_MAX - 1`.
- Over-long lexemes are rejected rather than silently truncated, which is the
  safer reading of "up to 8 significant."
- AI usage is disclosed in the README, as required.

### Finding 1 — wrong line number reported for multi-char-operator errors (correctness)

`lexError()` reports the *global* `lineNum`, but the `?` / `*` / `/` branches read
ahead with `nextChar()` and may cross a newline before erroring. The token's true
starting line is already captured in `tokenLine`, but the error path ignores it.

Reproduction:

```
printf '?\n' | ./P1
=> LEXICAL ERROR: incomplete operator after '?' line 2
```

The `?` is on line 1, but the error says line 2 because the trailing newline was
consumed as the operator's second character. The spec asks for "the line number
if counted," so this is a real correctness issue.

There is a secondary symptom: a `?` followed only by a newline is treated as an
"incomplete operator" rather than a bare `?`, because the newline satisfies the
`c2 != EOF` check.

Suggested fix: report `tokenLine` for these errors (e.g. pass the line into
`lexError`, or reject whitespace/EOF immediately after `?`, `*`, `/`). For
contrast, `printf '?' | ./P1` (no newline) correctly reports line 1.

### Finding 2 — misleading message for unterminated comments (clarity)

Because newline is whitespace and the whitespace check precedes the EOF/closing
check, an unterminated comment that hits end-of-line reports the wrong cause:

```
printf '@abc\n' | ./P1
=> LEXICAL ERROR: whitespace inside comment line 2
```

This is really an unterminated comment, but the user is told it contains
whitespace, and the line has advanced to 2. The dedicated `"unterminated comment"`
message is effectively unreachable whenever the file ends with a newline.
Reporting `tokenLine` and distinguishing "reached end of line/file before closing
`@`" would make the diagnostic accurate.

### Finding 3 — comment whitespace is a hard error (design note, not a bug)

The Lexical Definitions say comments "contain any characters" but grant the
assumption that there is no internal whitespace. This implementation treats
internal whitespace as an error. That is within the latitude the spec allows and
is fine for the provided tests, but it is stricter than the literal grammar; worth
a one-line comment noting the deliberate choice.

### Minor

- `unexpected character '%c'` prints a raw byte; a non-printable character would
  produce garbage in the message. Printing the hex value would be more robust.
- The trailing `return makeToken(EOFTk, ...)` after the final error block is
  correctly labeled unreachable and exists only to satisfy the compiler.

---

## 5. Summary

The lexer is well-structured, builds cleanly, and passes every test in the
assignment's Testing document plus a range of error cases. The two correctness/
clarity issues both stem from a single root cause — error messages using the
advanced global `lineNum` instead of the already-captured `tokenLine` — and are
straightforward to fix. None of the findings affect the required test outputs.
