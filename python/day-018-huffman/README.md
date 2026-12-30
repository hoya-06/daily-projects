# Day 018 — Huffman coding over Unicode code points (Python)

A command-line runner for **Huffman prefix-code compression built from scratch**. Symbols
are **Unicode code points** (Python `str` characters, so Hangul syllables, emoji, U+E000
and an embedded NUL are each a distinct symbol). Frequencies live in a **sorted array** in
code-point order, searched and inserted by binary search — no `dict`, no `sorted()`, no
`heapq`, and no compression library anywhere. A **hand-written array-backed binary
min-heap** of `(frequency, order_seq, node_id)` entries builds the tree deterministically:
smallest frequency first, ties broken by the smallest sequence number. Left edges are `0`,
right edges are `1`; the code table is produced by an iterative traversal with an explicit
stack (no recursion) and is listed in code-point order. Encode prints a bitstring; decode
validates every bit strictly.

Because the frequency table, the heap's comparison order and the tree traversal are fully
specified, Python, Java and C produce byte-identical output, counters, statistics, JSON and
error messages. The three implementations agree on **294 cross-language cases** checked with
`cmp` (stdout, stderr and exit status), and the C binary is also clean under UBSan on every
case.

This is the Python implementation of Day 018.

## Features

- **Symbols are Unicode code points**: a token's characters are used verbatim (no quote or
  escape processing), so `가`, `👋`, `\ue000` and a NUL are one symbol each. Because spaces
  and tabs separate tokens, a string token cannot hold an ASCII space or tab.
- **Sorted frequency table**: an array of `(code_point, frequency)` entries kept in
  code-point order with binary-search lookup and insertion. `text` / `clearText` replace
  the table with counts derived from the text; `freq SYM COUNT` edits one entry in place
  (a count of `0` removes the symbol). Any change to the table invalidates the built tree.
- **Hand-written min-heap**: an array-backed binary heap of `(frequency, order_seq,
  node_id)` entries. Pushing counts one comparison per sift-up iteration; popping counts
  one right-vs-left comparison when a right child exists plus one best-vs-entry comparison
  per sift-down iteration. Counters: `heapPushes`, `heapPops`, `comparisons`, `merges`.
- **Deterministic tie-break**: entries order by smallest frequency, then smallest
  `order_seq`. Leaves are given sequences `0..n-1` in code-point order, and each merged
  internal node takes the next strictly increasing sequence, so equal frequencies always
  resolve the same way.
- **Edge cases handled cleanly**:
  - `build` with **0 symbols** is a runtime error: `cannot build a Huffman tree with no symbols.`
  - `build` with **1 symbol** creates a single leaf whose code is `"0"`, so encode/decode
    round-trips (`0` bits decode back to that symbol; a `1` bit is an error).
  - Frequency sums use checked 64-bit addition: `frequency overflow.` when a merged
    frequency would exceed `9223372036854775807`.
- **Codes in code-point order**: `codes` prints `CHAR (U+XXXX, freq=F): BITS` per symbol,
  e.g. `a (U+0061, freq=5): 0`. Control characters (C0 controls and DEL) are displayed as
  `\uXXXX`; everything else is printed literally.
- **`tree`**: a deterministic pre-order listing indented two spaces per depth. Internal
  nodes print `freq=F internal`; leaves print `freq=F CHAR (U+XXXX)`.
- **`encode [STR]`**: encodes `STR`, or the current text when the token is omitted, and
  prints the bitstring. A symbol not in the frequency table is a runtime error:
  `symbol CHAR (U+XXXX) is not in the frequency table.`
- **`decode [BITS]`**: decodes a strict bitstring (omitted token = empty bitstring). Only
  `0` and `1` are accepted (`invalid bitstring: unexpected character 'X'.`); a bitstring
  ending inside a code is `invalid bitstring: incomplete code at end.`; in a single-symbol
  tree a `1` bit is `invalid bitstring: bit '1' does not match any code.`
- **`dump`**: a read-only view of the frequency table and build state:

  ```
  symbols: 5
  built: yes
  a (U+0061): 5
  ...
  ```

- **`clear`**: resets the text, frequencies, tree and `lastCodeLength` while the cumulative
  counters stay.
- **`--stats` and `--json`**: the same thirteen fields, keys padded to 20 columns followed
  by two spaces, or a pretty-printed deterministic JSON object with non-ASCII text left
  readable.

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

