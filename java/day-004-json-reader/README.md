# Day 004 — Strict JSON reader, path query and tree summary (Java)

A command-line reader for RFC 8259 JSON: it parses an object/array tree with a strict
recursive-descent parser, reports a deterministic summary of the tree — how many nodes of each
kind, the maximum depth, the longest string with a preview, and the smallest and largest
number — and can pull one value out with a `--path` query such as `user.name`,
`items[0].price` or `[2]`.

Numbers are kept as the literal text that was written rather than converted to a `double`, so
`0.1`, `1e400` and `12345678901234567890` survive unchanged and minimum/maximum are decided by
exact decimal comparison. Every error carries a `line N, column M` position counted in Unicode
code points. The Python and C versions implement the same specification and print
byte-identical output; that equality is checked with `diff` on ASCII, Korean, emoji, BOM,
CRLF, malformed input, path queries and CLI errors.

This is the Java implementation of Day 004.

## Features

- **Strict RFC 8259 parsing** over an `int[]` of Unicode code points: objects, arrays,
  strings, numbers (kept as literal text), `true`, `false`, `null`; whitespace is exactly
  space, tab, LF and CR.
- **The strict parts of the grammar**: no leading zeros, no `+1`, no `.5`, no `1.`, exponent
  needs digits, no trailing commas, no comments, nothing but whitespace after the root value.
- **Strings done properly**: all escapes, UTF-16 surrogate pairs combined into one code point,
  raw control characters rejected, lone surrogates rejected.
- **UTF-8 and BOM**: strict `CharsetDecoder` decoding with the byte offset of the first bad
  sequence; one leading U+FEFF is ignored.
- **Positional errors**: `line 1, column 8: trailing comma in an array is not allowed.` The
  line counts `\r\n`, bare `\r` or `\n`; the column counts code points.
- **`--path` queries**: `user.name`, `items[0].price`, `[2]`, `a[0][1]`, keys with spaces or
  Hangul; selected scalars print plainly and containers as compact JSON.
- **Deterministic summary**: counts of the six kinds, depth (root at 1), longest decoded
  string in code points with a 32-code-point preview, and exact min/max number literals.
- **A clean CLI**: file or standard input, `-p/--path`, `--json`, `--help`, exit statuses
  `0` / `2` / `3`.
