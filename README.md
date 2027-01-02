# Daily Projects

Three programs a day — one in **Python**, one in **Java**, one in **C** — written to grow
from small command-line utilities into data structures, algorithms, systems and network
tools, APIs, and complete applications.

Each day solves **the same problem three times**, once in each language. Putting the three
versions next to each other makes the differences between a dynamic language, a statically
typed JVM language, and a manual-memory systems language visible in the code itself: how
data is modelled, how errors travel, and what a test costs to write.

## Why this repository exists

- **Consistency.** One complete, working project every day beats one abandoned large one.
- **Depth.** Every project ships with input validation, readable error messages, automated
  tests, and a README that explains the design — not just a file that runs once.
- **Comparison.** The same specification in three languages, held to the same observable
  behaviour, is a compact way to practise each language on its own terms.
- **Growth.** Complexity increases over time: CLI utilities → data structures and
  algorithms → file, system and network tools → APIs → full applications.

## Repository layout

```
daily-projects/
├── python/
│   ├── day-001-unit-converter/
│   ├── day-002-text-statistics-analyzer/
│   ├── day-003-csv-parser-aggregator/
│   ├── day-004-json-reader/
│   ├── day-005-ini-config-parser/
│   ├── day-006-expression-evaluator/
│   ├── day-007-unified-diff/
│   ├── day-008-deque/
│   ├── day-009-hash-table/
│   ├── day-010-bst/
│   ├── day-011-binary-heap/
│   ├── day-012-trie/
│   ├── day-013-graph/
│   ├── day-014-dsu-kruskal/
│   ├── day-015-dag-critical-path/
│   ├── day-016-knapsack-dp/
│   ├── day-017-edit-distance/
│   ├── day-018-huffman/
│   ├── day-019-nqueens-backtracking/
│   ├── day-020-sudoku-backtracking/
│   └── day-021-interval-scheduling/
├── java/
│   ├── day-001-unit-converter/
│   ├── day-002-text-statistics-analyzer/
│   ├── day-003-csv-parser-aggregator/
│   ├── day-004-json-reader/
│   ├── day-005-ini-config-parser/
│   ├── day-006-expression-evaluator/
│   ├── day-007-unified-diff/
│   ├── day-008-deque/
│   ├── day-009-hash-table/
│   ├── day-010-bst/
│   ├── day-011-binary-heap/
│   ├── day-012-trie/
│   ├── day-013-graph/
│   ├── day-014-dsu-kruskal/
│   ├── day-015-dag-critical-path/
│   ├── day-016-knapsack-dp/
│   ├── day-017-edit-distance/
│   ├── day-018-huffman/
│   ├── day-019-nqueens-backtracking/
│   ├── day-020-sudoku-backtracking/
│   └── day-021-interval-scheduling/
├── c/
│   ├── day-001-unit-converter/
│   ├── day-002-text-statistics-analyzer/
│   ├── day-003-csv-parser-aggregator/
│   ├── day-004-json-reader/
│   ├── day-005-ini-config-parser/
│   ├── day-006-expression-evaluator/
│   ├── day-007-unified-diff/
│   ├── day-008-deque/
│   ├── day-009-hash-table/
│   ├── day-010-bst/
│   ├── day-011-binary-heap/
│   ├── day-012-trie/
│   ├── day-013-graph/
│   ├── day-014-dsu-kruskal/
│   ├── day-015-dag-critical-path/
│   ├── day-016-knapsack-dp/
│   ├── day-017-edit-distance/
│   ├── day-018-huffman/
│   ├── day-019-nqueens-backtracking/
│   ├── day-020-sudoku-backtracking/
│   └── day-021-interval-scheduling/
└── README.md
```

One folder per day, named `day-NNN-<slug>`, inside the folder of its language. Every day
folder contains the source, its tests, and a `README.md` with the problem, the design, the
commands, and sample output.

## Progress

| Day | Date       | Project        | Python                                                       | Java                                                     | C                                                 |
|-----|------------|----------------|:------------------------------------------------------------:|:--------------------------------------------------------:|:-------------------------------------------------:|
| 001 | 2026-12-13 | Unit converter | [✅](python/day-001-unit-converter)                           | [✅](java/day-001-unit-converter)                         | [✅](c/day-001-unit-converter)                     |
| 002 | 2026-12-14 | Text statistics analyser | [✅](python/day-002-text-statistics-analyzer)        | [✅](java/day-002-text-statistics-analyzer)               | [✅](c/day-002-text-statistics-analyzer)           |
| 003 | 2026-12-15 | CSV parser and aggregator | [✅](python/day-003-csv-parser-aggregator)        | [✅](java/day-003-csv-parser-aggregator)                  | [✅](c/day-003-csv-parser-aggregator)              |
| 004 | 2026-12-16 | Strict JSON reader and tree summary | [✅](python/day-004-json-reader)        | [✅](java/day-004-json-reader)                  | [✅](c/day-004-json-reader)              |
| 005 | 2026-12-17 | Layered INI config parser and summary | [✅](python/day-005-ini-config-parser)        | [✅](java/day-005-ini-config-parser)                  | [✅](c/day-005-ini-config-parser)              |
| 006 | 2026-12-18 | Exact arithmetic expression evaluator | [✅](python/day-006-expression-evaluator)        | [✅](java/day-006-expression-evaluator)                  | [✅](c/day-006-expression-evaluator)              |
| 007 | 2026-12-19 | LCS-based unified diff generator | [✅](python/day-007-unified-diff)        | [✅](java/day-007-unified-diff)                  | [✅](c/day-007-unified-diff)              |
| 008 | 2026-12-20 | Double-ended queue with two backends | [✅](python/day-008-deque)        | [✅](java/day-008-deque)                  | [✅](c/day-008-deque)              |
| 009 | 2026-12-21 | Hash table with two collision strategies | [✅](python/day-009-hash-table)        | [✅](java/day-009-hash-table)                  | [✅](c/day-009-hash-table)              |
| 010 | 2026-12-22 | Binary search tree with plain and AVL variants | [✅](python/day-010-bst)        | [✅](java/day-010-bst)                  | [✅](c/day-010-bst)              |
| 011 | 2026-12-23 | Binary heap / priority queue with min and max variants | [✅](python/day-011-binary-heap)        | [✅](java/day-011-binary-heap)                  | [✅](c/day-011-binary-heap)              |
| 012 | 2026-12-24 | Character trie / prefix tree over Unicode code points | [✅](python/day-012-trie)        | [✅](java/day-012-trie)                  | [✅](c/day-012-trie)              |
| 013 | 2026-12-25 | Weighted graph with sorted adjacency lists, BFS, DFS and Dijkstra | [✅](python/day-013-graph)        | [✅](java/day-013-graph)                  | [✅](c/day-013-graph)              |
| 014 | 2026-12-26 | Disjoint set union (union-find) and Kruskal MST | [✅](python/day-014-dsu-kruskal)        | [✅](java/day-014-dsu-kruskal)                  | [✅](c/day-014-dsu-kruskal)              |
| 015 | 2026-12-27 | DAG topological ordering with Kahn's algorithm and critical path | [✅](python/day-015-dag-critical-path)        | [✅](java/day-015-dag-critical-path)                  | [✅](c/day-015-dag-critical-path)              |
| 016 | 2026-12-28 | 0/1 knapsack dynamic programming solver with full 2-D DP table | [✅](python/day-016-knapsack-dp)        | [✅](java/day-016-knapsack-dp)                  | [✅](c/day-016-knapsack-dp)              |
| 017 | 2026-12-29 | Levenshtein edit distance and sequence alignment with full 2-D DP table | [✅](python/day-017-edit-distance)        | [✅](java/day-017-edit-distance)                  | [✅](c/day-017-edit-distance)              |
| 018 | 2026-12-30 | Huffman coding with hand-written heap and Unicode code points | [✅](python/day-018-huffman)        | [✅](java/day-018-huffman)                  | [✅](c/day-018-huffman)              |
| 019 | 2026-12-31 | N-Queens backtracking solver with fixed queens and counters | [✅](python/day-019-nqueens-backtracking)        | [✅](java/day-019-nqueens-backtracking)                  | [✅](c/day-019-nqueens-backtracking)              |
| 020 | 2027-01-01 | Sudoku backtracking solver with givens, candidates and counters | [✅](python/day-020-sudoku-backtracking)        | [✅](java/day-020-sudoku-backtracking)                  | [✅](c/day-020-sudoku-backtracking)              |
| 021 | 2027-01-02 | Greedy interval scheduling & activity selection with hand-written merge sort and weighted DP | [✅](python/day-021-interval-scheduling)        | [✅](java/day-021-interval-scheduling)                  | [✅](c/day-021-interval-scheduling)              |

Legend: ✅ implemented, tested and documented · 🚧 in progress · — not started.

### Day 001 — Unit converter

The same converter in three languages: length, mass, temperature and volume, with unit
aliases, strict numeric input validation, a one-shot CLI, an interactive mode, and an
automated test suite in each language.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`converter.py`](python/day-001-unit-converter/converter.py) | `python3 -m unittest` | 35 tests pass |
| Java 17+ | [`src/Main.java`](java/day-001-unit-converter/src/Main.java) | `java -cp out UnitConverterTest` | 178 checks pass |
| C11 | [`main.c`](c/day-001-unit-converter/main.c) | `make test` | 232 checks pass |

All three print exactly the same result for the same input:

```
$ python3 converter.py 10 km mi
10 km = 6.21371 mi

$ java -cp out Main 10 km mi
10 km = 6.21371 mi

$ ./converter 10 km mi
10 km = 6.21371 mi
```

### Day 002 — Text statistics analyser

The same analyser in three languages: lines, words, characters (Unicode code points), bytes and
sentences, plus a ranked word frequency list, from a file or standard input. Strict UTF-8
decoding, a hand-written argument parser (`--top N`, `--ignore-case`, `--json`), errors with
distinct exit statuses, and one written-down specification that all three versions implement
to the byte.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`textstats/`](python/day-002-text-statistics-analyzer/textstats/cli.py) | `python3 -m unittest` | 91 tests pass |
| Java 17+ | [`src/Main.java`](java/day-002-text-statistics-analyzer/src/Main.java) | `make test` | 95 checks pass |
| C11 | [`main.c`](c/day-002-text-statistics-analyzer/main.c) | `make test` | 139 checks pass |

All three print exactly the same report, including for non-ASCII input:

```
$ python3 -m textstats samples/sample.txt | head -6
$ java -cp out Main samples/sample.txt | head -6
$ ./textstats samples/sample.txt | head -6
lines       6
words       51
characters  272
bytes       272
sentences   5
```

That equality is checked with `diff` across the three implementations, on ASCII and Korean
text, with and without `--ignore-case` and `--json`.

### Day 003 — CSV parser and column aggregator

The same profiler in three languages: an RFC 4180 CSV reader with quoted fields, `""` for a
literal quote and line breaks inside quotes, plus type inference and aggregation per column —
`integer`, `decimal`, `text` or `empty`, how many values and how many are empty, how many are
distinct, and with `--stats` the minimum, maximum, sum and mean. Errors carry a line and a
column; the numbers are scaled integers rather than doubles, so `0.1 + 0.2` is exactly `0.3`
and a sum that would leave 64 bits is a message instead of a wrong answer.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`csvagg/`](python/day-003-csv-parser-aggregator/csvagg/cli.py) | `python3 -m unittest` | 209 tests pass |
| Java 17+ | [`src/Main.java`](java/day-003-csv-parser-aggregator/src/Main.java) | `make test` | 190 checks pass |
| C11 | [`main.c`](c/day-003-csv-parser-aggregator/main.c) | `make test` | 187 checks pass |

All three print the same report, delimiters and quotes included:

```
$ python3 -m csvagg --stats samples/sample.csv | tail -5
$ java -cp out Main --stats samples/sample.csv | tail -5
$ ./csvagg --stats samples/sample.csv | tail -5
column  type     count  empty  distinct  min  max     sum   mean
id      integer      8      0         8    1    8      36   4.50
name    text         8      0         8    -    -       -      -
score   decimal      7      1         7   67   95  576.75  82.39
city    text         7      1         3    -    -       -      -
note    text         3      5         3    -    -       -      -
```

That equality is checked with `diff` across the three implementations for text and JSON
reports, CRLF and bare-CR files, semicolon, tab and space delimiters, Korean column names, and
multiline quoted fields — and for the error messages and exit statuses of malformed input.

### Day 004 — Strict JSON reader, path query and tree summary

