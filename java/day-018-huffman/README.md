# Day 018 — Huffman coding over Unicode code points (Java)

A command-line runner for **Huffman prefix-code compression built from scratch** in Java
17, with no external dependencies and no library heap, sort, hash map or compression
helper. Symbols are **Unicode code points** stored in `int` arrays (so Hangul syllables,
emoji above the BMP, U+E000 and an embedded NUL are each distinct). Frequencies live in
**sorted parallel arrays** searched and inserted by binary search. A **hand-written
array-backed binary min-heap** of `(frequency, order_seq, node_id)` entries builds the
tree deterministically: smallest frequency first, ties broken by the smallest sequence
number. Left edges are `0`, right edges are `1`; the code table is produced by an iterative
traversal with an explicit stack (no recursion) and listed in code-point order.

The same specification, output format and messages are implemented in Python, Java and C;
all three agree byte for byte on **294 cross-language cases** (stdout, stderr and exit
status), and the C binary is additionally run under UBSan on every case. The Java build is
warning-free under `javac -encoding UTF-8 -Xlint:all`.

This is the Java implementation of Day 018.

## Features

- **Code-point symbols in `int[]`**: `String.codePoints().toArray()` decodes the token's
  code points once; a Korean syllable, an emoji such as `👋`, U+E000 and NUL each become
  one `int`. Unlike `char` loops, this never splits a surrogate pair.
- **Sorted frequency table**: `symbols[]` / `freqs[]` kept sorted by code point, with
  binary-search `lowerBound`, shifting insert and remove. `text` / `clearText` replace the
  table with counts derived from the text; `freq SYM COUNT` edits one entry in place (a
  count of `0` removes the symbol). Any table change invalidates the built tree.
- **Hand-written min-heap**: an inner `MinHeap` over `Node` references with an explicit
  array. Push counts one comparison per sift-up iteration; pop counts one right-vs-left
  comparison when a right child exists plus one best-vs-entry comparison per sift-down
  iteration. Counters: `heapPushes`, `heapPops`, `comparisons`, `merges`.
- **Deterministic tie-break**: entries order by smallest frequency, then smallest
  `order_seq`. Leaves get sequences `0..n-1` in code-point order; each merged internal
  node gets the next strictly increasing sequence.
- **Edge cases**:
  - `build` with 0 symbols: `cannot build a Huffman tree with no symbols.`
  - `build` with 1 symbol: single leaf, code `"0"`, encode/decode round-trips (a `1` bit is
    an error).
  - Checked 64-bit frequency addition: `frequency overflow.` above `9223372036854775807`.
- **`codes`**: `CHAR (U+XXXX, freq=F): BITS` per symbol in code-point order. C0 controls
  and DEL display as `\uXXXX`; all other characters print literally.
- **`tree`**: deterministic pre-order with two spaces per depth: `freq=F internal` for
  internal nodes, `freq=F CHAR (U+XXXX)` for leaves.
- **`encode [STR]`**: encodes `STR`, or the current text when omitted, and prints the
  bitstring. An unknown symbol is `symbol CHAR (U+XXXX) is not in the frequency table.`
- **`decode [BITS]`**: strict bitstring validation — only `0`/`1`
  (`invalid bitstring: unexpected character 'X'.`), complete code at the end
  (`invalid bitstring: incomplete code at end.`), and in a single-symbol tree a `1` bit is
  `invalid bitstring: bit '1' does not match any code.`
- **`dump`**: `symbols: N`, `built: yes|no`, then `CHAR (U+XXXX): F` per symbol.
- **`clear`**: drops text, frequencies, tree and `lastCodeLength`; keeps the counters.
- **`--stats` and `--json`**: thirteen fields; keys padded to 20 columns plus two spaces,
  or a deterministic JSON object with non-ASCII text readable.

## The specification

**Script grammar** (spaces and tabs separate tokens; a line whose first non-blank character
is `#` is a comment; blank lines are skipped):

```
text [STR]
clearText
freq SYM COUNT
build
codes
encode [STR]
decode [BITS]
tree
dump
clear
```

`text`, `encode` and `decode` take zero or one token; an extra token is
`unexpected argument 'X'.` at its code-point column. `freq` requires two tokens: `SYM`
must be exactly one code point (`invalid symbol 'X': expected a single code point.`) and
`COUNT` a non-negative decimal integer up to `9223372036854775807`
(`invalid frequency 'X': expected a non-negative integer.` / `exceeds 9223372036854775807.`),
both validated at parse time at their token columns.

**State precedence**: there is one frequency table. `text STR` sets the text and replaces
the table with the counts of `STR` (an omitted token or `clearText` empties both). `freq`
edits the same table in place. Both invalidate the built tree.

**Counters**:

