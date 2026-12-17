# Day 005 — Layered INI config parser and summary (C)

A command-line reader for INI configuration files: it parses one file — or a base file plus any
number of `--override` layers — into a configuration of sections and keys, reports a
deterministic summary of what those files ended up saying, and can print one value with a
`--get` query such as `server.port` or `logging.level`.

Values are typed by what they are written as: `8080` is an integer, `2.5` a decimal, `true` a
boolean, `"8080"` a string. Nothing is converted, so a number keeps the digits it was written
with and a huge integer is printed back exactly. Every error carries a `file: line N, column M`
position counted in Unicode code points. The Python and Java versions implement the same
specification and print byte-identical output; that equality is checked with `diff` over 154
cases — summaries, JSON, queries, every error message and the CLI.

This is the C implementation of Day 005.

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
  is a string, and the written bytes are kept in the `ic_value` either way.
- **Layers**: `--override FILE` may be repeated; a key a later file defines takes that file's
  value and keeps its first position, and the number of such replacements is reported.
- **Strictness**: a section or key defined twice in one file is an error, a key may hold no
  blank, `[`, `]` or `.`, and only blank characters may follow a closing quote.
- **UTF-8 and BOM**: a hand-written decoder that rejects overlong forms, surrogates and
  truncated sequences, reports the byte offset of the first bad byte, and drops one leading
  U+FEFF.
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
- **207 harness checks**, no dependency outside libc, no warnings under
  `-std=c11 -Wall -Wextra -Wpedantic`, and clean under UBSan.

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
├── iniconf.h            the public API, with the rules written down at the top
├── iniconf.c            decoding, buffers, values, the parser, merging, summary, queries, rendering
├── main.c               command-line front end and all console I/O
├── test_iniconf.c       the dependency-free test harness
├── samples/
│   ├── sample.ini       an application configuration
│   └── sample.local.ini one override layer for it
├── Makefile
└── README.md
```

The header is the contract: every function says what it owns, what it borrows, and which status
it can return. `iniconf.c` never prints; `main.c` never parses.

## Design notes

**Code points for parsing, bytes for storing.** The decoder turns the file into a `uint32_t[]`,
so a column is an index and no position has to be computed from UTF-8 byte offsets. Keys, section
names and values are stored as UTF-8 bytes with an explicit length (`ic_text`), because a value
may hold U+0000 from an escape and because the reports print bytes anyway. `ic_utf8_length`
recovers the code-point count where a length must be reported.

**One file at a time, merged into one configuration.** `ic_config_read` parses one decoded file
and merges it directly into `ic_config`, which keeps the code short and the memory ownership
simple. To keep the "twice in one file" rule honest, it remembers the section names the file has
declared and the (section, key) pairs it has written: a key that exists but was not written by
this file is an override, a key this file wrote twice is an error.

**Everything is owned or borrowed, never both.** A section owns its name and its keys; a key
owns its name and its value; a value owns its bytes. Creating a section that no key ever lands in
is avoided on purpose — a header only says where the following keys go — so the report never
shows an empty section. `ic_summary` owns its copies of the longest key and value so it survives
independently of the configuration it describes.

**Growable arrays, three of them.** `grow()` doubles a capacity and is used for buffers,
code-point lists and the configuration's arrays; every append is checked, so an allocation
failure becomes `IC_ERR_NO_MEMORY` instead of a crash. String building goes through `ic_buffer`,
which always keeps a NUL after its length so it can be printed and compared as text while still
carrying embedded NUL bytes.

**Two kinds of failure, three exit statuses.** `IC_ERR_QUERY_SYNTAX` and a usage problem exit 2
and get the `Try 'iniconf --help'` hint; `IC_ERR_INVALID_UTF8` and `IC_ERR_INI` exit 3 and their
message begins with the file name. `IC_ERR_QUERY_LOOKUP` is a well-formed query that matches
nothing: exit 2, no hint, because the command line was fine.

## Building and running

```bash
cd c/day-005-ini-config-parser
make                                        # builds ./iniconf
make test                                   # builds and runs ./test_iniconf
make run                                    # summarizes samples/sample.ini
./iniconf -o samples/sample.local.ini samples/sample.ini
./iniconf -g server.port samples/sample.ini
./iniconf --json samples/sample.ini
cat settings.ini | ./iniconf -
make clean                                  # removes the binaries
```

Without `make`:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o iniconf main.c iniconf.c
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o test_iniconf test_iniconf.c iniconf.c
./test_iniconf
```

## Example output

```
$ ./iniconf samples/sample.ini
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

$ ./iniconf -g server.welcomeMessage samples/sample.ini
안녕하세요, 반갑습니다

$ ./iniconf -g database.port --json samples/sample.ini
5432

$ ./iniconf --json samples/sample.ini
{
  "sources": ["samples/sample.ini"],
  "sectionCount": 3,
  ...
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
./test_iniconf
207 checks passed.
```

| Group | Covers |
|-------|--------|
| Decoding | ASCII, two-, three- and four-byte sequences, one BOM dropped, a second kept, lone continuations, truncated and overlong sequences, surrogates, the reported byte offset, encoding back |
| Buffers and quoting | growth, NUL after the length, embedded NUL bytes, JSON escaping of quotes, backslashes and control characters |
| Values | integer and decimal literals, leading zeros, signs, exponents, booleans, strings that look like numbers, and that the written text survives |
| Grammar | pairs, blanks, empty values, comments, indented headers, header names with dots or Hangul, empty sections, duplicate keys and sections, quoting and escapes |
| Errors | every rule of the grammar with its exact message and position, including code points and CRLF |
| Merging | two layers, the override count, the later value winning, the key keeping its place, the sources list |
| Queries | grammar, the longest-section split, global addressing, every lookup error and its message |
| Summary and reports | counts by type, longest key and value with ties and code points, the exact text and JSON bytes, value rendering |

## Concepts practised

- A hand-written UTF-8 decoder and encoder around a code-point array, with the offset of the
  first bad byte reported the same way the other two versions report it.
- Length-aware strings: a value may contain U+0000 and still prints correctly.
- Ownership written down in a header: who frees what, what is borrowed, what is moved.
- A merge that keeps two rules apart — a duplicate inside one file, an override across files.
- Growable arrays with a single `grow()` that reports allocation failure instead of crashing.
- Byte-deterministic output under `-Wall -Wextra -Wpedantic`, verified with UBSan.

## Compared with the other two versions

| | Python | Java | C |
|---|---|---|---|
| Tests | 246 `unittest` tests | 227 harness checks | 207 harness checks |
| Text model | `str` (code points) | `String` (UTF-16), columns via `codePointCount` | `uint32_t[]` from a hand-written decoder |
| Parsed file | `Document` of frozen assignments | `record Document` of records | merged straight into the configuration |
| Value storage | frozen dataclass with `str` | final class with `enum Kind` | tagged struct with owned UTF-8 bytes and a length |
| Override bookkeeping | a per-document key set | a `Set<String>` of section + key | a list of (section, key) references |
| Report output | list of lines, joined | `StringBuilder` | `ic_buffer` |

The outputs are identical because the rules are.
