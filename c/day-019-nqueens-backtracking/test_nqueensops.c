/*
 * Day 19 — tests for strict UTF-8 decoding, line splitting, parsing, the
 * N-Queens solver (iterative explicit-stack backtracking, boolean constraint
 * arrays, fixed queens, deterministic counters), the engine and the two
 * reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "nqueensops.h"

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

static void check_message(const char *name, const char *expected, const nq_buffer *error)
{
    check_bytes(name, expected, strlen(expected), error->data == NULL ? "" : error->data,
                error->length);
}

static const char *buffer_text(const nq_buffer *buffer)
{
    return buffer->data == NULL ? "" : buffer->data;
}

static void buffer_reset(nq_buffer *buffer)
{
    buffer->length = 0;
    if (buffer->data != NULL) {
        buffer->data[0] = '\0';
    }
}

/* Runs a script through decode, parse and execute. */
static bool run_bytes(const char *data, size_t length, nq_result *result, nq_buffer *error)
{
    nq_source source;
    if (!nq_source_from_bytes((const unsigned char *)data, length, "<test>", &source, error)) {
        return false;
    }
    nq_program program;
    if (!nq_parse_source(&source, &program, error)) {
        nq_source_free(&source);
        return false;
    }
    bool ok = nq_execute(&source, &program, result, error);
    nq_program_free(&program);
    nq_source_free(&source);
    return ok;
}

static bool run_text(const char *text, nq_result *result, nq_buffer *error)
{
    return run_bytes(text, strlen(text), result, error);
}

/* Parses one line through the full parser; returns false when it errors. */
static bool parse_one(const char *text, nq_op *op, bool *has_op, nq_buffer *error)
{
    nq_source source;
    if (!nq_source_from_bytes((const unsigned char *)text, strlen(text), "<test>", &source,
                              error)) {
        return false;
    }
    nq_program program;
    bool ok = nq_parse_source(&source, &program, error);
    if (ok) {
        *has_op = program.count > 0;
        if (program.count > 0) {
            *op = program.ops[0];
        }
    }
    nq_program_free(&program);
    nq_source_free(&source);
    return ok;
}

static void check_parse_error(const char *name, const char *text, const char *expected)
{
    nq_buffer error;
    nq_buffer_init(&error);
    nq_op op;
    bool has_op = false;
    bool ok = parse_one(text, &op, &has_op, &error);
    check(name, !ok);
    /* parse errors carry no trailing newline; expectations are written with one for readability */
    size_t length = strlen(expected);
    if (length > 0 && expected[length - 1] == '\n') {
        length--;
    }
    check_bytes(name, expected, length, error.data == NULL ? "" : error.data, error.length);
    nq_buffer_free(&error);
}

/* -- helpers --------------------------------------------------------------- */

static bool solution_valid(const int *solution, int size, const int *fixed)
{
    bool seen[NQ_MAX_SIZE] = {false};
    for (int row = 0; row < size; row++) {
        int column = solution[row];
        if (column < 0 || column >= size || seen[column]) {
            return false;
        }
        seen[column] = true;
        for (int other = 0; other < row; other++) {
            int difference = solution[other] - column;
            if (difference < 0) {
                difference = -difference;
            }
            if (difference == row - other) {
                return false;
            }
        }
        if (fixed != NULL && fixed[row] >= 0 && fixed[row] != column) {
            return false;
        }
    }
    return true;
}

/* Parses a "[a, b, c]" line into integers; returns the count or -1. */
static int parse_solution_line(const char *line, size_t length, int *out, int capacity)
{
    if (length < 2 || line[0] != '[' || line[length - 1] != ']') {
        return -1;
    }
    int count = 0;
    size_t index = 1;
    size_t end = length - 1;
    while (index < end) {
        int value = 0;
        bool any = false;
        while (index < end && line[index] != ',') {
            if (line[index] < '0' || line[index] > '9') {
                return -1;
            }
            value = value * 10 + (line[index] - '0');
            any = true;
            index++;
        }
        if (!any || out == NULL || count >= capacity) {
            return -1;
        }
        out[count++] = value;
        if (index < end && line[index] == ',') {
            index++;
            if (index < end && line[index] == ' ') {
                index++;
            }
        }
    }
    return count;
}

/* Independent recursive reference with the same counter rules. */
typedef struct {
    int size;
    int fixed[NQ_MAX_SIZE];
    bool has_limit;
    int limit;
    uint64_t nodes;
    uint64_t placements;
    uint64_t backtracks;
    uint64_t checks;
    uint64_t found;
} reference_state;

static bool reference_walk(reference_state *state, int row, bool *col_used, bool *diag_sum,
                           bool *diag_diff)
{
    int size = state->size;
    int candidate_count = state->fixed[row] >= 0 ? 1 : size;
    for (int candidate = 0; candidate < candidate_count; candidate++) {
        if (state->has_limit && (int)state->found >= state->limit) {
            return true;
        }
        int col = state->fixed[row] >= 0 ? state->fixed[row] : candidate;
        state->nodes++;
        state->checks++;
        if (col_used[col]) {
            continue;
        }
        state->checks++;
        if (diag_sum[row + col]) {
            continue;
        }
        state->checks++;
        if (diag_diff[row - col + size - 1]) {
            continue;
        }
        col_used[col] = true;
        diag_sum[row + col] = true;
        diag_diff[row - col + size - 1] = true;
        state->placements++;
        if (row == size - 1) {
            state->found++;
            if (state->has_limit && (int)state->found >= state->limit) {
                return true;
            }
        } else if (reference_walk(state, row + 1, col_used, diag_sum, diag_diff)) {
            return true;
        }
        col_used[col] = false;
        diag_sum[row + col] = false;
        diag_diff[row - col + size - 1] = false;
    }
    if (row > 0) {
        state->backtracks++;
    }
    return false;
}

static void reference_run(reference_state *state, int size, bool has_limit, int limit)
{
    bool col_used[NQ_MAX_SIZE] = {false};
    bool diag_sum[2 * NQ_MAX_SIZE - 1] = {false};
    bool diag_diff[2 * NQ_MAX_SIZE - 1] = {false};
    state->size = size;
    state->has_limit = has_limit;
    state->limit = limit;
    state->nodes = 0;
    state->placements = 0;
    state->backtracks = 0;
    state->checks = 0;
    state->found = 0;
    (void)reference_walk(state, 0, col_used, diag_sum, diag_diff);
}

/* -- source and decoding --------------------------------------------------- */

