# Day 016 — 0/1 knapsack dynamic programming solver (Python)

A command-line runner for the **0/1 knapsack problem** solved by a **full bottom-up 2-D
dynamic programming table built from scratch**. The item catalog is a **sorted array** by
Unicode code-point name (no `dict`, no library sort); every `solve` builds the whole table
`dp[i][c]` for `0 <= i <= n` and `0 <= c <= W` explicitly in memory — rows from `0` to `n`,
capacities from `0` to `W`, no recursion and no memoization — with **checked 64-bit value
addition**, a **cell cap** against runaway memory, and a deterministic **prefer-skip**
backtrack that reconstructs the optimal subset. No external dependencies.

Because the item array is kept in code-point order, an item's **index** is its rank in
code-point order (Python `str` order, explicit code-point comparison in Java, UTF-8 byte
comparison in C). Ties always resolve the same way: an item is taken only when taking it
**strictly** raises the optimum over the items before it, otherwise it is skipped. Chosen
names are printed in code-point order, the used weight is `capacity` minus the remaining
capacity left by the backtrack, so every answer, counter and report comes out byte-identical
in Python, Java and C.

A small operation script drives it — `add NAME WEIGHT VALUE`, `remove NAME`,
`solve CAPACITY`, `table CAPACITY`, `items`, `size`, `empty`, `dump`, `clear` — with
`--stats`, `--json` and exit statuses `0` / `2` / `3`. Weight and value are non-negative
signed 64-bit integers (`0` to `9223372036854775807`); capacity is a non-negative integer up
to `1000000`, all validated by the parser before the script runs. Inputs are strict UTF-8
(one leading BOM ignored, invalid bytes reported with their byte offset), LF, CRLF and bare
CR all end a line, columns are counted in code points, and the whole script is parsed
before anything runs.

The three implementations print byte-identical output; that equality is checked with `cmp`
over **440 cases** covering output, stats and JSON, ties, zero weight / value / capacity,
heavy items, maximum values and overflow in every position, the table cell cap and printed
table limit, `clear` and churn, stress scripts (120 items, capacity 50000, churn, dense
ties, Unicode items, big values, near-limit tables), Korean, emoji, U+E000 and NUL item
names, BOM and line endings, every syntax and runtime error with its position, invalid
UTF-8, standard input and the CLI. The C binary is also run under UBSan on every case.

This is the Python implementation of Day 016.

## Features

- **Catalog from scratch**: a sorted list of items kept ascending by name in Unicode
  code-point order, found and inserted by binary search (lower bound). There is no `dict`,
  `sorted` or library container anywhere in the structure.
- **`add NAME WEIGHT VALUE`** inserts an item at its code-point position
  (`item 'NAME' already exists.` on a duplicate). **`remove NAME`** deletes an item and
  closes the gap (`item 'NAME' does not exist.` when absent).
- **Full 2-D DP table**: every `solve CAPACITY` allocates `(n+1) x (W+1)` cells as nested
  rows and fills them bottom-up:

  ```
  dp[0][c] = 0
  dp[i][c] = max(dp[i-1][c], dp[i-1][c - w_i] + v_i)   (c >= w_i)
  dp[i][c] = dp[i-1][c]                                 (c <  w_i)
  ```

  Rows `1..n` follow the items in code-point order. There is no recursion and no
  memoization; the table is an explicit array in memory.
- **Checked 64-bit addition**: every `dp[i-1][c - w_i] + v_i` is checked against
  `9223372036854775807`; an overflow stops the run with
  `value overflow on item 'NAME' at capacity C.`
- **Cell cap**: a table needing more than **4,000,000 cells** (`(n+1) * (W+1)`) stops the
  run before allocating with
  `DP table needs R x C = N cells, exceeding the 4000000-cell limit.`
- **Deterministic reconstruction (prefer-skip)**: backtrack from `(n, W)`; while
  `dp[i][c] == dp[i-1][c]` skip item `i`, otherwise take it and subtract its weight. An item
  is taken only when it strictly raises the optimum over the items before it. Chosen names
  are printed in code-point order: `[apple, date, elderberry] = 13 (weight=8/8)`; an empty
  subset prints `[] = 0 (weight=0/8)`.
- **`table CAPACITY`** runs the same solve (counts as a solve and updates `last*`) and
  prints the compact DP table rows instead of the summary line — row `0` is `0: 0 0 ...`,
  row `i` is `i(NAME): dp[i][0] ... dp[i][W]` with single spaces. Printed tables are limited
  to **2000 cells**: `table output is limited to 2000 cells (this table needs N).`
