# Day 019 — N-Queens backtracking solver (Java)

A command-line runner for an **N-Queens solver built from scratch**. The board is `N x N`
(`1 <= N <= 16`, default `8`); an **iterative backtracking search with an explicit stack**
(one frame per row, no recursion) places queens row by row `0..N-1`, trying candidate
columns in strictly ascending order. Constraints are three plain boolean arrays — the
column, the `row + col` diagonal and the `row - col + N - 1` diagonal — checked in that
order and stopping at the first conflict. Rows can carry **fixed (pre-placed) queens**
(`place ROW COL`), so partial boards can be solved too, and every counter of the search is
deterministic and instrumented.

Because the search order, the constraint-check order and the counter rules are fully
specified, Python, Java and C produce byte-identical output, counters, statistics, JSON and
error messages. The three implementations agree on **339 cross-language cases** checked with
`cmp` (stdout, stderr and exit status), and the C binary is also clean under UBSan on every
case.

This is the Java implementation of Day 019. No external dependencies: the test suite is a
small dependency-free harness (`NQueensOpsTest`) instead of JUnit, so a bare JDK is enough.

## Features

- **N-Queens with `1 <= N <= 16`**: `size N` sets the board, clears fixed queens and the
  last result; the default before any `size` is `8`.
- **Iterative, explicit-stack backtracking**: one stack slot per row (`nextCandidate[row]`
  holds the next candidate index for that row), so no recursion is ever used. For each row
  the candidate columns are `0..N-1` in ascending order, or the single fixed column when
  the row holds a fixed queen. Depth-first in that order means the first solution found is
  the **lexicographically smallest column vector** `[c0, c1, ..., cN-1]`.
- **Plain boolean constraint arrays**: `colUsed[col]`, `diagSum[row + col]` and
  `diagDiff[row - col + N - 1]` (size `2N - 1`), checked column first, then the sum
  diagonal, then the difference diagonal.
- **Fixed queens**: `place ROW COL` fixes a queen (0-based indices `0..N-1`), rejecting a
  duplicate, an out-of-board position or any conflict (same row, column or diagonal —
  reported against the conflicting fixed queen with the smallest row). `remove ROW COL`
  removes a fixed queen. Any board change resets `lastSolution`.
- **`solve`**: prints the lexicographically first solution respecting fixed queens as a
  coordinate list `[1, 3, 0, 2]` followed by the board (`. Q . .` rows), or `no solution.`
  cleanly when unsatisfiable (`N = 2`, `N = 3`, or an impossible partial board).
- **`count`**: counts every valid solution respecting fixed queens (OEIS A000170:
  `1, 0, 0, 2, 10, 4, 40, 92, 352, 724, 2680, 14200, 73712` for `N = 1..13`). Capped at
  `N <= 13`: above that it fails cleanly with `board size 14 exceeds the count limit of 13.`
- **`list [LIMIT]`**: lists up to `LIMIT` solutions (default `10`, `1..1000`) in
  lexicographic order, one `[c0, c1, ...]` line each; zero solutions prints nothing. The
  search stops as soon as `LIMIT` solutions have been found.
- **`dump`**: a read-only view of the size, the fixed queens sorted by row and the current
  board (`Q` for a fixed queen, `.` otherwise).
- **`clear`**: back to the default `8 x 8` board with no fixed queens and no last
  solution; the cumulative counters stay.
- **`--stats` and `--json`**: the same twelve fields, keys padded to 20 columns followed by
  two spaces, or a pretty-printed deterministic JSON object (`lastSolution` is an array or
  `null`).

## The specification

**Script grammar** (spaces and tabs separate tokens; a line whose first non-blank character
is `#` is a comment; blank lines are skipped):

```
size N
place ROW COL
remove ROW COL
solve
count
list [LIMIT]
dump
clear
```

`list` takes zero or one token; an extra token is reported as `unexpected argument 'X'.`
at its code-point column. Every number is validated at parse time, at its token column,
and must be decimal digits only (no sign, no `+`, no decimal point; leading zeros are
allowed):

| Token | Range | Messages |
|-------|-------|----------|
| `size N` | `1..16` | `invalid size 'X': expected a non-negative integer.` / `exceeds 16.` / `must be at least 1.` |
| `ROW`, `COL` | `0..15` at parse time, then `0..N-1` at run time | `invalid row 'X': ...` / `invalid column 'X': ...`; runtime: `position (R, C) is outside the N x N board.` |
| `LIMIT` | `1..1000` (default `10`) | `invalid limit 'X': expected a non-negative integer.` / `exceeds 1000.` / `must be at least 1.` |

**Search and counters** — the exact deterministic rules shared by all three languages:

- `nodesVisited` — one per candidate placement examined: every `(row, col)` trial, whether
  rejected or accepted. Rows with a fixed queen have one candidate and count one node.