static void source_tests(void)
{
    nq_source source;
    nq_buffer error;
    nq_buffer_init(&error);

    check("source plain", nq_source_from_bytes((const unsigned char *)"size 4\nsolve\n", 13,
                                               "t", &source, &error));
    check_size("source plain lines", 2, source.line_count);
    check("source plain name", strcmp(source.name, "t") == 0);
    nq_source_free(&source);

    const unsigned char bom[] = {0xEF, 0xBB, 0xBF, 's', 'o', 'l', 'v', 'e', '\n'};
    check("source bom", nq_source_from_bytes(bom, sizeof bom, "t", &source, &error));
    check_string("source bom text", "solve\n", source.text);
    nq_source_free(&source);

    const unsigned char double_bom[] = {0xEF, 0xBB, 0xBF, 0xEF, 0xBB, 0xBF, 's'};
    check("source double bom", nq_source_from_bytes(double_bom, sizeof double_bom, "t",
                                                    &source, &error));
    check_string("source double bom text", "\xEF\xBB\xBF" "s", source.text);
    check_size("source double bom bytes", 4, source.text_len);
    nq_source_free(&source);

    const unsigned char bad[] = {'s', 'o', 'l', 'v', 'e', '\n', 0xFF};
    check("source invalid utf8 fails", !nq_source_from_bytes(bad, sizeof bad, "script.nq",
                                                             &source, &error));
    check_message("source invalid utf8 msg",
                  "'script.nq' is not valid UTF-8 (byte offset 6).", &error);

    const unsigned char overlong[] = {0xC0, 0xAF};
    check("source overlong fails", !nq_source_from_bytes(overlong, sizeof overlong, "n",
                                                         &source, &error));
    check_message("source overlong msg", "'n' is not valid UTF-8 (byte offset 0).", &error);

    const unsigned char surrogate[] = {'a', 0xED, 0xA0, 0x80};
    check("source surrogate fails", !nq_source_from_bytes(surrogate, sizeof surrogate, "n",
                                                          &source, &error));
    check_message("source surrogate msg", "'n' is not valid UTF-8 (byte offset 1).", &error);

    const unsigned char too_high[] = {'a', 'b', 0xF4, 0x90, 0x80, 0x80};
    check("source too high fails", !nq_source_from_bytes(too_high, sizeof too_high, "n",
                                                         &source, &error));
    check_message("source too high msg", "'n' is not valid UTF-8 (byte offset 2).", &error);

    check("source empty", nq_source_from_bytes((const unsigned char *)"", 0, "t", &source,
                                               &error));
    check_size("source empty lines", 0, source.line_count);
    nq_source_free(&source);

    check("source crlf/bare cr", nq_source_from_bytes((const unsigned char *)"a\nb\r\nc\rd",
                                                      strlen("a\nb\r\nc\rd"), "t", &source, &error));
    check_size("source crlf lines", 4, source.line_count);
    check_bytes("source line 0", "a", 1, source.lines[0].ptr, source.lines[0].len);
    check_bytes("source line 1", "b", 1, source.lines[1].ptr, source.lines[1].len);
    check_bytes("source line 2", "c", 1, source.lines[2].ptr, source.lines[2].len);
    check_bytes("source line 3", "d", 1, source.lines[3].ptr, source.lines[3].len);
    nq_source_free(&source);

    check("source trailing terminator", nq_source_from_bytes((const unsigned char *)"a\n", 2,
                                                             "t", &source, &error));
    check_size("source trailing terminator lines", 1, source.line_count);
    nq_source_free(&source);

    check("source two newlines", nq_source_from_bytes((const unsigned char *)"\n\n", 2, "t",
                                                      &source, &error));
    check_size("source two newlines lines", 2, source.line_count);
    nq_source_free(&source);

    check("source cr crlf", nq_source_from_bytes((const unsigned char *)"a\r\r\n", 4, "t",
                                                 &source, &error));
    check_size("source cr crlf lines", 2, source.line_count);
    check_bytes("source cr crlf second empty", "", 0, source.lines[1].ptr, source.lines[1].len);
    nq_source_free(&source);

    /* Code point helpers. */
    check_size("count code points ascii", 3, nq_count_code_points("abc", 3));
    check_size("count code points mixed", 3, nq_count_code_points("\xEA\xB0\x80\xF0\x9F\x91\x8Bx", 8));
    uint32_t code_point = 0;
    check_size("decode utf8 hangul width", 3,
               nq_decode_utf8("\xEA\xB0\x80", 3, 0, &code_point));
    check_size("decode utf8 hangul value", 0xAC00, code_point);

    nq_buffer_free(&error);
}

/* -- parser ---------------------------------------------------------------- */

