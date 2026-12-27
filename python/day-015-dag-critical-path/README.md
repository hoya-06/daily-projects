# Day 015 — DAG topological ordering + critical path (Python)

A command-line runner for a **directed weighted graph** (a DAG model) built from scratch —
sorted vertex array, binary-search lookup, adjacency lists in insertion order — with
**Kahn's algorithm** driven by a **hand-written array-backed binary min-heap** keyed by
Unicode code-point order, **cycle detection**, and a forward/backward **dynamic programming**
pass over the topological order for the **critical path** (earliest/latest times, slack,
total project duration, and the lexicographically smallest critical path). No library heap,
no library graph, no library sort, no external dependencies.

Vertices live in a sorted array (Unicode code-point order), so a vertex's **index** is its
rank in code-point order; the heap stores vertex indices only and always emits the
code-point-smallest ready vertex. Every tie is broken by one deterministic rule, so the
topological order, the schedule, the critical path and every counter come out byte-identical
in Python, Java and C.

A small operation script drives it — `addVertex V`, `addEdge U V W`, `vertices`, `edges`,
`empty`, `toposort`, `schedule`, `criticalPath`, `dump`, `clear` — with `--stats`, `--json`
and exit statuses `0` / `2` / `3`. Weights are non-negative signed 64-bit integers (`0` to
`9223372036854775807`), validated by the parser before the script runs; the forward pass adds
weights with checked 64-bit addition so an overflow is a clean runtime error. Inputs are
strict UTF-8 (one leading BOM ignored, invalid bytes reported with their byte offset), LF,
CRLF and bare CR all end a line, columns are counted in code points, and the whole script is
parsed before anything runs.

The three implementations print byte-identical output; that equality is checked with `cmp`
over **499 cases** covering output, stats and JSON, diamonds, chains, disconnected graphs,
empty and single-vertex graphs, zero weights, parallel edges, tie-breaks, cycles of several
shapes, maximum weights and overflow, stress scripts (300-vertex chain, 200-vertex /
600-edge random DAG, 150 ready vertices, 16-vertex complete tie DAG, 120-vertex cycle),
Korean, emoji, U+E000 and NUL vertex names, BOM and line endings, every syntax and runtime
error with its position, invalid UTF-8, standard input and the CLI. The C binary is also run
under UBSan on every case.

This is the Python implementation of Day 015.

## Features

- **Graph from scratch**: a sorted list of vertices kept ascending by name in Unicode
  code-point order; a vertex is found by binary search and each vertex holds an adjacency
  list of outgoing edges `(neighbor name, weight)` in insertion order. There is no `dict`,
  `heapq`, `sorted` or library graph anywhere in the structure.
- **`addVertex V`** adds a vertex (`vertex 'V' already exists.` on a duplicate).
  **`addEdge U V W`** requires both endpoints to exist (the first endpoint is checked first:
  `vertex 'U' does not exist.`), rejects self-loops
  (`self-loop on 'U' is not allowed.`), and keeps **parallel edges** in insertion order.
  Nothing is auto-created.
- **Kahn's algorithm with a hand-written binary min-heap**: the array-backed min-heap of
  vertex indices pushes every in-degree-0 vertex, pops the smallest index (the
  code-point-smallest ready vertex) at every step, and decrements the in-degree of its
  successors, pushing each as it reaches zero. `heapPushes`, `heapPops` and `comparisons`
  count the work performed.
- **Cycle detection**: when fewer than `|V|` vertices are emitted, the run fails with
  `cycle detected: [u, v, ...].` listing the vertices still holding an in-degree above zero
  (which includes vertices downstream of the cycle), in code-point order.
- **Forward / backward DP**: `earliest[v] = max(0, max_{u->v}(earliest[u] + w))` with
  **checked 64-bit addition** (`earliest time overflow on edge 'U' -> 'V'.`),
  `totalDuration = max_v earliest[v]` (0 when empty),
  `latest[u] = min(totalDuration, min_{u->v}(latest[v] - w))`, `slack[v] = latest[v] - earliest[v]`.