- **Queries and view**: `items` prints `[name(w=W, v=V), ...]` in code-point order,
  `size` the item count, `empty` `true`/`false`, `dump` one line per item
  (`1: apple (w=2, v=3)`), and `clear` drops items and last-solve results while keeping the
  cumulative counters.
- **Counters written down**: 13 fields in the reports — `items`, `peakItems`, `operations`,
  `adds`, `removes`, `solves`, `dpCells`, `transitions`, `comparisons`, `lastCapacity`,
  `lastValue`, `lastWeight`, `lastChosen`.
- **Strict input handling**: invalid UTF-8 reported with the byte offset of the first bad
  sequence; one leading U+FEFF dropped; LF, CRLF and bare CR end a line; errors carry
  `line N, column M` in code points; the whole script is parsed before anything runs so a
  syntax error wins over an earlier runtime failure and a failed run prints no partial
  output.
- **Rich deterministic reports**: `--stats` key/value rows padded to 20 columns and `--json`
  with the same fields (`lastChosen` as a one-line JSON array, non-ASCII kept readable).
- **A clean CLI**: `--stats`, `--json`, `-h`/`--help`, and exit statuses `0` success,
  `2` usage or script error, `3` unreadable script or invalid UTF-8.
- **132 `unittest` tests** across five modules.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Script input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. The positional file may be `-` or omitted for standard input, named `<stdin>`. |
| **Lines** | A line ends at `\n`, `\r\n` or a bare `\r`. The terminator is not part of the line. A trailing terminator adds no empty line. Line and column numbers are 1-based; columns count code points. |
| **Blank and comment lines** | A line containing only spaces and tabs is blank. A line whose first non-blank character is `#` is a comment. There are no trailing comments: `#` inside a token is part of the token. |
| **Tokens** | Spaces and tabs separate tokens. Every item name is a single non-blank token; it may be any other text (Korean, emoji, `#`, quotes, even NUL). |
| **Commands** | `add NAME WEIGHT VALUE`, `remove NAME`, `solve CAPACITY`, `table CAPACITY`, `items`, `size`, `empty`, `dump`, `clear`. Command names are case-sensitive. |
| **Weights and values** | Non-negative decimal integers of at most 9223372036854775807 (2^63 - 1). Leading zeros are allowed; a sign, decimal point or any other character is a syntax error at the column of the token: `invalid weight 'W': expected a non-negative integer.` (or `invalid value ...`); a number above the maximum is `invalid weight 'W': exceeds 9223372036854775807.` (or `invalid value ...`). |
| **Capacity** | Non-negative decimal integer of at most 1000000, validated at parse time at the column of the token: `invalid capacity 'C': expected a non-negative integer.` / `invalid capacity 'C': exceeds 1000000.` |
| **Code-point order** | Unicode code point order. Python `str` order, explicit code-point comparison in Java, UTF-8 byte comparison in C (which preserves code-point order and uses explicit lengths so embedded NUL stays distinct). |
| **Item model** | Items live in an array sorted ascending by name. An item's **index** is its position there, which is its rank in code-point order. Names are looked up by binary search. |
| **add NAME WEIGHT VALUE** | Inserts `NAME` in code-point order with its weight and value; `adds++`. If `NAME` already exists: runtime error `item 'NAME' already exists.` (nothing changes). Prints nothing. |
| **remove NAME** | Removes the item and closes the gap; `removes++`. Missing: runtime error `item 'NAME' does not exist.` Prints nothing. |
| **items** | Prints `[name(w=W, v=V), ...]` in code-point order, `[]` when empty. |
| **size / empty** | Prints the item count and `true` / `false` for an empty catalog. |
| **dump** | One line per item in code-point order: `<1-based index>: <name> (w=W, v=V)`. Nothing when empty. Read-only; changes no counter. |
| **clear** | Drops items, `lastCapacity`, `lastValue`, `lastWeight` and `lastChosen` (so they show `-` / `null` again). Cumulative counters are kept. |
| **DP table** | For `n` items and capacity `W`: `rows = n+1`, `cols = W+1`, `cells = rows * cols`. If `cells > 4000000`: runtime error `DP table needs R x C = N cells, exceeding the 4000000-cell limit.` Otherwise allocate the table (base row 0 is all zeros) and fill rows `1..n` in item order, columns `0..W` ascending: `skip = dp[i-1][c]`; when `w_i <= c`, compute `base = dp[i-1][c - w_i]` and, if `base > 9223372036854775807 - v_i`, runtime error `value overflow on item 'NAME' at capacity C.`; `take = base + v_i`; `dp[i][c] = max(skip, take)`; when `w_i > c`, `dp[i][c] = skip`. |
| **Reconstruction** | Backtrack from `i = n`, `c = W`: if `dp[i][c] == dp[i-1][c]` skip item `i` (prefer-skip); otherwise take item `i` and set `c -= w_i`; decrement `i`. Chosen names are listed in code-point order and the used weight is the sum of the chosen weights (`W` minus the remaining `c`). |
| **solve CAPACITY** | Builds the table, reconstructs, records the last-solve fields and prints `[a, c] = V (weight=U/CAPACITY)`; an empty subset prints `[] = 0 (weight=0/CAPACITY)`. |
| **table CAPACITY** | First applies the 4,000,000-cell cap (same message as `solve`), then: if `cells > 2000`: runtime error `table output is limited to 2000 cells (this table needs N).` Otherwise solves (counts as a solve, records the last-solve fields) and prints one line per row: row `0` is `0: dp[0][0] ... dp[0][W]`, row `i` is `i(NAME): dp[i][0] ... dp[i][W]`, values separated by single spaces. |
| **solves** | Number of completed `solve` and `table` runs. |
| **dpCells** | Sum over completed solves of `(n+1) * (W+1)` — every cell of every allocated table, base row included. |
| **transitions** | Sum over completed solves of `n * (W+1)` — the cells written in rows `1..n`. |
| **comparisons** | Sum over completed solves of one take-vs-skip comparison per cell where `c >= w_i`: `max(0, W - w_i + 1)` per item. Backtracking and table printing add nothing. |
| **Failed runs** | A run that ends in a runtime error (overflow, cell cap, table limit) increments no solver counter and counts no operation. |
| **lastCapacity / lastValue / lastWeight / lastChosen** | From the most recent completed `solve` or `table`: the capacity, optimal value, used weight and chosen names in code-point order. `-` in `--stats` and `null` in `--json` before the first completed solve and after `clear`; an empty subset is `[]`. |
| **operations / peaks** | `operations` counts executed commands (including queries, `dump`, `clear`). After each executed command, `peakItems` (initial 0) is updated with the current item count. |
| **Stats output** | Rows `items`, `peakItems`, `operations`, `adds`, `removes`, `solves`, `dpCells`, `transitions`, `comparisons`, `lastCapacity`, `lastValue`, `lastWeight`, `lastChosen`; keys padded to 20 columns then two spaces. |
| **JSON output** | A pretty-printed object with the same 13 fields; the last-solve numbers are numbers or `null`; `lastChosen` is a one-line array of JSON strings or `null`. Non-ASCII text stays readable. |
| **Exit status** | 0 success; 2 usage error or script error (syntax, runtime); 3 unreadable script or invalid UTF-8. |