static void parser_tests(void)
{
    nq_buffer error;
    nq_buffer_init(&error);
    nq_op op;
    bool has_op = false;

    check("parse blank", parse_one("", &op, &has_op, &error) && !has_op);
    check("parse spaces", parse_one("   \t ", &op, &has_op, &error) && !has_op);
    check("parse comment", parse_one("# comment", &op, &has_op, &error) && !has_op);
    check("parse indented comment", parse_one("  \t# indented", &op, &has_op, &error) && !has_op);

    check("parse solve", parse_one("solve", &op, &has_op, &error) && has_op);
    check("parse solve kind", op.kind == NQ_SOLVE);
    check_size("parse solve line", 1, op.line);
    check_size("parse solve column", 1, op.column);
    check("parse count", parse_one("count", &op, &has_op, &error) && op.kind == NQ_COUNT);
    check("parse dump", parse_one("dump", &op, &has_op, &error) && op.kind == NQ_DUMP);
    check("parse clear", parse_one("clear", &op, &has_op, &error) && op.kind == NQ_CLEAR);
    check("parse indented solve", parse_one("  solve  \t", &op, &has_op, &error)
                                  && op.column == 3 && op.kind == NQ_SOLVE);
    check("parse size 5", parse_one("size 5", &op, &has_op, &error) && op.kind == NQ_SIZE
                          && op.number == 5);
    check("parse size 016", parse_one("size 016", &op, &has_op, &error) && op.number == 16);
    check("parse place", parse_one("place 3 7", &op, &has_op, &error) && op.kind == NQ_PLACE
                         && op.row == 3 && op.col == 7);
    check("parse remove", parse_one("remove 0 15", &op, &has_op, &error) && op.kind == NQ_REMOVE
                          && op.row == 0 && op.col == 15);
    check("parse list default", parse_one("list", &op, &has_op, &error) && op.kind == NQ_LIST
                                && op.number == 10);
    check("parse list 1", parse_one("list 1", &op, &has_op, &error) && op.number == 1);
    check("parse list 1000", parse_one("list 1000", &op, &has_op, &error) && op.number == 1000);
    check("parse tabs", parse_one("\tplace\t 2 \t 3 ", &op, &has_op, &error) && op.column == 2
                        && op.row == 2 && op.col == 3);

    check_parse_error("parse hash after command", "solve # comment\n",
                      "<test>: line 1, column 7: unexpected argument '#'.\n");
    check_parse_error("parse unknown ascii", "  bogus\n",
                      "<test>: line 1, column 3: unknown command 'bogus'.\n");
    check_parse_error("parse unknown accented", "  solv\xC3\xA9\n",
                      "<test>: line 1, column 3: unknown command 'solv\xC3\xA9'.\n");
    check_parse_error("parse unknown hangul", "\xEA\xB0\x80 solve\n",
                      "<test>: line 1, column 1: unknown command '\xEA\xB0\x80'.\n");
    check_parse_error("parse size missing", "size\n",
                      "<test>: line 1, column 5: size requires an argument.\n");
    check_parse_error("parse place missing two", "place 1\n",
                      "<test>: line 1, column 6: place requires 2 arguments.\n");
    check_parse_error("parse remove missing", "remove   \n",
                      "<test>: line 1, column 7: remove requires 2 arguments.\n");
    check_parse_error("parse solve extra", "solve now\n",
                      "<test>: line 1, column 7: unexpected argument 'now'.\n");
    check_parse_error("parse place extra", "place 1 2 3\n",
                      "<test>: line 1, column 11: unexpected argument '3'.\n");
    check_parse_error("parse list extra", "list 5 6\n",
                      "<test>: line 1, column 8: unexpected argument '6'.\n");

    check_parse_error("parse size letter", "  size x\n",
                      "<test>: line 1, column 8: invalid size 'x': expected a non-negative integer.\n");
    check_parse_error("parse size negative", "  size -1\n",
                      "<test>: line 1, column 8: invalid size '-1': expected a non-negative integer.\n");
    check_parse_error("parse size decimal", "  size 1.5\n",
                      "<test>: line 1, column 8: invalid size '1.5': expected a non-negative integer.\n");
    check_parse_error("parse size plus", "  size +3\n",
                      "<test>: line 1, column 8: invalid size '+3': expected a non-negative integer.\n");
    check_parse_error("parse size 17", "  size 17\n",
                      "<test>: line 1, column 8: invalid size '17': exceeds 16.\n");
    check_parse_error("parse size huge", "  size 99999999999999999999\n",
                      "<test>: line 1, column 8: invalid size '99999999999999999999': exceeds 16.\n");
    check_parse_error("parse size 0", "  size 0\n",
                      "<test>: line 1, column 8: invalid size '0': must be at least 1.\n");
    check_parse_error("parse size 000", "  size 000\n",
                      "<test>: line 1, column 8: invalid size '000': must be at least 1.\n");

    check_parse_error("parse row 16", "place 16 0\n",
                      "<test>: line 1, column 7: invalid row '16': exceeds 15.\n");
    check_parse_error("parse column x", "place 0 x\n",
                      "<test>: line 1, column 9: invalid column 'x': expected a non-negative integer.\n");
    check_parse_error("parse row negative", "remove -1 0\n",
                      "<test>: line 1, column 8: invalid row '-1': expected a non-negative integer.\n");
    check_parse_error("parse column 99", "remove 0 99\n",
                      "<test>: line 1, column 10: invalid column '99': exceeds 15.\n");
    check_parse_error("parse column unicode", "\tplace\t0\t\xEA\xB0\x80\xEB\x82\x98\n",
                      "<test>: line 1, column 10: invalid column '\xEA\xB0\x80\xEB\x82\x98': "
                      "expected a non-negative integer.\n");

    check_parse_error("parse limit 0", "list 0\n",
                      "<test>: line 1, column 6: invalid limit '0': must be at least 1.\n");
    check_parse_error("parse limit 1001", "list 1001\n",
                      "<test>: line 1, column 6: invalid limit '1001': exceeds 1000.\n");
    check_parse_error("parse limit x", "list x\n",
                      "<test>: line 1, column 6: invalid limit 'x': expected a non-negative integer.\n");
    check_parse_error("parse limit negative", "list -5\n",
                      "<test>: line 1, column 6: invalid limit '-5': expected a non-negative integer.\n");

    /* Whole script: first error stops, line numbers are 1-based. */
    nq_source source;
    nq_program program;
    const char *multi = "# hi\nsize 4\n\nplace 0 1\nsolve\nlist\ncount\ndump\nclear\n";
    check("parse script ok", nq_source_from_bytes((const unsigned char *)multi, strlen(multi),
                                                  "s.nq", &source, &error));
    check("parse script program", nq_parse_source(&source, &program, &error));
    check_size("parse script count", 7, program.count);
    check("parse script size kind", program.ops[0].kind == NQ_SIZE && program.ops[0].line == 2);
    check_size("parse script list default", 10, (size_t)program.ops[3].number);
    nq_program_free(&program);
    nq_source_free(&source);

    const char *bad_second = "size 4\nbogus\nsize 99\n";
    check("parse bad script source", nq_source_from_bytes((const unsigned char *)bad_second,
                                                          strlen(bad_second), "s.nq", &source,
                                                          &error));
    check("parse bad script fails", !nq_parse_source(&source, &program, &error));
    check_message("parse bad script message",
                  "s.nq: line 2, column 1: unknown command 'bogus'.", &error);
    nq_program_free(&program);
    nq_source_free(&source);

    check("parse empty source", nq_source_from_bytes((const unsigned char *)"", 0, "s.nq",
                                                     &source, &error)
                                && nq_parse_source(&source, &program, &error));
    check_size("parse empty source count", 0, program.count);
    nq_program_free(&program);
    nq_source_free(&source);

    nq_buffer_free(&error);
}

/* -- solver ---------------------------------------------------------------- */

static const int OEIS_A000170[] = {0, 1, 0, 0, 2, 10, 4, 40, 92, 352, 724, 2680, 14200};

