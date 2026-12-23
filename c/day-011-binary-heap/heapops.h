/*
 * Day 11 — binary heap (priority queue) from scratch with two variants (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against either a min-heap or
 * a max-heap: an array-backed complete binary tree with parent/child index
 * arithmetic, comparing keys by Unicode code point (UTF-8 byte order) and
 * breaking equal-key ties by insertion sequence number (FIFO).
 *
 * Everything works without external libraries.
 */
#ifndef HEAPOPS_H
#define HEAPOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} bo_buffer;

void bo_buffer_init(bo_buffer *buffer);
void bo_buffer_free(bo_buffer *buffer);
bool bo_buffer_append_n(bo_buffer *buffer, const char *text, size_t length);
bool bo_buffer_append(bo_buffer *buffer, const char *text);
bool bo_buffer_append_char(bo_buffer *buffer, char c);
bool bo_buffer_append_size(bo_buffer *buffer, size_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} bo_slice;

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    bo_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} bo_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * appends the message (without the "Error: " prefix) to error.
 */
bool bo_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          bo_source *source, bo_buffer *error);

/*
 * Reads a path (or standard input when source is "-"), then decodes and
 * splits it with bo_source_from_bytes. The display name for standard input
 * is "<stdin>".
 */
bool bo_read_source(const char *path, FILE *stdin_stream, bo_source *source,
                    bo_buffer *error);

void bo_source_free(bo_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    BO_PUSH,
    BO_POP,
    BO_PEEK,
    BO_SIZE,
    BO_EMPTY,
    BO_CLEAR,
    BO_CONTAINS,
    BO_DELETE,
    BO_BUILD,
    BO_SORT,
    BO_DUMP
} bo_op_kind;

typedef struct {
    bo_slice key;
    bo_slice value;
} bo_pair;

typedef struct {
    bo_op_kind kind;
    size_t line;    /* 1-based line number */
    size_t column;  /* 1-based column of the command, in code points */
    bo_slice key;   /* first argument (push key, contains/delete key) */
    bo_slice value; /* second argument (push value) */
    bo_pair *pairs; /* build entries (owned), NULL for other commands */
    size_t pair_count;
} bo_op;

typedef struct {
    bo_op *ops;
    size_t count;
} bo_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. The first problem
 * stops the parse and appends the complete "NAME: line N, column M: ..."
 * text to error.
 */
bool bo_parse_source(const bo_source *source, bo_program *program, bo_buffer *error);

void bo_program_free(bo_program *program);

/* -- binary heap --------------------------------------------------------- */

typedef enum {
    BO_VARIANT_MIN,
    BO_VARIANT_MAX
} bo_variant;

typedef struct {
    bo_slice key;
    bo_slice value;
    uint64_t seq;
} bo_entry;

typedef struct {
    bo_variant variant;
    bo_entry *entries; /* capacity slots; size active entries at the front */
    size_t size;
    size_t capacity;
    uint64_t next_seq;
    size_t comparisons;
    size_t swaps;
    size_t sift_ups;
    size_t sift_downs;
    size_t reallocations;
} bo_heap;

void bo_heap_init(bo_heap *heap, bo_variant variant);
void bo_heap_free(bo_heap *heap);

/* Compares two keys in Unicode code-point order (UTF-8 byte order): -1, 0, 1. */
int bo_compare_keys(const bo_slice *left, const bo_slice *right);

/* Grows the backing array; false only on allocation failure. */
bool bo_heap_push(bo_heap *heap, bo_slice key, bo_slice value);

/* Removes the top entry into out; false when the heap is empty. */
bool bo_heap_pop(bo_heap *heap, bo_entry *out);

/* Copies the top entry into out without removing it; false when empty. */
bool bo_heap_peek(const bo_heap *heap, bo_entry *out);

/* Whether any entry has key (linear scan in array order, counts comparisons). */
bool bo_heap_contains(bo_heap *heap, bo_slice key);

/* Removes the first entry with key in array order; false when absent. */
bool bo_heap_delete(bo_heap *heap, bo_slice key);

/* Removes every entry; capacity and counters are kept. */
void bo_heap_clear(bo_heap *heap);

/* Replaces the contents with pairs and runs bottom-up Floyd heapify. */
bool bo_heap_build(bo_heap *heap, const bo_pair *pairs, size_t count);

/* Appends "key=value\n" lines in heapsort extraction order (non-destructive). */
bool bo_heap_sort_lines(bo_heap *heap, bo_buffer *out);

/* Appends pre-order tree lines "<indent><index>: <key>=<value>\n". */
bool bo_heap_dump_lines(const bo_heap *heap, bo_buffer *out);

/* -- running a program --------------------------------------------------- */

typedef struct {
    bo_buffer output; /* operation output lines */
    bo_variant variant;
    size_t size;
    size_t peak_size;
    size_t capacity;
    size_t operations;
    size_t pushes;
    size_t pops;
    size_t deletes;
    size_t builds;
    size_t sorts;
    size_t comparisons;
    size_t swaps;
    size_t sift_ups;
    size_t sift_downs;
    size_t reallocations;
    bo_entry *entries; /* final entries in array order, pointing into source text */
    size_t entry_count;
} bo_result;

/*
 * Runs program on a fresh heap of the named variant ("min" or "max"). A
 * runtime failure leaves partial output unreturned and appends the complete
 * "NAME: line N, column M: ..." text to error.
 */
bool bo_execute(const bo_source *source, const bo_program *program, const char *variant,
                bo_result *result, bo_buffer *error);

void bo_result_free(bo_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Appends bytes quoted as a JSON string, keeping non-ASCII text readable. */
bool bo_json_quote(bo_buffer *out, const char *text, size_t length);

/* Each renderer appends the complete report into out. */
bool bo_render_stats(const bo_result *result, bo_buffer *out);
bool bo_render_json(const bo_result *result, bo_buffer *out);

#endif
