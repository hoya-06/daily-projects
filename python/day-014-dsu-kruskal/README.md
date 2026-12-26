# Day 014 — disjoint set union (union-find) + Kruskal minimum spanning tree (Python)

A command-line runner for a **disjoint set union (union-find)** built from scratch on two
integer arrays — `parent` and `size` — with **iterative path compression** and **union by
size**, plus **Kruskal's minimum spanning tree** whose edge ordering comes from a
**hand-written stable bottom-up merge sort** — no library sort, no library heap, no library
graph. Vertices are indexed by their position in a vertex array that grows in insertion
order; every tie (which root stays root on equal sizes, how equal-weight edges are ordered)
is broken by one deterministic rule, so the forest, the output and every counter come out
byte-identical in Python, Java and C.

A small operation script drives the structure — `add V`, `union A B`, `find A`, `same A B`,
`size A`, `components`, `edge U V W`, `mst`, `dump`, `clear` — with `--stats`, `--json` and
exit statuses `0` / `2` / `3`.

This closes out the Week 2–3 core data structures from scratch block. Weights are
non-negative signed 64-bit integers (`0` to `9223372036854775807`), validated by the parser
before the script runs; Kruskal adds accepted weights with checked 64-bit addition so an
overflow is a clean runtime error. Names are ordered by **Unicode code point** (Python `str`
order; Java compares code points explicitly; C compares UTF-8 bytes, which preserve
code-point order and keep embedded NUL distinct). Inputs are strict UTF-8 (one leading BOM
ignored, invalid bytes reported with their byte offset), LF, CRLF and bare CR all end a
line, and the three implementations print byte-identical output; that equality is checked
with `cmp` over 499 cases covering output, stats and JSON, every operation, tie-breaks, path
compression, connected and disconnected graphs, zero and maximum weights, overflow, stress
scripts (600-vertex chain and union chain, a 200-vertex / 600-edge random graph, 128-vertex
path-compression stress), Korean, emoji, U+E000 and NUL vertex names, BOM and line endings,
every syntax and runtime error with its position, invalid UTF-8, standard input and the CLI.

This is the Python implementation of Day 014.

## Features

- **Union-find from scratch**: `parent[i]` and `size[i]` arrays indexed by **vertex index**
  (the order vertices were added: vertex `0` is the first `add`). There is no `dict`, `set`,
  `sorted`, `heapq` or library graph anywhere in the structure.
- **Iterative find with full path compression**: walks up to the root counting parent hops
  (`findSteps`), then re-links every visited node straight onto the root counting each
  re-linked pointer (`pathCompressions`). No recursion, so a long chain cannot overflow the
  call stack. `finds` counts every call to the routine.
- **Union by size with a deterministic tie-break**: the smaller set's root becomes a child of
  the larger set's root; when the sizes are equal the root with the **smaller vertex index**
  stays root, whatever order the two arguments were given in. A union inside one set changes
  nothing and is counted in `noops` instead of `unions`.
- **Queries**: `find A` (canonical root name), `same A B` (`true`/`false`), `size A`
  (component size), `components` (`[[a, b], [c]]` — members in code-point order, components
  ordered by their smallest member), `dump` (a read-only view of the arrays).
- **Edge records**: `edge U V W` requires both vertices to exist, rejects self-loops
  (`self-loop on 'U' is not allowed.`), and stores the edge normalised so the code-point
  smaller endpoint comes first — the edge always prints as `u-v(w)`. Parallel edges are kept
  in insertion order.
- **Kruskal from scratch**: `mst` copies the edge list, sorts the copy with a hand-written
  **stable bottom-up iterative merge sort** keyed by `(weight, min(u, v), max(u, v))` in
  code-point order (counting one `comparison` per edge-key comparison), and runs Kruskal's
  rule over the sorted copy with a **fresh** DSU (`parent[i] = i, size[i] = 1`). The
  interactive DSU is never touched: `mst` changes no parent or size and moves no find
  counter. Every recorded edge is examined (`edgesExamined`); an edge joining two different
  sets is accepted (`edgesAccepted`) and its weight added with checked 64-bit addition
  (`total weight overflow on edge 'u-v'.` above 9223372036854775807).