static void solver_tests(void)
{
    nq_buffer out;
    nq_buffer message;
    nq_buffer_init(&out);
    nq_buffer_init(&message);

    nq_solver solver;
    nq_solver_init(&solver);
    check_int("default size", 8, solver.size);
    check("default last solution absent", !solver.has_last_solution);
    check_int("default counter solves", 0, (int)solver.solves);

    /* solve 4 */
    nq_solver_set_size(&solver, 4);
    buffer_reset(&out);
    check("solve 4 ok", nq_solver_solve(&solver, &out, &message));
    check_string("solve 4 output", "[1, 3, 0, 2]\n. Q . .\n. . . Q\nQ . . .\n. . Q .\n",
                 buffer_text(&out));
    check("solve 4 last solution set", solver.has_last_solution);
    check_int("solve 4 last row 0", 1, solver.last_solution[0]);
    check_int("solve 4 last row 3", 2, solver.last_solution[3]);
    check_size("solve 4 solves", 1, solver.solves);
    check_u64("solve 4 solutionsFound", 1, solver.solutions_found);
    check_u64("solve 4 nodes", 26, solver.nodes_visited);
    check_u64("solve 4 placements", 8, solver.placements);
    check_u64("solve 4 backtracks", 4, solver.backtracks);
    check_u64("solve 4 checks", 53, solver.constraint_checks);

    /* solve 1 */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 1);
    buffer_reset(&out);
    check("solve 1 ok", nq_solver_solve(&solver, &out, &message));
    check_string("solve 1 output", "[0]\nQ\n", buffer_text(&out));
    check_u64("solve 1 nodes", 1, solver.nodes_visited);
    check_u64("solve 1 placements", 1, solver.placements);
    check_u64("solve 1 backtracks", 0, solver.backtracks);
    check_u64("solve 1 checks", 3, solver.constraint_checks);

    /* unsolvable sizes 2 and 3 */
    for (int size = 2; size <= 3; size++) {
        nq_solver_init(&solver);
        nq_solver_set_size(&solver, size);
        buffer_reset(&out);
        check("solve unsolvable ok", nq_solver_solve(&solver, &out, &message));
        check_string("solve unsolvable output", "no solution.\n", buffer_text(&out));
        check("solve unsolvable clears last solution", !solver.has_last_solution);
        check_size("solve unsolvable solves", 1, solver.solves);
        check_u64("solve unsolvable solutionsFound", 0, solver.solutions_found);
        check("solve unsolvable twice", nq_solver_solve(&solver, &out, &message)
                                        && strcmp(buffer_text(&out), "no solution.\nno solution.\n")
                                           == 0);
    }

    /* count 2 counters */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 2);
    buffer_reset(&out);
    check("count 2 ok", nq_solver_count(&solver, &out, &message));
    check_string("count 2 output", "0\n", buffer_text(&out));
    check_u64("count 2 nodes", 6, solver.nodes_visited);
    check_u64("count 2 placements", 2, solver.placements);
    check_u64("count 2 backtracks", 2, solver.backtracks);
    check_u64("count 2 checks", 13, solver.constraint_checks);

    /* count 4 counters */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 4);
    buffer_reset(&out);
    check("count 4 ok", nq_solver_count(&solver, &out, &message));
    check_string("count 4 output", "2\n", buffer_text(&out));
    check_u64("count 4 nodes", 60, solver.nodes_visited);
    check_u64("count 4 placements", 16, solver.placements);
    check_u64("count 4 backtracks", 14, solver.backtracks);
    check_u64("count 4 checks", 115, solver.constraint_checks);
    check_size("count 4 counts", 1, solver.counts);
    check_u64("count 4 solutionsFound", 2, solver.solutions_found);

    /* OEIS counts 1..12 */
    static const char *const oeis_text[] = {"0", "1\n", "0\n", "0\n", "2\n", "10\n", "4\n",
                                            "40\n", "92\n", "352\n", "724\n", "2680\n",
                                            "14200\n"};
    for (int size = 1; size <= 12; size++) {
        nq_solver_init(&solver);
        nq_solver_set_size(&solver, size);
        buffer_reset(&out);
        char name[64];
        snprintf(name, sizeof name, "count %d ok", size);
        check(name, nq_solver_count(&solver, &out, &message));
        snprintf(name, sizeof name, "count %d output", size);
        check_string(name, oeis_text[size], buffer_text(&out));
        snprintf(name, sizeof name, "count %d solutionsFound", size);
        check_u64(name, (uint64_t)OEIS_A000170[size], solver.solutions_found);
    }
    /* The output text keeps its trailing newline. */
    check_string("count has newline", "14200\n", buffer_text(&out));

    /* list all 4 */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 4);
    buffer_reset(&out);
    check("list 4 ok", nq_solver_list(&solver, 10, &out, &message));
    check_string("list 4 output", "[1, 3, 0, 2]\n[2, 0, 3, 1]\n", buffer_text(&out));
    check_size("list 4 lists", 1, solver.lists);
    check_u64("list 4 solutionsFound", 2, solver.solutions_found);
    check("list 4 leaves last solution absent", !solver.has_last_solution);

    /* list on unsolvable size gives empty output */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 3);
    buffer_reset(&out);
    check("list 3 ok", nq_solver_list(&solver, 10, &out, &message));
    check_string("list 3 empty", "", buffer_text(&out));
    check_size("list 3 lists", 1, solver.lists);
    check_u64("list 3 solutionsFound", 0, solver.solutions_found);

    /* list limit stops the search early */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 8);
    buffer_reset(&out);
    check("list 8 limit 5 ok", nq_solver_list(&solver, 5, &out, &message));
    check_u64("list 8 limit 5 found", 5, solver.solutions_found);
    check("list 8 limit 5 first line",
          strncmp(buffer_text(&out), "[0, 4, 7, 5, 2, 6, 1, 3]\n", 23) == 0);
    uint64_t early_nodes = solver.nodes_visited;
    check("list 8 count after", nq_solver_count(&solver, &out, &message));
    check("count explores more than list 5",
          solver.nodes_visited - early_nodes > early_nodes);

    /* count limit 14 */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 14);
    buffer_reset(&out);
    check("count 14 refused", !nq_solver_count(&solver, &out, &message));
    check_string("count 14 message", "board size 14 exceeds the count limit of 13.",
                 buffer_text(&message));
    check_size("count 14 counts not moved", 0, solver.counts);
    check_u64("count 14 nodes not moved", 0, solver.nodes_visited);

    /* count 13 allowed */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 13);
    buffer_reset(&out);
    check("count 13 ok", nq_solver_count(&solver, &out, &message));
    check_string("count 13 output", "73712\n", buffer_text(&out));

    /* solve and list 16 */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 16);
    buffer_reset(&out);
    check("solve 16 ok", nq_solver_solve(&solver, &out, &message));
    check("solve 16 last solution valid",
          solver.has_last_solution && solution_valid(solver.last_solution, 16, NULL));
    size_t line_end = 0;
    while (line_end < out.length && out.data[line_end] != '\n') {
        line_end++;
    }
    int solution16[NQ_MAX_SIZE];
    check_int("solve 16 parse first line", 16,
              parse_solution_line(out.data, line_end, solution16, NQ_MAX_SIZE));
    check("solve 16 parsed valid", solution_valid(solution16, 16, NULL));
    nq_buffer solved16;
    nq_buffer_init(&solved16);
    check("solve 16 keep first line", nq_buffer_append_n(&solved16, out.data, line_end));
    buffer_reset(&out);
    check("list 16 limit 3 ok", nq_solver_list(&solver, 3, &out, &message));
    {
        size_t newlines = 0;
        for (size_t index = 0; index < out.length; index++) {
            if (out.data[index] == '\n') {
                newlines++;
            }
        }
        check_size("list 16 line count", 3, newlines);
    }
    check("list 16 first equals solve",
          out.length > line_end && out.data[line_end] == '\n'
              && memcmp(out.data, solved16.data, line_end) == 0);
    nq_buffer_free(&solved16);

    /* clear resets the board but keeps counters */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 4);
    buffer_reset(&out);
    check("clear prep place", nq_solver_place(&solver, 0, 1, &message));
    check("clear prep solve", nq_solver_solve(&solver, &out, &message));
    check("clear prep count", nq_solver_count(&solver, &out, &message));
    size_t solves_before = solver.solves;
    uint64_t nodes_before = solver.nodes_visited;
    uint64_t found_before = solver.solutions_found;
    nq_solver_clear(&solver);
    check_int("clear size", 8, solver.size);
    check("clear last solution", !solver.has_last_solution);
    check_size("clear keeps solves", solves_before, solver.solves);
    check_u64("clear keeps nodes", nodes_before, solver.nodes_visited);
    check_u64("clear keeps found", found_before, solver.solutions_found);

    nq_buffer_free(&out);
    nq_buffer_free(&message);
}

