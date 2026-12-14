# Day 002 — Text statistics analyser (Java)

A command-line analyser for UTF-8 text: lines, words, characters, bytes and sentences, plus a
ranked word frequency list, from a file or standard input. Every number comes from a
written-down rule rather than from a library call, so this version, the Python one and the C
one print byte-identical reports — verified with `diff`.

This is the Java implementation of Day 002.

## Features

- Five metrics in one pass over a `int[]` of code points.
- Ranked word frequency with `--top N`, a deterministic tie order and `--ignore-case`.
- Human-readable report or `--json`.
- Strict UTF-8 decoding through a `CharsetDecoder` in `REPORT` mode: malformed input is an
  error naming the byte offset, never a replacement character.
- A hand-written argument parser that matches the other two versions token for token.
- 95 checks in a dependency-free harness — a bare JDK 17 builds and runs everything.

## The specification

| Term | Rule |
|------|------|
| **Line** | Text ends a line at `\n`. A trailing newline does not open an extra empty line, so `"a\nb\n"` is 2 lines and `""` is 0. |
| **Word** | A maximal run of letters, digits and `_`. An apostrophe (`'` or `’`) belongs to the word only when it sits between two of those characters: `don't` stays one word, `'quoted'` loses its quotes. |
| **Sentence** | Ends at a run of `.`, `!` or `?` followed by whitespace or the end of the text, and only when a word character has appeared since the previous sentence ended. `3.14` and `e.g.` stay inside their sentence; a leading `...` is not a sentence. |
| **Character** | One Unicode code point — not a `char`, which is a UTF-16 unit and counts an emoji twice. |
| **Byte** | One byte of the UTF-8 encoding. |
| **Whitespace** | Exactly the six ASCII whitespace characters, not `Character.isWhitespace`, whose answer differs from C's `isspace`. |
| **Rank order** | Higher count first; ties by the word in Unicode code point order. |

## Project layout

```
day-002-text-statistics-analyzer/
├── src/
│   ├── Main.java              entry point: System.exit(Cli.run(...))
│   ├── Cli.java               argument parsing, exit statuses, usage text
│   ├── SourceReader.java      bytes → strict UTF-8 text, InputException
│   ├── TextAnalyzer.java      character classes, tokenizing, metrics
│   ├── WordFrequency.java     a record plus the counting and ranking rules
│   ├── Analysis.java          record: source, metrics, ranked words, options
│   └── TextStatisticsTest.java  the 95-check harness
├── samples/sample.txt
├── Makefile · run.sh · test.sh
└── README.md
```

`Main` is one line so that everything testable lives in `Cli`, which takes its streams as
parameters — the tests drive the whole CLI in-process, with no subprocess and no files on
disk beyond temp files for the file cases.

## Design notes

**Records for values, a utility class for rules.** `TextMetrics`, `WordFrequency`,
`Analysis` and `Cli.Options` are records: they are immutable, they compare by value, and the
compiler writes the accessors the tests use. The counting rules are static methods on
`TextAnalyzer`, which has no state to get wrong.

**Code points, not `char`s.** `Tokenize` works on `String.codePoints().toArray()` and rebuilds
words with `new String(int[], int, int)`. `Character.isLetter(int)` and `Character.isDigit(int)`
understand code points up to U+10FFFF, so `🙂` is one non-letter and `𝄞` is one character.
Characters are counted with `codePointCount`, and bytes with `getBytes(UTF_8).length`.

**A comparator of its own.** `WordFrequency.compareTo` breaks ties with
`compareCodePoints`, not `String.compareTo`. `String.compareTo` compares UTF-16 units, so it
would sort an astral letter before or after a BMP character differently from Python and C.

**Decoder in `REPORT` mode.** `SourceReader.decode` runs a `CharsetDecoder` over a
`ByteBuffer`, and on `CoderResult.isError()` reports `input.position()` — the offset of the
malformed sequence. That is the number Python's `UnicodeDecodeError.start` and the C
version's hand-written validator report for the same file.

**Padding by code points.** `Report.padRight` pads with `countCharacters`, because
`String.format("%-20s")` pads by `char` count and would misalign a column of Korean words.

## Running

```bash
make build                          # javac into out/
make run                            # report on samples/sample.txt
java -cp out Main --top 5 -i samples/sample.txt
java -cp out Main --json samples/sample.txt
cat notes.txt | java -cp out Main -n 3
```

```
$ java -cp out Main samples/sample.txt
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

Case-insensitive ranking:

```
$ java -cp out Main --top 5 -i samples/sample.txt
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

JSON, with the key order fixed:

```
$ java -cp out Main --json -n 2 samples/sample.txt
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

## Errors and exit status

| Situation | Message | Exit |
|-----------|---------|------|
| Unknown option | `Error: unknown option '--nope'.` | 2 |
| `--top` without a value | `Error: option '--top' requires a value.` | 2 |
| `--top many` | `Error: 'many' is not a positive whole number.` | 2 |
| `--top 0` | `Error: --top must be at least 1.` | 2 |
| Two files | `Error: expected at most one input file, got 2.` | 2 |
| Missing file | `Error: cannot read 'notes.txt': No such file or directory` | 3 |
| A directory | `Error: cannot read 'docs': Is a directory` | 3 |
| Mis-encoded file | `Error: 'notes.txt' is not valid UTF-8 (byte offset 12).` | 3 |

`NoSuchFileException` and `AccessDeniedException` are translated to the wording the C and
Python versions pass through from the operating system, so all three read the same.

## Tests

```bash
make test
```

```
OK — 95/95 checks passed
```

The harness is a 40-line assertion library instead of JUnit, so a bare JDK is enough. It
covers the character classes, tokenizing (apostrophes, quotes, digits, emoji, Korean), line
and sentence rules, metrics, ranking and tie order, both renderers byte for byte, JSON
escaping, the decoder (including four kinds of invalid UTF-8 with their offsets), every
option, and the CLI end to end through `Cli.run` with captured streams.

## Concepts practised

- Records as value objects; immutable analysis results.
- Code points versus `char`s, and where each Java API quietly gives you the wrong answer.
- `CharsetDecoder` with `CodingErrorAction.REPORT` and `CoderResult` position tracking.
- Writing a `Comparable` whose order matches another language's string comparison.
- Testing a CLI without starting a process: injected `InputStream`/`PrintStream`.
- Keeping a specification in the code, not only in the README.

## Compared with the other two versions

| | Python | Java | C |
|---|---|---|---|
| Tests | 91 `unittest` tests | 95 harness checks | 139 harness checks |
| Text model | `str` (code points) | `int[]` from `codePoints()` | `uint32_t[]` built by hand |
| Character classes | `str.isalpha` / `isdecimal` | `Character.isLetter` / `isDigit` | curated letter-range table |
| Case folding | `str.lower()` | `toLowerCase(Locale.ROOT)` | ASCII `A–Z` only |
| Word storage | `dict` | `HashMap` | sort, then count runs |
