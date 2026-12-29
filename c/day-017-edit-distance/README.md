# Day 017 — Levenshtein edit distance and sequence alignment solver (C)

A command-line runner for **weighted Levenshtein edit distance and sequence alignment**
solved by a **full bottom-up 2-D dynamic programming table built from scratch**. Sequences
A (source) and B (target) are **sequences of Unicode code points**; every `distance`,
`align`, `ops` or `table` command builds the whole table `dp[i][j]` for `0 <= i <= m` and
`0 <= j <= n` explicitly in memory — rows from `0` to `m`, columns from `0` to `n`, no
recursion and no memoization — with a **cell cap** against runaway memory and a
deterministic backtrack that reconstructs the alignment and the full edit script. No
external dependencies, and no library diff/alignment/edit-distance function anywhere.

Sequences are decoded from UTF-8 into `uint32_t` code-point arrays, so a Hangul syllable,
an emoji (four UTF-8 bytes, one code point) or U+E000 is exactly one element — and an
embedded NUL byte is a distinct code point thanks to explicit slice lengths. Ties always
resolve the same way: at every cell the backtrack tries the **diagonal** move first (keep
when the code points are equal, replace otherwise), then **delete** from the source, then
**insert** into the target. Every answer, counter and report comes out byte-identical in
Python, Java and C.

A small operation script drives it — `setA [STR]`, `setB [STR]`, `clearA`, `clearB`,
`costs INS DEL SUB`, `distance`, `align`, `ops`, `table`, `dump`, `clear` — with `--stats`,
`--json` and exit statuses `0` / `2` / `3`. Costs are non-negative integers from `0` to
`1000000000`, validated by the parser before the script runs. Inputs are strict UTF-8 (one
leading BOM ignored, invalid bytes reported with their byte offset), LF, CRLF and bare CR
all end a line, columns are counted in code points, and the whole script is parsed before
anything runs.

The three implementations print byte-identical output; that equality is checked with `cmp`
over **427 cases** covering output, stats and JSON, empty and identical sequences, weighted
and zero and maximum costs, tie-breaks in every direction, the cell cap and printed table
limit with their exact boundaries, `clear` and churn, stress scripts, Korean, emoji, U+E000
and NUL code points, BOM and line endings, every syntax and runtime error with its position,
invalid UTF-8, standard input and the CLI. The C binary is also run under UBSan on every
case.

This is the C implementation of Day 017.

## Features

- **Code-point sequences from scratch**: `ed_solver` keeps A and B as growable `uint32_t`
  arrays decoded from the token's UTF-8 bytes; lengths, equality checks, row labels and
  script output all work in code points.
- **`setA [STR]` / `setB [STR]`**: a token's code points, verbatim — no quote processing and
  no escape processing. Omitting the token (`setA`) or using `clearA` / `clearB` sets that
  sequence to the empty sequence. Because spaces and tabs separate tokens, a sequence cannot
  contain an ASCII space or tab.
- **`costs INS DEL SUB`**: three non-negative decimal integers of at most `1000000000`
  (leading zeros allowed), default `1 1 1`. Each token is validated at parse time at its
  own code-point column.
- **Full 2-D DP table**: every DP command allocates one flat `int64_t[(m+1)*(n+1)]` block
  (row-major `i * (n+1) + j`) and fills it bottom-up:

  ```
  dp[0][0] = 0
  dp[i][0] = i * DEL
  dp[0][j] = j * INS
  dp[i][j] = min(dp[i-1][j-1] + (0 if A[i-1] == B[j-1] else SUB),
                 dp[i-1][j]   + DEL,
                 dp[i][j-1]   + INS)
  ```

  There is no recursion and no memoization; the table is an explicit array in memory.