static void validity_tests(void)
{
    nq_buffer out;
    nq_buffer message;
    nq_buffer_init(&out);
    nq_buffer_init(&message);

    /* all listed solutions valid, unique and sorted */
    for (int size = 1; size <= 8; size++) {
        nq_solver solver;
        nq_solver_init(&solver);
        nq_solver_set_size(&solver, size);
        buffer_reset(&out);
        check("valid list ok", nq_solver_list(&solver, 1000, &out, &message));
        int lines = 0;
        int previous[NQ_MAX_SIZE];
        bool sorted = true;
        bool valid = true;
        int solutions[1000][NQ_MAX_SIZE];
        int solution_count = 0;
        size_t start = 0;
        for (size_t index = 0; index <= out.length; index++) {
            if (index == out.length || out.data[index] == '\n') {
                if (index > start) {
                    int parsed[NQ_MAX_SIZE];
                    int count = parse_solution_line(out.data + start, index - start, parsed,
                                                    NQ_MAX_SIZE);
                    if (count != size || !solution_valid(parsed, size, NULL)) {
                        valid = false;
                        break;
                    }
                    if (lines > 0) {
                        for (int k = 0; k < size; k++) {
                            if (parsed[k] != previous[k]) {
                                if (parsed[k] < previous[k]) {
                                    sorted = false;
                                }
                                break;
                            }
                        }
                    }
                    for (int k = 0; k < size; k++) {
                        previous[k] = parsed[k];
                    }
                    if (solution_count < 1000) {
                        for (int k = 0; k < size; k++) {
                            solutions[solution_count][k] = parsed[k];
                        }
                        solution_count++;
                    }
                    lines++;
                }
                start = index + 1;
            }
        }
        check("valid solutions", valid && sorted);
        check_int("valid solution count", OEIS_A000170[size], lines);
        /* uniqueness */
        bool unique = true;
        for (int a = 0; a < solution_count && unique; a++) {
            for (int b = a + 1; b < solution_count; b++) {
                if (memcmp(solutions[a], solutions[b], (size_t)size * sizeof(int)) == 0) {
                    unique = false;
                    break;
                }
            }
        }
        check("valid solutions unique", unique);
    }

    /* first solution equals list[0] for solvable sizes */
    for (int size = 1; size <= 8; size++) {
        if (size == 2 || size == 3) {
            continue;
        }
        nq_solver solver;
        nq_solver_init(&solver);
        nq_solver_set_size(&solver, size);
        nq_buffer solved;
        nq_buffer listed;
        nq_buffer_init(&solved);
        nq_buffer_init(&listed);
        check("first prep solve", nq_solver_solve(&solver, &solved, &message));
        check("first prep list", nq_solver_list(&solver, 1000, &listed, &message));
        size_t newline = 0;
        while (newline < solved.length && solved.data[newline] != '\n') {
            newline++;
        }
        check("first solution is list first",
              listed.length >= newline
                  && memcmp(solved.data, listed.data, newline) == 0);
        nq_buffer_free(&solved);
        nq_buffer_free(&listed);
    }

    nq_buffer_free(&out);
    nq_buffer_free(&message);
}

