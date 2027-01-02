/*
 * Day 21 — tests for strict UTF-8 decoding, line splitting, parsing, the
 * interval scheduler (hand-written merge sort, greedy schedule, weighted DP,
 * merge), the engine and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "intervalops.h"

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

static void check_message(const char *name, const char *expected, const iv_buffer *error)
{
    check_bytes(name, expected, strlen(expected), error->data == NULL ? "" : error->data,
                error->length);
}

static const char *buffer_text(const iv_buffer *buffer)
{
    return buffer->data == NULL ? "" : buffer->data;
}

static void buffer_reset(iv_buffer *buffer)
{
    buffer->length = 0;
    if (buffer->data != NULL) {
        buffer->data[0] = '\0';
    }
}

/* Runs a script through decode, parse and execute. */
static bool run_bytes(const char *data, size_t length, iv_result *result, iv_buffer *error)
{
    iv_source source;
    if (!iv_source_from_bytes((const unsigned char *)data, length, "<test>", &source, error)) {
        return false;
    }
    iv_program program;
    if (!iv_parse_source(&source, &program, error)) {
        iv_program_free(&program);
        iv_source_free(&source);
        return false;
    }
    bool ok = iv_execute(&source, &program, result, error);
    iv_program_free(&program);
    iv_source_free(&source);
    return ok;
}

static bool run_text(const char *text, iv_result *result, iv_buffer *error)
{
    return run_bytes(text, strlen(text), result, error);
}

/* Runs a script that must succeed and returns its output (borrowed). */
static bool scheduler_add_text(iv_scheduler *scheduler, const char *name, int64_t start,
                               int64_t end, int64_t weight)
{
    iv_slice slice = {name, strlen(name)};
    iv_buffer message;
    iv_buffer_init(&message);
    bool ok = iv_scheduler_add(scheduler, slice, start, end, weight, &message);
    iv_buffer_free(&message);
    return ok;
}

/* -- reference implementations ------------------------------------------ */

static int compare_finish_ref(const void *left, const void *right)
{
    const iv_interval *a = left;
    const iv_interval *b = right;
    if (a->end != b->end) {
        return a->end < b->end ? -1 : 1;
    }
    if (a->start != b->start) {
        return a->start < b->start ? -1 : 1;
    }
    iv_slice la = {a->name, a->name_len};
    iv_slice lb = {b->name, b->name_len};
    return iv_slice_compare(la, lb);
}

static int compare_start_ref(const void *left, const void *right)
{
    const iv_interval *a = left;
    const iv_interval *b = right;
    if (a->start != b->start) {
        return a->start < b->start ? -1 : 1;
    }
    if (a->end != b->end) {
        return a->end < b->end ? -1 : 1;
    }
    iv_slice la = {a->name, a->name_len};
    iv_slice lb = {b->name, b->name_len};
    return iv_slice_compare(la, lb);
}

static bool compatible_subset(const iv_interval *items, size_t n, unsigned mask)
{
    iv_interval chosen[16];
    size_t count = 0;
    for (size_t i = 0; i < n; i++) {
        if (mask & (1u << i)) {
            chosen[count++] = items[i];
        }
    }
    if (count > 1) {
        qsort(chosen, count, sizeof chosen[0], compare_start_ref);
    }
    bool have = false;
    int64_t last_end = 0;
    for (size_t i = 0; i < count; i++) {
        if (have && chosen[i].start < last_end) {
            return false;
        }
        last_end = chosen[i].end;
        have = true;
    }
    return true;
}

static int brute_max_count(const iv_interval *items, size_t n)
{
    int best = 0;
    for (unsigned mask = 0; mask < (1u << n); mask++) {
        if (!compatible_subset(items, n, mask)) {
            continue;
        }
        int count = 0;
        for (size_t i = 0; i < n; i++) {
            if (mask & (1u << i)) {
                count++;
            }
        }
        if (count > best) {
            best = count;
        }
    }
    return best;
}

static int64_t brute_max_weight(const iv_interval *items, size_t n)
{
    int64_t best = 0;
    for (unsigned mask = 0; mask < (1u << n); mask++) {
        if (!compatible_subset(items, n, mask)) {
            continue;
        }
        int64_t total = 0;
        for (size_t i = 0; i < n; i++) {
            if (mask & (1u << i)) {
                total += items[i].weight;
            }
        }
        if (total > best) {
            best = total;
        }
    }
    return best;
}

static int64_t ref_best(int k, const iv_interval *ordered, const int64_t *pred, int64_t *memo)
{
    if (k == 0) {
        return 0;
    }
    if (memo[k] >= 0) {
        return memo[k];
    }
    int i = k - 1;
    int64_t take = ref_best((int)(pred[i] + 1), ordered, pred, memo) + ordered[i].weight;
    int64_t skip = ref_best(k - 1, ordered, pred, memo);
    memo[k] = take > skip ? take : skip;
    return memo[k];
}

/* Appends the finish-order names of the recursive reference's chosen set. */
static void ref_weighted_names(iv_buffer *out, const iv_interval *ordered, size_t n,
                               const int64_t *pred, int64_t *memo, size_t *out_count)
{
    int selected[32];
    int count = 0;
    int k = (int)n;
    while (k > 0) {
        int i = k - 1;
        int64_t take = ref_best((int)(pred[i] + 1), ordered, pred, memo) + ordered[i].weight;
        if (take > ref_best(k - 1, ordered, pred, memo)) {
            selected[count++] = i;
            k = (int)(pred[i] + 1);
        } else {
            k--;
        }
    }
    (void)iv_buffer_append_char(out, '[');
    for (int index = count - 1; index >= 0; index--) {
        const iv_interval *item = &ordered[selected[index]];
        if (index != count - 1) {
            (void)iv_buffer_append(out, ", ");
        }
        (void)iv_buffer_append_n(out, item->name, item->name_len);
    }
    (void)iv_buffer_append_char(out, ']');
    *out_count = (size_t)count;
}

/* -- source tests --------------------------------------------------------- */