- **Cell cap**: a table needing more than **4,000,000 cells** (`(m+1) * (n+1)`) stops the run
  before allocating with
  `DP table needs R x C = N cells, exceeding the 4000000-cell limit.` Because a cost is at
  most `1000000000`, every distance fits in a signed 64-bit integer (at most about
  `4 * 10^15`), so no checked addition is needed.
- **Deterministic tie-break and reconstruction**: backtracking from `(m, n)` to `(0, 0)`
  takes **diagonal** (keep/replace) first if
  `dp[i][j] == dp[i-1][j-1] + (0 or SUB)`, otherwise **delete** if
  `dp[i][j] == dp[i-1][j] + DEL`, otherwise **insert** (`dp[i][j] == dp[i][j-1] + INS`).
  Steps are pushed into a growable `ed_steps` array and reversed into forward order, one
  per alignment column.
- **`distance`**: prints the optimal distance (`3`, `0`, ...) — one line.
- **`align`**: prints three aligned rows joined by single spaces, with `-` for a gap:

  ```
  source: k i t t e n -
  symbol: * | | | * | >
  target: s i t t i n g
  ```

  Symbols: `|` keep, `*` replace, `<` delete (source only), `>` insert (target only).
  Both sequences empty prints `source:`, `symbol:` and `target:` with nothing after the
  colon.
- **`ops`**: the full edit script, one numbered line per alignment column (1-based
  alignment position):

  ```
  1: replace k->s
  2: keep i
  ...
  7: insert g
  ```

- **`table`**: runs the same solve (it counts as a run and updates `lastDistance`) and
  prints the compact DP table rows `0: 0 1 ...` and `i(CHAR): dp[i][0] ... dp[i][n]`,
  limited to **2000 cells**:
  `table output is limited to 2000 cells (this table needs N).` (checked after the
  4,000,000-cell cap).
- **`dump`**: a read-only view of the current state:

  ```
  A: k i t t e n
  B: s i t t i n g
  costs: 1 1 1
  ```

  Each code point is shown separated by a single space; an empty sequence prints just `A:`
  or `B:`, and `costs:` prints the three costs in INS DEL SUB order.
- **`clear`**: drops both sequences, restores the default costs `1 1 1` and resets the last
  distance, while the cumulative counters stay. `clearA` / `clearB` empty only one sequence.
- **`--stats` and `--json`**: the same eleven fields, aligned keys padded to 20 columns (two
  spaces after the key) or a deterministic pretty-printed JSON object with non-ASCII text
  left readable.

## The specification

**Script grammar** (spaces and tabs separate tokens; a line whose first non-blank character
is `#` is a comment; blank lines are skipped):

```
setA [STR]
setB [STR]
clearA
clearB
costs INS DEL SUB
distance
align
ops
table
dump
clear
```

Every command takes an exact number of arguments except `setA` / `setB`, which take zero or
one; an extra token is reported as `unexpected argument 'X'.` at its code-point column.

**Counters** (all cumulative across `clear`):

| Counter | Meaning |
|---------|---------|
| `operations` | Commands executed (every command, including `setA`, `costs`, `dump`, `clear`) |
| `runs` | Completed DP commands (`distance`, `align`, `ops`, `table` each count one) |
| `dpCells` | Sum of `(m+1) * (n+1)` over every completed run |
| `comparisons` | Total character equality tests in the fills: `m * n` per completed run (backtracking adds nothing) |
| `matches` | Total `keep` steps over all completed runs |
| `substitutions` | Total `replace` steps over all completed runs |
| `deletions` | Total `delete` steps over all completed runs |
| `insertions` | Total `insert` steps over all completed runs |
| `lastDistance` | Distance of the most recent completed run; `-` / `null` before the first run and after `clear` |
| `lenA` | Current length of A in code points |
| `lenB` | Current length of B in code points |

Every completed DP command backtracks the script, so `matches + substitutions + deletions +
insertions` equals the number of alignment columns summed over all runs, and the weighted
script cost equals `lastDistance`. A run that fails (cell cap, printed-table limit)
increments no counter and produces no output at all.

