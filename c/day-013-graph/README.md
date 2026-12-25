# Day 013 — weighted graph with sorted adjacency lists, BFS, DFS and Dijkstra (C11)

A command-line runner for a **weighted directed or undirected graph** implemented from
scratch with **sorted adjacency lists**, iterative **BFS / DFS**, **connected components**
and **Dijkstra's shortest paths** using a **hand-written binary min-heap**. Vertices are a
sorted dynamic array searched by binary search; every vertex keeps its outgoing edges in a
sorted dynamic array searched by binary search; every traversal walks those edges in
code-point order (UTF-8 byte order, which preserves code-point order, with explicit lengths
so embedded NUL stays distinct). That makes the structure, the traversal order and every
counter deterministic and identical across Python, Java and C.

A small operation script drives the graph — `addVertex V`, `addEdge U V W`, `removeEdge U V`,
`hasEdge U V`, `neighbors V`, `degree V`, `vertices`, `edges`, `empty`, `clear`, `bfs START`,
`dfs START`, `connected A B`, `components`, `distances START`, `shortestPath START END`,
`dump` — with `--variant undirected|directed` (default `undirected`), `--stats`, `--json` and
exit statuses `0` / `2` / `3`.

This is the sixth day of Week 2 (core data structures from scratch). Weights are non-negative
signed 64-bit integers (`int64_t`: `0` to `9223372036854775807`), validated by the parser
before the script runs; distance additions are checked so an overflow is a clean runtime
error. Inputs are strict UTF-8 (one leading BOM ignored, invalid bytes reported with their
byte offset), LF, CRLF and bare CR all end a line, and the three implementations print
byte-identical output; that equality is checked with `cmp` over 373 cases. The C build is
warning-free under `-std=c11 -Wall -Wextra -Wpedantic` and clean under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`); 420 checks run in a dependency-free
harness.

This is the C implementation of Day 013.

## Features

- **Graph from scratch**: a sorted dynamic array of vertices, each owning a sorted dynamic
  array of outgoing `(neighbor, weight)` edges whose names are owned byte copies with explicit
  lengths (embedded NUL works everywhere: lookup, output, errors, JSON). Vertex and edge
  lookup are binary searches over `memcmp`-ordered byte slices.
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
- **Dijkstra from scratch**: `go_min_heap` is a hand-written array-backed binary min-heap of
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
  with the same numbers; `vertexNames` lists every vertex in code-point order, JSON-escaped
  where needed.
- **A clean CLI**: `-v/--variant NAME`, `--stats`, `--json`, `-h`/`--help`, and exit statuses
  `0` success, `2` usage or script error, `3` unreadable script or invalid UTF-8.
- **420 checks** in a dependency-free test binary, zero compiler warnings, UBSan clean.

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
| **Code-point order** | Unicode code point order. Python `str` order, explicit code-point comparison in Java, and here `go_slice_compare` — `memcmp` over UTF-8 bytes, which preserves code-point order, with explicit lengths so embedded NUL stays distinct. |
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
├── graphops.h        public API: buffer, slices, source, program, heap, graph, result, renderers
├── graphops.c        implementation: UTF-8, parsing, heap, graph, engine, renderers
├── main.c            command-line front end (options, exit statuses, messages)
├── test_graphops.c   dependency-free test harness (420 checks)
├── samples/
│   └── sample.graph
├── Makefile          make / make test / make run / make clean
└── README.md
```

`graphops.c` is split into eight commented sections: buffer and UTF-8 helpers, strict UTF-8
validation, source reading and line splitting, script parsing, the binary min-heap, the
graph, the engine, and the renderers. `graphops.h` exposes the graph API and the heap so the
test binary can call them directly.

## Design notes

**Slices with explicit lengths, not C strings.** Every name is a `go_slice` (`ptr` + `len`).
`go_slice_compare` is `memcmp` over the common length and then a length comparison — since
UTF-8 preserves code-point order, byte order *is* code-point order, and because lengths are
explicit an embedded NUL is just another byte. The graph owns `malloc`'d copies of every
vertex and edge name, so script text can be freed independently. Output and error messages
are built with `go_buffer_append_n`, never `printf("%s")` on a name, so NULs survive intact
in stdout, stderr and JSON (`\u0000`).

**Sorted arrays, not hash maps.** Each vertex's edges live in a dynamic array kept sorted by
neighbour name; the vertex array itself is kept sorted by name. `vertex_lower_bound` and
`edge_lower_bound` are binary searches that return where a matching entry is or where a new
one belongs; insertion shifts the tail with `memmove`. A subtle trap is auto-creating both
endpoints of an edge: inserting the second vertex can shift the first one's index, so
`go_graph_add_edge` looks both indices up again after ensuring the vertices.

**Two adjacency entries, one edge.** In the undirected variant `addEdge U V W` stores `U -> V`
and `V -> U` but counts the edge once in `edges`; `removeEdge` frees and removes both
entries. In the directed variant only `U -> V` exists. Because undirected adjacency holds both
directions, BFS, DFS and Dijkstra need no special case: they always follow outgoing entries.

**Iterative everything, heap from scratch.** BFS, DFS, `connected` and `components` allocate
their visited/queue/stack arrays for `vertex_count` vertices (every vertex enters at most
once) and loop with explicit indices — no recursion, so a 1,000-vertex chain is fine. The
heap (`go_min_heap`) is an array-backed complete binary tree: `push` appends and sifts up,
`pop` moves the last entry to the root and sifts down, comparing `(distance, vertex)` pairs.

