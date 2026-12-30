# Day 018 — Huffman coding over Unicode code points (C11)

A command-line runner for **Huffman prefix-code compression built from scratch** in C11,
with no external libraries and no library heap, sort, hash map or compression helper.
Symbols are **Unicode code points** decoded from strict UTF-8 into `uint32_t` arrays (so
Hangul syllables, emoji above the BMP, U+E000 and an embedded NUL are each distinct).
Frequencies live in a **sorted array** searched and inserted by binary search. A
**hand-written array-backed binary min-heap** of `(frequency, order_seq, node_id)` entries
builds the tree deterministically: smallest frequency first, ties broken by the smallest
sequence number. Left edges are `0`, right edges are `1`; the code table is produced by an
iterative traversal with an explicit stack (no recursion) and listed in code-point order.

The same specification, output format and messages are implemented in Python, Java and C;
all three agree byte for byte on **294 cross-language cases** (stdout, stderr and exit
status). The C build is warning-free under `-std=c11 -Wall -Wextra -Wpedantic`, and the
binary is run under UBSan (`-fsanitize=undefined -fno-sanitize-recover=all`) on every one
of those cases, including the 771-check test binary.

This is the C implementation of Day 018.

## Features

- **Code-point symbols**: `hf_decode_utf8` decodes tokens to `uint32_t` code points; a
  Hangul syllable, an emoji, U+E000 and a NUL are each one symbol. Lengths are tracked
  explicitly everywhere, so embedded NUL bytes survive reading, parsing, display,
  encoding, decoding and error messages.
- **Sorted frequency table**: `hf_entry` array (`symbol`, `freq`) in code-point order with
  binary-search `freq_lower_bound`, shifting insert and remove. `text` / `clearText` replace
  the table with counts derived from the text; `freq SYM COUNT` edits one entry in place
  (count `0` removes the symbol). Any table change invalidates the built tree.
- **Hand-written min-heap**: `hf_heap` over `hf_heap_item { freq, seq, node_id }` in a
  growable array. Push counts one comparison per sift-up iteration; pop counts one
  right-vs-left comparison when a right child exists plus one best-vs-entry comparison per
  sift-down iteration. Counters: `heapPushes`, `heapPops`, `comparisons`, `merges`.
- **Deterministic tie-break**: entries order by smallest frequency, then smallest
  `order_seq`; leaves get sequences `0..n-1` in code-point order and each merged internal
  node gets the next strictly increasing sequence.
- **Edge cases**:
  - `build` with 0 symbols: `cannot build a Huffman tree with no symbols.`
  - `build` with 1 symbol: single leaf, code `"0"`, encode/decode round-trips (a `1` bit is
    an error).
  - Checked 64-bit frequency addition: `frequency overflow.` above `9223372036854775807`.
- **`codes`**: `CHAR (U+XXXX, freq=F): BITS` per symbol in code-point order; C0 controls
  and DEL print as `\uXXXX`, everything else literally.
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
| `encodedBits` | Total bits produced by successful encodes (`uint64_t`) |
| `decodedChars` | Total code points produced by successful decodes (`uint64_t`) |
| `symbolCount` | Current frequency-table size |
| `treeNodes` | Nodes in the currently built tree (`2n - 1`), `0` when unbuilt |
| `lastCodeLength` | Bits in the most recent encode; `-` / `null` before the first encode and after `clear` |

A failed command stops the run with a script error at the command's line and column,
frees the partial output and prints nothing to stdout; counters only advance after a
command succeeds.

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
in code points) and exit with status 2; input errors exit with status 3; usage errors
print `Try 'huffops --help' for more information.` and exit with status 2. The whole script
is parsed before `hf_execute` runs, so a syntax error anywhere wins over an earlier runtime
failure.

## Project layout

```
day-018-huffman/
├── huffops.h          public types and functions (buffers, slices, sources, ops,
│                      solver, result, renderers)
├── huffops.c          buffer + UTF-8 helpers, strict validation, source reading,
│                      line splitting, script parsing, Huffman coder, engine,
│                      stats/JSON renderers
├── main.c             hand-written CLI: options, usage, exit statuses
├── test_huffops.c     dependency-free test harness (771 checks)
├── samples/
│   └── sample.huff
├── Makefile           build / test / run / clean
└── README.md
```

## Design notes

**Explicit lengths everywhere.** `hf_slice` is `{ptr, len}` and `hf_buffer` carries
`length` and `capacity`; strings are not assumed NUL-terminated. That is what lets a
symbol be U+0000, a token contain a NUL byte and an error message carry a NUL byte through
to stderr byte for byte. `hf_decode_utf8` reads one code point at an index; `hf_count_code_points`
counts lead bytes to compute code-point columns.