### Errors

Usage errors print `Error: <message>` followed by `Try 'knapops --help' for more information.`
and exit 2. Input errors print `Error: <message>` and exit 3. Script errors print
`Error: <name>: line N, column M: <message>` and exit 2, where `<name>` is the file path or
`<stdin>`.

| Message | Cause |
|---------|-------|
| `expected at most one input file, got N.` | More than one positional file |
| `unknown option '--x'.` | An option the program does not know |
| `options '--json' and '--stats' cannot be used together.` | Both output modes requested |
| `unknown command 'x'.` | Command name not in the command list (column of the command) |
| `<command> requires an argument.` | One-argument command with no argument (column after the command) |
| `<command> requires N arguments.` | Multi-argument command with too few arguments (column after the command) |
| `unexpected argument 'x'.` | Extra token (column of the extra token) |
| `invalid weight 'W': expected a non-negative integer.` | `add` weight that is not decimal digits (column of the weight) |
| `invalid weight 'W': exceeds 9223372036854775807.` | `add` weight above 2^63 - 1 (column of the weight) |
| `invalid value 'V': expected a non-negative integer.` | `add` value that is not decimal digits (column of the value) |
| `invalid value 'V': exceeds 9223372036854775807.` | `add` value above 2^63 - 1 (column of the value) |
| `invalid capacity 'C': expected a non-negative integer.` | `solve`/`table` capacity that is not decimal digits (column of the capacity) |
| `invalid capacity 'C': exceeds 1000000.` | `solve`/`table` capacity above 1000000 (column of the capacity) |
| `item 'NAME' already exists.` | `add` for an existing item (position of the command) |
| `item 'NAME' does not exist.` | `remove` naming a missing item (position of the command) |
| `value overflow on item 'NAME' at capacity C.` | `dp[i-1][c - w_i] + v_i` would exceed 9223372036854775807 (position of the command) |
| `DP table needs R x C = N cells, exceeding the 4000000-cell limit.` | `solve` or `table` needing more than 4,000,000 cells (position of the command) |
| `table output is limited to 2000 cells (this table needs N).` | `table` needing more than 2000 cells but at most 4,000,000 (position of the command) |
| `cannot read 'path': No such file or directory` | Unreadable or missing file (or a directory) |
| `'name' is not valid UTF-8 (byte offset N).` | Invalid UTF-8, offset in bytes from the start of the input |