The same reader in three languages: a recursive-descent parser for RFC 8259 JSON that builds
a six-kind node tree (objects, arrays, strings, numbers, booleans, null), reports a
deterministic summary — counts by kind, deepest level, the longest string in code points
with a 32-code-point preview, and the smallest and largest number — and selects one value
with `--path` (`user.name`, `items[0].price`, `[2]`). Numbers are stored as the written
literal, never a `float`, and compared exactly with arbitrary-precision decimal scales.
Strings decode every escape including UTF-16 surrogate pairs, reject raw control characters
and lone surrogates; input is strict UTF-8 with one leading BOM ignored; every error gives a
`line N, column M` in code points. Errors keep the same exit statuses as every other day.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`jsonread/`](python/day-004-json-reader/jsonread/cli.py) | `python3 -m unittest` | 244 tests pass |
| Java 17+ | [`src/Main.java`](java/day-004-json-reader/src/Main.java) | `make test` | 242 checks pass |
| C11 | [`main.c`](c/day-004-json-reader/main.c) | `make test` | 262 checks pass |

All three print the same summary, the same path results and the same errors:

```
$ python3 -m jsonread samples/sample.json | head -13
$ java -cp out Main samples/sample.json | head -13
$ ./jsonread samples/sample.json | head -13
input         samples/sample.json
root          object
depth         4
nodes         22
  object      3
  array       2
  string      10
  number      5
  boolean     1
  null        1
longestString 14  "daily-projects"
minNumber     -2.5
maxNumber     1e3
```

```
$ python3 -m jsonread --path owner.name samples/sample.json
$ java -cp out Main --path owner.name samples/sample.json
$ ./jsonread --path owner.name samples/sample.json
안성호

$ python3 -m jsonread --path metrics --json samples/sample.json
$ java -cp out Main --path metrics --json samples/sample.json
$ ./jsonread --path metrics --json samples/sample.json
{"stars":12,"ratio":0.875,"threshold":1e3,"floor":-2.5}
```

That equality is checked with `diff` across the three implementations on 128 cases — summary
text and JSON, Korean keys, emoji, BOM, CRLF, escapes, huge exponents, path selections,
malformed documents, path syntax and lookup errors, CLI usage errors and stdin — comparing
stdout, stderr and exit status.

### Day 005 — Layered INI config parser and summary

The same reader in three languages: a line-oriented INI parser that builds sections and keys —
with the global section for keys before the first header — and layers a base file with any
number of `--override` files, later values winning. Bare values are typed lexically (integer,
decimal, boolean, string) without converting anything, so `1.500` and a hundred-digit integer
come back exactly as written; `"..."` honours backslash escapes including surrogate pairs and
`'...'` is literal. Whole-line comments only, so a `#` inside a value survives. A summary reports
layers, sections and keys (global and named), counts by type, overrides, the longest key path and
the longest value in code points with a 32-code-point preview, and one line per section. `--get`
resolves `section.key` against the sections that exist, taking the longest matching section name.
Every error reads `file: line N, column M` in code points, with exit statuses `0` / `2` / `3`.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`iniconf/`](python/day-005-ini-config-parser/iniconf/cli.py) | `python3 -m unittest` | 246 tests pass |
| Java 17+ | [`src/Main.java`](java/day-005-ini-config-parser/src/Main.java) | `make test` | 227 checks pass |
| C11 | [`main.c`](c/day-005-ini-config-parser/main.c) | `make test` | 207 checks pass |

All three print the same summary, the same selected values and the same errors:

```
$ python3 -m iniconf samples/sample.ini | head -12
$ java -cp out Main samples/sample.ini | head -12
$ ./iniconf samples/sample.ini | head -12
source           samples/sample.ini
sections         3
keys             20
  global         3
  section        17
integers         6
decimals         2
booleans         2
strings          10
overrides        0
longestKey       26  "database.connectionTimeout"
longestValue     31  "/var/log/daily-projects/app.log"
```

```
$ python3 -m iniconf -g server.welcomeMessage samples/sample.ini
$ java -cp out Main -g server.welcomeMessage samples/sample.ini
$ ./iniconf -g server.welcomeMessage samples/sample.ini
안녕하세요, 반갑습니다

$ python3 -m iniconf -g database.port --json samples/sample.ini
$ java -cp out Main -g database.port --json samples/sample.ini
$ ./iniconf -g database.port --json samples/sample.ini
5432
```

That equality is checked with `diff` across the three implementations on 154 cases — summary
text and JSON, one to three layers, CRLF and bare CR, BOM, Korean keys and values, emoji,
quoted and escaped values, every grammar error with its position, query syntax and lookup
errors, CLI usage errors and stdin — comparing stdout, stderr and exit status.

### Day 006 — Exact arithmetic expression evaluator

The same evaluator in three languages: a tokenizer feeds a precedence-climbing parser, which
builds a syntax tree, and an evaluator walks the tree over exact fixed-point numbers held as
scaled 64-bit integers. It supports integers and decimals with up to six fraction digits,
unary `+`/`-`, `+ - * / %`, parentheses, right-associative powers `^` (with negative whole
exponents), variables assigned with `=` and several statements separated by `;` or newlines;
`#` starts a comment. Arithmetic is exact (`0.1 + 0.2` is `0.3`), rounds halves away from zero
and checks a ±10^12 range so overflow is an error rather than a wrong answer. Every syntax,
tokenizer, arithmetic and undefined-variable error reads `file: line N, column M` in code
points, strict UTF-8 decoding reports the byte offset of a bad sequence, one leading BOM is
dropped, `--json` prints results and variables, and exit statuses are `0` / `2` / `3`.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`exprcalc/`](python/day-006-expression-evaluator/exprcalc/cli.py) | `python3 -m unittest` | 136 tests pass |
| Java 17+ | [`src/Main.java`](java/day-006-expression-evaluator/src/Main.java) | `make test` | 189 checks pass |
| C11 | [`main.c`](c/day-006-expression-evaluator/main.c) | `make test` | 181 checks pass |

All three print the same results, JSON and errors:

```
$ python3 -m exprcalc samples/sample.expr | head -4
$ java -cp out Main samples/sample.expr | head -4
$ ./exprcalc samples/sample.expr | head -4
45
48.6
4.05
1024
```

```
$ python3 -m exprcalc -e "x = 1.5; x * 2; y = 2 ^ -1; y + x"
$ java -cp out Main -e "x = 1.5; x * 2; y = 2 ^ -1; y + x"
$ ./exprcalc -e "x = 1.5; x * 2; y = 2 ^ -1; y + x"
3
2

$ python3 -m exprcalc -e "1 / 0"
$ java -cp out Main -e "1 / 0"
$ ./exprcalc -e "1 / 0"
Error: <expr>: line 1, column 3: division by zero.
```

That equality is checked with `diff` across the three implementations on 116 cases — values,
precedence and associativity, decimals and rounding, variables, JSON, every tokenizer,
syntax and runtime error with its position, BOM and CRLF files, invalid UTF-8, Korean text in
an error, standard input, `--eval` forms and CLI usage errors — comparing stdout, stderr and
exit status.

### Day 007 — LCS-based unified diff generator

The same diff tool in three languages: two text files are read as strict UTF-8 (one leading
BOM ignored, invalid bytes reported with their byte offset) and split into lines at LF, CRLF
or bare CR, with a flag for whether the last line had a terminator. An LCS dynamic-programming
table over lines — trimmed of the common prefix and suffix first, capped at 16,000,000 cells,
with a delete-first tie-break — produces a shortest edit script. Changes are grouped into
unified-diff hunks with `--context N` lines on each side (default 3; windows that touch
merge), each with an `@@ -a,b +c,d @@` header, and lines without a terminator get
`\ No newline at end of file`. `--stats` prints a key/value summary and one row per hunk, and
`--json` prints the counts and hunk list. Exit statuses are `0` no differences, `1`
differences found, `2` usage error and `3` unreadable or invalid input.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`unidiff/`](python/day-007-unified-diff/unidiff/cli.py) | `python3 -m unittest` | 164 tests pass |
| Java 17+ | [`src/Main.java`](java/day-007-unified-diff/src/Main.java) | `make test` | 163 checks pass |
| C11 | [`main.c`](c/day-007-unified-diff/main.c) | `make test` | 314 checks pass |

All three print the same unified diff, stats and JSON:

```
$ python3 -m unidiff --stats samples/sample.old.txt samples/sample.new.txt
$ java -cp out Main --stats samples/sample.old.txt samples/sample.new.txt
$ ./unidiff --stats samples/sample.old.txt samples/sample.new.txt
old           samples/sample.old.txt
new           samples/sample.new.txt
identical     no
context       3
oldLines      15
newLines      15
added         4
removed       4
unchanged     11
hunks         2
  hunk 1  @@ -1,7 +1,7 @@  added 3 removed 3
  hunk 2  @@ -10,6 +10,6 @@  added 1 removed 1
```

```
$ python3 -m unidiff samples/sample.old.txt samples/sample.new.txt | head -9
$ java -cp out Main samples/sample.old.txt samples/sample.new.txt | head -9
$ ./unidiff samples/sample.old.txt samples/sample.new.txt | head -9
--- samples/sample.old.txt
+++ samples/sample.new.txt
@@ -1,7 +1,7 @@
 # Daily Projects
-Day 006: expression evaluator
-- exact fixed-point arithmetic
-- precedence climbing
+Day 007: unified diff generator
+- line-by-line LCS comparison
```

That equality is checked with `diff` across the three implementations on 123 cases — diff,
stats and JSON output, context sizes 0 to 4, identical and empty files, missing final
newlines, CRLF and bare CR input, BOM, Korean and emoji content, file names with quotes,
backslashes and Korean text, delete-first ties and repeated lines, hunk merge boundaries,
invalid UTF-8 at several byte offsets, too-large inputs, standard input and CLI usage errors —
comparing stdout, stderr and exit status.

### Day 008 — Double-ended queue with two backends

The same deque in three languages, built from scratch **twice**: once over a growable
circular array (ring buffer) and once over a doubly linked list of nodes, selected with
`--backend array|list`. One operation script drives both — `push_front`, `push_back`,
`pop_front`, `pop_back`, `peek_front`, `peek_back`, `get`, `size`, `empty`, `clear`,
`dump` — with blank lines, whole-line `#` comments, `line N, column M` errors in code
points, strict UTF-8 input (one leading BOM dropped, invalid bytes reported with their byte
offset) and LF/CRLF/bare CR line endings. The array grows by doubling (initial 8 slots,
counted as reallocations); `--capacity N` bounds the size for both backends. `--stats` and
`--json` report backend, capacity, limit, size, peak size, operations, pushes, pops,
reallocations, nodes and final contents. Exit statuses are `0` success, `2` usage or
script error (syntax, underflow, capacity, out-of-range index; the script is parsed before
it runs so a syntax error wins over an earlier runtime failure) and `3` unreadable script
or invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`dequeops/`](python/day-008-deque/dequeops/cli.py) | `python3 -m unittest` | 207 tests pass |
| Java 17+ | [`src/Main.java`](java/day-008-deque/src/Main.java) | `make test` | 185 checks pass |
| C11 | [`main.c`](c/day-008-deque/main.c) | `make test` | 430 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ python3 -m dequeops samples/sample.dq
$ java -cp out Main samples/sample.dq
$ ./dequeops samples/sample.dq
[안녕, a, b]
안녕
b
a
[👋, a]
2
false
true
[]
```

```
$ python3 -m dequeops --stats --backend list samples/sample.dq
$ java -cp out Main --stats --backend list samples/sample.dq
$ ./dequeops --stats --backend list samples/sample.dq
backend         list
capacity        -
limit           none
size            0
peakSize        3
operations      14
pushes          4
pops            2
reallocations   0
nodes           0
contents        []
```

```
$ printf 'push_back a\npush_back b\npush_back c\n' | python3 -m dequeops --capacity 2
$ printf 'push_back a\npush_back b\npush_back c\n' | java -cp out Main --capacity 2
$ printf 'push_back a\npush_back b\npush_back c\n' | ./dequeops --capacity 2
Error: <stdin>: line 3, column 1: push_back exceeds the capacity of 2.
```

That equality is checked with `cmp` across the three implementations on 322 cases — output,
stats and JSON for both backends, growth and ring wrap-around, capacity limits, Korean,
emoji and NUL values, CRLF and bare CR, BOM, comments and whitespace, every syntax and
runtime error with its position, invalid UTF-8 at several byte offsets, missing files,
standard input and CLI usage errors — comparing stdout, stderr and exit status.

### Day 009 — Hash table with two collision strategies

The same hash table in three languages, built from scratch **twice**: once with separate
chaining (an array of buckets, each a singly linked list of nodes) and once with open
addressing (linear probing with tombstone deletion), selected with
`--strategy chaining|probing`. Both use the same 64-bit FNV-1a hash over the UTF-8 bytes of
the key (`hash K` prints the 16 hex digits), a power-of-two capacity with
`hash & (capacity - 1)` as the home index, and the same three-quarters load-factor growth
(`(size + 1) * 4 > capacity * 3` for chaining, `(used + 1) * 4 > capacity * 3` counting
tombstones for probing), with the same rehash order — so bucket layouts, probe counts,
maximum chain/probe lengths and resize counts match across Python, Java and C. One
operation script drives both — `put`, `get`, `delete`, `has`, `hash`, `size`, `empty`,
`clear`, `keys`, `load`, `dump` — with blank lines, whole-line `#` comments, `line N,
column M` errors in code points, strict UTF-8 input (one leading BOM dropped, invalid bytes
reported with their byte offset) and LF/CRLF/bare CR line endings. `--capacity N` sets the
initial bucket count (a power of two from 4 to 1,048,576). `--stats` and `--json` report
strategy, capacity, size, peak size, load factor, operations, puts, overwrites, deletes,
lookups, resizes, collisions, probes, max chain (chaining), max probe and tombstones
(probing), buckets used and the entries sorted by key in code-point order. Exit statuses
are `0` success, `2` usage or script error (syntax, missing key, maximum capacity; the
script is parsed before it runs so a syntax error wins over an earlier runtime failure) and
`3` unreadable script or invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`hashops/`](python/day-009-hash-table/hashops/cli.py) | `python3 -m unittest` | 196 tests pass |
| Java 17+ | [`src/Main.java`](java/day-009-hash-table/src/Main.java) | `make test` | 187 checks pass |
| C11 | [`main.c`](c/day-009-hash-table/main.c) | `make test` | 581 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ python3 -m hashops samples/sample.ht
$ java -cp out Main samples/sample.ht
$ ./hashops samples/sample.ht
true
Grace
[lang, name]
2
false
6: name=Grace
0.125
세상
c350dc13bddecc69
[name, 안녕, 👋]
3
true
```

