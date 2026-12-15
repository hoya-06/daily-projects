# Day 003 — CSV parser and column aggregator (C)

A portable C11 profiler for CSV: it parses an RFC 4180 document — quoted fields, escaped
quotes, embedded commas and line breaks — and reports one line per column with its type, how
many values it has, how many are empty, how many are distinct, and, with `--stats`, its
minimum, maximum, sum and mean. Every number is computed exactly, so the Python and Java
versions print byte-identical reports; that equality is checked with `diff` on ASCII, Korean,
CRLF and quoted-multiline input.

This is the C implementation of Day 003.

## Features

- **A hand-written UTF-8 decoder** for the input, reporting the byte offset of the first bad
  sequence — the same offset Python's `UnicodeDecodeError` and Java's `CharsetDecoder` report.
- **The parser works on `uint32_t[]`**, so line and column numbers count code points without
  the program ever thinking about a continuation byte.
- **Quoted fields**: `""` for a literal quote, delimiters and line breaks inside quotes, and
  `\n`, `\r\n` or bare `\r` as the record terminator.
- **Strict where it matters**: a quote inside an unquoted field is an error, not a literal;
  after a closing quote only a delimiter, a terminator or the end of the file may follow.
- **Errors with a position**: `line 2, column 6: unexpected character after closing quote.`
- **Exact aggregation** in `int64_t`, with a checked sum that names the column instead of
  wrapping around.
- **No I/O in the core**: everything goes into a `ca_buffer` and a status code, so `main.c`
  owns the console and the tests compare finished reports.
- **187 checks** in a zero-dependency harness; builds without a single warning under
  `-std=c11 -Wall -Wextra -Wpedantic`, and runs clean under UndefinedBehaviorSanitizer.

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
| **Integer** | `[+-]?` and one or more ASCII digits, magnitude at most 10^12. `isdigit` is never called: it takes an `unsigned char` and follows the locale, so the ten ASCII digits are spelled out. |
| **Decimal** | `12`, `-3.5`, `+0.125` or `.5`, at most six fraction digits, magnitude at most 10^12. `1.` and `1e3` are rejected. |
| **Column type** | `integer` when every non-empty value is an integer, `decimal` when every one is a number but not all are integers, `text` when at least one is neither, `empty` when there are no values. |
| **Distinct** | Numbers by value (`1`, `01` and `+1` are one integer; `1.0` and `1` are one decimal); text by exact content. |
| **Mean** | `sum / count`, printed with two decimals, rounded half away from zero. |

Two deviations from RFC 4180 are deliberate and are the reason the errors exist: RFC fields
that contain a quote *should* be quoted, and a reader that guesses at `x"y` silently loses
data. The other is the byte-order mark: a single leading U+FEFF is dropped, because Excel
writes one and a column called `U+FEFF id` is a column nobody can name.

### The one inherent C limitation

A field is a C string, so a U+0000 inside a value truncates that value where the Python and
Java versions keep it: a column holding `x\0y` and `x` reports one distinct value here and two
there. Everything else — quoting, delimiters, line breaks, positions — is unaffected. A CSV
with a NUL in it is not text the other two versions can print meaningfully either, so the
difference is documented rather than papered over with a length-aware string type through the
whole program.

## Project layout

```
day-003-csv-parser-aggregator/
├── csvagg.h        the public API, with a doc comment per function
├── csvagg.c        decoder, buffers, numbers, parser, profiling, both renderers
├── main.c          argument parsing, file and stdin reading, exit statuses
├── test_csvagg.c   the 187-check harness
├── samples/        sample.csv (quoting) and stores.csv (semicolons, Korean)
├── Makefile
└── README.md
```

