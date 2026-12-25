# Day 013 — weighted graph with sorted adjacency lists, BFS, DFS and Dijkstra (Python)

A command-line runner for a **weighted directed or undirected graph** implemented from
scratch with **sorted adjacency lists**, iterative **BFS / DFS**, **connected components**
and **Dijkstra's shortest paths** using a **hand-written binary min-heap** — no `dict` for
the structure, no `heapq`, no library graph. Vertices are a sorted array searched by binary
search; every vertex keeps its outgoing edges in a sorted array searched by binary search;
every traversal walks those edges in code-point order. That makes the structure, the
traversal order and every counter deterministic and identical across Python, Java and C.

A small operation script drives the graph — `addVertex V`, `addEdge U V W`, `removeEdge U V`,
`hasEdge U V`, `neighbors V`, `degree V`, `vertices`, `edges`, `empty`, `clear`, `bfs START`,
`dfs START`, `connected A B`, `components`, `distances START`, `shortestPath START END`,
`dump` — with `--variant undirected|directed` (default `undirected`), `--stats`, `--json` and
exit statuses `0` / `2` / `3`.

This is the sixth day of Week 2 (core data structures from scratch). Weights are non-negative
signed 64-bit integers (`0` to `9223372036854775807`), validated by the parser before the
script runs; distance additions are checked so an overflow is a clean runtime error. Keys are
ordered by **Unicode code point** (Python `str` order; Java compares code points explicitly;
C compares UTF-8 bytes, which preserve code-point order and keep embedded NUL distinct).
Inputs are strict UTF-8 (one leading BOM ignored, invalid bytes reported with their byte
offset), LF, CRLF and bare CR all end a line, and the three implementations print
byte-identical output; that equality is checked with `cmp` over 373 cases covering output,
stats and JSON, both variants, BFS/DFS/connected/components, Dijkstra distances and paths,
zero weights, disconnected graphs, overflow, tie-breaking, updates and removals, stress
graphs (150 vertices / 440 edges / 655 commands, a 600-vertex chain, 300-operation churn, 60
Unicode vertices), Korean, emoji, U+E000 and NUL vertex names, BOM and line endings, every
syntax and runtime error with its position, invalid UTF-8, standard input and the CLI.

This is the Python implementation of Day 013.

## Features

- **Graph from scratch**: a sorted list of vertices, each with a sorted list of outgoing
  `(neighbor, weight)` edges. Vertex and edge lookup are binary searches; there is no `dict`
  or `set` anywhere in the structure. Neighbours are always in Unicode code-point order.
- **Two variants**: `--variant undirected` (default) stores one edge counted once in `edges`
  with an adjacency entry at both endpoints; `--variant directed` stores one arc `U -> V`.
  `neighbors`, `degree`, `bfs`, `dfs`, `connected`, `distances` and `shortestPath` follow
  outgoing arcs only; `components` reports **weakly connected components** in both variants.
- **Mutations**: `addVertex V` adds an isolated vertex (a duplicate is a runtime error
  `vertex 'V' already exists.`); `addEdge U V W` auto-creates missing endpoints, replaces the
  weight of an existing edge, and rejects self-loops (`self-loop on 'U' is not allowed.`);
  `removeEdge U V` removes the edge (undirected: both directions) or reports
  `edge 'U' -> 'V' not found.`; `clear` drops every vertex and edge while keeping counters.
- **Queries**: `hasEdge U V` (`true`/`false`, missing vertices are `false`), `neighbors V`
  (`[u(w), ...]`), `degree V` (out-degree for directed, degree for undirected), `vertices`,
  `edges`, `empty`, and `dump` (`name: [n(w), ...]` per vertex in code-point order).
- **BFS**: queue-based breadth-first order from `START`, neighbours visited in code-point
  order, printed as `[a, b, c]`.
- **DFS**: iterative depth-first pre-order with an explicit stack — neighbours are pushed in
  reverse code-point order and marked visited when pushed, so the smallest neighbour is
  popped first and deep graphs cannot overflow the call stack.
- **connected A B**: reachability of `B` from `A` (directed: along arcs; `A == B` is true).
- **components**: connected components as `[[a, b], [c]]`, each sorted, components ordered by
  their smallest vertex; for directed graphs each arc is treated as connecting its endpoints
  (weak connectivity).
