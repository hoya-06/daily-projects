# Day 006 — Exact arithmetic expression evaluator (Python)

A command-line calculator that reads a small program of arithmetic statements and evaluates
it exactly: a tokenizer feeds a precedence-climbing parser, the parser builds a syntax tree,
and an evaluator walks the tree over fixed-point numbers held as scaled 64-bit integers. It
supports integers and decimals, unary `+` and `-`, `+ - * / %`, parentheses, right-associative
powers `^`, variables assigned with `=`, several statements per line separated by `;` or a
newline, and comments starting with `#`.

Every result is exact to six fraction digits — `0.1 + 0.2` really is `0.3` — and an operation
that would leave the supported range is reported as an overflow instead of wrapping. Errors
carry `line N, column M` positions counted in Unicode code points. The Java and C versions
implement the same specification and print byte-identical output; that equality is checked with
`diff` over 116 cases covering values, JSON, every error, files, standard input and the CLI.

This is the Python implementation of Day 006.

## Features

- **Tokenizer**: ASCII-digit numbers (integers and decimals with at most six fraction digits),
  ASCII identifiers, the operators `+ - * / % ^ ( ) = ;`, `#` comments to the end of the line,
  LF / CRLF / bare CR line breaks, and blank characters (space and tab only).
- **Precedence-climbing parser**: the grammar is one method per precedence level; `^` is
  right-associative and binds tighter than unary minus (`-2 ^ 2` is `-4`), and the right side
  of `^` accepts a unary sign (`2 ^ -1` is `0.5`).
- **Statements**: `name = expression` assigns a variable and prints nothing; any other
  expression prints one result; statements are separated by `;` or a newline, and blank
  statements are ignored.
- **Exact scaled arithmetic**: a value is `number × 10⁶` in a signed 64-bit integer, limited to
  a magnitude of 10^12. Addition, subtraction, multiplication, division, remainder and powers
  are checked against that limit; division and multiplication round halves away from zero.
- **Variables**: one environment shared by the statements of a run; a variable must be assigned
  before it is read, and a later assignment replaces its value.
- **Positional errors**: `file: line N, column M: message` where line counts line terminators
  and column counts code points. Syntax errors are reported before any evaluation starts, and
  a failed run prints no partial results.
- **Strict UTF-8 input**: invalid bytes are reported with the byte offset of the first bad
  sequence; one leading byte-order mark is dropped.
- **A clean CLI**: `-e/--eval EXPR` (repeatable), `FILE` or standard input, `--json`, `--help`,
  and unified exit statuses `0` / `2` / `3`.
- **136 `unittest` tests** across seven modules.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. A line ends at `\r\n`, bare `\r` or `\n`. |
| **Blank** | Space (U+0020) and tab (U+0009). Other control characters are errors. |
| **Comment** | `#` starts a comment that runs to the end of the line (the line break is still a separator). |
| **Number** | One or more ASCII digits, optionally `.` and one or more digits. At most 6 fraction digits. Whole magnitude at most 10^12 (value at most `1000000000000`). `1.`, `.5` and `1e3` are not numbers. Leading zeros are allowed. |
| **Identifier** | `[A-Za-z_][A-Za-z0-9_]*` (ASCII only). |
| **Separator** | `;` or a line break (`\r\n` counts once). A newline always ends a statement, also inside parentheses. |
| **Statement** | `IDENT '=' expression` (assignment, no printed result) or `expression` (prints its value). Empty statements are skipped. |
| **Grammar** | `expression := additive`; `additive := multiplicative (('+' \| '-') multiplicative)*`; `multiplicative := unary (('*' \| '/' \| '%') unary)*`; `unary := ('+' \| '-') unary \| power`; `power := primary ('^' unary)?`; `primary := NUMBER \| IDENT \| '(' expression ')'`. |
| **Values** | Fixed point: `units = value × 1,000,000` in a signed 64-bit integer, `-10^18 ≤ units ≤ 10^18`. |
| **Rounding** | Multiplication, division and negative powers round half away from zero: `2 / 3 = 0.666667`, `-2 / 3 = -0.666667`. |
| **Printing** | Trim trailing fraction zeros: `3`, `3.5`, `-0.25`, `0` (never `-0`). |
| **Modulo** | Truncating remainder; the sign follows the dividend: `-7.5 % 2 = -1.5`, `7.5 % -2 = 1.5`. |
| **Power** | The exponent must be an integer (its scaled value a multiple of 10^6) with magnitude at most 1000. `0 ^ 0 = 1`; a negative exponent computes `1 / base^|exp|`; `0` to a negative exponent is an error. |
| **Overflow** | Any result outside ±10^12, or a power whose intermediate value leaves the range, is `arithmetic overflow.` at the operator. |
| **Position** | `line N, column M`, both from 1; the column counts Unicode code points from the start of the line. |
| **Exit status** | 0 success; 2 usage error; 3 unreadable input, invalid UTF-8, or an expression error (syntax or evaluation). |

