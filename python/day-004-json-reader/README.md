# Day 004 — Strict JSON reader, path query and tree summary (Python)

A command-line reader for RFC 8259 JSON: it parses an object/array tree with a strict
recursive-descent parser, reports a deterministic summary of the tree — how many nodes of each
kind, the maximum depth, the longest string with a preview, and the smallest and largest
number — and can pull one value out with a `--path` query such as `user.name`,
`items[0].price` or `[2]`.

Numbers are kept as the literal text that was written rather than converted to a `float`, so
`0.1`, `1e400` and `12345678901234567890` survive unchanged and minimum/maximum are decided by
exact decimal comparison. Every error carries a `line N, column M` position counted in Unicode
code points. The Java and C versions implement the same specification and print
byte-identical output; that equality is checked with `diff` on ASCII, Korean, emoji, BOM,
CRLF, malformed input, path queries and CLI errors.

This is the Python implementation of Day 004.

## Features

- **Strict RFC 8259 parsing**: objects, arrays, strings, numbers (kept as literal text),
  `true`, `false`, `null`; the only whitespace is space, tab, LF and CR.
- **The strict parts of the grammar**: no leading zeros, no `+1`, no `.5`, no `1.`, exponent
  needs digits, no trailing commas, no comments, nothing but whitespace after the root value.
- **Strings done properly**: all escapes (`\" \\ \/ \b \f \n \r \t \uXXXX`), UTF-16 surrogate
  pairs combined into one code point, raw control characters U+0000–U+001F rejected, lone
  surrogates rejected.
- **UTF-8 and BOM**: strict UTF-8 decoding with the byte offset of the first bad sequence; one
  leading U+FEFF byte-order mark is ignored.
- **Positional errors**: `line 1, column 8: trailing comma in an array is not allowed.` The
  line counts `\r\n`, bare `\r` or `\n`; the column counts code points.
- **`--path` queries**: `user.name`, `items[0].price`, `[2]`, `a[0][1]`, keys with spaces or
  Hangul; a selected scalar is printed plainly (string decoded, number literal, boolean/null
  word), a selected container as compact JSON; with `--json` every selected value is compact
  JSON.
- **Deterministic summary**: counts of the six kinds, depth (root at 1), longest decoded
  string in code points with a 32-code-point preview, and exact min/max number literals.
- **A clean CLI**: file or standard input, `-p/--path`, `--json`, `--help`, and unified exit
  statuses `0` / `2` / `3`.
- **244 `unittest` tests** across six modules.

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
an error (otherwise `--path` would have to choose which one to return, and the summary's
string/number order could depend on it), **unpaired surrogate escapes** are an error (they
have no valid UTF-8 form), and **nesting is capped** so a hostile document cannot exhaust the
call stack. The RFC itself notes that names *should* be unique and allows parsers to set
implementation limits.

### Summary fields

| Field | Rule |
|-------|------|
| **root** | The root value's kind. |
| **nodes** | Total value nodes; every object, array, string, number, boolean and null counts once. Object member names are not string nodes. |
| **counts** | One count per kind in the order `object`, `array`, `string`, `number`, `boolean`, `null`. |
| **depth** | The depth of the deepest node; the root value is at depth 1, its children at 2, and so on. |
| **longestString** | The decoded string with the most code points (an emoji from a surrogate pair counts 1). The first one in document order wins a tie. `length` is the full code-point length; `preview` is the first 32 code points plus `…` when truncated, quoted as a JSON string. `null` when the document holds no string value. |
| **minNumber / maxNumber** | Compared by exact mathematical value, not text and not `float`; the literal text of the first occurrence wins a tie (`1` and `1.0` are equal). `null` when there is no number. |

Document order is depth-first in the order written: object members in document order, array
elements left to right.

## Project layout

```
day-004-json-reader/
├── jsonread/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m jsonread
│   ├── errors.py       UsageError / JsonError / path errors and the "line N, column M" builder
│   ├── model.py        the six node dataclasses
│   ├── parser.py       the recursive-descent RFC 8259 parser and cursor
│   ├── numbers.py      exact comparison of number literals
│   ├── path.py         path grammar, segments and tree lookup
│   ├── summary.py      tree statistics and the summary value
│   ├── report.py       summary text/JSON, compact JSON, selected-value rendering
│   ├── reader.py       reading bytes, strict UTF-8 decoding
│   └── cli.py          argument parsing, exit statuses, messages
├── samples/sample.json a mixed document used by the examples
├── tests/              test_parser, test_numbers, test_path, test_summary, test_report, test_cli
└── README.md
```

The split follows the questions a reader asks: *what is a value* (`model`), *what is the
grammar* (`parser`), *how do two numbers compare* (`numbers`), *what does a path select*
(`path`), *what does the tree add up to* (`summary`), *how is it printed* (`report`), *where
does the text come from* (`reader`), *how is it called* (`cli`).

## Design notes

**A recursive-descent parser with a cursor.** `_Parser` keeps the decoded text, a position in
code points, and the current line and column. `parse_value(depth)` is the single entry to the
grammar: it dispatches on the next character to `parse_object`, `parse_array`, `parse_string`,
`parse_number` or a literal. Containers call `parse_value(depth + 1)` for their children,
which is the whole of the "nested tree" idea; the depth argument turns the 256-level cap into
a one-line check before descending.

**Numbers are text until they must be compared.** Holding a number as its literal means the
summary can print exactly what the author wrote, with no float rounding and no overflow. The
price is that `minNumber`/`maxNumber` need a real comparison, so `numbers.py` decomposes each
literal into `sign × digits × 10^scale`, where the digits have no leading or trailing zeros
and the scale is an arbitrary-precision signed decimal string (so a hundred-digit exponent is
compared digit by digit, never clamped). Two magnitudes compare by the position of their
most significant digit first, then by digits padded on the right with zeros. That is exact,
uses no `float`, and is the same arithmetic in all three languages.