- **Dijkstra from scratch**: a hand-written array-backed binary min-heap of
  `(distance, vertex index)` entries ordered by distance then by vertex index (vertex index
  order is code-point order because the vertex array stays sorted). Entries are pushed lazily
  on every strict improvement; a popped entry for an already-settled vertex is stale and
  skipped. Edges relax in sorted neighbour order and only a strict improvement updates a
  distance or predecessor, so ties are deterministic: the smaller vertex name settles first
  and the first equal-cost path wins.
- **distances START**: `[a=0, b=3, c=inf]` for every vertex in code-point order (`inf` when
  unreachable). **shortestPath START END**: `[a, c, b, d, e, f] = 13`, or the runtime error
  `no path from 'A' to 'B'.`. A relaxation whose sum would exceed 9223372036854775807 stops
  with `distance overflow on edge 'U' -> 'V'.`.
- **Counters written down**: `vertices`, `peakVertices`, `edges`, `peakEdges`, `operations`,
  `adds`, `removes`, `lookups`, `traversals`, `dijkstraRuns`, `relaxations`, `heapPushes`,
  `heapPops`.
- **Strict input handling**: invalid UTF-8 reported with the byte offset of the first bad
  sequence; one leading U+FEFF dropped; LF, CRLF and bare CR end a line; errors carry
  `line N, column M` in code points. The whole script is parsed before anything runs, so a
  syntax error wins over an earlier runtime failure and a failed run prints no partial output.
- **Rich deterministic reports**: `--stats` key/value rows padded to 20 columns and `--json`
  with the same numbers; `vertexNames` lists every vertex in code-point order.
- **A clean CLI**: `-v/--variant NAME`, `--stats`, `--json`, `-h`/`--help`, and exit statuses
  `0` success, `2` usage or script error, `3` unreadable script or invalid UTF-8.
- **193 `unittest` tests** across five modules.

## The specification

The three implementations share these rules; the day's other READMEs repeat them.