```
$ python3 -m hashops --stats --strategy probing samples/sample.ht
$ java -cp out Main --stats --strategy probing samples/sample.ht
$ ./hashops --stats --strategy probing samples/sample.ht
strategy        probing
capacity        8
size            0
peakSize        3
loadFactor      0.000
operations      20
puts            5
overwrites      1
deletes         1
lookups         4
resizes         0
collisions      0
probes          12
maxChain        -
maxProbe        3
tombstones      0
bucketsUsed     0
entries         []
```

```
$ printf 'put a 1\nget a\nget missing\n' | python3 -m hashops
$ printf 'put a 1\nget a\nget missing\n' | java -cp out Main
$ printf 'put a 1\nget a\nget missing\n' | ./hashops
Error: <stdin>: line 3, column 1: key 'missing' not found.
```

That equality is checked with `cmp` across the three implementations on 378 cases — output,
stats and JSON for both strategies, collisions, tombstones, resizes, Korean, emoji and NUL
keys/values, CRLF and bare CR, BOM, every syntax and runtime error with its position,
invalid UTF-8 at several byte offsets, missing files, standard input and CLI usage errors —
comparing stdout, stderr and exit status.

### Day 010 — Binary search tree with plain and AVL variants

The same binary search tree in three languages, built from scratch **twice**: an unbalanced
plain BST and a self-balancing AVL tree, selected with `--variant plain|avl`. Every node is
an explicit object holding a key/value pair, left and right children and its height (empty
tree 0, leaf 1); no library map or tree stands in for the tree. The AVL variant refreshes
heights on the path back to the root after every insert and delete and repairs a node that
leaves balance −1..1 with one of four rotation cases — `LL` and `RR` (one basic rotation) or
`LR` and `RL` (two) — counting `ll`, `rr`, `lr`, `rl` and the basic-rotation total
(`rotations = ll + rr + 2 * (lr + rl)`; plain prints `-`/`null`). One operation script
drives both variants — `insert K V`, `search K`, `contains K`, `delete K`, `min`, `max`,
`predecessor K`, `successor K`, `height`, `size`, `empty`, `clear`,
`traversal inorder|preorder|postorder|level`, `between LO HI`, `dump` — with blank lines,
whole-line `#` comments, `line N, column M` errors in code points, strict UTF-8 input (one
leading BOM dropped, invalid bytes reported with their byte offset) and LF/CRLF/bare CR line
endings. Two-child deletion replaces the node with its in-order successor and counts deletes
by case (`deletesLeaf`, `deletesOneChild`, `deletesTwoChildren`); `between` is an inclusive
pruned in-order walk; every operation is iterative with an explicit stack, so sorted-key
stress trees never exhaust the call stack. Keys are ordered by Unicode code point (Python
string order, explicit code-point comparison in Java because UTF-16 order would put emoji
below U+E000, UTF-8 byte order in C). `--stats` and `--json` report variant, nodes, peak
nodes, height, leaves, operations, inserts, overwrites, deletes by case, lookups,
comparisons, rotations (total, LL, RR, LR, RL) and the keys sorted by code point. Exit
statuses are `0` success, `2` usage or script error (syntax, missing key, empty tree, no
predecessor/successor; the script is parsed before it runs so a syntax error wins over an
earlier runtime failure) and `3` unreadable script or invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`bstops/`](python/day-010-bst/bstops/cli.py) | `python3 -m unittest` | 207 tests pass |
| Java 17+ | [`src/Main.java`](java/day-010-bst/src/Main.java) | `make test` | 213 checks pass |
| C11 | [`main.c`](c/day-010-bst/main.c) | `make test` | 979 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ python3 -m bstops samples/sample.bst
$ java -cp out Main samples/sample.bst
$ ./bstops samples/sample.bst
6
3
false
true
false
d
10
50
30
50
20
30
[10, 20, 25, 30, 40, 50]
[30, 20, 10, 25, 40, 50]
[10, 25, 20, 50, 40, 30]
[30, 20, 40, 10, 25, 50]
[20, 25, 30, 40]
30=c (h=3, bf=0)
  20=b (h=2, bf=0)
    10=a (h=1, bf=0)
    25=f (h=1, bf=0)
  40=d (h=2, bf=-1)
    50=e (h=1, bf=0)
FORTY
3
3
[10, 20, 50]
50=e (h=3, bf=2)
  20=b (h=2, bf=1)
    10=a (h=1, bf=0)
10
👋
[10, 20, 50, 안녕, 👋]
[안녕, 👋]
false
[10, 20, 50, 👋]
true
0
0
```

```
$ python3 -m bstops --variant avl --stats samples/sample.bst
$ java -cp out Main --variant avl --stats samples/sample.bst
$ ./bstops --variant avl --stats samples/sample.bst
variant               avl
nodes                 0
peakNodes             6
height                0
leaves                0
operations            47
inserts               9
overwrites            1
deletes               4
deletesLeaf           1
deletesOneChild       1
deletesTwoChildren    2
lookups               5
comparisons           70
rotations             6
ll                    2
rr                    2
lr                    0
rl                    1
keys                  []
```

```
$ printf 'insert b 2\ninsert a 1\nsearch missing\n' | python3 -m bstops
$ printf 'insert b 2\ninsert a 1\nsearch missing\n' | java -cp out Main
$ printf 'insert b 2\ninsert a 1\nsearch missing\n' | ./bstops
Error: <stdin>: line 3, column 1: key 'missing' not found.
```

That equality is checked with `cmp` across the three implementations on 386 cases — output,
stats and JSON for both variants, every LL/RR/LR/RL rotation and deletion rotation, all four
traversals, inclusive/inverted ranges, Korean, emoji, U+E000 and NUL keys/values, sorted and
reverse-sorted 200-key stress trees, 1500-node skewed plain trees, CRLF and bare CR, BOM,
every syntax and runtime error with its position, invalid UTF-8 at several byte offsets,
missing files, standard input and CLI usage errors — comparing stdout, stderr and exit
status. The Java build is warning-free under `javac -Xlint:all`, and the C build is
warning-free under `-Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`).

### Day 011 — Binary heap / priority queue with min and max variants

The same binary heap in three languages, built from scratch as an **array-backed complete
binary tree** (index `i` has parent `(i - 1) // 2` and children `2*i + 1`, `2*i + 2`; no
library heap). `--variant min|max` selects a min-heap (default) or max-heap; entries are
`(key, value, seq)` with a strictly increasing insertion sequence number, so keys order by
Unicode code point and **equal keys always pop FIFO** in both variants. One operation script
drives it — `push K V`, `pop`, `peek`, `size`, `empty`, `clear`, `contains K`, `delete K`,
`build K=V ...`, `sort`, `dump` — with blank lines, whole-line `#` comments, `line N, column
M` errors in code points, strict UTF-8 input (one leading BOM dropped, invalid bytes reported
with their byte offset) and LF/CRLF/bare CR line endings. `delete K` scans the array for the
first matching key, swaps it with the last slot and repairs by sift-up or sift-down; `build`
replaces the contents (split at the first `=`; value may be empty) and runs bottom-up Floyd
heapify; `sort` is a non-destructive heapsort on a copy that prints `key=value` lines in
extraction order; `dump` prints pre-order tree lines `<indent><index>: <key>=<value>`. The
counters are written down and identical across languages — `comparisons`, `swaps`, `siftUps`,
`siftDowns`, `reallocations`, `operations`, `pushes`, `pops`, `deletes`, `builds`, `sorts`,
`size`, `peakSize`, `capacity`. Capacity starts at 0, the first growth allocates 8 slots and
later growth doubles. `--stats` and `--json` report all of it plus `entries` in array order
(`[k=v, ...]` / `[{"key": ..., "value": ...}]`). Exit statuses are `0` success, `2` usage or
script error (syntax, empty heap, missing key; the script is parsed before it runs so a
syntax error wins over an earlier runtime failure) and `3` unreadable script or invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`heapops/`](python/day-011-binary-heap/heapops/cli.py) | `python3 -m unittest` | 160 tests pass |
| Java 17+ | [`src/Main.java`](java/day-011-binary-heap/src/Main.java) | `make test` | 137 checks pass |
| C11 | [`main.c`](c/day-011-binary-heap/main.c) | `make test` | 459 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ python3 -m heapops samples/sample.heap
$ java -cp out Main samples/sample.heap
$ ./heapops samples/sample.heap
6
false
10=a
true
false
0: 10=a
  1: 20=b
    3: 30=c
    4: 40=d
  2: 20=B
    5: 50=e
10=a
20=b
4
2
40=d
50=e
7
0: 1=a
  1: 4=d
    3: 9=i
    4: 8=h
  2: 3=c
    5: 5=e
    6: 7=g
1=a
1=a
3=c
4=d
5=e
7=g
8=h
9=i
1=a
3=c
4=d
5=e
7=g
8=h
9=i
4=d
4=d
5=e
5=오
7=g
8=h
9=i
안녕=세상
👋=반가워
false
4=d
5=e
5=오
7=g
8=h
9=i
안녕=세상
0
true
```

```
$ python3 -m heapops --variant max --stats samples/sample.heap
$ java -cp out Main --variant max --stats samples/sample.heap
$ ./heapops --variant max --stats samples/sample.heap
variant               max
size                  0
peakSize              8
capacity              8
operations            41
pushes                10
pops                  4
deletes               4
builds                1
sorts                 5
comparisons           108
swaps                 75
siftUps               12
siftDowns             35
reallocations         1
entries               []
```

```
$ printf 'push k first\npush k second\npop\n' | python3 -m heapops
$ printf 'push k first\npush k second\npop\n' | java -cp out Main
$ printf 'push k first\npush k second\npop\n' | ./heapops
k=first

