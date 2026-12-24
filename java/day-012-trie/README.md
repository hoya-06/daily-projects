# Day 012 — character trie / prefix tree from scratch over Unicode code points (Java)

A command-line runner for a **trie (prefix tree)** implemented from scratch over **Unicode
code points**. Each node keeps its children in a sorted `ArrayList` of `(codePoint, child)`
edges — no `HashMap`, no library tree — so lookup, insertion, pruning and every traversal
(pre-order `dump`, ordered `keys`, `words`) are deterministic and identical across Python,
Java and C. A small operation script drives the trie — `insert W`, `contains W`,
`startsWith P`, `count P`, `delete W`, `keys P`, `longestPrefix T`, `build W ...`, `size`,
`nodes`, `height`, `empty`, `clear`, `dump` — with subtree word counts, bottom-up pruning on
delete and the character steps examined by each walk counted and reported byte for byte.

This is the fifth day of Week 2 (core data structures from scratch). Nodes store a subtree
word count so `count PREFIX` is just a walk down the prefix, and `delete` repairs the tree
bottom-up: after removing a word, every node that no longer leads to any word is detached
and counted in `prunedNodes`. Keys are ordered by **Unicode code point** — Java compares code
points explicitly (`codePointAt`/`charCount`) because `String.compareTo` orders UTF-16 code
units, which would put emoji below U+E000. Inputs are strict UTF-8 (one leading BOM ignored,
invalid bytes reported with their byte offset), LF, CRLF and bare CR all end a line, and the
three implementations print byte-identical output; that equality is checked with `cmp` over
307 cases covering output, stats and JSON, insertion/duplicates, deletes and pruning,
`keys`/`count`/`startsWith`/`longestPrefix`, bulk `build`, stress scripts (200 words,
300-character chain, 80-command churn, 60 Unicode words), Korean, emoji, U+E000 and NUL
words and prefixes, BOM and line endings, every syntax and runtime error with its position,
invalid UTF-8, standard input and the CLI.

This is the Java implementation of Day 012.

## Features

- **Character trie over Unicode code points**: every node holds a sorted `ArrayList<Edge>` of
  `(codePoint, child)` pairs, a `terminal` flag and a `wordCount` (number of stored words in
  its subtree, including itself). There is no `HashMap` anywhere in the structure;
  `findEdge` scans the small sorted list and returns the matching index or the insertion
  position, so children always stay in code-point order.
- **The root always exists** and counts as one node: an empty trie has `nodes == 1` and
  `height() == 0`. Words are never empty (a word is one non-blank script token), so the root
  is never the end of a word.
- **Insert and duplicates**: `insert W` creates missing nodes along `W` — each code point
  examined is one `charsVisited` step — and marks the end node terminal, refreshing
  `wordCount` along the path. Inserting a word already stored counts `duplicates` and changes
  nothing else.
- **Exact queries**: `contains W` is true only when the full path exists and its end node is
  terminal; `startsWith P` is true when the path exists (every live node leads to a word);
  `count P` prints the subtree word count (`0` when the path is missing).
- **Ordered listing**: `keys P` prints every stored word beginning with `P` in Unicode
  code-point order as `[w1, w2]` (`[]` when none): the word equal to `P` first if terminal,
  then each child subtree in ascending code point.
- **Longest prefix**: `longestPrefix T` walks `T` and remembers the deepest terminal node on
  the way, printing the longest stored word that is a prefix of `T`; when none matches it is
  a runtime error `no stored word is a prefix of 'T'.`.
- **Delete with bottom-up pruning**: `delete W` clears the end node's terminal flag,
  decrements `wordCount` along the path, then detaches the first node on the path whose count
  reached zero (its whole subtree is dead) and counts every removed node in `prunedNodes`. A
  word that is a prefix of other words keeps its node; `word 'W' not found.` when absent.
- **Bulk build**: `build W ...` takes one or more words, clears the trie (root remains,
  counters kept) and inserts the words in order, so attempts, duplicates and character steps
  count exactly like `insert` commands.
