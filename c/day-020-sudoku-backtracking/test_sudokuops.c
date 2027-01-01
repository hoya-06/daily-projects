/*
 * Day 20 — tests for strict UTF-8 decoding, line splitting, parsing, the
 * Sudoku solver (iterative explicit-stack backtracking, boolean tables,
 * givens, deterministic counters, candidates, solve and count), the engine
 * and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "sudokuops.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks_run;
static int checks_failed;

static void check(const char *name, bool ok)
{
    checks_run++;
    if (!ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n", name);
    }
}

static void check_size(const char *name, size_t expected, size_t actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%zu>\n  but was  <%zu>\n", name, expected,
                actual);
    }
}

static void check_u64(const char *name, uint64_t expected, uint64_t actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%llu>\n  but was  <%llu>\n", name,
                (unsigned long long)expected, (unsigned long long)actual);
    }
}

static void check_int(const char *name, int expected, int actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%d>\n  but was  <%d>\n", name, expected, actual);
    }
}

static void check_string(const char *name, const char *expected, const char *actual)
{
    checks_run++;
    if (expected == NULL || actual == NULL || strcmp(expected, actual) != 0) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%s>\n  but was  <%s>\n", name,
                expected == NULL ? "(null)" : expected, actual == NULL ? "(null)" : actual);
    }
}

static void check_bytes(const char *name, const char *expected, size_t expected_len,
                        const char *actual, size_t actual_len)
{
    checks_run++;
    bool ok = expected_len == actual_len
              && (expected_len == 0 || memcmp(expected, actual, expected_len) == 0);
    if (!ok) {
        checks_failed++;
        fprintf(stderr,
                "FAIL: %s\n  expected <%.*s> (%zu bytes)\n  but was  <%.*s> (%zu bytes)\n",
                name, (int)expected_len, expected ? expected : "", expected_len,
                (int)actual_len, actual ? actual : "", actual_len);
    }
}

static void check_message(const char *name, const char *expected, const sd_buffer *error)
{
    check_bytes(name, expected, strlen(expected), error->data == NULL ? "" : error->data,
                error->length);
}

static const char *buffer_text(const sd_buffer *buffer)
{
    return buffer->data == NULL ? "" : buffer->data;
}

static void buffer_reset(sd_buffer *buffer)
{
    buffer->length = 0;
    if (buffer->data != NULL) {
        buffer->data[0] = '\0';
    }
}

/* Runs a script through decode, parse and execute. */
static bool run_bytes(const char *data, size_t length, sd_result *result, sd_buffer *error)
{
    sd_source source;
    if (!sd_source_from_bytes((const unsigned char *)data, length, "<test>", &source, error)) {
        return false;
    }
    sd_program program;
    if (!sd_parse_source(&source, &program, error)) {
        sd_source_free(&source);
        return false;
    }
    bool ok = sd_execute(&source, &program, result, error);
    sd_program_free(&program);
    sd_source_free(&source);
    return ok;
}

static bool run_text(const char *text, sd_result *result, sd_buffer *error)
{
    return run_bytes(text, strlen(text), result, error);
}

static void check_run_error(const char *name, const char *text, const char *expected)
{
    sd_result result;
    sd_buffer error;
    sd_buffer_init(&error);
    check(name, !run_text(text, &result, &error));
    check_message(name, expected, &error);
    sd_buffer_free(&error);
}

/* Parses one line through the full parser; returns false when it errors. */
static bool parse_one(const char *text, sd_op *op, bool *has_op, sd_buffer *error)
{
    sd_source source;
    if (!sd_source_from_bytes((const unsigned char *)text, strlen(text), "<test>", &source,
                              error)) {
        return false;
    }
    sd_program program;
    bool ok = sd_parse_source(&source, &program, error);
    if (ok) {
        *has_op = program.count > 0;
        if (program.count > 0) {
            *op = program.ops[0];
        }
    }
    sd_program_free(&program);
    sd_source_free(&source);
    return ok;
}

static void check_parse_error(const char *name, const char *text, const char *expected)
{
    sd_buffer error;
    sd_buffer_init(&error);
    sd_op op;
    bool has_op = false;
    check(name, !parse_one(text, &op, &has_op, &error));
    check_message(name, expected, &error);
    sd_buffer_free(&error);
}

static const char *EASY =
    "530070000600195000098000060800060003400803001700020006060000280000419005000080079";
static const char *HARD1 =
    "009748000700000000020109000007000240064010590098000300000803020000000006000275900";
static const char *HARD2 =
    "800000000003600000070090200050007000000045700000100030001000068008500010090000400";
static const char *UNSAT =
    "054678912672195348198342567809761423426853791713924856961537284287419635345286179";
static const char *MULTI2 =
    "534008912672195348198342567859001423426853791713924856961537284287419635345286179";
static const char *SOLVED =
    "534678912672195348198342567859761423426853791713924856961537284287419635345286179";
static const char *SOLVED_HARD1 =
    "519748632783652419426139875357986241264317598198524367975863124832491756641275983";
static const char *SOLVED_HARD2 =
    "812753649943682175675491283154237896369845721287169534521974368438526917796318452";
static const char *EMPTY_SOLUTION =
    "123456789456789123789123456214365897365897214897214365531642978642978531978531642";

static const char *SOLVED_GRID =
    "+-------+-------+-------+\n"
    "| 5 3 4 | 6 7 8 | 9 1 2 |\n"
    "| 6 7 2 | 1 9 5 | 3 4 8 |\n"
    "| 1 9 8 | 3 4 2 | 5 6 7 |\n"
    "+-------+-------+-------+\n"
    "| 8 5 9 | 7 6 1 | 4 2 3 |\n"
    "| 4 2 6 | 8 5 3 | 7 9 1 |\n"
    "| 7 1 3 | 9 2 4 | 8 5 6 |\n"
    "+-------+-------+-------+\n"
    "| 9 6 1 | 5 3 7 | 2 8 4 |\n"
    "| 2 8 7 | 4 1 9 | 6 3 5 |\n"
    "| 3 4 5 | 2 8 6 | 1 7 9 |\n"
    "+-------+-------+-------+\n";

static void digits_of(const char *puzzle, unsigned char *digits)
{
    for (int index = 0; index < SD_CELL_COUNT; index++) {
        char c = puzzle[index];
        digits[index] = (unsigned char)((c == '0' || c == '.') ? 0 : c - '0');
    }
}

static void solver_for(const char *puzzle, sd_solver *solver)
{
    unsigned char digits[SD_CELL_COUNT];
    digits_of(puzzle, digits);
    sd_solver_init(solver);
    memcpy(solver->given, digits, SD_CELL_COUNT);
}