static void fixed_tests(void)
{
    nq_buffer out;
    nq_buffer message;
    nq_buffer_init(&out);
    nq_buffer_init(&message);

    nq_solver solver;
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 8);
    check("place 0 4", nq_solver_place(&solver, 0, 4, &message));
    check("place 2 1", nq_solver_place(&solver, 2, 1, &message));
    int fixed_count = 0;
    for (int row = 0; row < solver.size; row++) {
        if (solver.fixed[row] >= 0) {
            fixed_count++;
        }
    }
    check_int("fixed count", 2, fixed_count);
    buffer_reset(&out);
    check("fixed solve ok", nq_solver_solve(&solver, &out, &message));
    check("fixed solve solution", solver.has_last_solution
                                  && solution_valid(solver.last_solution, 8, solver.fixed));
    check("fixed solve first line",
          out.length > 23 && strncmp(buffer_text(&out), "[4, 6, 1, 3, 7, 0, 2, 5]\n", 23) == 0);
    check_int("fixed solve respects row 0", 4, solver.last_solution[0]);
    check_int("fixed solve respects row 2", 1, solver.last_solution[2]);

    /* duplicate, conflicts, bounds */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 4);
    check("place 1 2", nq_solver_place(&solver, 1, 2, &message));
    check("place duplicate fails", !nq_solver_place(&solver, 1, 2, &message));
    check_string("place duplicate msg", "a queen is already fixed at (1, 2).",
                 buffer_text(&message));
    static const int conflicts[6][2] = {{1, 0}, {0, 2}, {0, 1}, {3, 0}, {2, 1}, {0, 3}};
    for (int index = 0; index < 6; index++) {
        int row = conflicts[index][0];
        int column = conflicts[index][1];
        char name[64];
        char expected[128];
        snprintf(name, sizeof name, "place conflict %d,%d", row, column);
        snprintf(expected, sizeof expected,
                 "queen at (%d, %d) conflicts with fixed queen at (1, 2).", row, column);
        check(name, !nq_solver_place(&solver, row, column, &message));
        check_string(name, expected, buffer_text(&message));
    }
    check("place row 4 fails", !nq_solver_place(&solver, 4, 0, &message));
    check_string("place row 4 msg", "position (4, 0) is outside the 4 x 4 board.",
                 buffer_text(&message));
    check("place col 9 fails", !nq_solver_place(&solver, 0, 9, &message));
    check_string("place col 9 msg", "position (0, 9) is outside the 4 x 4 board.",
                 buffer_text(&message));

    /* conflict report picks the first fixed queen in row order */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 8);
    check("place 5 2", nq_solver_place(&solver, 5, 2, &message));
    check("place 1 7", nq_solver_place(&solver, 1, 7, &message));
    check("place 5 7 conflicts", !nq_solver_place(&solver, 5, 7, &message));
    check_string("first in row order msg",
                 "queen at (5, 7) conflicts with fixed queen at (1, 7).",
                 buffer_text(&message));

    /* remove */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 4);
    check("remove prep place", nq_solver_place(&solver, 0, 1, &message));
    check("remove ok", nq_solver_remove(&solver, 0, 1, &message));
    check_int("remove clears fixed", -1, solver.fixed[0]);
    check("remove missing fails", !nq_solver_remove(&solver, 0, 1, &message));
    check_string("remove missing msg", "no fixed queen at (0, 1).", buffer_text(&message));
    check("remove outside fails", !nq_solver_remove(&solver, 4, 0, &message));
    check_string("remove outside msg", "position (4, 0) is outside the 4 x 4 board.",
                 buffer_text(&message));

    /* size resets fixed queens and last solution */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 4);
    check("size reset place", nq_solver_place(&solver, 0, 1, &message));
    buffer_reset(&out);
    check("size reset solve", nq_solver_solve(&solver, &out, &message));
    nq_solver_set_size(&solver, 4);
    check_int("size reset fixed", -1, solver.fixed[0]);
    check("size reset last solution", !solver.has_last_solution);

    /* unsatisfiable fixed partial board */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 4);
    check("fixed 0 0 place", nq_solver_place(&solver, 0, 0, &message));
    buffer_reset(&out);
    check("fixed no solution solve", nq_solver_solve(&solver, &out, &message));
    check_string("fixed no solution output", "no solution.\n", buffer_text(&out));
    check("fixed no solution count", nq_solver_count(&solver, &out, &message));
    check_string("fixed no solution count output", "no solution.\n0\n", buffer_text(&out));

    /* fixed queen on unsolvable size 3: nodes 7 */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 3);
    check("3 place 0 0", nq_solver_place(&solver, 0, 0, &message));
    buffer_reset(&out);
    check("3 fixed solve", nq_solver_solve(&solver, &out, &message));
    check_string("3 fixed solve output", "no solution.\n", buffer_text(&out));
    check_u64("3 fixed nodes", 7, solver.nodes_visited);
    check_u64("3 fixed placements", 2, solver.placements);
    check_u64("3 fixed backtracks", 2, solver.backtracks);
    check_u64("3 fixed checks", 14, solver.constraint_checks);

    /* fixed queens respected by list and count */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 6);
    check("6 place 0 1", nq_solver_place(&solver, 0, 1, &message));
    buffer_reset(&out);
    check("6 fixed list ok", nq_solver_list(&solver, 1000, &out, &message));
    check_string("6 fixed list output", "[1, 3, 5, 0, 2, 4]\n", buffer_text(&out));
    buffer_reset(&out);
    check("6 fixed count ok", nq_solver_count(&solver, &out, &message));
    check_string("6 fixed count output", "1\n", buffer_text(&out));

    /* fixed all rows */
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 4);
    static const int all_rows[4] = {2, 0, 3, 1};
    for (int row = 0; row < 4; row++) {
        check("place all rows", nq_solver_place(&solver, row, all_rows[row], &message));
    }
    buffer_reset(&out);
    check("all rows solve", nq_solver_solve(&solver, &out, &message));
    check_string("all rows output",
                 "[2, 0, 3, 1]\n. . Q .\nQ . . .\n. . . Q\n. Q . .\n", buffer_text(&out));
    buffer_reset(&out);
    check("all rows count", nq_solver_count(&solver, &out, &message));
    check_string("all rows count output", "1\n", buffer_text(&out));

    /* dump read-only */
    nq_solver_init(&solver);
    buffer_reset(&out);
    check("dump default ok", nq_solver_dump(&solver, &out));
    check("dump default starts", strncmp(buffer_text(&out),
                                         "size: 8\nfixed: []\nboard:\n", 25) == 0);
    nq_solver_set_size(&solver, 4);
    check("dump place 2 1", nq_solver_place(&solver, 2, 1, &message));
    check("dump place 0 0", nq_solver_place(&solver, 0, 0, &message));
    buffer_reset(&out);
    check("dump fixed ok", nq_solver_dump(&solver, &out));
    check_string("dump fixed output",
                 "size: 4\nfixed: [(0, 0), (2, 1)]\nboard:\nQ . . .\n. . . .\n. Q . .\n. . . .\n",
                 buffer_text(&out));
    check_size("dump keeps solves", 0, solver.solves);
    check_size("dump keeps counts", 0, solver.counts);
    check_size("dump keeps lists", 0, solver.lists);
    check_u64("dump keeps nodes", 0, solver.nodes_visited);

    nq_buffer_free(&out);
    nq_buffer_free(&message);
}

static void counter_tests(void)
{
    nq_solver solver;
    nq_solver_init(&solver);
    nq_solver_set_size(&solver, 8);
    nq_buffer out;
    nq_buffer message;
    nq_buffer_init(&out);
    nq_buffer_init(&message);
    check("count 8 ok", nq_solver_count(&solver, &out, &message));
    check_u64("count 8 nodes", 15720, solver.nodes_visited);
    check_u64("count 8 placements", 2056, solver.placements);
    check_u64("count 8 backtracks", 1964, solver.backtracks);
    check_u64("count 8 checks", 24648, solver.constraint_checks);
    check_u64("count 8 solutionsFound", 92, solver.solutions_found);
    check("count 8 backtracks < placements", solver.backtracks < solver.placements);
    check("count 8 checks < 3 * nodes", solver.constraint_checks < 3 * solver.nodes_visited);
    check("count 8 checks >= nodes", solver.constraint_checks >= solver.nodes_visited);

    /* deterministic repetition */
    uint64_t first[5];
    uint64_t second[5];
    for (int round = 0; round < 2; round++) {
        nq_solver_init(&solver);
        nq_solver_set_size(&solver, 6);
        buffer_reset(&out);
        check("det solve", nq_solver_solve(&solver, &out, &message));
        check("det count", nq_solver_count(&solver, &out, &message));
        check("det list", nq_solver_list(&solver, 7, &out, &message));
        uint64_t *target = round == 0 ? first : second;
        target[0] = solver.nodes_visited;
        target[1] = solver.placements;
        target[2] = solver.backtracks;
        target[3] = solver.constraint_checks;
        target[4] = solver.solutions_found;
    }
    check("counters repeat exactly", memcmp(first, second, sizeof first) == 0);

    nq_buffer_free(&out);
    nq_buffer_free(&message);
}

