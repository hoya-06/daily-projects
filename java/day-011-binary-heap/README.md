# Day 011 — binary heap / priority queue from scratch: min-heap and max-heap (Java)

A command-line runner for a **binary heap (priority queue)** implemented from scratch as an
**array-backed complete binary tree**: index `i` has parent `(i - 1) / 2` and children
`2 * i + 1` and `2 * i + 2`. No `java.util.PriorityQueue` or other library heap stands in for
the structure. A heap can be a **min-heap** or a **max-heap** (`--variant min|max`, default
`min`), and a small operation script drives it — `push K V`, `pop`, `peek`, `size`, `empty`,
`clear`, `contains K`, `delete K`, `build K=V ...`, `sort`, `dump` — with every sift-up,
sift-down, swap, comparison and capacity growth counted and reported byte for byte.

This is the fourth day of Week 2 (core data structures from scratch). Entries carry a key, a
value and a strictly increasing **insertion sequence number**, so the priority order is a
strict total order: in the `min` variant a smaller key precedes, in the `max` variant a larger
key precedes, and **equal keys always pop in insertion order (FIFO)** in both variants. Keys
are ordered by **Unicode code point** (`KeyOrder.compare` compares code points explicitly
because Java's UTF-16 string order would put emoji below U+E000; Python uses `str` order; C
compares UTF-8 bytes, which preserve code-point order). Inputs are strict UTF-8 (one leading
BOM ignored, invalid bytes reported with their byte offset), LF, CRLF and bare CR all end a
line, and the three implementations print byte-identical output; that equality is checked
with `cmp` over 388 cases covering output, stats and JSON for both variants, FIFO ties, Floyd
bulk builds, every delete repair path, heapsort, stress scripts, Korean, emoji, U+E000 and NUL
keys, BOM and line endings, every syntax and runtime error with its position, invalid UTF-8,
standard input and the CLI.

This is the Java implementation of Day 011.

## Features

- **Two variants behind `--variant min|max`** (default `min`):
  - `min` — the root is the smallest key (ties: earliest insertion);
  - `max` — the root is the largest key (ties: earliest insertion, still FIFO).
- **Array-backed complete binary tree**: a plain `Entry[]` of capacity slots with explicit
  index arithmetic, no tree nodes and no library heap. The heap property is
  `entries[parent(i)]` precedes `entries[i]` for every `i > 0`.
- **Deterministic tie-breaking**: every entry gets the next sequence number (`long`) on
  `push` or in the listed order on `build`; equal keys are ordered by smaller sequence number
  first, so equal-priority items always pop in insertion order in all three languages.
- **Priority operations**: `push K V` appends at the end and sifts up; `pop` swaps the root
  with the last slot, shrinks the size and sifts the new root down, printing `key=value`;
  `peek` prints the top entry without removing it (`heap is empty.` when empty).
- **Arbitrary delete**: `delete K` scans the array in index order for the first entry whose
  key equals `K` (one comparison per examined entry; `key 'K' not found.` when absent), swaps
  it with the last slot and repairs the heap — sift up if the moved entry precedes its parent,
  otherwise sift down.
- **Bulk build**: `build K=V ...` replaces the heap contents with the listed entries (one or
  more tokens, split at the first `=`; the key must not be empty, the value may be empty
  `a=`) and rearranges them with **bottom-up Floyd heapify** from the last internal node up
  to the root.
- **Non-destructive heapsort**: `sort` copies the array and runs heapsort on the copy
  (repeatedly swapping the root with the last slot of the shrinking prefix and sifting down),
  printing `key=value` lines in extraction order (highest priority first) without changing
  the heap.
- **Tree dump**: `dump` prints one pre-order line per entry with two spaces of indent per
  depth: `<indent><index>: <key>=<value>`, showing both the tree shape and array indices.
- **Counters written down**: `comparisons`, `swaps`, `siftUps`, `siftDowns`, `reallocations`,
  plus command counts `operations`, `pushes`, `pops`, `deletes`, `builds`, `sorts`,
  `size`, `peakSize` and `capacity`.
- **Strict input handling**: invalid UTF-8 reported with the byte offset of the first bad
  sequence; one leading U+FEFF dropped; LF, CRLF and bare CR end a line; errors carry
  `line N, column M` in code points. The whole script is parsed before anything runs, so a
  syntax error wins over an earlier runtime failure and a failed run prints no partial output.
- **Rich deterministic reports**: `--stats` key/value rows padded to 20 columns and `--json`
  with the same numbers; `entries` is the heap array in index order.
- **A clean CLI**: `-v`/`--variant NAME` (also `--variant=NAME`), `--stats`, `--json`,
  `-h`/`--help`, and exit statuses `0` success, `2` usage or script error, `3` unreadable
  script or invalid UTF-8.
