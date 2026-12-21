# Day 009 — hash table from scratch with two collision strategies (Python)

A command-line runner for a hash table implemented **from scratch twice**: once with
**separate chaining** (an array of buckets, each a singly linked list of nodes) and once
with **open addressing** (linear probing with tombstone deletion). A small operation script
drives the table — `put`, `get`, `delete`, `has`, `hash`, `size`, `empty`, `clear`, `keys`,
`load`, `dump` — and both strategies are held to the same observable behaviour, byte for
byte.

This is the second day of Week 2 (core data structures from scratch). Neither strategy uses
Python's `dict` as the table itself. Both hash keys with the same **FNV-1a 64-bit** function
over the UTF-8 bytes of the key, start from the same power-of-two capacity, grow at the same
three-quarters load factor, and rehash in the same order — so bucket layouts, probe counts,
maximum chain/probe lengths and resize counts match identically in Python, Java and C. Inputs
are strict UTF-8 (one leading BOM ignored, invalid bytes reported with their byte offset), LF,
CRLF and bare CR all end a line, and the three implementations print byte-identical output;
that equality is checked with `cmp` over 378 cases covering output, stats and JSON for both
strategies, collisions, tombstones, resizes, Korean and emoji keys, BOM and line endings, every
syntax and runtime error with its position, invalid UTF-8, standard input and the CLI.

This is the Python implementation of Day 009.

## Features

- **Two interchangeable strategies** (`--strategy chaining|probing`, default `chaining`):
  - `chaining` — `ChainingTable`: an array of buckets, each a singly linked list of nodes.
    A new node is prepended to the head of its bucket, so a probe is one node's key
    compared (an empty bucket costs 0 probes).
  - `probing` — `ProbingTable`: an array of slots, each EMPTY, OCCUPIED or TOMBSTONE.
    A lookup walks linearly from the home slot and stops at the first EMPTY slot; deleting
    an entry writes a tombstone so lookups keep walking past it, and an insertion reuses
    the first tombstone on its probe path. A probe is one slot examined.
- **One deterministic hash and layout**: 64-bit FNV-1a over the key's UTF-8 bytes
  (`offset_basis = 0xcbf29ce484222325`, `prime = 0x100000001b3`, unsigned 64-bit
  wraparound); capacity is always a power of two and the home index is
  `hash & (capacity - 1)`. `hash K` prints the 16-digit lowercase hex hash so the function
  can be checked directly.
- **Deterministic resizing**: before inserting a new key, when `(size + 1) * 4 >
  capacity * 3` (chaining) or `(used + 1) * 4 > capacity * 3` (probing, where `used`
  counts occupied slots *and* tombstones) the capacity doubles. Rehashing scans old buckets
  or slots in ascending order and prepends each node to its new bucket (chaining) or places
  each occupied entry by linear probing (probing, dropping tombstones). Rehashing never adds
  to the probe or collision counters; it is counted in `resizes`. The capacity stops at
  1,048,576 buckets.
- **Operation-script CLI**: one command per line; spaces and tabs separate tokens; blank
  lines are skipped; a line whose first non-blank character is `#` is a comment, so a `#`
  inside a key or value is kept. The whole script is parsed before anything runs, so a
  syntax error anywhere wins over an earlier runtime failure, and a failed run prints no
  partial output.
- **Strict input handling**: invalid UTF-8 is reported with the byte offset of the first
  bad sequence; one leading U+FEFF is dropped; LF, CRLF and bare CR all end a line. Errors
  carry `line N, column M` in code points.
- **Initial capacity**: `--capacity N` (a power of two from 4 to 1,048,576, default 8).
- **Rich deterministic statistics**: `--stats` key/value rows padded to 14 columns and
  `--json` with the same numbers — strategy, capacity, size, peak size, load factor,
  operations, puts, overwrites, deletes, lookups, resizes, collisions, probes, max chain
  (chaining), max probe (probing), tombstones (probing), buckets used and the entries sorted
  by key.
- **A clean CLI**: `-s`/`--strategy NAME` (also `--strategy=NAME`), `-c`/`--capacity N`
  (also `--capacity=N`), `--stats`, `--json`, `-h`/`--help`, and exit statuses `0` success,
  `2` usage or script error, `3` unreadable script or invalid UTF-8.
