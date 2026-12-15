# Day 003 — CSV parser and column aggregator (Python)

A command-line profiler for CSV: it parses an RFC 4180 document — quoted fields, escaped
quotes, embedded commas and line breaks — and reports one line per column with its type, how
many values it has, how many are empty, how many are distinct, and, with `--stats`, its
minimum, maximum, sum and mean. Every number is computed exactly, so the Java and C versions
print identical reports; that equality is checked with `diff` on ASCII, Korean, CRLF and
quoted-multiline input.

This is the Python implementation of Day 003.

## Features

- **RFC 4180 parsing**: quoted fields, `""` for a literal quote, delimiters and line breaks
  inside quotes, `\n`, `\r\n` or bare `\r` as the record terminator.
- **Strict where it matters**: a quote inside an unquoted field is an error, not a literal;
  after a closing quote only a delimiter, a terminator or the end of the file may follow.
- **Errors with a position**: `line 2, column 6: unexpected character after closing quote.`
  The line counts record terminators, the column counts Unicode code points.
- **Type inference per column**: `integer`, `decimal`, `text`, or `empty`, decided from all of
  the column's non-empty values at once.
- **Exact aggregation**: values are held as scaled integers, so `0.1 + 0.2` is `0.3`, and a
  sum that would not fit in 64 bits is an error naming the column rather than a wrong number.
- **A clean CLI**: file or standard input, `--delimiter`, `--stats`, `--json`, and the same
  three exit statuses as every other day.
- **209 unit tests** across five modules, covering the grammar, the numbers, the inference,
  both renderers and every flag.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Record** | Ends at `\r\n`, at a bare `\r`, or at `\n`. The last record may end at the end of the document instead. A final terminator opens no extra record; a blank line in the middle is a record with one empty field. |
| **Field** | Unquoted (no quote, no delimiter, no terminator) or quoted. In quotes, `""` is one literal quote, and a delimiter, a terminator or a quote are ordinary characters. |
| **After a quote** | Only a delimiter, a record terminator or the end of the document. Any other character is an error at its own position. |
| **Header** | The first record. Every name must be non-empty and unique; `id` twice is an error that names both columns. |
| **Width** | Every other record must have exactly as many fields as the header. |
| **Empty value** | A field of zero length, quoted (`""`) or not. Emptiness is content, not spelling. |
| **Integer** | `[+-]?` and one or more ASCII digits, with a magnitude of at most 10^12. No spaces, no `1,000`, no `١٢٣`, no `1e3`. |
| **Decimal** | `12`, `-3.5`, `+0.125` or `.5`, with at most six fraction digits and a magnitude of at most 10^12. `1.` and `1e3` are rejected. |
| **Column type** | `integer` when every non-empty value is an integer, `decimal` when every one is a number but not all are integers, `text` when at least one is neither, `empty` when there are no values. |
| **Distinct** | Numbers by value (`1`, `01` and `+1` are one integer; `1.0` and `1` are one decimal); text by exact content. |
| **Mean** | `sum / count`, printed with two decimals, rounded half away from zero. |

Two deviations from RFC 4180 are deliberate and are the reason the errors exist: RFC fields
that contain a quote *should* be quoted, and a reader that guesses at `x"y` silently loses
data. The other is the byte-order mark: a single leading U+FEFF is dropped, because Excel
writes one and a column called `\ufeffid` is a column nobody can name.

## Project layout

```
day-003-csv-parser-aggregator/
├── csvagg/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m csvagg
│   ├── errors.py       UsageError / CsvError and the "line N, column M" builder
│   ├── parser.py       the RFC 4180 state machine, Table, header rules
│   ├── numbers.py      scaled-integer parsing, formatting, rounding, means
│   ├── profile.py      type inference and the aggregates
│   ├── report.py       the text and JSON renderers
│   ├── reader.py       reading bytes, strict UTF-8 decoding
│   └── cli.py          argument parsing, delimiter names, exit statuses
├── samples/sample.csv  quotes, escaped quotes, an embedded line break
├── samples/stores.csv  semicolons and Korean column names
├── tests/              test_parser, test_numbers, test_profile, test_report, test_cli
└── README.md
```

