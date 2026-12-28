# Day 016 — 0/1 knapsack dynamic programming solver (C)

A command-line runner for the **0/1 knapsack problem** solved by a **full bottom-up 2-D
dynamic programming table built from scratch in C11**. The item catalog is a **sorted
array** by Unicode code-point name (UTF-8 byte order with explicit lengths, so embedded NULs
stay distinct; no hash table, no library sort); every `solve` builds the whole table
`dp[i][c]` for `0 <= i <= n` and `0 <= c <= W` explicitly in memory — rows from `0` to `n`,
capacities from `0` to `W`, no recursion and no memoization — with **checked 64-bit value
addition**, a **cell cap** against runaway memory, and a deterministic **prefer-skip**
backtrack that reconstructs the optimal subset. No external dependencies.

Because the item array is kept in code-point order, an item's **index** is its rank in
code-point order. Ties always resolve the same way: an item is taken only when taking it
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
UTF-8, standard input and the CLI. The C binary is also run under UBSan on every case and
the test suite runs under UBSan cleanly.

This is the C implementation of Day 016.

## Features

- **Catalog from scratch**: a growable array of `kn_item` kept ascending by name in UTF-8
  byte order (= Unicode code-point order, compared with `memcmp` over explicit lengths),
  found and inserted by binary search (lower bound). There is no hash table, `qsort` or
  library container anywhere in the structure.
- **`add NAME WEIGHT VALUE`** inserts an item at its code-point position
  (`item 'NAME' already exists.` on a duplicate). **`remove NAME`** deletes an item and
  closes the gap (`item 'NAME' does not exist.` when absent).
- **Full 2-D DP table**: every `solve CAPACITY` allocates a `rows * cols` `int64_t` array
  (`memset` to 0) and fills rows `1..n` bottom-up:

  ```
  dp[0][c] = 0
  dp[i][c] = max(dp[i-1][c], dp[i-1][c - w_i] + v_i)   (c >= w_i)
  dp[i][c] = dp[i-1][c]                                 (c <  w_i)
  ```

  Rows `1..n` follow the items in code-point order. There is no recursion and no
  memoization; the table is an explicit `int64_t *` in memory.
- **Checked 64-bit addition**: every `dp[i-1][c - w_i] + v_i` is checked with
  `base > KN_MAX_VALUE - value`; an overflow stops the run with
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
- **489 checks** in a dependency-free test harness (`test_knapops.c`), built with
  `-std=c11 -Wall -Wextra -Wpedantic` with zero warnings and run cleanly under UBSan
  (`-fsanitize=undefined -fno-sanitize-recover=all`).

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
├── knapops.h           API: buffers, slices, sources, ops, name lists,
│                       kn_knapsack, kn_result, renderers
├── knapops.c           implementation: buffer/UTF-8/slices, strict UTF-8, source
│                       reading, parser, name lists, sorted item catalog, 2-D DP
│                       table, limits, prefer-skip reconstruction, engine, reports
├── main.c              hand-written argument parser, exit statuses, messages
├── test_knapops.c      489-check dependency-free test harness
├── samples/
│   └── sample.knap     a catalog, ties, zero-weight items, table rows, remove, clear
├── Makefile · README.md
```

The split follows the questions a reader asks: *what does the algorithm do*
(`kn_knapsack`), *what is a script* (`kn_source`, `kn_parse_source`), *what happens when it
runs* (`kn_execute`), *how is it printed* (`kn_render_*`), *how is it called* (`main.c`).

## Design notes

**Sorted items make index order code-point order.** Items live in a growable `kn_item`
array kept ascending by name; `item_lower_bound` is a binary search over
`kn_slice_compare`, which compares bytes with explicit lengths (UTF-8 byte order is
code-point order, and embedded NULs stay distinct thanks to the stored lengths). Because an
item's index is its rank in code-point order, the DP rows `1..n` need no extra sort: the
table's row order, the chosen-name order and the overflow report order all follow the same
deterministic order in Python, Java and C. Names are copied into owned buffers because
tokens point into the decoded source text.

**The table is genuinely 2-D and bottom-up.** `build_dp_table` allocates one `int64_t`
block of `rows * cols` cells (`memset` to 0) and fills rows `1..n` at offsets `i * cols`.
The inner loop keeps `const int64_t *previous = dp + (i - 1) * cols` and
`int64_t *current = dp + i * cols`, so only two row pointers are touched. A 4,000,000-cell
table is 32 MB of `int64_t` — the cap keeps that bounded and a clean error replaces a
possible out-of-memory kill. The cap is checked with `uint64_t` arithmetic before any
allocation (`cells = (n+1) * (W+1)` fits easily; `W <= 1000000`).

**Checked addition.** Every transition tests `base > KN_MAX_VALUE - value` before adding;
on overflow the partial table is freed and the message names the item and column capacity.
The same explicit check in Python and Java keeps the three languages in exact agreement on
the first overflowing cell: rows run in code-point order and columns ascend.

**Prefer-skip is a single comparison per row.** During backtracking an item is taken only
when `dp[i][c] != dp[i-1][c]`; in that branch taking the item must be the argmax, so no
value arithmetic (and no overflow check) is needed: subtract the weight from `remaining`
and continue. Zero-weight positive-value items are always taken, zero-value items are always
skipped, and ties keep the subset built from earlier items. Because `i` decreases every
step the loop always terminates, even for zero-weight items. Chosen indices are collected
from the end and read back in reverse into a `kn_slice` array for `kn_name_list_set`, which
copies the bytes (embedded NULs included).

**Memory ownership is explicit.** Every failure path frees what it allocated; the engine
clears an `kn_buffer message` before each runtime operation and the catalog fills it without
the `NAME: line N, column M: ` prefix, which the engine adds once at the failing operation's
position. `kn_knapsack_clear` keeps the counters and resets `has_last` and the chosen name
list. `kn_result` takes ownership of the last chosen list by swapping in an empty list
before the catalog is freed. The error buffer appends slices with explicit lengths, so an
item name containing NUL still appears byte for byte in an error message.

**`table` is a solve with a printed table.** It shares the 4,000,000-cell allocation cap,
then applies the 2000-cell output limit before allocating anything, so `table 1000000`
fails fast with the friendly message instead of printing megabytes. After the table is
built it records the same `last*` fields as `solve`.

**Counters are counted after success.** `solves`, `dp_cells`, `transitions` and
`comparisons` are added only after the table is built without overflow, and `operations`
only after a command completes. A failing run prints its error and exits 2 without any
statistics, so a failed solve never leaves misleading counts behind; `comparisons` counts
exactly one take-vs-skip comparison per filled cell where `c >= w_i`.

**Strict input handling is shared with Days 008–015.** `kn_source_from_bytes` validates
UTF-8 byte by byte (rejecting overlong forms, surrogates and > U+10FFFF) and reports the
byte offset of the first bad sequence, drops one leading BOM, and splits at LF/CRLF/bare CR
into `kn_slice` lines that point into the owned text. `column_at` counts code points (UTF-8
lead bytes) in the line prefix, so a Korean or emoji prefix shifts columns exactly as in
Python and Java. Number parsing is a generic `parse_non_negative` with a `what` label and a
limit, used for weight, value and capacity.

## Building

```bash
cd c/day-016-knapsack-dp
make                                    # builds ./knapops
make test                               # builds and runs ./test_knapops
make run                                # runs samples/sample.knap
./knapops --stats samples/sample.knap
./knapops --json samples/sample.knap
./knapops -                             # read the script from standard input
```

A C11 compiler (`cc`, `gcc` or `clang`) and `make`. The code builds cleanly with
`-std=c11 -Wall -Wextra -Wpedantic` (zero warnings). The test suite and CLI also run cleanly
under UBSan:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O1 -g -fsanitize=undefined -fno-sanitize-recover=all \
    -o test_knapops test_knapops.c knapops.c
./test_knapops
```

