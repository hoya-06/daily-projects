/*
 * Day 8 — tests for strict UTF-8 decoding, line splitting, parsing, both
 * deque backends, the engine and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "dequeops.h"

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

static void check_string(const char *name, const char *expected, const char *actual)
{
    checks_run++;
    if (strcmp(expected, actual) != 0) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%s>\n  but was  <%s>\n", name, expected,
                actual);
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
        fprintf(stderr, "FAIL: %s\n  expected <%.*s> (%zu bytes)\n  but was  <%.*s> (%zu "
                        "bytes)\n",
                name, (int)expected_len, expected, expected_len, (int)actual_len,
                actual ? actual : "", actual_len);
    }
}

static void check_contains(const char *name, const char *haystack, const char *needle)
{
    checks_run++;
    if (haystack == NULL || strstr(haystack, needle) == NULL) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected to find <%s> in <%s>\n", name, needle,
                haystack == NULL ? "(null)" : haystack);
    }
}

/* -- helpers -------------------------------------------------------------- */

static bool make_source(const char *text, const char *name, dq_source *source,
                        char *message, size_t message_len)
{
    return dq_source_from_bytes((const unsigned char *)text, strlen(text), name, source, message,
                                message_len);
}

static bool make_source_bytes(const unsigned char *bytes, size_t length, const char *name,
                              dq_source *source, char *message, size_t message_len)
{
    return dq_source_from_bytes(bytes, length, name, source, message, message_len);
}

/* A source, its parsed program and (when it ran) its result, alive together. */
typedef struct {
    dq_source source;
    dq_program program;
    dq_result result;
    bool has_result;
} run_ctx;

static bool run_text(run_ctx *ctx, const char *text, const char *backend, bool bounded,
                     size_t limit, char *message, size_t message_len)
{
    memset(ctx, 0, sizeof *ctx);
    if (!make_source(text, "s.dq", &ctx->source, message, message_len)) {
        return false;
    }
    if (!dq_parse_source(&ctx->source, &ctx->program, message, message_len)) {
        dq_source_free(&ctx->source);
        return false;
    }
    if (!dq_execute(&ctx->source, &ctx->program, backend, bounded, limit, &ctx->result,
                    message, message_len)) {
        dq_program_free(&ctx->program);
        dq_source_free(&ctx->source);
        return false;
    }
    ctx->has_result = true;
    return true;
}

static void run_free(run_ctx *ctx)
{
    if (ctx->has_result) {
        dq_result_free(&ctx->result);
    }
    dq_program_free(&ctx->program);
    dq_source_free(&ctx->source);
}

/* Runs a script that must succeed and compares its operation output. */
static void check_output(const char *name, const char *text, const char *backend, bool bounded,
                         size_t limit, const char *expected)
{
    run_ctx ctx;
    char message[512];
    message[0] = '\0';
    if (!run_text(&ctx, text, backend, bounded, limit, message, sizeof message)) {
        checks_run++;
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  unexpected failure: %s\n", name, message);
        return;
    }
    check_bytes(name, expected, strlen(expected), ctx.result.output.data,
                ctx.result.output.length);
    run_free(&ctx);
}

/* Runs a script that must fail and compares the complete error message. */
static void check_error(const char *name, const char *text, const char *backend, bool bounded,
                        size_t limit, const char *expected)
{
    run_ctx ctx;
    char message[512];
    message[0] = '\0';
    if (run_text(&ctx, text, backend, bounded, limit, message, sizeof message)) {
        checks_run++;
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but succeeded\n", name);
        run_free(&ctx);
        return;
    }
    check_string(name, expected, message);
    if (ctx.source.text != NULL) {
        dq_program_free(&ctx.program);
        dq_source_free(&ctx.source);
    }
}

static dq_slice slice_of(const char *text)
{
    dq_slice slice = {text, strlen(text)};
    return slice;
}

/* -- decoding and splitting ----------------------------------------------- */

static void decode_checks(void)
{
    dq_source source;
    char message[512];

    check("source plain ascii succeeds",
          make_source("push_back a\n", "s.dq", &source, message, sizeof message));
    check_string("source plain text", "push_back a\n", source.text);
    check_size("source plain lines", 1, source.line_count);
    dq_source_free(&source);

    check("source korean succeeds",
          make_source("안녕\n", "s.dq", &source, message, sizeof message));
    check_string("source korean text", "안녕\n", source.text);
    dq_source_free(&source);

    const unsigned char bom_dump[] = {0xEF, 0xBB, 0xBF, 'd', 'u', 'm', 'p'};
    check("source drops one leading bom",
          make_source_bytes(bom_dump, sizeof bom_dump, "s.dq", &source, message,
                            sizeof message));
    check_string("source bom text", "dump", source.text);
    dq_source_free(&source);

    const unsigned char double_bom[] = {0xEF, 0xBB, 0xBF, 0xEF, 0xBB, 0xBF, 'x'};
    check("source drops only one bom",
          make_source_bytes(double_bom, sizeof double_bom, "s.dq", &source, message,
                            sizeof message));
    check_size("source double bom text length", 4, source.text_len);
    check("source double bom keeps second",
          memcmp(source.text, "\xEF\xBB\xBFx", 4) == 0);
    dq_source_free(&source);

    const unsigned char bad[] = {'a', 'b', 'c', 0xFF, 'd'};
    check("source rejects invalid byte",
          !make_source_bytes(bad, sizeof bad, "s.dq", &source, message, sizeof message));
    check_string("source invalid byte offset", "'s.dq' is not valid UTF-8 (byte offset 3).",
                 message);

    const unsigned char truncated[] = {0xEA, 0xB0}; /* first two bytes of 가 */
    check("source rejects truncated korean",
          !make_source_bytes(truncated, sizeof truncated, "s.dq", &source, message,
                             sizeof message));
    check_string("source truncated offset", "'s.dq' is not valid UTF-8 (byte offset 0).",
                 message);

    const unsigned char after_korean[] = {0xEA, 0xB0, 0x80, 0xC0};
    check("source rejects bad after korean",
          !make_source_bytes(after_korean, sizeof after_korean, "s.dq", &source, message,
                             sizeof message));
    check_string("source offset counts bytes", "'s.dq' is not valid UTF-8 (byte offset 3).",
                 message);

    const unsigned char surrogate[] = {0xED, 0xA0, 0x80};
    check("source rejects surrogate",
          !make_source_bytes(surrogate, sizeof surrogate, "s.dq", &source, message,
                             sizeof message));
    check_string("source surrogate offset", "'s.dq' is not valid UTF-8 (byte offset 0).",
                 message);

    const unsigned char overlong[] = {0xC0, 0xAF};
    check("source rejects overlong",
          !make_source_bytes(overlong, sizeof overlong, "s.dq", &source, message,
                             sizeof message));
    check_string("source overlong offset", "'s.dq' is not valid UTF-8 (byte offset 0).",
                 message);

    const unsigned char above_max[] = {0xF4, 0x90, 0x80, 0x80};
    check("source rejects above max range",
          !make_source_bytes(above_max, sizeof above_max, "s.dq", &source, message,
                             sizeof message));
    check_string("source above max offset", "'s.dq' is not valid UTF-8 (byte offset 0).",
                 message);
}