`text`, `encode` and `decode` take zero or one token; an extra token is reported as
`unexpected argument 'X'.` at its code-point column. `freq` requires exactly two tokens:
`SYM` must be a single Unicode code point (`invalid symbol 'X': expected a single code
point.`) and `COUNT` a non-negative decimal integer of at most `9223372036854775807`
(`invalid frequency 'X': expected a non-negative integer.` / `exceeds 9223372036854775807.`),
both validated at parse time at their token columns.

**State precedence**: there is one frequency table. `text STR` sets the text and replaces
the table with the counts of `STR` (an omitted token or `clearText` empties both). `freq`
edits that same table in place. Both invalidate the built tree (it must be rebuilt before
`codes` / `encode` / `decode` / `tree`).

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

`operations` counts a command only when it succeeds; a failed run increments no further
counter and prints no output at all.

### Errors

| Message | Meaning |
|---------|---------|
| `unknown command 'X'.` | A line starts with an unknown command |
| `X requires N arguments.` | Too few tokens (`freq` needs two) |
| `unexpected argument 'X'.` | More tokens than the command accepts |
| `invalid symbol 'X': expected a single code point.` | `freq` symbol is not exactly one code point |
| `invalid frequency 'X': expected a non-negative integer.` | Frequency has a sign, decimal point, letter or other non-digit |
| `invalid frequency 'X': exceeds 9223372036854775807.` | Frequency is above the signed 64-bit maximum |
| `cannot build a Huffman tree with no symbols.` | Runtime: `build` with an empty frequency table |
| `no Huffman tree has been built.` | Runtime: `codes` / `encode` / `decode` / `tree` before a build or after the table changed |
| `symbol CHAR (U+XXXX) is not in the frequency table.` | Runtime: `encode` met a symbol with no frequency |
| `invalid bitstring: unexpected character 'X'.` | Runtime: `decode` met a character other than `0` or `1` |
| `invalid bitstring: incomplete code at end.` | Runtime: `decode` ended inside a code |
| `invalid bitstring: bit '1' does not match any code.` | Runtime: single-symbol tree given a `1` bit |
| `frequency overflow.` | Runtime: a merged frequency exceeds `9223372036854775807` |
| `'name' is not valid UTF-8 (byte offset N).` | Input is not strict UTF-8; offset in bytes from the start |
| `cannot read 'path': reason` | The script file is missing or unreadable (exit status 3) |
| `unknown option 'X'.` | Command-line usage error |

Script errors print `Error: NAME: line N, column M: message` where line is 1-based and the
column is 1-based counted in Unicode code points, and exit with status 2. Input errors exit
with status 3. Usage errors print `Try 'huffops --help' for more information.` and exit
with status 2. The whole script is parsed before anything runs, so a syntax error anywhere
wins over an earlier runtime failure.

## Project layout

```
day-018-huffman/
├── huffops/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m huffops entry point
│   ├── cli.py          hand-written argument parser, exit statuses, messages
│   ├── script.py       UTF-8 reading, line splitting, tokens, code-point columns,
│   │                   single-code-point symbol and frequency validation, Op
│   ├── huffman.py      Huffman: sorted frequency table, _MinHeap, deterministic build,
│   │                   iterative code generation, codes/tree/dump, encode/decode,
│   │                   clear, counters and lastCodeLength
│   ├── engine.py       executing operations, collecting outputs and statistics
│   ├── report.py       stats and JSON renderers
│   └── errors.py       UsageError, InputError, ScriptError, HuffmanError
├── samples/
│   └── sample.huff     abracadabra, frequency edits, single symbol, Unicode, clear
├── tests/
│   ├── test_script.py   decoding, splitting, symbol and frequency validation, columns
│   ├── test_huffman.py  frequency table, heap, tree, codes, encode/decode, overflow,
│   │                    prefix-free/Kraft/WPL properties vs a heapq reference, round trips
│   ├── test_engine.py   script outputs, operation positions, parse-before-run
│   ├── test_report.py   stats padding, JSON text, quoting
│   └── test_cli.py      arguments, exit statuses, stdin/file/BOM/CRLF/UTF-8 errors
└── README.md
```

## Design notes

**The frequency table really is an array with binary search.** `_lower_bound` finds the
first index whose code point is `>= symbol`; `set_freq` replaces, inserts or removes at
that index, and `set_text` counts text code points one by one through the same insertion
path. No `dict` is used for counting even when deriving frequencies from text — a large text
over a small alphabet still pays only `O(distinct symbols)` per code point.

**The heap is written out, not imported.** `_MinHeap.push` appends and sifts up; `pop` moves
the last entry to the root and sifts down. Comparisons go through `_heap_less`, which orders
by `(freq, seq)`; both sift directions count comparisons exactly as documented. During
`build` the heap and the local node list are built first and only committed to the solver
after the whole build succeeds, so a frequency overflow leaves the previous state and all
counters untouched.