**Dijkstra with lazy entries and strict improvements.** When a relaxation strictly improves
a neighbour's distance, the new candidate is pushed; older entries for the same vertex stay
in the heap and are skipped when popped after the vertex is settled (they still count in
`heapPops`). Because the heap orders ties by vertex index (code-point rank) and edges relax
in sorted order, equal-cost paths are resolved the same way everywhere: the smaller vertex
name settles first, and only a strict `<` improvement changes a predecessor, so the first
shortest path found is kept.

**Overflow is an error, not a wrap.** Distances are `int64_t`. Before computing
`entry.distance + edge->weight`, Dijkstra checks `entry.distance > GO_MAX_WEIGHT - weight`
and builds `distance overflow on edge 'U' -> 'V'.`. A distance that is exactly
`GO_MAX_WEIGHT` is allowed; `MAX_WEIGHT + 0` is fine and `MAX_WEIGHT + 1` is not. Signed
overflow is undefined behaviour in C, so the check happens before the addition — and UBSan
confirms the addition is never reached in an overflowing case.

**Weak components for directed graphs.** `components` is defined as weakly connected
components in both variants. For the undirected variant the out-neighbours are all the
neighbours; for the directed variant each BFS step also walks incoming arcs (scanning the
sorted vertex array for vertices with an edge to the current vertex), so an arc connects its
two endpoints regardless of direction. Member indices are sorted ascending (index order is
name order because the vertex array is sorted) before printing, and seeds are visited in
code-point order, so components are ordered by their smallest member.

**Weight validation is parsing.** `parse_weight` checks the weight while parsing: ASCII
digits only, accumulated in `uint64_t` against the limit with `value > (limit - digit) / 10`,
and errors point at the weight token's column in code points. A negative weight is therefore
a syntax error, reported before an earlier line's runtime error — the same "whole script
parsed first" rule as the previous days.

**One parser for the command line too.** `main.c` parses arguments by hand rather than with
`getopt`, for the same reason as the previous days: three implementations of a specification
should accept the same arguments and print the same usage and error messages byte for byte.

## Running

```bash
cd c/day-013-graph
make                                        # builds ./graphops
make test                                   # builds and runs ./test_graphops
make run                                    # runs samples/sample.graph
./graphops --variant directed samples/sample.graph
./graphops --stats samples/sample.graph
./graphops --json samples/sample.graph
printf 'addEdge a b 3\nshortestPath a b\n' | ./graphops
make clean
```

A C11 compiler (`cc`, `gcc` or `clang`) and `make`. The code builds cleanly with
`-std=c11 -Wall -Wextra -Wpedantic`. To build with UBSan:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O1 -g -fsanitize=undefined -fno-sanitize-recover=all \
   -o test_graphops_ubsan test_graphops.c graphops.c && ./test_graphops_ubsan
```

## Example output

```
$ ./graphops samples/sample.graph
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
$ ./graphops --stats samples/sample.graph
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
$ ./graphops --json samples/sample.graph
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
$ printf 'addEdge a b 4\naddEdge b a 1\nremoveEdge a c\n' | ./graphops
Error: <stdin>: line 3, column 1: edge 'a' -> 'c' not found.

$ printf 'addEdge a b 3\naddVertex z\nshortestPath a z\n' | ./graphops
Error: <stdin>: line 3, column 1: no path from 'a' to 'z'.

$ printf 'addEdge a b -1\n' | ./graphops
Error: <stdin>: line 1, column 13: invalid weight '-1': expected a non-negative integer.
```

## Tests

```bash
cd c/day-013-graph
make test
```

420 checks in `test_graphops.c` (a dependency-free harness; the process exits with status 1
if anything fails):

| Section | Covers |
|---------|--------|
| helpers | buffer with embedded NUL, `go_slice_compare` (ASCII, prefix, Korean/emoji/U+E000, NUL), UTF-8 decoding |
| heap | `go_min_heap` ordering by distance then index, empty pop, reverse insertion |
| graph basics | undirected/directed add/replace/remove, self-loop, duplicate vertex, auto-created endpoints, sorted neighbours, Unicode/U+E000/emoji/NUL names, dump, clear, query counters |
| traversals | BFS and DFS orders, marking on enqueue/push, `connected` symmetry/asymmetry, weak components, missing-vertex errors |
| Dijkstra | distances and paths for both variants, zero weights, tie-break by name, counters, stale pops, overflow, exact maximum, 300-vertex chain, 1,000-vertex directed chain |
| source / parser | strict UTF-8 and byte offsets, BOM, line splitting, every command, arity messages (1/2/3), weight parsing and errors, code-point columns, comments, inline `#` |
| engine | outputs for both variants, peaks, counters, runtime errors with positions, syntax beating runtime, Unicode and NUL names (including NUL in error messages and outputs) |
| reports | `go_json_quote` escaping (quotes, backslash, controls, NUL, non-ASCII), stats padding and row order, JSON key order and values |

`make test` prints `420 checks passed`. The test binary also passes under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`).

The three implementations are cross-checked with `cmp` on 373 cases — stdout, stderr and
exit status for operation output, `--stats`, `--json`, both variants, BFS/DFS/connected/
components, Dijkstra distances and paths, zero weights, disconnected graphs, overflow,
tie-breaking, updates and removals, stress scripts, Korean, emoji, U+E000 and NUL vertex
names, CRLF, bare CR, BOM, every syntax and runtime error, invalid UTF-8, missing files,
directories, standard input and CLI usage — and all 373 are byte-identical.
