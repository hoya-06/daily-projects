# Day 020 — Sudoku backtracking solver (Python)

A command-line runner for a **standard 9 x 9 Sudoku solver built from scratch**. The grid is
divided into nine **3 x 3 boxes** (`box = (row // 3) * 3 + col // 3`) and holds digits
`1..9`, with `0` or `.` for an empty cell. An **iterative backtracking search with an
explicit stack** (one frame per empty cell, no recursion anywhere) fills the empty cells in
**row-major order** `(0,0) .. (8,8)`, trying candidate digits `1..9` in strictly ascending
order. Constraints are three plain boolean tables — `rowUsed[row][digit]`,
`colUsed[col][digit]` and `boxUsed[box][digit]` — checked in the deterministic
short-circuit order **row → column → box**. The first solution found is therefore the
**lexicographically smallest row-major 81-digit string**, and every counter of the search is
deterministic and instrumented.

Because the search order, the constraint-check order, the output format and the counter
rules are fully specified, the Python, Java and C implementations produce **byte-identical**
stdout, stderr, statistics, JSON and error messages. The three versions agree on **327
cross-language cases** checked with `cmp` (stdout, stderr and exit status), and the C binary
is clean under UBSan (`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.

This is the Python implementation of Day 020. It continues the Week 3 backtracking /
constraint-solving arc from Day 019 (`day-019-nqueens-backtracking`).

## Features

- **Givens**: `set ROW COL VALUE` sets a digit `1..9` at a 0-based cell; `unset ROW COL`
  removes it; `puzzle STR` loads a complete 81-character puzzle string (digits `1-9`, `0` or
  `.` for empty) in one command; `clear` empties the board. All board changes reset
  `lastSolution` and keep the cumulative counters.
- **Duplicate and conflict rules**: `set` on a cell that already holds a given is rejected
  with `a given is already set at (R, C).` (use `unset` first — even the same digit is
  rejected). A digit that conflicts in its row, column or box is rejected naming the **first
  conflicting given in row-major order**:
  `given at (R, C) conflicts with given at (R2, C2).` The same message is used when
  `puzzle STR` finds conflicting givens; a failed `puzzle` leaves the previous board
  untouched.
- **`candidates ROW COL`**: prints the valid candidate digits for a cell in ascending order
  as `[1, 2, 4]` (or `[]` when no digit fits). A cell that already holds a given `V` reports
  `[V]`, because the given is the only digit that can stand there. The command is read-only
  and leaves every counter unchanged.
- **`solve`**: finds the lexicographically first solution with the iterative explicit-stack
  search and prints the 9 x 9 grid with 3 x 3 box separators (13 lines), or `no solution.`
  cleanly when the givens cannot be completed. A completed, conflict-free board is reported
  as its own single solution with zero search counters.
- **`count [LIMIT]`**: counts solutions up to `LIMIT` (default `1000`, parse-validated
  `1..10000`). A search that reaches `LIMIT` stops immediately and prints `N (capped)`; a
  search that finishes the whole tree below `LIMIT` prints `N (exact)`. Reaching exactly
  `LIMIT` counts as capped because the search stopped there without exhausting the tree.
- **`dump`**: a read-only view of `givens: N`, `empty: M` and the boxed board with `.` for
  empty cells.
- **`--stats` and `--json`**: the same eleven fields, keys padded to 20 columns followed by
  two spaces, or a pretty-printed deterministic JSON object (`lastSolution` is a string or
  `null`).

## The specification

**Script grammar** (spaces and tabs separate tokens; a line whose first non-blank character
is `#` is a comment; blank lines are skipped):

```
set ROW COL VALUE
unset ROW COL
puzzle STR
candidates ROW COL
solve
count [LIMIT]
dump
clear
```

`count` takes zero or one token; an extra token is reported as `unexpected argument 'X'.`
at its code-point column. Every number is validated at parse time, at its token column, and
must be decimal digits only (no sign, no `+`, no decimal point; leading zeros are allowed):

| Token | Range | Messages |
|-------|-------|----------|
| `ROW` | `0..8` | `invalid row 'X': expected a non-negative integer.` / `exceeds 8.` |
| `COL` | `0..8` | `invalid column 'X': expected a non-negative integer.` / `exceeds 8.` |
| `VALUE` | `1..9` | `invalid value 'X': expected a non-negative integer.` / `exceeds 9.` / `must be at least 1.` |
| `LIMIT` | `1..10000` (default `1000`) | `invalid limit 'X': expected a non-negative integer.` / `exceeds 10000.` / `must be at least 1.` |

`puzzle STR` takes one token — no quote or escape processing: the token's code points are
the puzzle. It must be exactly **81 characters** of `1`-`9` and `0` or `.` for an empty
cell. Length and characters are validated at parse time, at the token column; conflicts
between givens are validated when the command runs:

| Problem | Message |
|---------|---------|
| wrong length | `invalid puzzle: expected 81 characters, got N.` |
| other character | `invalid puzzle: unexpected character 'C' at position P.` (P is 1-based, in code points) |
| conflicting givens | `given at (R, C) conflicts with given at (R2, C2).` (the later cell vs the first earlier conflicting cell in row-major order) |

**Reading a script**: strict UTF-8 (`InputError` at the first bad byte sequence with its
byte offset; one leading U+FEFF BOM is dropped, a second BOM is kept); lines end at LF,
CRLF or a bare CR; a trailing terminator does not start an extra empty line. Columns are
1-based and counted in **code points**, not bytes.

**The whole script is parsed before any operation runs**, so a syntax error anywhere wins
over an earlier runtime failure, and a failed run prints **no partial stdout**: the engine
collects output lines and only writes them when every operation succeeds.

**Output formats**:

- `solve` (success): the 13-line boxed grid —

  ```
  +-------+-------+-------+
  | 5 3 4 | 6 7 8 | 9 1 2 |
  | 6 7 2 | 1 9 5 | 3 4 8 |
  | 1 9 8 | 3 4 2 | 5 6 7 |
  +-------+-------+-------+
  | 8 5 9 | 7 6 1 | 4 2 3 |
  | 4 2 6 | 8 5 3 | 7 9 1 |
  | 7 1 3 | 9 2 4 | 8 5 6 |
  +-------+-------+-------+
  | 9 6 1 | 5 3 7 | 2 8 4 |
  | 2 8 7 | 4 1 9 | 6 3 5 |
  | 3 4 5 | 2 8 6 | 1 7 9 |
  +-------+-------+-------+
  ```

  or `no solution.`
- `count`: `N (exact)` or `N (capped)`.
- `candidates`: `[1, 2, 4]`, `[5]` or `[]`.
- `dump`:

  ```
  givens: 30
  empty: 51
  board:
  +-------+-------+-------+
  | 5 3 . | . 7 . | . . . |
  ...
  +-------+-------+-------+
  ```

**Search and counters** — the exact deterministic rules shared by all three languages:

- The empty cells are collected in row-major order (`cells[0] .. cells[m-1]`); each empty
  cell is a stack frame with `nextDigit[cell]` (the next candidate digit, starting at `1`)
  and `placed[cell]`. When a frame runs past `9`, it resets to `1`, steps back to the
  previous frame, undoes that frame's placed digit, and counts one `backtracks`.
- `nodesVisited` — one per candidate digit examined, whether rejected or accepted.
- `placements` — one per candidate that passed all three constraint checks and was placed.
- `backtracks` — one per step back from an exhausted empty cell to the previous empty cell.
  Exhausting the first empty cell (root exhaustion) is **not** counted, and the undo done
  right after recording a solution is **not** a step back. Therefore a `solve` whose first
  solution needs no dead end reports `0` backtracks.
- `constraintChecks` — one per boolean-table lookup: the **row** check is always counted,
  the **column** check only when the row was free, and the **box** check only when both
  earlier checks passed. Hence `nodesVisited <= constraintChecks <= 3 * nodesVisited`.
- `solutionsFound` — one per complete solution reached: `solve` stops at the first one,
  `count` stops at its `LIMIT`.

**Report fields**:

| Field | Meaning |
|-------|---------|
| `operations` | Commands executed successfully (every command, including `dump`, `clear`, `set`, `unset`, `candidates`) |
| `solves` | Completed `solve` commands (including one that printed `no solution.`) |
| `counts` | Completed `count` commands |
| `nodesVisited` | Cumulative candidate digits examined |
| `placements` | Cumulative successful placements |
| `backtracks` | Cumulative step-backs to the previous empty cell |
| `constraintChecks` | Cumulative boolean-table lookups (row → column → box) |
| `solutionsFound` | Cumulative complete solutions reached |
| `givenCount` | Number of currently set givens |
| `emptyCells` | `81 - givenCount` |
| `lastSolution` | Compact 81-digit string of the last solution printed by `solve`; `-` / `null` before any solve, after a `solve` with no solution, after any board change (`set`, `unset`, `puzzle`, `clear`) |

`operations` counts a command only when it succeeds; a failed run prints no output at all
and increments no further counter. `candidates` and `dump` are read-only: they never change
`nodesVisited`, `placements`, `backtracks`, `constraintChecks` or `solutionsFound`.

### Errors

| Message | Meaning |
|---------|---------|
| `unknown command 'X'.` | A line starts with an unknown command |
| `set requires 3 arguments.` / `unset requires 2 arguments.` / `puzzle requires an argument.` / `candidates requires 2 arguments.` | Too few tokens; reported at the column just past the command |
| `unexpected argument 'X'.` | Extra token; reported at that token's column |
| `invalid row/column/value/limit 'X': ...` | Number validation at the token column |
| `invalid puzzle: expected 81 characters, got N.` | Puzzle length at the token column |
| `invalid puzzle: unexpected character 'C' at position P.` | Puzzle character at the token column |
| `a given is already set at (R, C).` | `set` on a cell that already holds a given |
| `given at (R, C) conflicts with given at (R2, C2).` | `set` / `puzzle` conflict naming the first conflicting given in row-major order |
| `no given at (R, C).` | `unset` on an empty cell |

Script errors are printed as `Error: NAME: line N, column M: message` (where `NAME` is the
file path, or `<stdin>`), exit status `2`. Unreadable files and invalid UTF-8 print
`Error: ...` and exit with status `3`, e.g.
`Error: 'NAME' is not valid UTF-8 (byte offset N).` and
`Error: cannot read 'PATH': No such file or directory`.

**Exit status**: `0` success, `2` usage error or script error (syntax or runtime), `3`
unreadable script or invalid UTF-8.

## Example

```
$ cat samples/sample.sd
# Day 020 — Sudoku backtracking sample script
puzzle 530070000600195000098000060800060003400803001700020006060000280000419005000080079
candidates 0 2
candidates 0 0
solve
count
count 1
dump
unset 8 4
candidates 8 4
clear
set 0 0 5
set 0 1 3
set 0 2 4
set 0 5 7
dump
```

```
$ python3 -m sudokuops samples/sample.sd
[1, 2, 4]
[5]
+-------+-------+-------+
| 5 3 4 | 6 7 8 | 9 1 2 |
...
+-------+-------+-------+
1 (exact)
1 (capped)
givens: 30
empty: 51
board:
+-------+-------+-------+
| 5 3 . | . 7 . | . . . |
...
[3, 5, 8]
givens: 4
empty: 77
board:
+-------+-------+-------+
| 5 3 4 | . . 7 | . . . |
...
```

```
$ python3 -m sudokuops --stats samples/sample.sd
operations            15
solves                1
counts                2
nodesVisited          116983
placements            13047
backtracks            12944
constraintChecks      170283
solutionsFound        3
givenCount            4
emptyCells            77
lastSolution          -
```

```
$ python3 -m sudokuops --json samples/sample.sd
{
  "operations": 15,
  "solves": 1,
  "counts": 2,
  "nodesVisited": 116983,
  "placements": 13047,
  "backtracks": 12944,
  "constraintChecks": 170283,
  "solutionsFound": 3,
  "givenCount": 4,
  "emptyCells": 77,
  "lastSolution": null
}
```

```
$ printf 'puzzle 009748000700000000020109000007000240064010590098000300000803020000000006000275900\nsolve\n' | python3 -m sudokuops
+-------+-------+-------+
| 5 1 9 | 7 4 8 | 6 3 2 |
| 7 8 3 | 6 5 2 | 4 1 9 |
| 4 2 6 | 1 3 9 | 8 7 5 |
+-------+-------+-------+
| 3 5 7 | 9 8 6 | 2 4 1 |
| 2 6 4 | 3 1 7 | 5 9 8 |
| 1 9 8 | 5 2 4 | 3 6 7 |
+-------+-------+-------+
| 9 7 5 | 8 6 3 | 1 2 4 |
| 8 3 2 | 4 9 1 | 7 5 6 |
| 6 4 1 | 2 7 5 | 9 8 3 |
+-------+-------+-------+
```

## Project layout

```
python/day-020-sudoku-backtracking/
├── README.md
├── samples/
│   └── sample.sd
├── sudokuops/
│   ├── __init__.py     package docstring and exports
│   ├── __main__.py     python3 -m sudokuops entry point
│   ├── cli.py          hand-written argument parser, exit statuses
│   ├── engine.py       executes parsed operations, collects output and fields
│   ├── errors.py       UsageError, InputError, ScriptError, SolverError
│   ├── report.py       --stats and --json renderers
│   ├── script.py       strict UTF-8 reading, line splitting, parsing
│   └── solver.py       Sudoku state, givens, candidates, iterative search, counters
└── tests/
    ├── test_cli.py     arguments, runs, exit statuses, UTF-8 errors
    ├── test_engine.py  scripts, outputs, runtime errors
    ├── test_report.py  --stats and --json layout
    ├── test_script.py  decoding, line splitting, every syntax error position
    └── test_solver.py  givens, candidates, solve/count, counters, recursive reference
```

The solver uses only the Python standard library and needs Python 3.9 or newer.

## Design notes

- **`solver.py`** keeps the 81 givens in a flat list (`0` = empty) and three cumulative
  counter sets. `set_cell` scans the givens in row-major order for the first conflict;
  `load_puzzle` scans the incoming 81 cells row-major and, on a conflict, reports the later
  cell against the first earlier conflicting cell — the board is only replaced after the
  whole puzzle validates, so a failed `puzzle` is atomic.
- **The search** is `Sudoku._search(limit, collect)`. It builds the three boolean tables from
  the givens, collects empty cells in row-major order, and walks a stack of frames with an
  explicit index `cell` (never recursion). When a full solution is recorded, the last
  digit is undone and the same frame continues with its next digit; reaching `limit` sets
  `capped = true` and stops without counting a backtrack. A completed board (zero empty
  cells) short-circuits to its own single solution with zero search work.
- **`engine.py`** runs operations in order on a fresh solver. A `SolverError` becomes a
  `ScriptError` at the operation's line and column; output accumulated so far is dropped
  because the CLI only writes `result.output` after `execute` returns.
- **`script.py`** decodes with Python's strict UTF-8 decoder (reporting `exc.start` as the
  byte offset), drops one leading `\ufeff`, splits on LF/CRLF/CR manually, and computes all
  columns as 1-based code-point positions (`str` indexing is per code point).
