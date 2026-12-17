# Day 005 — Layered INI config parser and summary (Java)

A command-line reader for INI configuration files: it parses one file — or a base file plus any
number of `--override` layers — into a configuration of sections and keys, reports a
deterministic summary of what those files ended up saying, and can print one value with a
`--get` query such as `server.port` or `logging.level`.

Values are typed by what they are written as: `8080` is an integer, `2.5` a decimal, `true` a
boolean, `"8080"` a string. Nothing is converted, so a number keeps the digits it was written
with and a huge integer is printed back exactly. Every error carries a `file: line N, column M`
position counted in Unicode code points. The Python and C versions implement the same
specification and print byte-identical output; that equality is checked with `diff` over 154
cases — summaries, JSON, queries, every error message and the CLI.

This is the Java implementation of Day 005.

## Features

- **Sections and keys**: `[section]` headers, `key = value` pairs, and keys before the first
  header living in the global section.
- **Comments where they cannot be confused with data**: a line whose first non-blank character
  is `#` or `;` is ignored; a `#` or `;` inside a value is part of that value.
- **Quoted values done properly**: `"..."` with backslash escapes (`\\ \" \' \n \r \t \0` and
  `\uXXXX`, surrogate pairs combined into one code point) and `'...'` taken literally. A quoted
  value is always a string.
- **Type inference on bare values**: `true`/`false`, `[+-]?` integer with no leading zeros, and
  `[+-]?` decimal with digits on both sides of the point. Everything else — `007`, `8kb`, `1e3` —
  is a string, and the written text is kept in the `Value` either way.
- **Layers**: `--override FILE` may be repeated; a key a later file defines takes that file's
  value and keeps its first position, and the number of such replacements is reported.
- **Strictness**: a section or key defined twice in one file is an error, a key may hold no
  blank, `[`, `]` or `.`, and only blank characters may follow a closing quote.
- **UTF-8 and BOM**: a `CharsetDecoder` in REPORT mode with the byte offset of the first bad
  sequence; one leading U+FEFF is dropped.
- **Positional errors**: `config.ini: line 3, column 5: duplicate key "port" in section "s".`
  The line counts `\r\n`, bare `\r` or `\n`; the column counts code points.
- **`--get` queries**: `key` for the global section, `section.key` otherwise, and because a
  section name may contain dots the section part is the longest prefix that names a section the
  configuration has.
- **Deterministic summary**: layers, section and key counts (global and named), counts by type,
  overrides, the longest key path and the longest value in code points with a 32-code-point
  preview, and one line of key counts per section.
- **A clean CLI**: file or standard input, repeatable `-o/--override`, `-g/--get`, `--json`,
  `--help`, and unified exit statuses `0` / `2` / `3`.
- **227 harness checks** with no dependency outside the JDK.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. Lines end at `\r\n`, bare `\r` or `\n`. |
| **Blank line** | A line with nothing but spaces and tabs is ignored. |
| **Comment** | A line whose first non-blank character is `#` or `;` is ignored. A comment is never stripped from the end of another line, so `note = #1 rule` sets `note` to `#1 rule`. |
| **Section** | `[` name `]` alone on a line, with blanks allowed before `[` and after `]`. The name is trimmed of blanks, may not be empty and may hold blanks inside. A name defined twice in one file is an error. |
| **Key** | Everything before the first `=` on the line, trimmed of trailing blanks. It may not be empty and may hold no space, tab, `[`, `]` or `.`, and no control character. |
| **Value: bare** | The text after `=`, trimmed of blanks, with no control character except a tab. Typed as a boolean, integer, decimal or string. |
| **Value: double quoted** | `"` … `"` with escapes `\\`, `\"`, `\'`, `\n`, `\r`, `\t`, `\0` and `\uXXXX`. Raw control characters are errors, a high surrogate must be followed by a low one, and only blanks may follow the closing quote. |
| **Value: single quoted** | `'` … `'` with no escapes at all; only blanks may follow the closing quote. |
| **Boolean** | `true` or `false`, exactly, in lower case and unquoted. |
| **Integer** | `-?` or `+?` then `0` or `[1-9][0-9]*`. Leading zeros make it a string; the text is kept as written, however long. |
| **Decimal** | `-?` or `+?` then `0` or `[1-9][0-9]*`, then `.`, then at least one digit. `1e3`, `.5` and `1.` are strings. |
| **Duplicate key** | The same key twice in the same section of one file is an error. The same key in a later file overrides the value. |
| **Global section** | Keys before the first header. It has the empty name, is reported first when it holds a key, and is addressed by a bare query such as `--get name` or `--get .name`. |
| **Position** | `file: line N, column M`, both from 1. `\r\n`, bare `\r` and `\n` each end one line; the column counts Unicode code points from the start of the line. |
| **Query** | `key` or `section.key`. The section part is the longest leading part of the query that names a defined section, so `db.local.host` finds `[db.local]` + `host`; a query may not be empty, contain `..` or end with `.`. |