$ printf 'pop\n' | python3 -m heapops
Error: <stdin>: line 1, column 1: heap is empty.
```

That equality is checked with `cmp` across the three implementations on 388 cases — output,
stats and JSON for both variants, FIFO tie-breaking, Floyd bulk builds of up to 120 entries,
every delete repair path (root, last slot, middle sift-up and sift-down, duplicates), heap
stress scripts with sorted, reverse-sorted, duplicate-heavy and churned data, Korean, emoji,
U+E000 and NUL keys/values, BOM and CRLF/bare CR line endings, every syntax and runtime error
with its position, invalid UTF-8 at several byte offsets, missing files, directories,
standard input and CLI usage errors — comparing stdout, stderr and exit status. The Java
build is warning-free under `javac -encoding UTF-8 -Xlint:all`, and the C build is
warning-free under `-Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`).

### Day 012 — Character trie / prefix tree over Unicode code points

The same trie in three languages, built from scratch over **Unicode code points**: every
node keeps its children in a **sorted dynamic array** of `(code_point, child)` edges — no
hash map and no library tree — plus a word-end flag and a **subtree word count**, so the
tree shape, traversal order and counters match across Python, Java and C. One operation
script drives it — `insert W`, `contains W`, `startsWith P`, `count P`, `delete W`,
`keys P`, `longestPrefix T`, `build W ...`, `size`, `nodes`, `height`, `empty`, `clear`,
`dump` — with blank lines, whole-line `#` comments, `line N, column M` errors in code
points, strict UTF-8 input (one leading BOM dropped, invalid bytes reported with their byte
offset) and LF/CRLF/bare CR line endings. Inserting a word already stored counts
`duplicates`; `delete W` clears the word and **prunes dead nodes bottom-up** (the first node
on the path whose subtree count reaches zero has its whole subtree detached), counting
`prunedNodes`; `keys P` lists matching words in code-point order as `[w1, w2]`;
`longestPrefix T` prints the longest stored word that is a prefix of `T` (or a runtime
error `no stored word is a prefix of 'T'.`); `build W ...` clears the trie and inserts its
words in order, counting attempts like `insert`. The root always exists and counts as a
node (`nodes == 1`, `height == 0` when empty); `dump` prints a pre-order tree view with
`U+XXXX` labels, the character (C0 controls and DEL escaped as `\uXXXX`), `(words=N)` and a
`terminal` marker. Keys are ordered by Unicode code point (Python `str` order, explicit
code-point comparison in Java because UTF-16 order would put emoji below U+E000, decoded
UTF-8 code points in C with lengths keeping embedded NUL distinct). `--stats` and `--json`
report `size`, `peakSize`, `nodes`, `peakNodes`, `height`, `operations`, `inserts`,
`duplicates`, `deletes`, `prunedNodes`, `lookups`, `builds`, `charsVisited` and `words`
(all stored words in code-point order). Exit statuses are `0` success, `2` usage or script
error (syntax, missing word, no prefix match; the script is parsed before it runs so a
syntax error wins over an earlier runtime failure) and `3` unreadable script or invalid
UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`trieops/`](python/day-012-trie/trieops/cli.py) | `python3 -m unittest` | 145 tests pass |
| Java 17+ | [`src/Main.java`](java/day-012-trie/src/Main.java) | `make test` | 139 checks pass |
| C11 | [`main.c`](c/day-012-trie/main.c) | `make test` | 364 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ python3 -m trieops samples/sample.trie
$ java -cp out Main samples/sample.trie
$ ./trieops samples/sample.trie
8
21
11
true
false
true
false
true
true
false
4
5
5
0
[app, apple, application, apply]
[app, apple, application, apply, apt]
[]
application
apple
안녕하세요
U+0061 a (words=5)
  U+0070 p (words=5)
    U+0070 p (words=4, terminal)
      U+006C l (words=3)
        U+0065 e (words=1, terminal)
        ...
U+1F44B 👋 (words=1, terminal)
```

```
$ python3 -m trieops --stats samples/sample.trie
$ java -cp out Main --stats samples/sample.trie
$ ./trieops --stats samples/sample.trie
size                  0
peakSize              8
nodes                 1
peakNodes             21
height                0
operations            54
inserts               14
duplicates            1
deletes               6
prunedNodes           15
lookups               23
builds                1
charsVisited          153
words                 []
```

```
$ printf 'insert cat\n  delete car\n' | python3 -m trieops
$ printf 'insert cat\n  delete car\n' | java -cp out Main
$ printf 'insert cat\n  delete car\n' | ./trieops
Error: <stdin>: line 2, column 3: word 'car' not found.
```

That equality is checked with `cmp` across the three implementations on 307 cases — output,
stats and JSON, insertion and duplicates, deletes and bottom-up pruning, `keys`/`count`/
`startsWith`/`longestPrefix`, bulk `build`, stress scripts (200 words, 300-character chain,
80-command churn, 60 Unicode words), Korean, emoji, U+E000 and NUL words and prefixes, BOM
and CRLF/bare CR line endings, every syntax and runtime error with its position, invalid
UTF-8 at several byte offsets, missing files, directories, standard input and CLI usage
errors — comparing stdout, stderr and exit status. The Java build is warning-free under
`javac -encoding UTF-8 -Xlint:all`, and the C build is warning-free under
`-Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`).

### Day 013 — Weighted graph with sorted adjacency lists, BFS, DFS and Dijkstra

The same weighted graph in three languages, built from scratch with **sorted adjacency
lists**: vertices live in a sorted array searched by binary search, each vertex keeps its
outgoing edges in a sorted array searched by binary search (no hash map, no library graph),
and every traversal walks edges in Unicode code-point order (Python `str`, explicit
code-point comparison in Java via `KeyOrder.compare`, `memcmp` over UTF-8 bytes in C with
explicit lengths keeping embedded NUL distinct). `--variant undirected|directed` (default
`undirected`) selects a graph where `addEdge U V W` stores an edge at both endpoints and
counts it once in `edges`, or a directed arc counted once. One operation script drives it —
`addVertex V`, `addEdge U V W`, `removeEdge U V`, `hasEdge U V`, `neighbors V`, `degree V`,
`vertices`, `edges`, `empty`, `clear`, `bfs START`, `dfs START`, `connected A B`,
`components`, `distances START`, `shortestPath START END`, `dump` — with blank lines,
whole-line `#` comments, `line N, column M` errors in code points, strict UTF-8 input (one
leading BOM dropped, invalid bytes reported with their byte offset) and LF/CRLF/bare CR line
endings. Weights are non-negative signed 64-bit integers validated by the parser (`0` to
`9223372036854775807`, leading zeros allowed, negatives/overflow are syntax errors at the
weight's column). `addVertex` rejects duplicates, `addEdge` auto-creates endpoints and
replaces an existing weight, self-loops are rejected, `removeEdge` errors on a missing edge,
and `neighbors`/`degree` error on a missing vertex. `bfs` prints `[a, b, c]`; `dfs` is
iterative with an explicit stack pushing neighbours in reverse order; `connected A B` checks
reachability (`A == B` is true); `components` prints `[[a, b], [c]]` — connected components,
or **weakly connected** components for the directed variant. `distances START` runs
**Dijkstra from scratch with a hand-written binary min-heap** (`(distance, vertex index)`
ordered, lazy entries, stale pops skipped, strict improvements only so name-order
tie-breaks are deterministic) and prints `[a=0, b=3, c=inf]`; `shortestPath START END` prints
`[a, c, b, d, e, f] = 13` or the runtime error `no path from 'A' to 'B'.`; a sum above
2^63 - 1 is the runtime error `distance overflow on edge 'U' -> 'V'.`. `dump` prints
`name: [n(w), ...]` per vertex. `--stats` and `--json` report `variant`, `vertices`,
`peakVertices`, `edges`, `peakEdges`, `operations`, `adds`, `removes`, `lookups`,
`traversals`, `dijkstraRuns`, `relaxations`, `heapPushes`, `heapPops` and `vertexNames`.
Exit statuses are `0` success, `2` usage or script error (the script is parsed before it
runs so a syntax error wins over an earlier runtime failure) and `3` unreadable script or
invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`graphops/`](python/day-013-graph/graphops/cli.py) | `python3 -m unittest` | 193 tests pass |
| Java 17+ | [`src/Main.java`](java/day-013-graph/src/Main.java) | `make test` | 179 checks pass |
| C11 | [`main.c`](c/day-013-graph/main.c) | `make test` | 420 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ python3 -m graphops --stats samples/sample.graph
$ java -cp out Main --stats samples/sample.graph
$ ./graphops --stats samples/sample.graph
variant               undirected
vertices              0
peakVertices          11
edges                 0
peakEdges             12
operations            52
adds                  17
removes               1
lookups               15
traversals            8
dijkstraRuns          9
relaxations           124
heapPushes            58
heapPops              58
vertexNames           []
```

```
$ printf 'addEdge a b 3\naddVertex z\nshortestPath a z\n' | python3 -m graphops
$ printf 'addEdge a b 3\naddVertex z\nshortestPath a z\n' | java -cp out Main
$ printf 'addEdge a b 3\naddVertex z\nshortestPath a z\n' | ./graphops
Error: <stdin>: line 3, column 1: no path from 'a' to 'z'.
```

That equality is checked with `cmp` across the three implementations on 373 cases — output,
stats and JSON, both variants, BFS/DFS/connected/components, Dijkstra distances and paths,
zero weights, disconnected graphs, overflow, name-order tie-breaking, weight updates and
removals, stress scripts (150 vertices / 440 edges / 655 commands, a 600-vertex chain,
300-operation churn, 60 Unicode vertices), Korean, emoji, U+E000 and NUL vertex names, BOM
and CRLF/bare CR line endings, every syntax and runtime error with its position, invalid
UTF-8 at several byte offsets, missing files, directories, standard input and CLI usage
errors — comparing stdout, stderr and exit status. The Java build is warning-free under
`javac -encoding UTF-8 -Xlint:all`, and the C build is warning-free under
`-Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`).

### Day 014 — Disjoint set union (union-find) and Kruskal minimum spanning tree

The same disjoint set union and Kruskal minimum spanning tree in three languages, built from
scratch on two integer arrays indexed by **vertex index** (the insertion position in the
vertex array): `parent[i]` and `size[i]` (or `sizes[i]`). **Find** is iterative with **full
path compression** (walk up to the root counting parent hops, then re-link every visited
node to the root counting each re-linked pointer); **union** is **union by size**, and on
equal sizes the root with the **smaller vertex index** stays root, so the forest shape and
every counter are deterministic across the three languages. One operation script drives it —
`add V`, `union A B`, `find A`, `same A B`, `size A`, `components`, `edge U V W`, `mst`,
`dump`, `clear` — with blank lines, whole-line `#` comments, `line N, column M` errors in
code points, strict UTF-8 input (one leading BOM dropped, invalid bytes reported with their
byte offset) and LF/CRLF/bare CR line endings. `add` adds a singleton (`vertex 'V' already
exists.` on a duplicate); `union`, `find`, `same`, `size` and `edge` require their vertices to
exist (`vertex 'V' does not exist.`, first argument checked first); `union` inside one set is
counted in `noops`, not `unions`; `components` prints `[[a, b], [c]]` with members in
code-point order and components ordered by their smallest member, calling the counted find
once per vertex; `dump` is a read-only view of the arrays in vertex-index order
(`name: parent=P, size=S, root=R`, no compression and no counting). `edge U V W` rejects
self-loops (`self-loop on 'U' is not allowed.`), accepts non-negative int64 weights validated
by the parser (`0` to `9223372036854775807`), stores the edge normalised to code-point order
(`u-v(w)`), and keeps parallel edges in insertion order. **`mst`** copies the recorded edges
and sorts them with a **hand-written stable bottom-up iterative merge sort** keyed by
`(weight, min(u, v), max(u, v))` (no library sort), then runs Kruskal over the sorted copy
with a **fresh** DSU so the interactive state and its find counters never move: cycle-closing
edges are skipped, accepted edges are printed in accepted order as `[a-b(1), b-c(2)] = 3`,
and a forest that does not span every vertex appends ` (disconnected: K components)`. The
total weight is added with checked 64-bit arithmetic (`total weight overflow on edge 'u-v'.`
above 2^63 - 1). `clear` drops vertices, edges, DSU state and `lastMstWeight` while keeping
the cumulative counters. `--stats` and `--json` report `vertices`, `peakVertices`, `edges`,
`componentCount`, `operations`, `adds`, `unions`, `noops`, `finds`, `findSteps`,
`pathCompressions`, `mstRuns`, `sorts`, `comparisons`, `edgesExamined`, `edgesAccepted` and
`lastMstWeight` (`-` / `null` before the first `mst` and after `clear`). Exit statuses are
`0` success, `2` usage or script error (the script is parsed before it runs so a syntax error
wins over an earlier runtime failure) and `3` unreadable script or invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`dsuops/`](python/day-014-dsu-kruskal/dsuops/cli.py) | `python3 -m unittest` | 165 tests pass |
| Java 17+ | [`src/Main.java`](java/day-014-dsu-kruskal/src/Main.java) | `make test` | 138 checks pass |
| C11 | [`main.c`](c/day-014-dsu-kruskal/main.c) | `make test` | 465 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ python3 -m dsuops --stats samples/sample.dsu
$ java -cp out Main --stats samples/sample.dsu
$ ./dsuops --stats samples/sample.dsu
vertices              3
peakVertices          8
edges                 2
componentCount        1
operations            56
adds                  13
unions                6
noops                 1
finds                 43
findSteps             17
pathCompressions      1
mstRuns               4
sorts                 4
comparisons           66
edgesExamined         32
edgesAccepted         18
lastMstWeight         7
```

```
$ printf 'add a\nadd b\nunion a b\nedge a b 3\nmst\n' | python3 -m dsuops
$ printf 'add a\nadd b\nunion a b\nedge a b 3\nmst\n' | java -cp out Main
$ printf 'add a\nadd b\nunion a b\nedge a b 3\nmst\n' | ./dsuops
[a-b(3)] = 3
```

```
$ printf 'add 가\nadd 가\n' | python3 -m dsuops
$ printf 'add 가\nadd 가\n' | java -cp out Main
$ printf 'add 가\nadd 가\n' | ./dsuops
Error: <stdin>: line 2, column 1: vertex '가' already exists.
```

That equality is checked with `cmp` across the three implementations on 499 cases — output,
stats and JSON, every operation, union-by-size and index tie-breaks, path compression,
connected and disconnected forests, zero and maximum weights, overflow, parallel edges,
stress scripts (600-vertex chain and union chain, a 200-vertex / 600-edge random graph, a
128-vertex path-compression stress, 60-vertex multi-weight graphs), Korean, emoji, U+E000 and
NUL vertex names, BOM and CRLF/bare CR line endings, every syntax and runtime error with its
position, invalid UTF-8 at several byte offsets, missing files, directories, special file
names, standard input and CLI usage errors — comparing stdout, stderr and exit status. The
Java build is warning-free under `javac -encoding UTF-8 -Xlint:all`, and the C build is
warning-free under `-Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.