**The tree is deterministic by construction.** Leaves are created in code-point order with
`seq = 0..n-1` and `node_id = 0..n-1`; each merge creates node `n, n+1, ...` and uses the
same number as `seq`. The first pop becomes the left child (`edge_bit = 0`), the second the
right child (`edge_bit = 1`). For equal weights this gives the familiar left-to-right
ordering (e.g. `a=00, b=01, c=10, d=11` for four equal symbols).

**Codes come from an explicit-stack traversal.** `_generate_codes` walks the tree
pre-order with a Python list as the stack (right child pushed before left), and reads each
leaf's bits by walking its parent chain iteratively. Because leaves are stored in
code-point order, the resulting table is already sorted — no `sort()` is needed and a
maximally skewed tree (a Fibonacci distribution with depth 69) cannot hit the recursion
limit.

**Encoding is strict and all-or-nothing.** `encode` resolves every symbol through binary
search before committing counters; the first unknown symbol produces the runtime error and
the bitstring is discarded. Decoding walks leaf-to-root per bit, validates `0`/`1` as it
goes, and only commits `decodes` / `decodedChars` after the whole bitstring decoded
cleanly. The single-symbol tree is handled explicitly: its only code is `"0"`.

**Strict input handling matches Days 008–017.** `decode_utf8` reports the byte offset of the
first bad sequence, drops one leading U+FEFF, and `split_lines` splits at LF / CRLF / bare CR
without inventing an extra trailing line. Columns are counted in code points (`len` of the
prefix string in Python), so Korean and emoji prefixes shift columns exactly as in Java and
C.

## Running

```bash
cd python/day-018-huffman
python3 -m huffops samples/sample.huff
python3 -m huffops --stats samples/sample.huff
python3 -m huffops --json samples/sample.huff
printf 'text abracadabra\nbuild\nencode\n' | python3 -m huffops
python3 -m unittest -v
```

Python 3.9 or newer, standard library only.

## Example output

```
$ python3 -m huffops samples/sample.huff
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
$ python3 -m huffops --stats samples/sample.huff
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
$ python3 -m huffops --json samples/sample.huff
{
  "operations": 29,
  "builds": 4,
  "heapPushes": 24,
  "heapPops": 20,
  "comparisons": 38,
  "merges": 10,
  "encodes": 4,
  "decodes": 3,
  "encodedBits": 43,
  "decodedChars": 19,
  "symbolCount": 0,
  "treeNodes": 0,
  "lastCodeLength": null
}
```

```
$ printf 'text ab\nbuild\nencode z\n' | python3 -m huffops
Error: <stdin>: line 3, column 1: symbol z (U+007A) is not in the frequency table.
```

```
$ printf 'text ab\nbuild\n' | python3 -m huffops --stats
operations            2
builds                1
heapPushes            3
heapPops              2
comparisons           1
merges                1
encodes               0
decodes               0
encodedBits           0
decodedChars          0
symbolCount           2
treeNodes             3
lastCodeLength        -
```

## Tests

```bash
python3 -m unittest -v
```

**129 tests** across five `unittest` modules:

| Module | What it covers |
|--------|----------------|
| `test_script.py` | Strict UTF-8 decoding and byte offsets, BOM handling, LF/CRLF/CR splitting, every command and syntax error with its code-point column, single-code-point `SYM` validation (ASCII, Hangul, emoji, U+E000, NUL), frequency bounds, optional arguments, comments and tabs, parse-before-run ordering. |
| `test_huffman.py` | Frequency table order and invalidation, deterministic builds for single/two/four/abracadabra/skewed distributions, exact heap push/pop/comparison/merge counts, recursive-free Fibonacci depth-69 traversal, overflow and its exact boundary, codes/tree/dump text, encode/decode round trips and every error, `clear` behaviour, prefix-free property, exact Kraft sum 1, **optimality against an independent heapq-based WPL reference on 60 random distributions**, and 50 + 30 random round-trip checks. |
| `test_engine.py` | Whole-script outputs, operation counting, `clear`, runtime error positions, unicode and NUL scripts. |
| `test_report.py` | Exact `--stats` and `--json` text, 20-column key padding, `-`/`null` before the first encode, key order, JSON quoting and escaping. |
| `test_cli.py` | Hand-written argument parsing, help and usage errors, exit statuses 0/2/3, stdin and `-`, file input, `--`, stats/JSON modes, BOM/CRLF/bare CR, invalid UTF-8 offsets, missing files and directories. |
