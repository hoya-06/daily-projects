/*
 * Day 13 — weighted graph with sorted adjacency lists, BFS, DFS and Dijkstra
 * from scratch (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against a graph whose
 * vertices are a sorted array (binary search by name) and whose edges are a
 * sorted array per vertex; every traversal walks them in that order, so
 * Python, Java and C produce the same output and counters byte for byte.
 *
 * Dijkstra's algorithm uses a hand-written binary min-heap over
 * (distance, vertex index) entries — no library heap.
 *
 * Everything works without external libraries.
 */
#ifndef GRAPHOPS_H
#define GRAPHOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} go_buffer;

void go_buffer_init(go_buffer *buffer);
void go_buffer_free(go_buffer *buffer);
bool go_buffer_append_n(go_buffer *buffer, const char *text, size_t length);
bool go_buffer_append(go_buffer *buffer, const char *text);
bool go_buffer_append_char(go_buffer *buffer, char c);
bool go_buffer_append_size(go_buffer *buffer, size_t value);
bool go_buffer_append_i64(go_buffer *buffer, int64_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} go_slice;

/* Decodes one UTF-8 code point at bytes[index]; returns its byte width. */
size_t go_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point);

/* Appends the UTF-8 encoding of code_point (including U+0000 as one NUL byte). */
bool go_buffer_append_code_point(go_buffer *buffer, uint32_t code_point);

/*
 * Compares two slices byte by byte: -1, 0 or 1. UTF-8 byte order is Unicode
 * code-point order, and explicit lengths keep embedded NULs distinct.
 */
int go_slice_compare(go_slice left, go_slice right);

/* Whether two slices hold the same bytes (embedded NULs included). */
bool go_slice_equal(go_slice left, go_slice right);

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    go_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} go_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * appends the message (without the "Error: " prefix) to error.
 */
bool go_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          go_source *source, go_buffer *error);

/*
 * Reads a path (or standard input when path is "-"), then decodes and splits
 * it with go_source_from_bytes. The display name for standard input is
 * "<stdin>".
 */
bool go_read_source(const char *path, FILE *stdin_stream, go_source *source, go_buffer *error);

void go_source_free(go_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    GO_ADD_VERTEX,
    GO_ADD_EDGE,
    GO_REMOVE_EDGE,
    GO_HAS_EDGE,
    GO_NEIGHBORS,
    GO_DEGREE,
    GO_VERTICES,
    GO_EDGES,
    GO_EMPTY,
    GO_CLEAR,
    GO_BFS,
    GO_DFS,
    GO_CONNECTED,
    GO_COMPONENTS,
    GO_DISTANCES,
    GO_SHORTEST_PATH,
    GO_DUMP
} go_op_kind;

typedef struct {
    go_op_kind kind;
    size_t line;      /* 1-based line number */
    size_t column;    /* 1-based column of the command, in code points */
    go_slice args[2]; /* vertex arguments in order (addEdge keeps its two endpoint names) */
    size_t arg_count; /* 0, 1 or 2 */
    int64_t weight;   /* addEdge weight, else 0 */
} go_op;

typedef struct {
    go_op *ops;
    size_t count;
} go_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. The first problem
 * stops the parse and appends the complete "NAME: line N, column M: ..."
 * text to error.
 */
bool go_parse_source(const go_source *source, go_program *program, go_buffer *error);

void go_program_free(go_program *program);

/* -- binary min-heap ----------------------------------------------------- */

/* Largest weight and largest distance: 2^63 - 1. */
#define GO_MAX_WEIGHT ((int64_t)9223372036854775807LL)

typedef struct {
    int64_t distance;
    size_t vertex; /* index into the graph's sorted vertex array */
} go_heap_entry;

/* Array-backed binary min-heap ordered by distance then vertex index. */
typedef struct {
    go_heap_entry *items;
    size_t count;
    size_t capacity;
} go_min_heap;

void go_min_heap_init(go_min_heap *heap);
void go_min_heap_free(go_min_heap *heap);
bool go_min_heap_push(go_min_heap *heap, int64_t distance, size_t vertex);
bool go_min_heap_pop(go_min_heap *heap, go_heap_entry *out);

/* -- graph --------------------------------------------------------------- */

typedef struct {
    char *name; /* owned neighbour name bytes (may contain NUL) */
    size_t name_len;
    int64_t weight;
} go_edge;

typedef struct {
    char *name; /* owned vertex name bytes (may contain NUL) */
    size_t name_len;
    go_edge *edges; /* sorted ascending by neighbour name */
    size_t edge_count;
    size_t edge_capacity;
} go_vertex;