### Day 015 — DAG topological ordering with Kahn's algorithm and critical path

The same directed weighted graph (a DAG model) with topological ordering and critical path
in three languages, built from scratch on a **sorted vertex array** (binary search by name;
a vertex's index is its rank in Unicode code-point order) with **adjacency lists in
insertion order** — no library heap, sort, hash map or graph. One operation script drives it
— `addVertex V`, `addEdge U V W`, `vertices`, `edges`, `empty`, `toposort`, `schedule`,
`criticalPath`, `dump`, `clear` — with blank lines, whole-line `#` comments, `line N,
column M` errors in code points, strict UTF-8 input (one leading BOM dropped, invalid bytes
reported with their byte offset) and LF/CRLF/bare CR line endings. `addVertex` adds an
isolated vertex (`vertex 'V' already exists.` on a duplicate); `addEdge` requires both
endpoints to exist (the first checked first: `vertex 'U' does not exist.`), rejects
self-loops (`self-loop on 'U' is not allowed.`), accepts non-negative int64 weights validated
by the parser (`0` to `9223372036854775807`) and **keeps parallel edges** in insertion
order, each counted in the target's in-degree. **`toposort`** runs **Kahn's algorithm** with
a **hand-written array-backed binary min-heap** of vertex indices, so at every step the
**code-point-smallest ready vertex** is emitted; heap pushes, pops and comparisons are
counted, and when fewer than `|V|` vertices are emitted the run fails with
`cycle detected: [u, v, ...].` listing the vertices still holding an in-degree above zero
(including downstream vertices) in code-point order. **`schedule`** and **`criticalPath`**
add a **forward pass** (`earliest[v] = max(0, max_{u->v}(earliest[u] + w))`, checked 64-bit
addition with `earliest time overflow on edge 'U' -> 'V'.`), a **backward pass**
(`latest[u] = min(totalDuration, min_{u->v}(latest[v] - w))`, `slack = latest - earliest`)
and report the project duration as `lastDuration`; `schedule` prints one line per vertex in
topological order (`name: earliest=E, latest=L, slack=S`), and **`criticalPath`** prints the
**lexicographically smallest** (by Unicode code point) critical path `[a, b, c] = D`, found
by walking from the smallest critical source along the smallest critical successor (an arc
whose endpoints both have slack 0 and where `earliest[U] + w == earliest[V]`). `clear` drops
vertices, edges and the last-run results while keeping the cumulative counters. `--stats`
and `--json` report `vertices`, `peakVertices`, `edges`, `peakEdges`, `operations`, `adds`,
`topoRuns`, `scheduleRuns`, `criticalRuns`, `heapPushes`, `heapPops`, `comparisons`,
`edgesExamined`, `lastDuration`, `lastOrder` and `lastCriticalPath` (`-` / `null` before the
first run that produces them and after `clear`, `[]` for an empty graph). Exit statuses are
`0` success, `2` usage or script error (the script is parsed before it runs so a syntax error
wins over an earlier runtime failure) and `3` unreadable script or invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`dagops/`](python/day-015-dag-critical-path/dagops/cli.py) | `python3 -m unittest` | 149 tests pass |
| Java 17+ | [`src/Main.java`](java/day-015-dag-critical-path/src/Main.java) | `make test` | 130 checks pass |
| C11 | [`main.c`](c/day-015-dag-critical-path/main.c) | `make test` | 620 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ python3 -m dagops --stats samples/sample.dag
$ java -cp out Main --stats samples/sample.dag
$ ./dagops --stats samples/sample.dag
vertices              1
peakVertices          8
edges                 0
peakEdges             10
operations            42
adds                  19
topoRuns              4
scheduleRuns          4
criticalRuns          4
heapPushes            69
heapPops              69
comparisons           48
edgesExamined         290
lastDuration          0
lastOrder             [solo]
lastCriticalPath      [solo]
```

```
$ printf 'addVertex a\naddVertex b\naddVertex c\naddEdge a b 3\naddEdge b c 4\naddEdge a c 10\ncriticalPath\n' | python3 -m dagops
$ printf 'addVertex a\naddVertex b\naddVertex c\naddEdge a b 3\naddEdge b c 4\naddEdge a c 10\ncriticalPath\n' | java -cp out Main
$ printf 'addVertex a\naddVertex b\naddVertex c\naddEdge a b 3\naddEdge b c 4\naddEdge a c 10\ncriticalPath\n' | ./dagops
[a, c] = 10
```

```
$ printf 'addVertex a\naddVertex b\naddEdge a b 1\naddEdge b a 1\ntoposort\n' | python3 -m dagops
$ printf 'addVertex a\naddVertex b\naddEdge a b 1\naddEdge b a 1\ntoposort\n' | java -cp out Main
$ printf 'addVertex a\naddVertex b\naddEdge a b 1\naddEdge b a 1\ntoposort\n' | ./dagops
Error: <stdin>: line 5, column 1: cycle detected: [a, b].
```

That equality is checked with `cmp` across the three implementations on 499 cases — output,
stats and JSON, every operation, diamonds, chains, disconnected graphs, empty and
single-vertex graphs, zero weights, parallel edges, ready tie-breaks, cycles of several
shapes, maximum weights and overflow, stress scripts (300-vertex chain, 200-vertex /
600-edge random DAG, 150 ready vertices, 16-vertex complete tie DAG, 120-vertex cycle,
80 Unicode vertices), Korean, emoji, U+E000 and NUL vertex names, BOM and CRLF/bare CR line
endings, every syntax and runtime error with its position, invalid UTF-8 at several byte
offsets, missing files, directories, special file names, standard input and CLI usage
errors — comparing stdout, stderr and exit status. The Java build is warning-free under
`javac -encoding UTF-8 -Xlint:all`, and the C build is warning-free under
`-Wall -Wextra -Wpedantic` and clean under UBSan (`-fsanitize=undefined
-fno-sanitize-recover=all`) on every case.

### Day 016 — 0/1 knapsack dynamic programming solver with full 2-D DP table

The same 0/1 knapsack solver in three languages, with a **full bottom-up 2-D DP table
built from scratch** on a **sorted item array** (binary search by name; an item's index is
its rank in Unicode code-point order) — no library sort, hash map or solver. One operation
script drives it — `add NAME WEIGHT VALUE`, `remove NAME`, `solve CAPACITY`,
`table CAPACITY`, `items`, `size`, `empty`, `dump`, `clear` — with blank lines, whole-line
`#` comments, `line N, column M` errors in code points, strict UTF-8 input (one leading BOM
dropped, invalid bytes reported with their byte offset) and LF/CRLF/bare CR line endings.
`add` inserts an item in code-point order (`item 'NAME' already exists.` on a duplicate;
weights and values are non-negative int64 integers validated by the parser, `0` to
`9223372036854775807`); `remove` closes the gap (`item 'NAME' does not exist.`); `items`
prints `[name(w=W, v=V), ...]`, `dump` prints `1: name (w=W, v=V)` per item. **`solve`**
builds the whole table `dp[i][c]` for `0 <= i <= n`, `0 <= c <= W` explicitly in memory
(bottom-up rows, no recursion, no memoization) with **checked 64-bit addition** during the
transitions (`value overflow on item 'NAME' at capacity C.`) and a **4,000,000-cell cap**
(`DP table needs R x C = N cells, exceeding the 4000000-cell limit.`, capacity itself is
limited to `1000000` at parse time), then backtracks from `(n, W)` with a deterministic
**prefer-skip** tie-break — an item is taken only when it strictly raises the optimum over
the items before it — printing `[a, c] = V (weight=U/CAPACITY)` with chosen names in
code-point order (`[] = 0 (weight=0/CAPACITY)` for an empty subset). **`table`** runs the
same solve (it counts as a solve and updates the last fields) and prints the compact DP
table rows `0: 0 0 ...` and `i(NAME): dp[i][0] ... dp[i][W]`, limited to 2000 cells
(`table output is limited to 2000 cells (this table needs N).`). `clear` drops items and
the last-solve results while keeping the cumulative counters. `--stats` and `--json` report
`items`, `peakItems`, `operations`, `adds`, `removes`, `solves`, `dpCells`, `transitions`,
`comparisons`, `lastCapacity`, `lastValue`, `lastWeight` and `lastChosen` (`-` / `null`
before the first completed solve and after `clear`, `[]` for an empty subset). Exit statuses
are `0` success, `2` usage or script error (the script is parsed before it runs so a syntax
error wins over an earlier runtime failure) and `3` unreadable script or invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`knapops/`](python/day-016-knapsack-dp/knapops/cli.py) | `python3 -m unittest` | 132 tests pass |
| Java 17+ | [`src/Main.java`](java/day-016-knapsack-dp/src/Main.java) | `make test` | 105 checks pass |
| C11 | [`main.c`](c/day-016-knapsack-dp/main.c) | `make test` | 489 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ python3 -m knapops --stats samples/sample.knap
$ java -cp out Main --stats samples/sample.knap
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
$ printf 'add apple 2 3\nadd banana 3 4\nadd cherry 4 5\nsolve 6\ntable 3\n' | python3 -m knapops
$ printf 'add apple 2 3\nadd banana 3 4\nadd cherry 4 5\nsolve 6\ntable 3\n' | java -cp out Main
$ printf 'add apple 2 3\nadd banana 3 4\nadd cherry 4 5\nsolve 6\ntable 3\n' | ./knapops
[apple, cherry] = 8 (weight=6/6)
0: 0 0 0 0
1(apple): 0 0 3 3
2(banana): 0 0 3 4
3(cherry): 0 0 3 4
```

```
$ printf 'add a 1 9223372036854775807\nadd b 1 1\nsolve 2\n' | python3 -m knapops
$ printf 'add a 1 9223372036854775807\nadd b 1 1\nsolve 2\n' | java -cp out Main
$ printf 'add a 1 9223372036854775807\nadd b 1 1\nsolve 2\n' | ./knapops
Error: <stdin>: line 3, column 1: value overflow on item 'b' at capacity 2.
```

That equality is checked with `cmp` across the three implementations on 440 cases — output,
stats and JSON, ties (identical items, pair vs single, zero-value items), zero-weight,
zero-value and zero-capacity items, heavy items, maximum values and overflow (solve, table,
zero-weight, heavy-item and Unicode-name cases), the 4,000,000-cell cap and its exact
boundary, the 2000-cell printed-table limit and its exact boundary, clear and churn,
stress scripts (120 items, capacity 50000, 25-round churn, dense ties, Unicode items,
big values, near-limit tables, 100 items / capacity 2000), Korean, emoji, U+E000 and NUL
item names, BOM and CRLF/bare CR line endings, every syntax and runtime error with its
position, invalid UTF-8 at several byte offsets, missing files, directories, special file
names, standard input and CLI usage errors — comparing stdout, stderr and exit status. The
three implementations also agree with an independent brute-force reference on random
instances. The Java build is warning-free under `javac -encoding UTF-8 -Xlint:all`, and the
C build is warning-free under `-Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.

