# Day 017 — Levenshtein edit distance and sequence alignment solver (Python)

A command-line runner for **weighted Levenshtein edit distance and sequence alignment**
solved by a **full bottom-up 2-D dynamic programming table built from scratch**. Sequences
A (source) and B (target) are **sequences of Unicode code points**; every `distance`,
`align`, `ops` or `table` command builds the whole table `dp[i][j]` for `0 <= i <= m` and
`0 <= j <= n` explicitly in memory — rows from `0` to `m`, columns from `0` to `n`, no
recursion and no memoization — with a **cell cap** against runaway memory and a
deterministic backtrack that reconstructs the alignment and the full edit script. No
external dependencies, and no library diff/alignment/edit-distance function anywhere.

Because the table is deterministic, ties always resolve the same way: at every cell the
backtrack tries the **diagonal** move first (keep when the code points are equal, replace
otherwise), then **delete** from the source, then **insert** into the target. Python `str`
is already a sequence of code points, Java iterates decoded code points explicitly (so an
emoji above the BMP is one element), and C decodes UTF-8 into `uint32_t` code points (so an
embedded NUL is a distinct element). Every answer, counter and report therefore comes out
byte-identical in Python, Java and C.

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

This is the Python implementation of Day 017.

## Features

- **Code-point sequences from scratch**: A and B are plain `str` values (a Unicode
  code-point sequence in Python), so `len()` and indexing count code points, not bytes or
  UTF-16 units. Hangul syllables, emoji, U+E000 and an embedded NUL are each one element.
- **`setA [STR]` / `setB [STR]`**: a token's code points, verbatim — no quote processing and
  no escape processing. Omitting the token (`setA`) or using `clearA` / `clearB` sets that
  sequence to the empty sequence. Because spaces and tabs separate tokens, a sequence cannot
  contain an ASCII space or tab.
- **`costs INS DEL SUB`**: three non-negative decimal integers of at most `1000000000`
  (leading zeros allowed), default `1 1 1`. Each token is validated at parse time at its
  own code-point column.