**Strict UTF-8 and line handling match Days 008–017.** `validate_utf8` rejects overlong
forms, surrogates and code points above U+10FFFF and reports the byte offset of the first
bad sequence; one leading BOM is dropped; lines split at LF, CRLF or a bare CR without an
extra trailing line.

**The table, heap and tree are plain arrays.** The frequency table (`hf_entry *freqs`,
`freq_count`, `freq_capacity`) grows by doubling; the tree is a `hf_node` array of exactly
`2n - 1` nodes allocated once per build; the heap is `hf_heap_item` entries in a growable
array (`freq`, `seq`, `node_id`), with `heap_push` / `heap_pop` counting comparisons per
iteration. Leaves are nodes `0..n-1` in code-point order and each merged node takes the
next id, which is also its sequence number.

**Local build, then commit.** `hf_solver_build` allocates local `nodes`, `codes`,
`code_lens` and a local heap. Only after every merge and code generation succeeds does it
call `invalidate_tree` (which uses `codes_count`, the count the old codes were allocated
for — not the current `freq_count`) and install the new tree. A `frequency overflow.` or an
allocation failure frees the locals and leaves the solver and its counters untouched.

**Iterative traversal, no recursion.** `generate_codes` pushes the root on an `int` stack,
pushes right before left, and for each leaf walks its parent chain into a temporary buffer
and reverses it (`"0"` for a single-symbol tree). `hf_solver_tree` uses an explicit
`tree_frame { id, depth }` stack. A 70-symbol Fibonacci tree (depth 69) therefore builds,
prints and encodes without touching the call stack.

**Encode and decode are all-or-nothing.** `hf_solver_encode` builds bits in a temporary
`hf_buffer`; an unknown symbol discards it and formats `symbol CHAR (U+XXXX) is not in the
frequency table.` `hf_solver_decode` collects decoded code points in a `uint32_t` array and
commits `decodes` / `decodedChars` only after the whole bitstring validates. Unexpected
characters are decoded as full code points before formatting, so `👋` is one reported
character, not four bytes.

**Memory hygiene.** Every allocation has an owner: `invalidate_tree` frees nodes, code
strings and code arrays using the count they were created with; `hf_solver_free` also drops
the text, frequency table and saved last encode; `hf_result_free` frees the output buffer
on any failure path. The test suite and every cross-language case run under UBSan with no
report.

## Running

```bash
cd c/day-018-huffman
make                       # cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o huffops main.c huffops.c
make run                   # ./huffops samples/sample.huff
make test                  # builds ./test_huffops and runs it
./huffops --stats samples/sample.huff
./huffops --json samples/sample.huff
printf 'text abracadabra\nbuild\nencode\n' | ./huffops
make clean
```

A C11 compiler (`cc`, `gcc` or `clang`) and `make`.

## Example output

```
$ ./huffops samples/sample.huff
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

```
$ printf 'text ab\nbuild\nencode z\n' | ./huffops
Error: <stdin>: line 3, column 1: symbol z (U+007A) is not in the frequency table.
```

## Tests

```bash
make test
```

**771 checks** in the dependency-free `test_huffops.c` harness:

| Section | What it covers |
|---------|----------------|
| source | valid UTF-8, BOM drop (single and double), BOM-only, invalid sequences with byte offsets (bad byte, surrogate, overlong), embedded NUL, LF/CRLF/bare CR and trailing terminators |
| parser | blank/comment lines, every command, optional tokens, tabs, code-point columns, `freq` symbol checks (ASCII, Hangul, emoji, U+E000, NUL, multi-code-point and control-byte messages), frequency bounds, every syntax error with its column, parse-before-run |
| frequency table | sorted insertion, overwrite, zero removes, missing zero no-op, NUL and Unicode display order, text counting/replacement, invalidation |
| build | empty error, single symbol `"0"`, two-symbol and four-symbol tie-breaks, abracadabra codes/tree/counters, rebuild determinism, overflow and exact boundary, second-merge overflow, invalidated queries |
| encode / decode | current text vs token, omitted and empty, unknown symbols, round trips, incomplete and unexpected-character errors, DEL escape, single-symbol tree, two-symbol tree, Unicode/U+E000/NUL round trips, `clear` and `lastCodeLength` lifetime |
| properties | prefix-free check, **optimal WPL against an independent sorted-array reference on 60 random distributions**, Kraft sum 1, 60 random encode/decode round trips, 70-symbol Fibonacci tree (depth 69, iterative), 30-symbol power-of-two skew, 10-equal-symbol comparison count |
| engine / reports | full script output and counters, runtime error positions, syntax-beats-runtime, NUL and Korean decode output, exact stats and JSON text, padding, dash/null, JSON quoting |