- **Whole-trie views**: `size` (word count), `nodes` (live nodes including the root),
  `height` (longest stored word in code points), `empty`, `clear`, and `dump` — a pre-order
  tree dump below the root with two spaces of indent per edge, showing each edge's code
  point (`U+XXXX`), its character (C0 controls and DEL escaped as `\uXXXX`) and its subtree
  count, with `terminal` marked on word ends.
- **Counters written down**: `size`, `peakSize`, `nodes`, `peakNodes`, `height`,
  `operations`, `inserts`, `duplicates`, `deletes`, `prunedNodes`, `lookups`, `builds`,
  `charsVisited`.
- **Strict input handling**: invalid UTF-8 reported with the byte offset of the first bad
  sequence (via `CharsetDecoder` in `REPORT` mode); one leading U+FEFF dropped; LF, CRLF and
  bare CR end a line; errors carry `line N, column M` in code points. The whole script is
  parsed before anything runs, so a syntax error wins over an earlier runtime failure and a
  failed run prints no partial output.
- **Rich deterministic reports**: `--stats` key/value rows padded to 20 columns and `--json`
  with the same numbers; `words` lists every stored word in code-point order.
- **A clean CLI**: `--stats`, `--json`, `-h`/`--help`, and exit statuses `0` success, `2`
  usage or script error, `3` unreadable script or invalid UTF-8.
