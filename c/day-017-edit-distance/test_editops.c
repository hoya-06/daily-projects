/*
 * Day 17 — tests for strict UTF-8 decoding, line splitting, parsing, the
 * edit-distance DP table, alignment and tie-break, limits, the engine and
 * the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "editops.h"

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

static void check_i64(const char *name, int64_t expected, int64_t actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%lld>\n  but was  <%lld>\n", name,
                (long long)expected, (long long)actual);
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

static void check_message(const char *name, const char *expected, const ed_buffer *error)
{
    check_bytes(name, expected, strlen(expected), error->data == NULL ? "" : error->data,
                error->length);
}

static ed_slice slice_of(const char *text)
{
    ed_slice slice = {text, strlen(text)};
    return slice;
}

static ed_slice slice_n(const char *text, size_t length)
{
    ed_slice slice = {text, length};
    return slice;
}

static const char *buffer_text(const ed_buffer *buffer)
{
    return buffer->data == NULL ? "" : buffer->data;
}

static void buffer_reset(ed_buffer *buffer)
{
    buffer->length = 0;
    if (buffer->data != NULL) {
        buffer->data[0] = '\0';
    }
}

/* Runs a script through decode, parse and execute. */
static bool run_bytes(const char *data, size_t length, ed_result *result, ed_buffer *error)
{
    ed_source source;
    if (!ed_source_from_bytes((const unsigned char *)data, length, "<test>", &source, error)) {
        return false;
    }
    ed_program program;
    if (!ed_parse_source(&source, &program, error)) {
        ed_source_free(&source);
        return false;
    }
    bool ok = ed_execute(&source, &program, result, error);
    ed_program_free(&program);
    ed_source_free(&source);
    return ok;
}

static bool run_text(const char *text, ed_result *result, ed_buffer *error)
{
    return run_bytes(text, strlen(text), result, error);
}

/* Runs a script that must fail and checks the complete error text. */
static void check_error(const char *name, const char *script, const char *expected)
{
    ed_result result;
    ed_buffer error;
    ed_buffer_init(&error);
    bool ok = run_text(script, &result, &error);
    checks_run++;
    if (ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but run succeeded\n", name);
        ed_result_free(&result);
    }
    check_message(name, expected, &error);
    ed_buffer_free(&error);
}

static void check_error_bytes(const char *name, const char *script, size_t script_len,
                              const char *expected, size_t expected_len)
{
    ed_result result;
    ed_buffer error;
    ed_buffer_init(&error);
    bool ok = run_bytes(script, script_len, &result, &error);
    checks_run++;
    if (ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but run succeeded\n", name);
        ed_result_free(&result);
    }
    check_bytes(name, expected, expected_len, error.data == NULL ? "" : error.data,
                error.length);
    ed_buffer_free(&error);
}

/* Sets up a fresh solver with sequences and costs (NULL text = empty). */
static void make_solver(ed_solver *solver, const char *a, const char *b, int64_t ins,
                        int64_t del, int64_t sub)
{
    ed_solver_init(solver);
    ed_solver_set_costs(solver, ins, del, sub);
    ed_buffer message;
    ed_buffer_init(&message);
    bool ok_a = ed_solver_set_a(solver, a == NULL ? slice_n("", 0) : slice_of(a), &message);
    bool ok_b = ed_solver_set_b(solver, b == NULL ? slice_n("", 0) : slice_of(b), &message);
    if (!ok_a || !ok_b) {
        checks_run++;
        checks_failed++;
        fprintf(stderr, "FAIL: make_solver: %s\n", buffer_text(&message));
    }
    ed_buffer_free(&message);
}

static void copy_piece(ed_buffer *out, const char *ptr, size_t len)
{
    (void)ed_buffer_append_n(out, ptr, len);
}

typedef struct {
    const char *ptr;
    size_t len;
} piece;

/* Splits an align row "label:" or "label: t1 t2 ..."; -1 on malformed row. */
static long split_row(const char *line, size_t length, const char *label, piece *out,
                      size_t max)
{
    size_t label_len = strlen(label);
    if (length < label_len + 1) {
        return -1;
    }
    if (memcmp(line, label, label_len) != 0 || line[label_len] != ':') {
        return -1;
    }
    size_t index = label_len + 1;
    if (index == length) {
        return 0;
    }
    if (line[index] != ' ') {
        return -1;
    }
    index++;
    size_t count = 0;
    while (index < length) {
        size_t token_start = index;
        while (index < length && line[index] != ' ') {
            index++;
        }
        if (count >= max) {
            return -1;
        }
        out[count].ptr = line + token_start;
        out[count].len = index - token_start;
        count++;
        if (index < length) {
            index++;
            if (index == length) {
                return -1; /* trailing space */
            }
        }
    }
    return (long)count;
}

static bool piece_is_gap(piece p)
{
    return p.len == 1 && p.ptr[0] == '-';
}

/*
 * Independent check of `align`: the three rows must rebuild B from A with a
 * weighted cost equal to the distance, and the ops lines must match the
 * number of alignment columns.
 */
static bool verify_alignment(const char *a, const char *b, int64_t ins, int64_t dele,
                             int64_t sub, int64_t expected, const char *name)
{
    ed_solver solver;
    make_solver(&solver, a, b, ins, dele, sub);
    ed_buffer message;
    ed_buffer out;
    ed_buffer_init(&message);
    ed_buffer_init(&out);
    bool ok = ed_solver_align(&solver, &out, &message);
    if (!ok || out.length == 0 || out.data[out.length - 1] != '\n') {
        fprintf(stderr, "FAIL: %s: align failed (%s)\n", name, buffer_text(&message));
        ed_solver_free(&solver);
        ed_buffer_free(&message);
        ed_buffer_free(&out);
        return false;
    }
    const char *data = out.data;
    size_t total = out.length;
    size_t line_start[4] = {0, 0, 0, 0};
    size_t line_end[4] = {0, 0, 0, 0};
    size_t line_count = 0;
    size_t start = 0;
    for (size_t i = 0; i < total; i++) {
        if (data[i] == '\n') {
            if (line_count < 4) {
                line_start[line_count] = start;
                line_end[line_count] = i;
            }
            line_count++;
            start = i + 1;
        }
    }
    if (line_count != 3) {
        fprintf(stderr, "FAIL: %s: expected 3 align rows, got %zu\n", name, line_count);
        ed_solver_free(&solver);
        ed_buffer_free(&message);
        ed_buffer_free(&out);
        return false;
    }
    size_t max_pieces = total + 1;
    piece *src = malloc(max_pieces * sizeof *src);
    piece *sym = malloc(max_pieces * sizeof *sym);
    piece *tgt = malloc(max_pieces * sizeof *tgt);
    bool good = src != NULL && sym != NULL && tgt != NULL;
    long n_src = -1;
    long n_sym = -1;
    long n_tgt = -1;
    if (good) {
        n_src = split_row(data + line_start[0], line_end[0] - line_start[0], "source", src,
                          max_pieces);
        n_sym = split_row(data + line_start[1], line_end[1] - line_start[1], "symbol", sym,
                          max_pieces);
        n_tgt = split_row(data + line_start[2], line_end[2] - line_start[2], "target", tgt,
                          max_pieces);
        good = n_src >= 0 && n_src == n_sym && n_sym == n_tgt;
    }
    ed_buffer rebuilt;
    ed_buffer_init(&rebuilt);
    int64_t cost = 0;
    if (good) {
        for (long k = 0; k < n_sym; k++) {
            char s = sym[k].len == 1 ? sym[k].ptr[0] : '?';
            if (s == '|') {
                if (src[k].len != tgt[k].len
                    || memcmp(src[k].ptr, tgt[k].ptr, src[k].len) != 0) {
                    good = false;
                    break;
                }
                copy_piece(&rebuilt, tgt[k].ptr, tgt[k].len);
            } else if (s == '*') {
                if (piece_is_gap(src[k]) || piece_is_gap(tgt[k])
                    || (src[k].len == tgt[k].len
                        && memcmp(src[k].ptr, tgt[k].ptr, src[k].len) == 0)) {
                    good = false;
                    break;
                }
                copy_piece(&rebuilt, tgt[k].ptr, tgt[k].len);
                cost += sub;
            } else if (s == '<') {
                if (!piece_is_gap(tgt[k]) || piece_is_gap(src[k])) {
                    good = false;
                    break;
                }
                cost += dele;
            } else if (s == '>') {
                if (!piece_is_gap(src[k]) || piece_is_gap(tgt[k])) {
                    good = false;
                    break;
                }
                copy_piece(&rebuilt, tgt[k].ptr, tgt[k].len);
                cost += ins;
            } else {
                good = false;
                break;
            }
        }
    }
    if (good) {
        size_t b_len = strlen(b);
        good = rebuilt.length == b_len
               && (b_len == 0 || memcmp(rebuilt.data, b, b_len) == 0) && cost == expected;
    }
    if (good) {
        ed_buffer ops;
        ed_buffer_init(&ops);
        ed_buffer message2;
        ed_buffer_init(&message2);
        ed_solver solver2;
        make_solver(&solver2, a, b, ins, dele, sub);
        good = ed_solver_ops(&solver2, &ops, &message2);
        if (good) {
            size_t lines = 0;
            size_t cursor = 0;
            size_t ops_len = ops.length;
            for (size_t i = 0; i < ops_len; i++) {
                if (ops.data[i] == '\n') {
                    lines++;
                    char prefix[32];
                    snprintf(prefix, sizeof prefix, "%zu: ", lines);
                    size_t prefix_len = strlen(prefix);
                    if (i - cursor < prefix_len
                        || memcmp(ops.data + cursor, prefix, prefix_len) != 0) {
                        good = false;
                        break;
                    }
                    cursor = i + 1;
                }
            }
            if (good) {
                good = (long)lines == n_sym && cursor == ops_len;
            }
        }
        ed_solver_free(&solver2);
        ed_buffer_free(&message2);
        ed_buffer_free(&ops);
    }
    if (!good) {
        fprintf(stderr, "FAIL: %s (a=%s b=%s ins=%lld del=%lld sub=%lld expected=%lld)\n", name,
                a, b, (long long)ins, (long long)dele, (long long)sub, (long long)expected);
    }
    ed_buffer_free(&rebuilt);
    free(src);
    free(sym);
    free(tgt);
    ed_solver_free(&solver);
    ed_buffer_free(&message);
    ed_buffer_free(&out);
    return good;
}

