/*
 * Day 16 — 0/1 knapsack dynamic programming solver (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against an item catalog held
 * in a sorted array by Unicode code-point name (UTF-8 byte order with
 * explicit lengths, so embedded NULs stay distinct), so Python, Java and C
 * produce the same output and counters byte for byte.
 *
 * Each solve builds the full bottom-up 2-D DP table dp[i][c] (0 <= i <= n,
 * 0 <= c <= W) explicitly in memory — no recursion, no memoization — with
 * checked 64-bit value addition, a 4,000,000-cell table cap and the
 * prefer-skip deterministic reconstruction — no library sort, no external
 * libraries.
 */
#ifndef KNAPOPS_H
#define KNAPOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} kn_buffer;

void kn_buffer_init(kn_buffer *buffer);
void kn_buffer_free(kn_buffer *buffer);
bool kn_buffer_append_n(kn_buffer *buffer, const char *text, size_t length);
bool kn_buffer_append(kn_buffer *buffer, const char *text);
bool kn_buffer_append_char(kn_buffer *buffer, char c);
bool kn_buffer_append_size(kn_buffer *buffer, size_t value);
bool kn_buffer_append_i64(kn_buffer *buffer, int64_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} kn_slice;

/* Decodes one UTF-8 code point at bytes[index]; returns its byte width. */
size_t kn_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point);

/* Appends the UTF-8 encoding of code_point (including U+0000 as one NUL byte). */
bool kn_buffer_append_code_point(kn_buffer *buffer, uint32_t code_point);

/*
 * Compares two slices byte by byte: -1, 0 or 1. UTF-8 byte order is Unicode
 * code-point order, and explicit lengths keep embedded NULs distinct.
 */
int kn_slice_compare(kn_slice left, kn_slice right);

/* Whether two slices hold the same bytes (embedded NULs included). */
bool kn_slice_equal(kn_slice left, kn_slice right);

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    kn_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} kn_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * appends the message (without the "Error: " prefix) to error.
 */
bool kn_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          kn_source *source, kn_buffer *error);

/*
 * Reads a path (or standard input when path is "-"), then decodes and splits
 * it with kn_source_from_bytes. The display name for standard input is
 * "<stdin>".
 */
bool kn_read_source(const char *path, FILE *stdin_stream, kn_source *source, kn_buffer *error);

void kn_source_free(kn_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    KN_ADD,
    KN_REMOVE,
    KN_SOLVE,
    KN_TABLE,
    KN_ITEMS,
    KN_SIZE,
    KN_EMPTY,
    KN_DUMP,
    KN_CLEAR
} kn_op_kind;

typedef struct {
    kn_op_kind kind;
    size_t line;      /* 1-based line number */
    size_t column;    /* 1-based column of the command, in code points */
    kn_slice args[2]; /* item-name arguments in order */
    size_t arg_count; /* 0 or 1 */
    int64_t weight;   /* item weight for add, else 0 */
    int64_t value;    /* item value for add, else 0 */
    int64_t capacity; /* capacity for solve / table, else 0 */
} kn_op;

typedef struct {
    kn_op *ops;
    size_t count;
} kn_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. The first problem
 * stops the parse and appends the complete "NAME: line N, column M: ..."
 * text to error.
 */
bool kn_parse_source(const kn_source *source, kn_program *program, kn_buffer *error);

void kn_program_free(kn_program *program);

/* -- name lists (for lastChosen) ----------------------------------------- */

/* An owned list of name byte strings (embedded NULs allowed). */
typedef struct {
    kn_buffer data;   /* concatenated name bytes */
    size_t *offsets;  /* start of each name inside data */
    size_t *lengths;
    size_t count;
    size_t capacity;
} kn_name_list;

void kn_name_list_init(kn_name_list *list);
void kn_name_list_free(kn_name_list *list);
/* Replaces the contents with copies of the first count slices of names. */
bool kn_name_list_set(kn_name_list *list, const kn_slice *names, size_t count);
/* Appends "[a, b]" to out. */
bool kn_name_list_append(kn_buffer *out, const kn_name_list *list);
/* Appends ["a", "b"] (JSON strings) to out. */
bool kn_name_list_append_json(kn_buffer *out, const kn_name_list *list);

