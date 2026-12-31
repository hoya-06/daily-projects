/*
 * Day 19 — N-Queens backtracking solver (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against an N-Queens solver
 * built entirely from scratch:
 *
 *   - the board is N x N with 1 <= N <= 16 (default 8), rows and columns
 *     indexed 0..N-1;
 *   - rows may hold fixed (pre-placed) queens with `place ROW COL`; fixed
 *     queens never share a row, column or diagonal;
 *   - the search is a hand-written iterative backtracking walk over an
 *     explicit stack (one slot per row, no recursion), trying candidate
 *     columns in strictly ascending order per row 0..N-1;
 *   - constraints are three plain boolean arrays: col_used[col],
 *     diag_sum[row + col] and diag_diff[row - col + N - 1], checked in that
 *     order and stopping at the first conflict;
 *   - `solve` prints the lexicographically first solution as a coordinate
 *     list and a board, `count` counts all solutions, `list [LIMIT]` lists
 *     up to LIMIT solutions in lexicographic order.
 *
 * Python, Java and C produce the same output, counters and errors byte for
 * byte.
 */
#ifndef NQUEENSOPS_H
#define NQUEENSOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} nq_buffer;

void nq_buffer_init(nq_buffer *buffer);
void nq_buffer_free(nq_buffer *buffer);
bool nq_buffer_append_n(nq_buffer *buffer, const char *text, size_t length);
bool nq_buffer_append(nq_buffer *buffer, const char *text);
bool nq_buffer_append_char(nq_buffer *buffer, char c);
bool nq_buffer_append_size(nq_buffer *buffer, size_t value);
bool nq_buffer_append_u64(nq_buffer *buffer, uint64_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} nq_slice;

/* Decodes one UTF-8 code point at bytes[index]; returns its byte width. */
size_t nq_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point);

/* Number of code points in a valid UTF-8 slice. */
size_t nq_count_code_points(const char *text, size_t length);

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    nq_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} nq_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * appends the message (without the "Error: " prefix) to error.
 */
bool nq_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          nq_source *source, nq_buffer *error);

/*
 * Reads a path (or standard input when path is "-"), then decodes and splits
 * it with nq_source_from_bytes. The display name for standard input is
 * "<stdin>".
 */
bool nq_read_source(const char *path, FILE *stdin_stream, nq_source *source, nq_buffer *error);

void nq_source_free(nq_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    NQ_SIZE,
    NQ_PLACE,
    NQ_REMOVE,
    NQ_SOLVE,
    NQ_COUNT,
    NQ_LIST,
    NQ_DUMP,
    NQ_CLEAR
} nq_op_kind;

typedef struct {
    nq_op_kind kind;
    size_t line;      /* 1-based line number */
    size_t column;    /* 1-based column of the command, in code points */
    int number;       /* size N (1..16) or list LIMIT (1..1000); else 0 */
    int row;          /* place / remove row (0..15); else 0 */
    int col;          /* place / remove column (0..15); else 0 */
} nq_op;

typedef struct {
    nq_op *ops;
    size_t count;
} nq_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. Numbers are
 * validated at their token columns: size 1..16, place/remove indices 0..15,
 * list LIMIT 1..1000 (omitted means 10). The first problem stops the parse
 * and appends the complete "NAME: line N, column M: ..." text to error.
 */
bool nq_parse_source(const nq_source *source, nq_program *program, nq_buffer *error);

void nq_program_free(nq_program *program);

/* -- N-Queens solver ----------------------------------------------------- */

/* Board size used before the first size command and after clear. */
#define NQ_DEFAULT_SIZE 8

/* Largest board size accepted by size. */
#define NQ_MAX_SIZE 16

/* count is refused above this size (the exhaustive search is too slow). */
#define NQ_COUNT_LIMIT 13

/* Number of solutions list prints when no LIMIT is given. */
#define NQ_DEFAULT_LIST_LIMIT 10

/* Largest LIMIT accepted by list. */
#define NQ_MAX_LIST_LIMIT 1000

typedef struct {
    int size;
    int fixed[NQ_MAX_SIZE]; /* fixed[row] = column, or -1 */

    /* Cumulative counters (kept across size / place / remove / clear). */
    size_t solves;
    size_t counts;
    size_t lists;
    uint64_t nodes_visited;
    uint64_t placements;
    uint64_t backtracks;
    uint64_t constraint_checks;
    uint64_t solutions_found;

    /* Last solution printed by solve. */
    bool has_last_solution;
    int last_solution[NQ_MAX_SIZE];
} nq_solver;

void nq_solver_init(nq_solver *solver);

/* size N: resets the board, drops fixed queens and last result. */
void nq_solver_set_size(nq_solver *solver, int size);

/* place ROW COL / remove ROW COL; on failure appends the message to message. */
bool nq_solver_place(nq_solver *solver, int row, int column, nq_buffer *message);
bool nq_solver_remove(nq_solver *solver, int row, int column, nq_buffer *message);

/* clear: back to the default board; keeps the counters. */
void nq_solver_clear(nq_solver *solver);

/* dump: read-only view of the size, fixed queens and board. */
bool nq_solver_dump(const nq_solver *solver, nq_buffer *out);

/* solve / count / list [LIMIT]: append their output lines to out. */
bool nq_solver_solve(nq_solver *solver, nq_buffer *out, nq_buffer *message);
bool nq_solver_count(nq_solver *solver, nq_buffer *out, nq_buffer *message);
bool nq_solver_list(nq_solver *solver, int limit, nq_buffer *out, nq_buffer *message);

/* -- running a program --------------------------------------------------- */

typedef struct {
    nq_buffer output; /* operation output lines */
    size_t operations;
    size_t solves;
    size_t counts;
    size_t lists;
    uint64_t nodes_visited;
    uint64_t placements;
    uint64_t backtracks;
    uint64_t constraint_checks;
    uint64_t solutions_found;
    int board_size;
    int fixed_queens;
    bool has_last_solution;
    int last_solution[NQ_MAX_SIZE];
} nq_result;

/*
 * Runs program on a fresh solver. A runtime failure leaves partial output
 * unreturned and appends the complete "NAME: line N, column M: ..." text to
 * error. Returns false on runtime failure or allocation failure.
 */
bool nq_execute(const nq_source *source, const nq_program *program,
                nq_result *result, nq_buffer *error);

void nq_result_free(nq_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Each renderer appends the complete report into out. */
bool nq_render_stats(const nq_result *result, nq_buffer *out);
bool nq_render_json(const nq_result *result, nq_buffer *out);

#endif
