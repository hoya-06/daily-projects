/*
 * Day 8 — double-ended queue with two interchangeable backends (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against either a growable
 * circular array (ring buffer) or a doubly linked list; both backends obey
 * the same rules and produce the same bytes. Output is collected into a
 * byte buffer and the reports are rendered into byte buffers too, so values
 * may contain any byte sequence the script allows.
 *
 * Everything works without external libraries.
 */
#ifndef DEQUEOPS_H
#define DEQUEOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* Capacity of a new array deque before it grows. */
#define DQ_INITIAL_CAPACITY 8

/* Largest accepted `get` index and `--capacity` value. */
#define DQ_MAX_INDEX 1000000UL

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} dq_buffer;

void dq_buffer_init(dq_buffer *buffer);
void dq_buffer_free(dq_buffer *buffer);
bool dq_buffer_append_n(dq_buffer *buffer, const char *text, size_t length);
bool dq_buffer_append(dq_buffer *buffer, const char *text);
bool dq_buffer_append_char(dq_buffer *buffer, char c);
bool dq_buffer_append_size(dq_buffer *buffer, size_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} dq_slice;

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;         /* display name: the path, or "<stdin>" */
    char *text;         /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    dq_slice *lines;    /* lines without terminators, pointing into text */
    size_t line_count;
} dq_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * writes the message into message (without the "Error: " prefix).
 */
bool dq_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          dq_source *source, char *message, size_t message_len);

/*
 * Reads a path (or standard input when source is "-"), then decodes and
 * splits it with dq_source_from_bytes. The display name for standard input
 * is "<stdin>".
 */
bool dq_read_source(const char *path, FILE *stdin_stream, dq_source *source, char *message,
                    size_t message_len);

void dq_source_free(dq_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    DQ_PUSH_FRONT,
    DQ_PUSH_BACK,
    DQ_POP_FRONT,
    DQ_POP_BACK,
    DQ_PEEK_FRONT,
    DQ_PEEK_BACK,
    DQ_GET,
    DQ_SIZE,
    DQ_EMPTY,
    DQ_CLEAR,
    DQ_DUMP
} dq_op_kind;

typedef struct {
    dq_op_kind kind;
    size_t line;    /* 1-based line number */
    size_t column;  /* 1-based column of the command, in code points */
    dq_slice value; /* argument of a push command */
    size_t index;   /* argument of get */
} dq_op;

typedef struct {
    dq_op *ops;
    size_t count;
} dq_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. The first problem
 * stops the parse and sets message to the complete
 * "NAME: line N, column M: ..." text.
 */
bool dq_parse_source(const dq_source *source, dq_program *program, char *message,
                     size_t message_len);

void dq_program_free(dq_program *program);

/* -- deque backends (exposed so the test harness can exercise them) ------ */

typedef struct dq_node {
    dq_slice value;
    struct dq_node *prev;
    struct dq_node *next;
} dq_node;

typedef struct {
    const char *backend; /* "array" or "list" */
    bool bounded;        /* true when a capacity limit was given */
    size_t limit;        /* the limit when bounded */
    size_t size;
    /* array backend */
    dq_slice *slots;
    size_t capacity;
    size_t head;
    size_t reallocations;
    /* linked-list backend */
    dq_node *list_head;
    dq_node *list_tail;
} dq_deque;

/*
 * Creates a deque of the named backend ("array" or "list"). An unbounded
 * deque has limit 0 and bounded false.
 */
bool dq_deque_init(dq_deque *deque, const char *backend, bool bounded, size_t limit,
                   char *message, size_t message_len);
void dq_deque_free(dq_deque *deque);

/* Each operation returns false and writes the reason into message on failure. */
bool dq_push_front(dq_deque *deque, dq_slice value, char *message, size_t message_len);
bool dq_push_back(dq_deque *deque, dq_slice value, char *message, size_t message_len);
bool dq_pop_front(dq_deque *deque, dq_slice *out, char *message, size_t message_len);
bool dq_pop_back(dq_deque *deque, dq_slice *out, char *message, size_t message_len);
bool dq_peek_front(const dq_deque *deque, dq_slice *out, char *message, size_t message_len);
bool dq_peek_back(const dq_deque *deque, dq_slice *out, char *message, size_t message_len);
bool dq_get(const dq_deque *deque, size_t index, dq_slice *out, char *message,
            size_t message_len);
bool dq_clear(dq_deque *deque, char *message, size_t message_len);

/* Writes the values joined by ", " (no brackets) into out. */
bool dq_deque_join(const dq_deque *deque, dq_buffer *out);

/* -- running a program --------------------------------------------------- */

typedef struct {
    dq_buffer output;      /* operation output lines */
    const char *backend;
    bool has_capacity;
    size_t capacity;
    bool bounded;
    size_t limit;
    size_t size;
    size_t peak_size;
    size_t operations;
    size_t pushes;
    size_t pops;
    size_t reallocations;
    bool has_nodes;
    size_t nodes;
    dq_slice *contents;    /* final contents, pointing into the source text */
    size_t content_count;
} dq_result;

/*
 * Runs program on a fresh deque. A runtime failure leaves partial output
 * unreturned and sets message to the complete "NAME: line N, column M: ..."
 * text.
 */
bool dq_execute(const dq_source *source, const dq_program *program, const char *backend,
                bool bounded, size_t limit, dq_result *result, char *message,
                size_t message_len);

void dq_result_free(dq_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Appends bytes quoted as a JSON string, keeping non-ASCII text readable. */
bool dq_json_quote(dq_buffer *out, const char *text, size_t length);

/* Each renderer appends the complete report into out. */
bool dq_render_stats(const dq_result *result, dq_buffer *out);
bool dq_render_json(const dq_result *result, dq_buffer *out);

/* Formats "[a, b, c]" (or "[]") from the result's final contents. */
bool dq_render_contents(const dq_result *result, dq_buffer *out);

#endif