### Errors

Tokenizer errors are reported at the character that cannot be tokenized; number errors at the
number's start (or the offending digit); syntax errors at the token where parsing failed;
evaluation errors at the token that caused them. The messages are fixed so all three
implementations print the same bytes:

| Message | Cause |
|---------|-------|
| `unexpected character 'c'.` / `unexpected control character U+XXXX.` | A character outside the token grammar |
| `expected a digit after the decimal point.` | A `.` not followed by a digit |
| `too many fraction digits (limit 6).` | A seventh fraction digit |
| `number is too large.` | A literal above the magnitude limit |
| `unexpected <token>.` | An operand or statement boundary where it cannot appear; `<token>` is `number '12'`, `identifier 'x'`, `'+'`, `end of statement` or `end of input` |
| `expected ')' but found <token>.` | An unclosed parenthesis |
| `undefined variable 'x'.` | Reading a variable before assignment |
| `division by zero.` | `/`, `%` or a negative power with a zero divisor |
| `exponent must be an integer.` | A fractional exponent |
| `exponent is too large (limit 1000).` | An exponent beyond the limit |
| `zero cannot be raised to a negative exponent.` | `0 ^ -n` |
| `arithmetic overflow.` | A result outside ±10^12 |

### JSON output

`--json` prints an object with `results` (the formatted values as strings, in statement order)
and `variables` (name to formatted value, names sorted in code point order). An empty array or
object stays on one line:

```json
{
  "results": [
    "3"
  ],
  "variables": {
    "x": "1.5"
  }
}
```

## Project layout

```
day-006-expression-evaluator/
├── exprcalc/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m exprcalc
│   ├── errors.py       UsageError / InputError / ExpressionError with line and column
│   ├── numbers.py      scaled-integer arithmetic, rounding, powers, formatting
│   ├── tokenizer.py    the token grammar and positions in code points
│   ├── parser.py       precedence-climbing parser and the syntax tree nodes
│   ├── evaluator.py    walks the tree, holds variables, reports runtime errors
│   ├── report.py       text and JSON renderers, JSON string quoting
│   ├── reader.py       reading bytes, strict UTF-8 decoding, one BOM dropped
│   └── cli.py          argument parsing, exit statuses, messages
├── samples/sample.expr a small invoice with variables and powers
├── tests/              test_numbers, test_tokenizer, test_parser, test_evaluator,
│                       test_report, test_cli
└── README.md
```

The split follows the questions a reader asks: *what is a number* (`numbers`), *what is a
token* (`tokenizer`), *what is a statement* (`parser`), *what does it compute* (`evaluator`),
*how is it printed* (`report`), *where does the text come from* (`reader`), *how is it called*
(`cli`). The parser never evaluates: syntax errors anywhere in the program are found first.

## Design notes

