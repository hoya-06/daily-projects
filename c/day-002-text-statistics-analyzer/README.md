# Day 002 — Text statistics analyser (C)

A portable C11 analyser for UTF-8 text: lines, words, characters, bytes and sentences, plus a
ranked word frequency list, from a file or standard input. It decodes UTF-8 with its own
validator and reports malformed input with the byte offset, so this version, the Python one
and the Java one print byte-identical reports — verified with `diff`.

This is the C implementation of Day 002.

## Features

- Five metrics in one pass over a `uint32_t[]` of code points decoded once from the input.
- Ranked word frequency with `--top N`, a deterministic tie order and `--ignore-case`.
- Human-readable report or `--json`.
- A hand-written, strict UTF-8 decoder: overlong forms, UTF-16 surrogates, truncated
  sequences and code points above U+10FFFF are all rejected with the offset of the bad byte.
- No I/O in the core: results go into a growable `ts_buffer`, failures into a `ts_status`.
- 139 checks in a zero-dependency harness; builds without a single warning under
  `-std=c11 -Wall -Wextra -Wpedantic`.

## The specification

| Term | Rule |
|------|------|
| **Line** | Text ends a line at `\n`. A trailing newline does not open an extra empty line, so `"a\nb\n"` is 2 lines and `""` is 0. |
| **Word** | A maximal run of letters, digits and `_`. An apostrophe (`'` or `’`) belongs to the word only when it sits between two of those characters: `don't` stays one word, `'quoted'` loses its quotes. |
| **Sentence** | Ends at a run of `.`, `!` or `?` followed by whitespace or the end of the text, and only when a word character has appeared since the previous sentence ended. `3.14` and `e.g.` stay inside their sentence; a leading `...` is not a sentence. |
| **Character** | One Unicode code point. |
| **Byte** | One byte of the UTF-8 encoding. |
| **Whitespace** | Exactly the six ASCII whitespace characters, not `isspace` in the current locale — which is why the code never calls it. |
| **Rank order** | Higher count first; ties by the word in byte order, which for UTF-8 is code point order. |

## Two deliberate C-specific decisions

**Letters come from a table, not from a Unicode database.** `ts_is_word_char` consults a
curated list of letter ranges — Latin-1 and Extended, IPA, Greek, Cyrillic, Armenian, Hebrew,
Arabic, Devanagari, Thai, kana, CJK, Hangul — plus the common non-ASCII digit ranges. Emoji,
symbols and punctuation therefore separate words, exactly as they do in the Python and Java
versions, which ask their own Unicode tables. Text in a script the table does not list is split
into shorter words rather than mis-counted as one.

**Case folding is ASCII-only.** Lower-casing `É` or `Σ` correctly needs Unicode case tables
that a dependency-free C program should not embed, so `--ignore-case` folds `A–Z` and leaves
everything else alone. For Korean, Japanese and Chinese text this makes no difference — those
scripts have no case — and the report never claims otherwise.

## Project layout

```
day-002-text-statistics-analyzer/
├── textstats.h        the public API with a doc comment per function
├── textstats.c        decoder, character classes, counting, ranking, both renderers
├── main.c             argument parsing, file and stdin reading, exit statuses
├── test_textstats.c   the 139-check harness
├── samples/sample.txt
├── Makefile
└── README.md
```

| Layer | Responsibility |
|-------|----------------|
| `ts_text_decode` | bytes → `uint32_t[]`, with strict validation |
| `ts_is_word_char` … | the character classes the rules are built from |
| `ts_tokenize` | words, encoded back to UTF-8 |
| `ts_count_frequencies` | distinct words and counts, ranked |
| `ts_analyze` | one pass: tokenize once, fill metrics and frequencies |
| `ts_render_text`, `ts_render_json` | the two reports, into a `ts_buffer` |
| `main.c` | the only file that touches `stdin`, `stdout`, `stderr` and `exit` |

**Counting without a hash table.** `ts_count_frequencies` copies the tokens, sorts them with
`qsort` and `strcmp`, then counts runs of equal words — two sorts and no auxiliary structure.
The second sort uses a comparator that orders by count descending and breaks ties with
`strcmp`, so the result is a total order and `qsort`'s instability cannot reach the output.

**Buffers, not prints.** Every renderer appends to a `ts_buffer` that grows by doubling, and
every append checks its allocation. That makes the report a value the tests can compare
exactly, and it keeps the "no function prints" rule that lets `main.c` own all console I/O.

## Building and running

```bash
make                 # builds ./textstats
make test            # builds and runs ./test_textstats
make run             # ./textstats --top 5 samples/sample.txt
make clean
```

Without `make`:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o textstats main.c textstats.c
./textstats samples/sample.txt
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o test_textstats test_textstats.c textstats.c
./test_textstats
```

```
$ ./textstats samples/sample.txt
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

```
$ ./textstats --json -n 2 samples/sample.txt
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

Korean text is measured in code points and bytes both:

```
$ printf '한글\n' | ./textstats
lines       1
words       1
characters  3
bytes       7
sentences   1
top 1 words of 1 distinct (case-sensitive):
  1. 한글                      1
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

The decoder produces the same offset the Python and Java versions report, because all three
name the first byte of the sequence that failed.

## Tests

```bash
make test
```

```
139/139 checks passed
```

| Section | Covers |
|---------|--------|
| decoding | ASCII, Korean, a 4-byte code point, empty input, a lone `0xFF`, an encoded surrogate, an overlong form, a code point above U+10FFFF, a truncated sequence, a bad continuation byte — each with its offset |
| character classes | letters, digits, `_`, Korean, accented Latin, emoji, apostrophes, terminators, the six whitespace characters |
| tokenizing | punctuation, quotes, apostrophes, digits, Korean, accented words, emoji as a separator, trailing apostrophe |
| counting | six line cases, eleven sentence cases, code point lengths |
| frequencies | ranking, ties, upper case before lower case, `--ignore-case`, Korean |
| reports | the exact text report and JSON, empty input, column widening for a long word, escaping, code-point padding |
| analysis | metrics on ASCII and Korean input, `top` handling, rejected arguments |

## Concepts practised

- Decoding UTF-8 by hand: lead-byte ranges, continuation limits, overlong forms, surrogates,
  the U+10FFFF ceiling.
- Working on code points instead of bytes, and encoding back when a word is stored.
- Ownership made explicit: `ts_text_free`, `ts_tokens_free`, `ts_frequencies_free`,
  `ts_analysis_free`, `ts_buffer_free`, each freeing what its struct owns.
- `qsort` with a total-order comparator, so an unstable sort still gives a stable report.
- A growable buffer with checked growth, instead of `printf` inside the core.
- A status enum instead of `errno`-style guessing, with `main.c` mapping it to exit codes.

## Compared with the other two versions

| | Python | Java | C |
|---|---|---|---|
| Tests | 91 `unittest` tests | 95 harness checks | 139 harness checks |
| Text model | `str` (code points) | `int[]` from `codePoints()` | `uint32_t[]` built by hand |
| Character classes | `str.isalpha` / `isdecimal` | `Character.isLetter` / `isDigit` | curated letter-range table |
| Case folding | `str.lower()` | `toLowerCase(Locale.ROOT)` | ASCII `A–Z` only |
| Word storage | `dict` | `HashMap` | sort, then count runs |
| Report | `str` join | `StringBuilder` | `ts_buffer` |