### Day 017 — Levenshtein edit distance and sequence alignment with full 2-D DP table

The same weighted edit-distance and sequence-alignment solver in three languages, with a
**full bottom-up 2-D DP table built from scratch** over **Unicode code-point sequences**
(Python `str`, Java `int[]` code points, C decoded `uint32_t` code points so Korean, emoji,
U+E000 and an embedded NUL are each distinct elements) — no library diff, alignment or
edit-distance function anywhere. One operation script drives it — `setA [STR]`, `setB [STR]`,
`clearA`, `clearB`, `costs INS DEL SUB`, `distance`, `align`, `ops`, `table`, `dump`, `clear`
— with blank lines, whole-line `#` comments, `line N, column M` errors in code points,
strict UTF-8 input (one leading BOM dropped, invalid bytes reported with their byte offset)
and LF/CRLF/bare CR line endings. `setA` / `setB` take one token whose code points are the
sequence literally (no quote or escape processing; omitting the token or using `clearA` /
`clearB` empties it). `costs INS DEL SUB` sets three non-negative integer costs at most
`1000000000` (default `1 1 1`), validated at parse time at their token columns. Every DP
command allocates the whole table `dp[i][j]` for `0 <= i <= m`, `0 <= j <= n` explicitly in
memory (bottom-up rows, no recursion, no memoization) with a **4,000,000-cell cap**
(`DP table needs R x C = N cells, exceeding the 4000000-cell limit.`) and backtracks from
`(m, n)` with a deterministic **diagonal-first, then delete, then insert** tie-break into a
forward edit script: `distance` prints the distance, `align` prints three rows
`source:`/`symbol:`/`target:` joined by spaces with `-` for gaps (`|` keep, `*` replace,
`<` delete, `>` insert), `ops` prints `<column>: keep c` / `replace a->b` / `delete a` /
`insert b`, and `table` prints the compact DP table rows `0: 0 1 ...` and
`i(CHAR): dp[i][0] ...`, limited to 2000 cells
(`table output is limited to 2000 cells (this table needs N).`). `dump` shows A, B and the
three costs; `clear` resets sequences, costs to `1 1 1` and `lastDistance` while keeping
the cumulative counters. `--stats` and `--json` report `operations`, `runs`, `dpCells`,
`comparisons` (`m * n` per run), `matches`, `substitutions`, `deletions`, `insertions`,
`lastDistance` (`-` / `null` before the first run and after `clear`), `lenA` and `lenB`.
Exit statuses are `0` success, `2` usage or script error (the script is parsed before it
runs so a syntax error wins over an earlier runtime failure) and `3` unreadable script or
invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`editops/`](python/day-017-edit-distance/editops/cli.py) | `python3 -m unittest` | 158 tests pass |
| Java 17+ | [`src/Main.java`](java/day-017-edit-distance/src/Main.java) | `make test` | 153 checks pass |
| C11 | [`main.c`](c/day-017-edit-distance/main.c) | `make test` | 637 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ printf 'setA kitten\nsetB sitting\ndistance\nalign\nops\n' | python3 -m editops
$ printf 'setA kitten\nsetB sitting\ndistance\nalign\nops\n' | java -cp out Main
$ printf 'setA kitten\nsetB sitting\ndistance\nalign\nops\n' | ./editops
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
```

```
$ printf 'setA ab\nsetB ba\ncosts 1 1 10\ndistance\nalign\nops\n' | python3 -m editops
$ printf 'setA ab\nsetB ba\ncosts 1 1 10\ndistance\nalign\nops\n' | java -cp out Main
$ printf 'setA ab\nsetB ba\ncosts 1 1 10\ndistance\nalign\nops\n' | ./editops
2
source: - a b
symbol: > | <
target: b a -
1: insert b
2: keep a
3: delete b
```

```
$ python3 -m editops --stats samples/sample.edit
$ java -cp out Main --stats samples/sample.edit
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

That equality is checked with `cmp` across the three implementations on 427 cases — output,
stats and JSON, empty and identical sequences, weighted costs (substitution cheaper,
delete+insert cheaper, `sub == ins + del`, zero costs, maximum costs), every tie-break
branch (diagonal over delete/insert, keep+insert, keep+delete, delete-before-insert,
zero-cost replace-over-delete), the 4,000,000-cell cap and its exact 1999 x 1999 boundary,
the 2000-cell printed-table limit and its exact boundary, `clear` and churn, stress scripts
(30 random weighted pairs, 100- and 500-character strings, 1000 x 1000 table, 10,000-byte
sequences, unicode churn, unicode+NUL strings, maximum costs, all-zero ties, 8 clears),
Korean, emoji, U+E000 and NUL code points, BOM and CRLF/bare CR line endings, every syntax
and runtime error with its position, invalid UTF-8 at several byte offsets, missing files,
directories, special file names, standard input and CLI usage errors. The three
implementations also agree with an independent reference on random instances (and applying
the reconstructed alignment rebuilds B with cost equal to the reported distance). The Java
build is warning-free under `javac -encoding UTF-8 -Xlint:all`, and the C build is
warning-free under `-Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.

### Day 018 — Huffman coding with hand-written heap and Unicode code points

The same **Huffman prefix-code compressor built from scratch** in three languages, over
**Unicode code points** (Python `str` characters, Java `int[]` code points, C decoded
`uint32_t` code points so Korean Hangul, emoji, U+E000 and an embedded NUL are each
distinct) — no library heap, sort, hash map or compression helper anywhere. Frequencies
live in a **sorted array** in code-point order searched and inserted by binary search; a
**hand-written array-backed binary min-heap** of `(frequency, order_seq, node_id)` entries
builds the tree deterministically (smallest frequency first, then smallest sequence number;
leaves get sequences `0..n-1` in code-point order and each merged internal node the next
strictly increasing sequence). Left edges are `0`, right edges are `1`; the code table is
produced by an **iterative traversal with an explicit stack** (so a maximally skewed
Fibonacci tree cannot overflow the call stack) and listed in code-point order. Edge cases
are explicit: `build` with 0 symbols is `cannot build a Huffman tree with no symbols.`, a
single symbol gets the deterministic code `"0"`, and merged frequencies use checked 64-bit
addition (`frequency overflow.` above `9223372036854775807`). One operation script drives
it — `text [STR]`, `clearText`, `freq SYM COUNT`, `build`, `codes`, `encode [STR]`,
`decode [BITS]`, `tree`, `dump`, `clear` — with blank lines, whole-line `#` comments,
`line N, column M` errors in code points, strict UTF-8 input (one leading BOM dropped,
invalid bytes reported with their byte offset) and LF/CRLF/bare CR line endings. `text STR`
replaces the frequency table with the text's counts; `freq SYM COUNT` edits one symbol in
the same table (0 removes it); both invalidate the built tree. `codes` prints
`CHAR (U+XXXX, freq=F): BITS` in code-point order (C0 controls and DEL escaped as
`\uXXXX`), `tree` prints a deterministic pre-order listing (`freq=F internal`, leaves
`freq=F CHAR (U+XXXX)`, two spaces per depth), `encode` prints a bitstring (omitted token
encodes the current text), and `decode` validates strictly (`invalid bitstring: unexpected
character 'X'.`, `invalid bitstring: incomplete code at end.`, and for a single-symbol tree
`invalid bitstring: bit '1' does not match any code.`). `dump` shows symbol count, build
state and the frequency table; `clear` resets text, frequencies, tree and `lastCodeLength`
while keeping the cumulative counters. `--stats` and `--json` report `operations`,
`builds`, `heapPushes`, `heapPops`, `comparisons`, `merges`, `encodes`, `decodes`,
`encodedBits`, `decodedChars`, `symbolCount`, `treeNodes` and `lastCodeLength` (`-` /
`null` before the first encode and after `clear`). Exit statuses are `0` success, `2` usage
or script error (the script is parsed before it runs) and `3` unreadable script or invalid
UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`huffops/`](python/day-018-huffman/huffops/cli.py) | `python3 -m unittest` | 129 tests pass |
| Java 17+ | [`src/Main.java`](java/day-018-huffman/src/Main.java) | `make test` | 134 checks pass |
| C11 | [`main.c`](c/day-018-huffman/main.c) | `make test` | 771 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ printf 'text abracadabra\nbuild\ncodes\ntree\nencode\n' | python3 -m huffops
$ printf 'text abracadabra\nbuild\ncodes\ntree\nencode\n' | java -cp out Main
$ printf 'text abracadabra\nbuild\ncodes\ntree\nencode\n' | ./huffops
a (U+0061, freq=5): 0
b (U+0062, freq=2): 110
c (U+0063, freq=1): 100
d (U+0064, freq=1): 101
r (U+0072, freq=2): 111
freq=11 internal
  freq=5 a (U+0061)
  freq=6 internal
    freq=2 internal
      freq=1 c (U+0063)
      freq=1 d (U+0064)
    freq=4 internal
      freq=2 b (U+0062)
      freq=2 r (U+0072)
01101110100010101101110
```

```
$ printf 'freq x 7\nbuild\ncodes\ntree\nencode xxx\ndecode 000\n' | python3 -m huffops
$ printf 'freq x 7\nbuild\ncodes\ntree\nencode xxx\ndecode 000\n' | java -cp out Main
$ printf 'freq x 7\nbuild\ncodes\ntree\nencode xxx\ndecode 000\n' | ./huffops
x (U+0078, freq=7): 0
freq=7 x (U+0078)
000
xxx
```

```
$ python3 -m huffops --stats samples/sample.huff
$ java -cp out Main --stats samples/sample.huff
$ ./huffops --stats samples/sample.huff
operations            29
builds                4
heapPushes            24
heapPops              20
comparisons           38
merges                10
encodes               4
decodes               3
encodedBits           43
decodedChars          19
symbolCount           0
treeNodes             0
lastCodeLength        -
```

That equality is checked with `cmp` across the three implementations on 294 cases —
output, stats and JSON, single/two/four/uniform/skewed/Fibonacci-70/power-of-two
distributions, tie-breaks on equal frequencies, frequency-table edits and invalidation,
overflow and its exact boundary, the single-symbol tree (`"0"`, bit `1`, `02`), encode
unknown symbols, decode incomplete codes and unexpected characters (including control
characters, DEL, Korean and emoji), Korean/emoji/U+E000/NUL symbols and NUL bytes in
tokens, output and error messages, BOM and CRLF/bare CR line endings, every syntax,
runtime, CLI, UTF-8 and IO error with its position, standard input, special file names
and generated stress scripts (120 symbols, 64 equal weights, Fibonacci 40 and 70,
powers of two, a 1000-code-point text containing NUL, 12-round churn, five rebuilds and
a 20-symbol build-up, plus decode round trips). The three implementations also agree with
an independent reference on random distributions (optimal weighted path length, exact
Kraft sum 1, prefix-free codes, random encode/decode round trips). The Java build is
warning-free under `javac -encoding UTF-8 -Xlint:all`, and the C build is warning-free
under `-std=c11 -Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.

### Day 019 — N-Queens backtracking solver with fixed queens and counters

