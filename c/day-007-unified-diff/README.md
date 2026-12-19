# Day 007 — LCS-based unified diff generator (C)

A command-line tool that compares two text files line by line and prints a unified diff in the
format `patch` understands: `---`/`+++` file headers, `@@ -a,b +c,d @@` hunk headers, context
lines, `-`/`+` changes and `\ No newline at end of file` markers. It also answers the same
question with a human-readable summary (`--stats`) or a JSON report (`--json`).

The core is a Longest Common Subsequence dynamic-programming table over lines. Common prefix and
suffix lines are matched first so the table only covers what differs, and the forward walk
prefers a deletion over an insertion on ties — the same alignment GNU diff shows. Inputs are
strict UTF-8 (one leading BOM ignored, invalid bytes reported with their byte offset), LF, CRLF
and bare CR all count as line terminators, and the three implementations (Python, Java, C)
print byte-identical output; that equality is checked with `diff` over 123 cases covering
output modes, context sizes, terminators, BOM, Korean/emoji, ties and repeats, hunk merges,
errors, standard input and the CLI.

This is the C implementation of Day 007.

## Features

- **Line model**: a line is a byte slice into the decoded file plus a `newline` flag, so `a\n`
  and a final `a` without a newline are different lines. LF, CRLF and bare CR all end a line; a
  trailing terminator does not start an extra empty line, and an empty file has no lines.
- **LCS edit script**: suffix DP table `dp[i][j] = LCS(old[i:], new[j:])` in a flat
  `uint32_t[]`, trimmed of common prefix and suffix lines, walked forward with a delete-first
  tie-break. The table is capped at `16,000,000` cells (checked with overflow-safe 64-bit
  arithmetic before allocation) and a larger comparison is an input error.
- **Unified diff hunks**: each change gets `--context N` lines on both sides (default 3);
  windows that overlap or touch merge (at most `2N` unchanged lines between changes). Header
  counts are always printed, and a zero count uses the number of lines consumed before the hunk
  (`@@ -0,0 +1,3 @@`).
- **Three output modes**: the unified diff (empty when the files match), `--stats` key/value
  rows padded to 12 columns followed by one row per hunk, and `--json` with the paths, line and
  change counts and a hunk list.
- **Strict UTF-8 input**: a hand-written validator rejecting overlong forms, surrogates, values
  above U+10FFFF, truncated sequences and stray continuation bytes, reporting the byte offset of
  the first bad sequence; one leading U+FEFF is dropped. A file of `-` reads standard input (at
  most one of the two files).
- **A clean CLI**: `-U`/`--context N` (also `--context=N`), `--json`, `--stats`, `--help`, and
  exit statuses `0` no differences, `1` differences found, `2` usage error, `3` unreadable
  input, invalid UTF-8, or inputs too large to compare.
- **314 harness checks**; clean under `-Wall -Wextra -Wpedantic` and UndefinedBehaviorSanitizer.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. A file named `-` is read from standard input; at most one file may be `-`. |
| **Lines** | A line ends at `\n`, `\r\n` or a bare `\r`. The terminator is not part of the text. A trailing terminator does not add an empty line; an empty file has zero lines. |
| **Line equality** | Same text bytes and same `newline` flag. `a\r\n` and `a\n` are the same line; `a\n` and a final `a` are not. |
| **Edit script** | A shortest script of `' '` (equal, part of an LCS), `'-'` (only in OLD) and `'+'` (only in NEW). Common prefix and suffix lines are matched first. On a tie between deleting and inserting, delete first. |
| **Table limit** | The LCS table is at most 16,000,000 cells (after trimming); beyond that: `comparison needs an LCS table of N cells (limit 16000000).` |
| **Hunks** | Each change gets `context` lines (default 3) on each side; windows that overlap or touch merge. Ranges are clamped to the script. |
| **Hunk header** | `@@ -oldStart,oldCount +newStart,newCount @@`, counts always printed. If a count is 0, its start is the number of lines consumed before the hunk. |
| **Diff output** | When different: `--- OLD_NAME`, `+++ NEW_NAME`, then each hunk's header and lines prefixed `' '`, `'-'`, `'+'`, always ending in LF. A line without a terminator is followed by `\ No newline at end of file`. When identical: nothing is printed. |
| **File names** | Shown exactly as given on the command line; standard input is named `<stdin>`. |
| **Stats output** | Rows `old`, `new`, `identical` (`yes`/`no`), `context`, `oldLines`, `newLines`, `added`, `removed`, `unchanged`, `hunks`, each key padded to 12 columns then two spaces; then `  hunk N  @@ ... @@  added A removed R` for each hunk. |
| **JSON output** | A pretty-printed object with `old`, `new`, `identical`, `context`, `oldLines`, `newLines`, `added`, `removed`, `unchanged`, `hunkCount`, and `hunks` (array of objects with `oldStart`, `oldCount`, `newStart`, `newCount`, `added`, `removed`). `[]` stays on one line. Non-ASCII text is kept readable; only mandatory JSON escapes are used. |
| **Exit status** | 0 no differences; 1 differences found; 2 usage error; 3 unreadable input, invalid UTF-8, or inputs too large. |

### Errors

Usage errors print `Error: <message>` followed by `Try 'unidiff --help' for more information.`
and exit 2. Input errors print `Error: <message>` and exit 3:

| Message | Cause |
|---------|-------|
| `expected two input files, got N.` | Wrong number of positional files |
| `only one input may be read from standard input.` | Both files are `-` |
| `unknown option '--x'.` | An option the program does not know |
| `option '-U' requires a value.` / `option '--context' requires a value.` | Missing option value |
| `invalid context length 'x': expected a non-negative integer.` | Non-digits, sign, empty, or a value above 1,000,000 |
| `options '--json' and '--stats' cannot be used together.` | Both output modes requested |
| `cannot read 'path': No such file or directory` | Unreadable or missing file |
| `'name' is not valid UTF-8 (byte offset N).` | Invalid UTF-8, offset in bytes from the start of the file |
| `comparison needs an LCS table of N cells (limit 16000000).` | Inputs too large to compare |

## Project layout

```
day-007-unified-diff/
├── unidiff.h          public types and functions: buffer, lines, script, summary, renderers
├── unidiff.c          the implementation, in six commented sections
├── main.c             hand-written argument parser, input reading, exit statuses
├── test_unidiff.c     dependency-free harness (314 checks)
├── Makefile           build, test, run, clean
├── samples/
│   ├── sample.old.txt before
│   └── sample.new.txt after (two hunks, Korean text, blank line)
└── README.md
```

The split follows the questions a reader asks: *what is a line* (`ud_file`,
`ud_file_from_bytes`), *what changed* (`ud_build_script`), *how do changes group into hunks*
(`ud_build_summary`), *how is it printed* (`ud_render_*`), *how is it called* (`main.c`).

## Design notes

**Why LCS instead of a greedy scan.** A greedy scan picks the first equal line and produces
noisy diffs on repeated lines. An LCS table finds the longest run of lines that can stay
together, which is the shortest edit script. The suffix table is filled bottom-up so the
forward walk can choose between `dp[i+1][j]` (delete) and `dp[i][j+1]` (insert) without
recomputing anything. The tie-break — delete when the two are equal — is stated in the
specification, so all three languages produce the same alignment for inputs like `a b` vs
`b a`.

**Trim first, then table.** Common prefix and suffix lines belong to some optimal alignment
and matching them early is always safe; trimming them means a one-character change in a
5,000-line file needs a 1×1 table instead of a 25-million-cell one. The fixed
`UD_MAX_DP_CELLS = 16,000,000` cap is checked with an overflow-safe 64-bit product and a clear
input error is printed instead of an allocation failure.

**Byte slices are enough.** After validation the file is valid UTF-8, so `\r` (0x0D) and `\n`
(0x0A) can only appear as themselves; splitting the bytes on them is exact and every line is a
pointer and a length into the owned buffer. Comparing lines is `memcmp` plus the `newline` flag,
and `\ No newline at end of file` falls out of that flag for `-`, `+` and context lines alike.

**Explicit ownership.** Every allocation has an owner: `ud_buffer` for output, `ud_file` for
the file bytes, name and line array, `ud_script` for operations, `ud_summary` for hunks. Ops
point into their file's line array, so the caller frees the script before the files — the
order `main.c` and the tests keep to, and every free resets its pointer.

**Hunk merging matches GNU diff.** With context 3, two changes separated by six unchanged
lines share a window boundary and merge into one hunk; seven unchanged lines split them. That
is exactly the condition `next_start <= end` on script indices, and the tests pin both sides of
the boundary for context 0, 1 and 3.

**One parser for the command line too.** The argument parser is hand-written: three
implementations of a specification should accept the same arguments and print the same usage
and error messages byte for byte.

## Commands

```bash
cd c/day-007-unified-diff
make                                                          # build ./unidiff
make run                                                      # diff the samples
./unidiff samples/sample.old.txt samples/sample.new.txt
./unidiff --stats samples/sample.old.txt samples/sample.new.txt
./unidiff --json samples/sample.old.txt samples/sample.new.txt
./unidiff -U 1 samples/sample.old.txt samples/sample.new.txt
printf 'a\nb\nc\n' | ./unidiff - samples/sample.old.txt
make test                                                     # 314 harness checks
make clean                                                    # remove the binaries
```

## Example output

```
$ ./unidiff samples/sample.old.txt samples/sample.new.txt
--- samples/sample.old.txt
+++ samples/sample.new.txt
@@ -1,7 +1,7 @@
 # Daily Projects
-Day 006: expression evaluator
-- exact fixed-point arithmetic
-- precedence climbing
+Day 007: unified diff generator
+- line-by-line LCS comparison
+- unified diff hunks with context
 - variables and powers
 - strict UTF-8 input
 - JSON report
@@ -10,6 +10,6 @@
 ## Notes
 The parser builds a tree before evaluation.
 Errors carry line and column.
-Everything is tested by hand.
+Everything is covered by automated tests.
 Korean: 안녕하세요
 The end

$ ./unidiff --stats samples/sample.old.txt samples/sample.new.txt
old           samples/sample.old.txt
new           samples/sample.new.txt
identical     no
context       3
oldLines      15
newLines      15
added         4
removed       4
unchanged     11
hunks         2
  hunk 1  @@ -1,7 +1,7 @@  added 3 removed 3
  hunk 2  @@ -10,6 +10,6 @@  added 1 removed 1
```

## Tests

314 harness checks with no dependency outside the C standard library: the growable buffer,
strict UTF-8 validation (BOM, Korean and emoji, invalid continuation, truncated, overlong,
surrogate, bad byte after Korean text), every line terminator and newline-flag case, reading
files and standard input including error messages, the LCS table and its limit, edit scripts
including prefix/suffix trimming, the delete-first tie-break and repeated lines, hunk header
numbers and merge boundaries for context 0, 1, 3 and large values, and the exact bytes of the
diff, stats and JSON renderers. The build is warning-free with
`-std=c11 -Wall -Wextra -Wpedantic` and clean under `-fsanitize=undefined`.

```
$ make test
./test_unidiff
314 checks passed.
```