Three rules are deliberately strict, and each makes a report unambiguous: **a value keeps its
written text**, **a key may not contain `.`** (so a query has one way to be read), and **only
whole-line comments** are recognised (so a `#` in a value survives).

### Summary fields

| Field | Rule |
|-------|------|
| **sources** | The files layered, in the order they were read; `<stdin>` for standard input. |
| **sections / keys** | Named sections (the global section is not counted as one) and every key, global included. |
| **global / section** | The same key count split into the global section and the named ones. |
| **integers / decimals / booleans / strings** | How many keys of each type the merged configuration holds. |
| **overrides** | How many assignments replaced a value an earlier file had set. A duplicate inside one file is an error, so this only ever counts cross-file replacements. |
| **longestKey** | The longest full key path (`section.key`, or `key` for the global section) in code points; the first one in report order wins a tie. `length` is the full length, the quoted text is the first 32 code points plus `…` when cut. |
| **longestValue** | The longest value text in code points, measured on the value as written (a string decoded). `null` in JSON when there is no key. |
| **sections (report lines)** | One line per section in report order — the global section first, then the order the named sections first appeared — with its key count, and `1 key` rather than `1 keys`. |

## Project layout

```
day-005-ini-config-parser/
├── src/
│   ├── Main.java           entry point; UTF-8 streams, delegates to Cli
│   ├── Cli.java            hand-written argument parser, exit statuses, usage text
│   ├── SourceReader.java   reading bytes, strict UTF-8 decoding, one BOM dropped
│   ├── Value.java          the four kinds and lexical type inference
│   ├── IniException.java   "file: line N, column M" errors
│   ├── IniParser.java      the line grammar: one file into a Document of assignments
│   ├── Config.java         layers, sections, keys and the override count
│   ├── Query.java          the --get grammar, the longest-section split and the lookup
│   ├── Summary.java        the deterministic summary value and the preview
│   ├── Report.java         summary text/JSON and the selected-value rendering
│   └── IniConfigTest.java  the dependency-free test harness
├── samples/
│   ├── sample.ini          an application configuration
│   └── sample.local.ini    one override layer for it
├── Makefile
├── run.sh
└── README.md
```

## Design notes

**Records for the data, one class per question.** `IniParser.Assignment` and
`IniParser.Document` are records: a parsed file is a list of immutable assignments, so merging
cannot change what the parser saw. `Config.Section` and `Config.Key` are small mutable objects
because merging *is* mutation — a later layer replaces a value in place, which is what keeps an
overridden key in its original position.

**Columns are counted, not indexed.** The parser scans a line as a `String` (UTF-16), but a
reported column must count code points, so `LineParser.fail` converts an index with
`line.codePointCount(0, index) + 1`. Doing it only when an error is built keeps the hot path a
plain character loop and keeps the position identical to the Python and C versions, which count
code points natively.

**Type inference without parsing.** `Value.infer` is three predicates over the written text and
never calls `Integer.parseInt` or `Double.parseDouble`: a number that would overflow a `long` or
lose digits in a `double` is still a number, and it is printed back exactly as written. The
`Kind` enum carries its report label, so the report, the JSON and the type counts all agree.

**Queries resolve against the sections present.** A dotted query is ambiguous on its own
(`db.local.host` could be `[db]` `local.host` or `[db.local]` `host`), so `Query.split` looks for
the longest prefix that names a section that exists: the configuration decides, not a fixed
rule. That is also why a key may not contain `.`.

**Two kinds of failure, three exit statuses.** `Cli.UsageException` covers a broken command line
and a query that does not follow the grammar (exit 2, with the `Try 'iniconf --help'` hint);
`SourceReader.InputException` and `IniException` cover a file that cannot be read, is not UTF-8
or breaks the grammar (exit 3, message starting with the file name). `Query.LookupException` is
a well-formed query that matches nothing: exit 2, no hint, because the command line was fine.

## Building and running

```bash
cd java/day-005-ini-config-parser
make build                                  # javac -encoding UTF-8 -Xlint:all -d out src/*.java
make run                                    # summarizes samples/sample.ini
make test                                   # runs IniConfigTest
java -cp out Main -o samples/sample.local.ini samples/sample.ini
java -cp out Main -g server.port samples/sample.ini
java -cp out Main --json samples/sample.ini
cat settings.ini | java -cp out Main -
```

Without `make`:

```bash
mkdir -p out && javac -encoding UTF-8 -d out src/*.java
java -cp out Main samples/sample.ini
java -cp out IniConfigTest
```

## Example output