/* -- helpers -------------------------------------------------------------- */

static void helper_checks(void)
{
    ed_buffer buffer;
    ed_buffer_init(&buffer);
    check("buffer starts empty", buffer.length == 0 && buffer.data == NULL);
    check("append text", ed_buffer_append(&buffer, "ab"));
    check("append char", ed_buffer_append_char(&buffer, 'c'));
    check("append size", ed_buffer_append_size(&buffer, 12345));
    check("append i64", ed_buffer_append_i64(&buffer, -42));
    check_string("buffer text", "abc12345-42", buffer_text(&buffer));
    buffer_reset(&buffer);
    check("append code point ascii", ed_buffer_append_code_point(&buffer, 'A'));
    check("append code point korean", ed_buffer_append_code_point(&buffer, 0xC548));
    check("append code point emoji", ed_buffer_append_code_point(&buffer, 0x1F44B));
    check("append code point NUL", ed_buffer_append_code_point(&buffer, 0));
    check("append code point u+e000", ed_buffer_append_code_point(&buffer, 0xE000));
    check_size("code point buffer length", 1 + 3 + 4 + 1 + 3, buffer.length);
    ed_buffer_free(&buffer);

    check("decode utf8 ascii", ed_decode_utf8("a", 1, 0, (uint32_t[]){0}) == 1);
    uint32_t cp = 0;
    size_t width = ed_decode_utf8("가", 3, 0, &cp);
    check("decode utf8 korean width", width == 3);
    check("decode utf8 korean value", cp == 0xAC00);
    width = ed_decode_utf8("\xf0\x9f\x91\x8b", 4, 0, &cp);
    check("decode utf8 emoji width", width == 4);
    check("decode utf8 emoji value", cp == 0x1F44B);

    check("slice compare less", ed_slice_compare(slice_of("a"), slice_of("b")) < 0);
    check("slice compare equal", ed_slice_compare(slice_of("abc"), slice_of("abc")) == 0);
    check("slice equal", ed_slice_equal(slice_of("x"), slice_of("x")));
    check("slice not equal", !ed_slice_equal(slice_of("x"), slice_of("y")));
    check("slice equal with embedded nul",
          ed_slice_equal(slice_n("a\0b", 3), slice_n("a\0b", 3)));
    check("slice differs past embedded nul",
          !ed_slice_equal(slice_n("a\0b", 3), slice_n("a\0c", 3)));

    ed_buffer quoted;
    ed_buffer_init(&quoted);
    check("json quote plain", ed_json_quote(&quoted, "abc", 3));
    check_string("json quote plain text", "\"abc\"", buffer_text(&quoted));
    buffer_reset(&quoted);
    check("json quote escapes", ed_json_quote(&quoted, "a\"b\\c\n\r\t\b\f", 10));
    check_string("json quote escapes text", "\"a\\\"b\\\\c\\n\\r\\t\\b\\f\"",
                 buffer_text(&quoted));
    buffer_reset(&quoted);
    const char control[] = {0x00, 0x01, 0x1f};
    check("json quote control", ed_json_quote(&quoted, control, 3));
    check_string("json quote control text", "\"\\u0000\\u0001\\u001f\"", buffer_text(&quoted));
    buffer_reset(&quoted);
    check("json quote non ascii", ed_json_quote(&quoted, "가👋", strlen("가👋")));
    check_string("json quote non ascii text", "\"가👋\"", buffer_text(&quoted));
    buffer_reset(&quoted);
    check("json quote empty", ed_json_quote(&quoted, "", 0));
    check_string("json quote empty text", "\"\"", buffer_text(&quoted));
    ed_buffer_free(&quoted);
}

/* -- distance ------------------------------------------------------------- */