- **One-line MST report**: `[a-b(1), b-c(2)] = 3` in accepted order, with
  ` (disconnected: K components)` appended when the forest does not span every vertex (the
  number is the vertices minus the edges accepted in that run).
- **`lastMstWeight`**: the total weight of the last `mst` run; shown as `-` in `--stats` and
  `null` in `--json` before the first `mst` and again after `clear`.
- **Counters written down**: 17 of them — `vertices`, `peakVertices`, `edges`,
  `componentCount`, `operations`, `adds`, `unions`, `noops`, `finds`, `findSteps`,
  `pathCompressions`, `mstRuns`, `sorts`, `comparisons`, `edgesExamined`, `edgesAccepted`,
  `lastMstWeight`.
- **Strict input handling**: invalid UTF-8 reported with the byte offset of the first bad
  sequence; one leading U+FEFF dropped; LF, CRLF and bare CR end a line; errors carry
  `line N, column M` in code points. The whole script is parsed before anything runs, so a
  syntax error wins over an earlier runtime failure and a failed run prints no partial
  output.
- **Rich deterministic reports**: `--stats` key/value rows padded to 20 columns and `--json`
  with the same numbers.
- **A clean CLI**: `--stats`, `--json`, `-h`/`--help`, and exit statuses `0` success,
  `2` usage or script error, `3` unreadable script or invalid UTF-8.