- **Full 2-D DP table**: every DP command allocates `(m+1) x (n+1)` cells as nested rows and
  fills them bottom-up:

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
  Steps are reversed into forward order, one per alignment column.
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
├── editops/
│   ├── __init__.py       public API re-exports
│   ├── __main__.py       python3 -m editops entry point
│   ├── cli.py            hand-written argument parser, exit statuses, messages
│   ├── script.py         UTF-8 reading, line splitting, tokens, code-point columns,
│   │                     number validation, Op
│   ├── editdistance.py   EditDistance: sequences, costs, full 2-D DP table, caps,
│   │                     diagonal/delete/insert backtrack, align/ops/table/dump,
│   │                     counters and lastDistance
│   ├── engine.py         executing operations, collecting outputs and statistics
│   ├── report.py         stats and JSON renderers
│   └── errors.py         UsageError, InputError, ScriptError, EditError
├── samples/
│   └── sample.edit       kitten/sitting, weighted costs, unicode, empty sequences, clear
├── tests/
│   ├── test_script.py        decoding, splitting, costs, every syntax rule and column
│   ├── test_editdistance.py  DP, alignment, tie-break, state, counters, limits,
│   │                         random reference and reconstruction checks
│   ├── test_engine.py        script outputs, operation positions, parse-before-run
│   ├── test_report.py        stats padding, JSON text, quoting
│   └── test_cli.py           arguments, exit statuses, stdin/file/BOM/CRLF/UTF-8 errors
└── README.md
```

The split follows the questions a reader asks: *what does the algorithm do*
(`editdistance.py`), *what is a script* (`script.py`), *what happens when it runs*
(`engine.py`), *how is it printed* (`report.py`), *how is it called* (`cli.py`).

## Design notes

**The table is genuinely 2-D and bottom-up.** `_build_table` allocates `[[0] * cols]` rows
and fills `dp[i][j]` for `i = 1..m`, `j = 1..n`, keeping `previous` and `current` row
references so the inner loop indexes two lists and one code point. Boundary row `0` is
`j * INS` and column `0` is `i * DEL`. No recursion, no memoization: the full array stays in
memory so `table` can print every cell and the backtrack can inspect `dp[i-1][j-1]`,
`dp[i-1][j]` and `dp[i][j-1]` directly.

**The cap keeps memory bounded and agreement exact.** The cell cap is checked before any
allocation (`(m+1) * (n+1) > 4,000,000`), and a cost is capped at `10^9` at parse time, so
the largest possible distance is about `4 * 10^15`, comfortably inside a signed 64-bit
integer in all three languages. That is why there is no overflow branch on the transitions:
the limits themselves make overflow impossible.

**The tie-break is a fixed ladder, not a floating rule.** During backtracking the diagonal
candidate is tested first with the *same* expression the fill used
(`dp[i-1][j-1] + (0 if equal else SUB)`), then the delete candidate, then insert. This
matters when several optimal paths exist: `ab -> ba` with unit costs replaces twice
(diagonal) instead of deleting and inserting; `a -> aa` inserts the first `a` and then keeps
the last one; `ab -> ba` with `sub = 10, ins = del = 1` inserts the leading `b`, keeps `a`
and deletes the trailing `b`. With all costs zero, the diagonal ladder makes `ab -> a` a
delete followed by a replace. Every one of these cases is pinned by tests and by the
cross-language `cmp` matrix.

**One run = table + backtrack + counters.** `_run` builds the table, backtracks the steps
and calls `_record_run`, which adds `runs`, `dpCells`, `comparisons` (`m * n`), the four
step counters, and stores `lastDistance`. The engine wraps `EditError` into a `ScriptError`
at the command's line and column. Because the whole script is parsed before `execute` runs,
a syntax error anywhere wins over an earlier runtime failure, and a failed run prints no
partial stdout (the output lines are only rendered after `execute` returns).

**Counters count what the specification says.** `comparisons` is exactly one code-point
equality test per interior cell (`m * n`), added once per completed run; candidate
comparisons in `min(...)` and the backtrack's equality checks are not counted, matching the
"take-vs-skip comparisons" convention of Day 016. `operations` counts every executed
command, including state-only ones.

**Strict input handling is shared with Days 008–016.** `decode_utf8` decodes strictly and
reports the byte offset from Python's `UnicodeDecodeError.start`, drops one leading U+FEFF,
and `split_lines` splits at LF/CRLF/bare CR without inventing an extra trailing line.
Token columns are counted in code points (`str` indexing), so a Korean or emoji prefix
shifts the column exactly as in Java (`codePointCount`) and C (UTF-8 lead-byte counting).
`parse_non_negative` is a single generic validator with a `what` label and a limit, used for
all three costs at their own token columns.

## Running

```bash
cd python/day-017-edit-distance
python3 -m editops samples/sample.edit
python3 -m editops --stats samples/sample.edit
python3 -m editops --json samples/sample.edit
printf 'setA kitten\nsetB sitting\ndistance\n' | python3 -m editops
python3 -m unittest -v
```

Python 3.9 or newer, standard library only.

## Example output

```
$ python3 -m editops samples/sample.edit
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
$ python3 -m editops --stats samples/sample.edit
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
$ python3 -m editops --json samples/sample.edit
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
$ printf 'setA kitten\nsetB sitting\ncosts 1 2\n' | python3 -m editops
Error: <stdin>: line 3, column 6: costs requires 3 arguments.
```

```
$ printf 'setA ab\nsetB ba\ndistance\nalign\n' | python3 -m editops
2
source: a b
symbol: * *
target: b a
```

## Tests

```bash
python3 -m unittest -v
```

**158 tests** across five `unittest` modules:

| Module | What it covers |
|--------|----------------|
| `test_script.py` | Strict UTF-8 decoding and byte offsets, BOM handling, line splitting, cost parsing limits, every command and syntax error with its code-point column, optional `setA`/`setB` arguments, comments, tabs, punctuation and NUL tokens, parse-before-run ordering. |
| `test_editdistance.py` | Classic and weighted distances, identical/empty/insert-only/delete-only cases, Korean, emoji, U+E000 and NUL code points, exact `align`/`ops`/`table`/`dump` rows, every tie-break branch, state and counter behaviour across `clear`, cell cap and printed table limit messages and exact boundaries (including a real 2000 x 2000 = 4,000,000-cell run), and **220 random instances against an independent memoized reference** plus reconstruction checks (applying the script rebuilds B with cost equal to the reported distance) and 60 random alignment-row checks. |
| `test_engine.py` | Whole-script outputs, operation counting, `clear`/`clearA`/`clearB`, `costs`, `table` as a run, runtime error positions, unicode and NUL scripts. |
| `test_report.py` | Exact `--stats` and `--json` text, 20-column key padding, `-` and `null` for an absent `lastDistance`, large values, JSON quoting and escaping. |
| `test_cli.py` | Hand-written argument parsing, help and usage errors, exit statuses 0/2/3, stdin and `-`, file input, `--` and files named `--stats`, stats/JSON modes, BOM/CRLF/bare CR, invalid UTF-8 offsets, missing files and directories. |