## Example output

```
$ ./knapops samples/sample.knap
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
$ ./knapops --stats samples/sample.knap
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
$ ./knapops --json samples/sample.knap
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
$ printf 'add apple 2 3\nadd banana 3 4\nadd cherry 4 5\nsolve 6\ntable 3\n' | ./knapops
[apple, cherry] = 8 (weight=6/6)
0: 0 0 0 0
1(apple): 0 0 3 3
2(banana): 0 0 3 4
3(cherry): 0 0 3 4
```

```
$ printf 'add a 1 9223372036854775807\nadd b 1 1\nsolve 2\n' | ./knapops
Error: <stdin>: line 3, column 1: value overflow on item 'b' at capacity 2.
```

## Tests

```bash
make test
```

**489 checks** in `test_knapops.c`, a dependency-free harness:

| Group | What it covers |
|-------|----------------|
| `helper_checks` | Buffer append helpers, slice comparison/equality (including emoji above U+E000 and embedded NUL), JSON quoting/escaping, name list text and JSON. |
| `catalog_checks` | Empty state, sorted insertion, items/dump formats, duplicate/missing errors, Korean and emoji ordering, U+E000 ordering, NUL names, clear keeping counters. |
| `solve_checks` | Classic examples, ties (identical items, zero-value items), zero capacity/weight, heavy items, unicode results, counters, last-chosen names. |
| `table_checks` | Table row format, empty catalog, zero-weight item, exact 2000-cell limit allowed, 2013 cells rejected, output limit checked before build. |
| `overflow_and_limit_checks` | Overflow message and no counters, exact boundary allowed, cell cap message, exact 4,000,000-cell boundary allowed (freed cleanly), constants. |
| `randomized_checks` | **Independent brute-force reference** on 60 random instances (optimal value, prefer-skip subset, used weight), 30 random fill-counter checks, 25 random reference-table comparisons. |
| `stress_checks` | 40 items / capacity 200 against a reference table, 20 solves with removals, capacity 5000 with 10 items. |
| `source_checks` | UTF-8 validation and byte offsets, BOM handling, overlong/surrogate rejection, NUL bytes, LF/CRLF/bare CR splitting. |
| `parser_checks` | Code-point columns with Korean names, weight/value/capacity limit messages, every syntax error message, comments/blanks/tabs, inline `#` names, leading zeros. |
| `engine_checks` | Output and counters, peaks across `clear`, last results surviving queries, `table` updating last fields, runtime error positions, overflow, cell cap and table limit messages, NUL bytes in error messages, BOM/CRLF/bare CR through the pipeline. |
| `report_checks` | Stats text and JSON text byte for byte for sample, empty, empty-chosen, large values, escaped and Unicode names. |