| Counter | Meaning |
|---------|---------|
| `operations` | Commands executed successfully (every command, including `text`, `freq`, `dump`, `clear`) |
| `builds` | Successful `build` commands |
| `heapPushes` | Heap pushes during builds (`2n - 1` per build of `n` symbols) |
| `heapPops` | Heap pops during builds (`2(n - 1)` per build) |
| `comparisons` | Heap entry comparisons in sift-up / sift-down during builds |
| `merges` | Internal nodes created (`n - 1` per build) |
| `encodes` | Successful `encode` commands |
| `decodes` | Successful `decode` commands |
| `encodedBits` | Total bits produced by successful encodes |
| `decodedChars` | Total code points produced by successful decodes |
| `symbolCount` | Current frequency-table size |
| `treeNodes` | Nodes in the currently built tree (`2n - 1`), `0` when unbuilt |
| `lastCodeLength` | Bits in the most recent encode; `-` / `null` before the first encode and after `clear` |

Counters are held in `long`. A failed command stops the run with a script error at the
command's line and column, prints no stdout, and adds no further counter.

### Errors

| Message | Meaning |
|---------|---------|
| `unknown command 'X'.` | A line starts with an unknown command |
| `X requires N arguments.` | Too few tokens (`freq` needs two) |
| `unexpected argument 'X'.` | More tokens than the command accepts |
| `invalid symbol 'X': expected a single code point.` | `freq` symbol is not exactly one code point |
| `invalid frequency 'X': expected a non-negative integer.` | Frequency has a sign, decimal point, letter or other non-digit |
| `invalid frequency 'X': exceeds 9223372036854775807.` | Frequency above the signed 64-bit maximum |
| `cannot build a Huffman tree with no symbols.` | Runtime: `build` with an empty table |
| `no Huffman tree has been built.` | Runtime: `codes` / `encode` / `decode` / `tree` before a build or after the table changed |
| `symbol CHAR (U+XXXX) is not in the frequency table.` | Runtime: `encode` met a symbol with no frequency |
| `invalid bitstring: unexpected character 'X'.` | Runtime: `decode` met a character other than `0` or `1` |
| `invalid bitstring: incomplete code at end.` | Runtime: `decode` ended inside a code |
| `invalid bitstring: bit '1' does not match any code.` | Runtime: single-symbol tree given a `1` bit |
| `frequency overflow.` | Runtime: merged frequency exceeds `9223372036854775807` |
| `'name' is not valid UTF-8 (byte offset N).` | Input is not strict UTF-8 |
| `cannot read 'path': reason` | Missing or unreadable script file (exit status 3) |
| `unknown option 'X'.` | Command-line usage error |

Script errors print `Error: NAME: line N, column M: message` (line 1-based, column 1-based
in code points) and exit with status 2. Input errors exit with status 3. Usage errors print
`Try 'huffops --help' for more information.` and exit with status 2. The whole script is
parsed before `Engine.execute` runs, so a syntax error anywhere wins over an earlier runtime
failure and no partial stdout is printed.

## Project layout

```
day-018-huffman/
├── src/
│   ├── Main.java          entry point (UTF-8 stdout/stderr, System.exit)
│   ├── Cli.java           hand-written argument parser, usage text, exit statuses
│   ├── ScriptParser.java  tokens, code-point columns, symbol and frequency validation
│   ├── SourceReader.java  strict UTF-8 decoding with byte offsets, BOM, line splitting
│   ├── Op.java            one parsed operation (kind, position, optional token, freq)
│   ├── Huffman.java       sorted frequency table, MinHeap, Node, deterministic build,
│   │                      iterative code generation, codes/tree/dump, encode/decode
│   ├── Engine.java        running a parsed script and collecting outputs/counters
│   ├── RunResult.java     immutable result record
│   ├── Report.java        stats and JSON renderers
│   ├── ScriptException.java / InputException.java / HuffmanException.java
│   └── HuffOpsTest.java   dependency-free test harness (134 checks)
├── samples/
│   └── sample.huff
├── Makefile               build / run / test / clean
├── run.sh                 compile and run in one step
└── README.md
```

## Design notes

**Code points, not UTF-16 units.** Every string that becomes symbols is converted with
`String.codePoints().toArray()`. `ScriptParser` validates a `freq` symbol with
`codePointCount(0, length) == 1` and reads it with `codePointAt(0)`. `Report` and
`Huffman.displayChar` build text with `Character.toChars(codePoint)`, and `decode` iterates
the bitstring with `codePointAt` / `Character.charCount` so that even a non-BMP character
in a bad bitstring is reported as one `unexpected character '👋'.` The UTF-8 output streams
in `Main` write an embedded NUL as a single zero byte, matching Python and C.

**Explicit arrays for the table and the tree.** The frequency table is two arrays
(`symbols[]`, `freqs[]`) kept sorted with `System.arraycopy`-free loops for insert/remove;
`lowerBound` is the only search. The tree is a `Node[]` of exactly `2n - 1` entries
allocated up front in `build`; each node carries `freq`, `seq`, `nodeId`, `left`, `right`,
`parent`, `edgeBit`, `isLeaf` and `symbol`. The heap array grows by doubling and stores
`Node` references, comparing through `MinHeap.less` on `(freq, seq)`.

