# Day 015 — DAG topological ordering + critical path (C)

A command-line runner for a **directed weighted graph** (a DAG model) built from scratch —
sorted vertex array, binary-search lookup, adjacency lists in insertion order — with
**Kahn's algorithm** driven by a **hand-written array-backed binary min-heap** keyed by
Unicode code-point order, **cycle detection**, and a forward/backward **dynamic programming**
pass over the topological order for the **critical path** (earliest/latest times, slack,
total project duration, and the lexicographically smallest critical path). No library heap,
no library sort, no library graph, no external dependencies — portable C11.

Vertices live in a sorted array (Unicode code-point order, compared as UTF-8 bytes with
explicit lengths so embedded NULs stay distinct), so a vertex's **index** is its rank in
code-point order; the heap stores vertex indices only and always emits the
code-point-smallest ready vertex. Every tie is broken by one deterministic rule, so the
topological order, the schedule, the critical path and every counter come out byte-identical
in Python, Java and C.

A small operation script drives it — `addVertex V`, `addEdge U V W`, `vertices`, `edges`,
`empty`, `toposort`, `schedule`, `criticalPath`, `dump`, `clear` — with `--stats`, `--json`
and exit statuses `0` / `2` / `3`. Weights are non-negative signed 64-bit integers (`0` to
`9223372036854775807`), validated by the parser before the script runs; the forward pass adds
weights with checked 64-bit addition (`base > DU_MAX_WEIGHT - weight`) so an overflow is a
clean runtime error. Inputs are strict UTF-8 (one leading BOM ignored, invalid bytes reported
with their byte offset), LF, CRLF and bare CR all end a line, columns are counted in code
points, and the whole script is parsed before anything runs.

The three implementations print byte-identical output; that equality is checked with `cmp`
over **499 cases** covering output, stats and JSON, diamonds, chains, disconnected graphs,
empty and single-vertex graphs, zero weights, parallel edges, tie-breaks, cycles of several
shapes, maximum weights and overflow, stress scripts (300-vertex chain, 200-vertex /
600-edge random DAG, 150 ready vertices, 16-vertex complete tie DAG, 120-vertex cycle),
Korean, emoji, U+E000 and NUL vertex names, BOM and line endings, every syntax and runtime
error with its position, invalid UTF-8, standard input and the CLI. The C binary is also run
under UBSan (`-fsanitize=undefined -fno-sanitize-recover=all`) on every case.

This is the C implementation of Day 015.

## Features

- **Graph from scratch**: a sorted array of `du_dag_vertex` entries (ascending by name in
  UTF-8 byte order, which is Unicode code-point order); a vertex is found by binary search
  and each vertex owns an array of outgoing `du_dag_edge` entries `(neighbor name, weight)`
  in insertion order. There is no hash map, no `qsort`, no library heap or graph.
- **`addVertex V`** adds a vertex (`vertex 'V' already exists.` on a duplicate).
  **`addEdge U V W`** requires both endpoints to exist (the first endpoint is checked first:
  `vertex 'U' does not exist.`), rejects self-loops
  (`self-loop on 'U' is not allowed.`), and keeps **parallel edges** in insertion order.
  Nothing is auto-created.
- **Kahn's algorithm with a hand-written binary min-heap**: `du_index_heap` is an
  array-backed min-heap of `size_t` vertex indices; it pushes every in-degree-0 vertex, pops
  the smallest index (the code-point-smallest ready vertex) at every step, and decrements the
  in-degree of its successors, pushing each as it reaches zero. `heap_pushes`, `heap_pops`
  and `comparisons` count the work performed.
- **Cycle detection**: when fewer than `|V|` vertices are emitted, the run fails with
  `cycle detected: [u, v, ...].` listing the vertices still holding an in-degree above zero
  (which includes vertices downstream of the cycle), in code-point order.
- **Forward / backward DP**: `earliest[v] = max(0, max_{u->v}(earliest[u] + w))` with
  **checked 64-bit addition** (`earliest time overflow on edge 'U' -> 'V'.`),
  `totalDuration = max_v earliest[v]` (0 when empty),
  `latest[u] = min(totalDuration, min_{u->v}(latest[v] - w))`,
  `slack[v] = latest[v] - earliest[v]`.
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
  output. Name byte strings may contain embedded NULs and are handled with explicit lengths
  everywhere — messages, dumps, stats and JSON included.
