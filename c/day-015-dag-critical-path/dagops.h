/*
 * Day 15 — DAG topological ordering and critical path (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against a directed weighted
 * graph whose vertices are a sorted array (binary search by name) and whose
 * adjacency lists hold outgoing edges in insertion order, so Python, Java and
 * C produce the same output and counters byte for byte.
 *
 * Kahn's algorithm uses a hand-written array-backed binary min-heap of
 * vertex indices; a forward and a backward pass over the topological order
 * compute earliest/latest times, slack and the critical path — no library
 * heap, no library graph, no external libraries.
 */
#ifndef DAGOPS_H
#define DAGOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} du_buffer;

void du_buffer_init(du_buffer *buffer);
void du_buffer_free(du_buffer *buffer);
bool du_buffer_append_n(du_buffer *buffer, const char *text, size_t length);
bool du_buffer_append(du_buffer *buffer, const char *text);
bool du_buffer_append_char(du_buffer *buffer, char c);
bool du_buffer_append_size(du_buffer *buffer, size_t value);
bool du_buffer_append_i64(du_buffer *buffer, int64_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} du_slice;

/* Decodes one UTF-8 code point at bytes[index]; returns its byte width. */
size_t du_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point);

/* Appends the UTF-8 encoding of code_point (including U+0000 as one NUL byte). */
bool du_buffer_append_code_point(du_buffer *buffer, uint32_t code_point);

/*
 * Compares two slices byte by byte: -1, 0 or 1. UTF-8 byte order is Unicode
 * code-point order, and explicit lengths keep embedded NULs distinct.
 */
int du_slice_compare(du_slice left, du_slice right);

/* Whether two slices hold the same bytes (embedded NULs included). */
bool du_slice_equal(du_slice left, du_slice right);

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    du_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} du_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * appends the message (without the "Error: " prefix) to error.
 */
bool du_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          du_source *source, du_buffer *error);

/*
 * Reads a path (or standard input when path is "-"), then decodes and splits
 * it with du_source_from_bytes. The display name for standard input is
 * "<stdin>".
 */
bool du_read_source(const char *path, FILE *stdin_stream, du_source *source, du_buffer *error);

void du_source_free(du_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    DU_ADD_VERTEX,
    DU_ADD_EDGE,
    DU_VERTICES,
    DU_EDGES,
    DU_EMPTY,
    DU_CLEAR,
    DU_TOPOSORT,
    DU_SCHEDULE,
    DU_CRITICAL_PATH,
    DU_DUMP
} du_op_kind;

typedef struct {
    du_op_kind kind;
    size_t line;      /* 1-based line number */
    size_t column;    /* 1-based column of the command, in code points */
    du_slice args[2]; /* vertex arguments in order (addEdge keeps its two endpoints) */
    size_t arg_count; /* 0, 1 or 2 */
    int64_t weight;   /* edge weight, else 0 */
} du_op;

typedef struct {
    du_op *ops;
    size_t count;
} du_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. The first problem
 * stops the parse and appends the complete "NAME: line N, column M: ..."
 * text to error.
 */
bool du_parse_source(const du_source *source, du_program *program, du_buffer *error);

void du_program_free(du_program *program);

/* -- name lists (for lastOrder and lastCriticalPath) --------------------- */

/* An owned list of name byte strings (embedded NULs allowed). */
typedef struct {
    du_buffer data;   /* concatenated name bytes */
    size_t *offsets;  /* start of each name inside data */
    size_t *lengths;
    size_t count;
    size_t capacity;
} du_name_list;

void du_name_list_init(du_name_list *list);
void du_name_list_free(du_name_list *list);
/* Replaces the contents with copies of the first count slices of names. */
bool du_name_list_set(du_name_list *list, const du_slice *names, size_t count);
/* Appends "[a, b]" to out. */
bool du_name_list_append(du_buffer *out, const du_name_list *list);
/* Appends ["a", "b"] (JSON strings) to out. */
bool du_name_list_append_json(du_buffer *out, const du_name_list *list);

/* -- binary min-heap of vertex indices ----------------------------------- */

/*
 * Array-backed binary min-heap keyed by vertex index. Because the graph's
 * vertex array is sorted by name, index order is Unicode code-point order,
 * so the smallest index is the code-point-smallest vertex. `pushes`, `pops`
 * and `comparisons` count the work done: one comparison per sift-up
 * iteration, and one for the right-vs-left choice (when a right child
 * exists) plus one for the best-vs-current test per sift-down iteration.
 */
typedef struct {
    size_t *items;
    size_t count;
    size_t capacity;
    size_t pushes;
    size_t pops;
    size_t comparisons;
} du_index_heap;

