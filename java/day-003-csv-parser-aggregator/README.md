# Day 003 — CSV parser and column aggregator (Java)

A command-line profiler for CSV: it parses an RFC 4180 document — quoted fields, escaped
quotes, embedded commas and line breaks — and reports one line per column with its type, how
many values it has, how many are empty, how many are distinct, and, with `--stats`, its
minimum, maximum, sum and mean. Every number is computed exactly, so the Python and C
versions print identical reports; that equality is checked with `diff` on ASCII, Korean, CRLF
and quoted-multiline input.

This is the Java implementation of Day 003.

## Features

- **RFC 4180 parsing** over an `int[]` of Unicode code points, so a column number counts one
  for an emoji or a Hangul syllable — the same arithmetic the Python version gets from `str`
  and the C version from `uint32_t[]`.
- **Quoted fields**: `""` for a literal quote, delimiters and line breaks inside quotes,
  `\n`, `\r\n` or bare `\r` as the record terminator.
- **Strict where it matters**: a quote inside an unquoted field is an error, not a literal;
  after a closing quote only a delimiter, a terminator or the end of the file may follow.
- **Errors with a position**: `line 2, column 6: unexpected character after closing quote.`
- **Type inference per column**: `integer`, `decimal`, `text`, or `empty`, decided from all
  of the column's non-empty values at once.
- **Exact aggregation**: values are `long`s scaled by 10⁶, so `0.1 + 0.2` is `0.3`, and a sum
  that would overflow is reported with the column's name instead of wrapping.
- **A clean CLI**: file or standard input, `--delimiter`, `--stats`, `--json`, and the same
  three exit statuses as every other day.