| Term | Rule |
|------|------|
| **Script input** | The bytes must be valid UTF-8. One leading U+FEFF is ignored. The positional file may be `-` or omitted for standard input, named `<stdin>`. |
| **Lines** | A line ends at `\n`, `\r\n` or a bare `\r`. The terminator is not part of the line. A trailing terminator adds no empty line. Line and column numbers are 1-based; columns count code points. |
| **Blank and comment lines** | A line containing only spaces and tabs is blank. A line whose first non-blank character is `#` is a comment. There are no trailing comments: `#` inside a token is part of the token. |
| **Tokens** | Spaces and tabs separate tokens. Every vertex argument is a single non-blank token; it may be any other text (Korean, emoji, `#`, `,`, even NUL). |
| **Variant** | `--variant undirected` (default) or `--variant directed`. In an undirected graph `addEdge U V W` stores one edge counted once in `edges` with an adjacency entry in both `U` and `V`, and `degree V` is the number of adjacent vertices. In a directed graph it stores one arc `U -> V` counted once in `edges`, and `degree V` is the out-degree. |
| **Commands** | `addVertex V`, `addEdge U V W`, `removeEdge U V`, `hasEdge U V`, `neighbors V`, `degree V`, `vertices`, `edges`, `empty`, `clear`, `bfs START`, `dfs START`, `connected A B`, `components`, `distances START`, `shortestPath START END`, `dump`. |
| **Weights** | `W` is a non-negative decimal integer of at most 9223372036854775807 (2^63 - 1). Leading zeros are allowed; a sign, decimal point or any other character is a syntax error at the column of `W`: `invalid weight 'W': expected a non-negative integer.`; a value above the maximum is `invalid weight 'W': exceeds 9223372036854775807.`. |
| **Code-point order** | Unicode code point order. Python `str` order, explicit code-point comparison in Java, UTF-8 byte comparison in C (which preserves code-point order and uses explicit lengths so embedded NUL stays distinct). |
| **Graph model** | Vertices live in an array sorted by name; each vertex holds an array of outgoing `(neighbor, weight)` edges sorted by neighbour name. Lookups are binary searches. Nothing is ever ordered by insertion. |
| **addVertex V** | Adds an isolated vertex, `adds++`. If `V` already exists: runtime error `vertex 'V' already exists.` (nothing changes). Prints nothing. |
| **addEdge U V W** | `U == V` is a runtime error `self-loop on 'U' is not allowed.`. Missing endpoints are created automatically (no `adds` for them). The edge `U -> V` is inserted, or its weight replaced if it already exists (still `adds++`; a replaced edge does not change `edges`). In the undirected variant the reverse adjacency entry is stored too. A newly created edge bumps `edges` once. Prints nothing. |
| **removeEdge U V** | Removes `U -> V` (undirected: both directions), `edges--`, `removes++`. If no such edge exists (including a missing vertex or a self-pair): runtime error `edge 'U' -> 'V' not found.`. Prints nothing. |
| **hasEdge U V** | `lookups++`. Prints `true` iff the edge `U -> V` exists; missing vertices are `false`. |
| **neighbors V** | `lookups++`; missing vertex: runtime error `vertex 'V' not found.`. Prints `[u(w), v(w)]` in neighbour code-point order (`[]` when none). |
| **degree V** | `lookups++`; missing vertex: runtime error `vertex 'V' not found.`. Prints the number of adjacency entries: out-degree for directed, degree for undirected. |
| **vertices / edges / empty** | `lookups++` each. Print the vertex count, the edge count (`edges`: undirected edges or directed arcs), and `true`/`false` for "no vertices". |
| **clear** | Removes every vertex and edge (`vertices` and `edges` become 0); counters and peaks are kept. |
| **bfs START** | `traversals++`; missing vertex: runtime error `vertex 'START' not found.`. Standard queue BFS: mark `START` visited, enqueue; dequeue a vertex, print it, then examine its neighbours in code-point order, marking and enqueuing each unvisited one. Prints `[START, ...]`. |
| **dfs START** | `traversals++`; missing vertex: runtime error. Iterative pre-order with an explicit stack: mark `START` visited and push it; pop a vertex, print it, then push its unvisited neighbours in **reverse** code-point order, marking each when pushed. Prints `[START, ...]`. |
| **connected A B** | `traversals++`. Checks `A` then `B` exists (`vertex 'A' not found.` / `vertex 'B' not found.`). Prints `true` iff `B` is reachable from `A` following outgoing arcs (`A == B` is `true`). |
| **components** | `traversals++`. Partitions all vertices into connected components (directed: **weakly connected** — each arc connects its two endpoints). Components are printed as `[[a, b], [c]]`, members sorted and components ordered by their smallest member. `[]` when empty. |
| **distances START** | `dijkstraRuns++`; missing vertex: runtime error `vertex 'START' not found.`. Runs Dijkstra (below) and prints `[a=0, b=3, c=inf]` for every vertex in code-point order, `inf` when unreachable. |
| **shortestPath START END** | `dijkstraRuns++`; missing vertices: runtime errors (`START` checked first). Runs Dijkstra; if `END` is unreachable: runtime error `no path from 'START' to 'END'.`. Otherwise prints `[a, c, b, d, e, f] = 13` — the path and its total weight (`START == END` gives `[a] = 0`). |
| **Dijkstra** | Distances start unknown; `START` is pushed at distance 0 (`heapPushes++`). While the heap is non-empty: pop the smallest `(distance, vertex index)` entry (`heapPops++`); skip it if that vertex was already settled. Otherwise settle it and examine each outgoing edge in code-point order (`relaxations++` per edge). If `distance + weight` exceeds 9223372036854775807: runtime error `distance overflow on edge 'U' -> 'V'.`. If the neighbour is unreached or the candidate is **strictly** smaller than its best distance, record it, set its predecessor, push the candidate (`heapPushes++`). Equal candidates never replace an earlier choice. |
| **Heap order** | The min-heap compares by distance first, then by vertex index — which is the vertex's code-point rank because the vertex array is sorted by name. Ties therefore settle the smaller vertex name first. |
| **dump** | One line per vertex in code-point order: `name: [u(w), v(w)]` with neighbours in code-point order (`name: []` when isolated). An empty graph prints nothing. |
| **adds / removes** | `adds` — successful `addVertex` and `addEdge` commands. `removes` — successful `removeEdge` commands. |
| **lookups** | One per `hasEdge`, `neighbors`, `degree`, `vertices`, `edges`, `empty` command (including ones that then fail on a missing vertex). |
| **traversals / dijkstraRuns** | `traversals` — one per `bfs`, `dfs`, `connected`, `components` command. `dijkstraRuns` — one per `distances`, `shortestPath` command. |
| **relaxations / heapPushes / heapPops** | `relaxations` — every outgoing edge examined from a settled vertex during Dijkstra (an undirected edge is examined from each endpoint when both are settled). `heapPushes` / `heapPops` — every entry pushed into and popped from the binary min-heap, including stale pops. |
| **peaks and operations** | `operations` counts executed commands. After each executed command, `peakVertices` and `peakEdges` (both initial 0) are updated with the current counts. |
| **Stats output** | Rows `variant`, `vertices`, `peakVertices`, `edges`, `peakEdges`, `operations`, `adds`, `removes`, `lookups`, `traversals`, `dijkstraRuns`, `relaxations`, `heapPushes`, `heapPops`, `vertexNames` (in code-point order as `[a, b]`), keys padded to 20 columns then two spaces. |
| **JSON output** | A pretty-printed object with the same fields; `vertexNames` is a one-line array of JSON strings in code-point order. Non-ASCII text is kept readable; only mandatory JSON escapes are used. |
| **Exit status** | 0 success; 2 usage error or script error (syntax, runtime); 3 unreadable script or invalid UTF-8. |