- **137 checks** in a dependency-free test harness, `javac -encoding UTF-8 -Xlint:all`
  warning-free.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Script input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. The positional file may be `-` or omitted for standard input, named `<stdin>`. |
| **Lines** | A line ends at `\n`, `\r\n` or a bare `\r`. The terminator is not part of the line. A trailing terminator adds no empty line. Line and column numbers are 1-based; columns count code points. |
| **Blank and comment lines** | A line containing only spaces and tabs is blank. A line whose first non-blank character is `#` is a comment. There are no trailing comments: `#` inside a token is part of the token. |
| **Tokens** | Spaces and tabs separate tokens. `KEY`, `VALUE` are single non-blank tokens; they may be any other text (Korean, emoji, `#`, `=`, even NUL). |
| **Commands** | `push K V`, `pop`, `peek`, `size`, `empty`, `clear`, `contains K`, `delete K`, `build K=V ...`, `sort`, `dump`. |
| **Key order** | Unicode code point order. Python `str` order, explicit code-point comparison in Java (`KeyOrder.compare`), UTF-8 byte order in C (UTF-8 preserves code-point order). |
| **Entry and priority** | Each entry is `(key, value, seq)` where `seq` is a strictly increasing insertion sequence number (1, 2, 3, ...). In `min`, a precedes b iff `a.key < b.key`, or equal keys and `a.seq < b.seq`; in `max`, `a.key > b.key`, or equal keys and `a.seq < b.seq`. |
| **Array layout** | Capacity slots; the active entries are `0..size-1`. Index `i` has parent `(i - 1) / 2` and children `2*i + 1`, `2*i + 2`. The heap property is `entries[parent(i)]` precedes `entries[i]` for every `i > 0`. |
| **Capacity** | Starts at 0. Growth doubles from the current capacity (the first growth allocates 8 slots) until the needed size fits, and counts one `reallocations` event. `clear` keeps the capacity and counters. |
| **push** | Ensure capacity for `size + 1`, append the new entry with the next `seq` at index `size`, then sift up while the entry precedes its parent. Prints nothing; counts `pushes`. |
| **pop** | Empty: runtime error `heap is empty.`. Otherwise take the root; if more than one entry, swap the root with the last slot (one swap), shrink the size and sift the new root down; if one entry, just empty the heap. Prints `key=value`; counts `pops`. |
| **peek** | Empty: runtime error `heap is empty.`. Prints the root `key=value` without removing it. |
| **contains** | Scan entries `0..size-1` in index order; each examined entry is one comparison; stop at the first entry whose key equals `K`. Prints `true`/`false`. |
| **delete** | Same scan (one comparison per examined entry) for the first entry whose key equals `K`; absent: runtime error `key 'K' not found.`. If the match is the last slot, just shrink the size. Otherwise swap it with the last slot (one swap), shrink the size, then repair: when the index is above 0, count one sift-up attempt and sift up if the moved entry precedes its parent (and continue upward); otherwise sift down from that index. Prints nothing; counts `deletes`. |
| **Sift up** | Counts `siftUps` once per run (even if it moves nothing). Each step compares the entry with its parent (one comparison); if it precedes, swap (one swap) and continue from the parent; otherwise stop. |
| **Sift down** | Counts `siftDowns` once per run. While a left child exists inside the heap prefix: if a right child exists, compare right with left (one comparison) and pick the child that precedes; compare that child with the current entry (one comparison); if the child precedes, swap (one swap) and continue from the child's index; otherwise stop. |
| **build** | One or more `KEY=VALUE` tokens split at the first `=`; a token without `=` or with an empty key is a syntax error; the value may be empty. Replaces the heap contents with the listed entries (getting consecutive `seq` numbers in listed order), grows capacity if needed, then runs bottom-up Floyd heapify: sift down every internal node from `count / 2 - 1` down to `0`. Prints nothing; counts `builds`. |
| **sort** | Non-destructive heapsort on a copy of the entries: for `end = count - 1` down to `1`, swap the root with slot `end` (one swap) and sift down inside `0..end-1` (counted in `swaps`, `comparisons`, `siftDowns`). Prints `key=value` of `copy[count-1]` down to `copy[0]` — extraction order, highest priority first. The heap itself is unchanged. Counts `sorts`. |
| **dump** | Pre-order traversal of the tree by index arithmetic: two spaces per depth, then `index: key=value`. Empty heap prints nothing. |
| **Comparisons** | Every key comparison: one per entry examined by `contains`/`delete` search, and one per priority comparison made by the heap routines (a comparison that falls through to `seq` still counts once). |
| **Swaps** | Every exchange of two array slots: sift steps, `pop`'s root/last swap, `delete`'s hole/last swap, and each root/last swap inside `sort`. |
| **Stats output** | Rows `variant`, `size`, `peakSize`, `capacity`, `operations`, `pushes`, `pops`, `deletes`, `builds`, `sorts`, `comparisons`, `swaps`, `siftUps`, `siftDowns`, `reallocations`, `entries`, keys padded to 20 columns then two spaces. `operations` counts executed commands; `peakSize` is the largest size reached after any command; `entries` is `[k1=v1, k2=v2]` in array order (`[]` when empty). |
| **JSON output** | A pretty-printed object with the same fields; `entries` is a one-line array of `{"key": ..., "value": ...}` objects in array order. Non-ASCII text is kept readable; only mandatory JSON escapes are used. |
| **Exit status** | 0 success; 2 usage error or script error (syntax, empty heap, missing key); 3 unreadable script or invalid UTF-8. |