**Line and column live in one place.** `_advance()` is the only method that moves the cursor,
so it is the only place that has to know `\r\n` is one line break and that a Hangul syllable
or an emoji advances the column by exactly one. Every error message is built from the cursor's
`(line, column)` at the moment the parser stops.

**Strict JSON is not just the RFC regexes.** Making duplicate keys and lone surrogates errors
gives `--path` exactly one value to find and keeps every decoded string representable as UTF-8.
Ignoring one leading BOM makes files saved by Windows editors work without letting a BOM
anywhere else become an invisible character in a key.

**One renderer rulebook.** Summary labels are padded to 13 characters; kind counts are
indented two spaces and padded to 11; JSON is written line by line with a fixed key order;
`json_quote` escapes `"`, `\` and the named control escapes by hand, `\u00xx` for other
controls, and leaves non-ASCII text readable. Compact JSON has no whitespace and keeps member
order. All of it is only a function of the tree, so the Java and C versions can reproduce it
byte for byte.

**Path errors are separate from input errors.** A path that does not parse is a command-line
problem and exits 2 with the "Try 'jsonread --help'" hint. A path that parses but does not
match the document (missing key, index out of range, key on an array) also exits 2 but without
the hint, because the command line itself was fine. A malformed document is always exit 3 and
is reported before any path lookup.

## Running

```bash
python3 -m jsonread samples/sample.json
python3 -m jsonread --json samples/sample.json
python3 -m jsonread --path owner.name samples/sample.json
python3 -m jsonread --path 'owner.languages[1]' samples/sample.json
python3 -m jsonread --path metrics --json samples/sample.json
cat export.json | python3 -m jsonread --path 'items[0].price'
python3 -m jsonread --help
```

```
$ python3 -m jsonread samples/sample.json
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

`--json` prints the same summary with a fixed key order:

```
$ python3 -m jsonread --json samples/sample.json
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
```

`--path` prints one value: a string as decoded text, a number as its literal, a container as
compact JSON, and with `--json` every value as compact JSON:

```
$ python3 -m jsonread --path owner.name samples/sample.json
안성호

$ python3 -m jsonread --path 'owner.languages[1]' samples/sample.json
Java

$ python3 -m jsonread --path owner samples/sample.json
{"name":"안성호","handle":"@hoya06","languages":["Python","Java","C"]}

$ python3 -m jsonread --path metrics --json samples/sample.json
{"stars":12,"ratio":0.875,"threshold":1e3,"floor":-2.5}
```

A document where the longest string is cut for the preview, and a number comparison that a
float cannot do:

```
$ printf '{"s": "abcdefghijklmnopqrstuvwxyzABCDEFGHIJK"}' | python3 -m jsonread
input         <stdin>
root          object
depth         2
nodes         2
  object      1
  array       0
  string      1
  number      0
  boolean     0
  null        0
longestString 37  "abcdefghijklmnopqrstuvwxyzABCDEF…"
minNumber     -
maxNumber     -

$ printf '[1e400, 9.9e399]' | python3 -m jsonread --path '[0]'
1e400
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
python3 -m unittest -v
```

```
Ran 244 tests in 0.012s

OK
```

| Module | Covers |
|--------|--------|
| `tests/test_parser.py` | every scalar and container rule, number grammar, escapes and surrogates, duplicate keys, trailing commas, EOF cases, line/column counting with LF/CRLF/CR and non-ASCII, the BOM, the depth cap, and the exact text of every error |
| `tests/test_numbers.py` | decomposition, equal spellings (`1`, `1.0`, `1e0`), scale ordering, digit comparison, huge exponents beyond 64 bits, zero spellings |
| `tests/test_path.py` | key/index grammar, every syntax error position, lookup through objects and arrays, every lookup error, and selected-value rendering in plain and `--json` modes |
| `tests/test_summary.py` | counts, root kind, depth, longest string and ties, code-point measurement, preview truncation, exact min/max and first-literal ties |
| `tests/test_report.py` | JSON quoting, compact JSON, exact summary text and JSON, dash/null fields, escaping |
| `tests/test_cli.py` | every flag and short form, `--path=`, `--`, stdin, files, BOM, invalid UTF-8, malformed JSON, path errors and their exit statuses |

## Concepts practised

- A recursive-descent parser where recursion *is* the tree: containers call the value parser.
- Exact number comparison without floats or big-integer libraries, using normalized digits and
  arbitrary-length decimal exponents.
- Unicode handling in three layers: UTF-8 decoding, code-point positions, and UTF-16 surrogate
  pairs inside JSON escapes.
- Turning grammar corners (duplicate keys, trailing commas, lone surrogates, BOM) into explicit,
  documented decisions with messages.
- Separating CLI, input, syntax and path failures by exit status.
- Deterministic rendering designed once and reproduced in three languages byte for byte.

## Compared with the other two versions

| | Python | Java | C |
|---|---|---|---|
| Tests | 244 `unittest` tests | 242 harness checks | 262 harness checks |
| Text model | `str` (code points) | `int[]` from `codePoints()` | `uint32_t[]` from a hand-written decoder |
| Node storage | frozen dataclasses | records implementing `JsonNode` | tagged `jr_node` with a union |
| String storage | `str` | `String` | owned UTF-8 bytes with an explicit length (keeps U+0000) |
| Number comparison | decimal strings | decimal strings | decimal strings |
| Report output | list of lines, joined | `StringBuilder` | `jr_buffer` |

The outputs are identical because the rules are. String storage is length-aware in all three,
so even `"\u0000"` decodes and prints the same way everywhere.