static void reference_tests(void)
{
    /* exhaustive agreement for N=1..8 across all modes */
    for (int size = 1; size <= 8; size++) {
        for (int mode = 0; mode < 4; mode++) {
            reference_state state;
            nq_solver solver;
            nq_solver_init(&solver);
            nq_solver_set_size(&solver, size);
            for (int row = 0; row < NQ_MAX_SIZE; row++) {
                state.fixed[row] = -1;
            }
            nq_buffer out;
            nq_buffer message;
            nq_buffer_init(&out);
            nq_buffer_init(&message);
            if (mode == 0) {
                reference_run(&state, size, false, 0);
                check("ref count ok", nq_solver_count(&solver, &out, &message));
            } else if (mode == 1) {
                reference_run(&state, size, true, 1);
                check("ref solve ok", nq_solver_solve(&solver, &out, &message));
            } else {
                int limit = mode == 2 ? 3 : 10;
                reference_run(&state, size, true, limit);
                check("ref list ok", nq_solver_list(&solver, limit, &out, &message));
            }
            bool same = state.nodes == solver.nodes_visited
                        && state.placements == solver.placements
                        && state.backtracks == solver.backtracks
                        && state.checks == solver.constraint_checks
                        && state.found == solver.solutions_found;
            char name[96];
            snprintf(name, sizeof name, "reference size %d mode %d", size, mode);
            check(name, same);
            nq_buffer_free(&out);
            nq_buffer_free(&message);
        }
    }

    /* deterministic pseudo-random fixed boards (64-bit LCG) */
    uint64_t rng = 1234567890123456789ULL;
    for (int trial = 0; trial < 60; trial++) {
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        int size = 1 + (int)((rng >> 33) % 7);
        int fixed[NQ_MAX_SIZE];
        bool used_col[NQ_MAX_SIZE] = {false};
        bool used_sum[2 * NQ_MAX_SIZE - 1] = {false};
        bool used_diff[2 * NQ_MAX_SIZE - 1] = {false};
        for (int row = 0; row < NQ_MAX_SIZE; row++) {
            fixed[row] = -1;
        }
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        int attempts = (int)((rng >> 33) % (uint64_t)(size + 1));
        for (int attempt = 0; attempt < attempts; attempt++) {
            rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
            int row = (int)((rng >> 33) % (uint64_t)size);
            rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
            int col = (int)((rng >> 33) % (uint64_t)size);
            if (fixed[row] >= 0 || used_col[col] || used_sum[row + col]
                || used_diff[row - col + size - 1]) {
                continue;
            }
            fixed[row] = col;
            used_col[col] = true;
            used_sum[row + col] = true;
            used_diff[row - col + size - 1] = true;
        }
        rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
        int limit = 1 + (int)((rng >> 33) % 4);

        reference_state state;
        for (int row = 0; row < NQ_MAX_SIZE; row++) {
            state.fixed[row] = fixed[row];
        }
        reference_run(&state, size, true, limit);
        nq_solver solver;
        nq_solver_init(&solver);
        nq_solver_set_size(&solver, size);
        nq_buffer out;
        nq_buffer message;
        nq_buffer_init(&out);
        nq_buffer_init(&message);
        for (int row = 0; row < size; row++) {
            if (fixed[row] >= 0) {
                check("reference place", nq_solver_place(&solver, row, fixed[row], &message));
            }
        }
        check("reference list ok", nq_solver_list(&solver, limit, &out, &message));
        bool same = state.nodes == solver.nodes_visited
                    && state.placements == solver.placements
                    && state.backtracks == solver.backtracks
                    && state.checks == solver.constraint_checks
                    && state.found == solver.solutions_found;
        char name[64];
        snprintf(name, sizeof name, "reference random fixed %d", trial);
        check(name, same);
        nq_buffer_free(&out);
        nq_buffer_free(&message);
    }
}

/* -- engine ---------------------------------------------------------------- */