typedef struct {
    bool directed; /* false = undirected, true = directed */
    go_vertex *vertices; /* sorted ascending by name */
    size_t vertex_count;
    size_t vertex_capacity;
    size_t edge_count; /* undirected edges, or directed arcs */
    size_t adds;
    size_t removes;
    size_t lookups;
    size_t traversals;
    size_t dijkstra_runs;
    size_t relaxations;
    size_t heap_pushes;
    size_t heap_pops;
} go_graph;

void go_graph_init(go_graph *graph, bool directed);
void go_graph_free(go_graph *graph);

/*
 * Every operation that can fail at runtime returns false and fills message
 * (cleared first) with the reason, without the "NAME: line N, column M: "
 * prefix; the engine adds the position. Allocation failure is reported the
 * same way with an "out of memory" reason.
 */
bool go_graph_add_vertex(go_graph *graph, go_slice name, go_buffer *message);
bool go_graph_add_edge(go_graph *graph, go_slice from, go_slice to, int64_t weight,
                       go_buffer *message);
bool go_graph_remove_edge(go_graph *graph, go_slice from, go_slice to, go_buffer *message);

/* Queries that cannot fail: they bump the lookups counter. */
bool go_graph_has_edge(go_graph *graph, go_slice from, go_slice to);
size_t go_graph_query_vertices(go_graph *graph);
size_t go_graph_query_edges(go_graph *graph);
bool go_graph_query_empty(go_graph *graph);

/* neighbors: appends "[u(w), v(w)]" (no newline) to out. */
bool go_graph_neighbors(go_graph *graph, go_slice name, go_buffer *out, go_buffer *message);
/* degree: writes the degree into *result. */
bool go_graph_degree(go_graph *graph, go_slice name, size_t *result, go_buffer *message);

/* bfs / dfs: appends "[a, b, c]" (no newline) to out. */
bool go_graph_bfs(go_graph *graph, go_slice start, go_buffer *out, go_buffer *message);
bool go_graph_dfs(go_graph *graph, go_slice start, go_buffer *out, go_buffer *message);
/* connected: writes true/false into *result. */
bool go_graph_connected(go_graph *graph, go_slice from, go_slice to, bool *result,
                        go_buffer *message);
/* components: appends "[[a, b], [c]]" (no newline) to out. */
bool go_graph_components(go_graph *graph, go_buffer *out, go_buffer *message);

/* distances: appends "[a=0, b=3, c=inf]" (no newline) to out. */
bool go_graph_distances(go_graph *graph, go_slice start, go_buffer *out, go_buffer *message);
/* shortestPath: appends "[a, b, d] = 4" (no newline) to out. */
bool go_graph_shortest_path(go_graph *graph, go_slice from, go_slice to, go_buffer *out,
                            go_buffer *message);

/* dump: appends one "name: [n(w), ...]" line per vertex (with newlines) to out. */
bool go_graph_dump_lines(go_graph *graph, go_buffer *out);

/* -- vertex name list (for the reports) ---------------------------------- */

typedef struct {
    go_buffer data;    /* concatenated name bytes */
    size_t *offsets;   /* offset of each name inside data */
    size_t *lengths;   /* byte length of each name */
    size_t count;
    size_t capacity;
} go_name_list;

void go_name_list_init(go_name_list *list);
void go_name_list_free(go_name_list *list);

/* Collects every vertex name in code-point order into list (no counter change). */
bool go_graph_collect_names(const go_graph *graph, go_name_list *list);

/* Appends "[a, b]" (no newline) for the names in list. */
bool go_append_name_list(go_buffer *out, const go_name_list *list);

/* -- running a program --------------------------------------------------- */

typedef struct {
    bool directed; /* false = undirected, true = directed */
    go_buffer output; /* operation output lines */
    size_t vertices;
    size_t peak_vertices;
    size_t edges;
    size_t peak_edges;
    size_t operations;
    size_t adds;
    size_t removes;
    size_t lookups;
    size_t traversals;
    size_t dijkstra_runs;
    size_t relaxations;
    size_t heap_pushes;
    size_t heap_pops;
    go_name_list names; /* every vertex name in code-point order */
} go_result;

/*
 * Runs program on a fresh graph. A runtime failure leaves partial output
 * unreturned and appends the complete "NAME: line N, column M: ..." text to
 * error. Returns false on runtime failure or allocation failure.
 */
bool go_execute(const go_source *source, const go_program *program, bool directed,
                go_result *result, go_buffer *error);

void go_result_free(go_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Appends bytes quoted as a JSON string, keeping non-ASCII text readable. */
bool go_json_quote(go_buffer *out, const char *text, size_t length);

/* Each renderer appends the complete report into out. */
bool go_render_stats(const go_result *result, go_buffer *out);
bool go_render_json(const go_result *result, go_buffer *out);

#endif
