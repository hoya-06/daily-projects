# Day 002 — Text statistics analyser (Python)

A command-line analyser for UTF-8 text. It reports lines, words, characters, bytes and
sentences, then ranks the most frequent words, reading either a file or standard input. Every
number comes from a written-down rule rather than from a library call, so the Java and C
versions can produce byte-identical reports — and they do, verified with `diff`.

This is the Python implementation of Day 002.

## Features

- Five metrics in one pass: lines, words, characters (code points), bytes (UTF-8), sentences.
- Ranked word frequency with `--top N`, a deterministic tie order, and `--ignore-case`.
- Human-readable report or `--json` for scripting.
- Strict UTF-8 decoding: malformed input is an error with a byte offset, never a silent
  replacement character.
- Structured errors with distinct exit statuses (`2` usage, `3` input) instead of tracebacks.
- 91 unit tests across six modules, covering counting, ranking, both renderers and the CLI.

## The specification

The three implementations share these definitions; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Line** | Text ends a line at `\n`. A trailing newline does not open an extra empty line, so `"a\nb\n"` is 2 lines and `""` is 0. |
| **Word** | A maximal run of letters, digits and `_`. An apostrophe (`'` or `’`) belongs to the word only when it sits between two of those characters: `don't` stays one word, `'quoted'` loses its quotes. |
| **Sentence** | Ends at a run of `.`, `!` or `?` that is followed by whitespace or the end of the text, and only when a word character has appeared since the previous sentence ended. `3.14` and `e.g.` stay inside their sentence; a leading `...` is not a sentence. |
| **Character** | One Unicode code point. An emoji counts once; `한글` counts 2 characters and 6 bytes. |
| **Byte** | One byte of the UTF-8 encoding. |
| **Whitespace** | Exactly the six ASCII whitespace characters (space, tab, `\n`, `\r`, vertical tab, form feed), so the three versions agree even where each language's own table differs. |
| **Rank order** | Higher count first; ties by the word itself in Unicode code point order. |

## Project layout

```
day-002-text-statistics-analyzer/
├── textstats/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m textstats
│   ├── errors.py       UsageError / InputError, the two kinds of failure
│   ├── counters.py     characters, tokenizing, line and sentence rules
│   ├── frequency.py    counting, case folding, ranking
│   ├── analysis.py     Analysis: metrics + ranked words + options, computed once
│   ├── report.py       the text and JSON renderers
│   ├── reader.py       reading bytes, strict UTF-8 decoding
│   └── cli.py          argument parsing, exit statuses
├── samples/sample.txt
├── tests/              test_counters, test_frequency, test_report, test_cli
└── README.md
```

The split follows the questions a reader asks: *what does it count* (`counters`), *how is it
ranked* (`frequency`), *what does it say* (`report`), *where does the text come from*
(`reader`), *how is it called* (`cli`). `analysis.py` is the one place that walks the input,
so every renderer is a pure function of an immutable value and nothing tokenizes twice.

## Design notes

**One pass.** `analyze()` tokenizes once, then hands the same token list to the metrics and to
the frequency counter, so a large file is not scanned twice.

**Hand-written argument parser.** `argparse` would have been shorter, but Java and C need a
hand-written parser, and identical messages matter more here than saving thirty lines:
`--top=5` and `--top 5` both work, options may follow the file, `--` ends option parsing, and
`-` means standard input.

**Strict decoding.** The file is read as bytes and decoded with errors raised, not replaced. A
file saved in CP949 by mistake is reported as `not valid UTF-8 (byte offset 12)` — a message
that names the problem and the position, at the same offset the C version computes by hand.

**Deterministic reports.** The tie order is defined in the specification, `json_string()` is
written out by hand (so `json.dumps` cannot decide its own spacing), and word padding is
measured in code points. The result is a report that another program — or another language's
implementation — can reproduce exactly.

## Running

```bash
python3 -m textstats samples/sample.txt
python3 -m textstats --top 5 -i samples/sample.txt
python3 -m textstats --json samples/sample.txt
cat notes.txt | python3 -m textstats -n 3
python3 -m textstats --help
```