- **`schedule`** prints one line per vertex in topological order:
  `name: earliest=E, latest=L, slack=S`. **`criticalPath`** prints `[a, b, c] = D`: the
  lexicographically smallest (by Unicode code point) critical path from a critical source
  (in-degree 0, slack 0) to a critical sink along **critical edges** (both endpoints slack 0
  and `earliest[U] + w == earliest[V]`).
- **Deterministic critical path**: the smallest critical source starts the path and at each
  step the smallest critical successor is chosen; every critical vertex with outgoing edges
  has at least one critical edge, so the walk always ends at a critical sink and its edge
  weights sum to the project duration.
- **Queries and view**: `vertices`, `edges`, `empty`, `dump` (`name: [n(w), ...]` one line
  per vertex in code-point order, adjacency in insertion order), `clear` (drops vertices,
  edges and the last-run results, keeps the cumulative counters).
- **Counters written down**: 16 fields in the reports — `vertices`, `peakVertices`, `edges`,
  `peakEdges`, `operations`, `adds`, `topoRuns`, `scheduleRuns`, `criticalRuns`,
  `heapPushes`, `heapPops`, `comparisons`, `edgesExamined`, `lastDuration`, `lastOrder`,
  `lastCriticalPath`.
- **Strict input handling**: invalid UTF-8 reported with the byte offset of the first bad
  sequence; one leading U+FEFF dropped; LF, CRLF and bare CR end a line; errors carry
  `line N, column M` in code points; the whole script is parsed before anything runs so a
  syntax error wins over an earlier runtime failure and a failed run prints no partial
  output.
- **Rich deterministic reports**: `--stats` key/value rows padded to 20 columns and `--json`
  with the same fields (name lists as one-line JSON arrays, non-ASCII kept readable).
- **A clean CLI**: `--stats`, `--json`, `-h`/`--help`, and exit statuses `0` success,
  `2` usage or script error, `3` unreadable script or invalid UTF-8.