static void source_tests(void)
{
    iv_source source;
    iv_buffer error;
    iv_buffer_init(&error);

    check("decode plain", iv_source_from_bytes((const unsigned char *)"dump\n", 5, "x",
                                               &source, &error));
    check_size("decode plain len", 5, source.text_len);
    check_string("decode plain text", "dump\n", source.text);
    check_size("split one line", 1, source.line_count);
    iv_source_free(&source);

    const unsigned char korean[] = "한글👍\n";
    check("decode unicode", iv_source_from_bytes(korean, sizeof korean - 1, "x", &source,
                                                 &error));
    check_string("decode unicode text", "한글👍\n", source.text);
    iv_source_free(&source);

    const unsigned char bom[] = {0xEF, 0xBB, 0xBF, 'd', 'u', 'm', 'p', '\n'};
    check("bom dropped", iv_source_from_bytes(bom, sizeof bom, "x", &source, &error));
    check_string("bom dropped text", "dump\n", source.text);
    iv_source_free(&source);

    const unsigned char double_bom[] = {0xEF, 0xBB, 0xBF, 0xEF, 0xBB, 0xBF, 'd'};
    check("double bom", iv_source_from_bytes(double_bom, sizeof double_bom, "x", &source,
                                             &error));
    check_bytes("double bom keeps one", "\xEF\xBB\xBF" "d", 4, source.text, source.text_len);
    iv_source_free(&source);

    const unsigned char invalid[] = {'d', 'u', 'm', 'p', '\n', 0xFF};
    check("invalid utf8", !iv_source_from_bytes(invalid, sizeof invalid, "s.iv", &source,
                                                &error));
    check_message("invalid utf8 message", "'s.iv' is not valid UTF-8 (byte offset 5).", &error);

    const unsigned char truncated[] = {0xEA, 0xB0, 0x80, 0xEA, 0xB0};
    check("truncated utf8", !iv_source_from_bytes(truncated, sizeof truncated, "f", &source,
                                                  &error));
    check_message("truncated utf8 offset", "'f' is not valid UTF-8 (byte offset 3).", &error);

    check("lines lf crlf bare cr", iv_source_from_bytes(
              (const unsigned char *)"a\nb\r\nc\rd", 8, "x", &source, &error));
    check_size("lines mixed count", 4, source.line_count);
    check("lines mixed values", source.lines[0].len == 1 && source.lines[0].ptr[0] == 'a'
                                  && source.lines[1].len == 1 && source.lines[1].ptr[0] == 'b'
                                  && source.lines[2].len == 1 && source.lines[2].ptr[0] == 'c'
                                  && source.lines[3].len == 1 && source.lines[3].ptr[0] == 'd');
    iv_source_free(&source);

    check("lines empty", iv_source_from_bytes((const unsigned char *)"", 0, "x", &source,
                                               &error));
    check_size("lines empty count", 0, source.line_count);
    iv_source_free(&source);

    check("lines trailing", iv_source_from_bytes((const unsigned char *)"a\r\n", 3, "x",
                                                 &source, &error));
    check_size("lines trailing count", 1, source.line_count);
    iv_source_free(&source);

    check("lines blanks kept", iv_source_from_bytes((const unsigned char *)"\n\na\n\n", 5, "x",
                                                    &source, &error));
    check_size("lines blanks count", 4, source.line_count);
    iv_source_free(&source);

    iv_buffer_free(&error);
}

/* -- parser tests --------------------------------------------------------- */

static bool parse_one_error(const char *line, size_t *column, char *message, size_t message_len)
{
    iv_source source;
    iv_program program;
    iv_buffer error;
    iv_buffer_init(&error);
    if (!iv_source_from_bytes((const unsigned char *)line, strlen(line), "s.iv", &source,
                              &error)) {
        snprintf(message, message_len, "(input error) %s", buffer_text(&error));
        iv_buffer_free(&error);
        return false;
    }
    bool ok = iv_parse_source(&source, &program, &error);
    bool has_error = !ok;
    if (has_error) {
        const char *text = buffer_text(&error);
        const char *prefix_end = strstr(text, ": line ");
        const char *column_marker = strstr(text, ", column ");
        const char *message_start = strstr(text, ": ");
        if (prefix_end != NULL && column_marker != NULL && message_start != NULL) {
            /* Locate the ": " that starts the message (after ", column M"). */
            const char *scan = column_marker + 2;
            while (*scan != '\0' && *scan != ':') {
                scan++;
            }
            if (*scan == ':') {
                scan += 2;
            }
            snprintf(message, message_len, "%s", scan);
        } else {
            snprintf(message, message_len, "%s", text);
        }
        if (column_marker != NULL) {
            *column = (size_t)strtoull(column_marker + 9, NULL, 10);
        } else {
            *column = 0;
        }
    }
    if (ok) {
        iv_program_free(&program);
    }
    iv_source_free(&source);
    iv_buffer_free(&error);
    return has_error;
}

static void expect_parse_error(const char *name, const char *line, size_t column,
                               const char *message)
{
    size_t actual_column = 0;
    char actual[1024];
    actual[0] = '\0';
    bool failed = parse_one_error(line, &actual_column, actual, sizeof actual);
    check(name, failed);
    if (failed) {
        char label[256];
        snprintf(label, sizeof label, "%s column", name);
        check_size(label, column, actual_column);
        snprintf(label, sizeof label, "%s message", name);
        check_string(label, message, actual);
    }
}