- **196 `unittest` tests** across five modules.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Script input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. The positional file may be `-` or omitted for standard input, named `<stdin>`. |
| **Lines** | A line ends at `\n`, `\r\n` or a bare `\r`. The terminator is not part of the line. A trailing terminator adds no empty line. Line and column numbers are 1-based; columns count code points. |
| **Blank and comment lines** | A line containing only spaces and tabs is blank. A line whose first non-blank character is `#` is a comment. There are no trailing comments: `#` inside a token is part of the token. |
| **Tokens** | Spaces and tabs separate tokens. `KEY` and `VALUE` are single non-blank tokens; they may be any other text (Korean, emoji, `#`, `=`, even NUL). |
| **Commands** | `put K V`, `get K`, `delete K`, `has K`, `hash K`, `size`, `empty`, `clear`, `keys`, `load`, `dump`. |
| **Parsing before running** | The whole script is parsed first. A syntax error anywhere beats an earlier runtime error, and a failed run prints nothing on stdout. |
| **Hash** | FNV-1a 64-bit over the UTF-8 bytes of the key: `h = 0xcbf29ce484222325`; for each byte `b`: `h = ((h XOR b) * 0x100000001b3) mod 2^64`. Home index = `h & (capacity - 1)`. `hash K` prints `h` as 16 lowercase hex digits. |
| **Capacity and growth** | Capacity is a power of two. Initial capacity is 8, or `--capacity N` (4 to 1,048,576, power of two). Before inserting a new key: chaining grows when `(size + 1) * 4 > capacity * 3`; probing grows when `(used + 1) * 4 > capacity * 3`, where `used` is occupied slots plus tombstones. Growth doubles the capacity. At 1,048,576 buckets a further growth fails with `table exceeds the maximum capacity of 1048576.` |
| **Rehash order** | Chaining: scan old buckets 0..capacity-1, each chain head-to-tail, and prepend every node to its new bucket. Probing: scan old slots 0..capacity-1 and place each occupied entry at the first EMPTY slot from its new home slot; tombstones are dropped. Rehash work adds nothing to `probes` or `collisions`; it increments `resizes`. |
| **Chaining probes and collisions** | A probe is one node's key compared while walking a chain (an empty bucket is 0 probes). A new key's put counts a collision when its home bucket already holds a node at insertion time (after any resize). New nodes go to the head of the bucket; overwriting keeps the node's place. `maxChain` is the longest chain ever reached (after any insert or rehash). `maxProbe` and `tombstones` do not apply and print `-` (`null` in JSON). |
| **Probing probes and collisions** | A probe is one slot examined; an unsuccessful search counts the terminating EMPTY slot. A new key's put counts a collision when its home slot is OCCUPIED (by a different key) at insertion time (after any resize); a tombstone at home is not a collision. `maxProbe` is the largest probe count of any single search — a put that resized searches once before the grow and again for placement, and both searches count separately. `maxChain` does not apply and prints `-` (`null` in JSON). |
| **Operation output** | `get K` prints the value (`key 'K' not found.` at runtime when missing); `delete K` prints nothing (`key 'K' not found.` when missing); `has K` prints `true` or `false`; `hash K` prints 16 hex digits; `size` prints the decimal size; `empty` prints `true` or `false`; `clear` prints nothing; `keys` prints `[a, b]` sorted by key in Unicode code-point order; `load` prints the load factor as a three-decimal fraction (`size / capacity`, rounded half up from integer thousandths); `dump` prints the layout — chaining: one line per non-empty bucket `index: k=v -> k=v` (head to tail); probing: one line per occupied slot `index: k=v` and per tombstone `index: <tombstone>`, in slot order. `put` prints nothing. |
| **Stats output** | Rows `strategy`, `capacity`, `size`, `peakSize`, `loadFactor`, `operations`, `puts`, `overwrites`, `deletes`, `lookups`, `resizes`, `collisions`, `probes`, `maxChain`, `maxProbe`, `tombstones`, `bucketsUsed`, `entries`, keys padded to 14 columns then two spaces. `operations` counts executed commands; `puts` counts successful puts; `overwrites` counts puts that replaced an existing key; `deletes` counts successful deletes; `lookups` counts `get` and `has` commands; `peakSize` is the largest size reached; `bucketsUsed` is the number of non-empty buckets (chaining) or occupied slots (probing); `entries` is `[k=v, ...]` sorted by key. |
| **JSON output** | A pretty-printed object with the same fields. `maxChain` is `null` for probing; `maxProbe` and `tombstones` are `null` for chaining. `loadFactor` is a JSON number with three decimals rendered from integer thousandths. `entries` is an array of one-line `{"key": ..., "value": ...}` objects, `[]` on one line when empty. Non-ASCII text is kept readable; only mandatory JSON escapes are used. |
| **Exit status** | 0 success; 2 usage error or script error (syntax, missing key, maximum capacity); 3 unreadable script or invalid UTF-8. |

