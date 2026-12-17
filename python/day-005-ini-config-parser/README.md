# Day 005 — Layered INI config parser and summary (Python)

A command-line reader for INI configuration files: it parses one file — or a base file plus any
number of `--override` layers — into a configuration of sections and keys, reports a
deterministic summary of what those files ended up saying, and can print one value with a
`--get` query such as `server.port` or `logging.level`.

Values are typed by what they are written as: `8080` is an integer, `2.5` a decimal, `true` a
boolean, `"8080"` a string. Nothing is converted, so a number keeps the digits it was written
with and a huge integer is printed back exactly. Every error carries a `file: line N, column M`
position counted in Unicode code points. The Java and C versions implement the same
specification and print byte-identical output; that equality is checked with `diff` over 154
cases — summaries, JSON, queries, every error message and the CLI.

This is the Python implementation of Day 005.

## Features

- **Sections and keys**: `[section]` headers, `key = value` pairs, and keys before the first
  header living in the global section.
- **Comments where they cannot be confused with data**: a line whose first non-blank character
  is `#` or `;` is ignored; a `#` or `;` inside a value is part of that value.
- **Quoted values done properly**: `"..."` with backslash escapes (`\\ \" \' \n \r \t \0` and
  `\uXXXX`, surrogate pairs combined into one code point) and `'...'` taken literally, which is
  where a Windows path belongs. A quoted value is always a string.
- **Type inference on bare values**: `true`/`false`, `[+-]?` integer with no leading zeros, and
  `[+-]?` decimal with digits on both sides of the point. Everything else — including `007`,
  `8kb` and `1e3` — is a string.
- **Layers**: `--override FILE` may be repeated; a key a later file defines takes that file's
  value and keeps its first position, and the number of such replacements is reported.
- **Strictness**: a section or key defined twice in one file is an error, a key may hold no
  blank, `[`, `]` or `.`, and only blank characters may follow a closing quote.
- **UTF-8 and BOM**: strict decoding with the byte offset of the first bad sequence; one leading
  U+FEFF is ignored.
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
- **246 `unittest` tests** across seven modules.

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
written text** (so the report can print it back exactly and `1.500` stays `1.500`), **a key may
not contain `.`** (so a query has one way to be read), and **only whole-line comments** are
recognised (so a `#` in a value, a URL fragment or a colour literal survives).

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

Report order is the order keys were first written: a key overridden by a later file keeps its
place, and a section keeps the place where it first appeared.

## Project layout

```
day-005-ini-config-parser/
├── iniconf/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m iniconf
│   ├── errors.py       UsageError / QuerySyntaxError / QueryLookupError / IniError + "file: line N, column M"
│   ├── values.py       the four kinds and lexical type inference
│   ├── parser.py       the line grammar: one file into a Document of assignments
│   ├── config.py       layers, sections, keys and the override count
│   ├── query.py        the --get grammar, the longest-section split and the lookup
│   ├── summary.py      the deterministic summary value and the preview
│   ├── report.py       summary text/JSON and the selected-value rendering
│   ├── reader.py       reading bytes, strict UTF-8 decoding, one BOM dropped
│   └── cli.py          argument parsing, exit statuses, messages
├── samples/
│   ├── sample.ini      an application configuration
│   └── sample.local.ini one override layer for it
├── tests/              test_values, test_parser, test_config, test_query, test_summary,
│                       test_report, test_cli
└── README.md
```

The split follows the questions a reader asks: *what is a value* (`values`), *what is the line
grammar* (`parser`), *what does layering do* (`config`), *what does a query select* (`query`),
*what do the files add up to* (`summary`), *how is it printed* (`report`), *where does the text
come from* (`reader`), *how is it called* (`cli`).

## Design notes

**Parse one file, merge the documents.** `parse_document` knows nothing about layers: it turns
one decoded file into a `Document` of `Assignment`s in file order and rejects a section or key
the file itself defines twice. `merge` then walks the documents in order, creating a section the
first time a key lands in it and counting every replacement as an override. Splitting the two
means "what one file may say" and "which file wins" are separate questions, each with its own
tests.

**The parser works on lines, not characters.** Each line is split at its terminator, so a
position is just an index into the line, and a column is that index plus one. Everything about
the grammar is then a handful of scans over one string, which is why the three versions agree on
positions by construction.

**Keys are typed, values are not.** Type inference is a set of small predicates over the written
text: `true`/`false`, an integer literal, a decimal literal, otherwise a string. There is no
`int()` or `float()` anywhere, so `123456789012345678901234567890` prints back as written and
`1.500` keeps its trailing zeros — the same decision Day 004 made for JSON numbers, and the
reason the summary can compare and print lengths without rounding anything.

**Queries resolve against the sections present.** A dotted query is ambiguous on its own
(`db.local.host` could be `[db]` `local.host` or `[db.local]` `host`), so the section part is the
longest prefix that actually names a section: the configuration decides, not a fixed rule. That
is also why a key may not contain `.` — with dots out of keys, every query has at most one
reading.

**Two kinds of failure, three exit statuses.** A broken command line or query exits 2 and gets a
`Try 'iniconf --help'` hint when the query grammar is at fault; a file that cannot be read, is
not UTF-8 or breaks the grammar exits 3 and the message begins with the file name. A well-formed
query that matches nothing also exits 2, but without the hint, because the command line was
fine — the configuration just does not answer it.

## Commands

```bash
cd python/day-005-ini-config-parser
python3 -m iniconf samples/sample.ini                       # summary
python3 -m iniconf -o samples/sample.local.ini samples/sample.ini
python3 -m iniconf --json samples/sample.ini                # summary as JSON
python3 -m iniconf -g server.port samples/sample.ini        # one value
python3 -m iniconf -g database.port --json samples/sample.ini
cat settings.ini | python3 -m iniconf -                     # standard input
python3 -m unittest -v                                      # tests
```

## Example output

```
$ python3 -m iniconf samples/sample.ini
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

$ python3 -m iniconf -o samples/sample.local.ini samples/sample.ini | sed -n '11p'
overrides        4

$ python3 -m iniconf -g server.welcomeMessage samples/sample.ini
안녕하세요, 반갑습니다

$ python3 -m iniconf -g database.port --json samples/sample.ini
5432

$ python3 -m iniconf --json samples/sample.ini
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

$ python3 -m iniconf broken.ini
Error: broken.ini: line 3, column 5: duplicate key "port" in section "server".

$ python3 -m iniconf -g server.nope samples/sample.ini
Error: query 'server.nope': section "server" has no key "nope".
```

## Tests

246 `unittest` tests: type inference and the literal grammars, line splitting, every rule of the
line grammar with its exact message and position, quoting and escapes, layering and overrides,
the query grammar and its longest-prefix split, the summary numbers and previews, the exact bytes
of the text and JSON reports, and the CLI with temporary files and standard input.

```
$ python3 -m unittest
Ran 246 tests in 0.012s
OK
```