The split follows the questions a reader asks: *what is a record* (`parser`), *what is a
number* (`numbers`), *what does the column hold* (`profile`), *what does it say* (`report`),
*where does the text come from* (`reader`), *how is it called* (`cli`). `parser.py` is the
only place that knows the grammar; everything after it works on a `Table` of strings.

## Design notes

**The parser is an explicit state machine, not `csv.reader`.** The standard library module is
fast and battle-tested, but it decides for itself how to treat a stray quote, its error
messages carry no position, and its line numbers depend on how the file was opened. The day's
point is a *specification* — one grammar, three languages, one set of messages — so the states
are written out: `parse_record`, `parse_field`, `parse_quoted_field`, `parse_unquoted_field`,
with `_take_unit` owning the only place where a `\r\n` becomes one line break.

**Positions are counted in code points.** `line` counts terminators, `column` counts code
points from the start of the line, so a Korean field reports the column a text editor shows.
Because the C version works on a `uint32_t[]` and the Java version on an `int[]`, all three
count the same thing.

**Numbers are scaled integers, not floats.** A decimal is stored as `value × 10⁶` in an
`int64`; six fraction digits are enough for prices, rates and measurements, and the
arithmetic is then exact and identical everywhere. `sum` is a checked add: a column whose sum
would leave 64 bits is reported as `column 'amount': the sum does not fit in a 64-bit
integer.` rather than wrapping around.

**The mean is computed by integer division with a remainder.** `whole = total // count`,
`remainder = total - whole * count`, then the hundredths are
`whole * 100 + round(remainder * 100 / count)` with halves rounded away from zero. No float,
no `round()`, no platform-dependent tie-breaking. Python floors `//`, so the module defines
`truncating_quotient` to match C and Java, where `-7 / 2` is `-3`.

**Inference is all-or-nothing.** A column of 199 numbers and one `n/a` is `text`. The
alternative — calling it numeric and skipping the odd cell — hides a data problem behind a
mean that quietly ignores a row.

**Deterministic reports.** Column widths are measured in code points, numbers are padded on
the left, the JSON key order is fixed, `json_string` escapes control characters by hand (so
`json.dumps` cannot choose its own spacing), and non-ASCII text stays readable.

## Running

```bash
python3 -m csvagg samples/sample.csv
python3 -m csvagg --stats samples/sample.csv
python3 -m csvagg -d ';' --stats samples/stores.csv
python3 -m csvagg --json --stats samples/sample.csv
cat export.csv | python3 -m csvagg --delimiter tab --stats
python3 -m csvagg --help
```

```
$ python3 -m csvagg samples/sample.csv
input      samples/sample.csv
delimiter  ,
rows       8
columns    5

column  type     count  empty  distinct
id      integer      8      0         8
name    text         8      0         8
score   decimal      7      1         7
city    text         7      1         3
note    text         3      5         3
```

`--stats` adds the four numeric columns; `-` marks what has no number to show:

```
$ python3 -m csvagg --stats samples/sample.csv
input      samples/sample.csv
delimiter  ,
rows       8
columns    5

column  type     count  empty  distinct  min  max     sum   mean
id      integer      8      0         8    1    8      36   4.50
name    text         8      0         8    -    -       -      -
score   decimal      7      1         7   67   95  576.75  82.39
city    text         7      1         3    -    -       -      -
note    text         3      5         3    -    -       -      -
```

A semicolon-separated file with Korean column names: the widths are code points, so the
columns line up in a monospace terminal only if it draws Hangul two cells wide — the bytes
are what the other two versions reproduce.

```
$ python3 -m csvagg -d ';' --stats samples/stores.csv
input      samples/stores.csv
delimiter  ;
rows       4
columns    4

column  type     count  empty  distinct  min      max     sum     mean
지점      text         4      0         2    -        -       -        -
분기      text         4      0         2    -        -       -        -
매출      decimal      4      0         4  980  1310.25  4515.5  1128.88
방문객     integer      4      0         4   84      141     453   113.25
```

`--json` prints the same numbers with a fixed key order and one object per line:

```
$ python3 -m csvagg --json --stats samples/sample.csv
{
  "input": "samples/sample.csv",
  "delimiter": ",",
  "rows": 8,
  "columns": 5,
  "stats": true,
  "columnProfiles": [
    {"name": "id", "type": "integer", "count": 8, "empty": 0, "distinct": 8, "min": 1, "max": 8, "sum": 36, "mean": 4.50},
    {"name": "name", "type": "text", "count": 8, "empty": 0, "distinct": 8},
    …
```