**Exact numbers, not floats.** A value is stored as an integer in units of 10⁻⁶, so `0.1 + 0.2`
is `300000` units — printed `0.3` — in every language. Python's `int` is unbounded, so the
Python version checks the range after each operation; the Java version does its intermediates
in `BigInteger` and the C version in a 128-bit integer, both with the same ±10^18-unit limit.
Multiplication of two scaled values computes `round(a × b / 10^6)` and division computes
`round(a × 10^6 / b)`, each rounded half away from zero with integer quotient and remainder —
no floating point is involved anywhere.

**Recursive descent written as precedence climbing.** Each precedence level is a small loop
(`parse_additive`, `parse_multiplicative`) or a recursive rule (`parse_unary`, `parse_power`).
Power binds tighter than a leading minus because `unary` recurses into `power`, and is
right-associative because the right side of `^` is another `unary` (which leads back to
`power`). That is also why `2 ^ -1` parses: the exponent is a unary expression.

**Parse the whole program first, then evaluate.** Building a tree before running it means a
syntax error on line 3 is reported even when line 1 divides by zero, and the run either prints
all results or none — no partial output before an error.

**Positions follow the text editor.** The tokenizer advances over code points, counts `\r\n`
as one line break, and stores a `(line, column)` on every token. Evaluation errors attach the
position of the operator or the identifier that failed, so the same input gives the same
message in all three languages.

**Strictness where it removes ambiguity.** A newline always ends a statement (even inside
parentheses), numbers have no exponent syntax, identifiers are ASCII only, and `^` requires a
whole-number exponent. Every one of those choices has a single reading in all three
implementations.

**One parser for the command line too.** The argument parser is hand-written rather than
`argparse`/`getopt`: three implementations of a specification should accept the same arguments
and print the same usage and error messages byte for byte.

## Running

```bash
cd python/day-006-expression-evaluator
python3 -m exprcalc samples/sample.expr             # a small invoice
python3 -m exprcalc --json samples/sample.expr      # results and variables as JSON
python3 -m exprcalc -e "1 + 2 * 3"                  # one expression
python3 -m exprcalc -e "x = 2" -e "x ^ 10"          # several --eval, in order
printf '2 ^ 10\n1 / 3\n' | python3 -m exprcalc      # standard input
python3 -m exprcalc -e "1 / 0"                      # an error, exit status 3
python3 -m exprcalc --help
python3 -m unittest -v                              # tests
```

## Example output

```
$ python3 -m exprcalc samples/sample.expr
45
48.6
4.05
1024
-4
27
1
0.333333

$ python3 -m exprcalc --json samples/sample.expr
{
  "results": [
    "45",
    "48.6",
    "4.05",
    "1024",
    "-4",
    "27",
    "1",
    "0.333333"
  ],
  "variables": {
    "discount": "0.1",
    "price": "12.5",
    "quantity": "4",
    "subtotal": "50",
    "tax": "0.08",
    "total": "48.6"
  }
}

$ python3 -m exprcalc -e "x = 1.5; x * 2; y = 2 ^ -1; y + x"
3
2

$ python3 -m exprcalc -e "1 / 0"
Error: <expr>: line 1, column 3: division by zero.

$ python3 -m exprcalc -e "1 + * 2"
Error: <expr>: line 1, column 5: unexpected '*'.

$ python3 -m exprcalc -e "4 ^ 0.5"
Error: <expr>: line 1, column 3: exponent must be an integer.
```

## Tests

136 `unittest` tests: formatting and rounding, every arithmetic operation and its overflow,
powers including negative and rejected exponents, every token and tokenizer error with its
position, the grammar and precedence shapes, syntax errors, evaluation and runtime errors,
exact bytes of the text and JSON reports, and the CLI with `--eval`, temporary files, standard
input, UTF-8 errors and exit statuses.

```
$ python3 -m unittest
Ran 136 tests in 0.006s

OK
```