### Errors

Usage errors print `Error: <message>` followed by `Try 'hashops --help' for more information.`
and exit 2. Input errors print `Error: <message>` and exit 3. Script errors print
`Error: <name>: line N, column M: <message>` and exit 2, where `<name>` is the file path or
`<stdin>`.

| Message | Cause |
|---------|-------|
| `expected at most one input file, got N.` | More than one positional file |
| `unknown option '--x'.` | An option the program does not know |
| `option '-s' requires a value.` / `option '--capacity' requires a value.` | Missing option value |
| `invalid strategy 'x': expected 'chaining' or 'probing'.` | Unknown strategy name |
| `invalid capacity 'x': expected a power of two between 4 and 1048576.` | Non-digits, empty, out of range, or not a power of two |
| `options '--json' and '--stats' cannot be used together.` | Both output modes requested |
| `unknown command 'x'.` | Command name not in the command list (column of the command) |
| `put requires two arguments.` | `put` with fewer than two tokens (column after the command) |
| `<command> requires an argument.` | `get`, `delete`, `has` or `hash` with no argument (column after the command) |
| `unexpected argument 'x'.` | Extra token (column of the extra token) |
| `key 'K' not found.` | `get` or `delete` for a key that is not in the table (position of the command) |
| `table exceeds the maximum capacity of 1048576.` | A new key when the capacity is already 1,048,576 and another growth is due |
| `cannot read 'path': No such file or directory` | Unreadable or missing file |
| `'name' is not valid UTF-8 (byte offset N).` | Invalid UTF-8, offset in bytes from the start of the input |

## Project layout

```
day-009-hash-table/
├── hashops/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m hashops
│   ├── errors.py       UsageError / InputError / ScriptError / TableError
│   ├── hashing.py      FNV-1a 64-bit over UTF-8 bytes, hex formatting
│   ├── tables.py       ChainingTable (linked buckets) and ProbingTable (linear probing, tombstones)
│   ├── script.py       bytes → strict UTF-8 → lines → parsed operations with positions
│   ├── engine.py       executing operations, collecting outputs and statistics
│   ├── report.py       stats and JSON renderers
│   └── cli.py          hand-written argument parser, exit statuses, messages
├── samples/
│   └── sample.ht       put/get/has/delete/dump/load/hash, Korean and emoji keys, clear
├── tests/              test_tables, test_script, test_engine, test_report, test_cli
└── README.md
```

The split follows the questions a reader asks: *what does the hash table do* (`tables`,
`hashing`), *what is a script* (`script`), *what happens when it runs* (`engine`), *how is it
printed* (`report`), *how is it called* (`cli`).

## Design notes

**The same contract, two shapes of memory.** `ChainingTable` and `ProbingTable` expose the
same interface and the same statistics, so the engine never branches on the strategy and the
test suite runs one shared `TableContract` mixin against both classes. What differs is how a
collision is resolved: chaining follows a linked list, probing steps through the slot array
and leaves a tombstone behind on delete.

**One hash function, spelled out three times.** FNV-1a is a handful of lines that only
depend on the key's UTF-8 bytes and unsigned 64-bit wraparound, both languages agree on
exactly. The capacity is a power of two so the home index is a mask (`hash & (capacity - 1)`)
rather than a modulo, and `hash K` exposes the raw 64-bit value to the script so the
cross-language comparison pins the function itself, not just its consequences.

**Tombstones instead of backward-shift deletion.** Deleting a probed entry writes a
TOMBSTONE state rather than shifting later entries back: lookups keep walking past
tombstones until an EMPTY slot, while insertion remembers the first tombstone on its probe
path and reuses it. The load threshold counts `used` (occupied + tombstones), so rehashing
clears tombstones and at least a quarter of the slots always stay EMPTY — which is what
guarantees that every unsuccessful lookup terminates. The `tombstones` statistic and the
`<tombstone>` lines of `dump` make that state visible to the tests.