### Errors

| Message | Meaning |
|---------|---------|
| `unknown command 'X'.` | The line starts with a command that does not exist |
| `X requires N arguments.` | `costs` was given fewer than three tokens |
| `unexpected argument 'X'.` | More tokens than the command accepts (`setA a b`, `distance now`, `costs 1 2 3 4`) |
| `invalid cost 'X': expected a non-negative integer.` | A cost token holds a sign, decimal point, letter or non-ASCII digit |
| `invalid cost 'X': exceeds 1000000000.` | A cost token is larger than `1000000000` |
| `DP table needs R x C = N cells, exceeding the 4000000-cell limit.` | Runtime: `(m+1) * (n+1) > 4000000` |
| `table output is limited to 2000 cells (this table needs N).` | Runtime: `table` needs more than 2000 printed cells |
| `'name' is not valid UTF-8 (byte offset N).` | Input is not strict UTF-8; offset in bytes from the start |
| `cannot read 'path': reason` | The script file is missing or unreadable (exit status 3) |
| `unknown option 'X'.` | Command-line usage error |

Script errors print `Error: NAME: line N, column M: message` where line is 1-based and the
column is 1-based counted in Unicode code points, and exit with status 2. Input errors
(unreadable file, invalid UTF-8) exit with status 3. Usage errors print
`Try 'editops --help' for more information.` and exit with status 2.

## Project layout

```
day-017-edit-distance/
├── editops.h           API: buffers, slices, sources, ops, ed_solver, ed_result, renderers
├── editops.c           implementation: buffer/UTF-8/slices, strict UTF-8, source
│                       reading, parser, code-point solver, 2-D DP table, limits,
│                       diagonal/delete/insert backtrack, engine, reports
├── main.c              hand-written argument parser, exit statuses, messages
├── test_editops.c      637-check dependency-free test harness
├── samples/
│   └── sample.edit     kitten/sitting, weighted costs, unicode, empty sequences, clear
├── Makefile · README.md
```

The split follows the questions a reader asks: *what does the algorithm do* (`ed_solver`),
*what is a script* (`ed_source`, `ed_parse_source`), *what happens when it runs*
(`ed_execute`), *how is it printed* (`ed_render_*`), *how is it called* (`main.c`).

## Design notes

**Code points, not bytes.** `copy_code_points` counts code points in the token slice
(non-continuation bytes) and decodes each one with `ed_decode_utf8` into a `uint32_t`
array; `ed_buffer_append_code_point` encodes them back to UTF-8 on output. Because every
slice carries an explicit length, an embedded NUL byte is just code point U+0000 — it
survives `setA a\0b`, alignment, table row labels and `dump` without truncating anything.

**The table is genuinely 2-D and bottom-up.** `build_table` checks the 4,000,000-cell cap
using a saturating `uint64_t` multiplication before calling `malloc`, allocates one block of
`int64_t` cells, fills row `0` with `j * INS`, and fills rows `1..m` keeping `row` and
`previous` offsets so the inner loop touches `dp[previous + j - 1]`, `dp[previous + j]` and
`dp[row + j - 1]`. No recursion, no memoization: the full array stays in memory so `table`
can print every cell and the backtrack can inspect its neighbours directly. A 4,000,000-cell
table is 32 MB of `int64_t` — the cap keeps that bounded and a clean error replaces a
possible out-of-memory kill.

**The cap keeps memory bounded and agreement exact.** A cost is capped at `10^9` at parse
time and a table at 4,000,000 cells, so the largest possible distance is about
`4 * 10^15`, comfortably inside a signed 64-bit integer. That is why there is no overflow
branch on the transitions: the limits themselves make overflow impossible.

