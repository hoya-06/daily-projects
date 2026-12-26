/*
 * Day 14 — weighted graph with sorted adjacency lists, BFS, DFS and Dijkstra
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
#ifndef DSUOPS_H
#define DSUOPS_H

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
    DU_ADD,
    DU_UNION,
    DU_FIND,
    DU_SAME,
    DU_SIZE,
    DU_COMPONENTS,
    DU_EDGE,
    DU_MST,
    DU_DUMP,
    DU_CLEAR
} du_op_kind;

typedef struct {
    du_op_kind kind;
    size_t line;      /* 1-based line number */
    size_t column;    /* 1-based column of the command, in code points */
    du_slice args[2]; /* vertex arguments in order (edge keeps its two endpoint names) */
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


/* -- disjoint set union and Kruskal -------------------------------------- */

/*
 * Largest weight, and largest MST total weight: 2^63 - 1.
 */
#define DU_MAX_WEIGHT ((int64_t)9223372036854775807LL)

/* One recorded undirected edge: vertex indices and a weight. */
typedef struct {
    size_t u; /* index of the code-point-smaller endpoint */
    size_t v; /* index of the larger endpoint */
    int64_t weight;
} du_edge;

/*
 * Disjoint set union over two arrays indexed by vertex index (the position
 * of the vertex in the vertex array, which grows in insertion order):
 *
 *   parent[i]   the parent of vertex i; a root is its own parent
 *   sizes[i]    number of vertices in the set rooted at i (meaningful at roots)
 *
 * Vertex names are slices into the decoded source text, compared by UTF-8
 * byte order (= Unicode code-point order, embedded NULs distinguished by
 * explicit lengths). There is no hash map, no library sort and no library
 * graph.
 */
typedef struct {
    du_slice *names; /* vertex names in insertion order */
    size_t vertex_count;
    size_t vertex_capacity;
    size_t *parent;
    size_t *sizes;
    du_edge *edges; /* recorded edges in insertion order */
    size_t edge_count;
    size_t edge_capacity;
    size_t component_count;
    size_t adds;
    size_t unions;
    size_t noops;
    size_t finds;
    size_t find_steps;
    size_t path_compressions;
    size_t mst_runs;
    size_t sorts;
    size_t comparisons;
    size_t edges_examined;
    size_t edges_accepted;
    bool has_mst_weight; /* false before the first mst and after clear */
    int64_t last_mst_weight;
} du_set;

void du_set_init(du_set *set);
void du_set_free(du_set *set);
/* Drops vertices, edges, DSU state and lastMstWeight; cumulative counters stay. */
void du_set_clear(du_set *set);

/*
 * Every operation that can fail at runtime returns false and fills message
 * (cleared first) with the reason, without the "NAME: line N, column M: "
 * prefix; the engine adds the position. Allocation failure is reported the
 * same way with an "out of memory" reason.
 */
bool du_set_add(du_set *set, du_slice name, du_buffer *message);
bool du_set_union(du_set *set, du_slice first, du_slice second, du_buffer *message);
/* find: appends the root's name (no newline) to out. */
bool du_set_find(du_set *set, du_slice name, du_buffer *out, du_buffer *message);
/* same: writes true/false into *result. */
bool du_set_same(du_set *set, du_slice first, du_slice second, bool *result,
                 du_buffer *message);
/* size: writes the component size into *result. */
bool du_set_size_of(du_set *set, du_slice name, size_t *result, du_buffer *message);
/* components: appends "[[a, b], [c]]" (no newline) to out. */
bool du_set_components(du_set *set, du_buffer *out, du_buffer *message);
bool du_set_add_edge(du_set *set, du_slice first, du_slice second, int64_t weight,
                     du_buffer *message);
/* mst: appends the report line and a newline to out. */
bool du_set_mst(du_set *set, du_buffer *out, du_buffer *message);
/* dump: appends one "name: parent=P, size=S, root=R" line per vertex (with newlines). */
bool du_set_dump_lines(du_set *set, du_buffer *out);

/* -- running a program --------------------------------------------------- */

typedef struct {
    du_buffer output; /* operation output lines */
    size_t vertices;
    size_t peak_vertices;
    size_t edges;
    size_t component_count;
    size_t operations;
    size_t adds;
    size_t unions;
    size_t noops;
    size_t finds;
    size_t find_steps;
    size_t path_compressions;
    size_t mst_runs;
    size_t sorts;
    size_t comparisons;
    size_t edges_examined;
    size_t edges_accepted;
    bool has_mst_weight;
    int64_t last_mst_weight;
} du_result;

/*
 * Runs program on a fresh disjoint-set union. A runtime failure leaves
 * partial output unreturned and appends the complete
 * "NAME: line N, column M: ..." text to error. Returns false on runtime
 * failure or allocation failure.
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