static void engine_tests(void)
{
    nq_result result;
    nq_buffer error;
    nq_buffer_init(&error);

    check("engine empty", run_text("", &result, &error));
    check_string("engine empty output", "", buffer_text(&result.output));
    check_size("engine empty operations", 0, result.operations);
    check_int("engine empty board", 8, result.board_size);
    check_int("engine empty fixed", 0, result.fixed_queens);
    check("engine empty last absent", !result.has_last_solution);
    check_u64("engine empty nodes", 0, result.nodes_visited);
    nq_result_free(&result);

    check("engine comments only", run_text("# hi\n\n   \n\t# there\n", &result, &error));
    check_size("engine comments operations", 0, result.operations);
    nq_result_free(&result);

    const char *session = "size 4\nsolve\ncount\nlist 2\nplace 0 1\nsolve\ndump\n"
                          "remove 0 1\nclear\nsolve\n";
    check("engine session ok", run_text(session, &result, &error));
    const char *expected = "[1, 3, 0, 2]\n. Q . .\n. . . Q\nQ . . .\n. . Q .\n"
                           "2\n[1, 3, 0, 2]\n[2, 0, 3, 1]\n"
                           "[1, 3, 0, 2]\n. Q . .\n. . . Q\nQ . . .\n. . Q .\n"
                           "size: 4\nfixed: [(0, 1)]\nboard:\n. Q . .\n. . . .\n. . . .\n"
                           ". . . .\n"
                           "[0, 4, 7, 5, 2, 6, 1, 3]\nQ . . . . . . .\n. . . . Q . . .\n"
                           ". . . . . . . Q\n. . . . . Q . .\n. . Q . . . . .\n"
                           ". . . . . . Q .\n. Q . . . . . .\n. . . Q . . . .\n";
    check_string("engine session output", expected, buffer_text(&result.output));
    check_size("engine session operations", 10, result.operations);
    check_size("engine session solves", 3, result.solves);
    check_size("engine session counts", 1, result.counts);
    check_size("engine session lists", 1, result.lists);
    check_int("engine session board", 8, result.board_size);
    check_int("engine session fixed", 0, result.fixed_queens);
    check("engine session last", result.has_last_solution
                                 && result.last_solution[0] == 0
                                 && result.last_solution[7] == 3);
    check_u64("engine session solutionsFound", 7, result.solutions_found);
    nq_result_free(&result);

    check("engine size resets", run_text("size 4\nsolve\nplace 0 1\nsize 6\n", &result,
                                         &error));
    check_int("engine size reset board", 6, result.board_size);
    check_int("engine size reset fixed", 0, result.fixed_queens);
    check("engine size reset last", !result.has_last_solution);
    check_size("engine size reset solves", 1, result.solves);
    nq_result_free(&result);

    check("engine runtime error conflict", !run_text("size 4\nplace 0 1\n  place 0 2\n",
                                                     &result, &error));
    check_message("engine runtime conflict msg",
                  "<test>: line 3, column 3: queen at (0, 2) conflicts with fixed queen at (0, 1).",
                  &error);

    check("engine runtime error bounds", !run_text("size 4\nremove 3 4\n", &result, &error));
    check_message("engine runtime bounds msg",
                  "<test>: line 2, column 1: position (3, 4) is outside the 4 x 4 board.",
                  &error);

    check("engine runtime error missing", !run_text("size 4\nplace 1 2\nremove 1 3\n",
                                                    &result, &error));
    check_message("engine runtime missing msg",
                  "<test>: line 3, column 1: no fixed queen at (1, 3).", &error);

    check("engine count limit", !run_text("size 14\n  count\n", &result, &error));
    check_message("engine count limit msg",
                  "<test>: line 2, column 3: board size 14 exceeds the count limit of 13.",
                  &error);

    check("engine count limit allows solve/list", run_text("size 14\nsolve\nlist 2\n",
                                                           &result, &error));
    {
        size_t newlines = 0;
        for (size_t index = 0; index < result.output.length; index++) {
            if (result.output.data[index] == '\n') {
                newlines++;
            }
        }
        check_size("engine 14 output lines", 17, newlines);
    }
    check_size("engine 14 solves", 1, result.solves);
    check_size("engine 14 lists", 1, result.lists);
    nq_result_free(&result);

    check("engine syntax beats runtime", !run_text("place 9 0\nbogus\n", &result, &error));
    check_message("engine syntax beats runtime msg",
                  "<test>: line 2, column 1: unknown command 'bogus'.", &error);

    check("engine dump read only", run_text("size 4\nplace 0 1\ndump\n", &result, &error));
    check_size("engine dump operations", 3, result.operations);
    check_size("engine dump solves", 0, result.solves);
    check_u64("engine dump nodes", 0, result.nodes_visited);
    check_int("engine dump fixed", 1, result.fixed_queens);
    nq_result_free(&result);

    check("engine failed run gives nothing", !run_text("size 4\nsolve\nplace 9 0\n", &result,
                                                       &error));
    check("engine failed result cleared", result.output.data == NULL);

    nq_buffer_free(&error);
}

/* -- reports --------------------------------------------------------------- */

static void report_tests(void)
{
    nq_result result;
    nq_buffer error;
    nq_buffer out;
    nq_buffer_init(&error);
    nq_buffer_init(&out);

    check("report prep", run_text("size 4\nsolve\ncount\nlist 2\n", &result, &error));
    buffer_reset(&out);
    check("stats ok", nq_render_stats(&result, &out));
    const char *rows[12] = {"operations", "solves", "counts", "lists", "nodesVisited",
                            "placements", "backtracks", "constraintChecks", "solutionsFound",
                            "boardSize", "fixedQueens", "lastSolution"};
    size_t start = 0;
    int line_index = 0;
    bool padding_ok = true;
    while (start < out.length && line_index < 12) {
        size_t end = start;
        while (end < out.length && out.data[end] != '\n') {
            end++;
        }
        if (end - start < 22 || out.data[start + 20] != ' ' || out.data[start + 21] != ' ') {
            padding_ok = false;
        }
        size_t key_length = strlen(rows[line_index]);
        if (end - start < 22 || strncmp(out.data + start, rows[line_index], key_length) != 0) {
            padding_ok = false;
        }
        line_index++;
        start = end + 1;
    }
    check("stats 12 rows padded", padding_ok && line_index == 12);
    check("stats operations row", strstr(buffer_text(&out), "operations            4\n") != NULL);
    check("stats solves row", strstr(buffer_text(&out), "solves                1\n") != NULL);
    check("stats last row",
          strstr(buffer_text(&out), "lastSolution          [1, 3, 0, 2]\n") != NULL);

    buffer_reset(&out);
    check("json ok", nq_render_json(&result, &out));
    check("json starts", strncmp(buffer_text(&out), "{\n  \"operations\": 4,\n", 20) == 0);
    check("json last solution",
          strstr(buffer_text(&out), "  \"lastSolution\": [1, 3, 0, 2]\n}\n") != NULL);
    check("json fields",
          strstr(buffer_text(&out), "  \"solves\": 1,\n") != NULL
              && strstr(buffer_text(&out), "  \"counts\": 1,\n") != NULL
              && strstr(buffer_text(&out), "  \"lists\": 1,\n") != NULL
              && strstr(buffer_text(&out), "  \"nodesVisited\": ") != NULL
              && strstr(buffer_text(&out), "  \"placements\": ") != NULL
              && strstr(buffer_text(&out), "  \"backtracks\": ") != NULL
              && strstr(buffer_text(&out), "  \"constraintChecks\": ") != NULL
              && strstr(buffer_text(&out), "  \"solutionsFound\": ") != NULL
              && strstr(buffer_text(&out), "  \"boardSize\": 4,\n") != NULL
              && strstr(buffer_text(&out), "  \"fixedQueens\": 0,\n") != NULL);
    nq_result_free(&result);

    check("report null prep", run_text("size 4\ncount\n", &result, &error));
    buffer_reset(&out);
    check("stats null ok", nq_render_stats(&result, &out));
    check("stats null last", strstr(buffer_text(&out), "lastSolution          -\n") != NULL);
    buffer_reset(&out);
    check("json null ok", nq_render_json(&result, &out));
    check("json null last", strstr(buffer_text(&out), "  \"lastSolution\": null\n}\n") != NULL);
    nq_result_free(&result);

    check("report fixed prep", run_text("size 4\nplace 2 1\n", &result, &error));
    buffer_reset(&out);
    check("stats fixed ok", nq_render_stats(&result, &out));
    check("stats fixed row", strstr(buffer_text(&out), "fixedQueens           1\n") != NULL);
    nq_result_free(&result);

    nq_buffer_free(&out);
    nq_buffer_free(&error);
}

int main(void)
{
    source_tests();
    parser_tests();
    solver_tests();
    validity_tests();
    fixed_tests();
    counter_tests();
    reference_tests();
    engine_tests();
    report_tests();

    if (checks_failed > 0) {
        fprintf(stderr, "%d of %d checks failed.\n", checks_failed, checks_run);
        return 1;
    }
    printf("%d checks passed.\n", checks_run);
    return 0;
}
