# Day 008 — double-ended queue with two backends (C)

A command-line runner for a double-ended queue (deque) implemented **from scratch twice**:
once over a growable circular array (ring buffer) and once over a doubly linked list of
nodes. A small operation script drives the deque — `push_front`, `push_back`, `pop_front`,
`pop_back`, `peek_front`, `peek_back`, `get`, `size`, `empty`, `clear`, `dump` — and both
backends are held to the same observable behaviour, byte for byte.

This is the first day of Week 2 (core data structures from scratch). Inputs are strict
UTF-8 (one leading BOM ignored, invalid bytes reported with their byte offset), LF, CRLF and
bare CR all end a line, and the three implementations (Python, Java, C) print byte-identical
output; that equality is checked with `cmp` over 322 cases covering output modes, both
backends, capacity limits, growth, underflow, syntax and runtime errors, invalid UTF-8,
standard input and the CLI.

This is the C implementation of Day 008.

## Features

- **Two interchangeable backends** (`--backend array|list`, default `array`), both driven
  through one `dq_deque` struct:
  - `array` — a ring buffer of `dq_slice` slots with `head` and `size`: the element at
    logical position `i` lives at `(head + i) % capacity`. Operations at either end are O(1)
    amortised; a full array is replaced by one of twice the size (clamped to the capacity
    limit) and the growth is counted as a reallocation. New arrays start at 8 slots, or the
    limit when the limit is smaller.
  - `list` — a doubly linked list of `dq_node` objects with `head` and `tail` pointers: O(1)
    at either end, one node allocated with `malloc` per push and released with `free` per
    pop, never a block reallocation. `get` walks from the nearer end, at most `size / 2`
    steps.
- **Operation-script CLI**: one command per line; spaces and tabs separate tokens; blank
  lines are skipped; a line whose first non-blank character is `#` is a comment, so a `#`
  inside a value is kept. The whole script is parsed before anything runs, so a syntax
  error anywhere wins over an earlier runtime failure, and a failed run prints no partial
  output.
- **Strict input handling**: a hand-written UTF-8 validator rejecting overlong forms,
  surrogates, values above U+10FFFF, truncated sequences and stray continuation bytes,
  reporting the byte offset of the first bad sequence; one leading U+FEFF is dropped; LF,
  CRLF and bare CR all end a line. Errors carry `line N, column M` in code points.
- **Capacity bound**: `--capacity N` (1 to 1,000,000) caps the number of elements; a push
  at the limit is `push_back exceeds the capacity of N.` (or `push_front ...`), and a pop
  frees room again.
- **Two statistical reports**: `--stats` key/value rows padded to 14 columns and `--json`
  with the same numbers, including backend, capacity, limit, size, peak size, operations,
  pushes, pops, reallocations, node count and final contents.
- **A clean CLI**: `-b`/`--backend NAME` (also `--backend=NAME`), `-c`/`--capacity N` (also
  `--capacity=N`), `--stats`, `--json`, `-h`/`--help`, and exit statuses `0` success, `2`
  usage or script error, `3` unreadable script or invalid UTF-8.