- **165 `unittest` tests** across five modules.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Script input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. The positional file may be `-` or omitted for standard input, named `<stdin>`. |
| **Lines** | A line ends at `\n`, `\r\n` or a bare `\r`. The terminator is not part of the line. A trailing terminator adds no empty line. Line and column numbers are 1-based; columns count code points. |
| **Blank and comment lines** | A line containing only spaces and tabs is blank. A line whose first non-blank character is `#` is a comment. There are no trailing comments: `#` inside a token is part of the token. |
| **Tokens** | Spaces and tabs separate tokens. Every vertex argument is a single non-blank token; it may be any other text (Korean, emoji, `#`, quotes, even NUL). |
| **Commands** | `add V`, `union A B`, `find A`, `same A B`, `size A`, `components`, `edge U V W`, `mst`, `dump`, `clear`. |
| **Weights** | `W` is a non-negative decimal integer of at most 9223372036854775807 (2^63 - 1). Leading zeros are allowed; a sign, decimal point or any other character is a syntax error at the column of `W`: `invalid weight 'W': expected a non-negative integer.`; a value above the maximum is `invalid weight 'W': exceeds 9223372036854775807.`. |
| **Code-point order** | Unicode code point order. Python `str` order, explicit code-point comparison in Java, UTF-8 byte comparison in C (which preserves code-point order and uses explicit lengths so embedded NUL stays distinct). |
| **Vertex model** | Vertices live in an array in **insertion order**; a vertex's **index** is its position there. Everything — parent, size, the tie-break — is indexed by that index. Names are looked up by a linear scan over the vertex array. |
| **add V** | Adds `V` as a singleton set: `parent[i] = i`, `size[i] = 1`, `componentCount++`, `adds++`. If `V` already exists: runtime error `vertex 'V' already exists.` (nothing changes). Prints nothing. |
| **Missing vertices** | `union`, `find`, `same`, `size` and `edge` require their vertices to exist; a missing one is the runtime error `vertex 'V' does not exist.` at the command's position, checking the first argument before the second. Nothing is auto-created. |
| **find (the routine)** | Iterative and counted. `finds++`. Walk from the vertex up to the root counting one `step` per parent link (`findSteps += steps`). Then walk again from the vertex and set every visited node's parent straight to the root, counting each link actually changed (`pathCompressions++`). A vertex at depth 1 needs no re-link. Returns the root index. |
| **find A** | `find` the vertex and print the root's name. |
| **union A B** | `find` both vertices (two counted finds). If the roots are equal: `noops++`, nothing else. Otherwise attach by size: the smaller set's root becomes a child of the larger set's root; if the sizes are equal the root with the **smaller vertex index** stays root. `size[keep] += size[lose]`, `unions++`, `componentCount--`. Prints nothing. |
| **same A B** | `find` both vertices (two counted finds). Prints `true` iff the roots are equal. |
| **size A** | `find` the vertex (one counted find) and print `size[root]`, the number of vertices in its set. |
| **components** | Calls the counted `find` once per vertex in vertex-index order (its compression shows up in the find counters). Prints `[[a, b], [c]]`: members of each component in code-point order, components ordered by their smallest member. `[]` when the vertex array is empty. |
| **edge U V W** | Requires `U` then `V` to exist. `U == V` is the runtime error `self-loop on 'U' is not allowed.`. Records the undirected edge with its endpoints normalised to code-point order (`names[u] < names[v]`), so `edge b a 5` and `edge a b 5` print as `a-b(5)`. Parallel edges are allowed and kept in insertion order. Prints nothing. |
| **mst** | `mstRuns++`, `sorts++`. Copy the recorded edges and sort them with the hand-written stable merge sort by `(weight, names[u], names[v])` in code-point order (`comparisons` counts each edge-key comparison). Run Kruskal on a fresh DSU over the current vertices (`parent[i] = i`, `size[i] = 1`, same union-by-size and compression rules, **not** counted in the interactive find counters). For each sorted edge: `edgesExamined++`; an edge whose endpoints are already in one fresh set is skipped; otherwise, if `total > 9223372036854775807 - weight`: runtime error `total weight overflow on edge 'u-v'.` (checked before the edge is accepted); else accept it (`edgesAccepted++`, `total += weight`, union in the fresh DSU). At the end `lastMstWeight = total` and the line is printed: `[a-b(1), b-c(2)] = 3` — accepted edges in accepted order, then ` = total` — with ` (disconnected: K components)` appended when there are at least 2 vertices and `accepted < vertices - 1`, where `K = vertices - accepted` for this run. With 0 or 1 vertices the forest is `[] = 0`. Prints one line with a newline. |
| **Sort order and stability** | Bottom-up iterative merge sort: widths 1, 2, 4, …; each pass merges pairs of runs `[start, start+width)` and `[start+width, start+2*width)`; a run with no right half is copied without comparisons. The right run is taken only when its key is **strictly** smaller than the left run's, so equal keys keep their insertion order. One `comparison` is counted per key comparison made while both runs are non-empty; the test that ends a merge is not a key comparison. |
| **dump** | Read-only: walks parent pointers without compressing and without counting anything. One line per vertex in **vertex-index (insertion) order**: `name: parent=P, size=S, root=R`, where `P` and `R` are names and `S` is the size of the vertex's component (the same for every member). An empty vertex array prints nothing. |
| **clear** | Drops vertices, edges, DSU arrays, `componentCount` and `lastMstWeight` (so `lastMstWeight` shows `-`/`null` again). Cumulative counters are kept. |
| **adds / unions / noops** | `adds` — successful `add` commands. `unions` — `union` commands that merged two sets. `noops` — `union` commands where both vertices were already in one set (so `unions + noops` is the number of `union` commands). |
| **finds / findSteps / pathCompressions** | Counted only for the interactive DSU: `find` does 1 find, `same` and `union` 2, `size` 1, `components` one per vertex. `mst`'s fresh DSU is not counted. `findSteps` counts parent links followed on the way up; `pathCompressions` counts parent links re-pointed straight onto a root. |
| **mstRuns / sorts / comparisons** | `mstRuns` — `mst` commands. `sorts` — merge sorts performed (one per `mst`, even for 0 or 1 edges). `comparisons` — edge-key comparisons made by those sorts, accumulated over runs. |
| **edgesExamined / edgesAccepted / lastMstWeight** | `edgesExamined` — edges examined across all `mst` runs (every recorded edge, including cycle-closing ones). `edgesAccepted` — edges accepted across all `mst` runs. `lastMstWeight` — total weight of the last `mst` run (`-` / `null` before one and after `clear`). |
| **operations / peaks** | `operations` counts executed commands (including queries, `dump`, `clear`). After each executed command, `peakVertices` (initial 0) is updated with the current vertex count. |
| **Stats output** | Rows `vertices`, `peakVertices`, `edges`, `componentCount`, `operations`, `adds`, `unions`, `noops`, `finds`, `findSteps`, `pathCompressions`, `mstRuns`, `sorts`, `comparisons`, `edgesExamined`, `edgesAccepted`, `lastMstWeight`, keys padded to 20 columns then two spaces. |
| **JSON output** | A pretty-printed object with the same 17 fields; `lastMstWeight` is a number or `null`. Both reports are ASCII. |
| **Exit status** | 0 success; 2 usage error or script error (syntax, runtime); 3 unreadable script or invalid UTF-8. |