- `placements` — one per candidate that passed all three constraint checks and was placed.
- `backtracks` — one per time a row ran out of candidates and the search stepped back to the
  previous row. Exhausting the root row is not counted, and the undo performed right after
  recording a solution is not a step back, so `solve` on a board whose first solution needs
  no dead end reports `0` backtracks.
- `constraintChecks` — one per boolean-array lookup: the column check is always counted,
  the diagonal-sum check only when the column was free, and the diagonal-difference check
  only when both earlier checks passed. Hence `nodesVisited <= constraintChecks <= 3 * nodesVisited`.
- `solutionsFound` — one per complete solution reached: `solve` stops at the first one,
  `list` stops at its limit, `count` explores the whole tree.

**Report fields**:

| Field | Meaning |
|-------|---------|
| `operations` | Commands executed successfully (every command, including `dump`, `clear`, `size`, `place`, `remove`) |
| `solves` | Completed `solve` commands (including one that printed `no solution.`) |
| `counts` | Completed `count` commands |
| `lists` | Completed `list` commands |
| `nodesVisited` | Cumulative candidate placements examined |
| `placements` | Cumulative successful placements |
| `backtracks` | Cumulative step-backs to the previous row |
| `constraintChecks` | Cumulative boolean-array lookups |
| `solutionsFound` | Cumulative complete solutions reached |
| `boardSize` | Current board size `N` |
| `fixedQueens` | Number of currently fixed queens |
| `lastSolution` | Column vector printed by the last `solve`; `-` / `null` before any solve, after a `solve` with no solution, after any board change or after `clear` |

`operations` counts a command only when it succeeds; a failed run prints no output at all
and increments no further counter.

### Errors

| Message | Meaning |
|---------|---------|
| `unknown command 'X'.` | A line starts with an unknown command |
| `size requires an argument.` | `size` without `N` |
| `place requires 2 arguments.` / `remove requires 2 arguments.` | Too few tokens |
| `unexpected argument 'X'.` | More tokens than the command accepts |
| `invalid size 'X': expected a non-negative integer.` | Size has a sign, decimal point, letter or other non-digit |
| `invalid size 'X': exceeds 16.` | Size above 16 |
| `invalid size 'X': must be at least 1.` | Size 0 |
| `invalid row 'X': ...` / `invalid column 'X': ...` | Row/column token not a number `0..15` |
| `invalid limit 'X': ...` | Limit token not a number `1..1000` |
| `position (R, C) is outside the N x N board.` | Runtime: `place` / `remove` beyond the current board |
| `a queen is already fixed at (R, C).` | Runtime: `place` on an already fixed position |
| `queen at (R, C) conflicts with fixed queen at (R2, C2).` | Runtime: `place` conflicts; the first conflicting queen in row order is named |
| `no fixed queen at (R, C).` | Runtime: `remove` where nothing is fixed |
| `board size N exceeds the count limit of 13.` | Runtime: `count` on a board larger than 13 |
| `'name' is not valid UTF-8 (byte offset N).` | Input is not strict UTF-8; offset in bytes from the start |
| `cannot read 'path': reason` | The script file is missing or unreadable (exit status 3) |
| `unknown option 'X'.` | Command-line usage error |

Script errors print `Error: NAME: line N, column M: message` where line is 1-based and the
column is 1-based counted in Unicode code points, and exit with status 2. Input errors exit
with status 3. Usage errors print `Try 'nqueensops --help' for more information.` and exit
with status 2. The whole script is parsed before anything runs, so a syntax error anywhere
wins over an earlier runtime failure.

## Project layout

```
day-019-nqueens-backtracking/
├── src/
│   ├── Main.java             entry point (UTF-8 stdout/stderr)
│   ├── Cli.java              hand-written argument parser, exit statuses, messages
│   ├── SourceReader.java     strict UTF-8 decoding, BOM, line splitting
│   ├── ScriptParser.java     tokens, code-point columns, number validation
│   ├── Op.java               one parsed operation (kind, line, column, number, row, col)
│   ├── NQueens.java          board state, fixed queens, iterative search, counters
│   ├── Engine.java           executing operations, collecting outputs and statistics
│   ├── RunResult.java        everything a finished run reports
│   ├── Report.java           stats and JSON renderers
│   ├── NQueensException.java solver failure
│   ├── InputException.java   unreadable input or invalid UTF-8 (exit 3)
│   ├── ScriptException.java  syntax/runtime error with line and column (exit 2)
│   └── NQueensOpsTest.java   dependency-free test harness (91 checks)
├── samples/
│   └── sample.nq            4-queens, 8-queens, fixed queens, remove, clear, unsolvable 2
├── Makefile                  make / make run / make test / make clean
├── run.sh                    compile and run in one step
└── README.md
```

## Design notes