**Local build, then commit.** `build` constructs the nodes and heap in local variables and
only copies them into the `Huffman` object after every merge and code generation succeeded.
On a frequency overflow the exception leaves the previous tree, the counters and
`lastCodeLength` exactly as they were. The same rule holds in `setText` / `setFreq` /
`clearText`: changing the table calls `invalidateTree()` and drops `codes` along with
`nodes`.

**Iterative traversal.** `generateCodes` uses an `int[]` as an explicit stack (root, then
right before left) and walks parent pointers per leaf to build each code; `treeLines` uses
two parallel `int[]` stacks for node and depth. No recursive method is used, so a
Fibonacci-skewed tree of depth 69 and 139 nodes prints and encodes without touching the
call stack.

**Table alignment.** Leaves occupy node ids `0..n-1` in the same order as the sorted
frequency table, so `codes[i]` always belongs to `symbols[i]` — generated by walking the
explicit stack and storing by leaf id, with no sorting step. `encode` looks up a symbol with
`lowerBound` and appends `codes[index]`. `decode` resets to `rootId` on every leaf and
checks `current != rootId` at the end for the incomplete-code error; the single-symbol tree
is handled by its explicit `"0"` branch.

**Parser and reader conventions match Days 008–017.** `SourceReader` uses a strict
`CharsetDecoder` with `CodingErrorAction.REPORT` and reports `input.position()` as the byte
offset of the first malformed sequence; one leading BOM is dropped; LF, CRLF and bare CR
split lines. `ScriptParser` counts columns with `codePointCount` so Korean and emoji
prefixes shift columns identically to Python and C. `Cli` accepts options before or after
the file, treats `--` as the end of options, and reads stdin for `-` or no file.

## Running

```bash
cd java/day-018-huffman
make                       # javac -encoding UTF-8 -Xlint:all -d out src/*.java
make run                   # java -cp out Main samples/sample.huff
make test                  # java -cp out HuffOpsTest
java -cp out Main --stats samples/sample.huff
java -cp out Main --json samples/sample.huff
printf 'text abracadabra\nbuild\nencode\n' | java -cp out Main
./run.sh samples/sample.huff
```

Java 17 or newer (records, switch expressions, `Stream.toList`), no external dependencies.

## Example output

```
$ java -cp out Main samples/sample.huff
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
symbols: 5
built: yes
a (U+0061): 5
b (U+0062): 2
c (U+0063): 1
d (U+0064): 1
r (U+0072): 2
01101110100010101101110
abracadabra
symbols: 5
built: no
a (U+0061): 4
b (U+0062): 2
c (U+0063): 1
r (U+0072): 2
z (U+007A): 2
a (U+0061, freq=4): 11
b (U+0062, freq=2): 101
c (U+0063, freq=1): 100
r (U+0072, freq=2): 00
z (U+007A, freq=2): 01
01111010011
zabra
x (U+0078, freq=9): 0
freq=9 x (U+0078)
000
xxx
가 (U+AC00, freq=2): 0
나 (U+B098, freq=1): 10
👋 (U+1F44B, freq=1): 11
010011
symbols: 0
built: no
```

```
$ java -cp out Main --stats samples/sample.huff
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

```
$ printf 'text ab\nbuild\nencode z\n' | java -cp out Main
Error: <stdin>: line 3, column 1: symbol z (U+007A) is not in the frequency table.
```

## Tests

```bash
make test
```

**134 checks** in the dependency-free `HuffOpsTest` harness:

| Section | What it covers |
|---------|----------------|
| helpers | `formatCodePoint`, `displayChar` (controls escaped, space literal), `MAX_FREQUENCY` |
| frequency table | sorted insertion, overwrite, zero removes / missing no-op, NUL, text counts and replacement precedence, invalidation of the tree |
| build | empty error, single symbol `"0"`, two-symbol and four-symbol tie-breaks, abracadabra codes/tree/counters, rebuild determinism, overflow and exact boundary, second-merge overflow, queries without a tree |
| encode / decode | current text vs token, omitted/empty, unknown ASCII and emoji symbols, round trips, incomplete and unexpected-character errors, DEL escape, single-symbol tree (`0`, `1`, `02`), two-symbol tree, Unicode + U+E000 + NUL round trips |
| clear | state reset, counters kept, reuse, `lastCodeLength` lifetime |
| properties | prefix-free check, exact Kraft sum 1, **optimal WPL against an independent `PriorityQueue` reference on 60 random distributions**, 50 random round trips, 30 random token round trips, 70-symbol Fibonacci tree (depth 69, iterative), 30-symbol power-of-two skew, 10-equal-symbol comparison count |
| parser / source | strict UTF-8 offsets, BOM, line splitting, every command and syntax error with column, single-code-point symbol checks, frequency bounds, parse-before-run |
| engine / reports / CLI | full script output and counters, runtime error positions, stats/JSON exact text and padding, arguments, exit statuses 0/2/3, stdin, files, directories, invalid UTF-8, BOM/CRLF, embedded NUL in scripts and error messages |