## Project layout

```
day-016-knapsack-dp/
├── knapops/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m knapops
│   ├── errors.py       UsageError / InputError / ScriptError / KnapError
│   ├── knapsack.py     Item, Knapsack: sorted catalog, 2-D DP table, limits,
│   │                   prefer-skip reconstruction, table rows, dump
│   ├── script.py       bytes → strict UTF-8 → lines → parsed operations with positions and numbers
│   ├── engine.py       executing operations, collecting outputs and statistics
│   ├── report.py       stats and JSON renderers
│   └── cli.py          hand-written argument parser, exit statuses, messages
├── samples/
│   └── sample.knap     a catalog, ties, zero-weight items, table rows, remove, clear
├── tests/              test_knapsack, test_script, test_engine, test_report, test_cli
└── README.md
```

The split follows the questions a reader asks: *what does the algorithm do* (`knapsack`),
*what is a script* (`script`), *what happens when it runs* (`engine`), *how is it printed*
(`report`), *how is it called* (`cli`).

## Design notes

**Sorted items make index order code-point order.** `items` is a list kept ascending by
name; `_find_item` is a binary search returning the insertion index and whether the name was
found. Because an item's index is its rank in code-point order, the DP rows `1..n` need no
extra sort: the table's row order, the chosen-name order and the overflow report order all
follow the same deterministic order in Python, Java and C.

**The table is genuinely 2-D and bottom-up.** `_build_table` allocates `rows` lists of
`cols` zeros and fills `dp[i][c]` for `i = 1..n`, `c = 0..W`. The base row stays zero. The
loop keeps a reference to the previous and the current row so the inner loop touches only
two lists. A 4,000,000-cell table is 32 MB of pointers plus the integer objects — the cap
keeps that bounded and a clean error replaces a possible out-of-memory kill.

**Checked addition in three languages.** Python integers are unbounded, so the check
`base > MAX_VALUE - value` is written explicitly instead of relying on overflow: that is
what makes the Python result identical to Java's `long` and C's `int64_t` behaviour. The
message names the item and the column capacity where the sum first exceeded the limit; since
rows run in code-point order and columns ascend, the reported cell is deterministic.

**Prefer-skip is a single comparison per row.** During backtracking an item is taken only
when `dp[i][c] != dp[i-1][c]`; in that branch taking the item must be the argmax, so no
value arithmetic (and no overflow check) is needed: subtract the weight from `c` and
continue. Zero-weight positive-value items are always taken (`dp[i][c] > dp[i-1][c]` without
changing `c`), zero-value items are always skipped, and ties keep the subset built from
earlier items — e.g. with identical items `a` and `b`, `[a]` wins; with `a + c = 8` tied
with `d = 8` at capacity 6, `[a, c]` wins. Because `i` decreases every step the loop always
terminates, even for zero-weight items.

**`table` is a solve with a printed table.** It shares the 4,000,000-cell allocation cap,
then applies the 2000-cell output limit before allocating anything, so a request like
`table 1000000` fails fast with the friendly message instead of printing megabytes. After
the table is built it records the same `last*` fields as `solve`.

**Counters are counted after success.** `solves`, `dpCells`, `transitions` and `comparisons`
are added only after the table is built without overflow, and `operations` only after a
command completes. A failing run prints its error and exits 2 without any statistics, so a
failed solve never leaves misleading counts behind; `comparisons` counts exactly one
take-vs-skip comparison per filled cell where `c >= w_i`.

