# Day 004 — Strict JSON reader, path query and tree summary (C)

A portable C11 reader for RFC 8259 JSON: it parses an object/array tree with a strict
recursive-descent parser, reports a deterministic summary of the tree — how many nodes of each
kind, the maximum depth, the longest string with a preview, and the smallest and largest
number — and can pull one value out with a `--path` query such as `user.name`,
`items[0].price` or `[2]`.

Numbers are kept as the literal text that was written rather than converted to a `double`, so
`0.1`, `1e400` and `12345678901234567890` survive unchanged and minimum/maximum are decided by
exact decimal comparison. Every error carries a `line N, column M` position counted in Unicode
code points. The Python and Java versions implement the same specification and print
byte-identical output; that equality is checked with `diff` on ASCII, Korean, emoji, BOM,
CRLF, malformed input, path queries and CLI errors.

This is the C implementation of Day 004.

## Features

- **A hand-written UTF-8 decoder** for the input, reporting the byte offset of the first bad
  sequence — the same offset Python's `UnicodeDecodeError` and Java's `CharsetDecoder` report.
- **The parser works on `uint32_t[]`**, so line and column numbers count code points without
  the program ever thinking about a continuation byte.
- **Strict RFC 8259 parsing**: objects, arrays, strings, numbers (kept as literal text),
  `true`, `false`, `null`; whitespace is exactly space, tab, LF and CR. Leading zeros,
  trailing commas, content after the root and raw control characters are errors.
- **Strings done properly**: all escapes, UTF-16 surrogate pairs combined into one code point,
  lone surrogates rejected. Strings are stored as UTF-8 bytes with an explicit length, so even
  `"\u0000"` survives decoding and quoting.
- **Positions in code points** with `\r\n`, bare `\r` and `\n` each counted as one line break;
  one leading U+FEFF is ignored.
- **`--path` queries**: `user.name`, `items[0].price`, `[2]`, `a[0][1]`, keys with spaces or
  Hangul; selected scalars print plainly and containers as compact JSON.
- **Deterministic summary**: counts of the six kinds, depth (root at 1), longest decoded
  string in code points with a 32-code-point preview, and exact min/max number literals.
- **No I/O in the core**: results go into a `jr_buffer`, failures into a status code and a
  message buffer, so `main.c` owns the console and the tests compare finished reports.
- **262 checks** in a zero-dependency harness; builds without a single warning under
  `-std=c11 -Wall -Wextra -Wpedantic`, and runs clean under UndefinedBehaviorSanitizer.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Document** | Optional whitespace, one value, optional whitespace, end of input. Whitespace is exactly space (0x20), tab (0x09), LF (0x0A) and CR (0x0D). Any other character after the root value is an error. |
| **Object** | `{` `}` or members separated by commas. A member is a string name, `:`, and a value. A trailing comma is an error. Member names must be unique in one object. |
| **Array** | `[` `]` or values separated by commas. A trailing comma is an error. |
| **String** | Double-quoted. Raw control characters U+0000–U+001F are errors. Escapes are `\"`, `\\`, `\/`, `\b`, `\f`, `\n`, `\r`, `\t`, `\uXXXX`. A high surrogate (D800–DBFF) must be followed by `\u` and a low surrogate (DC00–DFFF); lone surrogates are errors. |
| **Number** | `-?` then `0` or `[1-9][0-9]*`, optional `.` with at least one digit, optional `e`/`E` with optional `+`/`-` and at least one digit. The literal text is stored unchanged. |
| **Literal** | `true`, `false`, `null` exactly, in lower case. |
| **Input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored; a second one is an ordinary character and an error outside a string. |
| **Position** | `line N, column M`, both from 1. `\r\n`, bare `\r` and `\n` each end one line; the column counts Unicode code points from the start of the line. |
| **Depth** | Containers may nest at most 256 levels, root included; deeper input is an error, not a stack overflow. |
| **Path** | A non-empty sequence of keys and indexes. A key is one or more code points other than `.`, `[` and `]`; an index is `[` digits `]`, at most 2147483647. Segments join with `.` or by adjacency: `a.b`, `a[0].b`, `a[0][1]`, `[2]`. |

Three rules are deliberately stricter than RFC 8259's minimum: **duplicate member names** are
an error (otherwise `--path` would have to choose which one to return), **unpaired surrogate
escapes** are an error (they have no valid UTF-8 form), and **nesting is capped** so a hostile
document cannot exhaust the call stack. The RFC itself notes that names *should* be unique and
allows parsers to set implementation limits.

### Summary fields