- **430 harness checks**; clean under `-Wall -Wextra -Wpedantic` and UndefinedBehaviorSanitizer.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Script input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. The positional file may be `-` or omitted for standard input, named `<stdin>`. |
| **Lines** | A line ends at `\n`, `\r\n` or a bare `\r`. The terminator is not part of the line. A trailing terminator adds no empty line. Line and column numbers are 1-based; columns count code points. |
| **Blank and comment lines** | A line containing only spaces and tabs is blank. A line whose first non-blank character is `#` is a comment. There are no trailing comments: `#` inside a value is part of the value. |
| **Tokens** | Spaces and tabs separate tokens. A `VALUE` is a single non-blank token; it may be any other text (Korean, emoji, commas, `#`). |
| **Commands** | `push_front V`, `push_back V`, `pop_front`, `pop_back`, `peek_front`, `peek_back`, `get I`, `size`, `empty`, `clear`, `dump`. |
| **Parsing before running** | The whole script is parsed first. A syntax error anywhere beats an earlier runtime error, and a failed run prints nothing on stdout. |
| **Array backend** | Ring buffer. Initial capacity is 8, or the limit when `--capacity N` is given and smaller. A full array grows to twice its capacity (clamped to the limit) by copying elements in logical order to slot 0; each growth increments `reallocations`. `clear` keeps the capacity. |
| **List backend** | Doubly linked list. One node per element; `nodes` equals the size; `reallocations` is always 0; `capacity` is not applicable. |
| **Capacity limit** | `--capacity N` accepts N from 1 to 1,000,000. A push when the size equals N fails with `<command> exceeds the capacity of N.`; a pop frees room. |
| **Operation output** | `pop_front`, `pop_back`, `peek_front`, `peek_back` and `get` print the value; `size` prints the decimal size; `empty` prints `true` or `false`; `dump` prints `[a, b, c]` (`[]` when empty). `push_*` and `clear` print nothing. |
| **Stats output** | Rows `backend`, `capacity`, `limit`, `size`, `peakSize`, `operations`, `pushes`, `pops`, `reallocations`, `nodes`, `contents`, keys padded to 14 columns then two spaces. `capacity` prints `-` for the list backend, `nodes` prints `-` for the array backend, `limit` prints `none` when unbounded. `operations` counts executed commands (including output-producing ones); `pushes` and `pops` count successful pushes and pops; `peakSize` is the largest size reached. |
| **JSON output** | A pretty-printed object with `backend`, `capacity`, `limit`, `size`, `peakSize`, `operations`, `pushes`, `pops`, `reallocations`, `nodes`, `contents`. `capacity` and `nodes` are `null` for the backend that lacks them and `limit` is `null` when unbounded. `[]` stays on one line. Non-ASCII text is kept readable; only mandatory JSON escapes are used. |
| **Exit status** | 0 success; 2 usage error or script error (syntax, underflow, capacity, out-of-range index); 3 unreadable script or invalid UTF-8. |

### Errors

Usage errors print `Error: <message>` followed by `Try 'dequeops --help' for more information.`
and exit 2. Input errors print `Error: <message>` and exit 3. Script errors print
`Error: <name>: line N, column M: <message>` and exit 2, where `<name>` is the file path or
`<stdin>`.

| Message | Cause |
|---------|-------|
| `expected at most one input file, got N.` | More than one positional file |
| `unknown option '--x'.` | An option the program does not know |
| `option '-b' requires a value.` / `option '--capacity' requires a value.` | Missing option value |
| `invalid backend 'x': expected 'array' or 'list'.` | Unknown backend name |
| `invalid capacity 'x': expected a positive integer.` | Non-digits, empty, zero, or a value above 1,000,000 |
| `options '--json' and '--stats' cannot be used together.` | Both output modes requested |
| `unknown command 'x'.` | Command name not in the command list (column of the command) |
| `<command> requires an argument.` | `push_front`, `push_back` or `get` with no argument (column after the command) |
| `unexpected argument 'x'.` | Extra token (column of the extra token) |
| `invalid index 'x': expected a non-negative integer.` | `get` index that is not digits only or exceeds 1,000,000 (column of the index) |
| `pop_front on an empty deque.` | Underflow (`pop_back`, `peek_front`, `peek_back` likewise) |
| `push_front exceeds the capacity of N.` | Push when the size equals the capacity limit (`push_back` likewise) |
| `index I is out of range for size S.` | `get` index at or above the current size |
| `cannot read 'path': No such file or directory` | Unreadable or missing file |
| `'name' is not valid UTF-8 (byte offset N).` | Invalid UTF-8, offset in bytes from the start of the input |

## Project layout

```
day-008-deque/
├── dequeops.h        public API: buffer, source, parser, deque backends, engine, renderers
├── dequeops.c        implementation (UTF-8 validation, parsing, both backends, reports)
├── main.c            command-line front end
├── test_dequeops.c   dependency-free test harness
├── samples/
│   └── sample.dq     push/pop at both ends, Korean and emoji values, clear
├── Makefile          build ./dequeops, build and run ./test_dequeops
└── README.md
```