static void parser_tests(void)
{
    iv_source source;
    iv_program program;
    iv_buffer error;
    iv_buffer_init(&error);

    /* Blank and comment lines produce no ops. */
    {
        const char *blank = "\n   \t \n# c\n  \t# d\n#\nclear\n";
        check("parse blank/comment", iv_source_from_bytes(
                  (const unsigned char *)blank, strlen(blank), "x", &source, &error));
    }
    check("parse blank/comment ok", iv_parse_source(&source, &program, &error));
    check_size("parse blank/comment count", 1, program.count);
    check_int("parse blank/comment kind", IV_CLEAR, (int)program.ops[0].kind);
    iv_program_free(&program);
    iv_source_free(&source);

    /* add with default and explicit weight, leading zeros, max values. */
    {
        const char *adds =
            "add a 1 4\n  \tadd  alpha\t2   9\t0 \n"
            "add a 007 0010 0003\nadd m 0 9223372036854775807 9223372036854775807\n";
        check("parse add", iv_source_from_bytes((const unsigned char *)adds, strlen(adds), "x",
                                                &source, &error));
    }
    check("parse add ok", iv_parse_source(&source, &program, &error));
    check_size("parse add count", 4, program.count);
    check_string("parse add name", "a", program.ops[0].name.len == 1 && program.ops[0].name.ptr[0] == 'a' ? "a" : "?");
    check_i64("parse add start", 1, program.ops[0].start);
    check_i64("parse add end", 4, program.ops[0].end);
    check_i64("parse add default weight", 1, program.ops[0].weight);
    check_size("parse add column", 1, program.ops[0].column);
    check_string("parse add tab name", "alpha", program.ops[1].name.len == 5 && memcmp(program.ops[1].name.ptr, "alpha", 5) == 0 ? "alpha" : "?");
    check_i64("parse add tab weight", 0, program.ops[1].weight);
    check_size("parse add tab column", 4, program.ops[1].column);
    check_i64("parse add zeros start", 7, program.ops[2].start);
    check_i64("parse add zeros end", 10, program.ops[2].end);
    check_i64("parse add zeros weight", 3, program.ops[2].weight);
    check_i64("parse add max end", IV_MAX_VALUE, program.ops[3].end);
    check_i64("parse add max weight", IV_MAX_VALUE, program.ops[3].weight);
    iv_program_free(&program);
    iv_source_free(&source);

    /* remove, schedule, weighted, merge, dump, clear parse back to back. */
    {
        iv_source s;
        iv_program p;
        iv_buffer e;
        iv_buffer_init(&e);
        const char *all = "remove a\nschedule\nweighted\nmerge\ndump\nclear\n";
        check("parse all commands src", iv_source_from_bytes((const unsigned char *)all,
                                                             strlen(all), "x", &s, &e));
        check("parse all commands ok", iv_parse_source(&s, &p, &e));
        check_size("parse all commands count", 6, p.count);
        check_int("parse all commands remove", IV_REMOVE, (int)p.ops[0].kind);
        check_int("parse all commands schedule", IV_SCHEDULE, (int)p.ops[1].kind);
        check_int("parse all commands weighted", IV_WEIGHTED, (int)p.ops[2].kind);
        check_int("parse all commands merge", IV_MERGE, (int)p.ops[3].kind);
        check_int("parse all commands dump", IV_DUMP, (int)p.ops[4].kind);
        check_int("parse all commands clear", IV_CLEAR, (int)p.ops[5].kind);
        iv_program_free(&p);
        iv_source_free(&s);
        iv_buffer_free(&e);
    }
    iv_buffer_free(&error);
    iv_buffer_init(&error);

    /* Hash inside a token is part of the name. */
    iv_buffer_init(&error);
    check("parse hash name", iv_source_from_bytes((const unsigned char *)"add a#b 1 2", 11,
                                                  "x", &source, &error));
    check("parse hash name ok", iv_parse_source(&source, &program, &error));
    check_string("parse hash name kept", "a#b", program.ops[0].name.len == 3
                                                    && memcmp(program.ops[0].name.ptr, "a#b", 3) == 0
                                                ? "a#b" : "?");
    iv_program_free(&program);
    iv_source_free(&source);
    iv_buffer_free(&error);

    expect_parse_error("unknown command", "frobnicate", 1, "unknown command 'frobnicate'.");
    expect_parse_error("unknown command blank prefix", "  solve #tag", 3,
                       "unknown command 'solve'.");
    expect_parse_error("add missing all", "add", 4, "add requires 3 arguments.");
    expect_parse_error("add missing two", "add a", 4, "add requires 3 arguments.");
    expect_parse_error("add missing one", "add a 1", 4, "add requires 3 arguments.");
    expect_parse_error("add too many", "add a 1 2 3 4", 13, "unexpected argument '4'.");
    expect_parse_error("remove missing", "remove", 7, "remove requires an argument.");
    expect_parse_error("remove extra", "remove a b", 10, "unexpected argument 'b'.");
    expect_parse_error("schedule extra", "schedule x", 10, "unexpected argument 'x'.");
    expect_parse_error("weighted extra", "weighted x", 10, "unexpected argument 'x'.");
    expect_parse_error("merge extra", "merge x", 7, "unexpected argument 'x'.");
    expect_parse_error("dump extra", "dump x", 6, "unexpected argument 'x'.");
    expect_parse_error("clear extra", "clear x", 7, "unexpected argument 'x'.");
    expect_parse_error("start negative", "add a -1 4", 7,
                       "invalid start '-1': expected a non-negative integer.");
    expect_parse_error("start plus", "add a +1 4", 7,
                       "invalid start '+1': expected a non-negative integer.");
    expect_parse_error("end decimal", "add a 1 4.0", 9,
                       "invalid end '4.0': expected a non-negative integer.");
    expect_parse_error("weight text", "add a 1 4 abc", 11,
                       "invalid weight 'abc': expected a non-negative integer.");
    expect_parse_error("start exceeds", "add a 9223372036854775808 9223372036854775809", 7,
                       "invalid start '9223372036854775808': exceeds 9223372036854775807.");
    expect_parse_error("end exceeds", "add a 1 99999999999999999999999", 9,
                       "invalid end '99999999999999999999999': exceeds 9223372036854775807.");
    expect_parse_error("weight exceeds", "add a 1 4 9223372036854775808", 11,
                       "invalid weight '9223372036854775808': exceeds 9223372036854775807.");
    expect_parse_error("start equals end", "add a 5 5", 9,
                       "invalid interval: start 5 must be less than end 5.");
    expect_parse_error("start greater", "add a 05 003", 10,
                       "invalid interval: start 5 must be less than end 3.");
    expect_parse_error("relation after weight", "add a 5 3 bad", 11,
                       "invalid weight 'bad': expected a non-negative integer.");
    expect_parse_error("columns code points", "add 한글이름 1 2 3 4", 16,
                       "unexpected argument '4'.");
    expect_parse_error("columns emoji", "add 👍 1 x", 9,
                       "invalid end 'x': expected a non-negative integer.");
    expect_parse_error("tab column", "\tadd\ta\tx\t4", 8,
                       "invalid start 'x': expected a non-negative integer.");

    /* NUL name parse success is checked without error. */
    {
        iv_buffer_init(&error);
        const char data[] = {'a', 'd', 'd', ' ', 'a', '\0', '#', 'b', ' ', '1', ' ', '2'};
        check("parse nul name ok", iv_source_from_bytes((const unsigned char *)data,
                                                        sizeof data, "x", &source, &error));
        check("parse nul name parse", iv_parse_source(&source, &program, &error));
        check_size("parse nul name len", 4, program.ops[0].name.len);
        iv_program_free(&program);
        iv_source_free(&source);
    }

    /* First error stops the parse. */
    {
        iv_source s;
        iv_program p;
        iv_buffer e;
        iv_buffer_init(&e);
        check("parse first error src", iv_source_from_bytes(
                  (const unsigned char *)"add a 1 2\nschedule extra\nbogus\n", 36, "x", &s, &e));
        check("parse first error", !iv_parse_source(&s, &p, &e));
        check("parse first error line 2", strstr(buffer_text(&e), ": line 2, column 10: unexpected argument 'extra'.") != NULL);
        iv_source_free(&s);
        iv_buffer_free(&e);
    }

    /* Empty script. */
    {
        iv_program p;
        iv_buffer e;
        iv_buffer_init(&e);
        check("parse empty src", iv_source_from_bytes((const unsigned char *)"", 0, "x",
                                                      &source, &e));
        check("parse empty ok", iv_parse_source(&source, &p, &e));
        check_size("parse empty count", 0, p.count);
        iv_program_free(&p);
        iv_source_free(&source);
        iv_buffer_free(&e);
    }

    (void)parse_one_error;
    (void)program;
}

/* -- catalog tests -------------------------------------------------------- */