| Field | Rule |
|-------|------|
| **root** | The root value's kind. |
| **nodes** | Total value nodes; every object, array, string, number, boolean and null counts once. Object member names are not string nodes. |
| **counts** | One count per kind in the order `object`, `array`, `string`, `number`, `boolean`, `null`. |
| **depth** | The depth of the deepest node; the root value is at depth 1, its children at 2, and so on. |
| **longestString** | The decoded string with the most code points (an emoji from a surrogate pair counts 1). The first one in document order wins a tie. `length` is the full code-point length; `preview` is the first 32 code points plus `…` when truncated, quoted as a JSON string. `null` when the document holds no string value. |
| **minNumber / maxNumber** | Compared by exact mathematical value, not text and not `double`; the literal text of the first occurrence wins a tie (`1` and `1.0` are equal). `null` when there is no number. |

Document order is depth-first in the order written: object members in document order, array
elements left to right.

## Project layout

```
day-004-json-reader/
├── jsonread.h       the public API, with a doc comment per function
├── jsonread.c       decoder, buffers, number comparison, parser, summary, paths, renderers
├── main.c           argument parsing, file and stdin reading, exit statuses
├── test_jsonread.c  the 262-check harness
├── samples/sample.json  a mixed document used by the examples
├── Makefile
└── README.md
```

| Layer | Responsibility |
|-------|----------------|
| `jr_text_decode` | bytes → `uint32_t[]`, with strict validation |
| `jr_buffer` | a growable byte buffer with checked growth and a hand-written JSON string escaper |
| `jr_compare_numbers` | exact comparison of two valid literals, via decimal-string scales |
| `jr_parse` | the recursive-descent grammar and the owned `jr_node` tree |
| `jr_summarize` | counts, depth, longest string + preview, exact min/max |
| `jr_path_parse`, `jr_path_lookup` | the `--path` grammar and tree walk |
| `jr_render_*` | summary text/JSON, compact JSON, the selected value |
| `main.c` | the only file that touches `stdin`, `stdout`, `stderr` and `exit` |

**Ownership is written down.** A `jr_node` owns its number literal or string bytes, and an
object owns its member keys and values; `jr_node_free` releases the whole tree recursively,
including on every failure path of the parser (the partially built member array is freed
before returning). A `jr_summary` borrows `min_number`/`max_number` from the tree and owns
only `longest_preview`, so the tree must outlive the summary; `main.c` frees the summary
before the tree.

**Numbers compare as decimal strings, like the other two versions.** Each literal is
decomposed into sign, normalized digits (no leading or trailing zeros), and a scale — the
position of its most significant digit. The scale is an arbitrary-precision signed decimal
string: the small offset `len(digits) - len(fraction) + trailing` is added to the literal
exponent by decimal-string arithmetic, so a 100-digit exponent stays exact. Two magnitudes
compare by scale, then by digits padded on the right with zeros. No `double`, no `strtod`, no
big-integer library.

**Positions and UTF-8.** The cursor advances over one `uint32_t` at a time. `advance()` is
the only place that moves it, so `\r\n` is counted as one line break there and nowhere else.
Strings are assembled code point by code point into UTF-8 bytes through `jr_buffer`; the
length is kept beside the pointer, which is what lets `"\u0000"` round-trip through
`jr_buffer_append_json_string` and plain selected output just like Python `str` and Java
`String`.

**Every buffer write is checked, and every failure unwinds.** No function prints: reports go
into a `jr_buffer`, errors into a caller message buffer, and the status tells `main.c`
whether it is a usage error (2), a path lookup error (2), a JSON error (3) or out of memory.

## Building and running

```bash
make                  # builds ./jsonread
make test             # builds and runs ./test_jsonread
make run              # summarizes samples/sample.json
make clean            # removes the binaries
```

Without `make`:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o jsonread main.c jsonread.c
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o test_jsonread test_jsonread.c jsonread.c
./jsonread --path 'owner.languages[1]' samples/sample.json
```

```
$ ./jsonread samples/sample.json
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

$ ./jsonread --json samples/sample.json
{
  "input": "samples/sample.json",
  "root": "object",
  "depth": 4,
  "nodes": 22,
  "counts": {"object": 3, "array": 2, "string": 10, "number": 5, "boolean": 1, "null": 1},
  "longestString": {"length": 14, "preview": "daily-projects"},
  "minNumber": "-2.5",
  "maxNumber": "1e3"
}

$ ./jsonread --path owner.name samples/sample.json
안성호

$ ./jsonread --path 'owner.languages[1]' samples/sample.json
Java