### Errors

Usage errors print `Error: <message>` followed by `Try 'graphops --help' for more information.`
and exit 2. Input errors print `Error: <message>` and exit 3. Script errors print
`Error: <name>: line N, column M: <message>` and exit 2, where `<name>` is the file path or
`<stdin>`.

| Message | Cause |
|---------|-------|
| `option '-v' requires a value.` / `option '--variant' requires a value.` | `-v`/`--variant` with nothing after it |
| `invalid variant 'x': expected 'undirected' or 'directed'.` | Unknown variant name |
| `expected at most one input file, got N.` | More than one positional file |
| `unknown option '--x'.` | An option the program does not know |
| `options '--json' and '--stats' cannot be used together.` | Both output modes requested |
| `unknown command 'x'.` | Command name not in the command list (column of the command) |
| `<command> requires an argument.` | One-argument command with no argument (column after the command) |
| `<command> requires N arguments.` | Two- or three-argument command with too few arguments (column after the command) |
| `unexpected argument 'x'.` | Extra token (column of the extra token) |
| `invalid weight 'W': expected a non-negative integer.` | `addEdge` weight that is not decimal digits (column of the weight) |
| `invalid weight 'W': exceeds 9223372036854775807.` | `addEdge` weight above 2^63 - 1 (column of the weight) |
| `vertex 'V' already exists.` | `addVertex` for an existing vertex (position of the command) |
| `self-loop on 'U' is not allowed.` | `addEdge U U W` (position of the command) |
| `edge 'U' -> 'V' not found.` | `removeEdge` for a missing edge (position of the command) |
| `vertex 'V' not found.` | `neighbors`, `degree`, `bfs`, `dfs`, `connected`, `distances`, `shortestPath` naming a missing vertex (position of the command) |
| `no path from 'A' to 'B'.` | `shortestPath` with an unreachable target (position of the command) |
| `distance overflow on edge 'U' -> 'V'.` | Dijkstra sum above 9223372036854775807 during relaxation (position of the command) |
| `cannot read 'path': No such file or directory` | Unreadable or missing file (or a directory) |
| `'name' is not valid UTF-8 (byte offset N).` | Invalid UTF-8, offset in bytes from the start of the input |

## Project layout

```
day-013-graph/
├── graphops/
│   ├── __init__.py     public API re-exports
│   ├── __main__.py     python3 -m graphops
│   ├── errors.py       UsageError / InputError / ScriptError / GraphError
│   ├── graph.py        Vertex, MinHeap, Graph: sorted adjacency, BFS, DFS, components, Dijkstra
│   ├── script.py       bytes → strict UTF-8 → lines → parsed operations with positions and weights
│   ├── engine.py       executing operations, collecting outputs and statistics
│   ├── report.py       stats and JSON renderers
│   └── cli.py          hand-written argument parser, exit statuses, messages
├── samples/
│   └── sample.graph    edges, queries, BFS/DFS, components, Dijkstra, updates, Unicode, clear
├── tests/              test_graph, test_script, test_engine, test_report, test_cli
└── README.md
```

The split follows the questions a reader asks: *what does the graph do* (`graph`), *what is a
script* (`script`), *what happens when it runs* (`engine`), *how is it printed* (`report`),
*how is it called* (`cli`).