A column of numbers that is not all integers becomes `decimal`, and the sum of `0.1` and `0.2`
is exactly `0.3`:

```
$ printf 'n\n1\n2.5\n' | python3 -m csvagg --stats
input      <stdin>
delimiter  ,
rows       2
columns    1

column  type     count  empty  distinct  min  max  sum  mean
n       decimal      2      0         2    1  2.5  3.5  1.75
```

## Errors and exit status

| Situation | Message | Exit |
|-----------|---------|------|
| Empty input | `Error: input is empty: no header row.` | 3 |
| Quote in an unquoted field | `Error: line 2, column 4: quote in unquoted field.` | 3 |
| Text after a closing quote | `Error: line 2, column 6: unexpected character after closing quote.` | 3 |
| End of file inside quotes | `Error: line 2, column 3: unterminated quoted field.` | 3 |
| Record of the wrong width | `Error: line 4: this record has 4 fields, but the header has 3.` | 3 |
| Empty column name | `Error: empty column name in header (column 2).` | 3 |
| Duplicate column name | `Error: duplicate column name 'id' (columns 1 and 3).` | 3 |
| Sum too large | `Error: column 'amount': the sum does not fit in a 64-bit integer.` | 3 |
| Missing file | `Error: cannot read 'notes.csv': No such file or directory` | 3 |
| Mis-encoded file | `Error: 'notes.csv' is not valid UTF-8 (byte offset 12).` | 3 |
| Unknown option | `Error: unknown option '--nope'.` | 2 |
| Delimiter of two characters | `Error: delimiter must be exactly one character, got 'ab'.` | 2 |
| Two input files | `Error: expected at most one input file, got 2.` | 2 |

Usage errors also print `Try 'csvagg --help' for more information.` The operating system's
own wording ("No such file or directory") is passed through, so it follows the platform's
locale.

## Tests

```bash
python3 -m unittest -v
```

```
Ran 209 tests in 0.007s

OK
```

| Module | Covers |
|--------|--------|
| `tests/test_parser.py` | every record and field rule, all three line endings, quoting, escaped quotes, embedded line breaks, the byte-order mark, header rules, record width, five delimiters, and the exact text and position of each error |
| `tests/test_numbers.py` | integer and decimal parsing at and past the limits, non-ASCII digits, formatting, rounding half away from zero, means |
| `tests/test_profile.py` | inference for all four kinds, counts, empties, distinctness by value and by text, aggregates, sum overflow |
| `tests/test_report.py` | the exact text table, column widening, dash cells, delimiter labels, the exact JSON, escaping, code-point padding |
| `tests/test_cli.py` | every flag and its short form, delimiter names, `--`, `--delimiter=`, stdin, files, and every error message with its exit status |

## Concepts practised

- Writing a grammar down precisely enough that three languages implement it identically.
- A hand-written state machine with a cursor that also tracks line and column.
- Fixed-point decimal arithmetic: what it buys, and where it stops (six digits, 10^12).
- Checked arithmetic: turning an overflow into a message instead of a wrong answer.
- Type inference over a whole column, and why all-or-nothing beats per-cell guessing.
- Deterministic rendering: code-point widths, fixed key order, hand-written escaping.
- Testing error paths as carefully as success paths.

## Compared with the other two versions

| | Python | Java | C |
|---|---|---|---|
| Tests | 209 `unittest` tests | 190 harness checks | 187 harness checks |
| Text model | `str` (code points) | `int[]` from `codePoints()` | `uint32_t[]` from a hand-written decoder |
| Field storage | `str` slices | `StringBuilder` | `ca_buffer` |
| Numbers | `int` (unbounded, checked at 64 bits) | `long` with `Math`-free checks | `int64_t` with explicit checks |
| Distinct | `set` | `HashSet` | `qsort`, then count runs |
| Report | list of lines, joined | `StringBuilder` | `ca_buffer` |

The reports are identical because the rules are. Where a language forced a difference, the
day's README says so — and so far the only one is how each language spells "code point".