static void catalog_tests(void)
{
    iv_scheduler scheduler;
    iv_buffer message;
    iv_buffer out;
    iv_buffer_init(&message);
    iv_buffer_init(&out);
    iv_scheduler_init(&scheduler);

    check("catalog add a", scheduler_add_text(&scheduler, "b", 1, 2, 1));
    check("catalog add b", scheduler_add_text(&scheduler, "a", 3, 4, 2));
    check("catalog add emoji", scheduler_add_text(&scheduler, "\xF0\x9F\x91\x8B", 5, 6, 1));
    check("catalog add U+E000", scheduler_add_text(&scheduler, "\xEE\x80\x80", 7, 8, 1));
    check("catalog add korean", scheduler_add_text(&scheduler, "한글", 9, 10, 0));
    check("catalog dump ok", iv_scheduler_dump(&scheduler, &out));
    check_string("catalog dump code point order",
                 "a: [3, 4) w=2\n"
                 "b: [1, 2) w=1\n"
                 "한글: [9, 10) w=0\n"
                 "\xEE\x80\x80: [7, 8) w=1\n"
                 "\xF0\x9F\x91\x8B: [5, 6) w=1\n",
                 buffer_text(&out));
    buffer_reset(&out);

    iv_slice name_a = {"a", 1};
    check("catalog duplicate fails", !iv_scheduler_add(&scheduler, name_a, 5, 6, 1, &message));
    check_string("catalog duplicate message", "interval 'a' already exists.",
                 buffer_text(&message));
    check_size("catalog duplicate adds unchanged", 5, scheduler.adds);
    check_size("catalog duplicate count", 5, scheduler.count);

    iv_slice ghost = {"ghost", 5};
    check("catalog remove missing", !iv_scheduler_remove(&scheduler, ghost, &message));
    check_string("catalog missing message", "interval 'ghost' does not exist.",
                 buffer_text(&message));
    check_size("catalog missing removes unchanged", 0, scheduler.removes);

    check("catalog dump before remove", iv_scheduler_dump(&scheduler, &out));
    buffer_reset(&out);
    check("catalog remove a", iv_scheduler_remove(&scheduler, name_a, &message));
    check_size("catalog remove count", 4, scheduler.count);
    check_size("catalog removes", 1, scheduler.removes);
    check("catalog dump after remove", iv_scheduler_dump(&scheduler, &out));
    check("catalog dump no a", strstr(buffer_text(&out), "a: [3, 4)") == NULL);
    buffer_reset(&out);

    /* NUL name is length-delimited. */
    iv_slice nul_name = {"a\0b", 3};
    check("catalog add nul name", iv_scheduler_add(&scheduler, nul_name, 11, 12, 1, &message));
    check("catalog dump nul", iv_scheduler_dump(&scheduler, &out));
    check("catalog dump nul prefix", out.length > 18
              && memcmp(buffer_text(&out), "a\0b: [11, 12) w=1\n", 18) == 0);
    buffer_reset(&out);

    iv_scheduler_clear(&scheduler);
    check_size("catalog clear count", 0, scheduler.count);
    check_size("catalog clear keeps adds", 6, scheduler.adds);
    check("catalog dump empty ok", iv_scheduler_dump(&scheduler, &out));
    check_size("catalog dump empty len", 0, out.length);

    iv_scheduler_free(&scheduler);
    iv_buffer_free(&message);
    iv_buffer_free(&out);
}

/* -- scheduler tests ------------------------------------------------------ */