## Design notes

**The same contract, two shapes of memory.** One `dq_deque` struct holds the shared fields
(`backend`, `bounded`, `limit`, `size`) and the fields of either representation: the array's
slot pointer, capacity, head and reallocation count, or the list's head and tail pointers.
The operations in `dequeops.c` pick the representation by the backend name, so the engine
only sees `dq_push_front`, `dq_pop_front` and friends. What differs is visible only in the
statistics: the array reports its growing slot count and reallocations, the list reports
its live node count and never reallocates.

**Ring arithmetic instead of shifting.** `memmove` on every `push_front` would make that
operation O(n). The ring buffer stores the front at `head` and maps logical index `i` to
`(head + i) % capacity`; `head = (head + capacity - 1) % capacity` moves the front backwards
around the ring. When the buffer is full, growth copies the elements in logical order into
slot 0 and resets the head. `clear` zeroes the slots and keeps the capacity. The boundary is
pinned by the tests: eight elements fill the initial array with no reallocation, the ninth
doubles it, and a bounded array grows only as far as its limit.

**Parse everything, then run.** A script is a small program, so it is treated like one:
every line is parsed into a `dq_op` (with its 1-based line and code-point column) before the
first operation runs. A syntax error on line 5 therefore wins over a runtime failure on
line 2, and a failed run never leaves half its output on stdout.

**Lengths everywhere, not C strings.** A value may be any non-blank byte sequence,
including NUL, so every value is a `dq_slice` (`ptr` + `len`), the output is a growable
`dq_buffer` written with `fwrite`, and JSON quoting takes a pointer and a length. Columns
are computed by counting non-continuation bytes from the start of the line.

**Ownership written down.** `dq_source` owns its name, text and line pointers; `dq_program`
owns its op array and borrows slices into the source text; `dq_result` owns its output
buffer and final-contents array and borrows the value slices; nodes belong to the deque.
Every allocation has one owner and one free, which is what the UBSan run checks alongside
the 430 assertions.

## Running

```bash
cd c/day-008-deque
make                                          # builds ./dequeops
make test                                     # builds and runs ./test_dequeops
make run                                      # runs samples/sample.dq
./dequeops samples/sample.dq                  # operation output
./dequeops --stats samples/sample.dq          # statistics summary
./dequeops --backend list --stats samples/sample.dq
./dequeops --json --backend list samples/sample.dq
printf 'push_back a\ndump\n' | ./dequeops     # standard input
./dequeops --capacity 3 samples/sample.dq
./dequeops --help
```

## Example output

```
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

$ ./dequeops --stats samples/sample.dq
backend         array
capacity        8
limit           none
size            0
peakSize        3
operations      14
pushes          4
pops            2
reallocations   0
nodes           -
contents        []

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

$ ./dequeops --json --backend list samples/sample.dq
{
  "backend": "list",
  "capacity": null,
  "limit": null,
  "size": 0,
  "peakSize": 3,
  "operations": 14,
  "pushes": 4,
  "pops": 2,
  "reallocations": 0,
  "nodes": 0,
  "contents": []
}

$ printf 'push_back a\npush_back b\npush_back c\n' | ./dequeops --capacity 2
Error: <stdin>: line 3, column 1: push_back exceeds the capacity of 2.
(exit status 2)
```

## Tests

430 harness checks: strict UTF-8 validation with byte offsets, every line terminator, the
parser with code-point columns and every syntax error, both backends (including ring-wrap,
growth, capacity limits, clear and reuse, and node bookkeeping), the engine's outputs,
statistics, peak size and runtime-error positions, the exact bytes of the stats and JSON
renderers including JSON escaping and NUL bytes, and reading scripts from disk. The CLI is
held to the same ground as the Python and Java versions by the 322-case cross-language
comparison.

```
$ make test
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o test_dequeops test_dequeops.c dequeops.c
./test_dequeops
430 checks passed.
```