## Design notes

**Sorted arrays, not hash maps.** The whole point of this day is a deterministic graph. Each
vertex's edges live in a list kept sorted by neighbour name; the vertex list itself is kept
sorted by name. `_find_vertex` and `_find_edge` are lower-bound binary searches that return
both the matching index (if any) and where a new entry belongs, so insertion is a single list
insert and every traversal sees exactly the same neighbour order in all three languages. A
subtle trap is auto-creating both endpoints of an edge: inserting the second vertex can shift
the first one's index, so `add_edge` looks both indices up again after ensuring the vertices.

**Two adjacency entries, one edge.** In the undirected variant `addEdge U V W` stores `U -> V`
and `V -> U` but counts the edge once in `edges`; `removeEdge` removes both entries. In the
directed variant only `U -> V` exists. Because undirected adjacency holds both directions,
BFS, DFS and Dijkstra need no special case: they always follow outgoing entries.

**Iterative everything.** BFS uses a queue list with a head index; DFS uses an explicit stack
and pushes neighbours in reverse code-point order, marking them when pushed so the smallest
neighbour is popped first. Components and `connected` use the same stacks, and Dijkstra's
heap is an array-backed complete binary tree written by hand (`MinHeap.push` sifts up,
`pop` sifts down), so a 600-vertex chain never recurses.

**Dijkstra with lazy entries and strict improvements.** A heap entry is `(distance, vertex
index)`. When a relaxation strictly improves a neighbour's distance, the new candidate is
pushed; older entries for the same vertex stay in the heap and are skipped when popped
after the vertex is settled (they still count in `heapPops`). Because the heap orders ties by
vertex index (code-point rank) and edges relax in sorted order, equal-cost paths are resolved
the same way everywhere: the smaller vertex name settles first, and only a strict `<`
improvement changes a predecessor, so the first shortest path found is kept. That makes
`shortestPath` output byte-identical even on tied graphs.

**Overflow is an error, not a wrap.** Distances are signed 64-bit integers. Before computing
`distance + weight`, Dijkstra checks `distance > MAX_WEIGHT - weight` and reports
`distance overflow on edge 'U' -> 'V'.` at the command's position. A distance that is exactly
9223372036854775807 is allowed; `MAX_WEIGHT + 0` is fine and `MAX_WEIGHT + 1` is not.

**Weak components for directed graphs.** `components` is defined as weakly connected
components in both variants. For the undirected variant the out-neighbours are all the
neighbours; for the directed variant each BFS step also walks incoming arcs (scanning the
sorted vertex array for vertices with an edge to the current vertex), so an arc connects its
two endpoints regardless of direction. Members are sorted before printing and seeds are
visited in code-point order, so components are ordered by their smallest member.

**Weight validation is parsing.** The weight is part of the command syntax, so the parser
checks it before anything runs: ASCII digits only, accumulated with an overflow check
against 2^63 - 1, and errors point at the weight token's column in code points. A negative
weight is therefore a syntax error, reported before an earlier line's runtime error — the
same "whole script parsed first" rule as the previous days.

**One parser for the command line too.** The argument parser is hand-written rather than
`argparse`, for the same reason as the previous days: three implementations of a
specification should accept the same arguments and print the same usage and error messages
byte for byte.

## Running

```bash
cd python/day-013-graph
python3 -m graphops samples/sample.graph                      # operation output (undirected)
python3 -m graphops --variant directed samples/sample.graph   # directed graph
python3 -m graphops --stats samples/sample.graph              # statistics summary
python3 -m graphops --json samples/sample.graph               # JSON report
printf 'addEdge a b 3\nshortestPath a b\n' | python3 -m graphops   # standard input
python3 -m graphops --help
python3 -m unittest -v                                        # tests
```

## Example output