**The tie-break is a fixed ladder, not a floating rule.** During backtracking the diagonal
candidate is tested first with the *same* expression the fill used
(`dp[(i-1)*cols + j-1] + (equal ? 0 : sub)`), then the delete candidate, then insert. This
matters when several optimal paths exist: `ab -> ba` with unit costs replaces twice
(diagonal) instead of deleting and inserting; `a -> aa` inserts the first `a` and then keeps
the last one; `ab -> ba` with `sub = 10, ins = del = 1` inserts the leading `b`, keeps `a`
and deletes the trailing `b`. With all costs zero, the diagonal ladder makes `ab -> a` a
delete followed by a replace. Every one of these cases is pinned by tests and by the
cross-language `cmp` matrix.

**One run = table + backtrack + counters.** `run_dp` builds the table and backtracks into an
`ed_steps` array that grows by doubling; `record_run` then adds `runs`, `dp_cells`,
`comparisons` (`m * n`), the four step counters, and stores `last_distance`. The engine
prefixes a runtime failure with `NAME: line N, column M: ` and discards `result->output`, so
a failed run prints no partial stdout. Because the whole script is parsed before
`ed_execute` runs, a syntax error anywhere wins over an earlier runtime failure.

**Memory ownership is explicit.** `ed_solver` owns its two code-point arrays and reuses their
capacity across `setA` / `setB`; `clear` resets only lengths, costs and the last result, so
the cumulative counters stay. The engine clears an `ed_buffer message` before each runtime
operation and the solver fills it without the position prefix, which the engine adds once at
the failing operation. Every failure path frees what it allocated (`ed_result_free`,
`ed_steps`, the DP table) — verified by running the whole test suite and CLI under UBSan.

**Counters count what the specification says.** `comparisons` is exactly one code-point
equality test per interior cell (`m * n`), added once per completed run; candidate
comparisons in the minimum and the backtrack's equality checks are not counted, matching
the "take-vs-skip comparisons" convention of Day 016. `operations` counts every executed
command, including state-only ones.

**Strict input handling is shared with Days 008–016.** `ed_source_from_bytes` validates
UTF-8 byte by byte (rejecting overlong forms, surrogates and > U+10FFFF) and reports the
byte offset of the first bad sequence, drops one leading BOM, and splits at LF/CRLF/bare CR
into `ed_slice` lines that point into the owned text. `column_at` counts code points (UTF-8
lead bytes) in the line prefix, so a Korean or emoji prefix shifts columns exactly as in
Python and Java. Number parsing is a generic `parse_non_negative` with a `what` label and a
limit, used for the three costs.

## Building

```bash
cd c/day-017-edit-distance
make                                    # builds ./editops
make test                               # builds and runs ./test_editops
make run                                # runs samples/sample.edit
./editops --stats samples/sample.edit
./editops --json samples/sample.edit
./editops -                             # read the script from standard input
```

A C11 compiler (`cc`, `gcc` or `clang`) and `make`. The code builds cleanly with
`-std=c11 -Wall -Wextra -Wpedantic` (zero warnings). The test suite and CLI also run cleanly
under UBSan:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O1 -g -fsanitize=undefined -fno-sanitize-recover=all \
    -o test_editops test_editops.c editops.c