**Strict input handling is shared with Days 008–015.** `script.py` decodes strict UTF-8
(`errors="strict"` in Python's decoder reports the byte offset), drops one leading U+FEFF,
splits at LF/CRLF/bare CR, and tokenises with spaces and tabs. Columns are computed on the
Python string, which is already in code points. Number validation happens at parse time
with the token's column, so a bad weight anywhere in the script beats any runtime error.

## Running

```bash
cd python/day-016-knapsack-dp
python3 -m knapops samples/sample.knap
python3 -m knapops --stats samples/sample.knap
python3 -m knapops --json samples/sample.knap
python3 -m knapops -            # read the script from standard input
python3 -m unittest -v
```

Python 3.9 or newer, standard library only.

## Example output

```
$ python3 -m knapops samples/sample.knap
[apple(w=2, v=3), banana(w=3, v=4), cherry(w=4, v=5), date(w=5, v=8), elderberry(w=1, v=2)]
5
false
1: apple (w=2, v=3)
2: banana (w=3, v=4)
3: cherry (w=4, v=5)
4: date (w=5, v=8)
5: elderberry (w=1, v=2)
[apple, date, elderberry] = 13 (weight=8/8)
[apple, banana, date] = 15 (weight=10/10)
0: 0 0 0 0 0
1(apple): 0 0 3 3 3
2(banana): 0 0 3 4 4
3(cherry): 0 0 3 4 5
4(date): 0 0 3 4 5
5(elderberry): 0 2 3 5 6
[feather] = 7 (weight=0/0)
[apple, elderberry, feather] = 12 (weight=3/3)
[apple(w=2, v=3), banana(w=3, v=4), cherry(w=4, v=5), date(w=5, v=8), elderberry(w=1, v=2), feather(w=0, v=7), gold(w=1, v=0), pebble(w=0, v=0)]
7
[apple, date, feather] = 18 (weight=7/7)
0: 0 0 0 0 0 0
1(apple): 0 0 3 3 3 3
2(cherry): 0 0 3 3 5 5
3(date): 0 0 3 3 5 8
4(elderberry): 0 2 3 5 5 8
5(feather): 7 9 10 12 12 15
6(gold): 7 9 10 12 12 15
7(pebble): 7 9 10 12 12 15
true
0
[]
```

```
$ python3 -m knapops --stats samples/sample.knap
items                 0
peakItems             8
operations            26
adds                  8
removes               1
solves                7
dpCells               307
transitions           263
comparisons           171
lastCapacity          -
lastValue             -
lastWeight            -
lastChosen            -
```

```
$ python3 -m knapops --json samples/sample.knap
{
  "items": 0,
  "peakItems": 8,
  "operations": 26,
  "adds": 8,
  "removes": 1,
  "solves": 7,
  "dpCells": 307,
  "transitions": 263,
  "comparisons": 171,
  "lastCapacity": null,
  "lastValue": null,
  "lastWeight": null,
  "lastChosen": null
}
```

```
$ printf 'add apple 2 3\nadd banana 3 4\nadd cherry 4 5\nsolve 6\ntable 3\n' | python3 -m knapops
[apple, cherry] = 8 (weight=6/6)
0: 0 0 0 0
1(apple): 0 0 3 3
2(banana): 0 0 3 4
3(cherry): 0 0 3 4
```

```
$ printf 'add a 1 9223372036854775807\nadd b 1 1\nsolve 2\n' | python3 -m knapops
Error: <stdin>: line 3, column 1: value overflow on item 'b' at capacity 2.
```

## Tests

```bash
python3 -m unittest -v
```

**132 tests** in five modules:

| Module | What it covers |
|--------|----------------|
| `tests/test_knapsack.py` | Catalog order (including Korean, emoji above U+E000, NUL names), duplicate/missing errors, clear, solves on the classic examples, zero capacity/weight/value, ties, heavy items, unicode results, counters, overflow (exact boundary and failure leaves no counts), the 4,000,000-cell cap (exact boundary allowed, over it rejected), the 2000-cell table limit, table formats, and **independent brute-force reference** checks on 80 random instances (optimal value, chosen subset with prefer-skip, used weight), 40 random fill-counter checks and 30 random reference-table comparisons. |
| `tests/test_script.py` | UTF-8 decoding (BOM, invalid offsets, overlong/surrogate rejection, NUL), line splitting, weight/value/capacity parsing and limits, arity table, comments and blanks, code-point error columns with Korean and emoji prefixes, numbers validated at parse time. |
| `tests/test_engine.py` | Output and counters of full scripts, peaks across `clear`, last results surviving later queries, `table` updating the last fields, runtime error positions, overflow positions, cell cap and table limit positions, parse-before-run and failure stopping. |
| `tests/test_report.py` | Stats row keys/padding/values, dash for absent values, bracket for an empty subset, JSON field order, nulls, escaping and readable non-ASCII. |
| `tests/test_cli.py` | Argument parsing (`--`, `-`, options after the file, conflicts), help, usage errors, stdin/file input, stats/JSON, error messages and exit statuses, BOM/CRLF/bare CR, invalid UTF-8, missing files and directories, Korean error messages. |

All tests are dependency-free and run with the standard library `unittest`.