/* -- 0/1 knapsack catalog and DP solver ---------------------------------- */

/* Largest weight, value and optimal value: 2^63 - 1. */
#define KN_MAX_VALUE ((int64_t)9223372036854775807LL)

/* Largest capacity accepted by solve and table. */
#define KN_MAX_CAPACITY ((int64_t)1000000LL)

/* Largest DP table allocated, in cells: (n+1) * (W+1) must not exceed this. */
#define KN_MAX_CELLS ((uint64_t)4000000ULL)

/* Largest DP table printed by table, in cells. */
#define KN_MAX_TABLE_CELLS ((uint64_t)2000ULL)

/* One knapsack item: owned name bytes, a non-negative weight and value. */
typedef struct {
    char *name;
    size_t name_len;
    int64_t weight;
    int64_t value;
} kn_item;

/*
 * The item catalog is a sorted array kept ascending by name in UTF-8 byte
 * order (= Unicode code-point order, compared with explicit lengths so
 * embedded NULs stay distinct), so an item index is its code-point rank.
 * Counters are cumulative across clear; the last* fields belong to the most
 * recent completed solve and are reset by clear. A run that fails with a
 * runtime error increments no solver counter.
 */
typedef struct {
    kn_item *items;
    size_t item_count;
    size_t item_capacity;

    size_t adds;
    size_t removes;
    size_t solves;
    size_t dp_cells;
    size_t transitions;
    size_t comparisons;

    bool has_last;
    int64_t last_capacity;
    int64_t last_value;
    int64_t last_weight;
    kn_name_list last_chosen;
} kn_knapsack;

void kn_knapsack_init(kn_knapsack *knap);
void kn_knapsack_free(kn_knapsack *knap);
/* Drops items and last-solve results; cumulative counters stay. */
void kn_knapsack_clear(kn_knapsack *knap);

/*
 * Every operation that can fail at runtime returns false and fills message
 * (cleared first) with the reason, without the "NAME: line N, column M: "
 * prefix; the engine adds the position. Allocation failure is reported the
 * same way with an "out of memory" reason.
 */
bool kn_knapsack_add(kn_knapsack *knap, kn_slice name, int64_t weight, int64_t value,
                     kn_buffer *message);
bool kn_knapsack_remove(kn_knapsack *knap, kn_slice name, kn_buffer *message);
/* items: appends "[a(w=2, v=3), b(w=1, v=5)]\n". */
bool kn_knapsack_items(const kn_knapsack *knap, kn_buffer *out);
/* dump: appends one "1: a (w=2, v=3)" line per item, with newlines. */
bool kn_knapsack_dump(const kn_knapsack *knap, kn_buffer *out);
/* solve: builds the DP table, appends "[a, c] = 7 (weight=5/5)\n". */
bool kn_knapsack_solve(kn_knapsack *knap, int64_t capacity, kn_buffer *out, kn_buffer *message);
/* table: solves and appends the compact DP table rows, each with a newline. */
bool kn_knapsack_table(kn_knapsack *knap, int64_t capacity, kn_buffer *out, kn_buffer *message);

/* -- running a program --------------------------------------------------- */

typedef struct {
    kn_buffer output; /* operation output lines */
    size_t items;
    size_t peak_items;
    size_t operations;
    size_t adds;
    size_t removes;
    size_t solves;
    size_t dp_cells;
    size_t transitions;
    size_t comparisons;
    bool has_last;
    int64_t last_capacity;
    int64_t last_value;
    int64_t last_weight;
    kn_name_list last_chosen;
} kn_result;

/*
 * Runs program on a fresh catalog. A runtime failure leaves partial output
 * unreturned and appends the complete "NAME: line N, column M: ..." text to
 * error. Returns false on runtime failure or allocation failure.
 */
bool kn_execute(const kn_source *source, const kn_program *program,
                kn_result *result, kn_buffer *error);

void kn_result_free(kn_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Appends bytes quoted as a JSON string, keeping non-ASCII text readable. */
bool kn_json_quote(kn_buffer *out, const char *text, size_t length);

/* Each renderer appends the complete report into out. */
bool kn_render_stats(const kn_result *result, kn_buffer *out);
bool kn_render_json(const kn_result *result, kn_buffer *out);

#endif
