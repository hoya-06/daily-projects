/*
 * Day 21 — greedy interval scheduling & activity selection (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against an interval catalog
 * kept in a sorted array by Unicode code-point name (UTF-8 byte order with
 * explicit lengths, so embedded NULs stay distinct), so Python, Java and C
 * produce the same output and counters byte for byte.
 *
 * Intervals are half-open [start, end) with non-negative int64 endpoints
 * 0 <= start < end <= 9223372036854775807, a unique name and a non-negative
 * int64 weight (default 1). Touching intervals [1, 3) and [3, 5) do not
 * overlap and are compatible.
 *
 * Every ordering comes from a hand-written stable bottom-up iterative merge
 * sort that counts its key comparisons — no library sort anywhere:
 *
 *   - finish key (end, start, name) for `schedule` and `weighted`;
 *   - start key (start, end, name) for `merge`.
 *
 * `schedule` is greedy earliest-finish activity selection; `weighted` is
 * weighted interval scheduling by bottom-up DP + binary-searched predecessors
 * with checked 64-bit weight addition and a prefer-skip backtrack; `merge`
 * merges overlapping and touching intervals.
 */
#ifndef INTERVALOPS_H
#define INTERVALOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} iv_buffer;

void iv_buffer_init(iv_buffer *buffer);
void iv_buffer_free(iv_buffer *buffer);
bool iv_buffer_append_n(iv_buffer *buffer, const char *text, size_t length);
bool iv_buffer_append(iv_buffer *buffer, const char *text);
bool iv_buffer_append_char(iv_buffer *buffer, char c);
bool iv_buffer_append_size(iv_buffer *buffer, size_t value);
bool iv_buffer_append_i64(iv_buffer *buffer, int64_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} iv_slice;

/* Decodes one UTF-8 code point at bytes[index]; returns its byte width. */
size_t iv_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point);

/* Number of code points in a valid UTF-8 slice. */
size_t iv_count_code_points(const char *text, size_t length);

/*
 * Compares two slices byte by byte: -1, 0 or 1. UTF-8 byte order is Unicode
 * code-point order, and explicit lengths keep embedded NULs distinct.
 */
int iv_slice_compare(iv_slice left, iv_slice right);

/* Whether two slices hold the same bytes (embedded NULs included). */
bool iv_slice_equal(iv_slice left, iv_slice right);

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    iv_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} iv_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * appends the message (without the "Error: " prefix) to error.
 */
bool iv_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          iv_source *source, iv_buffer *error);

/*
 * Reads a path (or standard input when path is "-"), then decodes and splits
 * it with iv_source_from_bytes. The display name for standard input is
 * "<stdin>".
 */
bool iv_read_source(const char *path, FILE *stdin_stream, iv_source *source, iv_buffer *error);

void iv_source_free(iv_source *source);

/* -- operations ---------------------------------------------------------- */

/* Largest endpoint or weight accepted: 2^63 - 1. */
#define IV_MAX_VALUE ((int64_t)9223372036854775807LL)

/* Weight of an interval added without one. */
#define IV_DEFAULT_WEIGHT ((int64_t)1LL)

typedef enum {
    IV_ADD,
    IV_REMOVE,
    IV_SCHEDULE,
    IV_WEIGHTED,
    IV_MERGE,
    IV_DUMP,
    IV_CLEAR
} iv_op_kind;

typedef struct {
    iv_op_kind kind;
    size_t line;      /* 1-based line number */
    size_t column;    /* 1-based column of the command, in code points */
    iv_slice name;    /* interval name for add / remove; zero-length otherwise */
    bool has_name;    /* true for add / remove */
    int64_t start;    /* validated START of add; else 0 */
    int64_t end;      /* validated END of add; else 0 */
    int64_t weight;   /* validated WEIGHT of add (default 1); else 0 */
} iv_op;