The same **N-Queens solver built from scratch** in three languages: an `N x N` board
(`1 <= N <= 16`, default `8`), an **iterative backtracking search with an explicit stack**
(one frame per row, no recursion), and three plain boolean constraint arrays — the column,
the `row + col` diagonal and the `row - col + N - 1` diagonal — checked in that order,
stopping at the first conflict. For each row `0..N-1` the candidate columns are tried in
strictly ascending order (`0..N-1`, or the single fixed column on a row that holds a fixed
queen), so the first solution found is the lexicographically smallest column vector
`[c0, c1, ..., cN-1]`. **Fixed queens** (`place ROW COL`, `remove ROW COL`, 0-based) let a
partial board be solved too: a placement that is out of the board, already occupied or
conflicting (same row, column or diagonal) is rejected with the conflicting fixed queen at
the smallest row. One operation script drives it — `size N`, `place ROW COL`,
`remove ROW COL`, `solve`, `count`, `list [LIMIT]`, `dump`, `clear` — with blank lines,
whole-line `#` comments, `line N, column M` errors in code points, strict UTF-8 input (one
leading BOM dropped, invalid bytes reported with their byte offset) and LF/CRLF/bare CR
line endings. `solve` prints `[c0, c1, ...]` and the board (`. Q . .` rows) or
`no solution.`; `count` counts all solutions (OEIS A000170: `1, 0, 0, 2, 10, 4, 40, 92,
352, 724, 2680, 14200, 73712` for `N = 1..13`, and a clean
`board size 14 exceeds the count limit of 13.` above that); `list [LIMIT]` lists up to
`LIMIT` solutions (default 10, max 1000) in lexicographic order and stops the search once
the limit is reached; `dump` is a read-only view of the size, fixed queens and board;
`clear` returns to the default 8 x 8 board while keeping the cumulative counters. All
counters are deterministic and identical across languages: `nodesVisited` (one per
candidate trial), `placements` (passed all three checks), `backtracks` (one per step back
to the previous row when a row runs out of candidates), `constraintChecks` (one per
boolean-array lookup, short-circuiting at the first conflict, so
`nodesVisited <= constraintChecks <= 3 * nodesVisited`) and `solutionsFound`. `--stats`
and `--json` report `operations`, `solves`, `counts`, `lists`, `nodesVisited`,
`placements`, `backtracks`, `constraintChecks`, `solutionsFound`, `boardSize`,
`fixedQueens` and `lastSolution` (`-` / `null` before the first solution, after a
`no solution.` solve, after a board change or after `clear`). Exit statuses are `0`
success, `2` usage or script error (the script is parsed before it runs) and `3`
unreadable script or invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`nqueensops/`](python/day-019-nqueens-backtracking/nqueensops/cli.py) | `python3 -m unittest` | 97 tests pass |
| Java 17+ | [`src/Main.java`](java/day-019-nqueens-backtracking/src/Main.java) | `make test` | 91 checks pass |
| C11 | [`main.c`](c/day-019-nqueens-backtracking/main.c) | `make test` | 688 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ printf 'size 4\nsolve\ncount\nlist 2\n' | python3 -m nqueensops
$ printf 'size 4\nsolve\ncount\nlist 2\n' | java -cp out Main
$ printf 'size 4\nsolve\ncount\nlist 2\n' | ./nqueensops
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
$ printf 'size 8\nplace 0 4\nplace 2 1\nsolve\ndump\n' | python3 -m nqueensops
$ printf 'size 8\nplace 0 4\nplace 2 1\nsolve\ndump\n' | java -cp out Main
$ printf 'size 8\nplace 0 4\nplace 2 1\nsolve\ndump\n' | ./nqueensops
[4, 6, 1, 3, 7, 0, 2, 5]
. . . . Q . . .
. . . . . . Q .
. Q . . . . . .
. . . Q . . . .
. . . . . . . Q
Q . . . . . . .
. . Q . . . . .
. . . . . Q . .
size: 8
fixed: [(0, 4), (2, 1)]
board:
. . . . Q . . .
. . . . . . . .
. Q . . . . . .
. . . . . . . .
. . . . . . . .
. . . . . . . .
. . . . . . . .
. . . . . . . .
```

```
$ python3 -m nqueensops --stats samples/sample.nq
$ java -cp out Main --stats samples/sample.nq
$ ./nqueensops --stats samples/sample.nq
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

That equality is checked with `cmp` across the three implementations on 339 cases — output,
stats and JSON, all board sizes `N = 1..16` (OEIS counts up to `N = 13`, `solve` and `list`
at 14, 15 and 16, `list 1000` at 14 and 16, the count limit boundary), fixed queens of every
conflict kind (row, column, both diagonals, first-in-row-order reporting), fixed all rows,
unsatisfiable partial boards, `place`/`remove`/`size`/`clear` resets and churn, `dump`,
every syntax, runtime, CLI, UTF-8 and IO error with its position, NUL and control bytes in
tokens and error messages, BOM and CRLF/bare CR line endings, standard input, special file
names and generated stress scripts (a 120-operation random valid script, sizes 4..10 with
counts, a 200-cycle fixed-queen solve, 40 rounds of dump/list/clear). The three
implementations also agree with an independent recursive reference (same counter rules) on
`N = 1..8` in every mode and on random fixed boards, and every listed solution is checked
for row, column and diagonal conflicts. The Java build is warning-free under
`javac -encoding UTF-8 -Xlint:all`, and the C build is warning-free under
`-std=c11 -Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.

### Day 020 — Sudoku backtracking solver with givens, candidates and counters

The same **standard 9 x 9 Sudoku solver built from scratch** in three languages: digits
`1..9` with `0` or `.` for an empty cell, nine **3 x 3 boxes**
(`box = (row / 3) * 3 + col / 3`), and an **iterative backtracking search over an explicit
stack** (one frame per empty cell, no recursion anywhere). Empty cells are collected in
**row-major order** `(0,0)..(8,8)`; each frame tries candidate digits `1..9` in strictly
ascending order, checking three plain boolean tables — `rowUsed[row][digit]`,
`colUsed[col][digit]` and `boxUsed[box][digit]` — in the short-circuit order
**row → column → box**. The first solution found is therefore the lexicographically smallest
row-major 81-digit string. **Givens** are edited with `set ROW COL VALUE` (0-based cells,
digit `1..9`; a cell that already holds a given is rejected with
`a given is already set at (R, C).`, and a conflict names the first conflicting given in
row-major order), `unset ROW COL`, `puzzle STR` (an 81-character string of `1-9` and `0` or
`.` validated at parse time and checked for conflicts atomically when it runs) and `clear`;
any board change resets `lastSolution` while keeping the cumulative counters.
`candidates ROW COL` prints `[1, 2, 4]` (or `[]`, or `[V]` for a given cell) without
touching counters. `solve` prints the 13-line boxed grid with 3 x 3 separators or
`no solution.`; `count [LIMIT]` (default 1000, max 10000) reports `N (exact)` if the tree
finished below the limit or `N (capped)` when the search stopped at the limit; `dump` shows
`givens: N`, `empty: M` and the boxed board. One operation script drives it all — blank
lines, whole-line `#` comments, `line N, column M` errors in code points, strict UTF-8
input (one leading BOM dropped, invalid bytes reported with their byte offset) and
LF/CRLF/bare CR line endings; the whole script is parsed before anything runs, so syntax
errors beat earlier runtime errors and failed runs print no partial output. Deterministic
counters: `nodesVisited` (one per candidate digit trial), `placements` (passed all three
checks), `backtracks` (one per step back from an exhausted empty cell to the previous one;
root exhaustion and post-solution undo are not counted), `constraintChecks` (one per
short-circuit boolean lookup, so `nodesVisited <= constraintChecks <= 3 * nodesVisited`)
and `solutionsFound`. `--stats` and `--json` report `operations`, `solves`, `counts`,
`nodesVisited`, `placements`, `backtracks`, `constraintChecks`, `solutionsFound`,
`givenCount`, `emptyCells` and `lastSolution` (`-` / `null` before any solve, after a
`no solution.` solve, after any board change or after `clear`). Exit statuses are `0`
success, `2` usage or script error and `3` unreadable script or invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`sudokuops/`](python/day-020-sudoku-backtracking/sudokuops/cli.py) | `python3 -m unittest` | 119 tests pass |
| Java 17+ | [`src/Main.java`](java/day-020-sudoku-backtracking/src/Main.java) | `make test` | 104 checks pass |
| C11 | [`main.c`](c/day-020-sudoku-backtracking/main.c) | `make test` | 884 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ printf 'set 0 0 5\nset 0 1 3\nset 0 2 4\ncandidates 0 2\ndump\n' | python3 -m sudokuops
$ printf 'set 0 0 5\nset 0 1 3\nset 0 2 4\ncandidates 0 2\ndump\n' | java -cp out Main
$ printf 'set 0 0 5\nset 0 1 3\nset 0 2 4\ncandidates 0 2\ndump\n' | ./sudokuops
[4]
givens: 3
empty: 78
board:
+-------+-------+-------+
| 5 3 4 | . . . | . . . |
| . . . | . . . | . . . |
...
+-------+-------+-------+
```

```
$ python3 -m sudokuops --stats samples/sample.sd
$ java -cp out Main --stats samples/sample.sd
$ ./sudokuops --stats samples/sample.sd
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

That equality is checked with `cmp` across the three implementations on 327 cases — output,
stats and JSON, easy and hard puzzles (hard2 solves in 445,778 nodes), multi-solution and
unsatisfiable puzzles, the empty grid with count caps and the `count 10000` boundary,
`set`/`unset`/`puzzle`/`candidates`/`dump`/`clear` and churn, every syntax, runtime, CLI,
UTF-8 and IO error with its position, NUL and control bytes in tokens and error messages,
BOM and CRLF/bare CR line endings, standard input, special file names and generated stress
scripts. The three implementations also agree with an independent recursive reference (same
counter rules) on the fixed puzzles and randomized grids in both `solve` and `count` modes,
and every solution is checked for row, column, box and given validity. The Java build is
warning-free under `javac -encoding UTF-8 -Xlint:all`, and the C build is warning-free under
`-std=c11 -Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.

### Day 021 — Greedy interval scheduling & activity selection with hand-written merge sort and weighted DP

The same **interval scheduling toolkit built from scratch** in three languages. Intervals
are **half-open** `[start, end)` with non-negative int64 endpoints `0 <= start < end <=
9223372036854775807`, a unique token **name** and a non-negative int64 **weight** (default
`1`); back-to-back intervals such as `[1, 3)` and `[3, 5)` do **not** overlap and are
compatible (`start >= previous end`). Every ordering comes from a **hand-written stable
bottom-up iterative merge sort** — no library sort anywhere — which counts one key
comparison per element comparison while both runs being merged hold an item, so
`comparisons` is deterministic: finish key `(end, start, name)` for `schedule`/`weighted`,
start key `(start, end, name)` for `merge`. `add NAME START END [WEIGHT]` inserts into a
catalog kept sorted by name in Unicode code-point order (binary search; duplicate names
rejected), `remove NAME` deletes (`interval 'NAME' does not exist.` when absent), `clear`
drops everything while keeping counters. `schedule` is unweighted greedy earliest-finish
activity selection (`[a, d, h, k] (count=4)`, `[] (count=0)` when empty). `weighted` is
weighted interval scheduling by **bottom-up DP + binary search** (`p[i]` = rightmost
interval finishing `<= start[i]`; `dp[i] = max(dp[i-1], dp[p[i]] + weight[i])` with
**checked 64-bit addition** → `weight overflow on interval 'NAME'.`; **prefer-skip** tie
break so equal totals keep the earlier-finishing choice) printing `[b, d] = 9 (count=2)`.
`merge` sorts by the start key and merges **overlapping and touching** intervals
(`[1, 3)` + `[3, 5)` → `[1, 5)`), one range per line; `dump` prints `name: [start, end)
w=W` in code-point name order without touching counters. One operation script drives it
all: blank lines, whole-line `#` comments, `line N, column M` errors in code points, strict
UTF-8 input (one leading BOM dropped, invalid bytes reported with their byte offset),
LF/CRLF/bare CR line endings, and whole-script parsing before anything runs so syntax
errors beat earlier runtime errors and failed runs print no partial output; names may hold
Korean, emoji, U+E000, quotes, control characters or embedded NUL. Any `add`, `remove` or
`clear` resets `lastScheduleCount` / `lastWeightedValue`. `--stats` and `--json` report
`operations`, `adds`, `removes`, `sorts`, `comparisons`, `schedules`, `weighteds`,
`merges`, `intervalCount`, `peakIntervals`, `lastScheduleCount` and `lastWeightedValue`
(`-` / `null` when absent). Exit statuses are `0` success, `2` usage or script error and
`3` unreadable script or invalid UTF-8.

| Language | Entry point | Tests | Result |
|----------|-------------|-------|--------|
| Python 3.9+ | [`intervalops/`](python/day-021-interval-scheduling/intervalops/cli.py) | `python3 -m unittest` | 160 tests pass |
| Java 17+ | [`src/Main.java`](java/day-021-interval-scheduling/src/Main.java) | `make test` | 139 checks pass |
| C11 | [`main.c`](c/day-021-interval-scheduling/main.c) | `make test` | 902 checks pass |