```
$ python3 -m textstats samples/sample.txt
lines       6
words       51
characters  272
bytes       272
sentences   5
top 10 words of 44 distinct (case-sensitive):
  1. a                       3
  2. and                     3
  3. The                     2
  4. dog                     2
  5. the                     2
  …
```

`--ignore-case` merges the forms and re-ranks:

```
$ python3 -m textstats --top 5 -i samples/sample.txt
lines       6
words       51
characters  272
bytes       272
sentences   5
top 5 words of 42 distinct (case-insensitive):
  1. a                       4
  2. the                     4
  3. and                     3
  4. dog                     2
  5. 14                      1
```

`--json` prints the same numbers in a fixed key order:

```
$ python3 -m textstats --json -n 2 samples/sample.txt
{
  "input": "samples/sample.txt",
  "lines": 6,
  "words": 51,
  "characters": 272,
  "bytes": 272,
  "sentences": 5,
  "distinctWords": 44,
  "top": 2,
  "ignoreCase": false,
  "wordFrequencies": [
    {"word": "a", "count": 3},
    {"word": "and", "count": 3}
  ]
}
```

Korean text counts characters and bytes apart:

```
$ printf '안녕하세요. 반갑습니다!\n' | python3 -m textstats
lines       1
words       2
characters  14
bytes       34
sentences   2
top 2 words of 2 distinct (case-sensitive):
  1. 반갑습니다                   1
  2. 안녕하세요                   1
```

## Errors and exit status

| Situation | Message | Exit |
|-----------|---------|------|
| Unknown option | `Error: unknown option '--nope'.` | 2 |
| `--top` without a value | `Error: option '--top' requires a value.` | 2 |
| `--top many` / `--top 2.5` | `Error: 'many' is not a positive whole number.` | 2 |
| `--top 0` | `Error: --top must be at least 1.` | 2 |
| Two files | `Error: expected at most one input file, got 2.` | 2 |
| Missing file | `Error: cannot read 'notes.txt': No such file or directory` | 3 |
| A directory | `Error: cannot read 'docs': Is a directory` | 3 |
| Mis-encoded file | `Error: 'notes.txt' is not valid UTF-8 (byte offset 12).` | 3 |

Usage errors also print `Try 'textstats --help' for more information.` The operating system's
own wording ("No such file or directory") is passed through, so it follows the platform's
locale.

## Tests

```bash
python3 -m unittest -v
```

```
Ran 91 tests in 0.004s

OK
```

| Module | Covers |
|--------|--------|
| `tests/test_counters.py` | character classes, tokenizing (apostrophes, quotes, digits, emoji, Korean), line rules, sentence rules, the five metrics |
| `tests/test_frequency.py` | ranking, tie order, case folding, limits |
| `tests/test_report.py` | exact text layout, column widening, JSON layout and escaping, empty input |
| `tests/test_cli.py` | every flag, `--`, error messages and exit statuses, files, stdin, invalid UTF-8 with its offset |

## Concepts practised

- Splitting a small program into modules by responsibility instead of by layer.
- Writing a specification precise enough that three languages can meet it.
- Unicode: code points versus UTF-16 units versus UTF-8 bytes, and why each count differs.
- Single-pass analysis with a reusable token list.
- Hand-rolled argument parsing with a deliberate grammar.
- Deterministic output: fixed json key order, defined tie-breaking, code-point padding.
- Testing a CLI by calling `main()` with injected streams, and testing error paths as carefully
  as success paths.

## Compared with the other two versions

| | Python | Java | C |
|---|---|---|---|
| Tests | 91 `unittest` tests | 95 harness checks | 139 harness checks |
| Character classes | `str.isalpha` / `isdecimal` | `Character.isLetter` / `isDigit` | a curated table of letter ranges |
| Case folding | `str.lower()` | `toLowerCase(Locale.ROOT)` | ASCII `A–Z` only |
| Word storage | `dict` | `HashMap` | sort, then count runs |

The reports are identical because the rules are identical. The one deliberate difference is
C's case folding: without a Unicode database it folds ASCII only, which the C README states.