**Probe accounting that fits each strategy.** In chaining a probe is one node's key
compared, so inserting into an empty bucket costs 0 probes; in probing a probe is one slot
examined, so inserting into an empty home slot costs 1 probe. Because the rule is written
down per strategy, the three languages count the same probes for the same script and the
`probes` / `maxChain` / `maxProbe` rows are byte-identical across Python, Java and C for each
strategy.

**Parse everything, then run.** A script is a small program, so it is treated like one:
every line is parsed into an `Op` (with its 1-based line and code-point column) before the
first operation runs. A syntax error on line 5 therefore wins over a runtime failure on line
2, and a failed run never leaves half its output on stdout.

**Keys are ordered by code point, not by hash.** `keys` and the `entries` row sort keys in
Unicode code-point order, which is Python's string order and — less obviously — C's byte-wise
UTF-8 order. Java's `String.compareTo` compares UTF-16 code units, which would order U+1F44B
before U+FFFD, so the Java version compares code points explicitly.

**The hash table is the only thing built from scratch.** No `dict` shortcut inside a table:
the chaining strategy allocates explicit `_Node` objects with `next` links, the probing
strategy keeps parallel arrays for states, keys, values and stored hashes. The parser and
reporters are plain Python on purpose — the day's subject is the data structure.

**One parser for the command line too.** The argument parser is hand-written rather than
`argparse`, for the same reason as Day 008: three implementations of a specification should
accept the same arguments and print the same usage and error messages byte for byte.

## Running

```bash
cd python/day-009-hash-table
python3 -m hashops samples/sample.ht                                # operation output
python3 -m hashops --stats samples/sample.ht                        # statistics (chaining)
python3 -m hashops --stats --strategy probing samples/sample.ht     # statistics (probing)
python3 -m hashops --json --strategy probing samples/sample.ht      # JSON report
python3 -m hashops --capacity 16 --strategy probing samples/sample.ht
printf 'put a 1\nput b 2\nkeys\n' | python3 -m hashops              # standard input
python3 -m hashops --help
python3 -m unittest -v                                              # tests
```

## Example output

```
$ python3 -m hashops samples/sample.ht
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

$ python3 -m hashops --stats samples/sample.ht
strategy        chaining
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
probes          5
maxChain        1
maxProbe        -
tombstones      -
bucketsUsed     0
entries         []

$ python3 -m hashops --stats --strategy probing samples/sample.ht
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

$ python3 -m hashops --json --strategy probing samples/sample.ht
{
  "strategy": "probing",
  "capacity": 8,
  "size": 0,
  "peakSize": 3,
  "loadFactor": 0.000,
  "operations": 20,
  "puts": 5,
  "overwrites": 1,
  "deletes": 1,
  "lookups": 4,
  "resizes": 0,
  "collisions": 0,
  "probes": 12,
  "maxChain": null,
  "maxProbe": 3,
  "tombstones": 0,
  "bucketsUsed": 0,
  "entries": []
}

$ printf 'put a 1\nget a\nget missing\n' | python3 -m hashops
Error: <stdin>: line 3, column 1: key 'missing' not found.
(exit status 2)

$ printf 'put a 1\n...seven puts...\nsize\nload\n' | python3 -m hashops --stats --capacity 4
strategy        chaining
capacity        16
size            7
peakSize        7
loadFactor      0.438
operations      9
puts            7
overwrites      0
deletes         0
lookups         0
resizes         2
collisions      0
probes          0
maxChain        1
maxProbe        -
tombstones      -
bucketsUsed     7
entries         [a=1, b=2, c=3, d=4, e=5, f=6, g=7]
```

## Tests

196 `unittest` tests: FNV-1a vectors and hex formatting, both strategies through one shared
contract plus collision chains, probe and collision counts, tombstones, rehash order, growth
thresholds and `maxChain`/`maxProbe`, strict UTF-8 decoding with byte offsets, every line
terminator, the parser with code-point columns and every syntax error, the engine's outputs,
statistics, peak size and runtime-error positions, the exact bytes of the stats and JSON
renderers, and the CLI with option forms, standard input, errors and exit statuses.

```
$ python3 -m unittest
Ran 196 tests in 0.043s

OK
```