typedef struct {
    iv_op *ops;
    size_t count;
} iv_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. START, END and
 * WEIGHT are non-negative int64 values validated at their token columns;
 * START < END is validated at the END token's column. The first problem stops
 * the parse and appends the complete "NAME: line N, column M: ..." text to
 * error.
 */
bool iv_parse_source(const iv_source *source, iv_program *program, iv_buffer *error);

void iv_program_free(iv_program *program);

/* -- interval scheduler -------------------------------------------------- */

/* One named half-open interval [start, end) with a weight; name is owned. */
typedef struct {
    char *name;
    size_t name_len;
    int64_t start;
    int64_t end;
    int64_t weight;
} iv_interval;

/*
 * The catalog is a sorted array kept ascending by name in UTF-8 byte order
 * (= Unicode code-point order, compared with explicit lengths so embedded
 * NULs stay distinct), so an interval index is its code-point rank. Counters
 * are cumulative across clear; last* fields belong to the most recent
 * completed command of their kind and are reset by add, remove and clear.
 * A run that fails with a runtime error increments no counter and leaves the
 * state untouched.
 */
typedef struct {
    iv_interval *items;
    size_t count;
    size_t capacity;

    size_t adds;
    size_t removes;
    size_t sorts;
    uint64_t comparisons;
    size_t schedules;
    size_t weighteds;
    size_t merges;

    bool has_last_schedule_count;
    size_t last_schedule_count;
    bool has_last_weighted_value;
    int64_t last_weighted_value;
} iv_scheduler;

void iv_scheduler_init(iv_scheduler *scheduler);
void iv_scheduler_free(iv_scheduler *scheduler);

/* Drops all intervals and last results; cumulative counters stay. */
void iv_scheduler_clear(iv_scheduler *scheduler);

/*
 * Every operation that can fail at runtime returns false and fills message
 * (cleared first) with the reason, without the "NAME: line N, column M: "
 * prefix; the engine adds the position. Allocation failure is reported the
 * same way with an "out of memory" reason.
 */
bool iv_scheduler_add(iv_scheduler *scheduler, iv_slice name, int64_t start, int64_t end,
                      int64_t weight, iv_buffer *message);
bool iv_scheduler_remove(iv_scheduler *scheduler, iv_slice name, iv_buffer *message);

/* schedule: appends "[a, d] (count=2)\n". */
bool iv_scheduler_schedule(iv_scheduler *scheduler, iv_buffer *out, iv_buffer *message);

/* weighted: appends "[b, d] = 9 (count=2)\n". */
bool iv_scheduler_weighted(iv_scheduler *scheduler, iv_buffer *out, iv_buffer *message);

/* merge: appends one "[start, end)\n" line per merged range. */
bool iv_scheduler_merge(iv_scheduler *scheduler, iv_buffer *out, iv_buffer *message);

/* dump: read-only; one "name: [start, end) w=W\n" line per interval. */
bool iv_scheduler_dump(const iv_scheduler *scheduler, iv_buffer *out);

/* -- running a program --------------------------------------------------- */

typedef struct {
    iv_buffer output; /* operation output lines */
    size_t operations;
    size_t adds;
    size_t removes;
    size_t sorts;
    uint64_t comparisons;
    size_t schedules;
    size_t weighteds;
    size_t merges;
    size_t interval_count;
    size_t peak_intervals;
    bool has_last_schedule_count;
    size_t last_schedule_count;
    bool has_last_weighted_value;
    int64_t last_weighted_value;
} iv_result;

/*
 * Runs program on a fresh scheduler. A runtime failure leaves partial output
 * unreturned and appends the complete "NAME: line N, column M: ..." text to
 * error. Returns false on runtime failure or allocation failure.
 */
bool iv_execute(const iv_source *source, const iv_program *program,
                iv_result *result, iv_buffer *error);

void iv_result_free(iv_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Each renderer appends the complete report into out. */
bool iv_render_stats(const iv_result *result, iv_buffer *out);
bool iv_render_json(const iv_result *result, iv_buffer *out);

#endif