static bool is_valid_solution(const unsigned char *board, const unsigned char *givens)
{
    for (int index = 0; index < SD_CELL_COUNT; index++) {
        if (board[index] < 1 || board[index] > 9) {
            return false;
        }
        if (givens != NULL && givens[index] != 0 && givens[index] != board[index]) {
            return false;
        }
    }
    for (int row = 0; row < SD_GRID; row++) {
        bool seen[10] = {false};
        for (int col = 0; col < SD_GRID; col++) {
            int value = board[row * SD_GRID + col];
            if (seen[value]) {
                return false;
            }
            seen[value] = true;
        }
    }
    for (int col = 0; col < SD_GRID; col++) {
        bool seen[10] = {false};
        for (int row = 0; row < SD_GRID; row++) {
            int value = board[row * SD_GRID + col];
            if (seen[value]) {
                return false;
            }
            seen[value] = true;
        }
    }
    for (int box = 0; box < SD_BOX_COUNT; box++) {
        bool seen[10] = {false};
        int base_row = (box / 3) * 3;
        int base_col = (box % 3) * 3;
        for (int dr = 0; dr < 3; dr++) {
            for (int dc = 0; dc < 3; dc++) {
                int value = board[(base_row + dr) * SD_GRID + base_col + dc];
                if (seen[value]) {
                    return false;
                }
                seen[value] = true;
            }
        }
    }
    return true;
}

/* -- independent recursive reference solver ------------------------------ */

typedef struct {
    bool row_used[SD_GRID][10];
    bool col_used[SD_GRID][10];
    bool box_used[SD_BOX_COUNT][10];
    int cell_row[SD_CELL_COUNT];
    int cell_col[SD_CELL_COUNT];
    int cell_box[SD_CELL_COUNT];
    int count_cells;
    int chosen[SD_CELL_COUNT];
    const unsigned char *givens;
    int limit;
    int found;
    bool capped;
    uint64_t nodes;
    uint64_t placements;
    uint64_t backtracks;
    uint64_t checks;
    bool has_first;
    unsigned char first[SD_CELL_COUNT];
} reference_state;

static void reference_record(reference_state *state)
{
    if (!state->has_first) {
        memcpy(state->first, state->givens, SD_CELL_COUNT);
        for (int index = 0; index < state->count_cells; index++) {
            state->first[state->cell_row[index] * SD_GRID + state->cell_col[index]]
                = (unsigned char)state->chosen[index];
        }
        state->has_first = true;
    }
}

/* Returns true when the limit was reached (stop the whole search). */
static bool reference_fill(reference_state *state, int cell)
{
    if (cell == state->count_cells) {
        state->found++;
        reference_record(state);
        if (state->found >= state->limit) {
            state->capped = true;
            return true;
        }
        return false;
    }
    int row = state->cell_row[cell];
    int col = state->cell_col[cell];
    int box = state->cell_box[cell];
    for (int digit = 1; digit <= 9; digit++) {
        state->nodes++;
        state->checks++;
        if (state->row_used[row][digit]) {
            continue;
        }
        state->checks++;
        if (state->col_used[col][digit]) {
            continue;
        }
        state->checks++;
        if (state->box_used[box][digit]) {
            continue;
        }
        state->row_used[row][digit] = true;
        state->col_used[col][digit] = true;
        state->box_used[box][digit] = true;
        state->chosen[cell] = digit;
        state->placements++;
        bool stop = reference_fill(state, cell + 1);
        state->row_used[row][digit] = false;
        state->col_used[col][digit] = false;
        state->box_used[box][digit] = false;
        state->chosen[cell] = 0;
        if (stop) {
            return true;
        }
    }
    if (cell > 0) {
        state->backtracks++;
    }
    return false;
}

static void reference_search(const unsigned char *givens, int limit, reference_state *state)
{
    memset(state, 0, sizeof *state);
    state->givens = givens;
    state->limit = limit;
    for (int index = 0; index < SD_CELL_COUNT; index++) {
        int value = givens[index];
        int row = index / SD_GRID;
        int col = index % SD_GRID;
        int box = (row / 3) * 3 + col / 3;
        if (value == 0) {
            state->cell_row[state->count_cells] = row;
            state->cell_col[state->count_cells] = col;
            state->cell_box[state->count_cells] = box;
            state->count_cells++;
        } else {
            state->row_used[row][value] = true;
            state->col_used[col][value] = true;
            state->box_used[box][value] = true;
        }
    }
    if (state->count_cells == 0) {
        state->found = 1;
        state->capped = limit >= 1;
        memcpy(state->first, givens, SD_CELL_COUNT);
        state->has_first = true;
        return;
    }
    reference_fill(state, 0);
}

static uint64_t rng_state = 0x9E3779B97F4A7C15ULL;