### Errors

Usage errors print `Error: <message>` followed by `Try 'dsuops --help' for more information.`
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
| `<command> requires N arguments.` | Multi-argument command with too few arguments (column after the command) |
| `unexpected argument 'x'.` | Extra token (column of the extra token) |
| `invalid weight 'W': expected a non-negative integer.` | `edge` weight that is not decimal digits (column of the weight) |
| `invalid weight 'W': exceeds 9223372036854775807.` | `edge` weight above 2^63 - 1 (column of the weight) |
| `vertex 'V' already exists.` | `add` for an existing vertex (position of the command) |
| `vertex 'V' does not exist.` | `union`, `find`, `same`, `size` or `edge` naming a missing vertex (position of the command) |
| `self-loop on 'U' is not allowed.` | `edge U U W` (position of the command) |
| `total weight overflow on edge 'u-v'.` | Kruskal total would exceed 9223372036854775807 (position of the `mst` command) |
| `cannot read 'path': No such file or directory` | Unreadable or missing file (or a directory) |
| `'name' is not valid UTF-8 (byte offset N).` | Invalid UTF-8, offset in bytes from the start of the input |

## Project layout

```
day-014-dsu-kruskal/
├── dsuops/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m dsuops
│   ├── errors.py       UsageError / InputError / ScriptError / DsuError
│   ├── dsu.py          DisjointSetUnion: parent/size arrays, iterative find, union by size,
│   │                   edge records, hand-written merge sort, Kruskal, dump
│   ├── script.py       bytes → strict UTF-8 → lines → parsed operations with positions and weights
│   ├── engine.py       executing operations, collecting outputs and statistics
│   ├── report.py       stats and JSON renderers
│   └── cli.py          hand-written argument parser, exit statuses, messages
├── samples/
│   └── sample.dsu      DSU operations, Kruskal trees, a disconnected forest, Unicode, clear
├── tests/              test_dsu, test_script, test_engine, test_report, test_cli
└── README.md
```

The split follows the questions a reader asks: *what does the structure do* (`dsu`), *what is
a script* (`script`), *what happens when it runs* (`engine`), *how is it printed* (`report`),
*how is it called* (`cli`).

## Design notes

**Two arrays, one forest.** The whole structure is `parent` and `sizes` — two plain lists
indexed by vertex index — plus the vertex name list and the recorded edge list. Vertices are
appended in insertion order, so an index never changes and parent links stay valid forever;
`_lookup` is a linear scan over the names (there is no hash map on purpose). Every tie is
resolved by vertex index, which only depends on the script, so the forest shape — and hence
`findSteps` and `pathCompressions` — is the same in all three languages.

**Find, twice.** `_find` first walks to the root counting steps, then walks again setting
every visited node's parent to the root. Splitting the two walks keeps the compression pass a
simple loop instead of a stack, and a vertex already at depth 1 is left alone: its parent
already equals the root, so nothing is counted in `pathCompressions`. `finds` is bumped at the
top of `_find`, so `same` and `union` each account for two finds, `size` for one, and
`components` for one per vertex.