All three print the same outputs, statistics, JSON and errors:

```
$ printf 'add a 1 4\nadd b 3 5\nadd c 0 6\nadd d 5 7 3\nschedule\nweighted\nmerge\ndump\n' | python3 -m intervalops
$ printf 'add a 1 4\nadd b 3 5\nadd c 0 6\nadd d 5 7 3\nschedule\nweighted\nmerge\ndump\n' | java -cp out Main
$ printf 'add a 1 4\nadd b 3 5\nadd c 0 6\nadd d 5 7 3\nschedule\nweighted\nmerge\ndump\n' | ./intervalops
[a, d] (count=2)
[a, d] = 4 (count=2)
[0, 7)
a: [1, 4) w=1
b: [3, 5) w=1
c: [0, 6) w=1
d: [5, 7) w=3
```

```
$ python3 -m intervalops --stats samples/sample.iv
$ java -cp out Main --stats samples/sample.iv
$ ./intervalops --stats samples/sample.iv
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

That equality is checked with `cmp` across the three implementations on 448 cases —
output, stats and JSON; touching, nested, identical-start/end and equal-weight DP
tie-breaks; zero weights and max endpoints; exact weight boundary and every overflow
path; churn with `remove`/`clear`/`dump`; Korean, emoji, U+E000 and NUL names (including
NUL in error messages); every syntax, runtime, CLI, UTF-8 and IO error with its position;
BOM and CRLF/bare CR line endings; standard input; special file names; and ten generated
stress scripts. The three implementations also agree with independent references
(brute-force subset enumeration for greedy and weighted optimality, a recursive memo
weighted reference for tie parity, and a coalesce-until-fixed-point merge reference) on
randomized instances. The Java build is warning-free under `javac -encoding UTF-8
-Xlint:all`, and the C build is warning-free under `-std=c11 -Wall -Wextra -Wpedantic`
and clean under UBSan (`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.

## Running anything

Each day's `README.md` has the exact commands; the tools each language needs:

### Python

```bash
cd python/day-001-unit-converter
python3 converter.py 10 km mi          # one-shot
python3 converter.py                    # interactive
python3 -m unittest -v                  # tests

cd ../day-002-text-statistics-analyzer
python3 -m textstats --top 5 samples/sample.txt
python3 -m unittest -v

cd ../day-003-csv-parser-aggregator
python3 -m csvagg --stats samples/sample.csv
python3 -m unittest -v

cd ../day-004-json-reader
python3 -m jsonread samples/sample.json
python3 -m jsonread --path owner.name samples/sample.json
python3 -m unittest -v

cd ../day-005-ini-config-parser
python3 -m iniconf samples/sample.ini
python3 -m iniconf -o samples/sample.local.ini -g server.port samples/sample.ini
python3 -m unittest -v

cd ../day-006-expression-evaluator
python3 -m exprcalc samples/sample.expr
python3 -m exprcalc -e "1 + 2 * 3"
python3 -m unittest -v

cd ../day-007-unified-diff
python3 -m unidiff samples/sample.old.txt samples/sample.new.txt
python3 -m unidiff --stats samples/sample.old.txt samples/sample.new.txt
python3 -m unittest -v

cd ../day-008-deque
python3 -m dequeops samples/sample.dq
python3 -m dequeops --stats --backend list samples/sample.dq
python3 -m unittest -v

cd ../day-009-hash-table
python3 -m hashops samples/sample.ht
python3 -m hashops --stats --strategy probing samples/sample.ht
python3 -m unittest -v

cd ../day-010-bst
python3 -m bstops samples/sample.bst
python3 -m bstops --variant avl --stats samples/sample.bst
python3 -m unittest -v

cd ../day-011-binary-heap
python3 -m heapops samples/sample.heap
python3 -m heapops --variant max --stats samples/sample.heap
python3 -m unittest -v

cd ../day-012-trie
python3 -m trieops samples/sample.trie
python3 -m trieops --stats samples/sample.trie
python3 -m unittest -v

cd ../day-013-graph
python3 -m graphops samples/sample.graph
python3 -m graphops --variant directed --stats samples/sample.graph
python3 -m unittest -v

cd ../day-014-dsu-kruskal
python3 -m dsuops samples/sample.dsu
python3 -m dsuops --stats samples/sample.dsu
python3 -m unittest -v

cd ../day-015-dag-critical-path
python3 -m dagops samples/sample.dag
python3 -m dagops --stats samples/sample.dag
python3 -m unittest -v

cd ../day-016-knapsack-dp
python3 -m knapops samples/sample.knap
python3 -m knapops --stats samples/sample.knap
python3 -m unittest -v

cd ../day-017-edit-distance
python3 -m editops samples/sample.edit
python3 -m editops --stats samples/sample.edit
python3 -m unittest -v

cd ../day-018-huffman
python3 -m huffops samples/sample.huff
python3 -m huffops --stats samples/sample.huff
python3 -m unittest -v

cd ../day-019-nqueens-backtracking
python3 -m nqueensops samples/sample.nq
python3 -m nqueensops --stats samples/sample.nq
python3 -m unittest -v

cd ../day-020-sudoku-backtracking
python3 -m sudokuops samples/sample.sd
python3 -m sudokuops --stats samples/sample.sd
python3 -m unittest -v

cd ../day-021-interval-scheduling
python3 -m intervalops samples/sample.iv
python3 -m intervalops --stats samples/sample.iv
python3 -m unittest -v
```

Python 3.9 or newer, standard library only.

### Java

```bash
cd java/day-001-unit-converter
make run                                # compiles into out/ and runs
make test                               # compiles and runs the test suite
java -cp out Main 10 km mi              # after make build

cd ../day-002-text-statistics-analyzer
make run                                # reports on samples/sample.txt
make test                               # compiles and runs the test suite

cd ../day-003-csv-parser-aggregator
make run                                # profiles samples/sample.csv
make test                               # compiles and runs the test suite

cd ../day-004-json-reader
make run                                # summarizes samples/sample.json
make test                               # compiles and runs the test suite

cd ../day-005-ini-config-parser
make run                                # summarizes samples/sample.ini
make test                               # compiles and runs the test suite

cd ../day-006-expression-evaluator
make run                                # evaluates samples/sample.expr
make test                               # compiles and runs the test suite

cd ../day-007-unified-diff
make run                                # diffs the sample files
make test                               # compiles and runs the test suite

cd ../day-008-deque
make run                                # runs samples/sample.dq
make test                               # compiles and runs the test suite

cd ../day-009-hash-table
make run                                # runs samples/sample.ht
make test                               # compiles and runs the test suite

cd ../day-010-bst
make run                                # runs samples/sample.bst
make test                               # compiles and runs the test suite

cd ../day-011-binary-heap
make run                                # runs samples/sample.heap
make test                               # compiles and runs the test suite

cd ../day-012-trie
make run                                # runs samples/sample.trie
make test                               # compiles and runs the test suite

cd ../day-013-graph
make run                                # runs samples/sample.graph
make test                               # compiles and runs the test suite

cd ../day-014-dsu-kruskal
make run                                # runs samples/sample.dsu
make test                               # compiles and runs the test suite

cd ../day-015-dag-critical-path
make run                                # runs samples/sample.dag
make test                               # compiles and runs the test suite

cd ../day-016-knapsack-dp
make run                                # runs samples/sample.knap
make test                               # compiles and runs the test suite

cd ../day-017-edit-distance
make run                                # runs samples/sample.edit
make test                               # compiles and runs the test suite

cd ../day-018-huffman
make run                                # runs samples/sample.huff
make test                               # compiles and runs the test suite

cd ../day-019-nqueens-backtracking
make run                                # runs samples/sample.nq
make test                               # compiles and runs the test suite

cd ../day-020-sudoku-backtracking
make run                                # runs samples/sample.sd
make test                               # compiles and runs the test suite

cd ../day-021-interval-scheduling
make run                                # runs samples/sample.iv
make test                               # compiles and runs the test suite
```

A JDK 17 or newer (the code uses records and `instanceof` patterns). No external
dependencies — the test suite is a small harness instead of JUnit, so a bare JDK is enough.

### C

```bash
cd c/day-001-unit-converter
make                                    # builds ./converter
make test                               # builds and runs ./test_converter
make run                                # sample conversion

cd ../day-002-text-statistics-analyzer
make                                    # builds ./textstats
make test                               # builds and runs ./test_textstats
make run                                # reports on samples/sample.txt

cd ../day-003-csv-parser-aggregator
make                                    # builds ./csvagg
make test                               # builds and runs ./test_csvagg
make run                                # profiles samples/sample.csv

cd ../day-004-json-reader
make                                    # builds ./jsonread
make test                               # builds and runs ./test_jsonread
make run                                # summarizes samples/sample.json

cd ../day-005-ini-config-parser
make                                    # builds ./iniconf
make test                               # builds and runs ./test_iniconf
make run                                # summarizes samples/sample.ini

cd ../day-006-expression-evaluator
make                                    # builds ./exprcalc
make test                               # builds and runs ./test_exprcalc
make run                                # evaluates samples/sample.expr

cd ../day-007-unified-diff
make                                    # builds ./unidiff
make test                               # builds and runs ./test_unidiff
make run                                # diffs the sample files

cd ../day-008-deque
make                                    # builds ./dequeops
make test                               # builds and runs ./test_dequeops
make run                                # runs samples/sample.dq

cd ../day-009-hash-table
make                                    # builds ./hashops
make test                               # builds and runs ./test_hashops
make run                                # runs samples/sample.ht

cd ../day-010-bst
make                                    # builds ./bstops
make test                               # builds and runs ./test_bstops
make run                                # runs samples/sample.bst

cd ../day-011-binary-heap
make                                    # builds ./heapops
make test                               # builds and runs ./test_heapops
make run                                # runs samples/sample.heap

cd ../day-012-trie
make                                    # builds ./trieops
make test                               # builds and runs ./test_trieops
make run                                # runs samples/sample.trie

cd ../day-013-graph
make                                    # builds ./graphops
make test                               # builds and runs ./test_graphops
make run                                # runs samples/sample.graph

cd ../day-014-dsu-kruskal
make                                    # builds ./dsuops
make test                               # builds and runs ./test_dsuops
make run                                # runs samples/sample.dsu

cd ../day-015-dag-critical-path
make                                    # builds ./dagops
make test                               # builds and runs ./test_dagops
make run                                # runs samples/sample.dag

cd ../day-016-knapsack-dp
make                                    # builds ./knapops
make test                               # builds and runs ./test_knapops
make run                                # runs samples/sample.knap

cd ../day-017-edit-distance
make                                    # builds ./editops
make test                               # builds and runs ./test_editops
make run                                # runs samples/sample.edit

cd ../day-018-huffman
make                                    # builds ./huffops
make test                               # builds and runs ./test_huffops
make run                                # runs samples/sample.huff

cd ../day-019-nqueens-backtracking
make                                    # builds ./nqueensops
make test                               # builds and runs ./test_nqueensops
make run                                # runs samples/sample.nq

cd ../day-020-sudoku-backtracking
make                                    # builds ./sudokuops
make test                               # builds and runs ./test_sudokuops
make run                                # runs samples/sample.sd

cd ../day-021-interval-scheduling
make                                    # builds ./intervalops
make test                               # builds and runs ./test_intervalops
make run                                # runs samples/sample.iv
```

A C11 compiler (`cc`, `gcc` or `clang`) and `make`. The code builds cleanly with
`-std=c11 -Wall -Wextra -Wpedantic`.

## Conventions

- Folder names are `day-NNN-<slug>`; the number is zero-padded so the folders sort.
- Each project is self-contained: no shared library, no cross-day imports.
- Every project validates its input and reports errors without crashing, and every project
  has tests that run with one command.
- Build artefacts (`.class`, `.o`, binaries, `__pycache__`, `out/`) are never committed;
  see [`.gitignore`](.gitignore).
- The three implementations of a day share one specification and one output format. Where a
  language forces a difference, the day's README says so.

## Roadmap

The direction is deliberate, not a schedule:

1. **CLI utilities and text processing** — converters, parsers, small calculators.
2. **Data structures and algorithms** — lists, trees, graphs, sorting and searching, with
   complexity notes.
3. **Files, systems and networks** — file formats, processes, sockets, a tiny HTTP server
   or client.
4. **APIs and applications** — a REST service and a small application around it.

Each step keeps the same shape: one Python project, one Java project, one C project, all
tested and documented.