void du_index_heap_init(du_index_heap *heap);
void du_index_heap_free(du_index_heap *heap);
/* Appends vertex and sifts it up; returns false on allocation failure. */
bool du_index_heap_push(du_index_heap *heap, size_t vertex);
/* Removes the smallest index into *out_vertex; false when the heap is empty. */
bool du_index_heap_pop(du_index_heap *heap, size_t *out_vertex);

/* -- directed weighted graph, Kahn and DP -------------------------------- */

/* Largest weight, and largest duration: 2^63 - 1. */
#define DU_MAX_WEIGHT ((int64_t)9223372036854775807LL)

/* One outgoing edge: the neighbour's owned name bytes and the weight. */
typedef struct {
    char *name;
    size_t name_len;
    int64_t weight;
} du_dag_edge;

/* One vertex: owned name bytes and its outgoing edges in insertion order. */
typedef struct {
    char *name;
    size_t name_len;
    du_dag_edge *edges;
    size_t edge_count;
    size_t edge_capacity;
} du_dag_vertex;

/*
 * Directed weighted graph over a sorted array of vertices (sorted by name in
 * UTF-8 byte order = Unicode code-point order, compared with explicit
 * lengths so embedded NULs stay distinct). Parallel edges are kept in
 * insertion order. Counters are cumulative across clear; lastDuration,
 * lastOrder and lastCriticalPath belong to the most recent run and are reset
 * by clear.
 */
typedef struct {
    du_dag_vertex *vertices;
    size_t vertex_count;
    size_t vertex_capacity;
    size_t edge_count;

    size_t adds;
    size_t topo_runs;
    size_t schedule_runs;
    size_t critical_runs;
    size_t heap_pushes;
    size_t heap_pops;
    size_t comparisons;
    size_t edges_examined;

    bool has_duration;
    int64_t last_duration;
    bool has_order;
    du_name_list last_order;
    bool has_critical_path;
    du_name_list last_critical_path;
} du_dag_graph;

void du_dag_init(du_dag_graph *graph);
void du_dag_free(du_dag_graph *graph);
/* Drops vertices, edges and last-run results; cumulative counters stay. */
void du_dag_clear(du_dag_graph *graph);

/*
 * Every operation that can fail at runtime returns false and fills message
 * (cleared first) with the reason, without the "NAME: line N, column M: "
 * prefix; the engine adds the position. Allocation failure is reported the
 * same way with an "out of memory" reason.
 */
bool du_dag_add_vertex(du_dag_graph *graph, du_slice name, du_buffer *message);
bool du_dag_add_edge(du_dag_graph *graph, du_slice from, du_slice to, int64_t weight,
                     du_buffer *message);
/* toposort: appends the report line and a newline to out. */
bool du_dag_toposort(du_dag_graph *graph, du_buffer *out, du_buffer *message);
/* schedule: appends one "name: earliest=E, latest=L, slack=S" line per vertex. */
bool du_dag_schedule(du_dag_graph *graph, du_buffer *out, du_buffer *message);
/* criticalPath: appends "[a, b, c] = D" and a newline to out. */
bool du_dag_critical_path(du_dag_graph *graph, du_buffer *out, du_buffer *message);
/* dump: appends one "name: [n(w), ...]" line per vertex (with newlines). */
bool du_dag_dump_lines(du_dag_graph *graph, du_buffer *out);

/* -- running a program --------------------------------------------------- */

typedef struct {
    du_buffer output; /* operation output lines */
    size_t vertices;
    size_t peak_vertices;
    size_t edges;
    size_t peak_edges;
    size_t operations;
    size_t adds;
    size_t topo_runs;
    size_t schedule_runs;
    size_t critical_runs;
    size_t heap_pushes;
    size_t heap_pops;
    size_t comparisons;
    size_t edges_examined;
    bool has_duration;
    int64_t last_duration;
    bool has_order;
    du_name_list last_order;
    bool has_critical_path;
    du_name_list last_critical_path;
} du_result;

/*
 * Runs program on a fresh graph. A runtime failure leaves partial output
 * unreturned and appends the complete "NAME: line N, column M: ..." text to
 * error. Returns false on runtime failure or allocation failure.
 */
bool du_execute(const du_source *source, const du_program *program,
                du_result *result, du_buffer *error);

void du_result_free(du_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Appends bytes quoted as a JSON string, keeping non-ASCII text readable. */
bool du_json_quote(du_buffer *out, const char *text, size_t length);

/* Each renderer appends the complete report into out. */
bool du_render_stats(const du_result *result, du_buffer *out);
bool du_render_json(const du_result *result, du_buffer *out);

#endif
