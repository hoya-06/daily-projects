# Day 009 — hash table from scratch with two collision strategies (C)

A command-line runner for a hash table implemented **from scratch twice**: once with
**separate chaining** (an array of buckets, each a singly linked list of nodes) and once
with **open addressing** (linear probing with tombstone deletion). A small operation script
drives the table — `put`, `get`, `delete`, `has`, `hash`, `size`, `empty`, `clear`, `keys`,
`load`, `dump` — and both strategies are held to the same observable behaviour, byte for
byte.

This is the second day of Week 2 (core data structures from scratch). Both hash keys with the
same **FNV-1a 64-bit** function over the UTF-8 bytes of the key, start from the same
power-of-two capacity, grow at the same three-quarters load factor, and rehash in the same
order — so bucket layouts, probe counts, maximum chain/probe lengths and resize counts match
identically in Python, Java and C. Inputs are strict UTF-8 (one leading BOM ignored, invalid
bytes reported with their byte offset), LF, CRLF and bare CR all end a line, and the three
implementations print byte-identical output; that equality is checked with `cmp` over 378
cases covering output, stats and JSON for both strategies, collisions, tombstones, resizes,
Korean and emoji keys, BOM and line endings, every syntax and runtime error with its position,
invalid UTF-8, standard input and the CLI.

This is the C implementation of Day 009.

## Features

- **Two interchangeable strategies** (`--strategy chaining|probing`, default `chaining`),
  both driven through one `ho_table` struct:
  - `chaining` — an array of bucket heads over `ho_node` objects (`key`, `value`, `hash`,
    `next`) allocated with `malloc` and freed on delete, clear or table teardown. A new node
    is prepended to the head of its bucket, so a probe is one node's key compared (an empty
    bucket costs 0 probes).
  - `probing` — an array of `ho_entry` slots with a parallel state array (0 empty,
    1 occupied, 2 tombstone). A lookup walks linearly from the home slot and stops at the
    first EMPTY slot; deleting an entry writes a tombstone so lookups keep walking past it,
    and an insertion reuses the first tombstone on its probe path. A probe is one slot
    examined.
- **One deterministic hash and layout**: 64-bit FNV-1a over the key's UTF-8 bytes
  (`offset_basis = 0xcbf29ce484222325`, `prime = 0x100000001b3`, `uint64_t` wraparound);
  capacity is always a power of two and the home index is `hash & (capacity - 1)`. `hash K`
  prints the 16-digit lowercase hex hash so the function can be checked directly.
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
  partial output. Keys and values are `ho_slice` byte views into the source text, so they
  may contain any bytes the script allows, including NUL.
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
- **581 harness checks**, warning-free with `-std=c11 -Wall -Wextra -Wpedantic`, and clean
  under UBSan (`-fsanitize=undefined -fno-sanitize-recover=all`).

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
├── hashops.h        public declarations: buffers, slices, sources, ops, table, result, renderers
├── hashops.c        implementation: UTF-8, parsing, FNV-1a, both strategies, engine, renderers
├── main.c           hand-written argument parser, exit statuses, messages
├── test_hashops.c   dependency-free test harness
├── samples/
│   └── sample.ht
├── Makefile
└── README.md
```

## Design notes

**The same contract, two shapes of memory.** `ho_table` is one struct with a `strategy`
field: the chaining strategy uses `buckets` (an array of `ho_node *` heads), the probing
strategy uses `slots` (an array of `ho_entry`) and `states` (0 empty, 1 occupied,
2 tombstone). `ho_table_put`, `ho_table_get`, `ho_table_has`, `ho_table_delete`,
`ho_table_clear`, `ho_table_dump` and `ho_table_entries_sorted` branch once on the strategy
and call the matching static function; the engine and renderers never look at the
strategy except for the statistics that apply to it.

**Views into the source, no string copies.** A key or value is a `ho_slice` (pointer and
length) into the decoded script text, which outlives the table for the whole run. That makes
keys free to copy into nodes and slots, lets values contain NUL bytes, and means hashing is
just `ho_fnv1a64(key.ptr, key.len)` over the UTF-8 bytes already in memory.

**One hash function, spelled out three times.** FNV-1a only depends on the key's UTF-8 bytes
and unsigned 64-bit wraparound (`uint64_t`). The capacity is a power of two so the home
index is a mask (`hash & (capacity - 1)`), and `hash K` exposes the raw 64-bit value to the
script so the cross-language comparison pins the function itself, not just its consequences.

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

**Sorted entries without Unicode tables.** UTF-8 preserves code-point order byte-wise, so
sorting the entry array with `qsort` and a comparator that does `memcmp` over the shorter
key and then compares lengths gives the same order as Python's string sort and the explicit
code-point comparator in Java.

**Memory discipline.** Every `malloc` has a failure path that reports
`out of memory while ...`; clearing the chaining table frees every node; freeing the table
walks every bucket; output and renderers grow a byte buffer (`ho_buffer`) with one
`bool`-returning append API, so partial writes never reach stdout. The test suite runs clean
under UBSan (`-fsanitize=undefined -fno-sanitize-recover=all`).

**Parse everything, then run.** A script is a small program, so it is treated like one:
every line is parsed into a `ho_op` (with its 1-based line and code-point column) before the
first operation runs. A syntax error on line 5 therefore wins over a runtime failure on line
2, and a failed run never leaves half its output on stdout.

## Running

```bash
cd c/day-009-hash-table
make                                                          # builds ./hashops
make test                                                     # builds and runs ./test_hashops
make run                                                      # runs samples/sample.ht
./hashops samples/sample.ht                                   # operation output
./hashops --stats samples/sample.ht                           # statistics (chaining)
./hashops --stats --strategy probing samples/sample.ht        # statistics (probing)
./hashops --json --strategy probing samples/sample.ht         # JSON report
printf 'put a 1\nput b 2\nkeys\n' | ./hashops                 # standard input
./hashops --capacity 16 --strategy probing samples/sample.ht
./hashops --help
```

## Example output

```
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

$ ./hashops --stats samples/sample.ht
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

$ ./hashops --json --strategy probing samples/sample.ht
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

$ printf 'put a 1\nget a\nget missing\n' | ./hashops
Error: <stdin>: line 3, column 1: key 'missing' not found.
(exit status 2)
```

## Tests

581 harness checks: FNV-1a vectors and hex formatting, both strategies (collision chains,
probe and collision counts, tombstones, rehash order, growth thresholds, `maxChain` and
`maxProbe`), strict UTF-8 validation with byte offsets, every line terminator, the parser
with code-point columns and every syntax error, the engine's outputs, statistics, peak size
and runtime-error positions, the exact bytes of the stats and JSON renderers including JSON
escaping and NUL bytes, and reading scripts from disk. The CLI is held to the same ground as
the Python and Java versions by the 378-case cross-language comparison.

```
$ make test
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o test_hashops test_hashops.c hashops.c
./test_hashops
581 checks passed.
```

Sanitizer check:

```
$ cc -std=c11 -Wall -Wextra -Wpedantic -O1 -g -fsanitize=undefined -fno-sanitize-recover=all \
      -o /tmp/test_hashops_ubsan test_hashops.c hashops.c && /tmp/test_hashops_ubsan
581 checks passed.
```