- **149 `unittest` tests** across five modules.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Script input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. The positional file may be `-` or omitted for standard input, named `<stdin>`. |
| **Lines** | A line ends at `\n`, `\r\n` or a bare `\r`. The terminator is not part of the line. A trailing terminator adds no empty line. Line and column numbers are 1-based; columns count code points. |
| **Blank and comment lines** | A line containing only spaces and tabs is blank. A line whose first non-blank character is `#` is a comment. There are no trailing comments: `#` inside a token is part of the token. |
| **Tokens** | Spaces and tabs separate tokens. Every vertex argument is a single non-blank token; it may be any other text (Korean, emoji, `#`, quotes, even NUL). |
| **Commands** | `addVertex V`, `addEdge U V W`, `vertices`, `edges`, `empty`, `toposort`, `schedule`, `criticalPath`, `dump`, `clear`. Command names are case-sensitive. |
| **Weights** | `W` is a non-negative decimal integer of at most 9223372036854775807 (2^63 - 1). Leading zeros are allowed; a sign, decimal point or any other character is a syntax error at the column of `W`: `invalid weight 'W': expected a non-negative integer.`; a value above the maximum is `invalid weight 'W': exceeds 9223372036854775807.`. |
| **Code-point order** | Unicode code point order. Python `str` order, explicit code-point comparison in Java, UTF-8 byte comparison in C (which preserves code-point order and uses explicit lengths so embedded NUL stays distinct). |
| **Vertex model** | Vertices live in an array sorted ascending by name. A vertex's **index** is its position there, which is its rank in code-point order. Names are looked up by binary search. |
| **addVertex V** | Inserts `V` in code-point order; `adds++`. If `V` already exists: runtime error `vertex 'V' already exists.` (nothing changes). Prints nothing. |
| **addEdge U V W** | Requires `U` to exist, then `V` (`vertex 'V' does not exist.`); `U == V` is the runtime error `self-loop on 'U' is not allowed.`. Appends the arc `U -> V` with weight `W` to `U`'s adjacency list in insertion order; parallel edges are kept; `edges++`, `adds++`. Prints nothing. |
| **edges / vertices / empty** | Print the edge count (parallel edges counted separately), the vertex count, and `true` / `false` for an empty vertex array. |
| **dump** | One line per vertex in code-point order: `name: [n(w), ...]` — outgoing edges in insertion order. Empty adjacency prints `[]`. Read-only; changes no counter. |
| **clear** | Drops vertices, edges, and `lastDuration` / `lastOrder` / `lastCriticalPath` (so they show `-` / `null` again). Cumulative counters are kept. |
| **Kahn's algorithm** | Build the in-degree array by scanning every adjacency list once (each entry counted in `edgesExamined`). Push every in-degree-0 vertex (in code-point order), pop the smallest index from the binary min-heap, emit it, and for each outgoing edge (in insertion order) decrement the target's in-degree (counted in `edgesExamined`), pushing the target when it reaches zero. When fewer than `|V|` vertices are emitted: runtime error `cycle detected: [u, v, ...].` with the vertices whose in-degree is still above zero, in code-point order. |
| **Binary min-heap** | Array-backed complete binary tree of vertex indices; index `i` has parent `(i-1)//2` and children `2i+1`, `2i+2`. Push appends and sifts up while the item is smaller than its parent. Pop takes the root, moves the last item to the root (when the heap is not empty) and sifts down choosing the smaller child until the item is no larger. Comparisons counted: one per sift-up iteration; one for the right-vs-left child choice (only when a right child exists) plus one for the best-vs-current test per sift-down iteration. |
| **toposort** | `topoRuns++`, run Kahn's algorithm, record `lastOrder`, print `[a, b, c]` (`[]` when empty). Does not touch `lastDuration` or `lastCriticalPath`. |
| **Forward pass** | For each vertex `u` in topological order, for each outgoing edge `u -> v` of weight `w`: `edgesExamined++`; if `earliest[u] > 9223372036854775807 - w`: runtime error `earliest time overflow on edge 'U' -> 'V'.`; `candidate = earliest[u] + w`; `earliest[v] = max(earliest[v], candidate)`. `earliest` starts at 0. `totalDuration = max_v earliest[v]` (0 when empty). |
| **Backward pass** | `latest[v] = totalDuration` for all `v`; for each vertex `u` in reverse topological order, for each outgoing edge `u -> v` of weight `w`: `edgesExamined++`; `latest[u] = min(latest[u], latest[v] - w)`. Once the forward pass succeeded `latest[v] >= earliest[v] >= w`, so the subtraction never underflows. `slack[v] = latest[v] - earliest[v]`. |
| **schedule** | `scheduleRuns++`, run Kahn + both passes, record `lastDuration` and `lastOrder`, print one line per vertex in **topological order**: `name: earliest=E, latest=L, slack=S`. Nothing when the graph is empty. |
| **criticalPath** | `criticalRuns++`, run Kahn + both passes, record `lastDuration` and `lastOrder`. Critical vertices have slack 0; a **critical edge** is an arc `U -> V` with `slack[U] == 0`, `slack[V] == 0` and `earliest[U] + w == earliest[V]`. Start at the code-point-smallest **critical source** (in-degree 0 and slack 0); from the current vertex examine its outgoing edges (each counted in `edgesExamined`) and move to the code-point-smallest critical successor; repeat until none exists (a critical sink). Record `lastCriticalPath` and print `[a, b, c] = D`; an empty graph prints `[] = 0`. |
| **adds** | Successful `addVertex` and `addEdge` commands. |
| **topoRuns / scheduleRuns / criticalRuns** | Counts of `toposort`, `schedule` and `criticalPath` commands (each command counts only its own counter, even though all three run Kahn's algorithm internally). Incremented when the command starts, so a cycle still counts. |
| **heapPushes / heapPops / comparisons** | Heap work across all Kahn runs: every push, every pop, and every heap comparison (see the heap rule). Added to the graph totals even when a cycle stops a run. |
| **edgesExamined** | Every adjacency entry read by the algorithm phases: the in-degree scan of each Kahn run, the Kahn queue loop (outgoing entries of emitted vertices), the forward pass, the backward pass, and the critical path walk. |
| **lastDuration / lastOrder / lastCriticalPath** | `lastDuration` — project duration of the last successful `schedule` or `criticalPath` run. `lastOrder` — topological order of the last `toposort`, `schedule` or `criticalPath` run. `lastCriticalPath` — critical path of the last `criticalPath` run. Shown as `-` in `--stats` and `null` in `--json` before the first run that produces them and again after `clear`; an empty graph produces `[]` (a list, not null). |
| **operations / peaks** | `operations` counts executed commands (including queries, `dump`, `clear`). After each executed command, `peakVertices` and `peakEdges` (initial 0) are updated with the current counts. |
| **Stats output** | Rows `vertices`, `peakVertices`, `edges`, `peakEdges`, `operations`, `adds`, `topoRuns`, `scheduleRuns`, `criticalRuns`, `heapPushes`, `heapPops`, `comparisons`, `edgesExamined`, `lastDuration`, `lastOrder`, `lastCriticalPath`; keys padded to 20 columns then two spaces. |
| **JSON output** | A pretty-printed object with the same 16 fields; `lastDuration` is a number or `null`; `lastOrder` and `lastCriticalPath` are one-line arrays of JSON strings or `null`. Non-ASCII text stays readable. |
| **Exit status** | 0 success; 2 usage error or script error (syntax, runtime); 3 unreadable script or invalid UTF-8. |

### Errors

Usage errors print `Error: <message>` followed by `Try 'dagops --help' for more information.`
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
| `invalid weight 'W': expected a non-negative integer.` | `addEdge` weight that is not decimal digits (column of the weight) |
| `invalid weight 'W': exceeds 9223372036854775807.` | `addEdge` weight above 2^63 - 1 (column of the weight) |
| `vertex 'V' already exists.` | `addVertex` for an existing vertex (position of the command) |
| `vertex 'V' does not exist.` | `addEdge` naming a missing endpoint, first endpoint checked first (position of the command) |
| `self-loop on 'U' is not allowed.` | `addEdge U U W` (position of the command) |
| `cycle detected: [u, v, ...].` | `toposort`, `schedule` or `criticalPath` on a graph with a cycle; the vertices still holding an in-degree above zero, in code-point order (position of the command) |
| `earliest time overflow on edge 'U' -> 'V'.` | `earliest[U] + W` would exceed 9223372036854775807 (position of the command) |
| `cannot read 'path': No such file or directory` | Unreadable or missing file (or a directory) |
| `'name' is not valid UTF-8 (byte offset N).` | Invalid UTF-8, offset in bytes from the start of the input |

## Project layout

```
day-015-dag-critical-path/
├── dagops/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m dagops
│   ├── errors.py       UsageError / InputError / ScriptError / DagError
│   ├── graph.py        MinHeap, DagGraph: sorted vertices, adjacency lists, Kahn,
│   │                   forward/backward DP, critical path, dump
│   ├── script.py       bytes → strict UTF-8 → lines → parsed operations with positions and weights
│   ├── engine.py       executing operations, collecting outputs and statistics
│   ├── report.py       stats and JSON renderers
│   └── cli.py          hand-written argument parser, exit statuses, messages
├── samples/
│   └── sample.dag      a project DAG, parallel edges, a zero-weight source, clear, Unicode-free
├── tests/              test_graph, test_script, test_engine, test_report, test_cli
└── README.md
```

The split follows the questions a reader asks: *what does the algorithm do* (`graph`),
*what is a script* (`script`), *what happens when it runs* (`engine`), *how is it printed*
(`report`), *how is it called* (`cli`).

## Design notes

**Sorted vertices make index order code-point order.** `vertices` is a list kept ascending
by name (`_find_vertex` is a binary search returning the index and whether it was found;
`add_vertex` inserts at the lower bound). Because a vertex's index is its rank in code-point
order, the heap never has to compare names: comparing indices **is** comparing code points,
in Python, Java and C alike. Adjacency entries store the neighbour's **name** while the
vertex array stays sorted, so inserting a new vertex never invalidates an edge — a neighbour
is resolved to its index with the same binary search when an algorithm needs it.

**A min-heap over indices, written out.** `MinHeap` is an array of indices with parent
`(i - 1) // 2` and children `2i + 1`, `2i + 2`. `push` appends and sifts up; `pop` moves
the last item to the root and sifts down through the smaller child. The comparison counts
are part of the specification: push counts one comparison per sift-up iteration (`child <
parent`), pop counts one for `right < left` only when a right child exists and one for
`best < current` on every sift-down iteration. Because the ready set, the adjacency order
and the heap layout are all deterministic, so are `heapPushes`, `heapPops` and
`comparisons`.

**Kahn, twice-scanned edges.** `_kahn` first builds the in-degree array by walking every
adjacency list once, pushes every in-degree-0 vertex in index order, then emits vertices
one by one: popping the smallest index, appending it to the order, and for each outgoing
edge decrementing the target's in-degree and pushing it when it reaches zero. Parallel
edges each count in the in-degree and each decrement when the source is emitted, so a
vertex with two parallel incoming edges becomes ready only after both are seen. Heap
counters are added to the graph in a `finally` block so a cycle error still leaves the
graph's cumulative counters reflecting the work done; the order and `lastOrder` are not
touched when the run fails. If fewer than `|V|` vertices were emitted, the vertices whose
in-degree is still above zero — the cycle and everything downstream of it — are listed in
code-point order.

**Forward pass with checked addition.** `_scheduled` runs Kahn, then walks the topological
order computing `earliest[v] = max(0, max_{u->v}(earliest[u] + w))`. Before every sum it
checks `base > MAX_WEIGHT - weight`; the first overflow in topological order (with
adjacency in insertion order) is a `DagError` that the engine turns into a positioned
`ScriptError`. `duration` is the maximum `earliest` (0 for an empty graph). The backward
pass initialises `latest` to `duration` and walks the order in reverse, taking
`min(latest[v] - w)` over outgoing edges. That subtraction is safe by construction: after
the forward pass, `latest[v] >= earliest[v]` and `earliest[v] >= earliest[u] + w >= w`, so
the result is never negative. `slack = latest - earliest`.

**Why the greedy critical path is right.** A critical edge must be tight
(`earliest[u] + w == earliest[v]`) and join two zero-slack vertices; any source-to-sink
path of critical edges then has total weight equal to the duration. Among all such paths
we want the lexicographically smallest vertex sequence. Since every critical path starts
at a critical source (in-degree 0 and slack 0) and ends at a critical sink, the smallest
first name is the smallest critical source; from a critical vertex with outgoing edges,
some outgoing edge must be critical (the `latest` minimum is attained on one of them), so
picking the code-point-smallest critical successor can never get stuck before a sink, and
greedy choice is exactly lexicographic minimality. With zero weights a longer path can win
over a shorter one because its second vertex is smaller (`[a, b, c]` beats `[a, c]`), and
a zero-weight edge from a source that is not on any longest path has positive slack and is
skipped.

**Clear keeps the ledger.** `clear` empties the vertex array, the edge count and the three
last-run values, but leaves every cumulative counter (`adds`, the three run counters,
`heapPushes`, `heapPops`, `comparisons`, `edgesExamined`) alone. The engine tracks
`peakVertices` and `peakEdges` outside the graph, so peaks survive a clear too.

**Weight validation is parsing.** The weight is part of the command syntax, so the parser
checks it before anything runs: ASCII digits only, accumulated with an overflow check
against 2^63 - 1, and errors point at the weight token's column in code points.

**One parser for the command line too.** The argument parser is hand-written rather than
`argparse`, for the same reason as the previous days: three implementations of a
specification should accept the same arguments and print the same usage and error messages
byte for byte.

## Running

```bash
cd python/day-015-dag-critical-path
python3 -m dagops samples/sample.dag            # operation output
python3 -m dagops --stats samples/sample.dag    # statistics summary
python3 -m dagops --json samples/sample.dag     # JSON report
printf 'addVertex a\naddVertex b\naddEdge a b 3\ncriticalPath\n' | python3 -m dagops
python3 -m dagops --help
python3 -m unittest -v                          # tests
```

## Example output

```
$ python3 -m dagops samples/sample.dag
7
0
false
7
8
[plan, design, backend, docs, frontend, test, launch]
plan: earliest=0, latest=0, slack=0
design: earliest=3, latest=3, slack=0
backend: earliest=8, latest=8, slack=0
docs: earliest=5, latest=11, slack=6
frontend: earliest=7, latest=9, slack=2
test: earliest=12, latest=12, slack=0
launch: earliest=14, latest=14, slack=0
[plan, design, backend, test, launch] = 14
backend: [test(4)]
design: [backend(5), frontend(4), docs(2)]
docs: [test(1)]
frontend: [test(3)]
launch: []
plan: [design(3)]
test: [launch(2)]
9
[plan, design, backend, docs, frontend, test, launch]
plan: earliest=0, latest=0, slack=0
design: earliest=3, latest=3, slack=0
backend: earliest=8, latest=8, slack=0
docs: earliest=5, latest=11, slack=6
frontend: earliest=7, latest=9, slack=2
test: earliest=12, latest=12, slack=0
launch: earliest=14, latest=14, slack=0
[plan, design, backend, test, launch] = 14
[plan, design, backend, docs, frontend, test, wait, launch]
plan: earliest=0, latest=0, slack=0
design: earliest=3, latest=3, slack=0
backend: earliest=8, latest=8, slack=0
docs: earliest=5, latest=11, slack=6
frontend: earliest=7, latest=9, slack=2
test: earliest=12, latest=12, slack=0
wait: earliest=0, latest=14, slack=14
launch: earliest=14, latest=14, slack=0
[plan, design, backend, test, launch] = 14
backend: [test(4)]
design: [backend(5), frontend(4), docs(2), backend(2)]
docs: [test(1)]
frontend: [test(3)]
launch: []
plan: [design(3)]
test: [launch(2)]
wait: [launch(0)]
true
[solo]
solo: earliest=0, latest=0, slack=0
[solo] = 0
1
```

```
$ python3 -m dagops --stats samples/sample.dag
vertices              1
peakVertices          8
edges                 0
peakEdges             10
operations            42
adds                  19
topoRuns              4
scheduleRuns          4
criticalRuns          4
heapPushes            69
heapPops              69
comparisons           48
edgesExamined         290
lastDuration          0
lastOrder             [solo]
lastCriticalPath      [solo]
```

```
$ python3 -m dagops --json samples/sample.dag
{
  "vertices": 1,
  "peakVertices": 8,
  "edges": 0,
  "peakEdges": 10,
  "operations": 42,
  "adds": 19,
  "topoRuns": 4,
  "scheduleRuns": 4,
  "criticalRuns": 4,
  "heapPushes": 69,
  "heapPops": 69,
  "comparisons": 48,
  "edgesExamined": 290,
  "lastDuration": 0,
  "lastOrder": ["solo"],
  "lastCriticalPath": ["solo"]
}
```

```
$ printf 'addVertex 가\naddVertex 👋\naddEdge 가 👋 3\nschedule\ncriticalPath\n' | python3 -m dagops
가: earliest=0, latest=0, slack=0
👋: earliest=3, latest=3, slack=0
[가, 👋] = 3

$ printf 'addVertex a\naddVertex b\naddEdge a b 1\naddEdge b a 1\ncriticalPath\n' | python3 -m dagops
Error: <stdin>: line 5, column 1: cycle detected: [a, b].

$ printf '  addEdge a b -1\n' | python3 -m dagops
Error: <stdin>: line 1, column 15: invalid weight '-1': expected a non-negative integer.

$ printf 'addVertex a\naddEdge a a 1\n' | python3 -m dagops
Error: <stdin>: line 2, column 1: self-loop on 'a' is not allowed.

$ printf 'addVertex a\naddVertex b\naddVertex c\naddEdge a b 9223372036854775807\naddEdge b c 1\nschedule\n' | python3 -m dagops
Error: <stdin>: line 6, column 1: earliest time overflow on edge 'b' -> 'c'.
```

## Tests

```bash
cd python/day-015-dag-critical-path
python3 -m unittest -v
```

149 `unittest` tests across five modules:

| Module | Covers |
|--------|--------|
| `tests/test_graph.py` | `MinHeap` order and comparison counts, dump `[a, m, z]` order, duplicate/missing/self-loop messages, parallel edges, Unicode/U+E000/emoji/NUL names, `toposort` on empty/single/chain/diamond/disconnected/parallel graphs, ready tie-breaks, cycles of several shapes (two-vertex, tail + downstream, four-vertex, separate component, cycle added later), cycle keeps `lastOrder`, heap push/pop/comparison/edges-examined counts, `schedule` on the project diamond, disconnected components sharing the duration, zero weights, parallel edges taking the maximum, maximum weight boundary, overflow message and position, `criticalPath` tie-breaks (lexicographic, by name not insertion, zero-weight detour, longer zero path, skipping non-critical successors), Unicode names, overflow and cycle errors, `clear` and reuse |
| `tests/test_script.py` | strict UTF-8 decoding and byte offsets, BOM, LF/CRLF/CR splitting, weight parsing and its errors, every command's arity messages, comments, inline `#`, NUL and Unicode tokens, code-point columns, parse-before-run |
| `tests/test_engine.py` | operation outputs, peaks, `operations`, `lastDuration`/`lastOrder`/`lastCriticalPath` before and after runs, runtime errors with positions, syntax beating runtime, cycle and overflow positions |
| `tests/test_report.py` | stats row order and padding, `-` for absent values, `[]` vs `-` for empty lists, JSON key order, `null`, escaping, round-trip through `json` |
| `tests/test_cli.py` | argument parsing, help, stdin/file input, stats and JSON flags, exit statuses 0/2/3, missing file, directory, invalid UTF-8, `--` separator, BOM/CRLF/bare CR, Korean error messages |

`python3 -m unittest -q` reports `Ran 149 tests ... OK`.

The three implementations are cross-checked with `cmp` on 499 cases — stdout, stderr and
exit status for operation output, `--stats`, `--json`, every operation, diamonds, chains,
disconnected graphs, empty and single-vertex graphs, zero weights, parallel edges, ready
tie-breaks, cycles, maximum weights and overflow, stress scripts (300-vertex chain,
200-vertex / 600-edge random DAG, 150 ready vertices, 16-vertex complete tie DAG,
120-vertex cycle, 80 Unicode vertices), Korean, emoji, U+E000 and NUL vertex names, CRLF,
bare CR, BOM, every syntax and runtime error, invalid UTF-8, missing files, directories,
special file names, standard input and CLI usage — and all 499 are byte-identical. The C
binary is also run under UBSan (`-fsanitize=undefined -fno-sanitize-recover=all`) on every
case.