./test_editops
```

## Example output

```
$ ./editops samples/sample.edit
3
source: k i t t e n -
symbol: * | | | * | >
target: s i t t i n g
1: replace k->s
2: keep i
3: keep t
4: keep t
5: replace e->i
6: keep n
7: insert g
0: 0 1 2 3 4 5 6 7
1(k): 1 1 2 3 4 5 6 7
2(i): 2 2 1 2 3 4 5 6
3(t): 3 3 2 1 2 3 4 5
4(t): 4 4 3 2 1 2 3 4
5(e): 5 5 4 3 2 2 3 4
6(n): 6 6 5 4 3 3 2 3
10
1: replace k->s
2: keep i
3: keep t
4: keep t
5: replace e->i
6: keep n
7: insert g
0: 0 2 4 6 8 10 12 14
1(k): 3 4 6 8 10 12 14 16
2(i): 6 7 4 6 8 10 12 14
3(t): 9 10 7 4 6 8 10 12
4(t): 12 13 10 7 4 6 8 10
5(e): 15 16 13 10 7 8 10 12
6(n): 18 19 16 13 10 11 8 10
3
source: 안 녕 👋
symbol: | | *
target: 안 녕 -
1: keep 안
2: keep 녕
3: replace 👋->-
A: 안 녕 👋
B: 안 녕 -
costs: 1 2 3
6
source: 안 녕 👋
symbol: < < <
target: - - -
1: delete 안
2: delete 녕
3: delete 👋
0: 0
1(안): 2
2(녕): 4
3(👋): 6
0
source:
symbol:
target:
A:
B:
costs: 1 2 3
A:
B:
costs: 1 1 1
0
```

```
$ ./editops --stats samples/sample.edit
operations            30
runs                  18
dpCells               460
comparisons           321
matches               34
substitutions         17
deletions             12
insertions            7
lastDistance          0
lenA                  0
lenB                  0
```

```
$ ./editops --json samples/sample.edit
{
  "operations": 30,
  "runs": 18,
  "dpCells": 460,
  "comparisons": 321,
  "matches": 34,
  "substitutions": 17,
  "deletions": 12,
  "insertions": 7,
  "lastDistance": 0,
  "lenA": 0,
  "lenB": 0
}
```

```
$ printf 'setA kitten\nsetB sitting\ncosts 1 2\n' | ./editops
Error: <stdin>: line 3, column 6: costs requires 3 arguments.
```

```
$ printf 'setA ab\nsetB ba\ndistance\nalign\n' | ./editops
2
source: a b
symbol: * *
target: b a
```

## Tests

```bash
make test
```

**637 checks** in `test_editops.c`, a dependency-free harness:

| Group | What it covers |
|-------|----------------|
| `helper_checks` | Buffer append helpers, UTF-8 decode widths and values, slice comparison/equality (embedded NUL), JSON quoting/escaping. |
| `distance_checks` | Classic and weighted distances, identical/empty/insert-only/delete-only, Korean, emoji, U+E000 and NUL code points, zero and maximum costs, large 64-bit distances. |
| `alignment_checks` | Exact `align`/`ops`/`table`/`dump` rows for kitten/sitting, empty, insert-only, delete-only, identical, unicode and emoji cases. |
| `tiebreak_checks` | Diagonal over delete/insert, keep+insert, keep+delete, delete before insert, zero-cost replace-over-delete, substitution equal to delete+insert, swapped pairs. |
| `state_counter_checks` | Empty `setA`/`setB`, `clearA`/`clearB`, `clear` keeping counters, `lastDistance` surviving state changes, per-run counters, failed runs adding no counters. |
| `limit_checks` | Exact 4,000,000-cell boundary run (1999 x 1999), over-by-one 1 x 4,000,001, printed-table limit message and exact 2000-cell boundary (199 x 9), cap-before-limit. |
| `randomized_checks` | **80 random instances against an independent memoized reference** with alignment reconstruction verified (`align` rebuilds B with cost equal to the distance, `ops` lines numbered and matching the columns). |
| `source_checks` | UTF-8 validation and byte offsets, BOM handling, overlong/surrogate rejection, NUL bytes, LF/CRLF/bare CR splitting. |
| `parser_checks` | Optional `setA`/`setB` arguments, `costs` parsing and limits, every syntax error message and column, comments, tabs, punctuation and NUL tokens, parse-before-run ordering. |
| `engine_checks` | Whole-script outputs and counters, `clear` via engine, `table` as a run, unicode and NUL scripts. |
| `report_checks` | Stats and JSON text byte for byte for sample, empty and large-value results, 20-column padding, `-`/`null` for an absent `lastDistance`. |