- **190 harness checks** with no dependencies beyond the JDK, and `javac -Xlint:all` warning
  free.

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
| **Integer** | `[+-]?` and one or more ASCII digits, magnitude at most 10^12. `Character.isDigit` is deliberately *not* used: it would accept `١٢٣` and `１２３`, which the other two versions read as text. |
| **Decimal** | `12`, `-3.5`, `+0.125` or `.5`, at most six fraction digits, magnitude at most 10^12. `1.` and `1e3` are rejected. |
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
├── src/
│   ├── Main.java            entry point: UTF-8 streams, then Cli.run
│   ├── Cli.java             argument parsing, delimiter names, exit statuses
│   ├── SourceReader.java    file or stdin, strict UTF-8 via CharsetDecoder
│   ├── CsvParser.java       the RFC 4180 state machine over int[] code points
│   ├── CsvException.java    a CSV error, positional or not
│   ├── Table.java           header + rows, copied on construction
│   ├── Numbers.java         scaled-long parsing, formatting, rounding, means
│   ├── Profiler.java        type inference and the aggregates
│   ├── ColumnProfile.java   what one column holds
│   ├── TableProfile.java    every column of one document
│   ├── Report.java          the text and JSON renderers
│   └── CsvAggregatorTest.java  the 190-check harness
├── samples/sample.csv       quotes, escaped quotes, an embedded line break
├── samples/stores.csv       semicolons and Korean column names
├── Makefile
└── README.md
```

`Main` is three lines; `Cli` owns the command line and the exit statuses; everything else is a
pure function of its arguments. That is what lets the harness call `Cli.run(args, out, err,
in)` with a `ByteArrayOutputStream` and assert on the bytes a user would see.

## Design notes

**Code points, not `char`s.** `String.codePoints().toArray()` turns the document into an
`int[]` once. From there the parser never has to think about surrogate pairs: advancing over
one element advances one character, and `column++` is the column a text editor shows. The
alternative — walking `charAt` and remembering to skip low surrogates — is where column
numbers in error messages usually go wrong.

**`Table` is a value.** Its canonical constructor copies both lists with `List.copyOf`, so a
parsed document cannot be changed after it is handed out and a report is a function of values
that hold still.

**Numbers are scaled `long`s, not `double`s.** A decimal is `value × 10⁶`. `Numbers.parse…`
returns a boxed `Long` (`null` when the text is not a number) rather than throwing: "not a
number" is an ordinary answer during inference, not an exceptional one. Summing is checked by
hand — `total > Long.MAX_VALUE - value` — because the message has to name the column, which
`Math.addExact`'s exception would not.

**Integer division does the rounding.** Java's `/` already truncates toward zero, so
`roundHalfAway` is four lines: quotient, remainder, compare `2 * |r|` with the denominator,
step away from zero. The mean of a decimal column reduces to `roundHalfAway(total, count *
10_000)`; the mean of an integer column to `whole * 100 + roundHalfAway(remainder * 100,
count)`. No `double`, no `String.format` on a floating-point value, no locale.

**Output is UTF-8 whatever the platform claims.** `Main` wraps `FileDescriptor.out` in a
`PrintStream` with `StandardCharsets.UTF_8`, so a report with Hangul in it reaches the terminal
as the same bytes the Python and C versions write — even where the JVM would otherwise pick
the locale's charset.

**Widths are code points too.** `text.codePointCount(0, text.length())` decides the padding,
so a Korean column name lines up by the same rule in all three versions.

## Building and running

```bash
make                  # javac -encoding UTF-8 -Xlint:all -d out src/*.java
make run              # java -cp out Main --stats samples/sample.csv
make test             # java -cp out CsvAggregatorTest
make clean
```

Without `make`:

```bash
mkdir -p out && javac -encoding UTF-8 -Xlint:all -d out src/*.java
java -cp out Main --stats samples/sample.csv
java -cp out CsvAggregatorTest
```

```
$ java -cp out Main samples/sample.csv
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
$ java -cp out Main --stats samples/sample.csv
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

A semicolon-separated file with Korean column names:

```
$ java -cp out Main -d ';' --stats samples/stores.csv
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
$ java -cp out Main --json --stats samples/sample.csv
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

Usage errors also print `Try 'csvagg --help' for more information.`

## Tests

```bash
make test
```

```
OK — 190/190 checks passed
```

| Section | Covers |
|---------|--------|
| parser | every record and field rule, all three line endings, quoting, escaped quotes, embedded line breaks, the byte-order mark, header rules, record width, five delimiters, and the exact text and position of each error |
| numbers | integer and decimal parsing at and past the limits, non-ASCII digits, formatting, rounding, means |
| profiler | inference for all four kinds, counts, empties, distinctness by value and by text, aggregates, sum overflow |
| reports | the exact text table, column widening, dash cells, delimiter labels, the exact JSON, escaping, code-point padding |
| CLI | every flag and its short form, delimiter names, `--`, `--delimiter=`, stdin, files, and every error with its exit status |

## Concepts practised

- Records as immutable values (`Table`, `ColumnProfile`, `TableProfile`) instead of getters.
- Working on code points instead of UTF-16 units.
- Fixed-point decimal arithmetic in `long`, with checked sums.
- A `null`-returning parser for "is this a number", instead of exceptions in a hot path.
- Writing bytes to `FileDescriptor.out` with an explicit charset.
- Testing a CLI without starting a process, by injecting its three streams.

## Compared with the other two versions

| | Python | Java | C |
|---|---|---|---|
| Tests | 209 `unittest` tests | 190 harness checks | 187 harness checks |
| Text model | `str` (code points) | `int[]` from `codePoints()` | `uint32_t[]` from a hand-written decoder |
| Field storage | `str` slices | `StringBuilder` | `ca_buffer` |
| Numbers | `int` (unbounded, checked at 64 bits) | `long` with hand-written checks | `int64_t` with explicit checks |
| Distinct | `set` | `HashSet` | `qsort`, then count runs |
| Report | list of lines, joined | `StringBuilder` | `ca_buffer` |

The reports are identical because the rules are. Where a language forced a difference, the
day's README says so — and so far the only one is how each language spells "code point".