**Union by size, smaller index wins a tie.** When `sizes[left] < sizes[right]` (or the sizes
are equal and `right < left`) the right root is kept; otherwise the left root is kept. That
single comparison is what makes `union a b` and `union b a` produce identical forests. A union
whose roots match is a no-op and counted separately so `unions + noops` still equals the
number of `union` commands.

**Edges are normalised when recorded.** `add_edge` looks both endpoints up, rejects a
self-loop, then swaps them if the second name is code-point smaller — so `u` is always the
smaller name and the edge key is simply `(weight, names[u], names[v])`. Parallel edges are
kept. Nothing about the interactive DSU changes when an edge is recorded: unions and edges are
deliberately independent, and `mst` makes that visible — it builds its own fresh DSU from the
current vertices and never looks at the interactive parent array.

**A stable merge sort with counted comparisons.** `_merge_sort` is bottom-up and iterative:
it keeps a source list and a target list, doubles the width each pass, and copies runs with
no right half without comparing anything. One comparison is counted per loop iteration where
both runs are non-empty — that is every key comparison performed. Taking the right run only
when it is strictly smaller (`_edge_before(right, left)`) makes the sort stable, which matters
for parallel edges with the same weight: they are accepted in insertion order, so the first
one wins.

**Overflow is an error, not a wrap.** Accepted weights are summed into `total` with a check
`total > MAX_WEIGHT - weight` before the edge is accepted and unioned. A total that is
exactly 9223372036854775807 is allowed; one more is the runtime error
`total weight overflow on edge 'u-v'.` at the `mst` command. Cycle-closing edges never add
their weight, so a huge weight on an edge that closes a cycle does not overflow.

**Dump without side effects.** `dump` exists to show the raw arrays. Calling the real `find`
would compress paths and move counters — so `dump_lines` only walks parent pointers and reads
the root's size. That is why a `dump` straight after a union can still show an intermediate
parent, while `components` (which does call the counted find) flattens the tree. This
difference is deliberate and documented in the specification table.

**Weight validation is parsing.** The weight is part of the command syntax, so the parser
checks it before anything runs: ASCII digits only, accumulated with an overflow check against
2^63 - 1, and errors point at the weight token's column in code points.

**One parser for the command line too.** The argument parser is hand-written rather than
`argparse`, for the same reason as the previous days: three implementations of a
specification should accept the same arguments and print the same usage and error messages
byte for byte.

## Running

```bash
cd python/day-014-dsu-kruskal
python3 -m dsuops samples/sample.dsu            # operation output
python3 -m dsuops --stats samples/sample.dsu    # statistics summary
python3 -m dsuops --json samples/sample.dsu     # JSON report
printf 'add a\nadd b\nedge a b 3\nmst\n' | python3 -m dsuops   # standard input
python3 -m dsuops --help
python3 -m unittest -v                          # tests
```

## Example output

```
$ python3 -m dsuops samples/sample.dsu
a
true
false
a
3
[[a, b, c], [d], [e], [f]]
[[a, b, c, d, e], [f]]
5
a: parent=a, size=5, root=a
b: parent=a, size=5, root=a
c: parent=a, size=5, root=a
d: parent=a, size=5, root=a
e: parent=a, size=5, root=a
f: parent=f, size=1, root=f
5
[a-d(0), a-c(1), b-c(2), d-e(2), e-f(3)] = 8
[a-d(0), a-b(1), a-c(1), d-e(2), e-f(3)] = 7
[a-d(0), a-b(1), a-c(1), d-e(2), e-f(3), g-h(7)] = 14 (disconnected: 2 components)
f
a: parent=a, size=5, root=a
b: parent=a, size=5, root=a
c: parent=a, size=5, root=a
d: parent=a, size=5, root=a
e: parent=a, size=5, root=a
f: parent=f, size=1, root=f
g: parent=g, size=1, root=g
h: parent=h, size=1, root=h
[]
false
[[가, 안녕, 👋]]
3
안녕
[가-👋(2), 가-안녕(5)] = 7
```