static void split_checks(void)
{
    dq_source source;
    char message[512];

    check("split empty succeeds",
          make_source("", "s.dq", &source, message, sizeof message));
    check_size("split empty has zero lines", 0, source.line_count);
    dq_source_free(&source);

    check("split single succeeds",
          make_source("dump", "s.dq", &source, message, sizeof message));
    check_size("split single line count", 1, source.line_count);
    check("split single line is dump",
          source.lines[0].len == 4 && memcmp(source.lines[0].ptr, "dump", 4) == 0);
    dq_source_free(&source);

    check("split lf succeeds",
          make_source("a\nb\n", "s.dq", &source, message, sizeof message));
    check_size("split lf line count", 2, source.line_count);
    check("split lf first", source.lines[0].len == 1 && source.lines[0].ptr[0] == 'a');
    check("split lf second", source.lines[1].len == 1 && source.lines[1].ptr[0] == 'b');
    dq_source_free(&source);

    check("split crlf succeeds",
          make_source("a\r\nb\r\n", "s.dq", &source, message, sizeof message));
    check_size("split crlf line count", 2, source.line_count);
    check("split crlf first", source.lines[0].len == 1 && source.lines[0].ptr[0] == 'a');
    dq_source_free(&source);

    check("split bare cr succeeds",
          make_source("a\rb\r", "s.dq", &source, message, sizeof message));
    check_size("split bare cr line count", 2, source.line_count);
    check("split bare cr second", source.lines[1].len == 1 && source.lines[1].ptr[0] == 'b');
    dq_source_free(&source);

    check("split mixed succeeds",
          make_source("a\nb\r\nc\rd", "s.dq", &source, message, sizeof message));
    check_size("split mixed line count", 4, source.line_count);
    check("split mixed last has no terminator",
          source.lines[3].len == 1 && source.lines[3].ptr[0] == 'd');
    dq_source_free(&source);

    check("split keeps blank lines succeeds",
          make_source("a\n\nb\n", "s.dq", &source, message, sizeof message));
    check_size("split blank lines count", 3, source.line_count);
    check_size("split blank line is empty", 0, source.lines[1].len);
    dq_source_free(&source);

    check("split two trailing terminators succeeds",
          make_source("a\n\n", "s.dq", &source, message, sizeof message));
    check_size("split two trailing terminators count", 2, source.line_count);
    check_size("split trailing adds one empty line", 0, source.lines[1].len);
    dq_source_free(&source);
}

/* -- parsing -------------------------------------------------------------- */