**The search is a state machine over an explicit stack.** `NQueens.search` keeps
`nextCandidate[0..N-1]` (the next candidate for each row) and `placed[0..N-1]`. `row` is
the current depth. When a row's candidate list is exhausted the frame is reset, the search
steps back one row, increments `backtracks` (unless it was the root), and removes that
row's queen from the three boolean arrays. Descending sets `nextCandidate[row + 1] = 0`.
There is no recursion and no call per node, so the counters match Python and C exactly.

**Fixed queens need no special pre-placement.** A row with a fixed queen simply has
`candidateCount = 1` and its single candidate is the fixed column. Because `place` rejects
conflicting fixed queens up front, the fixed queens are mutually compatible, and the
ordinary constraint checks handle them exactly like any other queen — so the counter rules
stay uniform. A fixed queen that leaves no completion still produces `no solution.` after
an ordinary exhaustive search.

**Leaf handling shares the backtrack path.** On reaching the last row the solution is
recorded (copied with `clone()` when collecting) and — unless the limit was reached — the
last queen is removed and the search continues from the same row with the next candidate,
so `count` and `list` walk the whole tree in lexicographic order. Early stopping (`solve`,
`list LIMIT`) breaks out *before* the undo, so the counters reflect exactly the work done
to find the first `LIMIT` solutions.

**Bounds are split between parse time and run time.** Indices are validated as `0..15` at
parse time (the largest possible board), so a script that never fits a position is a
syntax error with a column; whether an index fits the *current* `N` depends on earlier
`size` commands and is therefore a runtime error at the command's position.

**Strict input handling matches Days 008–018.** `SourceReader` uses a `CharsetDecoder`
configured with `CodingErrorAction.REPORT`, reports the byte offset of the first bad
sequence, drops one leading U+FEFF, and splits at LF / CRLF / bare CR without inventing an
extra trailing line. Columns come from `String.codePointCount(0, offset) + 1`, so Korean and
emoji prefixes shift columns exactly as in Python and C. Both output streams are UTF-8
whatever the platform default charset is.

## Building and running

```bash
cd java/day-019-nqueens-backtracking
make                        # compile into out/ with -Xlint:all
make run                    # run samples/sample.nq
make test                   # run the harness: 91 checks
java -cp out Main --stats samples/sample.nq
java -cp out Main --json samples/sample.nq
printf 'size 4\nsolve\ncount\n' | java -cp out Main
./run.sh samples/sample.nq  # compile and run in one step
```

A JDK 17 or newer (records, switch expressions). No external dependencies.

## Example output

```
$ printf 'size 4\nsolve\ncount\nlist 2\n' | java -cp out Main
[1, 3, 0, 2]
. Q . .
. . . Q
Q . . .
. . Q .
2
[1, 3, 0, 2]
[2, 0, 3, 1]
```

```
$ java -cp out Main samples/sample.nq
[1, 3, 0, 2]
. Q . .
. . . Q
Q . . .
. . Q .
2
[1, 3, 0, 2]
[2, 0, 3, 1]
[0, 4, 7, 5, 2, 6, 1, 3]
Q . . . . . . .
. . . . Q . . .
. . . . . . . Q
. . . . . Q . .
. . Q . . . . .
. . . . . . Q .
. Q . . . . . .
. . . Q . . . .
92
...
```

```
$ java -cp out Main --stats samples/sample.nq
operations            18
solves                5
counts                3
lists                 1
nodesVisited          17269
placements            2297
backtracks            2170
constraintChecks      27291
solutionsFound        100
boardSize             2
fixedQueens           0
lastSolution          -
```

## Tests

```bash
make test    # NQueensOpsTest: 91 checks
```

`src/NQueensOpsTest.java` is a dependency-free harness (a `check(name, body)` helper and a
counter; the process exits 1 if anything fails). Its checks cover:

- formatting helpers and defaults;
- the solver: `solve`/`count`/`list` on `N = 1..16`, OEIS A000170 counts `1..12` and
  `73712` for 13, the count limit at 14, list limits, `clear` keeping counters;
- every listed solution valid, unique and in lexicographic order;
- fixed queens: placement, duplicate, the four conflict kinds, bounds, removal, the first
  conflicting queen in row order, fixed all rows, fixed unsatisfiable boards, `dump`;
- exact counter values (4 x 4 solve and count, 2 x 2, 1 x 1, 8 x 8) and determinism;
- an **independent recursive reference** with the same counter rules agreeing on all
  `N = 1..8` across four modes and on 60 pseudo-random fixed boards;
- strict UTF-8 decoding, BOM, line splitting, all parser messages and code-point columns;
- engine outputs, runtime error positions, syntax-beats-runtime;
- report padding/layout and JSON shape; CLI usage, stdin, `--stats`/`--json`, BOM + CRLF,
  missing files, directories, invalid UTF-8.