static void distance_checks(void)
{
    ed_solver solver;
    ed_buffer message;
    ed_buffer out;
    ed_buffer_init(&message);
    ed_buffer_init(&out);

    make_solver(&solver, "kitten", "sitting", 1, 1, 1);
    check("kitten distance ok", ed_solver_distance(&solver, &out, &message));
    check_string("kitten distance", "3\n", buffer_text(&out));
    check("kitten has last", solver.has_last);
    check_i64("kitten last distance", 3, solver.last_distance);
    buffer_reset(&out);

    make_solver(&solver, "kitten", "sitting", 2, 3, 4);
    check("kitten weighted ok", ed_solver_distance(&solver, &out, &message));
    check_string("kitten weighted distance", "10\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, NULL, NULL, 1, 1, 1);
    check("both empty ok", ed_solver_distance(&solver, &out, &message));
    check_string("both empty distance", "0\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "a", "a", 1, 1, 1);
    check("identical single ok", ed_solver_distance(&solver, &out, &message));
    check_string("identical single distance", "0\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "안녕하세요", "안녕하세요", 1, 1, 1);
    check("identical korean ok", ed_solver_distance(&solver, &out, &message));
    check_string("identical korean distance", "0\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "", "abc", 1, 1, 1);
    check("insert only ok", ed_solver_distance(&solver, &out, &message));
    check_string("insert only distance", "3\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "abc", "", 1, 1, 1);
    check("delete only ok", ed_solver_distance(&solver, &out, &message));
    check_string("delete only distance", "3\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "a", "b", 1, 1, 1);
    check("single substitution ok", ed_solver_distance(&solver, &out, &message));
    check_string("single substitution distance", "1\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "안녕하", "안녕히", 1, 1, 1);
    check("hangul substitution ok", ed_solver_distance(&solver, &out, &message));
    check_string("hangul substitution distance", "1\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "a👋b", "a👍b", 1, 1, 1);
    check("emoji substitution ok", ed_solver_distance(&solver, &out, &message));
    check_string("emoji substitution distance", "1\n", buffer_text(&out));
    check_size("emoji lenA is 3 code points", 3, solver.a_len);
    check_size("emoji lenB is 3 code points", 3, solver.b_len);
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "\xee\x80\x80", "\xf0\x9f\x91\x8b", 1, 1, 1);
    check("u+e000 vs emoji ok", ed_solver_distance(&solver, &out, &message));
    check_string("u+e000 vs emoji distance", "1\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "\xee\x80\x80", "\xf0\x9f\x91\x8b", 1, 1, 1);
    check("u+e000 table ok", ed_solver_table(&solver, &out, &message));
    check_string("u+e000 table rows", "0: 0 1\n1(\xee\x80\x80): 1 1\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    /* Embedded NUL code points. */
    ed_solver_init(&solver);
    check("NUL set a", ed_solver_set_a(&solver, slice_n("a\0b", 3), &message));
    check("NUL set b", ed_solver_set_b(&solver, slice_n("a\0c", 3), &message));
    check("NUL distance ok", ed_solver_distance(&solver, &out, &message));
    check_string("NUL distance", "1\n", buffer_text(&out));
    check_size("NUL lenA", 3, solver.a_len);
    buffer_reset(&out);
    ed_solver_free(&solver);

    ed_solver_init(&solver);
    check("NUL delete set a", ed_solver_set_a(&solver, slice_n("a\0b", 3), &message));
    check("NUL delete set b", ed_solver_set_b(&solver, slice_of("ab"), &message));
    check("NUL delete distance ok", ed_solver_distance(&solver, &out, &message));
    check_string("NUL delete distance", "1\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "ab", "cd", 5, 7, 3);
    check("sub cheaper ok", ed_solver_distance(&solver, &out, &message));
    check_string("sub cheaper distance", "6\n", buffer_text(&out));
    buffer_reset(&out);
    check("sub cheaper ops ok", ed_solver_ops(&solver, &out, &message));
    check_string("sub cheaper ops", "1: replace a->c\n2: replace b->d\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "ab", "cd", 1, 1, 10);
    check("del+ins cheaper ok", ed_solver_distance(&solver, &out, &message));
    check_string("del+ins cheaper distance", "4\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "abc", "xyz", 0, 0, 0);
    check("zero costs ok", ed_solver_distance(&solver, &out, &message));
    check_string("zero costs distance", "0\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "abc", "", 5, 0, 5);
    check("zero delete cost ok", ed_solver_distance(&solver, &out, &message));
    check_string("zero delete cost distance", "0\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "abc", "abcabc", 0, 5, 5);
    check("free insertions ok", ed_solver_distance(&solver, &out, &message));
    check_string("free insertions distance", "0\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "a", "b", ED_MAX_COST, ED_MAX_COST, ED_MAX_COST);
    check("max cost ok", ed_solver_distance(&solver, &out, &message));
    check_string("max cost distance", "1000000000\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "abc", "", 1, 1000000000LL, 1);
    check("large distance ok", ed_solver_distance(&solver, &out, &message));
    check_string("large distance", "3000000000\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    ed_buffer_free(&message);
    ed_buffer_free(&out);
}

/* -- alignment and script -------------------------------------------------- */

static const char KITTEN_ALIGN[] = "source: k i t t e n -\n"
                                   "symbol: * | | | * | >\n"
                                   "target: s i t t i n g\n";
static const char KITTEN_OPS[] = "1: replace k->s\n"
                                 "2: keep i\n"
                                 "3: keep t\n"
                                 "4: keep t\n"
                                 "5: replace e->i\n"
                                 "6: keep n\n"
                                 "7: insert g\n";
static const char KITTEN_TABLE[] = "0: 0 1 2 3 4 5 6 7\n"
                                   "1(k): 1 1 2 3 4 5 6 7\n"
                                   "2(i): 2 2 1 2 3 4 5 6\n"
                                   "3(t): 3 3 2 1 2 3 4 5\n"
                                   "4(t): 4 4 3 2 1 2 3 4\n"
                                   "5(e): 5 5 4 3 2 2 3 4\n"
                                   "6(n): 6 6 5 4 3 3 2 3\n";

static void alignment_checks(void)
{
    ed_solver solver;
    ed_buffer message;
    ed_buffer out;
    ed_buffer_init(&message);
    ed_buffer_init(&out);

    make_solver(&solver, "kitten", "sitting", 1, 1, 1);
    check("kitten align ok", ed_solver_align(&solver, &out, &message));
    check_string("kitten align rows", KITTEN_ALIGN, buffer_text(&out));
    buffer_reset(&out);
    check("kitten ops ok", ed_solver_ops(&solver, &out, &message));
    check_string("kitten ops lines", KITTEN_OPS, buffer_text(&out));
    buffer_reset(&out);
    check("kitten table ok", ed_solver_table(&solver, &out, &message));
    check_string("kitten table rows", KITTEN_TABLE, buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "", "", 1, 1, 1);
    check("empty align ok", ed_solver_align(&solver, &out, &message));
    check_string("empty align rows", "source:\nsymbol:\ntarget:\n", buffer_text(&out));
    buffer_reset(&out);
    check("empty ops ok", ed_solver_ops(&solver, &out, &message));
    check_size("empty ops length", 0, out.length);
    buffer_reset(&out);
    check("empty table ok", ed_solver_table(&solver, &out, &message));
    check_string("empty table rows", "0: 0\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "", "abc", 1, 1, 1);
    check("insert align ok", ed_solver_align(&solver, &out, &message));
    check_string("insert align rows", "source: - - -\nsymbol: > > >\ntarget: a b c\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("insert ops ok", ed_solver_ops(&solver, &out, &message));
    check_string("insert ops lines", "1: insert a\n2: insert b\n3: insert c\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("insert table ok", ed_solver_table(&solver, &out, &message));
    check_string("insert table rows", "0: 0 1 2 3\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "abc", "", 1, 1, 1);
    check("delete align ok", ed_solver_align(&solver, &out, &message));
    check_string("delete align rows", "source: a b c\nsymbol: < < <\ntarget: - - -\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("delete ops ok", ed_solver_ops(&solver, &out, &message));
    check_string("delete ops lines", "1: delete a\n2: delete b\n3: delete c\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("delete table ok", ed_solver_table(&solver, &out, &message));
    check_string("delete table rows", "0: 0\n1(a): 1\n2(b): 2\n3(c): 3\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "abc", "abc", 1, 1, 1);
    check("identical align ok", ed_solver_align(&solver, &out, &message));
    check_string("identical align rows", "source: a b c\nsymbol: | | |\ntarget: a b c\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("identical ops ok", ed_solver_ops(&solver, &out, &message));
    check_string("identical ops lines", "1: keep a\n2: keep b\n3: keep c\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "안녕👋", "안녕-", 1, 1, 1);
    check("unicode align ok", ed_solver_align(&solver, &out, &message));
    check_string("unicode align rows",
                 "source: 안 녕 👋\nsymbol: | | *\ntarget: 안 녕 -\n", buffer_text(&out));
    buffer_reset(&out);
    check("unicode ops ok", ed_solver_ops(&solver, &out, &message));
    check_string("unicode ops lines", "1: keep 안\n2: keep 녕\n3: replace 👋->-\n",
                 buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "👋", "a", 1, 1, 1);
    check("emoji table ok", ed_solver_table(&solver, &out, &message));
    check_string("emoji table rows", "0: 0 1\n1(👋): 1 1\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, NULL, NULL, 1, 1, 1);
    check("dump default ok", ed_solver_dump(&solver, &out));
    check_string("dump default", "A:\nB:\ncosts: 1 1 1\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "ab", "안👋", 2, 3, 4);
    check("dump values ok", ed_solver_dump(&solver, &out));
    check_string("dump values", "A: a b\nB: 안 👋\ncosts: 2 3 4\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    ed_buffer_free(&message);
    ed_buffer_free(&out);
}

/* -- tie-break ------------------------------------------------------------- */

static void tiebreak_checks(void)
{
    ed_solver solver;
    ed_buffer message;
    ed_buffer out;
    ed_buffer_init(&message);
    ed_buffer_init(&out);

    make_solver(&solver, "ab", "ba", 1, 1, 1);
    check("tie diagonal distance", ed_solver_distance(&solver, &out, &message));
    check_string("tie diagonal distance text", "2\n", buffer_text(&out));
    buffer_reset(&out);
    check("tie diagonal ops ok", ed_solver_ops(&solver, &out, &message));
    check_string("tie diagonal ops", "1: replace a->b\n2: replace b->a\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "a", "aa", 1, 1, 1);
    check("tie keep-insert align", ed_solver_align(&solver, &out, &message));
    check_string("tie keep-insert rows", "source: - a\nsymbol: > |\ntarget: a a\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("tie keep-insert ops", ed_solver_ops(&solver, &out, &message));
    check_string("tie keep-insert ops text", "1: insert a\n2: keep a\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "a", "ba", 1, 1, 1);
    check("tie keep-insert b align", ed_solver_align(&solver, &out, &message));
    check_string("tie keep-insert b rows", "source: - a\nsymbol: > |\ntarget: b a\n",
                 buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "aa", "a", 1, 1, 1);
    check("tie keep-delete align", ed_solver_align(&solver, &out, &message));
    check_string("tie keep-delete rows", "source: a a\nsymbol: < |\ntarget: - a\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("tie keep-delete ops", ed_solver_ops(&solver, &out, &message));
    check_string("tie keep-delete ops text", "1: delete a\n2: keep a\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "ba", "a", 1, 1, 1);
    check("tie keep-delete ba align", ed_solver_align(&solver, &out, &message));
    check_string("tie keep-delete ba rows", "source: b a\nsymbol: < |\ntarget: - a\n",
                 buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "ab", "b", 1, 1, 1);
    check("tie keep-delete ab align", ed_solver_align(&solver, &out, &message));
    check_string("tie keep-delete ab rows", "source: a b\nsymbol: < |\ntarget: - b\n",
                 buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "ab", "ba", 1, 1, 10);
    check("tie delete-before-insert distance", ed_solver_distance(&solver, &out, &message));
    check_string("tie delete-before-insert distance text", "2\n", buffer_text(&out));
    buffer_reset(&out);
    check("tie delete-before-insert align", ed_solver_align(&solver, &out, &message));
    check_string("tie delete-before-insert rows",
                 "source: - a b\nsymbol: > | <\ntarget: b a -\n", buffer_text(&out));
    buffer_reset(&out);
    check("tie delete-before-insert ops", ed_solver_ops(&solver, &out, &message));
    check_string("tie delete-before-insert ops text",
                 "1: insert b\n2: keep a\n3: delete b\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "ab", "a", 0, 0, 0);
    check("zero tie replace-delete distance", ed_solver_distance(&solver, &out, &message));
    check_string("zero tie replace-delete distance text", "0\n", buffer_text(&out));
    buffer_reset(&out);
    check("zero tie replace-delete ops", ed_solver_ops(&solver, &out, &message));
    check_string("zero tie replace-delete ops text", "1: delete a\n2: replace b->a\n",
                 buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "ba", "a", 0, 0, 0);
    check("zero tie keep ops", ed_solver_ops(&solver, &out, &message));
    check_string("zero tie keep ops text", "1: delete b\n2: keep a\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "ab", "cd", 1, 1, 2);
    check("sub equals del+ins distance", ed_solver_distance(&solver, &out, &message));
    check_string("sub equals del+ins distance text", "4\n", buffer_text(&out));
    buffer_reset(&out);
    check("sub equals del+ins ops", ed_solver_ops(&solver, &out, &message));
    check_string("sub equals del+ins ops text", "1: replace a->c\n2: replace b->d\n",
                 buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "xy", "yx", 1, 1, 10);
    check("swapped pair align", ed_solver_align(&solver, &out, &message));
    check_string("swapped pair rows", "source: - x y\nsymbol: > | <\ntarget: y x -\n",
                 buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    ed_buffer_free(&message);
    ed_buffer_free(&out);
}

/* -- state and counters ---------------------------------------------------- */

static void state_counter_checks(void)
{
    ed_solver solver;
    ed_buffer message;
    ed_buffer out;
    ed_buffer_init(&message);
    ed_buffer_init(&out);

    make_solver(&solver, "abc", "def", 1, 1, 1);
    check("set null a", ed_solver_set_a(&solver, slice_n("", 0), &message));
    check("set null b", ed_solver_set_b(&solver, slice_n("", 0), &message));
    check_size("set null lenA", 0, solver.a_len);
    check_size("set null lenB", 0, solver.b_len);
    check("dump after empty set", ed_solver_dump(&solver, &out));
    check_string("dump after empty set text", "A:\nB:\ncosts: 1 1 1\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "abc", "def", 2, 3, 4);
    check("clearA pre distance", ed_solver_distance(&solver, &out, &message));
    buffer_reset(&out);
    ed_solver_clear_a(&solver);
    check_size("clearA lenA", 0, solver.a_len);
    check_size("clearA keeps lenB", 3, solver.b_len);
    check_i64("clearA keeps lastDistance", 12, solver.last_distance);
    check("dump after clearA", ed_solver_dump(&solver, &out));
    check_string("dump after clearA text", "A:\nB: d e f\ncosts: 2 3 4\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_clear_b(&solver);
    check_size("clearB lenB", 0, solver.b_len);
    check("dump after clearB", ed_solver_dump(&solver, &out));
    check_string("dump after clearB text", "A:\nB:\ncosts: 2 3 4\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "kitten", "sitting", 2, 3, 4);
    check("clear pre distance", ed_solver_distance(&solver, &out, &message));
    buffer_reset(&out);
    ed_solver_clear(&solver);
    check_size("clear lenA", 0, solver.a_len);
    check_size("clear lenB", 0, solver.b_len);
    check("clear resets has last", !solver.has_last);
    check_i64("clear last distance zeroed", 0, solver.last_distance);
    check("clear resets costs", solver.ins_cost == 1 && solver.del_cost == 1
                                && solver.sub_cost == 1);
    check_i64("clear keeps runs", 1, (int64_t)solver.runs);
    check_i64("clear keeps dpCells", 56, (int64_t)solver.dp_cells);
    check_i64("clear keeps comparisons", 42, (int64_t)solver.comparisons);
    check_i64("clear keeps matches", 4, (int64_t)solver.matches);
    check_i64("clear keeps substitutions", 2, (int64_t)solver.substitutions);
    check_i64("clear keeps deletions", 0, (int64_t)solver.deletions);
    check_i64("clear keeps insertions", 1, (int64_t)solver.insertions);
    check("dump after clear", ed_solver_dump(&solver, &out));
    check_string("dump after clear text", "A:\nB:\ncosts: 1 1 1\n", buffer_text(&out));
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "a", "b", 1, 1, 1);
    check("last survives pre", ed_solver_distance(&solver, &out, &message));
    buffer_reset(&out);
    check("set new a", ed_solver_set_a(&solver, slice_of("xyz"), &message));
    check("set new b empty", ed_solver_set_b(&solver, slice_n("", 0), &message));
    ed_solver_set_costs(&solver, 5, 5, 5);
    check_i64("last survives state change", 1, solver.last_distance);
    check("last survives distance", ed_solver_distance(&solver, &out, &message));
    check_string("last survives distance text", "15\n", buffer_text(&out));
    check_i64("last updated", 15, solver.last_distance);
    buffer_reset(&out);
    ed_solver_free(&solver);

    make_solver(&solver, "kitten", "sitting", 1, 1, 1);
    check("counter kitten distance", ed_solver_distance(&solver, &out, &message));
    buffer_reset(&out);
    check_i64("counter runs", 1, (int64_t)solver.runs);
    check_i64("counter dpCells", 56, (int64_t)solver.dp_cells);
    check_i64("counter comparisons", 42, (int64_t)solver.comparisons);
    check_i64("counter matches", 4, (int64_t)solver.matches);
    check_i64("counter substitutions", 2, (int64_t)solver.substitutions);
    check_i64("counter deletions", 0, (int64_t)solver.deletions);
    check_i64("counter insertions", 1, (int64_t)solver.insertions);
    check("counter align ok", ed_solver_align(&solver, &out, &message));
    buffer_reset(&out);
    check("counter ops ok", ed_solver_ops(&solver, &out, &message));
    buffer_reset(&out);
    check("counter table ok", ed_solver_table(&solver, &out, &message));
    buffer_reset(&out);
    check_i64("four runs", 4, (int64_t)solver.runs);
    check_i64("four dpCells", 4 * 56, (int64_t)solver.dp_cells);
    check_i64("four comparisons", 4 * 42, (int64_t)solver.comparisons);
    check_i64("four matches", 16, (int64_t)solver.matches);
    check_i64("four substitutions", 8, (int64_t)solver.substitutions);
    check_i64("four insertions", 4, (int64_t)solver.insertions);
    check_i64("four lastDistance", 3, solver.last_distance);
    ed_solver_free(&solver);

    make_solver(&solver, "", "abc", 1, 1, 1);
    check("empty seq counters ok", ed_solver_distance(&solver, &out, &message));
    buffer_reset(&out);
    check_i64("empty seq runs", 1, (int64_t)solver.runs);
    check_i64("empty seq dpCells", 4, (int64_t)solver.dp_cells);
    check_i64("empty seq comparisons", 0, (int64_t)solver.comparisons);
    check_i64("empty seq insertions", 3, (int64_t)solver.insertions);
    check_i64("empty seq matches", 0, (int64_t)solver.matches);
    ed_solver_free(&solver);

    /* Failed table limit leaves no counters behind. */
    {
        char a[200];
        char b[11];
        memset(a, 'a', 199);
        a[199] = '\0';
        memset(b, 'b', 10);
        b[10] = '\0';
        make_solver(&solver, a, b, 1, 1, 1);
        check("table limit failure", !ed_solver_table(&solver, &out, &message));
        check_string("table limit message",
                     "table output is limited to 2000 cells (this table needs 2200).",
                     buffer_text(&message));
        check_i64("table limit runs unchanged", 0, (int64_t)solver.runs);
        check_i64("table limit dpCells unchanged", 0, (int64_t)solver.dp_cells);
        check("table limit has last false", !solver.has_last);
        buffer_reset(&out);
        ed_solver_free(&solver);
    }

    /* Failed cell cap leaves no counters behind. */
    {
        char *a = malloc(2001);
        char *b = malloc(2001);
        memset(a, 'a', 2000);
        a[2000] = '\0';
        memset(b, 'b', 2000);
        b[2000] = '\0';
        make_solver(&solver, a, b, 1, 1, 1);
        check("cell cap failure", !ed_solver_distance(&solver, &out, &message));
        check_string("cell cap message",
                     "DP table needs 2001 x 2001 = 4004001 cells, exceeding the 4000000-cell limit.",
                     buffer_text(&message));
        check_i64("cell cap runs unchanged", 0, (int64_t)solver.runs);
        check_i64("cell cap dpCells unchanged", 0, (int64_t)solver.dp_cells);
        check_i64("cell cap comparisons unchanged", 0, (int64_t)solver.comparisons);
        check("cell cap has last false", !solver.has_last);
        buffer_reset(&out);
        ed_solver_free(&solver);
        free(a);
        free(b);
    }

    ed_buffer_free(&message);
    ed_buffer_free(&out);
}

/* -- limits ---------------------------------------------------------------- */

static void limit_checks(void)
{
    ed_solver solver;
    ed_buffer message;
    ed_buffer out;
    ed_buffer_init(&message);
    ed_buffer_init(&out);

    /* 2000 x 2000 = 4,000,000 cells is exactly at the cap and succeeds. */
    {
        char *a = malloc(2000);
        char *b = malloc(2000);
        memset(a, 'a', 1999);
        a[1999] = '\0';
        memset(b, 'b', 1999);
        b[1999] = '\0';
        make_solver(&solver, a, b, 1, 1, 1);
        check("exact cell cap succeeds", ed_solver_distance(&solver, &out, &message));
        check_string("exact cell cap distance", "1999\n", buffer_text(&out));
        check_i64("exact cell cap runs", 1, (int64_t)solver.runs);
        check_i64("exact cell cap dpCells", 4000000, (int64_t)solver.dp_cells);
        check_i64("exact cell cap comparisons", 1999 * 1999, (int64_t)solver.comparisons);
        check_i64("exact cell cap substitutions", 1999, (int64_t)solver.substitutions);
        buffer_reset(&out);
        ed_solver_free(&solver);
        free(a);
        free(b);
    }

    /* One cell over the cap: 1 x 4,000,001. */
    {
        size_t length = 4000000;
        char *b = malloc(length + 1);
        memset(b, 'b', length);
        b[length] = '\0';
        ed_solver_init(&solver);
        check("over cap set b", ed_solver_set_b(&solver, slice_n(b, length), &message));
        check("over cap distance fails", !ed_solver_distance(&solver, &out, &message));
        check_string("over cap message",
                     "DP table needs 1 x 4000001 = 4000001 cells, exceeding the 4000000-cell limit.",
                     buffer_text(&message));
        ed_solver_free(&solver);
        free(b);
    }

    /* Printed table limit and its exact boundary. */
    {
        char a[200];
        char b[11];
        memset(a, 'a', 199);
        a[199] = '\0';
        memset(b, 'b', 10);
        b[10] = '\0';
        make_solver(&solver, a, b, 1, 1, 1);
        check("printed limit fails", !ed_solver_table(&solver, &out, &message));
        check_string("printed limit message",
                     "table output is limited to 2000 cells (this table needs 2200).",
                     buffer_text(&message));
        buffer_reset(&out);
        ed_solver_free(&solver);

        memset(b, 'b', 9);
        b[9] = '\0';
        make_solver(&solver, a, b, 1, 1, 1);
        check("printed limit boundary succeeds", ed_solver_table(&solver, &out, &message));
        size_t lines = 0;
        for (size_t i = 0; i < out.length; i++) {
            if (out.data[i] == '\n') {
                lines++;
            }
        }
        check_size("printed limit boundary rows", 200, lines);
        check_i64("printed limit boundary runs", 1, (int64_t)solver.runs);
        check_i64("printed limit boundary dpCells", 2000, (int64_t)solver.dp_cells);
        buffer_reset(&out);
        ed_solver_free(&solver);
    }

    /* Cell cap is checked before the printed table limit. */
    {
        char *a = malloc(2001);
        char *b = malloc(2001);
        memset(a, 'a', 2000);
        a[2000] = '\0';
        memset(b, 'b', 2000);
        b[2000] = '\0';
        make_solver(&solver, a, b, 1, 1, 1);
        check("table cell cap first", !ed_solver_table(&solver, &out, &message));
        check_string("table cell cap first message",
                     "DP table needs 2001 x 2001 = 4004001 cells, exceeding the 4000000-cell limit.",
                     buffer_text(&message));
        buffer_reset(&out);
        ed_solver_free(&solver);
        free(a);
        free(b);
    }

    ed_buffer_free(&message);
    ed_buffer_free(&out);
}

/* -- randomized ------------------------------------------------------------ */

static uint32_t rng_state = 20261229u;

static uint32_t next_rand(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state >> 8;
}

static size_t decode_cps(const char *text, uint32_t *out)
{
    size_t length = strlen(text);
    size_t count = 0;
    size_t index = 0;
    while (index < length) {
        uint32_t cp = 0;
        index += ed_decode_utf8(text, length, index, &cp);
        out[count++] = cp;
    }
    return count;
}

static int64_t ref_rec(const uint32_t *x, size_t m, const uint32_t *y, size_t n, size_t i,
                       size_t j, int64_t ins, int64_t dele, int64_t sub, int64_t *memo,
                       size_t cols)
{
    int64_t *slot = &memo[i * cols + j];
    if (*slot >= 0) {
        return *slot;
    }
    int64_t result;
    if (i == m) {
        result = (int64_t)(n - j) * ins;
    } else if (j == n) {
        result = (int64_t)(m - i) * dele;
    } else {
        int64_t best = ref_rec(x, m, y, n, i + 1, j, ins, dele, sub, memo, cols) + dele;
        int64_t insert = ref_rec(x, m, y, n, i, j + 1, ins, dele, sub, memo, cols) + ins;
        if (insert < best) {
            best = insert;
        }
        int64_t diagonal = ref_rec(x, m, y, n, i + 1, j + 1, ins, dele, sub, memo, cols)
                           + (x[i] == y[j] ? 0 : sub);
        if (diagonal < best) {
            best = diagonal;
        }
        result = best;
    }
    *slot = result;
    return result;
}

static int64_t reference_distance(const char *a, const char *b, int64_t ins, int64_t dele,
                                  int64_t sub)
{
    uint32_t x[64];
    uint32_t y[64];
    size_t m = decode_cps(a, x);
    size_t n = decode_cps(b, y);
    size_t cols = n + 1;
    int64_t memo[64 * 64];
    for (size_t i = 0; i <= m; i++) {
        for (size_t j = 0; j <= n; j++) {
            memo[i * cols + j] = -1;
        }
    }
    return ref_rec(x, m, y, n, 0, 0, ins, dele, sub, memo, cols);
}

static const char *const ALPHABETS[3][3] = {
    {"a", "b", NULL},
    {"a", "b", "c"},
    {"a", "가", "👋"},
};
static const size_t ALPHABET_SIZES[3] = {2, 3, 3};
static const int64_t COST_OPTIONS[5] = {0, 1, 2, 3, 5};

static void random_string(char *out, const char *const *alphabet, size_t size, size_t length)
{
    out[0] = '\0';
    for (size_t i = 0; i < length; i++) {
        strcat(out, alphabet[next_rand() % size]);
    }
}

static void randomized_checks(void)
{
    rng_state = 20261229u;
    char a[128];
    char b[128];
    for (int round = 0; round < 80; round++) {
        size_t alpha = next_rand() % 3;
        size_t len_a = next_rand() % 7;
        size_t len_b = next_rand() % 7;
        random_string(a, ALPHABETS[alpha], ALPHABET_SIZES[alpha], len_a);
        random_string(b, ALPHABETS[alpha], ALPHABET_SIZES[alpha], len_b);
        int64_t ins = COST_OPTIONS[next_rand() % 5];
        int64_t dele = COST_OPTIONS[next_rand() % 5];
        int64_t sub = COST_OPTIONS[next_rand() % 5];
        int64_t expected = reference_distance(a, b, ins, dele, sub);

        ed_solver solver;
        make_solver(&solver, a, b, ins, dele, sub);
        ed_buffer message;
        ed_buffer out;
        ed_buffer_init(&message);
        ed_buffer_init(&out);
        char name[64];
        snprintf(name, sizeof name, "random distance %d", round);
        bool ok = ed_solver_distance(&solver, &out, &message);
        char expected_text[32];
        snprintf(expected_text, sizeof expected_text, "%lld\n", (long long)expected);
        bool match = ok && strcmp(buffer_text(&out), expected_text) == 0;
        if (!match) {
            fprintf(stderr, "FAIL: random distance %d: expected %s got %s (a=%s b=%s)\n", round,
                    expected_text, buffer_text(&out), a, b);
        }
        check(name, match);
        check_i64(name, expected, solver.last_distance);
        ed_solver_free(&solver);
        ed_buffer_free(&message);
        ed_buffer_free(&out);

        snprintf(name, sizeof name, "random alignment %d", round);
        check(name, verify_alignment(a, b, ins, dele, sub, expected, name));
    }
}

/* -- source decoding ------------------------------------------------------- */

static void source_checks(void)
{
    ed_source source;
    ed_buffer error;
    ed_buffer_init(&error);

    check("decode ascii ok",
          ed_source_from_bytes((const unsigned char *)"setA ab\n", 8, "x", &source, &error));
    check_size("decode ascii lines", 1, source.line_count);
    check("decode ascii line text",
          source.line_count == 1 && source.lines[0].len == 7
          && memcmp(source.lines[0].ptr, "setA ab", 7) == 0);
    ed_source_free(&source);

    const char *korean = "setA 안녕👋\nsetB \xee\x80\x80x\n";
    check("decode korean and emoji ok",
          ed_source_from_bytes((const unsigned char *)korean, strlen(korean), "x", &source,
                               &error));
    check_size("decode korean lines", 2, source.line_count);
    ed_source_free(&source);

    const unsigned char bom_text[] = {0xEF, 0xBB, 0xBF, 's', 'e', 't', 'A', ' ', 'a', '\n'};
    check("one leading BOM dropped",
          ed_source_from_bytes(bom_text, sizeof bom_text, "x", &source, &error));
    check("BOM dropped line",
          source.line_count == 1 && source.lines[0].len == 6
          && memcmp(source.lines[0].ptr, "setA a", 6) == 0);
    ed_source_free(&source);

    const unsigned char double_bom[] = {0xEF, 0xBB, 0xBF, 0xEF, 0xBB, 0xBF, 's', 'e', 't', 'A',
                                        ' ', 'a', '\n'};
    check("second BOM kept",
          ed_source_from_bytes(double_bom, sizeof double_bom, "x", &source, &error));
    check("second BOM kept bytes",
          source.line_count == 1 && source.lines[0].len == 9
          && memcmp(source.lines[0].ptr, "\xef\xbb\xbfsetA a", 9) == 0);
    ed_source_free(&source);

    const unsigned char bom_only[] = {0xEF, 0xBB, 0xBF};
    check("bom only ok", ed_source_from_bytes(bom_only, 3, "x", &source, &error));
    check_size("bom only lines", 0, source.line_count);
    ed_source_free(&source);

    const unsigned char invalid[] = {'o', 'k', '\n', 0xFF};
    check("invalid byte rejected",
          !ed_source_from_bytes(invalid, sizeof invalid, "s.edit", &source, &error));
    check_string("invalid byte message", "'s.edit' is not valid UTF-8 (byte offset 3).",
                 buffer_text(&error));
    buffer_reset(&error);

    const unsigned char invalid_korean[] = {0xEA, 0xB0, 0x80, 0xEA, 0xB0};
    check("invalid after korean rejected",
          !ed_source_from_bytes(invalid_korean, sizeof invalid_korean, "<stdin>", &source,
                                &error));
    check_string("invalid after korean message",
                 "'<stdin>' is not valid UTF-8 (byte offset 3).", buffer_text(&error));
    buffer_reset(&error);

    const unsigned char overlong[] = {0xC0, 0x80};
    const unsigned char surrogate[] = {0xED, 0xA0, 0x80};
    const unsigned char too_large[] = {0xF4, 0x90, 0x80, 0x80};
    check("overlong rejected",
          !ed_source_from_bytes(overlong, sizeof overlong, "x", &source, &error));
    buffer_reset(&error);
    check("surrogate rejected",
          !ed_source_from_bytes(surrogate, sizeof surrogate, "x", &source, &error));
    buffer_reset(&error);
    check("too large rejected",
          !ed_source_from_bytes(too_large, sizeof too_large, "x", &source, &error));
    buffer_reset(&error);

    const unsigned char nul_script[] = {'s', 'e', 't', 'A', ' ', 'a', 0, 'b', '\n'};
    check("NUL byte is valid UTF-8",
          ed_source_from_bytes(nul_script, sizeof nul_script, "x", &source, &error));
    check("NUL byte kept in line",
          source.line_count == 1 && source.lines[0].len == 8
          && memcmp(source.lines[0].ptr, "setA a\0b", 8) == 0);
    ed_source_free(&source);

    /* Line splitting. */
    check("split lf", ed_source_from_bytes((const unsigned char *)"a\nb\n", 4, "x", &source,
                                           &error)
                         && source.line_count == 2);
    ed_source_free(&source);
    check("split no trailing newline",
          ed_source_from_bytes((const unsigned char *)"a\nb", 3, "x", &source, &error)
          && source.line_count == 2);
    ed_source_free(&source);
    check("split crlf", ed_source_from_bytes((const unsigned char *)"a\r\nb\r\n", 6, "x",
                                             &source, &error)
                            && source.line_count == 2);
    ed_source_free(&source);
    check("split bare cr", ed_source_from_bytes((const unsigned char *)"a\rb\r", 4, "x", &source,
                                                &error)
                               && source.line_count == 2);
    ed_source_free(&source);
    check("split mixed", ed_source_from_bytes((const unsigned char *)"a\r\nb\rc\nd", 8, "x",
                                              &source, &error)
                             && source.line_count == 4);
    ed_source_free(&source);
    check("split blanks kept",
          ed_source_from_bytes((const unsigned char *)"a\n\n\r\nb\n", 7, "x", &source, &error)
          && source.line_count == 4 && source.lines[1].len == 0 && source.lines[2].len == 0);
    ed_source_free(&source);
    check("split empty", ed_source_from_bytes((const unsigned char *)"", 0, "x", &source,
                                              &error)
                             && source.line_count == 0);
    ed_source_free(&source);

    ed_buffer_free(&error);
}

/* -- parser ---------------------------------------------------------------- */

static void parser_checks(void)
{
    check_error("unknown command", "  frobnicate x\n",
                "<test>: line 1, column 3: unknown command 'frobnicate'.");
    check_error("unknown unicode command", "설정 a\n", "<test>: line 1, column 1: unknown command '설정'.");
    check_error("setA extra argument", "setA 안녕 extra\n",
                "<test>: line 1, column 9: unexpected argument 'extra'.");
    check_error("setA hash token extra", "setA #tag extra\n",
                "<test>: line 1, column 11: unexpected argument 'extra'.");
    check_error("costs invalid first", "costs x 1 1\n",
                "<test>: line 1, column 7: invalid cost 'x': expected a non-negative integer.");
    check_error("costs invalid second", "costs 1 -2 1\n",
                "<test>: line 1, column 9: invalid cost '-2': expected a non-negative integer.");
    check_error("costs exceeds third", "costs 1 2 1000000001\n",
                "<test>: line 1, column 11: invalid cost '1000000001': exceeds 1000000000.");
    check_error("costs missing all", "costs\n", "<test>: line 1, column 6: costs requires 3 arguments.");
    check_error("costs missing two", "costs 1 2\n",
                "<test>: line 1, column 6: costs requires 3 arguments.");
    check_error("costs extra", "costs 1 2 3 4\n",
                "<test>: line 1, column 13: unexpected argument '4'.");
    check_error("distance extra", "distance now\n",
                "<test>: line 1, column 10: unexpected argument 'now'.");
    check_error("align extra", "align now\n",
                "<test>: line 1, column 7: unexpected argument 'now'.");
    check_error("ops extra", "ops now\n",
                "<test>: line 1, column 5: unexpected argument 'now'.");
    check_error("table extra", "table now\n",
                "<test>: line 1, column 7: unexpected argument 'now'.");
    check_error("dump extra", "dump now\n", "<test>: line 1, column 6: unexpected argument 'now'.");
    check_error("clear extra", "clear now\n",
                "<test>: line 1, column 7: unexpected argument 'now'.");
    check_error("clearA extra", "clearA now\n",
                "<test>: line 1, column 8: unexpected argument 'now'.");
    check_error("parse stops at first error", "setA a\nbogus\ndistance\n",
                "<test>: line 2, column 1: unknown command 'bogus'.");
    {
        static const char nul_command[] = {'f', 'r', 'o', 'b', 0, 'x', '\n'};
        static const char nul_message[] = "<test>: line 1, column 1: unknown command 'frob\0x'.";
        check_error_bytes("unknown command with NUL byte", nul_command, sizeof nul_command,
                          nul_message, sizeof nul_message - 1);
    }

    /* Successful parses, inspected through the executed output. */
    ed_result result;
    ed_buffer error;
    ed_buffer_init(&error);

    check("blank and comment lines", run_text("# c\n\n  \nsetA a\n\t# d\ndistance\n", &result,
                                              &error));
    check_string("blank and comment output", "1\n", buffer_text(&result.output));
    check_i64("blank and comment operations", 2, (int64_t)result.operations);
    ed_result_free(&result);

    check("setA without argument", run_text("setA abc\nsetA\nsetB def\nclearB\ndump\n", &result,
                                            &error));
    check_string("setA without argument output", "A:\nB:\ncosts: 1 1 1\n",
                 buffer_text(&result.output));
    check_size("setA without argument lenA", 0, result.len_a);
    check_size("setA without argument lenB", 0, result.len_b);
    ed_result_free(&result);

    check("clearA clearB via engine", run_text("setA abc\nsetB def\nclearA\ndump\nclearB\ndump\n",
                                               &result, &error));
    check_string("clearA clearB output",
                 "A:\nB: d e f\ncosts: 1 1 1\nA:\nB:\ncosts: 1 1 1\n",
                 buffer_text(&result.output));
    ed_result_free(&result);

    check("costs parsed via engine",
          run_text("setA kitten\nsetB sitting\ncosts 000 002 004\ndistance\ndump\n", &result,
                   &error));
    check_string("costs parsed output", "4\nA: k i t t e n\nB: s i t t i n g\ncosts: 0 2 4\n",
                 buffer_text(&result.output));
    ed_result_free(&result);

    check("costs max via engine",
          run_text("setA a\nsetB b\ncosts 1000000000 0 0\ndistance\n", &result, &error));
    check_string("costs max output", "0\n", buffer_text(&result.output));
    check_i64("costs max lastDistance", 0, result.last_distance);
    ed_result_free(&result);

    check("setA with token containing hash",
          run_text("setA #tag\nsetB #ta\ndistance\n", &result, &error));
    check_string("hash token distance", "1\n", buffer_text(&result.output));
    ed_result_free(&result);

    check("tabs separate tokens", run_text("setA\tab\nsetB\ta\rdistance\n", &result, &error));
    check_string("tabs distance", "1\n", buffer_text(&result.output));
    ed_result_free(&result);

    check("punctuation tokens",
          run_text("setA \"\"\nsetB -\ndistance\ndump\n", &result, &error));
    check_string("punctuation output", "2\nA: \" \"\nB: -\ncosts: 1 1 1\n",
                 buffer_text(&result.output));
    ed_result_free(&result);

    check("NUL token via engine", run_bytes("setA a\0b\nsetB a\0c\ndistance\n", 27, &result,
                                            &error));
    check_string("NUL token output", "1\n", buffer_text(&result.output));
    check_size("NUL token lenA", 3, result.len_a);
    ed_result_free(&result);

    ed_buffer_free(&error);
}

/* -- engine ---------------------------------------------------------------- */

static void engine_checks(void)
{
    ed_result result;
    ed_buffer error;
    ed_buffer_init(&error);

    check("kitten script",
          run_text("setA kitten\nsetB sitting\ndistance\nalign\nops\n", &result, &error));
    ed_buffer expected;
    ed_buffer_init(&expected);
    ed_buffer_append(&expected, "3\n");
    ed_buffer_append(&expected, KITTEN_ALIGN);
    ed_buffer_append(&expected, KITTEN_OPS);
    check_string("kitten script output", buffer_text(&expected), buffer_text(&result.output));
    check_i64("kitten script operations", 5, (int64_t)result.operations);
    check_i64("kitten script runs", 3, (int64_t)result.runs);
    check_i64("kitten script dpCells", 3 * 56, (int64_t)result.dp_cells);
    check_i64("kitten script comparisons", 3 * 42, (int64_t)result.comparisons);
    check_i64("kitten script matches", 12, (int64_t)result.matches);
    check_i64("kitten script substitutions", 6, (int64_t)result.substitutions);
    check_i64("kitten script deletions", 0, (int64_t)result.deletions);
    check_i64("kitten script insertions", 3, (int64_t)result.insertions);
    check("kitten script has last", result.has_last);
    check_i64("kitten script lastDistance", 3, result.last_distance);
    check_size("kitten script lenA", 6, result.len_a);
    check_size("kitten script lenB", 7, result.len_b);
    ed_buffer_free(&expected);
    ed_result_free(&result);

    check("empty script", run_text("", &result, &error));
    check_size("empty script output length", 0, result.output.length);
    check_i64("empty script operations", 0, (int64_t)result.operations);
    check_i64("empty script runs", 0, (int64_t)result.runs);
    check_i64("empty script dpCells", 0, (int64_t)result.dp_cells);
    check_i64("empty script comparisons", 0, (int64_t)result.comparisons);
    check("empty script no last", !result.has_last);
    check_size("empty script lenA", 0, result.len_a);
    check_size("empty script lenB", 0, result.len_b);
    ed_result_free(&result);

    check("clear resets via engine",
          run_text("setA ab\nsetB b\ncosts 2 3 4\ndistance\nclear\ndump\ndistance\n", &result,
                   &error));
    check_string("clear resets output", "3\nA:\nB:\ncosts: 1 1 1\n0\n",
                 buffer_text(&result.output));
    check_i64("clear resets operations", 7, (int64_t)result.operations);
    check_i64("clear resets runs", 2, (int64_t)result.runs);
    check_i64("clear resets dpCells", 7, (int64_t)result.dp_cells);
    check_i64("clear resets comparisons", 2, (int64_t)result.comparisons);
    check_i64("clear resets lastDistance", 0, result.last_distance);
    ed_result_free(&result);

    check("table command via engine", run_text("setA ab\nsetB b\ntable\n", &result, &error));
    check_string("table command output", "0: 0 1\n1(a): 1 1\n2(b): 2 1\n",
                 buffer_text(&result.output));
    check_i64("table command runs", 1, (int64_t)result.runs);
    check_i64("table command lastDistance", 1, result.last_distance);
    ed_result_free(&result);

    check("comments are not operations",
          run_text("# comment\n\n  setA a\n\t# another\ndistance\n", &result, &error));
    check_string("comments output", "1\n", buffer_text(&result.output));
    check_i64("comments operations", 2, (int64_t)result.operations);
    ed_result_free(&result);

    check("unicode script via engine",
          run_text("setA 안녕👋\nsetB 안녕-\ndistance\nops\ndump\n", &result, &error));
    check_string("unicode script output",
                 "1\n1: keep 안\n2: keep 녕\n3: replace 👋->-\nA: 안 녕 👋\nB: 안 녕 -\ncosts: 1 1 1\n",
                 buffer_text(&result.output));
    check_size("unicode script lenA", 3, result.len_a);
    check_size("unicode script lenB", 3, result.len_b);
    ed_result_free(&result);

    ed_buffer_free(&error);
}

/* -- reports --------------------------------------------------------------- */

static void report_checks(void)
{
    ed_result result;
    ed_buffer error;
    ed_buffer out;
    ed_buffer_init(&error);
    ed_buffer_init(&out);

    /* Empty result reports. */
    ed_result empty;
    memset(&empty, 0, sizeof empty);
    ed_buffer_init(&empty.output);
    check("render empty stats", ed_render_stats(&empty, &out));
    check_string("empty stats text",
                 "operations            0\n"
                 "runs                  0\n"
                 "dpCells               0\n"
                 "comparisons           0\n"
                 "matches               0\n"
                 "substitutions         0\n"
                 "deletions             0\n"
                 "insertions            0\n"
                 "lastDistance          -\n"
                 "lenA                  0\n"
                 "lenB                  0\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("render empty json", ed_render_json(&empty, &out));
    check_string("empty json text",
                 "{\n"
                 "  \"operations\": 0,\n"
                 "  \"runs\": 0,\n"
                 "  \"dpCells\": 0,\n"
                 "  \"comparisons\": 0,\n"
                 "  \"matches\": 0,\n"
                 "  \"substitutions\": 0,\n"
                 "  \"deletions\": 0,\n"
                 "  \"insertions\": 0,\n"
                 "  \"lastDistance\": null,\n"
                 "  \"lenA\": 0,\n"
                 "  \"lenB\": 0\n"
                 "}\n",
                 buffer_text(&out));
    buffer_reset(&out);
    ed_result_free(&empty);

    check("render stats run",
          run_text("setA kitten\nsetB sitting\ndistance\n", &result, &error));
    check("render stats ok", ed_render_stats(&result, &out));
    check_string("stats after run text",
                 "operations            3\n"
                 "runs                  1\n"
                 "dpCells               56\n"
                 "comparisons           42\n"
                 "matches               4\n"
                 "substitutions         2\n"
                 "deletions             0\n"
                 "insertions            1\n"
                 "lastDistance          3\n"
                 "lenA                  6\n"
                 "lenB                  7\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("render json ok", ed_render_json(&result, &out));
    check_string("json after run text",
                 "{\n"
                 "  \"operations\": 3,\n"
                 "  \"runs\": 1,\n"
                 "  \"dpCells\": 56,\n"
                 "  \"comparisons\": 42,\n"
                 "  \"matches\": 4,\n"
                 "  \"substitutions\": 2,\n"
                 "  \"deletions\": 0,\n"
                 "  \"insertions\": 1,\n"
                 "  \"lastDistance\": 3,\n"
                 "  \"lenA\": 6,\n"
                 "  \"lenB\": 7\n"
                 "}\n",
                 buffer_text(&out));
    buffer_reset(&out);
    ed_result_free(&result);

    /* Padding and large values. */
    check("stats padding run", run_text("setA ab\nsetB a\ndistance\n", &result, &error));
    check("render stats padding ok", ed_render_stats(&result, &out));
    {
        size_t lines = 0;
        size_t start = 0;
        bool good = true;
        for (size_t i = 0; i <= out.length; i++) {
            bool end = i == out.length || out.data[i] == '\n';
            if (end) {
                size_t len = i - start;
                if (i < out.length) {
                    if (len <= 22 || out.data[start + 20] != ' '
                        || out.data[start + 21] != ' ' || out.data[start + 22] == ' '
                        || out.data[start] == ' ') {
                        good = false;
                    }
                    lines++;
                }
                start = i + 1;
            }
        }
        check("stats rows padded to 20 columns", good && lines == 11);
    }
    buffer_reset(&out);
    ed_result_free(&result);

    check("stats large value run",
          run_text("setA abc\nsetB \ncosts 1 1000000000 1\ndistance\n", &result, &error));
    check("render stats large ok", ed_render_stats(&result, &out));
    check("stats large lastDistance",
          strstr(buffer_text(&out), "lastDistance          3000000000\n") != NULL);
    buffer_reset(&out);
    ed_result_free(&result);

    check("json after clear run",
          run_text("setA ab\nsetB a\ndistance\nclear\n", &result, &error));
    check("render json after clear ok", ed_render_json(&result, &out));
    check("json after clear null", strstr(buffer_text(&out), "  \"lastDistance\": null,\n") != NULL);
    check("json after clear runs kept", strstr(buffer_text(&out), "  \"runs\": 1,\n") != NULL);
    buffer_reset(&out);
    ed_result_free(&result);

    ed_buffer_free(&out);
    ed_buffer_free(&error);
}

/* -- main ------------------------------------------------------------------ */

int main(void)
{
    helper_checks();
    distance_checks();
    alignment_checks();
    tiebreak_checks();
    state_counter_checks();
    limit_checks();
    randomized_checks();
    source_checks();
    parser_checks();
    engine_checks();
    report_checks();

    if (checks_failed == 0) {
        printf("%d checks passed\n", checks_run);
        return 0;
    }
    printf("%d checks run, %d failed\n", checks_run, checks_failed);
    return 1;
}