static void parse_checks(void)
{
    dq_source source;
    dq_program program;
    char message[512];

    /* empty script */
    check("parse empty script succeeds",
          make_source("", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check_size("parse empty script has no ops", 0, program.count);
    dq_program_free(&program);
    dq_source_free(&source);

    /* blank and comment lines skipped */
    check("parse comments succeeds",
          make_source("# header\n\n  \ndump\n  # note\n", "s.dq", &source, message,
                      sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check_size("parse comments op count", 1, program.count);
    check("parse comments keeps dump", program.ops[0].kind == DQ_DUMP);
    dq_program_free(&program);
    dq_source_free(&source);

    /* line numbers count blank and comment lines */
    check("parse line numbers succeeds",
          make_source("# c\n\ndump\nsize", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check_size("parse line numbers op count", 2, program.count);
    check_size("parse line numbers first line", 3, program.ops[0].line);
    check_size("parse line numbers second line", 4, program.ops[1].line);
    dq_program_free(&program);
    dq_source_free(&source);

    /* push values */
    check("parse push_back succeeds",
          make_source("push_back hello", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check("parse push_back kind", program.ops[0].kind == DQ_PUSH_BACK);
    check("parse push_back value",
          program.ops[0].value.len == 5 && memcmp(program.ops[0].value.ptr, "hello", 5) == 0);
    check_size("parse push_back column", 1, program.ops[0].column);
    dq_program_free(&program);
    dq_source_free(&source);

    check("parse push_front korean succeeds",
          make_source("push_front 안녕", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check("parse push_front korean kind", program.ops[0].kind == DQ_PUSH_FRONT);
    check("parse push_front korean value",
          program.ops[0].value.len == 6 && memcmp(program.ops[0].value.ptr, "안녕", 6) == 0);
    dq_program_free(&program);
    dq_source_free(&source);

    check("parse value with hash succeeds",
          make_source("push_back #tag", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check("parse value with hash kept",
          program.ops[0].value.len == 4 && memcmp(program.ops[0].value.ptr, "#tag", 4) == 0);
    dq_program_free(&program);
    dq_source_free(&source);

    check("parse value with comma succeeds",
          make_source("push_back a,b", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check("parse value with comma kept",
          program.ops[0].value.len == 3 && memcmp(program.ops[0].value.ptr, "a,b", 3) == 0);
    dq_program_free(&program);
    dq_source_free(&source);

    check("parse indented command succeeds",
          make_source("\t  push_back a", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check_size("parse indented command column", 4, program.ops[0].column);
    dq_program_free(&program);
    dq_source_free(&source);

    check("parse trailing blanks succeeds",
          make_source("push_back a   \t", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check("parse trailing blanks value",
          program.ops[0].value.len == 1 && program.ops[0].value.ptr[0] == 'a');
    dq_program_free(&program);
    dq_source_free(&source);

    /* zero-argument commands */
    const char *zero_commands[] = {"pop_front", "pop_back", "peek_front", "peek_back",
                                   "size",      "empty",    "clear",      "dump"};
    const dq_op_kind zero_kinds[] = {DQ_POP_FRONT, DQ_POP_BACK, DQ_PEEK_FRONT,
                                     DQ_PEEK_BACK, DQ_SIZE,     DQ_EMPTY,
                                     DQ_CLEAR,     DQ_DUMP};
    for (size_t i = 0; i < 8; i++) {
        char script[64];
        snprintf(script, sizeof script, "%s", zero_commands[i]);
        check(zero_commands[i],
              make_source(script, "s.dq", &source, message, sizeof message)
                  && dq_parse_source(&source, &program, message, sizeof message));
        check(zero_commands[i], program.count == 1 && program.ops[0].kind == zero_kinds[i]);
        check(zero_commands[i], program.ops[0].column == 1);
        dq_program_free(&program);
        dq_source_free(&source);
    }

    /* get */
    check("parse get succeeds",
          make_source("get 12", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check("parse get kind", program.ops[0].kind == DQ_GET);
    check_size("parse get index", 12, program.ops[0].index);
    dq_program_free(&program);
    dq_source_free(&source);

    check("parse get zero succeeds",
          make_source("get 0", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check_size("parse get zero index", 0, program.ops[0].index);
    dq_program_free(&program);
    dq_source_free(&source);

    check("parse get maximum succeeds",
          make_source("get 1000000", "s.dq", &source, message, sizeof message)
              && dq_parse_source(&source, &program, message, sizeof message));
    check_size("parse get maximum index", 1000000, program.ops[0].index);
    dq_program_free(&program);
    dq_source_free(&source);

    /* every syntax error with position */
    check("parse unknown command error",
          !make_source("  push a", "s.dq", &source, message, sizeof message)
              || !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse unknown command message",
                 "s.dq: line 1, column 3: unknown command 'push'.", message);
    dq_source_free(&source);

    check("parse unknown command with arguments",
          make_source("swap a b", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse unknown command with arguments message",
                 "s.dq: line 1, column 1: unknown command 'swap'.", message);
    dq_source_free(&source);

    check("parse missing push value",
          make_source("dump\npush_back", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse missing push value message",
                 "s.dq: line 2, column 10: push_back requires an argument.", message);
    dq_source_free(&source);

    check("parse missing value after indent",
          make_source("  push_front   ", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse missing value after indent message",
                 "s.dq: line 1, column 13: push_front requires an argument.", message);
    dq_source_free(&source);

    check("parse missing get argument",
          make_source("get", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse missing get argument message",
                 "s.dq: line 1, column 4: get requires an argument.", message);
    dq_source_free(&source);

    check("parse extra argument to push",
          make_source("push_back a b", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse extra argument to push message",
                 "s.dq: line 1, column 13: unexpected argument 'b'.", message);
    dq_source_free(&source);

    check("parse extra argument to zero-argument command",
          make_source("size  foo", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse extra argument to zero-argument message",
                 "s.dq: line 1, column 7: unexpected argument 'foo'.", message);
    dq_source_free(&source);

    check("parse extra argument korean column",
          make_source("push_back 가나다 다라", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse extra argument korean message",
                 "s.dq: line 1, column 15: unexpected argument '다라'.", message);
    dq_source_free(&source);

    check("parse emoji column counts one code point",
          make_source("push_back 👋 extra", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse emoji column message",
                 "s.dq: line 1, column 13: unexpected argument 'extra'.", message);
    dq_source_free(&source);

    check("parse unknown korean command column",
          make_source("  한글명령", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse unknown korean command message",
                 "s.dq: line 1, column 3: unknown command '한글명령'.", message);
    dq_source_free(&source);

    check("parse invalid index letters",
          make_source("  get x", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse invalid index letters message",
                 "s.dq: line 1, column 7: invalid index 'x': expected a non-negative "
                 "integer.",
                 message);
    dq_source_free(&source);

    check("parse invalid index negative",
          make_source("get -1", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse invalid index negative message",
                 "s.dq: line 1, column 5: invalid index '-1': expected a non-negative "
                 "integer.",
                 message);
    dq_source_free(&source);

    check("parse invalid index too large",
          make_source("get 1000001", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse invalid index too large message",
                 "s.dq: line 1, column 5: invalid index '1000001': expected a non-negative "
                 "integer.",
                 message);
    dq_source_free(&source);

    check("parse invalid index plus sign",
          make_source("get +1", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_contains("parse invalid index plus message", message,
                   "invalid index '+1': expected a non-negative integer.");

    check("parse get extra argument before index check",
          make_source("get x y", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse get extra argument message",
                 "s.dq: line 1, column 7: unexpected argument 'y'.", message);
    dq_source_free(&source);

    check("parse first error wins",
          make_source("dump\nbogus\nalso bad", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_string("parse first error message",
                 "s.dq: line 2, column 1: unknown command 'bogus'.", message);
    dq_source_free(&source);

    check("parse infinity digits index rejected",
          make_source("get 99999999999999999999999", "s.dq", &source, message, sizeof message)
              && !dq_parse_source(&source, &program, message, sizeof message));
    check_contains("parse infinity digits message", message,
                   "invalid index '99999999999999999999999'");
    dq_source_free(&source);
}

/* -- array backend -------------------------------------------------------- */

static bool init_deque(dq_deque *deque, const char *backend, bool bounded, size_t limit)
{
    char message[256];
    message[0] = '\0';
    return dq_deque_init(deque, backend, bounded, limit, message, sizeof message);
}

static void array_backend_checks(void)
{
    char message[256];
    dq_slice value = {NULL, 0};
    dq_deque d;

    check("array init", init_deque(&d, "array", false, 0));
    check_string("array backend name", "array", d.backend);
    check_size("array initial capacity", 8, d.capacity);
    check_size("array initial size", 0, d.size);
    check_size("array initial reallocations", 0, d.reallocations);
    dq_deque_free(&d);

    check("array bounded below eight", init_deque(&d, "array", true, 3));
    check_size("array capacity bounded by limit", 3, d.capacity);
    dq_deque_free(&d);

    check("array bounded above eight", init_deque(&d, "array", true, 20));
    check_size("array capacity stays eight above limit", 8, d.capacity);
    dq_deque_free(&d);

    check("array push back", init_deque(&d, "array", false, 0));
    check("array push back a", dq_push_back(&d, slice_of("a"), message, sizeof message));
    check("array push back b", dq_push_back(&d, slice_of("b"), message, sizeof message));
    check_size("array size after pushes", 2, d.size);
    check("array peek back", dq_peek_back(&d, &value, message, sizeof message)
                                 && value.len == 1 && value.ptr[0] == 'b');
    check("array peek front", dq_peek_front(&d, &value, message, sizeof message)
                                  && value.len == 1 && value.ptr[0] == 'a');
    dq_buffer joined;
    dq_buffer_init(&joined);
    check("array join succeeds", dq_deque_join(&d, &joined));
    check_string("array join format", "a, b", joined.data);
    dq_buffer_free(&joined);
    dq_deque_free(&d);

    check("array push front puts value first", init_deque(&d, "array", false, 0));
    dq_push_back(&d, slice_of("b"), message, sizeof message);
    dq_push_front(&d, slice_of("a"), message, sizeof message);
    dq_buffer_init(&joined);
    dq_deque_join(&d, &joined);
    check_string("array push front order", "a, b", joined.data);
    dq_buffer_free(&joined);
    dq_deque_free(&d);

    check("array pop order", init_deque(&d, "array", false, 0));
    dq_push_back(&d, slice_of("a"), message, sizeof message);
    dq_push_back(&d, slice_of("b"), message, sizeof message);
    dq_push_front(&d, slice_of("z"), message, sizeof message);
    check("array pop front first", dq_pop_front(&d, &value, message, sizeof message)
                                       && value.ptr[0] == 'z');
    check("array pop front second", dq_pop_front(&d, &value, message, sizeof message)
                                        && value.ptr[0] == 'a');
    check_size("array size after pops", 1, d.size);
    check("array pop back last", dq_pop_back(&d, &value, message, sizeof message)
                                     && value.ptr[0] == 'b');
    check("array empty after pops", d.size == 0);
    dq_deque_free(&d);

    check("array get positions", init_deque(&d, "array", false, 0));
    dq_push_back(&d, slice_of("a"), message, sizeof message);
    dq_push_back(&d, slice_of("b"), message, sizeof message);
    dq_push_back(&d, slice_of("c"), message, sizeof message);
    dq_push_back(&d, slice_of("d"), message, sizeof message);
    check("array get 0", dq_get(&d, 0, &value, message, sizeof message) && value.ptr[0] == 'a');
    check("array get 1", dq_get(&d, 1, &value, message, sizeof message) && value.ptr[0] == 'b');
    check("array get 2", dq_get(&d, 2, &value, message, sizeof message) && value.ptr[0] == 'c');
    check("array get 3", dq_get(&d, 3, &value, message, sizeof message) && value.ptr[0] == 'd');
    check("array get out of range fails",
          !dq_get(&d, 4, &value, message, sizeof message));
    check_string("array get out of range message",
                 "index 4 is out of range for size 4.", message);
    dq_deque_free(&d);

    check("array get after rotation", init_deque(&d, "array", false, 0));
    dq_push_back(&d, slice_of("a"), message, sizeof message);
    dq_push_back(&d, slice_of("b"), message, sizeof message);
    dq_push_back(&d, slice_of("c"), message, sizeof message);
    dq_push_back(&d, slice_of("d"), message, sizeof message);
    dq_push_back(&d, slice_of("e"), message, sizeof message);
    dq_pop_front(&d, &value, message, sizeof message);
    dq_pop_front(&d, &value, message, sizeof message);
    dq_push_back(&d, slice_of("f"), message, sizeof message);
    check("array after rotation get 0", dq_get(&d, 0, &value, message, sizeof message)
                                            && value.ptr[0] == 'c');
    check("array after rotation get 2", dq_get(&d, 2, &value, message, sizeof message)
                                            && value.ptr[0] == 'e');
    check("array after rotation get 3", dq_get(&d, 3, &value, message, sizeof message)
                                            && value.ptr[0] == 'f');
    dq_deque_free(&d);

    check("array underflow pop_front", init_deque(&d, "array", false, 0));
    check("array pop_front empty fails",
          !dq_pop_front(&d, &value, message, sizeof message));
    check_string("array pop_front empty message", "pop_front on an empty deque.", message);
    check("array pop_back empty fails", !dq_pop_back(&d, &value, message, sizeof message));
    check_string("array pop_back empty message", "pop_back on an empty deque.", message);
    check("array peek_front empty fails",
          !dq_peek_front(&d, &value, message, sizeof message));
    check_string("array peek_front empty message", "peek_front on an empty deque.", message);
    check("array peek_back empty fails", !dq_peek_back(&d, &value, message, sizeof message));
    check_string("array peek_back empty message", "peek_back on an empty deque.", message);
    check("array get empty fails", !dq_get(&d, 0, &value, message, sizeof message));
    check_string("array get empty message", "index 0 is out of range for size 0.", message);
    dq_deque_free(&d);

    check("array growth", init_deque(&d, "array", false, 0));
    const char *growth_values[] = {"v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7", "v8"};
    for (int i = 0; i < 8; i++) {
        dq_push_back(&d, slice_of(growth_values[i]), message, sizeof message);
    }
    check_size("array no reallocation at eight", 0, d.reallocations);
    check_size("array capacity eight before growth", 8, d.capacity);
    dq_push_back(&d, slice_of("v8"), message, sizeof message);
    check_size("array capacity doubles", 16, d.capacity);
    check_size("array reallocations one", 1, d.reallocations);
    check_size("array size nine", 9, d.size);
    check("array content preserved after growth",
          dq_get(&d, 0, &value, message, sizeof message) && value.ptr[0] == 'v'
              && value.len == 2 && value.ptr[1] == '0');
    check("array content last after growth",
          dq_get(&d, 8, &value, message, sizeof message) && value.len == 2
              && value.ptr[1] == '8');
    dq_deque_free(&d);

    check("array growth clamped to limit", init_deque(&d, "array", true, 10));
    for (int i = 0; i < 8; i++) {
        dq_push_back(&d, slice_of(growth_values[i]), message, sizeof message);
    }
    check_size("array limit capacity eight", 8, d.capacity);
    dq_push_back(&d, slice_of("v8"), message, sizeof message);
    check_size("array limit growth clamp", 10, d.capacity);
    check_size("array limit reallocation counted", 1, d.reallocations);
    dq_push_back(&d, slice_of("v9"), message, sizeof message);
    check("array limit exceeded fails", !dq_push_back(&d, slice_of("v10"), message,
                                                      sizeof message));
    check_string("array limit exceeded message",
                 "push_back exceeds the capacity of 10.", message);
    check_size("array limit no growth past clamp", 1, d.reallocations);
    dq_deque_free(&d);

    check("array capacity limit two", init_deque(&d, "array", true, 2));
    dq_push_back(&d, slice_of("a"), message, sizeof message);
    dq_push_back(&d, slice_of("b"), message, sizeof message);
    check("array capacity limit rejects push_back",
          !dq_push_back(&d, slice_of("c"), message, sizeof message));
    check_string("array capacity limit push_back message",
                 "push_back exceeds the capacity of 2.", message);
    dq_pop_front(&d, &value, message, sizeof message);
    check("array capacity freed by pop allows push",
          dq_push_back(&d, slice_of("c"), message, sizeof message));
    check("array values after reuse", dq_get(&d, 0, &value, message, sizeof message)
                                          && value.ptr[0] == 'b'
                                          && dq_get(&d, 1, &value, message, sizeof message)
                                          && value.ptr[0] == 'c');
    dq_deque_free(&d);

    check("array capacity limit one", init_deque(&d, "array", true, 1));
    dq_push_front(&d, slice_of("a"), message, sizeof message);
    check("array capacity limit rejects push_front",
          !dq_push_front(&d, slice_of("b"), message, sizeof message));
    check_string("array capacity limit push_front message",
                 "push_front exceeds the capacity of 1.", message);
    dq_deque_free(&d);

    check("array ring wraps without growth", init_deque(&d, "array", false, 0));
    for (int i = 0; i < 20; i++) {
        dq_push_front(&d, slice_of("x"), message, sizeof message);
        dq_pop_back(&d, &value, message, sizeof message);
        check("array cycle keeps value", value.len == 1 && value.ptr[0] == 'x');
    }
    check_size("array ring reallocations zero", 0, d.reallocations);
    check_size("array ring capacity eight", 8, d.capacity);
    check_size("array ring size zero", 0, d.size);
    dq_deque_free(&d);

    check("array push front wraps index", init_deque(&d, "array", false, 0));
    const char *digits[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
    for (int i = 0; i < 8; i++) {
        dq_push_back(&d, slice_of(digits[i]), message, sizeof message);
    }
    dq_pop_front(&d, &value, message, sizeof message);
    dq_push_front(&d, slice_of("new"), message, sizeof message);
    check("array wrapped front value", dq_get(&d, 0, &value, message, sizeof message)
                                           && value.len == 3 && memcmp(value.ptr, "new", 3) == 0);
    check("array wrapped second value", dq_get(&d, 1, &value, message, sizeof message)
                                            && value.len == 1 && value.ptr[0] == '1');
    dq_deque_free(&d);

    check("array clear keeps capacity", init_deque(&d, "array", false, 0));
    for (int i = 0; i < 9; i++) {
        dq_push_back(&d, slice_of("x"), message, sizeof message);
    }
    check("array clear succeeds", dq_clear(&d, message, sizeof message));
    check_size("array size after clear", 0, d.size);
    check_size("array capacity after clear", 16, d.capacity);
    check("array reusable after clear", dq_push_front(&d, slice_of("y"), message,
                                                      sizeof message)
                                            && d.size == 1);
    check_size("array clear keeps reallocations", 1, d.reallocations);
    dq_deque_free(&d);

    check("array korean and emoji", init_deque(&d, "array", false, 0));
    dq_push_back(&d, slice_of("안녕"), message, sizeof message);
    dq_push_front(&d, slice_of("👋"), message, sizeof message);
    check("array korean back", dq_peek_front(&d, &value, message, sizeof message)
                                   && value.len == 4
                                   && memcmp(value.ptr, "👋", 4) == 0);
    check("array korean pop", dq_pop_back(&d, &value, message, sizeof message)
                                  && value.len == 6 && memcmp(value.ptr, "안녕", 6) == 0);
    dq_deque_free(&d);
}

/* -- linked-list backend -------------------------------------------------- */

static void linked_backend_checks(void)
{
    char message[256];
    dq_slice value = {NULL, 0};
    dq_deque d;

    check("linked init", init_deque(&d, "list", false, 0));
    check_string("linked backend name", "list", d.backend);
    check_size("linked initial size", 0, d.size);
    check("linked head is null", d.list_head == NULL && d.list_tail == NULL);
    dq_deque_free(&d);

    check("linked push back and peek", init_deque(&d, "list", false, 0));
    check("linked push a", dq_push_back(&d, slice_of("a"), message, sizeof message));
    check("linked push b", dq_push_back(&d, slice_of("b"), message, sizeof message));
    check_size("linked size two", 2, d.size);
    check("linked peek back", dq_peek_back(&d, &value, message, sizeof message)
                                  && value.ptr[0] == 'b');
    check("linked peek front", dq_peek_front(&d, &value, message, sizeof message)
                                   && value.ptr[0] == 'a');
    dq_deque_free(&d);

    check("linked push front", init_deque(&d, "list", false, 0));
    dq_push_back(&d, slice_of("b"), message, sizeof message);
    dq_push_front(&d, slice_of("a"), message, sizeof message);
    dq_buffer joined;
    dq_buffer_init(&joined);
    check("linked join succeeds", dq_deque_join(&d, &joined));
    check_string("linked join format", "a, b", joined.data);
    dq_buffer_free(&joined);
    dq_deque_free(&d);

    check("linked pop both ends", init_deque(&d, "list", false, 0));
    dq_push_back(&d, slice_of("a"), message, sizeof message);
    dq_push_back(&d, slice_of("b"), message, sizeof message);
    dq_push_front(&d, slice_of("z"), message, sizeof message);
    check("linked pop front z", dq_pop_front(&d, &value, message, sizeof message)
                                    && value.ptr[0] == 'z');
    check("linked pop back b", dq_pop_back(&d, &value, message, sizeof message)
                                   && value.ptr[0] == 'b');
    check("linked pop front a", dq_pop_front(&d, &value, message, sizeof message)
                                    && value.ptr[0] == 'a');
    check("linked empty after pops", d.size == 0 && d.list_head == NULL && d.list_tail == NULL);
    dq_deque_free(&d);

    check("linked reuse after emptying", init_deque(&d, "list", false, 0));
    dq_push_back(&d, slice_of("a"), message, sizeof message);
    dq_push_front(&d, slice_of("z"), message, sizeof message);
    dq_pop_front(&d, &value, message, sizeof message);
    dq_pop_back(&d, &value, message, sizeof message);
    check("linked push after empty", dq_push_front(&d, slice_of("again"), message,
                                                   sizeof message));
    check("linked pop after empty", dq_pop_back(&d, &value, message, sizeof message)
                                        && value.len == 5 && memcmp(value.ptr, "again", 5) == 0);
    check("linked empty again", d.size == 0 && d.list_head == NULL && d.list_tail == NULL);
    dq_deque_free(&d);

    check("linked get both ends", init_deque(&d, "list", false, 0));
    const char *linked_digits[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
    for (int i = 0; i < 10; i++) {
        dq_push_back(&d, slice_of(linked_digits[i]), message, sizeof message);
    }
    bool all_match = true;
    for (int i = 0; i < 10; i++) {
        if (!dq_get(&d, (size_t)i, &value, message, sizeof message) || value.len != 1
            || value.ptr[0] != linked_digits[i][0]) {
            all_match = false;
        }
    }
    check("linked get all positions", all_match);
    check("linked get out of range fails", !dq_get(&d, 10, &value, message, sizeof message));
    check_string("linked get out of range message",
                 "index 10 is out of range for size 10.", message);
    dq_deque_free(&d);

    check("linked get after rotation", init_deque(&d, "list", false, 0));
    dq_push_back(&d, slice_of("a"), message, sizeof message);
    dq_push_back(&d, slice_of("b"), message, sizeof message);
    dq_push_back(&d, slice_of("c"), message, sizeof message);
    dq_push_back(&d, slice_of("d"), message, sizeof message);
    dq_push_back(&d, slice_of("e"), message, sizeof message);
    dq_pop_front(&d, &value, message, sizeof message);
    dq_pop_front(&d, &value, message, sizeof message);
    dq_push_back(&d, slice_of("f"), message, sizeof message);
    check("linked rotation get 0", dq_get(&d, 0, &value, message, sizeof message)
                                       && value.ptr[0] == 'c');
    check("linked rotation get 2", dq_get(&d, 2, &value, message, sizeof message)
                                       && value.ptr[0] == 'e');
    check("linked rotation get 3", dq_get(&d, 3, &value, message, sizeof message)
                                       && value.ptr[0] == 'f');
    dq_deque_free(&d);

    check("linked underflow pop_front", init_deque(&d, "list", false, 0));
    check("linked pop_front empty fails",
          !dq_pop_front(&d, &value, message, sizeof message));
    check_string("linked pop_front empty message", "pop_front on an empty deque.", message);
    check("linked pop_back empty fails", !dq_pop_back(&d, &value, message, sizeof message));
    check_string("linked pop_back empty message", "pop_back on an empty deque.", message);
    check("linked peek_front empty fails",
          !dq_peek_front(&d, &value, message, sizeof message));
    check_string("linked peek_front empty message", "peek_front on an empty deque.", message);
    check("linked peek_back empty fails", !dq_peek_back(&d, &value, message, sizeof message));
    check_string("linked peek_back empty message", "peek_back on an empty deque.", message);
    check("linked get empty fails", !dq_get(&d, 0, &value, message, sizeof message));
    check_string("linked get empty message", "index 0 is out of range for size 0.", message);
    dq_deque_free(&d);

    check("linked capacity limit two", init_deque(&d, "list", true, 2));
    dq_push_back(&d, slice_of("a"), message, sizeof message);
    dq_push_back(&d, slice_of("b"), message, sizeof message);
    check("linked capacity limit rejects push_back",
          !dq_push_back(&d, slice_of("c"), message, sizeof message));
    check_string("linked capacity limit push_back message",
                 "push_back exceeds the capacity of 2.", message);
    dq_pop_front(&d, &value, message, sizeof message);
    check("linked capacity freed by pop allows push",
          dq_push_back(&d, slice_of("c"), message, sizeof message));
    check("linked values after reuse", dq_get(&d, 0, &value, message, sizeof message)
                                           && value.ptr[0] == 'b'
                                           && dq_get(&d, 1, &value, message, sizeof message)
                                           && value.ptr[0] == 'c');
    dq_deque_free(&d);

    check("linked capacity limit one", init_deque(&d, "list", true, 1));
    dq_push_front(&d, slice_of("a"), message, sizeof message);
    check("linked capacity limit rejects push_front",
          !dq_push_front(&d, slice_of("b"), message, sizeof message));
    check_string("linked capacity limit push_front message",
                 "push_front exceeds the capacity of 1.", message);
    dq_deque_free(&d);

    check("linked clear", init_deque(&d, "list", false, 0));
    for (int i = 0; i < 5; i++) {
        dq_push_back(&d, slice_of("x"), message, sizeof message);
    }
    check("linked clear succeeds", dq_clear(&d, message, sizeof message));
    check("linked clear resets pointers",
          d.size == 0 && d.list_head == NULL && d.list_tail == NULL);
    check("linked clear on empty harmless", dq_clear(&d, message, sizeof message));
    check("linked reusable after clear", dq_push_back(&d, slice_of("y"), message,
                                                      sizeof message)
                                             && d.size == 1);
    dq_deque_free(&d);

    check("linked never reallocates", init_deque(&d, "list", false, 0));
    for (int i = 0; i < 100; i++) {
        dq_push_back(&d, slice_of("x"), message, sizeof message);
    }
    check_size("linked reallocations zero", 0, d.reallocations);
    check_size("linked size hundred", 100, d.size);
    dq_deque_free(&d);

    check("linked korean and emoji", init_deque(&d, "list", false, 0));
    dq_push_back(&d, slice_of("안녕"), message, sizeof message);
    dq_push_front(&d, slice_of("👋"), message, sizeof message);
    check("linked korean front", dq_peek_front(&d, &value, message, sizeof message)
                                     && value.len == 4
                                     && memcmp(value.ptr, "👋", 4) == 0);
    check("linked korean pop", dq_pop_back(&d, &value, message, sizeof message)
                                   && value.len == 6 && memcmp(value.ptr, "안녕", 6) == 0);
    dq_deque_free(&d);

    /* unknown backend */
    check("unknown backend rejected", !init_deque(&d, "stack", false, 0));
}

/* -- engine --------------------------------------------------------------- */

static void engine_checks(void)
{
    char message[512];
    run_ctx ctx;

    check_output("pushes print nothing", "push_back a\npush_front b\n", "array", false, 0, "");
    check_output("pop_front prints value", "push_back a\npush_back b\npop_front\n", "array",
                 false, 0, "a\n");
    check_output("pop_back prints value", "push_back a\npush_back b\npop_back\n", "array",
                 false, 0, "b\n");
    check_output("peeks print without removing",
                 "push_back a\npush_back b\npeek_front\npeek_back\nsize\n", "array", false, 0,
                 "a\nb\n2\n");
    check_output("get prints value", "push_back a\npush_back b\npush_back c\nget 1\n", "array",
                 false, 0, "b\n");
    check_output("size and empty", "empty\npush_back a\nempty\nsize\n", "array", false, 0,
                 "true\nfalse\n1\n");
    check_output("dump format", "dump\npush_back a\npush_back b\ndump\n", "array", false, 0,
                 "[]\n[a, b]\n");
    check_output("clear empties", "push_back a\nclear\nsize\nempty\n", "array", false, 0,
                 "0\ntrue\n");
    check_output("korean and emoji output", "push_back 안녕\npush_front 👋\ndump\n", "array",
                 false, 0, "[👋, 안녕]\n");
    check_output("both backends same output",
                 "push_back a\npush_back b\npush_front z\nget 1\ndump\npop_front\npop_back\n"
                 "peek_front\nsize\nempty\nclear\nempty\n",
                 "list", false, 0, "a\n[z, a, b]\nz\nb\na\n1\nfalse\ntrue\n");

    /* statistics */
    check("statistics run succeeds",
          run_text(&ctx,
                   "push_back a\npush_front b\npop_front\npeek_back\nsize\nempty\nget 0\ndump\n",
                   "array", false, 0, message, sizeof message));
    check_size("statistics operations", 8, ctx.result.operations);
    check_size("statistics pushes", 2, ctx.result.pushes);
    check_size("statistics pops", 1, ctx.result.pops);
    check_size("statistics size", 1, ctx.result.size);
    check_size("statistics peak size", 2, ctx.result.peak_size);
    check_size("statistics content count", 1, ctx.result.content_count);
    check("statistics content value", ctx.result.contents[0].len == 1
                                          && ctx.result.contents[0].ptr[0] == 'a');
    check("statistics array has capacity", ctx.result.has_capacity);
    check("statistics array has no nodes", !ctx.result.has_nodes);
    check_size("statistics array capacity", 8, ctx.result.capacity);
    check_size("statistics array reallocations", 0, ctx.result.reallocations);
    check("statistics unbounded", !ctx.result.bounded);
    run_free(&ctx);

    /* peak size */
    check("peak size run succeeds",
          run_text(&ctx, "push_back a\npush_back b\npush_back c\npop_front\npop_front\n"
                         "push_back d\n",
                   "array", false, 0, message, sizeof message));
    check_size("peak size maximum", 3, ctx.result.peak_size);
    check_size("peak size final size", 2, ctx.result.size);
    run_free(&ctx);

    /* empty script statistics */
    check("empty script run succeeds",
          run_text(&ctx, "", "array", false, 0, message, sizeof message));
    check_size("empty script peak size", 0, ctx.result.peak_size);
    check_size("empty script operations", 0, ctx.result.operations);
    check_size("empty script output length", 0, ctx.result.output.length);
    run_free(&ctx);

    /* array growth statistics */
    check("array growth statistics run succeeds",
          run_text(&ctx,
                   "push_back v0\npush_back v1\npush_back v2\npush_back v3\npush_back v4\n"
                   "push_back v5\npush_back v6\npush_back v7\npush_back v8\n",
                   "array", false, 0, message, sizeof message));
    check_size("array growth statistics capacity", 16, ctx.result.capacity);
    check_size("array growth statistics reallocations", 1, ctx.result.reallocations);
    check("array growth statistics no nodes", !ctx.result.has_nodes);
    run_free(&ctx);

    check("array no growth statistics run succeeds",
          run_text(&ctx,
                   "push_back v0\npush_back v1\npush_back v2\npush_back v3\npush_back v4\n"
                   "push_back v5\npush_back v6\npush_back v7\n",
                   "array", false, 0, message, sizeof message));
    check_size("array no growth capacity", 8, ctx.result.capacity);
    check_size("array no growth reallocations", 0, ctx.result.reallocations);
    run_free(&ctx);

    /* list statistics */
    check("list statistics run succeeds",
          run_text(&ctx, "push_back a\npush_front b\npop_front\npush_back c\n", "list", false, 0,
                   message, sizeof message));
    check_string("list statistics backend", "list", ctx.result.backend);
    check("list statistics has no capacity", !ctx.result.has_capacity);
    check("list statistics has nodes", ctx.result.has_nodes);
    check_size("list statistics nodes", 2, ctx.result.nodes);
    check_size("list statistics reallocations", 0, ctx.result.reallocations);
    run_free(&ctx);

    /* limit recorded */
    check("bounded run succeeds",
          run_text(&ctx, "push_back a\n", "array", true, 5, message, sizeof message));
    check("bounded flag", ctx.result.bounded);
    check_size("bounded limit", 5, ctx.result.limit);
    check_size("bounded capacity", 5, ctx.result.capacity);
    run_free(&ctx);

    /* contents final state */
    check("contents final state run succeeds",
          run_text(&ctx, "push_back a\npush_front z\npop_back\n", "array", false, 0, message,
                   sizeof message));
    check_size("contents final count", 1, ctx.result.content_count);
    check("contents final value", ctx.result.contents[0].len == 1
                                      && ctx.result.contents[0].ptr[0] == 'z');
    run_free(&ctx);

    /* runtime errors */
    check_error("runtime pop_front empty position", "# c\n  pop_front\n", "array", false, 0,
                "s.dq: line 2, column 3: pop_front on an empty deque.");
    check_error("runtime pop_back empty", "pop_back\n", "array", false, 0,
                "s.dq: line 1, column 1: pop_back on an empty deque.");
    check_error("runtime peek_front empty", "peek_front\n", "array", false, 0,
                "s.dq: line 1, column 1: peek_front on an empty deque.");
    check_error("runtime peek_back empty", "peek_back\n", "array", false, 0,
                "s.dq: line 1, column 1: peek_back on an empty deque.");
    check_error("runtime get out of range", "push_back a\npush_back b\nget 2\n", "array", false,
                0, "s.dq: line 3, column 1: index 2 is out of range for size 2.");
    check_error("runtime capacity exceeded array",
                "push_back a\npush_back b\npush_back c\n", "array", true, 2,
                "s.dq: line 3, column 1: push_back exceeds the capacity of 2.");
    check_error("runtime capacity exceeded list", "push_front a\npush_front b\n", "list", true,
                1, "s.dq: line 2, column 1: push_front exceeds the capacity of 1.");
    check_error("runtime error position after clear", "push_back a\nclear\n  pop_back\n",
                "array", false, 0, "s.dq: line 3, column 3: pop_back on an empty deque.");
    check_error("parse error wins over earlier runtime error", "pop_front\nbogus\n", "array",
                false, 0, "s.dq: line 2, column 1: unknown command 'bogus'.");
    check_error("invalid index before runtime", "get -1\n", "array", false, 0,
                "s.dq: line 1, column 5: invalid index '-1': expected a non-negative integer.");

    /* partial output is discarded on failure */
    check("failed run has no result",
          !run_text(&ctx, "dump\npop_front\n", "array", false, 0, message, sizeof message));
    check_string("failed run message", "s.dq: line 2, column 1: pop_front on an empty deque.",
                 message);
}

/* -- renderers ------------------------------------------------------------ */

static void render_checks(void)
{
    char message[512];
    run_ctx ctx;
    dq_buffer out;

    /* json quote */
    dq_buffer_init(&out);
    check("json quote plain", dq_json_quote(&out, "abc", 3));
    check_string("json quote plain text", "\"abc\"", out.data);
    dq_buffer_free(&out);

    dq_buffer_init(&out);
    check("json quote korean", dq_json_quote(&out, "안녕", 6));
    check_string("json quote korean text", "\"안녕\"", out.data);
    dq_buffer_free(&out);

    dq_buffer_init(&out);
    check("json quote emoji", dq_json_quote(&out, "👋", 4));
    check_string("json quote emoji text", "\"👋\"", out.data);
    dq_buffer_free(&out);

    dq_buffer_init(&out);
    check("json quote specials", dq_json_quote(&out, "a\"b\\c", 5));
    check_string("json quote specials text", "\"a\\\"b\\\\c\"", out.data);
    dq_buffer_free(&out);

    dq_buffer_init(&out);
    check("json quote controls", dq_json_quote(&out, "\b\f\n\r\t", 5));
    check_string("json quote controls text", "\"\\b\\f\\n\\r\\t\"", out.data);
    dq_buffer_free(&out);

    dq_buffer_init(&out);
    check("json quote other controls", dq_json_quote(&out, "\0\1\37", 3));
    check_string("json quote other controls text", "\"\\u0000\\u0001\\u001f\"", out.data);
    dq_buffer_free(&out);

    dq_buffer_init(&out);
    check("json quote del", dq_json_quote(&out, "\177", 1));
    check_string("json quote del text", "\"\177\"", out.data);
    dq_buffer_free(&out);

    /* exact stats: array */
    check("array stats run succeeds",
          run_text(&ctx, "push_back a\npush_front b\nsize\n", "array", false, 0, message,
                   sizeof message));
    dq_buffer_init(&out);
    check("array stats render succeeds", dq_render_stats(&ctx.result, &out));
    check_string("array stats exact",
                 "backend         array\n"
                 "capacity        8\n"
                 "limit           none\n"
                 "size            2\n"
                 "peakSize        2\n"
                 "operations      3\n"
                 "pushes          2\n"
                 "pops            0\n"
                 "reallocations   0\n"
                 "nodes           -\n"
                 "contents        [b, a]\n",
                 out.data);
    dq_buffer_free(&out);
    run_free(&ctx);

    /* exact stats: list */
    check("list stats run succeeds",
          run_text(&ctx, "push_back a\npush_front b\nsize\n", "list", false, 0, message,
                   sizeof message));
    dq_buffer_init(&out);
    check("list stats render succeeds", dq_render_stats(&ctx.result, &out));
    check_string("list stats exact",
                 "backend         list\n"
                 "capacity        -\n"
                 "limit           none\n"
                 "size            2\n"
                 "peakSize        2\n"
                 "operations      3\n"
                 "pushes          2\n"
                 "pops            0\n"
                 "reallocations   0\n"
                 "nodes           2\n"
                 "contents        [b, a]\n",
                 out.data);
    dq_buffer_free(&out);
    run_free(&ctx);

    /* stats with limit and reallocations */
    check("bounded stats run succeeds",
          run_text(&ctx,
                   "push_back v0\npush_back v1\npush_back v2\npush_back v3\npush_back v4\n"
                   "push_back v5\npush_back v6\npush_back v7\npush_back v8\n",
                   "array", true, 10, message, sizeof message));
    dq_buffer_init(&out);
    check("bounded stats render succeeds", dq_render_stats(&ctx.result, &out));
    check_contains("bounded stats capacity", out.data, "capacity        10\n");
    check_contains("bounded stats limit", out.data, "limit           10\n");
    check_contains("bounded stats reallocations", out.data, "reallocations   1\n");
    dq_buffer_free(&out);
    run_free(&ctx);

    /* stats empty contents */
    check("empty stats run succeeds",
          run_text(&ctx, "", "array", false, 0, message, sizeof message));
    dq_buffer_init(&out);
    check("empty stats render succeeds", dq_render_stats(&ctx.result, &out));
    check_contains("empty stats contents", out.data, "contents        []\n");
    dq_buffer_free(&out);
    run_free(&ctx);

    /* stats korean contents */
    check("korean stats run succeeds",
          run_text(&ctx, "push_back 안녕\npush_front 👋\n", "array", false, 0, message,
                   sizeof message));
    dq_buffer_init(&out);
    check("korean stats render succeeds", dq_render_stats(&ctx.result, &out));
    check_contains("korean stats contents", out.data, "contents        [👋, 안녕]\n");
    dq_buffer_free(&out);
    run_free(&ctx);

    /* exact JSON: array */
    check("array json run succeeds",
          run_text(&ctx, "push_back a\npush_front b\n", "array", false, 0, message,
                   sizeof message));
    dq_buffer_init(&out);
    check("array json render succeeds", dq_render_json(&ctx.result, &out));
    check_string("array json exact",
                 "{\n"
                 "  \"backend\": \"array\",\n"
                 "  \"capacity\": 8,\n"
                 "  \"limit\": null,\n"
                 "  \"size\": 2,\n"
                 "  \"peakSize\": 2,\n"
                 "  \"operations\": 2,\n"
                 "  \"pushes\": 2,\n"
                 "  \"pops\": 0,\n"
                 "  \"reallocations\": 0,\n"
                 "  \"nodes\": null,\n"
                 "  \"contents\": [\n"
                 "    \"b\",\n"
                 "    \"a\"\n"
                 "  ]\n"
                 "}\n",
                 out.data);
    dq_buffer_free(&out);
    run_free(&ctx);

    /* exact JSON: list with limit */
    check("list json run succeeds",
          run_text(&ctx, "push_back a\n", "list", true, 3, message, sizeof message));
    dq_buffer_init(&out);
    check("list json render succeeds", dq_render_json(&ctx.result, &out));
    check_string("list json exact",
                 "{\n"
                 "  \"backend\": \"list\",\n"
                 "  \"capacity\": null,\n"
                 "  \"limit\": 3,\n"
                 "  \"size\": 1,\n"
                 "  \"peakSize\": 1,\n"
                 "  \"operations\": 1,\n"
                 "  \"pushes\": 1,\n"
                 "  \"pops\": 0,\n"
                 "  \"reallocations\": 0,\n"
                 "  \"nodes\": 1,\n"
                 "  \"contents\": [\n"
                 "    \"a\"\n"
                 "  ]\n"
                 "}\n",
                 out.data);
    dq_buffer_free(&out);
    run_free(&ctx);

    /* JSON empty contents inline */
    check("empty json run succeeds",
          run_text(&ctx, "", "list", false, 0, message, sizeof message));
    dq_buffer_init(&out);
    check("empty json render succeeds", dq_render_json(&ctx.result, &out));
    check_contains("empty json contents", out.data, "  \"contents\": []\n");
    check_contains("empty json nodes", out.data, "  \"nodes\": 0,\n");
    dq_buffer_free(&out);
    run_free(&ctx);

    /* JSON escapes */
    check("escaped json run succeeds",
          run_text(&ctx, "push_back a\"b\npush_back c\\d\npush_back e\1f\n", "array", false, 0,
                   message, sizeof message));
    dq_buffer_init(&out);
    check("escaped json render succeeds", dq_render_json(&ctx.result, &out));
    check_contains("escaped json quote", out.data, "    \"a\\\"b\",\n");
    check_contains("escaped json backslash", out.data, "    \"c\\\\d\",\n");
    check_contains("escaped json control", out.data, "    \"e\\u0001f\"\n");
    dq_buffer_free(&out);
    run_free(&ctx);

    /* JSON NUL in value */
    {
        const unsigned char script[] = {'p', 'u', 's', 'h', '_', 'b', 'a', 'c', 'k', ' ', 'a',
                                        0x00, 'b', '\n'};
        dq_source source;
        dq_program program;
        dq_result result;
        check("nul source succeeds",
              dq_source_from_bytes(script, sizeof script, "s.dq", &source, message,
                                   sizeof message));
        check("nul parse succeeds",
              dq_parse_source(&source, &program, message, sizeof message));
        check("nul execute succeeds",
              dq_execute(&source, &program, "array", false, 0, &result, message,
                         sizeof message));
        dq_buffer_init(&out);
        check("nul json render succeeds", dq_render_json(&result, &out));
        check_contains("nul json escaped", out.data, "    \"a\\u0000b\"\n");
        dq_buffer_free(&out);
        dq_result_free(&result);
        dq_program_free(&program);
        dq_source_free(&source);
    }

    /* contents renderer */
    check("contents renderer run succeeds",
          run_text(&ctx, "push_back a\npush_back 안녕\npush_back 👋\n", "array", false, 0,
                   message, sizeof message));
    dq_buffer_init(&out);
    check("contents renderer succeeds", dq_render_contents(&ctx.result, &out));
    check_string("contents renderer text", "[a, 안녕, 👋]", out.data);
    dq_buffer_free(&out);
    run_free(&ctx);

    /* reports end with a newline */
    check("newline reports run succeeds",
          run_text(&ctx, "dump\n", "array", false, 0, message, sizeof message));
    dq_buffer_init(&out);
    check("stats newline render succeeds", dq_render_stats(&ctx.result, &out));
    check("stats ends with newline", out.length > 0 && out.data[out.length - 1] == '\n');
    dq_buffer_free(&out);
    dq_buffer_init(&out);
    check("json newline render succeeds", dq_render_json(&ctx.result, &out));
    check("json ends with newline", out.length > 0 && out.data[out.length - 1] == '\n');
    dq_buffer_free(&out);
    run_free(&ctx);
}

/* -- source reading from disk --------------------------------------------- */

static void file_checks(void)
{
    char message[512];
    dq_source source;

    check("missing file fails",
          !dq_read_source("/definitely/not/here.dq", stdin, &source, message, sizeof message));
    check_string("missing file message",
                 "cannot read '/definitely/not/here.dq': No such file or directory", message);

    const char *path = "/tmp/dq-test-source.dq";
    FILE *handle = fopen(path, "wb");
    if (handle != NULL) {
        fputs("push_back a\r\npush_front b\rdump", handle);
        fclose(handle);
        check("read sample file succeeds",
              dq_read_source(path, stdin, &source, message, sizeof message));
        check_size("read sample file lines", 3, source.line_count);
        check_string("read sample file name", path, source.name);
        dq_source_free(&source);
        remove(path);
    }

    const char *bad_path = "/tmp/dq-test-bad.dq";
    handle = fopen(bad_path, "wb");
    if (handle != NULL) {
        fputs("dump\n", handle);
        fputc(0xFF, handle);
        fclose(handle);
        check("read bad file fails",
              !dq_read_source(bad_path, stdin, &source, message, sizeof message));
        check_string("read bad file message",
                     "'/tmp/dq-test-bad.dq' is not valid UTF-8 (byte offset 5).", message);
        remove(bad_path);
    }
}

int main(void)
{
    decode_checks();
    split_checks();
    parse_checks();
    array_backend_checks();
    linked_backend_checks();
    engine_checks();
    render_checks();
    file_checks();

    if (checks_failed == 0) {
        printf("%d checks passed.\n", checks_run);
        return 0;
    }
    fprintf(stderr, "%d passed, %d failed.\n", checks_run - checks_failed, checks_failed);
    return 1;
}
