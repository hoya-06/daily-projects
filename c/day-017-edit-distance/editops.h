/*
 * Day 17 — Levenshtein edit distance and sequence alignment solver (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against a solver holding
 * sequences A (source) and B (target) as arrays of Unicode code points
 * (uint32_t, decoded from UTF-8, so Korean, emoji, U+E000 and an embedded
 * NUL are each distinct code points), three non-negative integer costs
 * (INS, DEL, SUB; default 1 1 1) and the cumulative counters.
 *
 * Every DP command builds the full bottom-up 2-D DP table dp[i][j]
 * (0 <= i <= m, 0 <= j <= n) explicitly in memory — no recursion, no
 * memoization — with a 4,000,000-cell cap, and backtracks with the
 * deterministic tie-break: diagonal (keep/replace) first, then delete from
 * the source, then insert into the target. Python, Java and C produce the
 * same output and counters byte for byte.
 */
#ifndef EDITOPS_H
#define EDITOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} ed_buffer;

void ed_buffer_init(ed_buffer *buffer);
void ed_buffer_free(ed_buffer *buffer);
bool ed_buffer_append_n(ed_buffer *buffer, const char *text, size_t length);
bool ed_buffer_append(ed_buffer *buffer, const char *text);
bool ed_buffer_append_char(ed_buffer *buffer, char c);
bool ed_buffer_append_size(ed_buffer *buffer, size_t value);
bool ed_buffer_append_i64(ed_buffer *buffer, int64_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} ed_slice;

/* Decodes one UTF-8 code point at bytes[index]; returns its byte width. */
size_t ed_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point);

/* Appends the UTF-8 encoding of code_point (including U+0000 as one NUL byte). */
bool ed_buffer_append_code_point(ed_buffer *buffer, uint32_t code_point);

/* Compares two slices byte by byte: -1, 0 or 1 (embedded NULs included). */
int ed_slice_compare(ed_slice left, ed_slice right);

/* Whether two slices hold the same bytes (embedded NULs included). */
bool ed_slice_equal(ed_slice left, ed_slice right);

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    ed_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} ed_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * appends the message (without the "Error: " prefix) to error.
 */
bool ed_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          ed_source *source, ed_buffer *error);

/*
 * Reads a path (or standard input when path is "-"), then decodes and splits
 * it with ed_source_from_bytes. The display name for standard input is
 * "<stdin>".
 */
bool ed_read_source(const char *path, FILE *stdin_stream, ed_source *source, ed_buffer *error);

void ed_source_free(ed_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    ED_SET_A,
    ED_SET_B,
    ED_CLEAR_A,
    ED_CLEAR_B,
    ED_COSTS,
    ED_DISTANCE,
    ED_ALIGN,
    ED_OPS,
    ED_TABLE,
    ED_DUMP,
    ED_CLEAR
} ed_op_kind;

typedef struct {
    ed_op_kind kind;
    size_t line;      /* 1-based line number */
    size_t column;    /* 1-based column of the command, in code points */
    ed_slice args[1]; /* setA / setB sequence token, when present */
    size_t arg_count; /* 0 or 1 */
    int64_t ins_cost; /* costs INS, else 0 */
    int64_t del_cost; /* costs DEL, else 0 */
    int64_t sub_cost; /* costs SUB, else 0 */
} ed_op;

typedef struct {
    ed_op *ops;
    size_t count;
} ed_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. setA / setB take
 * zero or one token, costs takes three integers validated at their token
 * columns. The first problem stops the parse and appends the complete
 * "NAME: line N, column M: ..." text to error.
 */
bool ed_parse_source(const ed_source *source, ed_program *program, ed_buffer *error);

void ed_program_free(ed_program *program);

/* -- edit-distance solver ------------------------------------------------ */

/* Largest insertion, deletion or substitution cost accepted by costs. */
#define ED_MAX_COST ((int64_t)1000000000LL)

/* Largest DP table allocated, in cells: (m+1) * (n+1) must not exceed this. */
#define ED_MAX_CELLS ((uint64_t)4000000ULL)

/* Largest DP table printed by table, in cells. */
#define ED_MAX_TABLE_CELLS ((uint64_t)2000ULL)

/*
 * Current state (sequences A and B as code-point arrays, three costs), the
 * cumulative counters (kept across clear) and the last-distance result
 * (reset by clear).
 */
typedef struct {
    uint32_t *a;
    size_t a_len;
    size_t a_capacity;
    uint32_t *b;
    size_t b_len;
    size_t b_capacity;
    int64_t ins_cost;
    int64_t del_cost;
    int64_t sub_cost;

    size_t runs;
    size_t dp_cells;
    size_t comparisons;
    size_t matches;
    size_t substitutions;
    size_t deletions;
    size_t insertions;

    bool has_last;
    int64_t last_distance;
} ed_solver;

void ed_solver_init(ed_solver *solver);
void ed_solver_free(ed_solver *solver);
/* Drops both sequences, the costs (back to 1 1 1) and the last result. */
void ed_solver_clear(ed_solver *solver);

/* setA / setB: replaces the sequence with the code points of text. */
bool ed_solver_set_a(ed_solver *solver, ed_slice text, ed_buffer *message);
bool ed_solver_set_b(ed_solver *solver, ed_slice text, ed_buffer *message);
/* clearA / clearB: sets one sequence to the empty sequence. */
void ed_solver_clear_a(ed_solver *solver);
void ed_solver_clear_b(ed_solver *solver);
/* costs INS DEL SUB. */
void ed_solver_set_costs(ed_solver *solver, int64_t ins, int64_t del, int64_t sub);

/* dump: appends "A: ...", "B: ..." and "costs: INS DEL SUB" lines. */
bool ed_solver_dump(const ed_solver *solver, ed_buffer *out);
/* distance: builds the table, appends "<distance>\n". */
bool ed_solver_distance(ed_solver *solver, ed_buffer *out, ed_buffer *message);
/* align: builds the table, appends the source/symbol/target rows. */
bool ed_solver_align(ed_solver *solver, ed_buffer *out, ed_buffer *message);
/* ops: builds the table, appends one numbered script line per column. */
bool ed_solver_ops(ed_solver *solver, ed_buffer *out, ed_buffer *message);
/* table: checks the printed limit, solves and appends the DP table rows. */
bool ed_solver_table(ed_solver *solver, ed_buffer *out, ed_buffer *message);

/* -- running a program --------------------------------------------------- */

typedef struct {
    ed_buffer output; /* operation output lines */
    size_t operations;
    size_t runs;
    size_t dp_cells;
    size_t comparisons;
    size_t matches;
    size_t substitutions;
    size_t deletions;
    size_t insertions;
    bool has_last;
    int64_t last_distance;
    size_t len_a;
    size_t len_b;
} ed_result;

/*
 * Runs program on a fresh solver. A runtime failure leaves partial output
 * unreturned and appends the complete "NAME: line N, column M: ..." text to
 * error. Returns false on runtime failure or allocation failure.
 */
bool ed_execute(const ed_source *source, const ed_program *program,
                ed_result *result, ed_buffer *error);

void ed_result_free(ed_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Appends bytes quoted as a JSON string, keeping non-ASCII text readable. */
bool ed_json_quote(ed_buffer *out, const char *text, size_t length);

/* Each renderer appends the complete report into out. */
bool ed_render_stats(const ed_result *result, ed_buffer *out);
bool ed_render_json(const ed_result *result, ed_buffer *out);

#endif
