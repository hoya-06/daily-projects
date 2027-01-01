/*
 * Day 20 — Sudoku backtracking solver (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against a standard 9 x 9
 * Sudoku solver built entirely from scratch:
 *
 *   - the board is 9 x 9 with digits 1..9 and 0 for an empty cell, divided
 *     into nine 3 x 3 boxes (box = (row / 3) * 3 + col / 3);
 *   - givens come from `set ROW COL VALUE`, `unset ROW COL` and
 *     `puzzle STR` (an 81-character string of 1-9 and 0 or `.`);
 *   - the search is a hand-written iterative backtracking walk over an
 *     explicit stack of empty-cell frames (no recursion): empty cells are
 *     visited in row-major order and digits 1..9 are tried in strictly
 *     ascending order, so the first solution found is the lexicographically
 *     smallest row-major digit string;
 *   - constraints are three plain boolean tables: row_used[row][digit],
 *     col_used[col][digit] and box_used[box][digit], checked in the
 *     short-circuit order row -> column -> box;
 *   - `solve` prints the boxed grid or `no solution.`; `count [LIMIT]` counts
 *     solutions up to LIMIT and reports `N (exact)` or `N (capped)`;
 *     `candidates ROW COL` prints the valid digits of a cell.
 *
 * Python, Java and C produce the same output, counters and errors byte for
 * byte.
 */
#ifndef SUDOKUOPS_H
#define SUDOKUOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} sd_buffer;

void sd_buffer_init(sd_buffer *buffer);
void sd_buffer_free(sd_buffer *buffer);
bool sd_buffer_append_n(sd_buffer *buffer, const char *text, size_t length);
bool sd_buffer_append(sd_buffer *buffer, const char *text);
bool sd_buffer_append_char(sd_buffer *buffer, char c);
bool sd_buffer_append_size(sd_buffer *buffer, size_t value);
bool sd_buffer_append_u64(sd_buffer *buffer, uint64_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} sd_slice;

/* Decodes one UTF-8 code point at bytes[index]; returns its byte width. */
size_t sd_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point);

/* Number of code points in a valid UTF-8 slice. */
size_t sd_count_code_points(const char *text, size_t length);

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    sd_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} sd_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * appends the message (without the "Error: " prefix) to error.
 */
bool sd_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          sd_source *source, sd_buffer *error);

/*
 * Reads a path (or standard input when path is "-"), then decodes and splits
 * it with sd_source_from_bytes. The display name for standard input is
 * "<stdin>".
 */
bool sd_read_source(const char *path, FILE *stdin_stream, sd_source *source, sd_buffer *error);

void sd_source_free(sd_source *source);

/* -- operations ---------------------------------------------------------- */

#define SD_GRID 9
#define SD_CELL_COUNT 81
#define SD_BOX_COUNT 9
#define SD_DEFAULT_COUNT_LIMIT 1000
#define SD_MAX_COUNT_LIMIT 10000

typedef enum {
    SD_SET,
    SD_UNSET,
    SD_PUZZLE,
    SD_CANDIDATES,
    SD_SOLVE,
    SD_COUNT,
    SD_DUMP,
    SD_CLEAR
} sd_op_kind;

typedef struct {
    sd_op_kind kind;
    size_t line;      /* 1-based line number */
    size_t column;    /* 1-based column of the command, in code points */
    int number;       /* count LIMIT (1..10000); else 0 */
    int row;          /* 0-based row (0..8); else 0 */
    int col;          /* 0-based column (0..8); else 0 */
    int value;        /* set VALUE (1..9); else 0 */
    unsigned char puzzle[SD_CELL_COUNT]; /* puzzle digits (0 = empty) */
} sd_op;

typedef struct {
    sd_op *ops;
    size_t count;
} sd_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. Numbers are
 * validated at their token columns: ROW/COL 0..8, VALUE 1..9, count LIMIT
 * 1..10000 (omitted means 1000). A puzzle token must be exactly 81 code
 * points of 1-9 and 0 or '.'. The first problem stops the parse and appends
 * the complete "NAME: line N, column M: ..." text to error.
 */
bool sd_parse_source(const sd_source *source, sd_program *program, sd_buffer *error);

void sd_program_free(sd_program *program);

/* -- Sudoku solver ------------------------------------------------------- */

typedef struct {
    unsigned char given[SD_CELL_COUNT]; /* 0 = empty, 1..9 = given */

    /* Cumulative counters (kept across set / unset / puzzle / clear). */
    size_t solves;
    size_t counts;
    uint64_t nodes_visited;
    uint64_t placements;
    uint64_t backtracks;
    uint64_t constraint_checks;
    uint64_t solutions_found;

    /* Compact 81-digit solution printed by the last successful solve. */
    bool has_last_solution;
    char last_solution[SD_CELL_COUNT + 1];
} sd_solver;

void sd_solver_init(sd_solver *solver);

/* set ROW COL VALUE / unset ROW COL; on failure appends the message to message. */
bool sd_solver_set_cell(sd_solver *solver, int row, int col, int value, sd_buffer *message);
bool sd_solver_unset_cell(sd_solver *solver, int row, int col, sd_buffer *message);

/* puzzle STR: replaces all givens after checking for conflicts. */
bool sd_solver_load_puzzle(sd_solver *solver, const unsigned char *digits, sd_buffer *message);

/* clear: drops every given; keeps the counters. */
void sd_solver_clear(sd_solver *solver);

/* candidates ROW COL: writes the ascending valid digits into out_digits (max 9). */
int sd_solver_candidates(const sd_solver *solver, int row, int col, int out_digits[9]);

/* dump: read-only view of the givens, empty count and board. */
bool sd_solver_dump(const sd_solver *solver, sd_buffer *out);

/* solve / count [LIMIT]: append their output lines to out. */
bool sd_solver_solve(sd_solver *solver, sd_buffer *out, sd_buffer *message);
bool sd_solver_count(sd_solver *solver, int limit, sd_buffer *out, sd_buffer *message);

/* -- running a program --------------------------------------------------- */

typedef struct {
    sd_buffer output; /* operation output lines */
    size_t operations;
    size_t solves;
    size_t counts;
    uint64_t nodes_visited;
    uint64_t placements;
    uint64_t backtracks;
    uint64_t constraint_checks;
    uint64_t solutions_found;
    int given_count;
    int empty_cells;
    bool has_last_solution;
    char last_solution[SD_CELL_COUNT + 1];
} sd_result;

/*
 * Runs program on a fresh solver. A runtime failure leaves partial output
 * unreturned and appends the complete "NAME: line N, column M: ..." text to
 * error. Returns false on runtime failure or allocation failure.
 */
bool sd_execute(const sd_source *source, const sd_program *program,
                sd_result *result, sd_buffer *error);

void sd_result_free(sd_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Each renderer appends the complete report into out. */
bool sd_render_stats(const sd_result *result, sd_buffer *out);
bool sd_render_json(const sd_result *result, sd_buffer *out);

#endif