```
$ java -cp out Main samples/sample.ini
source           samples/sample.ini
sections         3
keys             20
  global         3
  section        17
integers         6
decimals         2
booleans         2
strings          10
overrides        0
longestKey       26  "database.connectionTimeout"
longestValue     31  "/var/log/daily-projects/app.log"
section          (global) 3 keys
section          [server] 7 keys
section          [database] 6 keys
section          [logging] 4 keys

$ java -cp out Main -g server.welcomeMessage samples/sample.ini
안녕하세요, 반갑습니다

$ java -cp out Main -g database.port --json samples/sample.ini
5432

$ java -cp out Main --json samples/sample.ini
{
  "sources": ["samples/sample.ini"],
  "sectionCount": 3,
  "keyCount": 20,
  "globalKeyCount": 3,
  "sectionKeyCount": 17,
  "typeCounts": {"integer": 6, "decimal": 2, "boolean": 2, "string": 10},
  "overrides": 0,
  "longestKey": {"path": "database.connectionTimeout", "length": 26},
  "longestValue": {"text": "/var/log/daily-projects/app.log", "length": 31},
  "sections": [
    {"name": null, "keys": 3},
    {"name": "server", "keys": 7},
    {"name": "database", "keys": 6},
    {"name": "logging", "keys": 4}
  ]
}
```

## Errors and exit status

| Situation | Message | Exit |
|-----------|---------|------|
| Missing `=` | `Error: config.ini: line 1, column 1: a key/value line needs an '='.` | 3 |
| Empty key | `Error: config.ini: line 1, column 2: missing key before '='.` | 3 |
| Blank inside a key | `Error: config.ini: line 1, column 2: whitespace is not allowed inside a key.` | 3 |
| Dot in a key | `Error: config.ini: line 1, column 2: a key must not contain '.'.` | 3 |
| Duplicate key | `Error: config.ini: line 3, column 1: duplicate key "port" in section "s".` | 3 |
| Duplicate section | `Error: config.ini: line 3, column 1: section "server" is already defined.` | 3 |
| Unterminated quote | `Error: config.ini: line 1, column 5: unterminated string.` | 3 |
| Text after a quote | `Error: config.ini: line 1, column 9: unexpected text after a closing quote.` | 3 |
| Unknown escape | `Error: config.ini: line 1, column 7: unknown escape '\q'.` | 3 |
| Lone surrogate | `Error: config.ini: line 1, column 6: a low surrogate escape must follow a high surrogate escape.` | 3 |
| Raw control character | `Error: config.ini: line 1, column 7: invalid control character U+0009 inside a string.` | 3 |
| Missing file | `Error: cannot read 'settings.ini': No such file or directory` | 3 |
| Mis-encoded file | `Error: 'settings.ini' is not valid UTF-8 (byte offset 12).` | 3 |
| Unknown option | `Error: unknown option '--nope'.` | 2 |
| Invalid query | `Error: invalid query 'a..b': a section or key name is missing between two dots.` | 2 |
| Missing key | `Error: query 'server.nope': section "server" has no key "nope".` | 2 |
| Missing section | `Error: query 'nope.key': no section named "nope".` | 2 |

Usage errors and query *syntax* errors also print `Try 'iniconf --help' for more information.`
Query *lookup* errors do not.

## Tests

```bash
make test
```

```
java -cp out IniConfigTest
227 checks passed.
```

| Group | Covers |
|-------|--------|
| Values | integer and decimal literals, leading zeros, signs, exponents, booleans, the strings that look like numbers, and that the written text survives |
| Lines | `\n`, `\r\n`, bare `\r`, mixed terminators, trailing terminators, empty text |
| Pairs and sections | trimming, empty values, type inference in one file, quotes in values, comments, indented headers, header names with dots or Hangul, empty sections, the global section |
| Errors | every rule of the grammar with its exact message and position, including code points, CRLF and a second file name |
| Quoting | double-quoted escapes, surrogate pairs, literal single quotes, trailing text, unterminated strings, bad escapes, raw control characters |
| Merging | override counting, position stability, a later section and later global keys, type changes between layers |
| Queries | grammar, the longest-section split, global addressing, every lookup error and its message |
| Summary and reports | counts by type, longest key and value with ties and code points, preview truncation, the exact text and JSON bytes, value rendering |
| CLI | every flag and short form, `--get=`, `--override=`, `--`, stdin, BOM, invalid UTF-8, temporary files, and every exit status |

## Concepts practised

- A line-oriented parser where the position of an error is a conversion, not a second counter.
- Records for a parsed document and small mutable objects for the merged view.
- Lexical typing: predicates instead of `parseInt`/`parseDouble`, so nothing is rounded.
- Layering as a merge over ordered documents, with an explicit override count.
- Query resolution that consults the data instead of pinning one split rule.
- Byte-deterministic rendering shared with two other languages, including `-Xlint:all` clean
  compilation.

## Compared with the other two versions

| | Python | Java | C |
|---|---|---|---|
| Tests | 246 `unittest` tests | 227 harness checks | 207 harness checks |
| Text model | `str` (code points) | `String` (UTF-16), columns via `codePointCount` | `uint32_t[]` from a hand-written decoder |
| Parsed file | `Document` of frozen assignments | `record Document` of records | merged straight into the configuration |
| Value storage | frozen dataclass with `str` | final class with `enum Kind` | tagged struct with owned UTF-8 bytes and a length |
| Override bookkeeping | a per-document key set | a `Set<String>` of section + key | a list of (section, key) pairs written by the file |
| Report output | list of lines, joined | `StringBuilder` | `ic_buffer` |

The outputs are identical because the rules are.