- **`candidates`** looks at the row, the column and the 3 x 3 box of the cell in the current
  givens only; it is a pure query and touches no counter.

## Testing

```
cd python/day-020-sudoku-backtracking
python3 -m unittest -v
```

**119 unittest tests** cover the constants and helpers, givens and conflicts, candidates,
solve/count outputs and exact counters, the `lastSolution` lifecycle, every script and
runtime error with its line, column and message, BOM/CRLF/bare CR, invalid UTF-8, both
reports, and the CLI (arguments, stdin, files, missing files, directories, exit statuses).

`tests/test_solver.py` also contains an **independent recursive reference solver** (a
different implementation with the same deterministic counter rules). It is compared against
the iterative explicit-stack solver on the four fixed puzzles (easy, hard1, unsatisfiable,
two-solution), an almost-complete board, the empty grid, and **60 randomized puzzles**
derived from random valid grids, in both `solve` and `count` modes. Every solution found is
verified independently (rows, columns, boxes and given preservation).

## Cross-language parity

The Java (`java/day-020-sudoku-backtracking`) and C (`c/day-020-sudoku-backtracking`)
versions implement the same specification. A comparison script runs all three on **327
cases** — sample/CLI/usage, blank and comment lines, BOM/CRLF/bare CR/missing newline, easy
and hard puzzles (hard2 solves in 445,778 nodes), multi-solution and unsatisfiable puzzles,
the empty grid with count caps, `set`/`unset`/`puzzle`/`candidates`/`dump`/`clear`, every
syntax, runtime, CLI, UTF-8 and IO error with positions, NUL and control bytes, invalid
UTF-8 at several offsets, special file names, standard input, and generated stress scripts
— and compares stdout, stderr and exit status byte for byte with `cmp`. All 327 are
identical, and the C binary (compiled with
`-std=c11 -Wall -Wextra -Wpedantic -fsanitize=undefined -fno-sanitize-recover=all`) is
clean under UBSan on every case. `javac -encoding UTF-8 -Xlint:all` and the C build are
warning-free.