static uint64_t rng_next(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static int rng_below(int bound)
{
    return (int)(rng_next() % (uint64_t)bound);
}

static void shuffle_ints(int *values, int count)
{
    for (int i = count - 1; i > 0; i--) {
        int j = rng_below(i + 1);
        int temp = values[i];
        values[i] = values[j];
        values[j] = temp;
    }
}

/* Builds a random valid complete grid by shuffling a base pattern. */
static void random_solution(unsigned char *board)
{
    int base[SD_GRID][SD_GRID];
    for (int row = 0; row < SD_GRID; row++) {
        for (int col = 0; col < SD_GRID; col++) {
            base[row][col] = ((row * 3 + row / 3 + col) % 9) + 1;
        }
    }
    int digits[9];
    for (int i = 0; i < 9; i++) {
        digits[i] = i + 1;
    }
    shuffle_ints(digits, 9);
    int grid[SD_GRID][SD_GRID];
    for (int row = 0; row < SD_GRID; row++) {
        for (int col = 0; col < SD_GRID; col++) {
            grid[row][col] = digits[base[row][col] - 1];
        }
    }
    int bands[3] = {0, 1, 2};
    shuffle_ints(bands, 3);
    int row_order[9];
    for (int b = 0; b < 3; b++) {
        int rows[3] = {bands[b] * 3, bands[b] * 3 + 1, bands[b] * 3 + 2};
        shuffle_ints(rows, 3);
        row_order[b * 3] = rows[0];
        row_order[b * 3 + 1] = rows[1];
        row_order[b * 3 + 2] = rows[2];
    }
    int stacks[3] = {0, 1, 2};
    shuffle_ints(stacks, 3);
    int col_order[9];
    for (int s = 0; s < 3; s++) {
        int cols[3] = {stacks[s] * 3, stacks[s] * 3 + 1, stacks[s] * 3 + 2};
        shuffle_ints(cols, 3);
        col_order[s * 3] = cols[0];
        col_order[s * 3 + 1] = cols[1];
        col_order[s * 3 + 2] = cols[2];
    }
    for (int row = 0; row < SD_GRID; row++) {
        for (int col = 0; col < SD_GRID; col++) {
            board[row * SD_GRID + col] = (unsigned char)grid[row_order[row]][col_order[col]];
        }
    }
}

/* -- source and parser tests --------------------------------------------- */

static void source_tests(void)
{
    sd_buffer error;
    sd_buffer_init(&error);

    sd_source source;
    check("source ok", sd_source_from_bytes((const unsigned char *)"solve\n", 6, "t", &source,
                                            &error));
    check_size("source line count", 1, source.line_count);
    check_bytes("source line", "solve", 5, source.lines[0].ptr, source.lines[0].len);
    sd_source_free(&source);

    const unsigned char bom[] = {0xEF, 0xBB, 0xBF, 's', 'o', 'l', 'v', 'e'};
    check("source BOM", sd_source_from_bytes(bom, sizeof bom, "t", &source, &error));
    check_size("BOM line len", 5, source.lines[0].len);
    check_bytes("BOM text", "solve", 5, source.lines[0].ptr, source.lines[0].len);
    sd_source_free(&source);

    const unsigned char double_bom[] = {0xEF, 0xBB, 0xBF, 0xEF, 0xBB, 0xBF, 'a'};
    check("double BOM", sd_source_from_bytes(double_bom, sizeof double_bom, "t", &source,
                                             &error));
    check_size("double BOM len", 4, source.lines[0].len);
    check_bytes("double BOM bytes", "\xEF\xBB\xBF" "a", 4, source.lines[0].ptr,
                source.lines[0].len);
    sd_source_free(&source);

    const unsigned char bad[] = {'s', 'o', 'l', 'v', 'e', '\n', 0xFF};
    check("invalid utf8 rejected", !sd_source_from_bytes(bad, sizeof bad, "script.sd", &source,
                                                         &error));
    check_message("invalid utf8 offset", "'script.sd' is not valid UTF-8 (byte offset 6).",
                  &error);

    const unsigned char overlong[] = {0xC0, 0xAF};
    check("overlong rejected", !sd_source_from_bytes(overlong, sizeof overlong, "n", &source,
                                                     &error));
    check_message("overlong offset", "'n' is not valid UTF-8 (byte offset 0).", &error);
    const unsigned char surrogate[] = {'a', 0xED, 0xA0, 0x80};
    check("surrogate rejected", !sd_source_from_bytes(surrogate, sizeof surrogate, "n", &source,
                                                      &error));
    check_message("surrogate offset", "'n' is not valid UTF-8 (byte offset 1).", &error);
    const unsigned char too_big[] = {'a', 'b', 0xF4, 0x90, 0x80, 0x80};
    check("out of range rejected", !sd_source_from_bytes(too_big, sizeof too_big, "n", &source,
                                                         &error));
    check_message("out of range offset", "'n' is not valid UTF-8 (byte offset 2).", &error);

    check("CRLF bare CR split", sd_source_from_bytes((const unsigned char *)"a\nb\r\nc\rd", 8,
                                                     "t", &source, &error));
    check_size("split count", 4, source.line_count);
    check_bytes("split 0", "a", 1, source.lines[0].ptr, source.lines[0].len);
    check_bytes("split 1", "b", 1, source.lines[1].ptr, source.lines[1].len);
    check_bytes("split 2", "c", 1, source.lines[2].ptr, source.lines[2].len);
    check_bytes("split 3", "d", 1, source.lines[3].ptr, source.lines[3].len);
    sd_source_free(&source);

    check("trailing newline no empty line", sd_source_from_bytes(
              (const unsigned char *)"a\n", 2, "t", &source, &error));
    check_size("trailing count", 1, source.line_count);
    sd_source_free(&source);

    check("empty source", sd_source_from_bytes((const unsigned char *)"", 0, "t", &source,
                                               &error));
    check_size("empty lines", 0, source.line_count);
    sd_source_free(&source);

    check("double newline", sd_source_from_bytes((const unsigned char *)"\n\n", 2, "t",
                                                 &source, &error));
    check_size("blank lines", 2, source.line_count);
    sd_source_free(&source);

    check("cr crlf", sd_source_from_bytes((const unsigned char *)"a\r\r\n", 4, "t", &source,
                                          &error));
    check_size("cr crlf lines", 2, source.line_count);
    check_bytes("cr crlf second", "", 0, source.lines[1].ptr, source.lines[1].len);
    sd_source_free(&source);

    sd_buffer_free(&error);
}

static void parser_tests(void)
{
    sd_buffer error;
    sd_buffer_init(&error);
    sd_op op;
    bool has_op = false;

    check("blank line", parse_one("", &op, &has_op, &error));
    check("blank has no op", !has_op);
    check("blank spaces", parse_one("   \t ", &op, &has_op, &error));
    check("blank spaces no op", !has_op);
    check("comment line", parse_one("# comment", &op, &has_op, &error));
    check("comment no op", !has_op);
    check("indented comment", parse_one("  \t# indented", &op, &has_op, &error));
    check("indented comment no op", !has_op);

    check_parse_error("hash after command", "solve # comment",
                      "<test>: line 1, column 7: unexpected argument '#'.");

    check("solve parse", parse_one("solve", &op, &has_op, &error));
    check("solve kind", op.kind == SD_SOLVE && op.line == 1 && op.column == 1);
    check("indented solve column", parse_one("  solve  \t", &op, &has_op, &error)
                                       && op.column == 3);
    check("count default", parse_one("count", &op, &has_op, &error)
                               && op.kind == SD_COUNT && op.number == 1000);
    check("count 1", parse_one("count 1", &op, &has_op, &error) && op.number == 1);
    check("count 10000", parse_one("count 10000", &op, &has_op, &error) && op.number == 10000);
    check("count leading zeros", parse_one("count 0050", &op, &has_op, &error)
                                     && op.number == 50);

    check("set parse", parse_one("set 3 7 5", &op, &has_op, &error)
                           && op.kind == SD_SET && op.row == 3 && op.col == 7
                           && op.value == 5);
    check("set whitespace", parse_one("\tset\t 0 \t 8 9 ", &op, &has_op, &error)
                                && op.column == 2 && op.row == 0 && op.col == 8
                                && op.value == 9);
    check("set leading zeros", parse_one("set 08 00 09", &op, &has_op, &error)
                                   && op.row == 8 && op.col == 0 && op.value == 9);

    check("unset parse", parse_one("unset 0 8", &op, &has_op, &error)
                             && op.kind == SD_UNSET && op.row == 0 && op.col == 8);
    check("candidates parse", parse_one("candidates 4 4", &op, &has_op, &error)
                                  && op.kind == SD_CANDIDATES && op.row == 4 && op.col == 4);

    char puzzle_line[128];
    snprintf(puzzle_line, sizeof puzzle_line, "puzzle %s", EASY);
    check("puzzle parse", parse_one(puzzle_line, &op, &has_op, &error)
                              && op.kind == SD_PUZZLE && op.line == 1 && op.column == 1);
    check_int("puzzle cell 0", 5, op.puzzle[0]);
    check_int("puzzle cell 2 empty", 0, op.puzzle[2]);
    check_int("puzzle cell 4", 7, op.puzzle[4]);
    int given_count = 0;
    for (int i = 0; i < SD_CELL_COUNT; i++) {
        if (op.puzzle[i] != 0) {
            given_count++;
        }
    }
    check_int("puzzle givens", 30, given_count);

    char dots[128];
    snprintf(dots, sizeof dots, "puzzle %.*s", 81,
             ".................................................................................");
    check("puzzle dots", parse_one(dots, &op, &has_op, &error));
    bool all_zero = true;
    for (int i = 0; i < SD_CELL_COUNT; i++) {
        if (op.puzzle[i] != 0) {
            all_zero = false;
        }
    }
    check("puzzle dots all empty", all_zero);

    check_parse_error("puzzle missing argument", "puzzle",
                      "<test>: line 1, column 7: puzzle requires an argument.");
    char short_puzzle[128];
    snprintf(short_puzzle, sizeof short_puzzle, "  puzzle %.*s", 80,
             "00000000000000000000000000000000000000000000000000000000000000000000000000000000");
    check_parse_error("puzzle too short", short_puzzle,
                      "<test>: line 1, column 10: invalid puzzle: expected 81 characters, got 80.");

    char bad_char[128];
    char base[82];
    memcpy(base, EASY, 81);
    base[81] = '\0';
    base[7] = 'x';
    snprintf(bad_char, sizeof bad_char, "puzzle %s", base);
    check_parse_error("puzzle invalid char", bad_char,
                      "<test>: line 1, column 8: invalid puzzle: unexpected character 'x' at "
                      "position 8.");

    char hangul[256];
    memcpy(base, EASY, 81);
    base[81] = '\0';
    int offset = 0;
    for (int i = 0; i < 81; i++) {
        if (i == 0) {
            hangul[offset++] = (char)0xEA;
            hangul[offset++] = (char)0xB0;
            hangul[offset++] = (char)0x80; /* U+AC00 */
        } else {
            hangul[offset++] = base[i];
        }
    }
    hangul[offset] = '\0';
    char hangul_line[400];
    snprintf(hangul_line, sizeof hangul_line, "puzzle %s", hangul);
    check_parse_error("puzzle hangul char", hangul_line,
                      "<test>: line 1, column 8: invalid puzzle: unexpected character '\xEA\xB0"
                      "\x80' at position 1.");

    char hangul_last[256];
    offset = 0;
    for (int i = 0; i < 80; i++) {
        hangul_last[offset++] = '0';
    }
    hangul_last[offset++] = (char)0xEA;
    hangul_last[offset++] = (char)0xB0;
    hangul_last[offset++] = (char)0x80;
    hangul_last[offset] = '\0';
    snprintf(hangul_line, sizeof hangul_line, "puzzle %s", hangul_last);
    check_parse_error("puzzle multibyte 81 codepoints", hangul_line,
                      "<test>: line 1, column 8: invalid puzzle: unexpected character '\xEA\xB0"
                      "\x80' at position 81.");

    check_parse_error("set missing args", "set 1 2",
                      "<test>: line 1, column 4: set requires 3 arguments.");
    check_parse_error("set extra arg", "set 1 2 3 4",
                      "<test>: line 1, column 11: unexpected argument '4'.");
    check_parse_error("unset missing", "unset 1",
                      "<test>: line 1, column 6: unset requires 2 arguments.");
    check_parse_error("unset extra", "unset 1 2 3",
                      "<test>: line 1, column 11: unexpected argument '3'.");
    check_parse_error("candidates missing", "candidates 1",
                      "<test>: line 1, column 11: candidates requires 2 arguments.");
    check_parse_error("candidates extra", "candidates 1 2 3",
                      "<test>: line 1, column 16: unexpected argument '3'.");
    check_parse_error("count extra", "count 5 6",
                      "<test>: line 1, column 9: unexpected argument '6'.");
    check_parse_error("solve extra", "solve x",
                      "<test>: line 1, column 7: unexpected argument 'x'.");
    check_parse_error("dump extra", "dump x",
                      "<test>: line 1, column 6: unexpected argument 'x'.");
    check_parse_error("clear extra", "clear x",
                      "<test>: line 1, column 7: unexpected argument 'x'.");

    check_parse_error("unknown command", "  reset 1",
                      "<test>: line 1, column 3: unknown command 'reset'.");
    check_parse_error("unknown command unicode", "\xEA\xB0\x80\xEB\x82\x98 1",
                      "<test>: line 1, column 1: unknown command '\xEA\xB0\x80\xEB\x82\x98'.");

    check_parse_error("row negative", "set -1 0 5",
                      "<test>: line 1, column 5: invalid row '-1': expected a non-negative "
                      "integer.");
    check_parse_error("row 9", "set 9 0 5",
                      "<test>: line 1, column 5: invalid row '9': exceeds 8.");
    check_parse_error("column negative", "set 0 -1 5",
                      "<test>: line 1, column 7: invalid column '-1': expected a non-negative "
                      "integer.");
    check_parse_error("column 9", "set 0 9 5",
                      "<test>: line 1, column 7: invalid column '9': exceeds 8.");
    check_parse_error("value 0", "set 0 0 0",
                      "<test>: line 1, column 9: invalid value '0': must be at least 1.");
    check_parse_error("value 10", "set 0 0 10",
                      "<test>: line 1, column 9: invalid value '10': exceeds 9.");
    check_parse_error("value x", "set 0 0 x",
                      "<test>: line 1, column 9: invalid value 'x': expected a non-negative "
                      "integer.");
    check_parse_error("value plus", "set 0 0 +5",
                      "<test>: line 1, column 9: invalid value '+5': expected a non-negative "
                      "integer.");
    check_parse_error("unset row 9", "unset 9 0",
                      "<test>: line 1, column 7: invalid row '9': exceeds 8.");
    check_parse_error("candidates column 9", "candidates 0 9",
                      "<test>: line 1, column 14: invalid column '9': exceeds 8.");
    check_parse_error("count 0", "count 0",
                      "<test>: line 1, column 7: invalid limit '0': must be at least 1.");
    check_parse_error("count too big", "count 10001",
                      "<test>: line 1, column 7: invalid limit '10001': exceeds 10000.");
    check_parse_error("count negative", "count -5",
                      "<test>: line 1, column 7: invalid limit '-5': expected a non-negative "
                      "integer.");
    check_parse_error("row before column", "set 9 9 99",
                      "<test>: line 1, column 5: invalid row '9': exceeds 8.");
    check_parse_error("column before value", "set 1 9 99",
                      "<test>: line 1, column 7: invalid column '9': exceeds 8.");

    /* NBSP is not a separator, so the whole line is one unknown command. */
    char nbsp_line[256];
    snprintf(nbsp_line, sizeof nbsp_line, "  puzzle\xC2\xA0%s", EASY);
    sd_source source;
    check("nbsp source", sd_source_from_bytes((const unsigned char *)nbsp_line,
                                              strlen(nbsp_line), "<test>", &source, &error));
    sd_program program;
    check("nbsp parse fails", !sd_parse_source(&source, &program, &error));
    char nbsp_expected[512];
    snprintf(nbsp_expected, sizeof nbsp_expected,
             "<test>: line 1, column 3: unknown command 'puzzle\xC2\xA0%s'.", EASY);
    check_message("nbsp message", nbsp_expected, &error);
    sd_source_free(&source);

    char wide_space[16] = "solve\xE3\x80\x80" "count";
    check_parse_error("ideographic space is not a separator", wide_space,
                      "<test>: line 1, column 1: unknown command 'solve\xE3\x80\x80"
                      "count'.");

    char tokens[64] = "  count 5\xEA\xB0\x80";
    check_parse_error("multibyte invalid limit", tokens,
                      "<test>: line 1, column 9: invalid limit '5\xEA\xB0\x80': expected a "
                      "non-negative integer.");

    /* The first parse error stops the parse. */
    sd_source_from_bytes((const unsigned char *)"solve\nclear\nset 0 0 5\nset 0 0 0\n", 34,
                         "<test>", &source, &error);
    check("parse error stops", !sd_parse_source(&source, &program, &error));
    check("parse error line 4",
          strstr(buffer_text(&error), ": line 4, column 9: invalid value '0'") != NULL);
    sd_source_free(&source);

    sd_buffer_free(&error);
}

/* -- solver tests -------------------------------------------------------- */

static void solver_tests(void)
{
    sd_solver solver;
    sd_solver_init(&solver);
    check_int("default givens", 0, solver.given[0]);
    check("default has no last", !solver.has_last_solution);
    check_u64("default nodes", 0, solver.nodes_visited);
    check_u64("default solves", 0, (uint64_t)solver.solves);

    check("box index", (0 / 3) * 3 + 0 / 3 == 0 && (4 / 3) * 3 + 5 / 3 == 4
                           && (6 / 3) * 3 + 7 / 3 == 8);

    sd_buffer message;
    sd_buffer_init(&message);
    check("set ok", sd_solver_set_cell(&solver, 0, 0, 5, &message));
    check("set second", sd_solver_set_cell(&solver, 4, 7, 9, &message));
    check_int("given cell 0", 5, solver.given[0]);
    check_int("given cell 4,7", 9, solver.given[4 * 9 + 7]);
    check("unset ok", sd_solver_unset_cell(&solver, 0, 0, &message));
    check("unset missing fails", !sd_solver_unset_cell(&solver, 0, 0, &message));
    check_message("unset missing message", "no given at (0, 0).", &message);

    check("duplicate set", sd_solver_set_cell(&solver, 2, 3, 7, &message));
    check("duplicate fails same", !sd_solver_set_cell(&solver, 2, 3, 7, &message));
    check_message("duplicate message", "a given is already set at (2, 3).", &message);
    check("duplicate fails other", !sd_solver_set_cell(&solver, 2, 3, 1, &message));
    check_message("duplicate message other", "a given is already set at (2, 3).", &message);

    sd_solver conflict;
    sd_solver_init(&conflict);
    check("conflict setup", sd_solver_set_cell(&conflict, 0, 0, 5, &message));
    check("conflict row", !sd_solver_set_cell(&conflict, 0, 8, 5, &message));
    check_message("conflict row message",
                  "given at (0, 8) conflicts with given at (0, 0).", &message);
    check("conflict column", !sd_solver_set_cell(&conflict, 8, 0, 5, &message));
    check_message("conflict column message",
                  "given at (8, 0) conflicts with given at (0, 0).", &message);
    check("conflict box", !sd_solver_set_cell(&conflict, 1, 1, 5, &message));
    check_message("conflict box message",
                  "given at (1, 1) conflicts with given at (0, 0).", &message);

    solver_for(EASY, &solver);
    check("easy conflict in row-major", !sd_solver_set_cell(&solver, 1, 2, 5, &message));
    check_message("easy conflict message",
                  "given at (1, 2) conflicts with given at (0, 0).", &message);

    sd_solver ordered;
    sd_solver_init(&ordered);
    check("ordered setup 1", sd_solver_set_cell(&ordered, 1, 5, 4, &message));
    check("ordered setup 2", sd_solver_set_cell(&ordered, 5, 1, 4, &message));
    check("ordered conflict", !sd_solver_set_cell(&ordered, 5, 5, 4, &message));
    check_message("ordered conflict message",
                  "given at (5, 5) conflicts with given at (1, 5).", &message);

    unsigned char conflict_puzzle[SD_CELL_COUNT];
    memset(conflict_puzzle, 0, sizeof conflict_puzzle);
    conflict_puzzle[0] = 5;
    conflict_puzzle[8] = 5;
    check("puzzle conflict rejected",
          !sd_solver_load_puzzle(&solver, conflict_puzzle, &message));
    check_message("puzzle conflict message",
                  "given at (0, 8) conflicts with given at (0, 0).", &message);
    check_int("puzzle conflict atomic", 5, solver.given[0]);
    check_int("puzzle conflict atomic col 8", 0, solver.given[8]);

    unsigned char digits[SD_CELL_COUNT];
    digits_of(EASY, digits);
    check("load easy ok", sd_solver_load_puzzle(&solver, digits, &message));
    int easy_givens = 0;
    for (int i = 0; i < SD_CELL_COUNT; i++) {
        if (solver.given[i] != 0) {
            easy_givens++;
        }
    }
    check_int("load easy givens", 30, easy_givens);

    solver_for(EASY, &solver);
    int digits_out[9];
    int count = sd_solver_candidates(&solver, 0, 0, digits_out);
    check_int("candidates given count", 1, count);
    check_int("candidates given value", 5, digits_out[0]);
    count = sd_solver_candidates(&solver, 0, 2, digits_out);
    check_int("candidates 0,2 count", 3, count);
    check("candidates 0,2 values", digits_out[0] == 1 && digits_out[1] == 2
                                       && digits_out[2] == 4);
    count = sd_solver_candidates(&solver, 0, 3, digits_out);
    check("candidates 0,3 values", count == 2 && digits_out[0] == 2 && digits_out[1] == 6);
    count = sd_solver_candidates(&solver, 4, 0, digits_out);
    check("candidates 4,0 values", count == 1 && digits_out[0] == 4);
    count = sd_solver_candidates(&solver, 8, 4, digits_out);
    check("candidates 8,4 given", count == 1 && digits_out[0] == 8);
    check_u64("candidates read only", 0, solver.nodes_visited);

    solver_for(UNSAT, &solver);
    count = sd_solver_candidates(&solver, 0, 0, digits_out);
    check_int("candidates none", 0, count);

    sd_solver empty;
    sd_solver_init(&empty);
    count = sd_solver_candidates(&empty, 4, 4, digits_out);
    check_int("empty candidates count", 9, count);
    check("empty candidates values", digits_out[0] == 1 && digits_out[8] == 9);

    sd_buffer out;
    sd_buffer_init(&out);
    solver_for(EASY, &solver);
    check("dump ok", sd_solver_dump(&solver, &out));
    check("dump givens line", strstr(buffer_text(&out), "givens: 30\n") != NULL);
    check("dump empty line", strstr(buffer_text(&out), "empty: 51\n") != NULL);
    check("dump board row", strstr(buffer_text(&out), "| 5 3 . | . 7 . | . . . |\n") != NULL);
    check("dump border count",
          strstr(buffer_text(&out), "+-------+-------+-------+\n") != NULL);

    /* clear keeps counters */
    buffer_reset(&out);
    check("solve easy ok", sd_solver_solve(&solver, &out, &message));
    check_string("solve easy grid", SOLVED_GRID, buffer_text(&out));
    check_string("solve easy last", SOLVED, solver.last_solution);
    sd_solver_clear(&solver);
    check("clear givens", solver.given[0] == 0);
    check("clear last", !solver.has_last_solution);
    check_u64("clear keeps nodes", 37652, solver.nodes_visited);
    check_size("clear keeps solves", 1, solver.solves);

    sd_buffer_free(&out);
    sd_buffer_free(&message);
}

static void solve_count_tests(void)
{
    sd_buffer message;
    sd_buffer error;
    sd_buffer out;
    sd_buffer_init(&message);
    sd_buffer_init(&error);
    sd_buffer_init(&out);
    sd_solver solver;

    solver_for(EASY, &solver);
    check("solve easy", sd_solver_solve(&solver, &out, &message));
    check_string("solve easy grid text", SOLVED_GRID, buffer_text(&out));
    check_string("solve easy last solution", SOLVED, solver.last_solution);
    check_u64("easy nodes", 37652, solver.nodes_visited);
    check_u64("easy placements", 4208, solver.placements);
    check_u64("easy backtracks", 4157, solver.backtracks);
    check_u64("easy checks", 54788, solver.constraint_checks);
    check_u64("easy solutions found", 1, solver.solutions_found);
    check("easy invariant", solver.nodes_visited <= solver.constraint_checks
                                && solver.constraint_checks <= 3 * solver.nodes_visited);
    check_size("easy solves", 1, solver.solves);

    solver_for(HARD1, &solver);
    buffer_reset(&out);
    check("solve hard1", sd_solver_solve(&solver, &out, &message));
    check_string("hard1 solution", SOLVED_HARD1, solver.last_solution);
    check_u64("hard1 nodes", 121524, solver.nodes_visited);
    unsigned char board[SD_CELL_COUNT];
    unsigned char givens[SD_CELL_COUNT];
    digits_of(solver.last_solution, board);
    digits_of(HARD1, givens);
    check("hard1 valid", is_valid_solution(board, givens));

    solver_for(HARD2, &solver);
    buffer_reset(&out);
    check("solve hard2", sd_solver_solve(&solver, &out, &message));
    check_string("hard2 solution", SOLVED_HARD2, solver.last_solution);
    check_u64("hard2 nodes", 445778, solver.nodes_visited);
    digits_of(HARD2, givens);
    digits_of(solver.last_solution, board);
    check("hard2 valid", is_valid_solution(board, givens));
    check("hard2 invariant", solver.nodes_visited <= solver.constraint_checks
                                 && solver.constraint_checks <= 3 * solver.nodes_visited);

    sd_solver_init(&solver);
    buffer_reset(&out);
    check("solve empty", sd_solver_solve(&solver, &out, &message));
    check_string("empty first solution", EMPTY_SOLUTION, solver.last_solution);
    digits_of(solver.last_solution, board);
    check("empty solution valid", is_valid_solution(board, NULL));
    check_u64("empty solutions found", 1, solver.solutions_found);

    solver_for(UNSAT, &solver);
    buffer_reset(&out);
    check("solve unsat", sd_solver_solve(&solver, &out, &message));
    check_string("unsat output", "no solution.\n", buffer_text(&out));
    check("unsat last cleared", !solver.has_last_solution);
    check_u64("unsat nodes", 9, solver.nodes_visited);
    check_u64("unsat placements", 0, solver.placements);
    check_u64("unsat backtracks", 0, solver.backtracks);
    check_u64("unsat checks", 10, solver.constraint_checks);
    check_u64("unsat solutions found", 0, solver.solutions_found);

    solver_for(SOLVED, &solver);
    buffer_reset(&out);
    check("solve completed", sd_solver_solve(&solver, &out, &message));
    check_string("completed grid", SOLVED_GRID, buffer_text(&out));
    check_string("completed last", SOLVED, solver.last_solution);
    check_u64("completed nodes", 0, solver.nodes_visited);
    check_u64("completed placements", 0, solver.placements);
    check_u64("completed backtracks", 0, solver.backtracks);
    check_u64("completed checks", 0, solver.constraint_checks);
    check_u64("completed found", 1, solver.solutions_found);
    buffer_reset(&out);
    check("completed count exact", sd_solver_count(&solver, 1000, &out, &message));
    check_string("completed count output", "1 (exact)\n", buffer_text(&out));
    check_size("completed count calls", 1, solver.counts);
    buffer_reset(&out);
    check("completed count 1", sd_solver_count(&solver, 1, &out, &message));
    check_string("completed count 1 output", "1 (capped)\n", buffer_text(&out));
    check_size("completed count calls 2", 2, solver.counts);

    solver_for(EASY, &solver);
    buffer_reset(&out);
    check("count easy", sd_solver_count(&solver, 1000, &out, &message));
    check_string("count easy output", "1 (exact)\n", buffer_text(&out));
    check_u64("count easy nodes", 41679, solver.nodes_visited);
    check_u64("count easy found", 1, solver.solutions_found);
    check_size("count easy calls", 1, solver.counts);

    solver_for(UNSAT, &solver);
    buffer_reset(&out);
    check("count unsat", sd_solver_count(&solver, 1000, &out, &message));
    check_string("count unsat output", "0 (exact)\n", buffer_text(&out));

    solver_for(MULTI2, &solver);
    buffer_reset(&out);
    check("count multi2", sd_solver_count(&solver, 100, &out, &message));
    check_string("count multi2 output", "2 (exact)\n", buffer_text(&out));
    check_u64("count multi2 nodes", 63, solver.nodes_visited);
    check_u64("count multi2 found", 2, solver.solutions_found);
    buffer_reset(&out);
    check("count multi2 capped 1", sd_solver_count(&solver, 1, &out, &message));
    check_string("count multi2 capped 1 output", "1 (capped)\n", buffer_text(&out));
    buffer_reset(&out);
    check("count multi2 capped 2", sd_solver_count(&solver, 2, &out, &message));
    check_string("count multi2 capped 2 output", "2 (capped)\n", buffer_text(&out));

    solver_for(MULTI2, &solver);
    buffer_reset(&out);
    check("solve multi2 first", sd_solver_solve(&solver, &out, &message));
    check_string("multi2 first solution", SOLVED, solver.last_solution);
    check_u64("multi2 first nodes", 26, solver.nodes_visited);

    sd_solver_init(&solver);
    buffer_reset(&out);
    check("count empty 5", sd_solver_count(&solver, 5, &out, &message));
    check_string("count empty 5 output", "5 (capped)\n", buffer_text(&out));
    check_u64("count empty found", 5, solver.solutions_found);
    check("empty count invariant", solver.nodes_visited <= solver.constraint_checks
                                       && solver.constraint_checks <= 3 * solver.nodes_visited);

    solver_for(EASY, &solver);
    buffer_reset(&out);
    check("solve prep", sd_solver_solve(&solver, &out, &message));
    check("reset last ok", sd_solver_set_cell(&solver, 0, 2, 4, &message));
    check("set resets last", !solver.has_last_solution);
    buffer_reset(&out);
    check("solve after set", sd_solver_solve(&solver, &out, &message));
    check("solve after set has last", solver.has_last_solution);
    check("unset resets last", sd_solver_unset_cell(&solver, 0, 2, &message)
                                   && !solver.has_last_solution);

    sd_buffer_free(&out);
    sd_buffer_free(&error);
    sd_buffer_free(&message);
}

static void reference_parity_tests(void)
{
    sd_solver solver;
    sd_buffer message;
    sd_buffer out;
    sd_buffer_init(&message);
    sd_buffer_init(&out);
    unsigned char givens[SD_CELL_COUNT];
    char expected[SD_CELL_COUNT + 1];
    expected[SD_CELL_COUNT] = '\0';

    const char *puzzles[] = {EASY, HARD1, UNSAT, MULTI2};
    for (int p = 0; p < 4; p++) {
        digits_of(puzzles[p], givens);
        reference_state ref;
        reference_search(givens, 1, &ref);
        solver_for(puzzles[p], &solver);
        buffer_reset(&out);
        check("parity solve ok", sd_solver_solve(&solver, &out, &message));
        if (ref.has_first) {
            for (int i = 0; i < SD_CELL_COUNT; i++) {
                expected[i] = (char)('0' + ref.first[i]);
            }
            check_string("parity solve last", expected, solver.last_solution);
            check("parity solve valid", is_valid_solution(ref.first, givens));
        } else {
            check("parity solve none", !solver.has_last_solution);
        }
        check_u64("parity solve nodes", ref.nodes, solver.nodes_visited);
        check_u64("parity solve placements", ref.placements, solver.placements);
        check_u64("parity solve backtracks", ref.backtracks, solver.backtracks);
        check_u64("parity solve checks", ref.checks, solver.constraint_checks);
        check_u64("parity solve found", (uint64_t)ref.found, solver.solutions_found);

        reference_search(givens, 20, &ref);
        solver_for(puzzles[p], &solver);
        buffer_reset(&out);
        check("parity count ok", sd_solver_count(&solver, 20, &out, &message));
        check_u64("parity count nodes", ref.nodes, solver.nodes_visited);
        check_u64("parity count placements", ref.placements, solver.placements);
        check_u64("parity count backtracks", ref.backtracks, solver.backtracks);
        check_u64("parity count checks", ref.checks, solver.constraint_checks);
        check_u64("parity count found", (uint64_t)ref.found, solver.solutions_found);
    }

    unsigned char almost[SD_CELL_COUNT];
    digits_of(SOLVED, almost);
    almost[40] = 0;
    reference_state ref;
    reference_search(almost, 1, &ref);
    sd_solver_init(&solver);
    check("almost load", sd_solver_load_puzzle(&solver, almost, &message));
    buffer_reset(&out);
    check("almost solve", sd_solver_solve(&solver, &out, &message));
    check_u64("almost nodes", ref.nodes, solver.nodes_visited);
    for (int i = 0; i < SD_CELL_COUNT; i++) {
        expected[i] = (char)('0' + ref.first[i]);
    }
    check_string("almost solution", expected, solver.last_solution);

    /* Reference summary counts. */
    digits_of(EASY, givens);
    reference_search(givens, 1000, &ref);
    check("ref easy found", ref.found == 1 && !ref.capped);
    digits_of(UNSAT, givens);
    reference_search(givens, 1000, &ref);
    check("ref unsat found", ref.found == 0 && !ref.capped);
    digits_of(MULTI2, givens);
    reference_search(givens, 1000, &ref);
    check("ref multi found", ref.found == 2 && !ref.capped && ref.nodes == 63);
    memset(givens, 0, SD_CELL_COUNT);
    reference_search(givens, 5, &ref);
    check("ref empty capped", ref.found == 5 && ref.capped);

    /* Random puzzles parity. */
    rng_state = 0x9E3779B97F4A7C15ULL;
    for (int trial = 0; trial < 30; trial++) {
        unsigned char solution[SD_CELL_COUNT];
        random_solution(solution);
        check("random solution valid", is_valid_solution(solution, NULL));
        int clue_count = 34 + rng_below(21);
        bool keep[SD_CELL_COUNT];
        memset(keep, 0, sizeof keep);
        int placed = 0;
        while (placed < clue_count) {
            int index = rng_below(SD_CELL_COUNT);
            if (!keep[index]) {
                keep[index] = true;
                placed++;
            }
        }
        unsigned char puzzle[SD_CELL_COUNT];
        for (int i = 0; i < SD_CELL_COUNT; i++) {
            puzzle[i] = keep[i] ? solution[i] : 0;
        }
        int limits[3] = {5, 10, 20};
        int limit = limits[trial % 3];

        reference_search(puzzle, 1, &ref);
        sd_solver_init(&solver);
        check("random load", sd_solver_load_puzzle(&solver, puzzle, &message));
        buffer_reset(&out);
        check("random solve", sd_solver_solve(&solver, &out, &message));
        if (ref.has_first) {
            for (int i = 0; i < SD_CELL_COUNT; i++) {
                expected[i] = (char)('0' + ref.first[i]);
            }
            check_string("random solve last", expected, solver.last_solution);
        } else {
            check("random solve none", !solver.has_last_solution);
        }
        check_u64("random solve nodes", ref.nodes, solver.nodes_visited);
        check_u64("random solve placements", ref.placements, solver.placements);
        check_u64("random solve backtracks", ref.backtracks, solver.backtracks);
        check_u64("random solve checks", ref.checks, solver.constraint_checks);

        reference_search(puzzle, limit, &ref);
        sd_solver_init(&solver);
        check("random count load", sd_solver_load_puzzle(&solver, puzzle, &message));
        buffer_reset(&out);
        check("random count", sd_solver_count(&solver, limit, &out, &message));
        check_u64("random count nodes", ref.nodes, solver.nodes_visited);
        check_u64("random count placements", ref.placements, solver.placements);
        check_u64("random count backtracks", ref.backtracks, solver.backtracks);
        check_u64("random count checks", ref.checks, solver.constraint_checks);
        check_u64("random count found", (uint64_t)ref.found, solver.solutions_found);
        check("random invariant", solver.nodes_visited <= solver.constraint_checks
                                      && solver.constraint_checks <= 3 * solver.nodes_visited);
    }

    sd_buffer_free(&out);
    sd_buffer_free(&message);
}

/* -- engine and report tests --------------------------------------------- */

static void engine_tests(void)
{
    sd_result result;
    sd_buffer error;
    sd_buffer_init(&error);

    check("empty script runs", run_text("", &result, &error));
    check_string("empty output", "", buffer_text(&result.output));
    check_size("empty operations", 0, result.operations);
    check_int("empty given count", 0, result.given_count);
    check_int("empty cells", 81, result.empty_cells);
    check("empty no last", !result.has_last_solution);
    sd_result_free(&result);

    check("set unset candidates",
          run_text("set 0 0 5\nunset 0 0\ncandidates 0 0\n", &result, &error));
    check_string("candidates all output", "[1, 2, 3, 4, 5, 6, 7, 8, 9]\n",
                 buffer_text(&result.output));
    check_size("candidates operations", 3, result.operations);
    sd_result_free(&result);

    char script[512];
    snprintf(script, sizeof script, "puzzle %s\ncandidates 0 0\ncandidates 0 2\ncandidates 0 3\n",
             EASY);
    check("candidates puzzle", run_text(script, &result, &error));
    check_string("candidates puzzle output", "[5]\n[1, 2, 4]\n[2, 6]\n",
                 buffer_text(&result.output));
    check_int("candidates given count", 30, result.given_count);
    check_int("candidates empty cells", 51, result.empty_cells);
    sd_result_free(&result);

    snprintf(script, sizeof script, "puzzle %s\nsolve\n", EASY);
    check("solve script", run_text(script, &result, &error));
    check_string("solve script output", SOLVED_GRID, buffer_text(&result.output));
    check_size("solve operations", 2, result.operations);
    check_size("solve count", 1, result.solves);
    check_string("solve last", SOLVED, result.last_solution);
    check("solve has last", result.has_last_solution);
    sd_result_free(&result);

    snprintf(script, sizeof script, "puzzle %s\nsolve\n", UNSAT);
    check("unsat script", run_text(script, &result, &error));
    check_string("unsat script output", "no solution.\n", buffer_text(&result.output));
    check("unsat script no last", !result.has_last_solution);
    check_u64("unsat script nodes", 9, result.nodes_visited);
    sd_result_free(&result);

    snprintf(script, sizeof script, "puzzle %s\ncount\ncount 1\ncount 3\n", MULTI2);
    check("count script", run_text(script, &result, &error));
    check_string("count script output", "2 (exact)\n1 (capped)\n2 (exact)\n",
                 buffer_text(&result.output));
    check_size("count script counts", 3, result.counts);
    check_u64("count script found", 5, result.solutions_found);
    sd_result_free(&result);

    check("count default script", run_text("count\n", &result, &error));
    check_string("count default output", "1000 (capped)\n", buffer_text(&result.output));
    check_u64("count default found", 1000, result.solutions_found);
    sd_result_free(&result);

    check("dump script", run_text("set 0 0 5\nset 4 7 9\ndump\n", &result, &error));
    check("dump givens 2", strstr(buffer_text(&result.output), "givens: 2\n") != NULL);
    check("dump empty 79", strstr(buffer_text(&result.output), "empty: 79\n") != NULL);
    check("dump row 0", strstr(buffer_text(&result.output),
                               "| 5 . . | . . . | . . . |\n") != NULL);
    check("dump row 4", strstr(buffer_text(&result.output),
                               "| . . . | . . . | . 9 . |\n") != NULL);
    check_size("dump operations", 3, result.operations);
    sd_result_free(&result);

    snprintf(script, sizeof script, "puzzle %s\nsolve\nclear\n", EASY);
    check("clear script", run_text(script, &result, &error));
    check_size("clear operations", 3, result.operations);
    check("clear resets last", !result.has_last_solution);
    check_int("clear given count", 0, result.given_count);
    check_u64("clear keeps nodes", 37652, result.nodes_visited);
    sd_result_free(&result);

    check_run_error("duplicate runtime error", "set 1 2 5\nset 1 2 6\nsolve\n",
                    "<test>: line 2, column 1: a given is already set at (1, 2).");
    check_run_error("conflict runtime error", "set 0 0 5\n  set 0 8 5\n",
                    "<test>: line 2, column 3: given at (0, 8) conflicts with given at (0, 0).");
    check_run_error("unset runtime error", "set 0 0 5\nunset 0 1\n",
                    "<test>: line 2, column 1: no given at (0, 1).");

    char bad_puzzle[200];
    digits_of(EASY, (unsigned char *)bad_puzzle);
    bad_puzzle[8] = 5;
    char conflict_script[512];
    snprintf(conflict_script, sizeof conflict_script, "puzzle ");
    int len = (int)strlen(conflict_script);
    for (int i = 0; i < SD_CELL_COUNT; i++) {
        conflict_script[len++] = (char)('0' + bad_puzzle[i]);
    }
    conflict_script[len] = '\0';
    check_run_error("puzzle conflict runtime error", conflict_script,
                    "<test>: line 1, column 1: given at (0, 8) conflicts with given at (0, 0).");

    /* A failed run leaves no partial output behind. */
    snprintf(script, sizeof script, "puzzle %s\nsolve\nunset 0 2\n", EASY);
    check_run_error("failed run error", script,
                    "<test>: line 3, column 1: no given at (0, 2).");

    sd_buffer_free(&error);
}

static void report_tests(void)
{
    sd_result result;
    sd_buffer error;
    sd_buffer out;
    sd_buffer_init(&error);
    sd_buffer_init(&out);

    char script[512];
    snprintf(script, sizeof script, "puzzle %s\nsolve\ncount 1\n", EASY);
    check("report prep", run_text(script, &result, &error));
    check("stats ok", sd_render_stats(&result, &out));
    check("stats operations", strstr(buffer_text(&out), "operations            3\n") != NULL);
    check("stats solves", strstr(buffer_text(&out), "solves                1\n") != NULL);
    check("stats counts", strstr(buffer_text(&out), "counts                1\n") != NULL);
    check("stats nodes", strstr(buffer_text(&out), "nodesVisited          75304\n") != NULL);
    check("stats placements", strstr(buffer_text(&out), "placements            8416\n") != NULL);
    check("stats backtracks", strstr(buffer_text(&out), "backtracks            8314\n") != NULL);
    check("stats checks",
          strstr(buffer_text(&out), "constraintChecks      109576\n") != NULL);
    check("stats found", strstr(buffer_text(&out), "solutionsFound        2\n") != NULL);
    check("stats given", strstr(buffer_text(&out), "givenCount            30\n") != NULL);
    check("stats empty", strstr(buffer_text(&out), "emptyCells            51\n") != NULL);
    char last_line[128];
    snprintf(last_line, sizeof last_line, "lastSolution          %s\n", SOLVED);
    check("stats last", strstr(buffer_text(&out), last_line) != NULL);

    buffer_reset(&out);
    check("json ok", sd_render_json(&result, &out));
    check("json start", strncmp(buffer_text(&out), "{\n  \"operations\": 3,\n", 19) == 0);
    check("json nodes", strstr(buffer_text(&out), "  \"nodesVisited\": 75304,\n") != NULL);
    check("json given", strstr(buffer_text(&out), "  \"givenCount\": 30,\n") != NULL);
    check("json empty", strstr(buffer_text(&out), "  \"emptyCells\": 51,\n") != NULL);
    snprintf(last_line, sizeof last_line, "  \"lastSolution\": \"%s\"\n}\n", SOLVED);
    check("json last", strstr(buffer_text(&out), last_line) != NULL);
    sd_result_free(&result);

    check("report null prep", run_text("set 0 0 5\ndump\n", &result, &error));
    buffer_reset(&out);
    check("stats null ok", sd_render_stats(&result, &out));
    check("stats null last", strstr(buffer_text(&out), "lastSolution          -\n") != NULL);
    buffer_reset(&out);
    check("json null ok", sd_render_json(&result, &out));
    check("json null last", strstr(buffer_text(&out), "  \"lastSolution\": null\n}\n") != NULL);
    sd_result_free(&result);

    sd_buffer_free(&out);
    sd_buffer_free(&error);
}

int main(void)
{
    source_tests();
    parser_tests();
    solver_tests();
    solve_count_tests();
    reference_parity_tests();
    engine_tests();
    report_tests();

    if (checks_failed > 0) {
        fprintf(stderr, "%d of %d checks failed.\n", checks_failed, checks_run);
        return 1;
    }
    printf("%d checks passed.\n", checks_run);
    return 0;
}