static void schedule_tests(void)
{
    iv_scheduler scheduler;
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 4, 1);
    scheduler_add_text(&scheduler, "b", 3, 5, 1);
    scheduler_add_text(&scheduler, "c", 0, 6, 1);
    scheduler_add_text(&scheduler, "d", 5, 7, 1);
    scheduler_add_text(&scheduler, "e", 3, 9, 1);
    scheduler_add_text(&scheduler, "f", 5, 9, 1);
    scheduler_add_text(&scheduler, "g", 6, 10, 1);
    scheduler_add_text(&scheduler, "h", 8, 11, 1);
    scheduler_add_text(&scheduler, "i", 8, 12, 1);
    scheduler_add_text(&scheduler, "j", 2, 14, 1);
    scheduler_add_text(&scheduler, "k", 12, 16, 1);
    iv_buffer out;
    iv_buffer message;
    iv_buffer_init(&out);
    iv_buffer_init(&message);

    check("schedule clrs", iv_scheduler_schedule(&scheduler, &out, &message));
    check_string("schedule clrs output", "[a, d, h, k] (count=4)\n", buffer_text(&out));
    check_size("schedule last count", 4, scheduler.last_schedule_count);
    check_size("schedule schedules", 1, scheduler.schedules);
    check_size("schedule sorts", 1, scheduler.sorts);
    check_u64("schedule comparisons", 23, scheduler.comparisons);
    buffer_reset(&out);
    check("sample weighted", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("sample weighted output", "[a, d, h, k] = 4 (count=4)\n", buffer_text(&out));
    check_u64("weighted cumulative comparisons", 46, scheduler.comparisons);
    buffer_reset(&out);
    check("sample merge", iv_scheduler_merge(&scheduler, &out, &message));
    check_string("sample merge output", "[0, 16)\n", buffer_text(&out));
    check_u64("merge cumulative comparisons", 72, scheduler.comparisons);
    iv_scheduler_free(&scheduler);

    /* Empty. */
    iv_scheduler_init(&scheduler);
    buffer_reset(&out);
    check("schedule empty", iv_scheduler_schedule(&scheduler, &out, &message));
    check_string("schedule empty output", "[] (count=0)\n", buffer_text(&out));
    check_size("schedule empty last count", 0, scheduler.last_schedule_count);
    check_u64("schedule empty comparisons", 0, scheduler.comparisons);
    iv_scheduler_free(&scheduler);

    /* Default weight 1 and touching compatibility. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 3, 1);
    scheduler_add_text(&scheduler, "b", 3, 5, 1);
    buffer_reset(&out);
    check("schedule touching", iv_scheduler_schedule(&scheduler, &out, &message));
    check_string("schedule touching output", "[a, b] (count=2)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    /* Tie-breaks: same end by start, then by name. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "x", 2, 5, 1);
    scheduler_add_text(&scheduler, "y", 1, 5, 1);
    buffer_reset(&out);
    check("schedule tie start", iv_scheduler_schedule(&scheduler, &out, &message));
    check_string("schedule tie start output", "[y] (count=1)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "b", 1, 5, 1);
    scheduler_add_text(&scheduler, "a", 1, 5, 1);
    buffer_reset(&out);
    check("schedule tie name", iv_scheduler_schedule(&scheduler, &out, &message));
    check_string("schedule tie name output", "[a] (count=1)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    /* Nested short intervals win over the container. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "long", 0, 10, 1);
    scheduler_add_text(&scheduler, "short", 2, 3, 1);
    scheduler_add_text(&scheduler, "next", 3, 4, 1);
    buffer_reset(&out);
    check("schedule nested", iv_scheduler_schedule(&scheduler, &out, &message));
    check_string("schedule nested output", "[short, next] (count=2)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    /* Known comparison counts from the name-ordered catalog. */    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 2, 1);
    scheduler_add_text(&scheduler, "b", 2, 3, 1);
    scheduler_add_text(&scheduler, "c", 3, 4, 1);
    scheduler_add_text(&scheduler, "d", 4, 5, 1);
    buffer_reset(&out);
    check("schedule sorted", iv_scheduler_schedule(&scheduler, &out, &message));
    check_u64("schedule sorted comparisons 4", 4, scheduler.comparisons);
    check_string("schedule sorted output", "[a, b, c, d] (count=4)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 4, 5, 1);
    scheduler_add_text(&scheduler, "b", 3, 4, 1);
    scheduler_add_text(&scheduler, "c", 2, 3, 1);
    scheduler_add_text(&scheduler, "d", 1, 2, 1);
    buffer_reset(&out);
    check("schedule reverse", iv_scheduler_schedule(&scheduler, &out, &message));
    check_u64("schedule reverse comparisons 4", 4, scheduler.comparisons);
    check_string("schedule reverse output", "[d, c, b, a] (count=4)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 2, 3, 1);
    scheduler_add_text(&scheduler, "b", 4, 5, 1);
    scheduler_add_text(&scheduler, "c", 1, 2, 1);
    scheduler_add_text(&scheduler, "d", 3, 4, 1);
    buffer_reset(&out);
    check("schedule mixed", iv_scheduler_schedule(&scheduler, &out, &message));
    check_u64("schedule mixed comparisons 5", 5, scheduler.comparisons);
    check_string("schedule mixed output", "[c, a, d, b] (count=4)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_free(&scheduler);
    iv_buffer_free(&out);
    iv_buffer_free(&message);
}

static void weighted_tests(void)
{
    iv_scheduler scheduler;
    iv_buffer out;
    iv_buffer message;
    iv_buffer_init(&out);
    iv_buffer_init(&message);

    /* Empty. */
    iv_scheduler_init(&scheduler);
    check("weighted empty", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted empty output", "[] = 0 (count=0)\n", buffer_text(&out));
    check("weighted empty has last", scheduler.has_last_weighted_value);
    check_i64("weighted empty last", 0, scheduler.last_weighted_value);
    check_size("weighted empty weighteds", 1, scheduler.weighteds);
    check_u64("weighted empty comparisons", 0, scheduler.comparisons);
    iv_scheduler_free(&scheduler);

    /* Single and classic example. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 0, 5, 7);
    buffer_reset(&out);
    check("weighted single", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted single output", "[a] = 7 (count=1)\n", buffer_text(&out));
    check_i64("weighted single last", 7, scheduler.last_weighted_value);
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 3, 3);
    scheduler_add_text(&scheduler, "b", 2, 5, 4);
    scheduler_add_text(&scheduler, "c", 3, 6, 2);
    scheduler_add_text(&scheduler, "d", 5, 8, 5);
    buffer_reset(&out);
    check("weighted classic", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted classic output", "[b, d] = 9 (count=2)\n", buffer_text(&out));
    check_i64("weighted classic last", 9, scheduler.last_weighted_value);
    check_size("weighted classic sorts", 1, scheduler.sorts);
    iv_scheduler_free(&scheduler);

    /* Prefer-skip tie. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 3, 1);
    scheduler_add_text(&scheduler, "b", 2, 4, 1);
    buffer_reset(&out);
    check("weighted tie", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted tie prefers skip", "[a] = 1 (count=1)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    /* Zero weights. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 3, 0);
    scheduler_add_text(&scheduler, "b", 3, 5, 0);
    buffer_reset(&out);
    check("weighted zero weights", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted zero weights output", "[] = 0 (count=0)\n", buffer_text(&out));
    check_i64("weighted zero weights last", 0, scheduler.last_weighted_value);
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 3, 0);
    scheduler_add_text(&scheduler, "b", 3, 5, 2);
    buffer_reset(&out);
    check("weighted zero weight skip", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted zero weight skip output", "[b] = 2 (count=1)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    /* Touching compatible; nested. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 3, 2);
    scheduler_add_text(&scheduler, "b", 3, 5, 3);
    buffer_reset(&out);
    check("weighted touching", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted touching output", "[a, b] = 5 (count=2)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "outer", 0, 10, 5);
    scheduler_add_text(&scheduler, "inner1", 1, 4, 3);
    scheduler_add_text(&scheduler, "inner2", 4, 9, 3);
    buffer_reset(&out);
    check("weighted nested", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted nested inner", "[inner1, inner2] = 6 (count=2)\n",
                 buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "outer", 0, 10, 7);
    scheduler_add_text(&scheduler, "inner1", 1, 4, 3);
    scheduler_add_text(&scheduler, "inner2", 4, 9, 3);
    buffer_reset(&out);
    check("weighted nested outer", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted nested outer output", "[outer] = 7 (count=1)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    /* Max weight and exact boundary. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 0, 1, IV_MAX_VALUE);
    buffer_reset(&out);
    check("weighted max", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted max output", "[a] = 9223372036854775807 (count=1)\n",
                 buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 0, 1, IV_MAX_VALUE - 1);
    scheduler_add_text(&scheduler, "b", 1, 2, 1);
    buffer_reset(&out);
    check("weighted boundary", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted boundary output", "[a, b] = 9223372036854775807 (count=2)\n",
                 buffer_text(&out));
    iv_scheduler_free(&scheduler);

    /* Overflow names the interval and changes no counter. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 0, 1, IV_MAX_VALUE);
    scheduler_add_text(&scheduler, "b", 1, 2, 1);
    buffer_reset(&out);
    check("weighted overflow fails", !iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted overflow message", "weight overflow on interval 'b'.",
                 buffer_text(&message));
    check_size("weighted overflow weighteds", 0, scheduler.weighteds);
    check_size("weighted overflow sorts", 0, scheduler.sorts);
    check_u64("weighted overflow comparisons", 0, scheduler.comparisons);
    check("weighted overflow no last", !scheduler.has_last_weighted_value);
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 0, 1, 5);
    buffer_reset(&out);
    check("weighted before overflow", iv_scheduler_weighted(&scheduler, &out, &message));
    check_i64("weighted before overflow last", 5, scheduler.last_weighted_value);
    buffer_reset(&out);
    scheduler_add_text(&scheduler, "b", 1, 2, IV_MAX_VALUE);
    check("weighted overflow after", !iv_scheduler_weighted(&scheduler, &out, &message));
    check_size("weighted overflow after weighteds", 1, scheduler.weighteds);
    check("weighted overflow after resets last", !scheduler.has_last_weighted_value);
    iv_scheduler_free(&scheduler);

    /* Prefer-skip chain. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 0, 5, 10);
    scheduler_add_text(&scheduler, "b", 0, 2, 10);
    scheduler_add_text(&scheduler, "c", 2, 5, 10);
    buffer_reset(&out);
    check("weighted chain", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted chain output", "[b, c] = 20 (count=2)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    /* Nine touching intervals: binary-search predecessor chain. */
    iv_scheduler_init(&scheduler);
    char name[8];
    for (int i = 0; i < 9; i++) {
        snprintf(name, sizeof name, "i%d", i);
        scheduler_add_text(&scheduler, name, i * 2, i * 2 + 2, i + 1);
    }
    buffer_reset(&out);
    check("weighted chain nine", iv_scheduler_weighted(&scheduler, &out, &message));
    check_string("weighted chain nine output",
                 "[i0, i1, i2, i3, i4, i5, i6, i7, i8] = 45 (count=9)\n",
                 buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_buffer_free(&out);
    iv_buffer_free(&message);
}

static void merge_tests(void)
{
    iv_scheduler scheduler;
    iv_buffer out;
    iv_buffer message;
    iv_buffer_init(&out);
    iv_buffer_init(&message);

    iv_scheduler_init(&scheduler);
    check("merge empty", iv_scheduler_merge(&scheduler, &out, &message));
    check_size("merge empty len", 0, out.length);
    check_size("merge empty merges", 1, scheduler.merges);
    check_size("merge empty sorts", 1, scheduler.sorts);
    check_u64("merge empty comparisons", 0, scheduler.comparisons);
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 4, 9, 1);
    buffer_reset(&out);
    check("merge single", iv_scheduler_merge(&scheduler, &out, &message));
    check_string("merge single output", "[4, 9)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 3, 1);
    scheduler_add_text(&scheduler, "b", 3, 5, 1);
    buffer_reset(&out);
    check("merge touching", iv_scheduler_merge(&scheduler, &out, &message));
    check_string("merge touching output", "[1, 5)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 5, 1);
    scheduler_add_text(&scheduler, "b", 3, 8, 1);
    buffer_reset(&out);
    check("merge overlap", iv_scheduler_merge(&scheduler, &out, &message));
    check_string("merge overlap output", "[1, 8)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 10, 1);
    scheduler_add_text(&scheduler, "b", 2, 3, 1);
    scheduler_add_text(&scheduler, "c", 4, 5, 1);
    buffer_reset(&out);
    check("merge nested", iv_scheduler_merge(&scheduler, &out, &message));
    check_string("merge nested output", "[1, 10)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 5, 7, 1);
    scheduler_add_text(&scheduler, "b", 1, 3, 1);
    scheduler_add_text(&scheduler, "c", 3, 4, 1);
    buffer_reset(&out);
    check("merge disjoint", iv_scheduler_merge(&scheduler, &out, &message));
    check_string("merge disjoint output", "[1, 4)\n[5, 7)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 3, 1);
    scheduler_add_text(&scheduler, "b", 4, 6, 1);
    buffer_reset(&out);
    check("merge gap", iv_scheduler_merge(&scheduler, &out, &message));
    check_string("merge gap output", "[1, 3)\n[4, 6)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 2, 5, 1);
    scheduler_add_text(&scheduler, "b", 2, 5, 1);
    scheduler_add_text(&scheduler, "c", 2, 5, 1);
    buffer_reset(&out);
    check("merge identical", iv_scheduler_merge(&scheduler, &out, &message));
    check_string("merge identical output", "[2, 5)\n", buffer_text(&out));
    iv_scheduler_free(&scheduler);

    /* merge leaves last fields alone. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 3, 2);
    scheduler_add_text(&scheduler, "b", 3, 5, 4);
    buffer_reset(&out);
    check("merge prep schedule", iv_scheduler_schedule(&scheduler, &out, &message));
    buffer_reset(&out);
    check("merge prep weighted", iv_scheduler_weighted(&scheduler, &out, &message));
    buffer_reset(&out);
    check("merge prep merge", iv_scheduler_merge(&scheduler, &out, &message));
    check_size("merge keeps last schedule", 2, scheduler.last_schedule_count);
    check_i64("merge keeps last weighted", 6, scheduler.last_weighted_value);
    iv_scheduler_free(&scheduler);

    iv_buffer_free(&out);
    iv_buffer_free(&message);
}

static void counter_tests(void)
{
    iv_scheduler scheduler;
    iv_buffer out;
    iv_buffer message;
    iv_buffer_init(&out);
    iv_buffer_init(&message);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 4, 1);
    scheduler_add_text(&scheduler, "b", 2, 3, 1);
    scheduler_add_text(&scheduler, "c", 3, 5, 1);
    scheduler_add_text(&scheduler, "d", 0, 9, 1);
    check("counter schedule", iv_scheduler_schedule(&scheduler, &out, &message));
    uint64_t first = scheduler.comparisons;
    buffer_reset(&out);
    check("counter weighted", iv_scheduler_weighted(&scheduler, &out, &message));
    uint64_t second = scheduler.comparisons - first;
    buffer_reset(&out);
    check("counter merge", iv_scheduler_merge(&scheduler, &out, &message));
    uint64_t third = scheduler.comparisons - first - second;
    check_u64("counter finishes same comparisons", first, second);
    check("counter start comparisons positive", third > 0);
    check_size("counter sorts 3", 3, scheduler.sorts);
    check_size("counter schedules 1", 1, scheduler.schedules);
    check_size("counter weighteds 1", 1, scheduler.weighteds);
    check_size("counter merges 1", 1, scheduler.merges);
    iv_scheduler_free(&scheduler);

    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 2, 1);
    buffer_reset(&out);
    check("one schedule", iv_scheduler_schedule(&scheduler, &out, &message));
    buffer_reset(&out);
    check("one weighted", iv_scheduler_weighted(&scheduler, &out, &message));
    buffer_reset(&out);
    check("one merge", iv_scheduler_merge(&scheduler, &out, &message));
    check_size("one sorts 3", 3, scheduler.sorts);
    check_u64("one comparisons 0", 0, scheduler.comparisons);
    iv_scheduler_free(&scheduler);

    /* add / remove / clear reset the last fields. */
    iv_scheduler_init(&scheduler);
    scheduler_add_text(&scheduler, "a", 1, 3, 2);
    scheduler_add_text(&scheduler, "b", 3, 5, 3);
    buffer_reset(&out);
    check("reset schedule", iv_scheduler_schedule(&scheduler, &out, &message));
    buffer_reset(&out);
    check("reset weighted", iv_scheduler_weighted(&scheduler, &out, &message));
    check_size("reset last schedule set", 2, scheduler.last_schedule_count);
    check_i64("reset last weighted set", 5, scheduler.last_weighted_value);
    scheduler_add_text(&scheduler, "c", 5, 6, 1);
    check("reset by add", !scheduler.has_last_schedule_count && !scheduler.has_last_weighted_value);
    buffer_reset(&out);
    check("reset schedule again", iv_scheduler_schedule(&scheduler, &out, &message));
    buffer_reset(&out);
    check("reset weighted again", iv_scheduler_weighted(&scheduler, &out, &message));
    iv_slice name_c = {"c", 1};
    check("reset remove", iv_scheduler_remove(&scheduler, name_c, &message));
    check("reset by remove", !scheduler.has_last_schedule_count && !scheduler.has_last_weighted_value);
    buffer_reset(&out);
    check("reset schedule third", iv_scheduler_schedule(&scheduler, &out, &message));
    buffer_reset(&out);
    check("reset weighted third", iv_scheduler_weighted(&scheduler, &out, &message));
    iv_scheduler_clear(&scheduler);
    check("reset by clear", !scheduler.has_last_schedule_count && !scheduler.has_last_weighted_value);
    check_size("clear keeps adds", 3, scheduler.adds);
    check_size("clear keeps removes", 1, scheduler.removes);
    iv_scheduler_free(&scheduler);

    iv_buffer_free(&out);
    iv_buffer_free(&message);
}

/* -- random reference parity --------------------------------------------- */

static uint64_t rng_state;

static uint32_t next_random(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return (uint32_t)(rng_state >> 16);
}

static uint32_t random_below(uint32_t bound)
{
    return bound == 0 ? 0 : next_random() % bound;
}

static void reference_tests(void)
{
    iv_buffer out;
    iv_buffer error;
    iv_buffer expected;
    iv_buffer_init(&out);
    iv_buffer_init(&error);
    iv_buffer_init(&expected);

    rng_state = 0x2102D021ULL;
    for (int round = 0; round < 60; round++) {
        size_t count = random_below(9);
        iv_interval items[9];
        char names[9][8];

        iv_scheduler scheduler;
        iv_scheduler_init(&scheduler);
        for (size_t i = 0; i < count; i++) {
            int64_t start = (int64_t)random_below(15);
            int64_t end = start + 1 + (int64_t)random_below(16 - (uint32_t)start);
            if (end > 16) {
                end = 16;
            }
            if (end <= start) {
                end = start + 1;
            }
            int64_t weight = (int64_t)random_below(5);
            snprintf(names[i], sizeof names[i], "i%zu", i);
            scheduler_add_text(&scheduler, names[i], start, end, weight);
            items[i].name = names[i];
            items[i].name_len = strlen(names[i]);
            items[i].start = start;
            items[i].end = end;
            items[i].weight = weight;
        }
        check_size("ref catalog count", count, scheduler.count);

        /* schedule: reference greedy + brute-force optimal count. */
        iv_interval sorted[9];
        if (count > 0) {
            memcpy(sorted, items, count * sizeof items[0]);
            qsort(sorted, count, sizeof sorted[0], compare_finish_ref);
        }
        buffer_reset(&expected);
        (void)iv_buffer_append_char(&expected, '[');
        int chosen = 0;
        bool have = false;
        int64_t last_end = 0;
        for (size_t i = 0; i < count; i++) {
            if (!have || sorted[i].start >= last_end) {
                if (chosen > 0) {
                    (void)iv_buffer_append(&expected, ", ");
                }
                (void)iv_buffer_append(&expected, sorted[i].name);
                chosen++;
                last_end = sorted[i].end;
                have = true;
            }
        }
        (void)iv_buffer_append(&expected, "] (count=");
        (void)iv_buffer_append_size(&expected, (size_t)chosen);
        (void)iv_buffer_append(&expected, ")\n");
        buffer_reset(&out);
        iv_buffer message;
        iv_buffer_init(&message);
        bool ok = iv_scheduler_schedule(&scheduler, &out, &message);
        check("ref schedule ok", ok);
        check("ref schedule parity", strcmp(buffer_text(&expected), buffer_text(&out)) == 0);
        check_int("ref schedule optimal", brute_max_count(items, count), chosen);

        /* weighted: recursive reference + brute-force optimal weight. */
        int64_t pred[9];
        int64_t memo[10];
        for (int i = 0; i < 10; i++) {
            memo[i] = -1;
        }
        for (size_t i = 0; i < count; i++) {
            pred[i] = -1;
            for (size_t j = 0; j < i; j++) {
                if (sorted[j].end <= sorted[i].start) {
                    pred[i] = (int64_t)j;
                }
            }
        }
        int64_t best = ref_best((int)count, sorted, pred, memo);
        buffer_reset(&expected);
        size_t chosen_count = 0;
        ref_weighted_names(&expected, sorted, count, pred, memo, &chosen_count);
        (void)iv_buffer_append(&expected, " = ");
        (void)iv_buffer_append_i64(&expected, best);
        (void)iv_buffer_append(&expected, " (count=");
        (void)iv_buffer_append_size(&expected, chosen_count);
        (void)iv_buffer_append(&expected, ")\n");
        buffer_reset(&out);
        ok = iv_scheduler_weighted(&scheduler, &out, &message);
        check("ref weighted ok", ok);
        check("ref weighted parity", strcmp(buffer_text(&expected), buffer_text(&out)) == 0);
        check_i64("ref weighted optimal", brute_max_weight(items, count),
                  scheduler.last_weighted_value);

        /* merge: coalesce-until-fixed-point reference. */
        int64_t ranges[9][2];
        size_t range_count = count;
        for (size_t i = 0; i < count; i++) {
            ranges[i][0] = items[i].start;
            ranges[i][1] = items[i].end;
        }
        bool changed = true;
        while (changed) {
            changed = false;
            for (size_t i = 0; i < range_count && !changed; i++) {
                for (size_t j = i + 1; j < range_count; j++) {
                    if (ranges[i][0] <= ranges[j][1] && ranges[j][0] <= ranges[i][1]) {
                        if (ranges[j][0] < ranges[i][0]) {
                            ranges[i][0] = ranges[j][0];
                        }
                        if (ranges[j][1] > ranges[i][1]) {
                            ranges[i][1] = ranges[j][1];
                        }
                        for (size_t k = j + 1; k < range_count; k++) {
                            ranges[k - 1][0] = ranges[k][0];
                            ranges[k - 1][1] = ranges[k][1];
                        }
                        range_count--;
                        changed = true;
                        break;
                    }
                }
            }
        }
        /* Sort the reference ranges by start. */
        for (size_t i = 0; i < range_count; i++) {
            for (size_t j = i + 1; j < range_count; j++) {
                if (ranges[j][0] < ranges[i][0]
                    || (ranges[j][0] == ranges[i][0] && ranges[j][1] < ranges[i][1])) {
                    int64_t ts = ranges[i][0];
                    int64_t te = ranges[i][1];
                    ranges[i][0] = ranges[j][0];
                    ranges[i][1] = ranges[j][1];
                    ranges[j][0] = ts;
                    ranges[j][1] = te;
                }
            }
        }
        buffer_reset(&expected);
        for (size_t i = 0; i < range_count; i++) {
            (void)iv_buffer_append_char(&expected, '[');
            (void)iv_buffer_append_i64(&expected, ranges[i][0]);
            (void)iv_buffer_append(&expected, ", ");
            (void)iv_buffer_append_i64(&expected, ranges[i][1]);
            (void)iv_buffer_append(&expected, ")\n");
        }
        buffer_reset(&out);
        ok = iv_scheduler_merge(&scheduler, &out, &message);
        check("ref merge ok", ok);
        check("ref merge parity", strcmp(buffer_text(&expected), buffer_text(&out)) == 0);

        iv_buffer_free(&message);
        iv_scheduler_free(&scheduler);
    }

    iv_buffer_free(&out);
    iv_buffer_free(&error);
    iv_buffer_free(&expected);
}

/* -- engine and report tests --------------------------------------------- */

static void engine_tests(void)
{
    iv_result result;
    iv_buffer error;
    iv_buffer_init(&error);

    check("engine empty", run_text("", &result, &error));
    check_size("engine empty output", 0, result.output.length);
    check_size("engine empty ops", 0, result.operations);
    check("engine empty no last schedule", !result.has_last_schedule_count);
    check("engine empty no last weighted", !result.has_last_weighted_value);
    iv_result_free(&result);

    check("engine comments", run_text("# hello\n\n   \nclear\n", &result, &error));
    check_size("engine comments ops", 1, result.operations);
    iv_result_free(&result);

    check("engine sample", run_text(
              "add a 1 4\nadd b 3 5\nadd c 0 6\nadd d 5 7 3\nschedule\nweighted\nmerge\ndump\n",
              &result, &error));
    check_string("engine sample output",
                 "[a, d] (count=2)\n"
                 "[a, d] = 4 (count=2)\n"
                 "[0, 7)\n"
                 "a: [1, 4) w=1\n"
                 "b: [3, 5) w=1\n"
                 "c: [0, 6) w=1\n"
                 "d: [5, 7) w=3\n",
                 buffer_text(&result.output));
    check_size("engine sample ops", 8, result.operations);
    check_size("engine sample adds", 4, result.adds);
    check_size("engine sample schedules", 1, result.schedules);
    check_size("engine sample weighteds", 1, result.weighteds);
    check_size("engine sample merges", 1, result.merges);
    check_size("engine sample sorts", 3, result.sorts);
    check_size("engine sample last schedule", 2, result.last_schedule_count);
    check_i64("engine sample last weighted", 4, result.last_weighted_value);
    iv_result_free(&result);

    check("engine runtime error", !run_text("add a 1 3\nadd b 3 5\n  remove a\n  remove a\n",
                                            &result, &error));
    check_message("engine runtime error message",
                  "<test>: line 4, column 3: interval 'a' does not exist.", &error);

    check("engine duplicate", !run_text("add a 1 3\nadd a 3 5\n", &result, &error));
    check_message("engine duplicate message",
                  "<test>: line 2, column 1: interval 'a' already exists.", &error);

    check("engine overflow", !run_text(
              "add a 0 1 9223372036854775807\n\nadd b 1 2 1\nweighted\n", &result, &error));
    check_message("engine overflow message",
                  "<test>: line 4, column 1: weight overflow on interval 'b'.", &error);

    check("engine peak", run_text(
              "add a 1 2\nadd b 2 3\nadd c 3 4\nremove a\nadd d 4 5\nclear\nadd e 5 6\n",
              &result, &error));
    check_size("engine peak value", 3, result.peak_intervals);
    check_size("engine final count", 1, result.interval_count);
    check_size("engine adds", 5, result.adds);
    check_size("engine removes", 1, result.removes);
    check_size("engine ops", 7, result.operations);
    iv_result_free(&result);

    check("engine clear resets", run_text("add a 1 3\nschedule\nweighted\nclear\n", &result,
                                          &error));
    check_size("engine clear schedules", 1, result.schedules);
    check_size("engine clear weighteds", 1, result.weighteds);
    check_size("engine clear sorts", 2, result.sorts);
    check_size("engine clear count", 0, result.interval_count);
    check_size("engine clear peak", 1, result.peak_intervals);
    check("engine clear no last schedule", !result.has_last_schedule_count);
    check("engine clear no last weighted", !result.has_last_weighted_value);
    iv_result_free(&result);

    check("engine empty commands", run_text("clear\ndump\nschedule\nweighted\nmerge\n",
                                            &result, &error));
    check_size("engine empty commands ops", 5, result.operations);
    check_string("engine empty commands output", "[] (count=0)\n[] = 0 (count=0)\n",
                 buffer_text(&result.output));
    check("engine empty last schedule present", result.has_last_schedule_count);
    check_size("engine empty last schedule 0", 0, result.last_schedule_count);
    check_i64("engine empty last weighted 0", 0, result.last_weighted_value);
    iv_result_free(&result);

    iv_buffer_free(&error);
}

static void report_tests(void)
{
    iv_result result;
    iv_buffer error;
    iv_buffer out;
    iv_buffer_init(&error);
    iv_buffer_init(&out);

    check("report empty run", run_text("", &result, &error));
    check("stats fresh ok", iv_render_stats(&result, &out));
    check_string("stats fresh",
                 "operations            0\n"
                 "adds                  0\n"
                 "removes               0\n"
                 "sorts                 0\n"
                 "comparisons           0\n"
                 "schedules             0\n"
                 "weighteds             0\n"
                 "merges                0\n"
                 "intervalCount         0\n"
                 "peakIntervals         0\n"
                 "lastScheduleCount     -\n"
                 "lastWeightedValue     -\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("json fresh ok", iv_render_json(&result, &out));
    check_string("json fresh",
                 "{\n"
                 "  \"operations\": 0,\n"
                 "  \"adds\": 0,\n"
                 "  \"removes\": 0,\n"
                 "  \"sorts\": 0,\n"
                 "  \"comparisons\": 0,\n"
                 "  \"schedules\": 0,\n"
                 "  \"weighteds\": 0,\n"
                 "  \"merges\": 0,\n"
                 "  \"intervalCount\": 0,\n"
                 "  \"peakIntervals\": 0,\n"
                 "  \"lastScheduleCount\": null,\n"
                 "  \"lastWeightedValue\": null\n"
                 "}\n",
                 buffer_text(&out));
    iv_result_free(&result);

    check("report run commands", run_text(
              "add a 1 4 2\nadd b 3 5 3\nschedule\nweighted\nmerge\n", &result, &error));
    buffer_reset(&out);
    check("stats commands ok", iv_render_stats(&result, &out));
    check("stats commands operations", strstr(buffer_text(&out), "operations            5\n") != NULL);
    check("stats commands adds", strstr(buffer_text(&out), "adds                  2\n") != NULL);
    check("stats commands sorts", strstr(buffer_text(&out), "sorts                 3\n") != NULL);
    check("stats commands schedule", strstr(buffer_text(&out), "lastScheduleCount     1\n") != NULL);
    check("stats commands weighted", strstr(buffer_text(&out), "lastWeightedValue     3\n") != NULL);
    buffer_reset(&out);
    check("json commands ok", iv_render_json(&result, &out));
    check("json commands ops", strstr(buffer_text(&out), "  \"operations\": 5,\n") != NULL);
    check("json commands last schedule", strstr(buffer_text(&out), "  \"lastScheduleCount\": 1,\n") != NULL);
    check("json commands last weighted", strstr(buffer_text(&out), "  \"lastWeightedValue\": 3\n}\n") != NULL);
    iv_result_free(&result);

    check("report reset null", run_text("add a 1 4\nschedule\nadd b 4 6\n", &result, &error));
    buffer_reset(&out);
    check("json reset ok", iv_render_json(&result, &out));
    check("json reset schedule null", strstr(buffer_text(&out), "  \"lastScheduleCount\": null,\n") != NULL);
    check("json reset weighted null", strstr(buffer_text(&out), "  \"lastWeightedValue\": null\n}\n") != NULL);
    iv_result_free(&result);

    iv_buffer_free(&out);
    iv_buffer_free(&error);
}

int main(void)
{
    source_tests();
    parser_tests();
    catalog_tests();
    schedule_tests();
    weighted_tests();
    merge_tests();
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