- **Explicit ownership**: every vertex name and edge neighbour is an owned copy freed on
  `du_dag_clear` / `du_dag_free`; the last-run name lists (`du_name_list`) are owned by the
  result and freed with `du_result_free`; a failed run frees everything it built.
- **Rich deterministic reports**: `--stats` key/value rows padded to 20 columns and `--json`
  with the same fields (name lists as one-line JSON arrays, non-ASCII kept readable).
- **A clean CLI**: `--stats`, `--json`, `-h`/`--help`, and exit statuses `0` success,
  `2` usage or script error, `3` unreadable script or invalid UTF-8.
- **620 checks** in a dependency-free harness; `-std=c11 -Wall -Wextra -Wpedantic` builds
  with zero warnings and UBSan reports nothing on the suite or the cross-check cases.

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
| **Code-point order** | Unicode code point order. Python `str` order, explicit code-point comparison in Java, UTF-8 byte comparison in C (`memcmp` over explicit lengths, which preserves code-point order and keeps embedded NUL distinct). |
| **Vertex model** | Vertices live in an array sorted ascending by name. A vertex's **index** is its position there, which is its rank in code-point order. Names are looked up by binary search. |
| **addVertex V** | Inserts `V` in code-point order; `adds++`. If `V` already exists: runtime error `vertex 'V' already exists.` (nothing changes). Prints nothing. |
| **addEdge U V W** | Requires `U` to exist, then `V` (`vertex 'V' does not exist.`); `U == V` is the runtime error `self-loop on 'U' is not allowed.`. Appends the arc `U -> V` with weight `W` to `U`'s adjacency list in insertion order; parallel edges are kept; `edges++`, `adds++`. Prints nothing. |
| **edges / vertices / empty** | Print the edge count (parallel edges counted separately), the vertex count, and `true` / `false` for an empty vertex array. |
| **dump** | One line per vertex in code-point order: `name: [n(w), ...]` — outgoing edges in insertion order. Empty adjacency prints `[]`. Read-only; changes no counter. |
| **clear** | Drops vertices, edges, and `lastDuration` / `lastOrder` / `lastCriticalPath` (so they show `-` / `null` again). Cumulative counters are kept. |
| **Kahn's algorithm** | Build the in-degree array by scanning every adjacency list once (each entry counted in `edgesExamined`). Push every in-degree-0 vertex (in code-point order), pop the smallest index from the binary min-heap, emit it, and for each outgoing edge (in insertion order) decrement the target's in-degree (counted in `edgesExamined`), pushing the target when it reaches zero. When fewer than `|V|` vertices are emitted: runtime error `cycle detected: [u, v, ...].` with the vertices whose in-degree is still above zero, in code-point order. |
| **Binary min-heap** | Array-backed complete binary tree of vertex indices; index `i` has parent `(i-1)/2` and children `2i+1`, `2i+2`. Push appends and sifts up while the item is smaller than its parent. Pop takes the root, moves the last item to the root (when the heap is not empty) and sifts down choosing the smaller child until the item is no larger. Comparisons counted: one per sift-up iteration; one for the right-vs-left child choice (only when a right child exists) plus one for the best-vs-current test per sift-down iteration. |
| **toposort** | `topoRuns++`, run Kahn's algorithm, record `lastOrder`, print `[a, b, c]` (`[]` when empty). Does not touch `lastDuration` or `lastCriticalPath`. |
| **Forward pass** | For each vertex `u` in topological order, for each outgoing edge `u -> v` of weight `w`: `edgesExamined++`; if `earliest[u] > 9223372036854775807 - w`: runtime error `earliest time overflow on edge 'U' -> 'V'.`; `candidate = earliest[u] + w`; `earliest[v] = max(earliest[v], candidate)`. `earliest` starts at 0. `totalDuration = max_v earliest[v]` (0 when empty). |
| **Backward pass** | `latest[v] = totalDuration` for all `v`; for each vertex `u` in reverse topological order, for each outgoing edge `u -> v` of weight `w`: `edgesExamined++`; `latest[u] = min(latest[u], latest[v] - w)`. Once the forward pass succeeded `latest[v] >= earliest[v] >= w`, so the subtraction never underflows. `slack[v] = latest[v] - earliest[v]`. |
| **schedule** | `scheduleRuns++`, run Kahn + both passes, record `lastDuration` and `lastOrder`, print one line per vertex in **topological order**: `name: earliest=E, latest=L, slack=S`. Nothing when the graph is empty. |
| **criticalPath** | `criticalRuns++`, run Kahn + both passes, record `lastDuration` and `lastOrder`. Critical vertices have slack 0; a **critical edge** is an arc `U -> V` with `slack[U] == 0`, `slack[V] == 0` and `earliest[U] + w == earliest[V]`. Start at the code-point-smallest **critical source** (in-degree 0 and slack 0); from the current vertex examine its outgoing edges (each counted in `edgesExamined`) and move to the code-point-smallest critical successor; repeat until none exists (a critical sink). Record `lastCriticalPath` and print `[a, b, c] = D`; an empty graph prints `[] = 0`. |
| **adds** | Successful `addVertex` and `addEdge` commands. |
| **topoRuns / scheduleRuns / criticalRuns** | Counts of `toposort`, `schedule` and `criticalPath` commands (each command counts only its own counter, even though all three run Kahn's algorithm internally). Incremented when the command starts, so a cycle still counts. |
| **heapPushes / heapPops / comparisons** | Heap work across all Kahn runs: every push, every pop, and every heap comparison (see the heap rule). Added to the graph totals by `dag_kahn` before it returns (on a cycle as well as on success). |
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
├── Makefile          cc -std=c11 -Wall -Wextra -Wpedantic; build, test, run, clean
├── dagops.h          public types and function declarations with ownership notes
├── dagops.c          UTF-8/buffer/source/parser, index heap, graph, Kahn, DP, engine, reports
├── main.c            hand-written CLI: options, exit statuses, messages
├── test_dagops.c     dependency-free test harness (620 checks)
├── samples/
│   └── sample.dag    a project DAG, parallel edges, a zero-weight source, clear, reuse
└── README.md
```

`dagops.c` is split into numbered sections: 1 growable byte buffer, UTF-8 helpers and slice
comparison; 2 strict UTF-8 validation; 3 source reading and line splitting; 4 script parsing
with code-point columns and weight validation; 5 the binary min-heap; 6 the graph, Kahn's
algorithm, the DP passes and the critical path; 7 the engine; 8 the stats and JSON renderers.

## Design notes

**Owned names and slices.** The decoded script owns its text; lines and tokens are `du_slice`
`(pointer, length)` pairs into it, so tokens may contain any byte except `\t`/`\n`/`\r` —
including NUL, which is why every comparison takes a length. A vertex **copies** its name
bytes on `du_dag_add_vertex`, and an edge **copies** its neighbour's name bytes on
`du_dag_add_edge`, so the graph stays valid after the source is freed. `du_slice_compare` is
`memcmp` over the common prefix plus a length tie-break: UTF-8 byte order equals Unicode
code-point order.

**A sorted array and index order.** `vertices` is a `du_dag_vertex` array kept ascending by
name; `vertex_lower_bound` is a binary search and `find_vertex` checks the lower bound for
equality. Because a vertex's index is its rank in code-point order, the heap only compares
`size_t` indices. Adjacency entries store the neighbour's **name** (owned bytes), so
inserting a new vertex never invalidates an edge: when an algorithm needs a neighbour's
index it uses `vertex_lower_bound` on that name (`find_vertex_index`, valid because every
stored edge names an existing vertex).

**A min-heap over indices, written out.** `du_index_heap` is a `size_t *items` array with
parent `(i - 1) / 2` and children `2i + 1`, `2i + 2`; `du_index_heap_push` appends and sifts
up, `du_index_heap_pop` moves the last item to the root and sifts down through the smaller
child. The comparison counts are part of the specification: push counts one per sift-up
iteration, pop counts one for `right < left` only when a right child exists and one for
`best < current` on every sift-down iteration. `pushes`, `pops` and `comparisons` live on
the heap and are added to the graph after each Kahn run.

**Kahn, twice-scanned edges.** `dag_kahn` allocates the in-degree and original in-degree
arrays, scans every adjacency list once to fill them, pushes every in-degree-0 vertex in
index order, then emits vertices one by one: popping the smallest index, appending it to the
order, and for each outgoing edge decrementing the target's in-degree and pushing it when it
reaches zero. Parallel edges each count in the in-degree and each decrement. The heap
counters are always added to the graph before returning, so a cycle still counts the work
done. When fewer than `|V|` vertices were emitted the message lists the vertices whose
in-degree is still above zero, in code-point order — the tail is not trimmed, so downstream
vertices are listed too, exactly as in Python and Java. On success it hands back the order
array and the original in-degrees (the critical path needs to know which critical vertices
are sources).

**Forward pass with checked addition.** `dag_compute_schedule` runs Kahn, then walks the
topological order computing `earliest[v] = max(0, max_{u->v}(earliest[u] + w))`. Before
every sum it checks `base > DU_MAX_WEIGHT - edge->weight` (unsigned-style comparison on
`int64_t` values that are all non-negative); the first overflow in topological order
(adjacency in insertion order) returns `false` with the positioned message. `duration` is
the maximum `earliest` (0 when empty). The backward pass fills `latest` with `duration` and
walks the order backwards taking `min(latest[v] - w)`. That subtraction cannot underflow
once the forward pass succeeded (`latest[v] >= earliest[v] >= earliest[u] + w >= w`), which
is noted in a comment next to the line.

**Why the greedy critical path is right.** A critical edge must be tight
(`earliest[u] + w == earliest[v]`) and join two zero-slack vertices; any source-to-sink path
of critical edges then has total weight equal to the duration. Among all such paths we want
the lexicographically smallest vertex sequence. Every critical path starts at a critical
source (in-degree 0 and slack 0) and ends at a critical sink, so the smallest first name is
the smallest critical source; from a critical vertex with outgoing edges some outgoing edge
must be critical (the `latest` minimum is attained on one of them), so picking the
code-point-smallest critical successor can never get stuck before a sink, and greedy choice
is exactly lexicographic minimality. With zero weights a longer path can win over a shorter
one (`[a, b, c]` beats `[a, c]`), and a zero-weight edge from a source not on any longest
path has positive slack and is skipped.

**Name lists that own their bytes.** `lastOrder` and `lastCriticalPath` point into graph
vertices that `clear` or `du_dag_free` will release, and names may contain NUL — so
`du_name_list` copies the name bytes into one growable buffer plus offset/length arrays.
`du_execute` moves the graph's lists into the result by value (re-initialising the graph's
fields) so `du_result_free` frees exactly what the result owns.

**Clear keeps the ledger.** `du_dag_clear` frees every vertex name and edge array, resets
the counts to zero and unsets the three last-run fields, but leaves every cumulative counter
alone. The engine tracks `peak_vertices` and `peak_edges` in `du_execute`, so peaks survive
a clear too.

**No printing from the core.** Every operation takes an output buffer and a message buffer:
results are appended to the caller's buffer, failures into the message without the
`NAME: line N, column M: ` prefix (the engine adds the position). `main.c` owns all I/O and
error printing, which is what makes the whole core testable in `test_dagops.c`.

**Weight validation is parsing.** The weight is part of the command syntax, so
`parse_weight` checks it before anything runs: ASCII digits only, accumulated in a
`uint64_t` with an overflow check against `DU_MAX_WEIGHT`, and errors point at the weight
token's column in code points.

## Building

```bash
cd c/day-015-dag-critical-path
make                      # cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o dagops main.c dagops.c
make test                 # builds ./test_dagops and runs the 620 checks
make run                  # ./dagops samples/sample.dag
make clean                # removes ./dagops and ./test_dagops
```

Works with gcc, clang or any C11 compiler; no external libraries. The code compiles with
zero warnings under `-std=c11 -Wall -Wextra -Wpedantic` and was checked under UBSan
(`-fsanitize=undefined -fno-sanitize-recover=all`) with no diagnostics.

Without `make`:

```bash
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o dagops main.c dagops.c
./dagops --stats samples/sample.dag
cc -std=c11 -Wall -Wextra -Wpedantic -O2 -o test_dagops test_dagops.c dagops.c
./test_dagops
```

## Example output

```
$ ./dagops samples/sample.dag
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
$ ./dagops --stats samples/sample.dag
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
$ ./dagops --json samples/sample.dag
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
$ printf 'addVertex 가\naddVertex 👋\naddEdge 가 👋 3\nschedule\ncriticalPath\n' | ./dagops
가: earliest=0, latest=0, slack=0
👋: earliest=3, latest=3, slack=0
[가, 👋] = 3

$ printf 'addVertex a\naddVertex b\naddEdge a b 1\naddEdge b a 1\ncriticalPath\n' | ./dagops
Error: <stdin>: line 5, column 1: cycle detected: [a, b].

$ printf '  addEdge a b -1\n' | ./dagops
Error: <stdin>: line 1, column 15: invalid weight '-1': expected a non-negative integer.

$ printf 'addVertex a\naddEdge a a 1\n' | ./dagops
Error: <stdin>: line 2, column 1: self-loop on 'a' is not allowed.

$ printf 'addVertex a\naddVertex b\naddVertex c\naddEdge a b 9223372036854775807\naddEdge b c 1\nschedule\n' | ./dagops
Error: <stdin>: line 6, column 1: earliest time overflow on edge 'b' -> 'c'.
```

## Tests

```bash
cd c/day-015-dag-critical-path
make test
```

620 checks in `test_dagops.c`, a dependency-free harness that prints `620 checks passed`
and exits non-zero if anything fails. `make test` builds with
`-std=c11 -Wall -Wextra -Wpedantic -O2` and the build has zero warnings; the suite also
passes under `-fsanitize=undefined -fno-sanitize-recover=all`.

| Section | Covers |
|---------|--------|
| helper / heap | buffer, slice comparison (code points, U+E000 vs emoji, embedded NUL), JSON quoting, name-list append/JSON; heap order, comparison counts, empty pop, sift-down through the smaller child |
| graph state | empty state and counters, sorted vertex array, duplicate vertex, missing endpoints (first wins), self-loop after existence, parallel edges, dump format, Unicode (U+E000 ordering) and NUL names, messages with embedded NUL bytes |
| toposort | empty, single vertex, diamond with hand-checked counters, chain added backwards, growing ready set, parallel edges in in-degree, two-vertex cycle, cycle with tail and downstream, cycle keeps `lastOrder`, topo leaves duration untouched |
| schedule | empty, single vertex, project diamond, disconnected components sharing the duration, zero weights, parallel edges taking the maximum, maximum weight boundary, overflow message, zero + maximum, run counters and edge passes, cycle |
| criticalPath | empty, single vertex, chain, lexicographic tie, tie by name not insertion order, disconnected component excluded, zero-weight longer path, zero-weight detour tie, skipping smaller non-critical successor, skipping a non-critical shortcut, Unicode names, overflow, cycle |
| dump / clear | dump format, clear resets state and keeps counters, reuse after clear |
| randomized | 12 random DAGs (vertices added in a shuffled order) against an independent Kahn reference, independent forward/backward relaxation, schedule lines byte for byte, critical path is a chain of edges weighing the duration |
| stress | 300-vertex chain (602 operations, 900 heap pushes), 150 ready vertices, 150-vertex / 450-edge random DAG |
| source / parser | strict UTF-8 decoding and offsets, BOM, double BOM, CRLF/bare CR/mixed terminators, overlong/surrogate/too-high rejection, NUL lines; every command's syntax error with position, weight parsing errors, code-point columns, NUL in command and weight tokens, comments, inline `#`, tabs, parse-before-run |
| engine / reports | operation output, counters, peaks surviving clear, last results surviving later queries, every runtime error with its position, partial output discarded, Unicode and NUL error bytes; every stats row, dash/null values, empty lists, JSON fields, large values, escaping |
