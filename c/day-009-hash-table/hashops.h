/*
 * Day 9 — hash table from scratch with two interchangeable collision
 * strategies (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against either a
 * separate-chaining table (array of buckets, each a singly linked list) or an
 * open-addressing table (linear probing with tombstones); both strategies use
 * the same 64-bit FNV-1a hash over the UTF-8 bytes of the key and the same
 * resize thresholds, and produce the same bytes.
 *
 * Everything works without external libraries.
 */
#ifndef HASHOPS_H
#define HASHOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Capacity of a new table when --capacity is not given. */
#define HO_INITIAL_CAPACITY ((size_t)8)

/* Smallest accepted initial capacity. */
#define HO_MIN_CAPACITY ((size_t)4)

/* Largest accepted capacity: buckets stop doubling here. */
#define HO_MAX_CAPACITY ((size_t)1048576)

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} ho_buffer;

void ho_buffer_init(ho_buffer *buffer);
void ho_buffer_free(ho_buffer *buffer);
bool ho_buffer_append_n(ho_buffer *buffer, const char *text, size_t length);
bool ho_buffer_append(ho_buffer *buffer, const char *text);
bool ho_buffer_append_char(ho_buffer *buffer, char c);
bool ho_buffer_append_size(ho_buffer *buffer, size_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} ho_slice;

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;         /* display name: the path, or "<stdin>" */
    char *text;         /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    ho_slice *lines;    /* lines without terminators, pointing into text */
    size_t line_count;
} ho_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * writes the message into message (without the "Error: " prefix).
 */
bool ho_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          ho_source *source, char *message, size_t message_len);

/*
 * Reads a path (or standard input when source is "-"), then decodes and
 * splits it with ho_source_from_bytes. The display name for standard input
 * is "<stdin>".
 */
bool ho_read_source(const char *path, FILE *stdin_stream, ho_source *source, char *message,
                    size_t message_len);

void ho_source_free(ho_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    HO_PUT,
    HO_GET,
    HO_DELETE,
    HO_HAS,
    HO_HASH,
    HO_SIZE,
    HO_EMPTY,
    HO_CLEAR,
    HO_KEYS,
    HO_LOAD,
    HO_DUMP
} ho_op_kind;

typedef struct {
    ho_op_kind kind;
    size_t line;    /* 1-based line number */
    size_t column;  /* 1-based column of the command, in code points */
    ho_slice key;   /* key argument of put, get, delete, has, hash */
    ho_slice value; /* value argument of put */
} ho_op;

typedef struct {
    ho_op *ops;
    size_t count;
} ho_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. The first problem
 * stops the parse and sets message to the complete
 * "NAME: line N, column M: ..." text.
 */
bool ho_parse_source(const ho_source *source, ho_program *program, char *message,
                     size_t message_len);

void ho_program_free(ho_program *program);

/* -- hashing ------------------------------------------------------------- */

/* FNV-1a 64-bit over the bytes [bytes, bytes + len). */
uint64_t ho_fnv1a64(const char *bytes, size_t len);

/* Formats a 64-bit hash as 16 lowercase hexadecimal digits and a NUL. */
void ho_format_hash(uint64_t hash, char out[17]);

/* -- table (exposed so the test harness can exercise it) ----------------- */

typedef enum {
    HO_STRATEGY_CHAINING,
    HO_STRATEGY_PROBING
} ho_strategy;

typedef struct ho_node {
    ho_slice key;
    ho_slice value;
    uint64_t hash;
    struct ho_node *next;
} ho_node;

typedef struct {
    ho_slice key;
    ho_slice value;
    uint64_t hash;
} ho_entry;

typedef struct {
    ho_strategy strategy;
    size_t capacity;
    size_t size;
    size_t resizes;
    size_t collisions;
    size_t probes;
    size_t max_chain; /* chaining only */
    size_t max_probe; /* probing only */
    /* chaining */
    ho_node **buckets;
    /* probing */
    unsigned char *states; /* 0 empty, 1 occupied, 2 tombstone */
    ho_entry *slots;
    size_t used;       /* occupied slots + tombstones */
    size_t tombstones;
} ho_table;

bool ho_table_init(ho_table *table, ho_strategy strategy, size_t initial_capacity, char *message,
                   size_t message_len);
void ho_table_free(ho_table *table);

/* Each operation returns false and writes the reason into message on failure. */
bool ho_table_put(ho_table *table, ho_slice key, ho_slice value, bool *replaced, char *message,
                  size_t message_len);
bool ho_table_get(ho_table *table, ho_slice key, ho_slice *out, char *message, size_t message_len);
bool ho_table_has(ho_table *table, ho_slice key, bool *out, char *message, size_t message_len);
bool ho_table_delete(ho_table *table, ho_slice key, char *message, size_t message_len);
bool ho_table_clear(ho_table *table, char *message, size_t message_len);

/* Buckets holding at least one entry (chaining) or occupied slots (probing). */
size_t ho_table_buckets_used(const ho_table *table);

/* Load factor (size / capacity) in thousandths, rounded half up. */
size_t ho_load_thousandths(const ho_table *table);

/*
 * Allocates an array of all entries sorted by key in code-point order (UTF-8
 * byte order). The caller frees *out. *out is NULL and *count is 0 when the
 * table is empty.
 */
bool ho_table_entries_sorted(const ho_table *table, ho_entry **out, size_t *count,
                             char *message, size_t message_len);

/* Appends the layout dump: bucket chains or occupied/tombstone slots. */
bool ho_table_dump(const ho_table *table, ho_buffer *out);

/* -- running a program --------------------------------------------------- */

typedef struct {
    ho_buffer output;      /* operation output lines */
    ho_strategy strategy;
    size_t capacity;
    size_t size;
    size_t peak_size;
    size_t load_thousandths;
    size_t operations;
    size_t puts;
    size_t overwrites;
    size_t deletes;
    size_t lookups;
    size_t resizes;
    size_t collisions;
    size_t probes;
    bool has_max_chain;
    size_t max_chain;
    bool has_max_probe;
    size_t max_probe;
    bool has_tombstones;
    size_t tombstones;
    size_t buckets_used;
    ho_entry *entries; /* sorted entries pointing into the source text */
    size_t entry_count;
} ho_result;

/*
 * Runs program on a fresh table of the named strategy ("chaining" or
 * "probing"). A runtime failure leaves partial output unreturned and sets
 * message to the complete "NAME: line N, column M: ..." text.
 */
bool ho_execute(const ho_source *source, const ho_program *program, const char *strategy,
                bool has_capacity, size_t capacity, ho_result *result, char *message,
                size_t message_len);

void ho_result_free(ho_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Appends bytes quoted as a JSON string, keeping non-ASCII text readable. */
bool ho_json_quote(ho_buffer *out, const char *text, size_t length);

/* Each renderer appends the complete report into out. */
bool ho_render_stats(const ho_result *result, ho_buffer *out);
bool ho_render_json(const ho_result *result, ho_buffer *out);

#endif