```
$ python3 -m dsuops --stats samples/sample.dsu
vertices              3
peakVertices          8
edges                 2
componentCount        1
operations            56
adds                  13
unions                6
noops                 1
finds                 43
findSteps             17
pathCompressions      1
mstRuns               4
sorts                 4
comparisons           66
edgesExamined         32
edgesAccepted         18
lastMstWeight         7
```

```
$ python3 -m dsuops --json samples/sample.dsu
{
  "vertices": 3,
  "peakVertices": 8,
  "edges": 2,
  "componentCount": 1,
  "operations": 56,
  "adds": 13,
  "unions": 6,
  "noops": 1,
  "finds": 43,
  "findSteps": 17,
  "pathCompressions": 1,
  "mstRuns": 4,
  "sorts": 4,
  "comparisons": 66,
  "edgesExamined": 32,
  "edgesAccepted": 18,
  "lastMstWeight": 7
}
```

```
$ printf 'add 가\nadd 가\n' | python3 -m dsuops
Error: <stdin>: line 2, column 1: vertex '가' already exists.

$ printf 'edge a b -1\n' | python3 -m dsuops
Error: <stdin>: line 1, column 10: invalid weight '-1': expected a non-negative integer.

$ printf 'add a\n  edge a a 1\n' | python3 -m dsuops
Error: <stdin>: line 2, column 3: self-loop on 'a' is not allowed.

$ printf 'add a\nadd b\nadd c\nedge a b 9223372036854775807\nedge b c 1\nmst\n' | python3 -m dsuops
Error: <stdin>: line 6, column 1: total weight overflow on edge 'a-b'.
```

## Tests

```bash
cd python/day-014-dsu-kruskal
python3 -m unittest -v
```

165 `unittest` tests across five modules:

| Module | Covers |
|--------|--------|
| `tests/test_dsu.py` | empty state and counters, `add` (duplicates, insertion order, Unicode/U+E000/emoji/NUL names), `find` counters, path compression on a depth-3 chain and a depth-2 tree, single-hop no-compression, `same`, `size`, union by size, index tie-break in both argument orders, noop unions, 64-vertex balanced merge depth, `components` order and compression, edge normalisation and rejection, parallel and zero-weight edges, MST lines (triangle, ties, disconnected, isolated, boundaries, overflow, overflow skipped on a cycle, Unicode), comparison counts for two/ reverse/ sorted/ odd/ equal inputs, stability, `dump` read-only, `clear` behaviour, randomized graphs against an independent reference Kruskal and randomized unions against the invariants |
| `tests/test_script.py` | strict UTF-8 decoding and byte offsets, BOM, LF/CRLF/CR splitting, every command, arity messages, weight parsing and its errors, comments, inline `#`, NUL and Unicode tokens, code-point columns |
| `tests/test_engine.py` | operation outputs, peaks, `operations`, runtime errors with positions, no partial output, syntax beating runtime, overflow position, Unicode names |
| `tests/test_report.py` | stats row order and padding, `-` for a missing `lastMstWeight`, JSON key order and `null`, escaping, round-trip through `json` |
| `tests/test_cli.py` | argument parsing, help, stdin/file input, stats and JSON flags, exit statuses 0/2/3, missing file, directory, invalid UTF-8, `--` separator |

`python3 -m unittest -q` reports `Ran 165 tests ... OK`.

The three implementations are cross-checked with `cmp` on 499 cases — stdout, stderr and
exit status for operation output, `--stats`, `--json`, every operation, tie-breaks, path
compression, connected and disconnected graphs, zero and maximum weights, overflow, stress
scripts, Korean, emoji, U+E000 and NUL vertex names, CRLF, bare CR, BOM, every syntax and
runtime error, invalid UTF-8, missing files, directories, special file names, standard input
and CLI usage — and all 499 are byte-identical. The C binary is also run under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.