$ ./jsonread --path owner samples/sample.json
{"name":"안성호","handle":"@hoya06","languages":["Python","Java","C"]}

$ ./jsonread --path metrics --json samples/sample.json
{"stars":12,"ratio":0.875,"threshold":1e3,"floor":-2.5}
```

## Errors and exit status

| Situation | Message | Exit |
|-----------|---------|------|
| Empty input | `Error: line 1, column 1: unexpected end of input where a value was expected.` | 3 |
| Trailing comma in an object | `Error: line 1, column 9: trailing comma in an object is not allowed.` | 3 |
| Leading zero | `Error: line 1, column 2: invalid number: leading zeros are not allowed.` | 3 |
| Missing fraction digits | `Error: line 1, column 3: invalid number: expected a digit after the decimal point.` | 3 |
| Raw newline in a string | `Error: line 1, column 3: control character U+000A must be escaped in a string.` | 3 |
| Bad escape | `Error: line 1, column 2: invalid escape sequence '\x'.` | 3 |
| Lone high surrogate | `Error: line 1, column 2: unpaired high surrogate in Unicode escape sequence.` | 3 |
| Duplicate key | `Error: line 1, column 10: duplicate key "a" in the object.` | 3 |
| Content after the root | `Error: line 1, column 3: unexpected character '2' after the root value.` | 3 |
| Too deep | `Error: line 1, column 257: nesting is too deep (limit 256).` | 3 |
| Missing file | `Error: cannot read 'notes.json': No such file or directory` | 3 |
| Mis-encoded file | `Error: 'notes.json' is not valid UTF-8 (byte offset 12).` | 3 |
| Unknown option | `Error: unknown option '--nope'.` | 2 |
| Invalid path | `Error: invalid path 'a..b': empty key at position 3.` | 2 |
| Missing key | `Error: path 'user.age': key "age" was not found.` | 2 |
| Index out of range | `Error: path 'items[9]': index 9 is out of range (array length 2).` | 2 |
| Wrong value kind | `Error: path 'user.name.x': cannot look up key "x" on a value of type string.` | 2 |

Usage errors and path *syntax* errors also print `Try 'jsonread --help' for more information.`
Path *lookup* errors do not. The operating system's own wording ("No such file or directory")
is passed through, so it follows the platform's locale.

## Tests

```bash
make test
```

```
./test_jsonread
262/262 checks passed
```

| Group | Covers |
|-------|--------|
| Parser | every scalar and container rule, number grammar, escapes and surrogates, duplicate keys, trailing commas, EOF cases, line/column counting with LF/CRLF/CR and non-ASCII, the BOM, the depth cap, and the exact text of every error |
| Number comparison | equal spellings (`1`, `1.0`, `1e0`), scale ordering, digit comparison, huge exponents beyond 64 bits, zero spellings |
| Paths | key/index grammar, every syntax error position, lookup through objects and arrays, every lookup error, selected-value rendering in plain and `--json` modes |
| Summary | counts, root kind, depth, longest string and ties, code-point measurement, preview truncation, exact min/max and first-literal ties |
| Reports | JSON quoting, compact JSON, exact summary text and JSON, dash/null fields, escaping |

The suite is also run under UndefinedBehaviorSanitizer:
`cc -std=c11 -Wall -Wextra -Wpedantic -O1 -g -fsanitize=undefined -o test_jsonread_ubsan test_jsonread.c jsonread.c && ./test_jsonread_ubsan`
reports 262/262 checks and no undefined behaviour.

## Concepts practised

- A recursive-descent parser where recursion *is* the tree, over `uint32_t[]` code points.
- A tagged struct with a union, explicit ownership, and cleanup on every error path.
- Exact number comparison without `double`, `strtod` or a big-integer library.
- Length-aware UTF-8 strings so even U+0000 round-trips.
- Turning grammar corners into documented errors with positions and exit statuses.
- Byte-deterministic rendering shared with two other languages.

## Compared with the other two versions

| | Python | Java | C |
|---|---|---|---|
| Tests | 244 `unittest` tests | 242 harness checks | 262 harness checks |
| Text model | `str` (code points) | `int[]` from `codePoints()` | `uint32_t[]` from a hand-written decoder |
| Node storage | frozen dataclasses | records implementing `JsonNode` | tagged `jr_node` with a union |
| String storage | `str` | `String` | owned UTF-8 bytes with an explicit length (keeps U+0000) |
| Number comparison | decimal strings | decimal strings | decimal strings |
| Report output | list of lines, joined | `StringBuilder` | `jr_buffer` |

The outputs are identical because the rules are.