```
$ python3 -m graphops samples/sample.graph
6
10
true
true
false
[b(4), c(1), d(0)]
[a(1), b(2), d(8), e(10)]
[d(6), e(3)]
3
2
[a, b, c, d, e, f]
[a, b, c, e, f, d]
true
true
[[a, b, c, d, e, f]]
[a=0, b=3, c=1, d=0, e=2, f=5]
[a, d, e, f] = 5
[a] = 0
[b, c, a, d, e, f] = 8
a: [b(4), c(1), d(0)]
b: [a(4), c(2), d(5)]
c: [a(1), b(2), d(8), e(10)]
d: [a(0), b(5), c(8), e(2), f(6)]
e: [c(10), d(2), f(3)]
f: [d(6), e(3)]
false
[a, c, b, d, e, f] = 13
[a(4), c(9), d(5)]
[a=0, b=4, c=1, d=9, e=11, f=14]
false
[[a, b, c, d, e, f], [zz, zz2]]
[a=inf, b=inf, c=inf, d=inf, e=inf, f=inf, zz=0, zz2=7]
[zz, zz2] = 7
[안녕, 가, 👋]
[안녕, 👋] = 5
true
0
0
```

```
$ python3 -m graphops --stats samples/sample.graph
variant               undirected
vertices              0
peakVertices          11
edges                 0
peakEdges             12
operations            52
adds                  17
removes               1
lookups               15
traversals            8
dijkstraRuns          9
relaxations           124
heapPushes            58
heapPops              58
vertexNames           []
```

```
$ python3 -m graphops --json samples/sample.graph
{
  "variant": "undirected",
  "vertices": 0,
  "peakVertices": 11,
  "edges": 0,
  "peakEdges": 12,
  "operations": 52,
  "adds": 17,
  "removes": 1,
  "lookups": 15,
  "traversals": 8,
  "dijkstraRuns": 9,
  "relaxations": 124,
  "heapPushes": 58,
  "heapPops": 58,
  "vertexNames": []
}
```

```
$ python3 -m graphops --variant directed --stats samples/sample.graph
variant               directed
vertices              0
peakVertices          11
edges                 0
peakEdges             12
operations            52
adds                  17
removes               1
lookups               15
traversals            8
dijkstraRuns          9
relaxations           59
heapPushes            49
heapPops              49
vertexNames           []
```

```
$ printf 'addEdge a b 4\naddEdge b a 1\nremoveEdge a c\n' | python3 -m graphops
Error: <stdin>: line 3, column 1: edge 'a' -> 'c' not found.

$ printf 'addEdge a b 3\naddVertex z\nshortestPath a z\n' | python3 -m graphops
Error: <stdin>: line 3, column 1: no path from 'a' to 'z'.

$ printf 'addEdge a b -1\n' | python3 -m graphops
Error: <stdin>: line 1, column 13: invalid weight '-1': expected a non-negative integer.
```

## Tests

```bash
cd python/day-013-graph
python3 -m unittest -v
```

193 `unittest` tests across five modules:

| Module | Covers |
|--------|--------|
| `tests/test_graph.py` | binary min-heap order and ties, undirected and directed basics (add/replace/remove/self-loop/duplicates), sorted neighbours, Unicode/U+E000/emoji/NUL names, BFS/DFS orders, `connected`, `components` (weak for directed), Dijkstra distances and paths, zero weights, tie-breaking, overflow, counters, randomized comparison against an independent reference model, randomized churn, 1500-vertex chain/300-vertex stress |
| `tests/test_script.py` | strict UTF-8 decoding and byte offsets, BOM, LF/CRLF/CR splitting, every command, arity messages (1/2/3 arguments), weight parsing and its errors, comments, inline `#`, code-point columns |
| `tests/test_engine.py` | operation outputs for both variants, peaks, `operations`, runtime errors with positions, no partial output, syntax beating runtime, Unicode and NUL names |
| `tests/test_report.py` | stats row order and padding, JSON key order, escaping (quotes, backslash, control characters, NUL), readable non-ASCII, round-trip through `json` |
| `tests/test_cli.py` | argument parsing (`-v`, `--variant`, `--variant=`, missing/invalid values), help, stdin/file input, stats and JSON flags, exit statuses 0/2/3, missing file, directory, invalid UTF-8 |

`python3 -m unittest -q` reports `Ran 193 tests ... OK`.

The three implementations are cross-checked with `cmp` on 373 cases — stdout, stderr and
exit status for operation output, `--stats`, `--json`, both variants, BFS/DFS/connected/
components, Dijkstra distances and paths, zero weights, disconnected graphs, overflow,
tie-breaking, updates and removals, stress scripts, Korean, emoji, U+E000 and NUL vertex
names, CRLF, bare CR, BOM, every syntax and runtime error, invalid UTF-8, missing files,
directories, standard input and CLI usage — and all 373 are byte-identical.