| Layer | Responsibility |
|-------|----------------|
| `ca_text_decode` | bytes → `uint32_t[]`, with strict validation |
| `ca_buffer` | a growable string with checked growth |
| `ca_parse_integer`, `ca_parse_decimal`, `ca_format_*` | the numeric vocabulary of the day |
| `ca_csv_parse` | the grammar: records, fields, quotes, header rules, width |
| `ca_profile_table` | inference and aggregates, per column |
| `ca_render_text`, `ca_render_json` | the two reports, into a `ca_buffer` |
| `ca_parse_delimiter` | one character, or one of the four names |
| `main.c` | the only file that touches `stdin`, `stdout`, `stderr` and `exit` |

**Ownership is written down in the header.** `ca_table` owns its header strings and its
`cells` (`rows × width`, row-major), and `ca_table_free` frees both. A `ca_profile` owns its
`columns` array but *borrows* the column names from the table, so the table has to outlive the
profile — which is why `main.c` frees the table last, and why the test harness keeps the two
together in one `sample` struct. Writing that down is cheaper than discovering it through a
debugger.

**Counting without a hash table.** `distinct_numbers` copies the values, `qsort`s them and
counts runs of equal values; `distinct_strings` does the same with `strcmp`. The numeric
comparator returns `(a > b) - (a < b)`, a total order, so `qsort`'s instability cannot reach
the output.

**Every allocation is checked, and every failure unwinds.** A parse that fails halfway frees
the record it was building and the table it had started; a profile that hits an overflow frees
its value array and returns the column's name in the message.

**Numbers never touch a `double`.** A decimal is `value × 10⁶` in an `int64_t`. Summing checks
both directions before adding, the mean reduces to integer division plus a remainder, and
formatting writes the digits by hand with `snprintf` on integers only. That is why this
version prints the same digits as the other two.

## Building and running

```bash
make                 # builds ./csvagg
make test            # builds and runs ./test_csvagg
make run             # ./csvagg --stats samples/sample.csv
make clean
```

Without `make`:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o csvagg main.c csvagg.c
./csvagg --stats samples/sample.csv
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o test_csvagg test_csvagg.c csvagg.c
./test_csvagg
```

```
$ ./csvagg samples/sample.csv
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
$ ./csvagg --stats samples/sample.csv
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
$ ./csvagg -d ';' --stats samples/stores.csv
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
$ ./csvagg --json --stats samples/sample.csv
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
187/187 checks passed
```

| Section | Covers |
|---------|--------|
| decoding | ASCII, Korean, a four-byte code point, empty input, and seven kinds of bad byte — lone `0xFF`, an encoded surrogate, three overlong forms, a code point above U+10FFFF, a truncated sequence, a bad continuation — each with its offset |
| parsing | every record and field rule, all three line endings, quoting, escaped quotes, embedded line breaks, the byte-order mark, header rules, record width, five delimiters, and the exact text and position of each error |
| numbers | integer and decimal parsing at and past the limits, non-ASCII digits, formatting, rounding half away from zero, means |
| profiling | inference for all four kinds, counts, empties, distinctness by value and by text, aggregates, sum overflow |
| reports | the exact text table, dash cells, delimiter labels, the exact JSON, escaping, code-point padding |
| delimiters | characters, names in either case, `\t`, and each rejection with its message |

The suite also passes when the program is built with `-fsanitize=undefined
-fno-sanitize-recover=all`, which is how the pointer arithmetic in the parser and the scaled
integer arithmetic are kept honest.

## Concepts practised

- Decoding UTF-8 by hand: lead-byte ranges, continuation limits, overlong forms, surrogates,
  the U+10FFFF ceiling — and reporting a byte offset the other two languages agree with.
- A state machine over code points, with the cursor tracking line and column.
- Ownership made explicit: `ca_text_free`, `ca_table_free`, `ca_profile_free`,
  `ca_buffer_free`, and one documented borrow (column names).
- `qsort` with a total-order comparator, used for distinct counts instead of a hash table.
- Fixed-point arithmetic with checked sums, and formatting integers only.
- A growable buffer with checked growth, so the core never prints and the tests compare bytes.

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
