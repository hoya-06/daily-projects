# Day 021 — Greedy interval scheduling & activity selection (Java)

A command-line runner for an **interval scheduling toolkit built from scratch**. Intervals
are **half-open** `[start, end)` with integer endpoints `0 <= start < end <=
9223372036854775807` (non-negative int64), a unique name and a non-negative int64 **weight**
(default `1`). Because the end is exclusive, back-to-back intervals such as `[1, 3)` and
`[3, 5)` do **not** overlap and are compatible: an interval may follow the previous one when
`start >= previous end`.

Every ordering in the program is produced by a **hand-written stable bottom-up iterative
merge sort** (no library sort anywhere) that counts each key comparison deterministically.
On top of that sort sit four operations:

- **`schedule`** — greedy earliest-finish **activity selection** (unweighted);
- **`weighted`** — **weighted interval scheduling** by bottom-up DP with binary-searched
  predecessors and a **prefer-skip** backtrack, with checked 64-bit weight addition;
- **`merge`** — merging of overlapping and touching intervals;
- **`dump`** — the interval catalog in Unicode code-point name order.

Because the sort keys, tie-breaks, output formats, counters and error positions are fully
specified, the Python, Java and C implementations produce **byte-identical** stdout, stderr,
statistics, JSON and error messages. The three versions agree on **448 cross-language
cases** checked with `cmp` (stdout, stderr and exit status), and the C binary is clean under
UBSan (`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.

This is the Java implementation of Day 021. It closes the Week 3 algorithms arc and leads
into Week 4.

## Features

- **Interval catalog**: `add NAME START END [WEIGHT]` inserts an interval into a list kept
  ascending by name in Unicode code-point order (binary search for lookup); duplicate names
  are rejected with `interval 'NAME' already exists.`. `remove NAME` deletes one
  (`interval 'NAME' does not exist.` when absent). Names are single non-blank tokens, so
  they may hold Korean, emoji, `#`, quotes, control characters or even NUL.
- **`schedule`**: intervals are sorted by the **finish key** `(end, start, name)` and walked
  once: the first is taken, and an interval is taken when `start >= last_end`. The chosen
  names print in selection order (which is finish order): `[a, d, h, k] (count=4)`, or
  `[] (count=0)` when the catalog is empty.
- **`weighted`**: over the finish-key order (1-based indices `1..n`), `p[i]` is the rightmost
  index `j < i` with `end[j] <= start[i]` (found by binary search over the non-decreasing
  ends; `0` when none). The DP fills `dp[0] = 0` and `dp[i] = max(dp[i-1], dp[p[i]] +
  weight[i])` bottom-up, with **checked 64-bit addition** — a take sum above
  `9223372036854775807` fails the run with `weight overflow on interval 'NAME'.` The
  tie-break is **prefer-skip**: on `take == skip` interval `i` is skipped, so an interval is
  taken only when it strictly improves the optimum (with equal weights this keeps the
  earlier-finishing choice). Prints `[b, d] = 9 (count=2)` or `[] = 0 (count=0)`.
- **`merge`**: sorted by the **start key** `(start, end, name)`. A running range
  `[cur_start, cur_end)` absorbs the next interval when `next.start <= cur_end`, so
  **overlapping and touching** intervals merge (`[1, 3)` + `[3, 5)` → `[1, 5)`) and nested
  intervals vanish into their container. Prints one range per line: `[1, 5)`; nothing when
  the catalog is empty.
- **`dump`**: read-only; one line per interval in name code-point order:
  `name: [start, end) w=W`.
- **`clear`**: drops all intervals and resets `lastScheduleCount` / `lastWeightedValue`, but
  keeps every cumulative counter. Any `add` or `remove` also resets both last fields.
- **Deterministic counters and `--stats` / `--json`**: `operations`, `adds`, `removes`,
  `sorts`, `comparisons`, `schedules`, `weighteds`, `merges`, `intervalCount`,
  `peakIntervals`, `lastScheduleCount`, `lastWeightedValue`.

## The specification

**Script grammar** (spaces and tabs separate tokens; a line whose first non-blank character
is `#` is a comment; blank lines are skipped):

```
add NAME START END [WEIGHT]
remove NAME
schedule
weighted
merge
dump
clear
```

`add` takes three or four tokens; `remove` one; the other commands none. Missing arguments
report `<command> requires 3 arguments.` (or `requires an argument.` for `remove`) at the
column just past the command; an extra token reports `unexpected argument 'X'.` at its
code-point column. An unknown command reports `unknown command 'X'.` at the command's
column.

Every number is validated at parse time, at its token column, and must be decimal digits
only (no sign, no `+`, no decimal point; leading zeros are allowed):

| Token | Range | Messages |
|-------|-------|----------|
| `START` | `0..9223372036854775807` | `invalid start 'X': expected a non-negative integer.` / `exceeds 9223372036854775807.` |
| `END` | `0..9223372036854775807` | `invalid end 'X': expected a non-negative integer.` / `exceeds 9223372036854775807.` |
| `WEIGHT` | `0..9223372036854775807` (default `1`) | `invalid weight 'X': expected a non-negative integer.` / `exceeds 9223372036854775807.` |

`START`, `END` and `WEIGHT` are validated left to right, then **`START < END`** is checked
at the `END` token's column:

```
invalid interval: start S must be less than end E.
```

**Reading a script**: strict UTF-8 (invalid bytes are reported with the byte offset of the
first bad sequence; one leading U+FEFF BOM is dropped, a second BOM is kept); lines end at
LF, CRLF or a bare CR; a trailing terminator does not start an extra empty line. Columns are
1-based and counted in **code points**, not bytes.

**The whole script is parsed before any operation runs**, so a syntax error anywhere wins
over an earlier runtime failure, and a failed run prints **no partial stdout**: the engine
collects output lines and only writes them when every operation succeeds.

### The merge sort

`IntervalScheduler.mergeSort(items, compare)` copies the catalog into an array and sorts it
bottom-up:

- pass widths `1, 2, 4, ...` while `width < n`;
- each pass merges the runs `[left, mid)` and `[mid, right)` with
  `mid = min(left + width, n)` and `right = min(left + 2 * width, n)`;
- during a merge the **left** run wins on equal keys (`compare(right, left) < 0` takes the
  right item, otherwise the left), which makes the sort **stable**;
- **one comparison** is counted per element comparison made while both runs still hold an
  element; copying an exhausted tail costs nothing, and a pass where a block has no second
  run costs nothing;
- a sort of 0 or 1 items makes 0 comparisons.

The catalog is held in name code-point order, so every sort starts from the same
deterministic input order (even though the two keys are total orders because names are
unique). `comparisons` adds the sort comparisons of every completed `schedule`, `weighted`
and `merge`; `sorts` counts those sorts (including sorts of 0 or 1 items).

- **finish key** `(end, start, name)` — `schedule`, `weighted`
- **start key** `(start, end, name)` — `merge`

Names compare in Unicode code-point order through `KeyOrder.compare` (decoding code points
one by one, not UTF-16 code units), so `"A"` < `"AA"` < `"a"` < `"한글"` < U+E000 < emoji
U+1F44B, matching Python's `str` and C's UTF-8 byte comparison.

### Weighted interval scheduling

With the intervals sorted by the finish key as `1..n` (1-based):

1. **Predecessor** `p[i]` = the rightmost `j < i` whose `end[j] <= start[i]`, found by binary
   search over the non-decreasing ends of `1..i-1`; `0` if none. Binary-search comparisons
   are not added to `comparisons` (that counter is only the merge-sort key comparisons).
2. **DP** bottom-up: `dp[0] = 0`; for `i = 1..n`, `take = dp[p[i]] + weight[i]` (checked:
   if `dp[p[i]] > 9223372036854775807 - weight[i]` the run fails with
   `weight overflow on interval 'NAME'.`), `skip = dp[i-1]`, and
   `dp[i] = take if take > skip else skip` — **prefer-skip** on a tie.
3. **Backtrack** from `i = n`: take `i` when `dp[p[i]] + weight[i] > dp[i-1]` and continue at
   `p[i]`, otherwise skip to `i - 1`. The chosen names print in finish order with the
   optimal total weight and count: `[b, d] = 9 (count=2)`; nothing chosen prints
   `[] = 0 (count=0)`.

A failed `weighted` (overflow) increments no counter and leaves the state untouched, so a
previous `lastWeightedValue` stays present. The same transactional rule holds for every
runtime failure.

### Merging

Sorted by the start key, the first interval opens `[cur_start, cur_end)`. Each next interval
with `start <= cur_end` is absorbed and `cur_end = max(cur_end, end)`; otherwise the current
range is printed and a new one opens. One merged range per line, e.g. `[1, 5)`.

### Errors

| Situation | Message (after `NAME: line N, column M: `) |
|-----------|--------------------------------------------|
| unknown command | `unknown command 'X'.` |
| missing arguments | `add requires 3 arguments.` / `remove requires an argument.` |
| extra argument | `unexpected argument 'X'.` |
| bad number | `invalid start\|end\|weight 'X': expected a non-negative integer.` |
| number too large | `invalid start\|end\|weight 'X': exceeds 9223372036854775807.` |
| not a valid interval | `invalid interval: start S must be less than end E.` |
| duplicate add | `interval 'NAME' already exists.` |
| missing remove | `interval 'NAME' does not exist.` |
| weight overflow | `weight overflow on interval 'NAME'.` |

All positions are the command's column, except the parse-time token errors above, which
point at the offending token's column (the `START < END` rule points at the `END` token).

## Example

`samples/sample.iv` — the classic CLRS-style activity-selection instance:

```
# Day 021 sample: CLRS-style activity selection, weights and merging
add a 1 4
add b 3 5
add c 0 6
add d 5 7
add e 3 9
add f 5 9
add g 6 10
add h 8 11
add i 8 12
add j 2 14
add k 12 16
schedule
weighted
merge
dump
```

```
$ java -cp out Main samples/sample.iv
[a, d, h, k] (count=4)
[a, d, h, k] = 4 (count=4)
[0, 16)
a: [1, 4) w=1
b: [3, 5) w=1
c: [0, 6) w=1
d: [5, 7) w=1
e: [3, 9) w=1
f: [5, 9) w=1
g: [6, 10) w=1
h: [8, 11) w=1
i: [8, 12) w=1
j: [2, 14) w=1
k: [12, 16) w=1
```

```
$ java -cp out Main --stats samples/sample.iv
operations            15
adds                  11
removes               0
sorts                 3
comparisons           72
schedules             1
weighteds             1
merges                1
intervalCount         11
peakIntervals         11
lastScheduleCount     4
lastWeightedValue     4
```

```
$ java -cp out Main --json samples/sample.iv
{
  "operations": 15,
  "adds": 11,
  "removes": 0,
  "sorts": 3,
  "comparisons": 72,
  "schedules": 1,
  "weighteds": 1,
  "merges": 1,
  "intervalCount": 11,
  "peakIntervals": 11,
  "lastScheduleCount": 4,
  "lastWeightedValue": 4
}
```

A short weighted example with ties:

```
$ printf 'add a 1 3 1\nadd b 2 4 1\nweighted\n' | java -cp out Main
[a] = 1 (count=1)
```

## Project layout

```
java/day-021-interval-scheduling/
├── Makefile
├── README.md
├── run.sh
├── samples/
│   └── sample.iv
└── src/
    ├── Main.java              entry point (UTF-8 streams)
    ├── Cli.java               hand-written argument parser, exit statuses 0/2/3
    ├── Engine.java            runs parsed operations, collects output and counters
    ├── IntervalScheduler.java Interval, mergeSort, greedy/weighted/merge/dump
    ├── KeyOrder.java          Unicode code-point name comparison
    ├── Op.java                one parsed operation (record)
    ├── Report.java            --stats and --json renderers
    ├── RunResult.java         everything a finished run reports (record)
    ├── SchedulerException.java duplicate, missing, overflow
    ├── ScriptException.java   line, column, message
    ├── ScriptParser.java      strict parsing with code-point columns
    ├── SourceReader.java      strict UTF-8 decode, line splitting, file/stdin IO
    ├── InputException.java    unreadable or invalid UTF-8 (exit 3)
    └── IntervalOpsTest.java   self-contained test harness
```

## Building and running

Needs a **JDK 17 or newer** (records and `instanceof` patterns); no external dependencies.

```bash
cd java/day-021-interval-scheduling
make                 # javac -encoding UTF-8 -Xlint:all -d out src/*.java
make run             # runs samples/sample.iv
make test            # runs IntervalOpsTest
make clean           # removes out/

./run.sh samples/sample.iv
./run.sh --stats samples/sample.iv
printf 'add a 1 4\nschedule\n' | ./run.sh
```

Exit status: `0` success, `2` usage or script error, `3` unreadable script or invalid
UTF-8. Options: `--stats`, `--json`, `-h`/`--help`; `--` ends option parsing; `-` or no
file means standard input. Options may appear before or after the file; `--json` and
`--stats` together are a usage error; `--help` wins over everything except an unknown
option.

## Design notes

- **No library sort anywhere in the program**: `IntervalScheduler.mergeSort` is the only
  ordering routine; the catalog is kept sorted by binary search on insert. The test harness
  uses `Arrays.sort` only inside its independent references.
- **`long` arithmetic with an explicit guard**: `long` is signed 64-bit, so the take
  addition checks `base > MAX_VALUE - item.weight` before adding (no overflow ever happens,
  and no `Math.addExact` exception leaks out).
- **Code-point order**: `KeyOrder.compare` compares decoded code points, because
  `String.compareTo` compares UTF-16 code units and would place emoji below U+E000.
- **Text is UTF-8 everywhere**: `Main` wraps the standard streams in UTF-8 `PrintStream`s,
  whatever the platform default charset is, so Korean and emoji output is byte-identical to
  Python and C.
- **Complexity**: `add`/`remove` O(n) for the `ArrayList` insert/delete (plus O(log n)
  lookup); `schedule` O(n log n) sort + O(n) greedy; `weighted` O(n log n) sort + O(n log
  n) binary searches + O(n) DP and backtrack; `merge` O(n log n) sort + O(n) sweep.
- **Transactional commands**: counters and last fields are committed only after the whole
  command succeeds.
- **Error model**: `Cli.UsageException` (exit 2), `InputException` (exit 3),
  `ScriptException` (exit 2, carries line/column) and `SchedulerException` (turned into a
  `ScriptException` at the failing command by the engine).

## Testing

```bash
cd java/day-021-interval-scheduling
make test
```

**139 checks pass.** `IntervalOpsTest` is a dependency-free harness (a small `check(name,
body)` helper instead of JUnit). It covers:

- `KeyOrder` code-point comparison and the catalog (code-point order with U+E000 before
  emoji, duplicates, missing removes, `clear` keeping counters, NUL names, last-field
  resets);
- `mergeSort` comparison counts on known inputs, stability when keys compare equal, both
  key orders, empty and single inputs;
- `schedule`, `weighted` and `merge` on empty, single, touching, nested, tied and maximal
  inputs, exact comparison totals, overflow and boundary weights;
- engine execution, operation counting, `peakIntervals`, runtime error positions, syntax
  errors beating earlier runtime errors, reset semantics;
- exact `--stats` and `--json` text, key padding and `null` handling;
- source decoding (BOM, double BOM, Korean/emoji, invalid offsets, line splitting);
- parser checks for every command, arity/numeric/relation errors, code-point columns with
  Korean/emoji/tabs, NUL and `#` names, first-error-wins;
- CLI argument parsing, help/usage, file and stdin runs, BOM/CRLF files, invalid UTF-8 and
  IO errors;
- **independent references**: brute-force subset enumeration for greedy cardinality
  optimality and weighted optimality (60 random instances each), a recursive/iterative
  weighted reference for exact prefer-skip parity (60 random instances), and a
  coalesce-until-fixed-point merge reference (60 random instances).

## Cross-language parity

`/workspace/.tools/compare21.sh` builds this version warning-free with
`javac -encoding UTF-8 -Xlint:all`, builds the C version warning-free, runs the C test
binary under UBSan, and compares Python, Java and C byte for byte on stdout, stderr and
exit status across **448 cases**: the sample and CLI usage/errors, empty, blank and comment
scripts, BOM/double BOM, CRLF, bare CR and missing final newline, single, touching, nested,
identical-end/start ties, equal-weight prefer-skip tie-breaks, zero weights, max endpoints
and exact weight boundary, every overflow path, churn with `remove`/`clear`/`dump`, Unicode,
Korean, emoji, U+E000, quotes, control and NUL names (including NUL in error messages),
every syntax, runtime, CLI, UTF-8 and IO error with its position, special file names,
standard input, and ten generated stress scripts. Every C run of every identical case is
repeated with the UBSan binary and must match the plain C output.