- **139 dependency-free checks** in a small in-process test harness (no JUnit needed).
- **Warning-free build** under `javac -encoding UTF-8 -Xlint:all`.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Script input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. The positional file may be `-` or omitted for standard input, named `<stdin>`. |
| **Lines** | A line ends at `\n`, `\r\n` or a bare `\r`. The terminator is not part of the line. A trailing terminator adds no empty line. Line and column numbers are 1-based; columns count code points. |
| **Blank and comment lines** | A line containing only spaces and tabs is blank. A line whose first non-blank character is `#` is a comment. There are no trailing comments: `#` inside a token is part of the token. |
| **Tokens** | Spaces and tabs separate tokens. `WORD`, `PREFIX` and `TEXT` are single non-blank tokens; they may be any other text (Korean, emoji, `#`, `=`, `,`, even NUL). |
| **Commands** | `insert W`, `contains W`, `startsWith P`, `count P`, `delete W`, `keys P`, `longestPrefix T`, `build W ...`, `size`, `nodes`, `height`, `empty`, `clear`, `dump`. |
| **Code-point order** | Unicode code point order, compared explicitly in Java with `codePointAt`/`Character.charCount` (UTF-16 order would put emoji below U+E000). |
| **Node model** | Every node has a sorted list of `(codePoint, child)` edges, a `terminal` flag and `wordCount` = number of terminal nodes in its subtree (including itself). The root is node 0 and always exists: an empty trie has `nodes == 1` and `height == 0`. |
| **insert W** | Walk the code points of `W` from the root: each code point is one `charsVisited` step; find the child edge (or splice a new edge and node into the sorted list). If the end node is already terminal: `duplicates++` and nothing else changes. Otherwise mark it terminal, increment `wordCount` on the root and every node along the path, and `size++`. `inserts++` on every attempt. Prints nothing. |
| **contains W** | Walk `W` (one `charsVisited` step per code point, including the code point whose edge is missing); `lookups++`. Prints `true` iff the path exists and the end node is terminal, else `false`. |
| **startsWith P** | Walk `P` the same way; `lookups++`. Prints `true` iff the path exists (a live node always has `wordCount > 0`), else `false`. |
| **count P** | Walk `P`; `lookups++`. Prints the end node's `wordCount`, or `0` when the path is missing. |
| **delete W** | Walk `W`; if an edge is missing or the end node is not terminal: runtime error `word 'W' not found.` (no counters change except the walk's `charsVisited`). Otherwise clear `terminal`, `size--`, `deletes++`, decrement `wordCount` on the root and every node along the path. Then walk down from the root again: the first node on the path whose `wordCount == 0` has its edge removed from its parent and its whole subtree detached; every detached node is counted in `prunedNodes` and subtracted from `nodes`. Prints nothing. |
| **keys P** | Walk `P` (`lookups++`, `charsVisited` per code point). Missing path prints `[]`. Otherwise emit all words in the subtree in pre-order — the word equal to `P` first when terminal, then children in ascending code point — as `[w1, w2]`. |
| **longestPrefix T** | Walk `T` (`lookups++`), counting each examined code point (including a failing one) in `charsVisited`, remembering the deepest node on the path that is terminal. If none was terminal: runtime error `no stored word is a prefix of 'T'.`. Otherwise print the matching prefix of `T` (in code points). |
| **build W ...** | One or more words. Clears the trie first (root remains, `nodes = 1`, `size = 0`, counters kept, nothing added to `prunedNodes`), `builds++`, then inserts the words in order exactly like `insert` commands (each word bumps `inserts`, maybe `duplicates`, and its code points add to `charsVisited`). Prints nothing. |
| **size / nodes / height / empty** | `size` prints the word count; `nodes` prints the live node count including the root; `height` prints the maximum depth in edges (the longest stored word's code-point length, `0` when empty); `empty` prints `true`/`false`. |
| **clear** | Removes every word and node except the root: `size = 0`, `nodes = 1`, `height = 0`; counters and peaks are kept. |
| **dump** | Pre-order traversal of the nodes below the root, children in ascending code point. Two spaces of indent per edge below the root's children, then `U+XXXX <display> (words=N[, terminal])`: the code point in uppercase hex (at least four digits), the character itself, or `\uXXXX` for C0 controls (`< 0x20`) and DEL (`0x7F`), and the subtree word count with `, terminal` on word ends. The root is not printed; an empty trie prints nothing. |
| **lookups** | One per `contains`, `startsWith`, `count`, `keys`, `longestPrefix` command. |
| **charsVisited** | One per code point examined while walking down from the root for `insert`, `contains`, `startsWith`, `count`, `delete`, `keys`, `longestPrefix` and each word of `build`. A walk that fails at a character counts that character too. Walking subtrees to enumerate `keys`, `dump`, `height` or the stats `words` costs nothing. |
| **peaks and operations** | `operations` counts executed commands. After each executed command, `peakSize` (initial 0) and `peakNodes` (initial 1, the root) are updated with the current `size` and `nodes`. |
| **Stats output** | Rows `size`, `peakSize`, `nodes`, `peakNodes`, `height`, `operations`, `inserts`, `duplicates`, `deletes`, `prunedNodes`, `lookups`, `builds`, `charsVisited`, `words`, keys padded to 20 columns then two spaces; `words` is `[w1, w2]` in code-point order (`[]` when empty). |
| **JSON output** | A pretty-printed object with the same fields; `words` is a one-line array of JSON strings in code-point order. Non-ASCII text is kept readable; only mandatory JSON escapes are used. |
| **Exit status** | 0 success; 2 usage error or script error (syntax, missing word, no prefix match); 3 unreadable script or invalid UTF-8. |

### Errors

Usage errors print `Error: <message>` followed by `Try 'trieops --help' for more information.`
and exit 2. Input errors print `Error: <message>` and exit 3. Script errors print
`Error: <name>: line N, column M: <message>` and exit 2, where `<name>` is the file path or
`<stdin>`.

| Message | Cause |
|---------|-------|
| `expected at most one input file, got N.` | More than one positional file |
| `unknown option '--x'.` | An option the program does not know |
| `options '--json' and '--stats' cannot be used together.` | Both output modes requested |
| `unknown command 'x'.` | Command name not in the command list (column of the command) |
| `<command> requires an argument.` | One-argument command with no argument (column after the command) |
| `build requires at least one argument.` | `build` with no words (column after the command) |
| `unexpected argument 'x'.` | Extra token (column of the extra token) |
| `word 'W' not found.` | `delete` for a word not stored (position of the command) |
| `no stored word is a prefix of 'T'.` | `longestPrefix` with no stored word matching (position of the command) |
| `cannot read 'path': No such file or directory` | Unreadable or missing file (or a directory) |
| `'name' is not valid UTF-8 (byte offset N).` | Invalid UTF-8, offset in bytes from the start of the input |

## Project layout

```
day-012-trie/
├── src/
│   ├── Main.java           entry point (UTF-8 streams, System.exit)
│   ├── Cli.java            hand-written argument parser, exit statuses, messages
│   ├── SourceReader.java   bytes → strict UTF-8 → lines (LF / CRLF / bare CR)
│   ├── ScriptParser.java   lines → typed operations with code-point columns
│   ├── Op.java             one parsed operation (kind, line, column, word/words)
│   ├── Engine.java         executing operations, collecting outputs and statistics
│   ├── RunResult.java      everything a finished run reports
│   ├── Report.java         stats and JSON renderers
│   ├── Trie.java           Node/Edge, sorted-edge trie, counters, pruning, keys, dump
│   ├── TrieException.java  missing word / no prefix match inside the trie
│   ├── ScriptException.java / InputException.java
│   └── TrieOpsTest.java    dependency-free test harness (139 checks)
├── samples/
│   └── sample.trie         inserts, queries, longest prefix, dump, deletes, build, unicode
├── Makefile                build / run / test / clean
├── run.sh                  compile and run in one step
└── README.md
```

## Design notes

**Sorted edge lists, not hash maps.** Each node's children live in an `ArrayList<Edge>` kept
sorted ascending by code point. `findEdge(node, cp)` scans that small list once and returns
the matching index or the insertion position, and `node.edges.add(index, new Edge(cp, child))`
splices a new edge into place. That single choice gives the same tree shape, the same
traversal order and the same counters as the Python and C versions.

**Code points, not UTF-16 units.** `Trie` never indexes a `String` by `char` alone. Every
loop reads `codePointAt(index)` and advances by `Character.charCount(cp)`; `displayChar`
builds a code point string with `Character.toChars`, and `formatCodePoint` prints
`U+%04X` (at least four hex digits, five for supplementary characters such as U+1F44B).
`longestPrefix` remembers the UTF-16 index after each terminal node so the answer is
`text.substring(0, best)` — always on a code-point boundary.

**Subtree word counts make prefix queries cheap and pruning simple.** Every node stores
`wordCount`, the number of terminal nodes below it (including itself). Insert increments it
along the path; delete decrements it along the path; `count P` is a single walk; pruning
only has to inspect the path: the first node whose count hits zero cannot have any live
descendant, so its whole subtree is dead. Detaching that one edge and counting the subtree
nodes updates `nodes` and `prunedNodes` in one go, and root stays alive with count `size`.

**A second walk for bookkeeping is not a counted operation.** Insert walks once to find or
create nodes (counting `charsVisited`), then walks the now-existing path again to bump
`wordCount`; delete walks to verify, walks to decrement, and walks once more to find the
first dead node. Those bookkeeping walks do not touch `charsVisited` — the counter is
defined as the code points examined while following the query word from the root.

**Iterative traversals everywhere.** `keys`, `dump`, `height` and subtree counting use
explicit `ArrayList` stacks (no recursion), so a 2,000-character word or a 300-step chain
runs in flat loops. `collect` keeps a `StringBuilder path` and records how many UTF-16
units each frame appended, so it can truncate the path when a subtree frame is popped.

**`build` is "clear, then insert".** Replacing the contents matches Day 011's `build`: the
old nodes are dropped (and left to the garbage collector) without counting them as pruned,
the root survives, and each listed word goes through the same insert path — so `inserts`,
`duplicates` and `charsVisited` stay truthful for a script that uses both commands.

**One parser for the command line too.** The argument parser is hand-written, for the same
reason as the previous days: three implementations of a specification should accept the
same arguments and print the same usage and error messages byte for byte. `Main` wraps both
streams in UTF-8 `PrintStream`s regardless of the platform default charset.

## Running

```bash
cd java/day-012-trie
make build                                    # javac -encoding UTF-8 -Xlint:all into out/
make run                                      # runs samples/sample.trie
make test                                     # runs TrieOpsTest
java -cp out Main --stats samples/sample.trie
java -cp out Main --json samples/sample.trie
printf 'insert cat\nkeys c\n' | java -cp out Main
./run.sh samples/sample.trie                  # compile-and-run helper
make clean
```

Needs a JDK 17 or newer; no external dependencies.

## Example output

All three implementations print exactly the same bytes for the same input:

```
$ java -cp out Main samples/sample.trie
8
21
11
true
false
true
false
true
true
false
4
5
5
0
[app, apple, application, apply]
[app, apple, application, apply, apt]
[]
application
apple
안녕하세요
U+0061 a (words=5)
  U+0070 p (words=5)
    U+0070 p (words=4, terminal)
      U+006C l (words=3)
        U+0065 e (words=1, terminal)
        U+0069 i (words=1)
          U+0063 c (words=1)
            U+0061 a (words=1)
              U+0074 t (words=1)
                U+0069 i (words=1)
                  U+006F o (words=1)
                    U+006E n (words=1, terminal)
        U+0079 y (words=1, terminal)
    U+0074 t (words=1, terminal)
U+C548 안 (words=2)
  U+B155 녕 (words=2, terminal)
    U+D558 하 (words=1)
      U+C138 세 (words=1)
        U+C694 요 (words=1, terminal)
U+1F44B 👋 (words=1, terminal)
2
[app, apply]
7
3
[]
4
[car, card, care, cat]
4
4
[car, card, care]
U+0063 c (words=3)
  U+0061 a (words=3)
    U+0072 r (words=3, terminal)
      U+0064 d (words=1, terminal)
      U+0065 e (words=1, terminal)
true
0
1
0
```

```
$ java -cp out Main --stats samples/sample.trie
size                  0
peakSize              8
nodes                 1
peakNodes             21
height                0
operations            54
inserts               14
duplicates            1
deletes               6
prunedNodes           15
lookups               23
builds                1
charsVisited          153
words                 []
```

```
$ java -cp out Main --json samples/sample.trie
{
  "size": 0,
  "peakSize": 8,
  "nodes": 1,
  "peakNodes": 21,
  "height": 0,
  "operations": 54,
  "inserts": 14,
  "duplicates": 1,
  "deletes": 6,
  "prunedNodes": 15,
  "lookups": 23,
  "builds": 1,
  "charsVisited": 153,
  "words": []
}
```

```
$ printf 'insert cat\n  delete car\n' | java -cp out Main
Error: <stdin>: line 2, column 3: word 'car' not found.

$ printf 'insert 안녕\nlongestPrefix 안\n' | java -cp out Main
Error: <stdin>: line 2, column 1: no stored word is a prefix of '안'.
```

## Tests

```bash
cd java/day-012-trie
make test
```

139 checks in a single in-process harness (`src/TrieOpsTest.java`) — a tiny assertion
runner replaces JUnit so a bare JDK is enough. The process exits with status 1 if anything
fails and prints `passed: 139` / `all checks passed` otherwise.

| Group | Covers |
|-------|--------|
| basic / deletion / clear-build / longest-prefix / dump / counter | node sharing, duplicates, every query, pruning counts, `clear`, `build`, `height`, `dump` (controls, Korean, emoji), counter rules |
| randomized / stress | 400 random operations against a code-point-ordered `TreeSet` reference model (size, nodes, `keys`), 200-word stress, 2,000-character word |
| source / parser | strict UTF-8 offsets, BOM, LF/CRLF/CR, every command, comments, inline `#`, code-point columns, every syntax error |
| engine / report | outputs, peaks, operations, runtime errors with positions, stats padding and order, JSON escaping (quotes, backslash, controls, NUL), readable Korean |
| CLI | argument parsing, help, stdin/file, flags, exit statuses 0/2/3, missing file, directory, invalid UTF-8 |

`javac -encoding UTF-8 -Xlint:all` compiles the whole project without warnings.

The three implementations are cross-checked with `cmp` on 307 cases — stdout, stderr and
exit status for operation output, `--stats`, `--json`, insert/duplicate/delete/prune cases,
`keys`/`count`/`startsWith`/`longestPrefix`, bulk `build`, stress scripts, Korean, emoji,
U+E000 and NUL words and prefixes, CRLF, bare CR, BOM, every syntax and runtime error,
invalid UTF-8, missing files, directories, standard input and CLI usage — and all 307 are
byte-identical.