### Errors

Usage errors print `Error: <message>` followed by `Try 'heapops --help' for more information.`
and exit 2. Input errors print `Error: <message>` and exit 3. Script errors print
`Error: <name>: line N, column M: <message>` and exit 2, where `<name>` is the file path or
`<stdin>`.

| Message | Cause |
|---------|-------|
| `expected at most one input file, got N.` | More than one positional file |
| `unknown option '--x'.` | An option the program does not know |
| `option '-v' requires a value.` / `option '--variant' requires a value.` | Missing option value |
| `invalid variant 'x': expected 'min' or 'max'.` | Unknown variant name |
| `options '--json' and '--stats' cannot be used together.` | Both output modes requested |
| `unknown command 'x'.` | Command name not in the command list (column of the command) |
| `push requires two arguments.` | `push` with fewer than two tokens (column after the command) |
| `<command> requires an argument.` | One-argument command with no argument (column after the command) |
| `build requires at least one argument.` | `build` with no entries (column after the command) |
| `invalid build entry 'x': expected KEY=VALUE.` | `build` entry without `=`, or with an empty key (column of the entry token) |
| `unexpected argument 'x'.` | Extra token (column of the extra token) |
| `heap is empty.` | `pop` or `peek` on an empty heap (position of the command) |
| `key 'K' not found.` | `delete` for a key not in the heap (position of the command) |
| `cannot read 'path': No such file or directory` | Unreadable or missing file |
| `'name' is not valid UTF-8 (byte offset N).` | Invalid UTF-8, offset in bytes from the start of the input |

## Project layout

```
day-011-binary-heap/
├── src/
│   ├── Main.java           entry point (UTF-8 streams, System.exit)
│   ├── Cli.java            hand-written argument parser, exit statuses, messages
│   ├── SourceReader.java   bytes → strict UTF-8 → lines
│   ├── ScriptParser.java   lines → operations with code-point columns
│   ├── Op.java             one parsed operation
│   ├── Pair.java           one KEY=VALUE build entry
│   ├── KeyOrder.java       explicit code-point key comparison
│   ├── BinaryHeap.java     array-backed min/max heap: sifts, build, sort, dump
│   ├── Engine.java         executing operations, collecting outputs and statistics
│   ├── RunResult.java      everything a finished run reports
│   ├── KeyValue.java       a key/value pair in the reports
│   ├── Report.java         stats and JSON renderers
│   ├── HeapException.java  empty heap / missing key, turned into ScriptException
│   ├── ScriptException.java
│   ├── InputException.java
│   └── HeapOpsTest.java    dependency-free test harness
├── samples/
│   └── sample.heap
├── Makefile
├── run.sh
└── README.md
```

The split follows the questions a reader asks: *what does the heap do* (`BinaryHeap`), *what
is a script* (`ScriptParser`, `SourceReader`), *what happens when it runs* (`Engine`), *how is
it printed* (`Report`), *how is it called* (`Cli`).

## Design notes

**Array first, nodes never.** The heap is an `Entry[]` whose length is the capacity; the
active entries are `entries[0..size-1]`. The parent and child relationships exist only as index
arithmetic (`(i - 1) / 2`, `2 * i + 1`, `2 * i + 2`). `dumpLines` walks the same arithmetic
with two small explicit stacks (`int[]` index and depth, sized `size`) to print the tree shape
next to each entry's array index.

**One class, two variants.** `BinaryHeap` stores a single `boolean max`; `precedes` asks
`KeyOrder.compare` and flips the sign for `max`, then falls back to `a.seq < b.seq` so equal
keys are FIFO in both variants. `Entry` is a small nested final class with `key`, `value` and
`long seq`.

**One `siftDownOn(Entry[] arr, int index, int count)` for three callers.** `pop`, the downward
branch of an arbitrary `delete`, Floyd heapify in `build` and the heapsort loop in `sort` all
sift the same way inside a prefix `arr[0..count-1]`. Passing the array as a parameter lets
`sort` run on a copy without a second implementation, while `siftDowns`, `comparisons` and
`swaps` still account for the real work done. The upward branch is the mirror image: `push`
calls `siftUp`, while `repair` first checks the parent, counts the sift-up attempt, swaps
upward if needed, and only otherwise sifts down.