- **242 harness checks** with no dependency beyond the JDK 17, and `javac -Xlint:all` warning
  free.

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
├── src/
│   ├── Main.java        entry point: UTF-8 streams, then Cli.run
│   ├── Cli.java         argument parsing, exit statuses, usage text
│   ├── SourceReader.java file or stdin, strict UTF-8 via CharsetDecoder
│   ├── JsonNode.java    the sealed-shaped model: ObjectNode, ArrayNode, StringNode, NumberNode, BooleanNode, NullNode
│   ├── JsonParser.java  the recursive-descent parser over int[] code points
│   ├── JsonException.java a JSON error with a line and column
│   ├── Numbers.java     exact comparison of number literals with decimal-string scales
│   ├── PathQuery.java   path grammar, segments, lookup
│   ├── TreeSummary.java tree statistics and the Summary record
│   ├── Report.java      summary text/JSON, compact JSON, selected-value rendering
│   └── JsonReaderTest.java  the 242-check harness
├── samples/sample.json  a mixed document used by the examples
├── Makefile
├── run.sh
└── README.md
```

`Main` is a few lines; `Cli` owns the command line and the exit statuses; everything else is a
pure function of its arguments. That is what lets the harness call
`Cli.run(args, out, err, in)` with a `ByteArrayOutputStream` and assert on the bytes a user
would see.

## Design notes

**Code points, not `char`s.** `text.codePoints().toArray()` turns the document into an `int[]`
once. From there the parser never has to think about surrogate pairs: advancing over one
element advances one character, and `column++` is the column a text editor shows. An emoji in a
key therefore moves the error column by one, not two, exactly like Python's `str` and C's
`uint32_t[]`.

**Records as a value tree.** `JsonNode` is an interface with one nested record per value type;
`ObjectNode` and `ArrayNode` copy their lists with `List.copyOf`, so a parsed document cannot
change after it is handed out. `NumberNode` holds the literal `String`, never a `double`.

**Numbers compare by decimal text, not `BigDecimal` conversion.** `Numbers.decompose` yields
sign, normalized digits (no leading or trailing zeros) and a *scale*: the position of the most
significant digit, built by adding the small offset `len(digits) - len(fraction) + trailing`
to the literal exponent using simple decimal-string addition. That keeps a 100-digit exponent
exact and avoids both `double` rounding and `NumberFormatException` limits. Two magnitudes
compare by scale, then by digits padded on the right with zeros. The same string arithmetic
is written in Python and C, so all three agree on every literal.

**Errors at a position.** The cursor fields `line` and `column` are advanced in exactly one
method (`advance`), which is the only place that knows `\r\n` is one line break. `fail(...)`
and `failAt(...)` build `line N, column M: ...` messages identically in every parser branch.

**Strict JSON is a set of decisions.** Duplicate keys, lone surrogates, a second BOM and
nesting past 256 are documented errors rather than silent behaviour. They keep `--path`
deterministic and every string representable as UTF-8.

**One renderer rulebook.** Summary labels are padded to 13 characters; kind counts are
indented two spaces and padded to 11; summary JSON has a fixed key order; `jsonQuote` escapes
by hand and keeps non-ASCII readable; compact JSON keeps member order and has no whitespace.
The harness asserts on the exact strings, which is how the Java output stays byte-identical
to the Python and C output.

**Exit statuses carry the kind of failure.** `0` success; `2` usage error (unknown option,
missing value, two files, invalid path syntax, printed with the help hint) and path lookup
failure (missing key, out of range, wrong kind, without the hint); `3` unreadable input,
invalid UTF-8 or JSON syntax. A malformed document is reported before any path lookup.

## Building and running

```bash
make                  # javac -encoding UTF-8 -Xlint:all -d out src/*.java
make run              # java -cp out Main samples/sample.json
make test             # java -cp out JsonReaderTest
make clean

./run.sh --path owner.name samples/sample.json
./run.sh --json samples/sample.json
```

Without `make`:

```bash
mkdir -p out && javac -encoding UTF-8 -d out src/*.java
java -cp out Main --path 'owner.languages[1]' samples/sample.json
java -cp out JsonReaderTest
```

```
$ java -cp out Main samples/sample.json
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

$ java -cp out Main --json samples/sample.json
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

$ java -cp out Main --path owner.name samples/sample.json
안성호

$ java -cp out Main --path 'owner.languages[1]' samples/sample.json
Java

$ java -cp out Main --path owner samples/sample.json
{"name":"안성호","handle":"@hoya06","languages":["Python","Java","C"]}

$ java -cp out Main --path metrics --json samples/sample.json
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
Path *lookup* errors do not.

## Tests

```bash
make test
```

```
java -cp out JsonReaderTest
242 checks passed.
```

| Group | Covers |
|-------|--------|
| Parser | every scalar and container rule, number grammar, escapes and surrogates, duplicate keys, trailing commas, EOF cases, line/column counting with LF/CRLF/CR and non-ASCII, the BOM, the depth cap, and the exact text of every error |
| Numbers | decomposition, equal spellings (`1`, `1.0`, `1e0`), scale ordering, digit comparison, huge exponents beyond 64 bits, zero spellings |
| Paths | key/index grammar, every syntax error position, lookup through objects and arrays, every lookup error, selected-value rendering in plain and `--json` modes |
| Summary | counts, root kind, depth, longest string and ties, code-point measurement, preview truncation, exact min/max and first-literal ties |
| Reports | JSON quoting, compact JSON, exact summary text and JSON, dash/null fields, escaping |
| CLI | every flag and short form, `--path=`, `--`, stdin, temporary files, BOM, invalid UTF-8, malformed JSON, path errors and exit statuses |

## Concepts practised

- A recursive-descent parser where recursion *is* the tree, over `int[]` code points.
- Records and pattern matching for a closed value model.
- Exact number comparison without `double` or `BigDecimal`, using decimal strings.
- Unicode in three layers: UTF-8 decoding, code-point positions, UTF-16 surrogate escapes.
- Explicit strictness rules with fixed messages and exit statuses.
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