**Arbitrary delete is a swap with the last slot and a repair.** Swapping the hole with the
last entry keeps the array complete. Only two things can break: the moved entry may belong
above its parent (sift up) or below its children (sift down) — never both, because the
subtrees were already heaps. If the removed entry was already the last slot, no swap and no
sift happens and none are counted.

**Counter rules are part of the specification.** `comparisons` counts key comparisons only;
`swaps` counts slot exchanges; `siftUps`/`siftDowns` count sift routines run (a sift counts
even when it stops immediately); `reallocations` counts backing-array growths. Because every
rule is written down, the three languages report identical numbers for the same script —
which the cross-language matrix checks on every stats and JSON case.

**Capacity is modeled explicitly.** Capacity starts at 0, the first growth allocates 8 slots
and later growth doubles until the needed size fits, so capacity is 0 or a power of two of at
least 8. `build` can jump several doublings in a single reallocation event, and `clear` keeps
the capacity while resetting the size.

**Keys are ordered by code point.** `KeyOrder.compare` walks code points (`codePointAt`,
`Character.charCount`) instead of using `String.compareTo`, because UTF-16 order puts emoji
below U+E000. Python compares `str` by code point and C compares UTF-8 bytes; the `order` test
script mixes ASCII, Korean, emoji and U+E000 to pin that agreement.

**The heap is the only thing built from scratch.** No `PriorityQueue`, no `TreeSet`, no sorted
list stands in for the heap. The parser and reporters are plain Java on purpose — the day's
subject is the data structure.

**One parser for the command line too.** The argument parser is hand-written rather than
relying on a library, for the same reason as the previous days: three implementations of a
specification should accept the same arguments and print the same usage and error messages
byte for byte.

## Running

```bash
cd java/day-011-binary-heap
make build                                                          # compiles into out/
make run                                                            # min-heap sample
make test                                                           # test harness
java -cp out Main samples/sample.heap                               # min-heap operation output
java -cp out Main --variant max samples/sample.heap                 # max-heap operation output
java -cp out Main --stats samples/sample.heap                       # min statistics
java -cp out Main --variant max --stats samples/sample.heap         # max statistics
java -cp out Main --variant max --json samples/sample.heap          # JSON report
printf 'push b 2\npush a 1\nsort\n' | java -cp out Main
./run.sh --stats --variant max samples/sample.heap
java -cp out Main --help
```

## Example output

```
$ java -cp out Main samples/sample.heap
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
$ java -cp out Main --variant max --stats samples/sample.heap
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
$ java -cp out Main --stats samples/sample.heap
variant               min
size                  0
peakSize              8
capacity              8
operations            41
pushes                10
pops                  4
deletes               4
builds                1
sorts                 5
comparisons           115
swaps                 68
siftUps               13
siftDowns             35
reallocations         1
entries               []
```

```
$ java -cp out Main --variant max --json samples/sample.heap
{
  "variant": "max",
  "size": 0,
  "peakSize": 8,
  "capacity": 8,
  "operations": 41,
  "pushes": 10,
  "pops": 4,
  "deletes": 4,
  "builds": 1,
  "sorts": 5,
  "comparisons": 108,
  "swaps": 75,
  "siftUps": 12,
  "siftDowns": 35,
  "reallocations": 1,
  "entries": []
}

$ printf 'push k first\npush k second\npop\n' | java -cp out Main
k=first

$ printf 'pop\n' | java -cp out Main
Error: <stdin>: line 1, column 1: heap is empty.
(exit status 2)
```

## Tests

137 checks in `HeapOpsTest`, a dependency-free harness (a tiny `check(name, body)` runner
instead of JUnit, so a bare JDK is enough): key order (including the U+E000 vs emoji UTF-16
trap and embedded NUL), both variants, FIFO tie-breaking for equal keys in `push`, `build` and
`sort`, every delete repair path (root, last slot, middle sift-down, middle sift-up,
duplicates, single element), capacity doubling and `clear`, Floyd heapify, non-destructive
heapsort, dump layout, randomized sorted-order checks, strict UTF-8 decoding with byte
offsets, every line terminator, the parser with code-point columns and every syntax error
(including the variadic `build` and its entry rules), the engine's outputs, counters and
runtime-error positions, the exact bytes of the stats and JSON renderers, and the CLI with
option forms, standard input, errors and exit statuses.

```
$ make test
javac -encoding UTF-8 -Xlint:all -d out src/*.java
java -cp out HeapOpsTest
137 checks passed.
```
