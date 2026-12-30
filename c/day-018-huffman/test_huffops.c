/*
 * Day 18 — tests for strict UTF-8 decoding, line splitting, parsing, the
 * Huffman coder (sorted frequency table, hand-written binary min-heap,
 * deterministic tree, iterative code generation, encode/decode), the engine
 * and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "huffops.h"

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

static void check_message(const char *name, const char *expected, const hf_buffer *error)
{
    check_bytes(name, expected, strlen(expected), error->data == NULL ? "" : error->data,
                error->length);
}

static hf_slice slice_of(const char *text)
{
    hf_slice slice = {text, strlen(text)};
    return slice;
}

static hf_slice slice_n(const char *text, size_t length)
{
    hf_slice slice = {text, length};
    return slice;
}

static const char *buffer_text(const hf_buffer *buffer)
{
    return buffer->data == NULL ? "" : buffer->data;
}

static void buffer_reset(hf_buffer *buffer)
{
    buffer->length = 0;
    if (buffer->data != NULL) {
        buffer->data[0] = '\0';
    }
}

static void message_reset(hf_buffer *message)
{
    buffer_reset(message);
}

/* Runs a script through decode, parse and execute. */
static bool run_bytes(const char *data, size_t length, hf_result *result, hf_buffer *error)
{
    hf_source source;
    if (!hf_source_from_bytes((const unsigned char *)data, length, "<test>", &source, error)) {
        return false;
    }
    hf_program program;
    if (!hf_parse_source(&source, &program, error)) {
        hf_source_free(&source);
        return false;
    }
    bool ok = hf_execute(&source, &program, result, error);
    hf_program_free(&program);
    hf_source_free(&source);
    return ok;
}

static bool run_text(const char *text, hf_result *result, hf_buffer *error)
{
    return run_bytes(text, strlen(text), result, error);
}

/* Builds a solver from explicit (symbol, freq) pairs. */
static void solver_add(hf_solver *solver, const uint32_t *symbols, const int64_t *freqs, size_t count,
                       hf_buffer *message)
{
    for (size_t index = 0; index < count; index++) {
        (void)hf_solver_set_freq(solver, symbols[index], freqs[index], message);
    }
}

static int64_t reference_wpl(const int64_t *input, size_t count)
{
    if (count == 0) {
        return 0;
    }
    if (count == 1) {
        return input[0];
    }
    int64_t *work = malloc(count * sizeof *work);
    if (work == NULL) {
        return -1;
    }
    size_t size = 0;
    for (size_t i = 0; i < count; i++) {
        int64_t value = input[i];
        size_t position = size;
        while (position > 0 && work[position - 1] > value) {
            work[position] = work[position - 1];
            position--;
        }
        work[position] = value;
        size++;
    }
    int64_t total = 0;
    while (size > 1) {
        int64_t sum = work[0] + work[1];
        total += sum;
        for (size_t i = 2; i < size; i++) {
            work[i - 2] = work[i];
        }
        size -= 2;
        size_t position = size;
        while (position > 0 && work[position - 1] > sum) {
            work[position] = work[position - 1];
            position--;
        }
        work[position] = sum;
        size++;
    }
    free(work);
    return total;
}

static uint64_t rng_state = 88172645463325252ULL;

static uint64_t next_random(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

/* 1. Source decoding and line splitting ----------------------------------- */

static void source_tests(void)
{
    hf_buffer error;
    hf_buffer_init(&error);

    hf_source source;
    bool ok = hf_source_from_bytes((const unsigned char *)"text 가👋\nbuild\n", 19, "<t>",
                                   &source, &error);
    check("source valid utf8", ok);
    check_size("source text length", 19, source.text_len);
    check_size("source line count", 2, source.line_count);
    hf_source_free(&source);

    ok = hf_source_from_bytes((const unsigned char *)"\xEF\xBB\xBFtext a\r\nbuild\rdecode a",
                              25, "<t>", &source, &error);
    check("source BOM and mixed line endings", ok);
    check_size("source bom dropped length", 22, source.text_len);
    check_size("source mixed line count", 3, source.line_count);
    check_bytes("source line 1", "text a", 6, source.lines[0].ptr, source.lines[0].len);
    check_bytes("source line 2", "build", 5, source.lines[1].ptr, source.lines[1].len);
    check_bytes("source line 3", "decode a", 8, source.lines[2].ptr, source.lines[2].len);
    hf_source_free(&source);

    ok = hf_source_from_bytes((const unsigned char *)"\xEF\xBB\xBF\xEF\xBB\xBFtext a", 11,
                              "<t>", &source, &error);
    check("source double BOM keeps one", ok);
    check_size("source double BOM length", 8, source.text_len);
    check_bytes("source double BOM text", "\xEF\xBB\xBFtext a", 8, source.text,
                source.text_len);
    hf_source_free(&source);

    ok = hf_source_from_bytes((const unsigned char *)"abc\xFF", 4, "<t>", &source, &error);
    check("source invalid utf8 rejected", !ok);
    check_message("source invalid utf8 message",
                  "'<t>' is not valid UTF-8 (byte offset 3).", &error);

    ok = hf_source_from_bytes((const unsigned char *)"\xED\xA0\x80", 3, "s.huff", &source,
                              &error);
    check("source surrogate rejected", !ok);
    check_message("source surrogate message", "'s.huff' is not valid UTF-8 (byte offset 0).",
                  &error);

    ok = hf_source_from_bytes((const unsigned char *)"\xC0\xAF", 2, "s", &source, &error);
    check("source overlong rejected", !ok);
    check_message("source overlong message", "'s' is not valid UTF-8 (byte offset 0).",
                  &error);

    ok = hf_source_from_bytes((const unsigned char *)"a\x00" "b", 3, "<t>", &source, &error);
    check("source embedded NUL valid", ok);
    check_size("source embedded NUL length", 3, source.text_len);
    hf_source_free(&source);

    ok = hf_source_from_bytes((const unsigned char *)"a\n", 2, "<t>", &source, &error);
    check("source trailing newline no extra line", ok);
    check_size("source trailing newline line count", 1, source.line_count);
    hf_source_free(&source);

    ok = hf_source_from_bytes((const unsigned char *)"", 0, "<t>", &source, &error);
    check("source empty valid", ok);
    check_size("source empty line count", 0, source.line_count);
    hf_source_free(&source);

    hf_buffer_free(&error);
}

/* 2. Parser tests --------------------------------------------------------- */

static bool parse_single_n(const char *line, size_t length, hf_op *op, bool *has_op,
                           hf_buffer *error)
{
    hf_source source;
    memset(&source, 0, sizeof source);
    source.name = (char *)"<p>";
    hf_slice slice = {line, length};
    source.text = (char *)line;
    source.text_len = slice.len;
    source.lines = &slice;
    source.line_count = 1;
    hf_program program;
    bool ok = hf_parse_source(&source, &program, error);
    if (!ok) {
        hf_program_free(&program);
        return false;
    }
    *has_op = program.count == 1;
    if (*has_op) {
        *op = program.ops[0];
    }
    hf_program_free(&program);
    return true;
}

static bool parse_single(const char *line, hf_op *op, bool *has_op, hf_buffer *error)
{
    return parse_single_n(line, strlen(line), op, has_op, error);
}

static void parse_error_case(const char *name, const char *line, const char *expected)
{
    hf_op op;
    bool has_op = false;
    hf_buffer error;
    hf_buffer_init(&error);
    bool ok = parse_single(line, &op, &has_op, &error);
    check(name, !ok);
    check_message(name, expected, &error);
    hf_buffer_free(&error);
}

static void parse_error_case_n(const char *name, const char *line, size_t length,
                               const char *expected, size_t expected_len)
{
    hf_op op;
    bool has_op = false;
    hf_buffer error;
    hf_buffer_init(&error);
    bool ok = parse_single_n(line, length, &op, &has_op, &error);
    check(name, !ok);
    check_bytes(name, expected, expected_len, error.data == NULL ? "" : error.data,
                error.length);
    hf_buffer_free(&error);
}

static void parser_tests(void)
{
    hf_buffer error;
    hf_buffer_init(&error);
    hf_op op;
    bool has_op = false;

    check("parse blank", parse_single("   \t", &op, &has_op, &error) && !has_op);
    check("parse comment", parse_single("  # comment", &op, &has_op, &error) && !has_op);
    check("parse hash token not comment",
          parse_single("text #tag", &op, &has_op, &error) && has_op
              && op.kind == HF_TEXT && op.arg_count == 1
              && op.args[0].len == 4 && memcmp(op.args[0].ptr, "#tag", 4) == 0);

    check("parse clearText",
          parse_single("clearText", &op, &has_op, &error) && op.kind == HF_CLEAR_TEXT
              && op.column == 1);
    check("parse build", parse_single("build", &op, &has_op, &error) && op.kind == HF_BUILD);
    check("parse codes", parse_single("codes", &op, &has_op, &error) && op.kind == HF_CODES);
    check("parse tree", parse_single("tree", &op, &has_op, &error) && op.kind == HF_TREE);
    check("parse dump", parse_single("dump", &op, &has_op, &error) && op.kind == HF_DUMP);
    check("parse clear", parse_single("clear", &op, &has_op, &error) && op.kind == HF_CLEAR);

    check("parse text omitted",
          parse_single("  text", &op, &has_op, &error) && op.kind == HF_TEXT
              && op.arg_count == 0 && op.column == 3);
    check("parse text token",
          parse_single("\ttext\t\tab\t", &op, &has_op, &error) && op.kind == HF_TEXT
              && op.arg_count == 1 && op.column == 2 && op.args[0].len == 2
              && memcmp(op.args[0].ptr, "ab", 2) == 0);
    check("parse encode token",
          parse_single("encode a", &op, &has_op, &error) && op.kind == HF_ENCODE
              && op.arg_count == 1);
    check("parse decode token",
          parse_single("decode 0101", &op, &has_op, &error) && op.kind == HF_DECODE
              && op.args[0].len == 4);
    check("parse decode omitted",
          parse_single("decode", &op, &has_op, &error) && op.kind == HF_DECODE
              && op.arg_count == 0);

    /* String tokens are verbatim: quotes, Korean, emoji, U+E000, NUL. */
    check("parse quoted token",
          parse_single("text \"\"", &op, &has_op, &error) && op.args[0].len == 2
              && memcmp(op.args[0].ptr, "\"\"", 2) == 0);
    {
        const char token[] = "가👋\xEE\x80\x80";
        char line[64];
        snprintf(line, sizeof line, "text %s", token);
        check("parse unicode token",
              parse_single(line, &op, &has_op, &error) && op.arg_count == 1
                  && op.args[0].len == strlen(token)
                  && memcmp(op.args[0].ptr, token, strlen(token)) == 0);
    }

    /* freq: symbols and counts. */
    check("parse freq ascii",
          parse_single("freq a 3", &op, &has_op, &error) && op.kind == HF_FREQ
              && op.symbol == 'a' && op.freq == 3);
    check("parse freq leading zeros",
          parse_single("freq a 0007", &op, &has_op, &error) && op.freq == 7);
    check("parse freq emoji",
          parse_single("freq 👋 5", &op, &has_op, &error) && op.symbol == 0x1F44B
              && op.freq == 5);
    check("parse freq private use",
          parse_single("freq \xEE\x80\x80 5", &op, &has_op, &error) && op.symbol == 0xE000);
    check("parse freq NUL", parse_single_n("freq \x00" " 5", 8, &op, &has_op, &error)
                                && op.symbol == 0 && op.freq == 5);
    check("parse freq max",
          parse_single("freq a 9223372036854775807", &op, &has_op, &error)
              && op.freq == 9223372036854775807LL);
    check("parse freq zero", parse_single("freq a 0", &op, &has_op, &error) && op.freq == 0);
    check("parse freq column with unicode command",
          parse_single("  freq 가 3", &op, &has_op, &error) && op.column == 3
              && op.symbol == 0xAC00);

    parse_error_case("parse unknown command", "  bogus a",
                     "<p>: line 1, column 3: unknown command 'bogus'.");
    parse_error_case("parse freq missing args", "freq a",
                     "<p>: line 1, column 5: freq requires 2 arguments.");
    parse_error_case("parse freq no args", "freq",
                     "<p>: line 1, column 5: freq requires 2 arguments.");
    parse_error_case("parse build extra", "build now",
                     "<p>: line 1, column 7: unexpected argument 'now'.");
    parse_error_case("parse text extra", "text a b",
                     "<p>: line 1, column 8: unexpected argument 'b'.");
    parse_error_case("parse freq extra", "freq a 1 extra",
                     "<p>: line 1, column 10: unexpected argument 'extra'.");
    parse_error_case("parse decode extra", "decode 01 10",
                     "<p>: line 1, column 11: unexpected argument '10'.");
    parse_error_case("parse freq multi symbol", "freq ab 2",
                     "<p>: line 1, column 6: invalid symbol 'ab': expected a single code point.");
    parse_error_case("parse freq two hangul", "freq 가나 2",
                     "<p>: line 1, column 6: invalid symbol '가나': expected a single code point.");
    {
        static const char nul_symbol_error[] =
            "<p>: line 1, column 6: invalid symbol '\x00" "a': expected a single code point.";
        parse_error_case_n("parse freq NUL+a symbol", "freq \x00" "a 2", 9,
                           nul_symbol_error, sizeof nul_symbol_error - 1);
    }
    parse_error_case("parse freq negative", "freq a -1",
                     "<p>: line 1, column 8: invalid frequency '-1': expected a non-negative integer.");
    parse_error_case("parse freq decimal", "freq a 1.5",
                     "<p>: line 1, column 8: invalid frequency '1.5': expected a non-negative integer.");
    parse_error_case("parse freq letter", "freq a x",
                     "<p>: line 1, column 8: invalid frequency 'x': expected a non-negative integer.");
    parse_error_case("parse freq exceeds", "freq a 9223372036854775808",
                     "<p>: line 1, column 8: invalid frequency '9223372036854775808': exceeds 9223372036854775807.");
    parse_error_case("parse freq unicode count column", "freq 👋 -2",
                     "<p>: line 1, column 8: invalid frequency '-2': expected a non-negative integer.");

    /* Whole script: comment/blank skips, first error stops the parse. */
    {
        const char *script = "# c\ntext ab\n\nbuild\nencode a\ndecode 01\ncodes\ntree\ndump\nclear\n";
        hf_source source;
        check("parse script source",
              hf_source_from_bytes((const unsigned char *)script, strlen(script), "<s>",
                                   &source, &error));
        hf_program program;
        check("parse script ok", hf_parse_source(&source, &program, &error));
        check_size("parse script op count", 8, program.count);
        check("parse script lines", program.ops[0].line == 2 && program.ops[1].line == 4
                                        && program.ops[7].line == 10);
        hf_program_free(&program);
        hf_source_free(&source);

        const char *bad = "text ab\nbuild\nnope\ncodes\n";
        check("parse script bad source",
              hf_source_from_bytes((const unsigned char *)bad, strlen(bad), "<s>", &source,
                                   &error));
        check("parse script stops at first error", !hf_parse_source(&source, &program, &error));
        check_message("parse script error message",
                      "<s>: line 3, column 1: unknown command 'nope'.", &error);
        hf_program_free(&program);
        hf_source_free(&source);
    }

    hf_buffer_free(&error);
}

/* 3. Solver: frequency table and invalidation ----------------------------- */

static void freq_tests(void)
{
    hf_solver solver;
    hf_solver_init(&solver);
    hf_buffer message;
    hf_buffer_init(&message);
    hf_buffer out;
    hf_buffer_init(&out);

    check("fresh symbol count", solver.freq_count == 0 && !solver.built);
    check("dump empty", hf_solver_dump(&solver, &out));
    check_string("dump empty text", "symbols: 0\nbuilt: no\n", buffer_text(&out));

    /* Insertion order becomes code-point order. */
    buffer_reset(&out);
    (void)hf_solver_set_freq(&solver, 'r', 2, &message);
    (void)hf_solver_set_freq(&solver, 'a', 5, &message);
    (void)hf_solver_set_freq(&solver, 0x1F44B, 1, &message);
    (void)hf_solver_set_freq(&solver, 0xAC00, 3, &message);
    (void)hf_solver_set_freq(&solver, 'b', 2, &message);
    check_size("freq table count", 5, solver.freq_count);
    check("freq table sorted symbols",
          solver.freqs[0].symbol == 'a' && solver.freqs[1].symbol == 'b'
              && solver.freqs[2].symbol == 'r' && solver.freqs[3].symbol == 0xAC00
              && solver.freqs[4].symbol == 0x1F44B);
    check("dump populated", hf_solver_dump(&solver, &out));
    check_string("dump populated text",
                 "symbols: 5\nbuilt: no\n"
                 "a (U+0061): 5\nb (U+0062): 2\nr (U+0072): 2\n가 (U+AC00): 3\n👋 (U+1F44B): 1\n",
                 buffer_text(&out));

    /* Overwrite, remove, remove missing no-op. */
    (void)hf_solver_set_freq(&solver, 'a', 7, &message);
    check("freq overwrite", solver.freqs[0].freq == 7 && solver.freq_count == 5);
    (void)hf_solver_set_freq(&solver, 'b', 0, &message);
    check_size("freq zero removes", 4, solver.freq_count);
    check("freq zero removed symbol", solver.freqs[1].symbol == 'r');
    (void)hf_solver_set_freq(&solver, 'z', 0, &message);
    check_size("freq zero missing is noop", 4, solver.freq_count);

    /* NUL symbol display. */
    hf_solver nulsolver;
    hf_solver_init(&nulsolver);
    (void)hf_solver_set_freq(&nulsolver, 0, 4, &message);
    (void)hf_solver_set_freq(&nulsolver, 'a', 1, &message);
    buffer_reset(&out);
    check("dump nul", hf_solver_dump(&nulsolver, &out));
    check_string("dump nul text",
                 "symbols: 2\nbuilt: no\n\\u0000 (U+0000): 4\na (U+0061): 1\n",
                 buffer_text(&out));
    hf_solver_free(&nulsolver);

    /* Text derives the frequency table by code point. */
    hf_solver textsolver;
    hf_solver_init(&textsolver);
    hf_slice text = slice_of("abracadabra");
    check("set text", hf_solver_set_text(&textsolver, &text, &message));
    buffer_reset(&out);
    check("dump abracadabra", hf_solver_dump(&textsolver, &out));
    check_string("dump abracadabra text",
                 "symbols: 5\nbuilt: no\n"
                 "a (U+0061): 5\nb (U+0062): 2\nc (U+0063): 1\nd (U+0064): 1\nr (U+0072): 2\n",
                 buffer_text(&out));
    check_size("text stored length", 11, textsolver.text_len);

    /* Unicode ordering: U+AC00 < U+B098 < U+E000 < U+1F44B. */
    hf_slice unicode = slice_of("가나가👋\xEE\x80\x80가");
    check("set unicode text", hf_solver_set_text(&textsolver, &unicode, &message));
    buffer_reset(&out);
    check("dump unicode", hf_solver_dump(&textsolver, &out));
    check_string("dump unicode text",
                 "symbols: 4\nbuilt: no\n"
                 "가 (U+AC00): 3\n나 (U+B098): 1\n\xEE\x80\x80 (U+E000): 1\n👋 (U+1F44B): 1\n",
                 buffer_text(&out));

    /* clearText empties text and table. */
    check("build before clearText", hf_solver_build(&textsolver, &message));
    hf_solver_clear_text(&textsolver);
    check("clearText empties", textsolver.text_len == 0 && textsolver.freq_count == 0
                                   && !textsolver.built);

    /* text replaces explicit freqs; freq updates the same table. */
    hf_solver mixedsolver;
    hf_solver_init(&mixedsolver);
    (void)hf_solver_set_freq(&mixedsolver, 'z', 9, &message);
    (void)hf_solver_set_freq(&mixedsolver, 'a', 2, &message);
    hf_slice aa = slice_of("aa");
    check("text replaces freqs", hf_solver_set_text(&mixedsolver, &aa, &message));
    check("text replaced table", mixedsolver.freq_count == 1 && mixedsolver.freqs[0].symbol == 'a'
                                     && mixedsolver.freqs[0].freq == 2);
    (void)hf_solver_set_freq(&mixedsolver, 'b', 5, &message);
    (void)hf_solver_set_freq(&mixedsolver, 'c', 3, &message);
    check("freq edits text table", mixedsolver.freq_count == 3
                                       && mixedsolver.freqs[1].symbol == 'b'
                                       && mixedsolver.freqs[1].freq == 5);
    hf_solver_free(&mixedsolver);

    /* NUL inside text. */
    hf_slice nultext = slice_n("a\x00" "a", 3);
    check("set text with NUL", hf_solver_set_text(&textsolver, &nultext, &message));
    buffer_reset(&out);
    check("dump text with NUL", hf_solver_dump(&textsolver, &out));
    check_string("dump text with NUL text",
                 "symbols: 2\nbuilt: no\n\\u0000 (U+0000): 1\na (U+0061): 2\n",
                 buffer_text(&out));

    /* Empty text via NULL. */
    check("set empty text", hf_solver_set_text(&textsolver, NULL, &message));
    check("empty text table", textsolver.text_len == 0 && textsolver.freq_count == 0);

    hf_solver_free(&textsolver);
    hf_solver_free(&solver);
    hf_buffer_free(&message);
    hf_buffer_free(&out);
}

/* 4. Solver: building, codes, tree ---------------------------------------- */

static void set_freqs_solver(hf_solver *solver, const uint32_t *symbols, const int64_t *freqs,
                             size_t count, hf_buffer *message)
{
    hf_solver_init(solver);
    solver_add(solver, symbols, freqs, count, message);
}

static void build_tests(void)
{
    hf_buffer message;
    hf_buffer_init(&message);
    hf_buffer out;
    hf_buffer_init(&out);

    /* No symbols: build is a runtime error. */
    hf_solver empty;
    hf_solver_init(&empty);
    check("build empty fails", !hf_solver_build(&empty, &message));
    check_message("build empty message", "cannot build a Huffman tree with no symbols.",
                  &message);
    check("build empty counters", empty.builds == 0 && !empty.built);
    check("codes without tree fails", !hf_solver_codes(&empty, &out, &message));
    check_message("codes without tree message", "no Huffman tree has been built.", &message);
    check("tree without tree fails", !hf_solver_tree(&empty, &out, &message));
    check_message("tree without tree message", "no Huffman tree has been built.", &message);
    hf_slice one = slice_of("a");
    check("encode without tree fails", !hf_solver_encode(&empty, &one, &out, &message));
    check_message("encode without tree message", "no Huffman tree has been built.", &message);
    check("decode without tree fails", !hf_solver_decode(&empty, &one, &out, &message));
    check_message("decode without tree message", "no Huffman tree has been built.", &message);
    hf_solver_free(&empty);

    /* Single symbol: code "0". */
    {
        uint32_t symbols[] = {'x'};
        int64_t freqs[] = {7};
        hf_solver solver;
        set_freqs_solver(&solver, symbols, freqs, 1, &message);
        check("single build", hf_solver_build(&solver, &message));
        check("single built", solver.built && solver.node_count == 1);
        buffer_reset(&out);
        check("single codes", hf_solver_codes(&solver, &out, &message));
        check_string("single codes text", "x (U+0078, freq=7): 0\n", buffer_text(&out));
        buffer_reset(&out);
        check("single tree", hf_solver_tree(&solver, &out, &message));
        check_string("single tree text", "freq=7 x (U+0078)\n", buffer_text(&out));
        check_size("single pushes", 1, solver.heap_pushes);
        check_size("single pops", 0, solver.heap_pops);
        check_size("single comparisons", 0, solver.comparisons);
        check_size("single merges", 0, solver.merges);
        check_size("single builds", 1, solver.builds);
        hf_solver_free(&solver);
    }

    /* Two equal symbols: smaller code point goes left. */
    {
        uint32_t symbols[] = {'b', 'a'};
        int64_t freqs[] = {1, 1};
        hf_solver solver;
        set_freqs_solver(&solver, symbols, freqs, 2, &message);
        check("two build", hf_solver_build(&solver, &message));
        buffer_reset(&out);
        check("two codes", hf_solver_codes(&solver, &out, &message));
        check_string("two codes text",
                     "a (U+0061, freq=1): 0\nb (U+0062, freq=1): 1\n", buffer_text(&out));
        buffer_reset(&out);
        check("two tree", hf_solver_tree(&solver, &out, &message));
        check_string("two tree text",
                     "freq=2 internal\n  freq=1 a (U+0061)\n  freq=1 b (U+0062)\n",
                     buffer_text(&out));
        check_size("two pushes", 3, solver.heap_pushes);
        check_size("two pops", 2, solver.heap_pops);
        check_size("two comparisons", 1, solver.comparisons);
        check_size("two merges", 1, solver.merges);
        check_size("two tree nodes", 3, solver.node_count);
        hf_solver_free(&solver);
    }

    /* Four equal weights: deterministic balanced tree. */
    {
        uint32_t symbols[] = {'a', 'b', 'c', 'd'};
        int64_t freqs[] = {1, 1, 1, 1};
        hf_solver solver;
        set_freqs_solver(&solver, symbols, freqs, 4, &message);
        check("four build", hf_solver_build(&solver, &message));
        buffer_reset(&out);
        check("four codes", hf_solver_codes(&solver, &out, &message));
        check_string("four codes text",
                     "a (U+0061, freq=1): 00\nb (U+0062, freq=1): 01\n"
                     "c (U+0063, freq=1): 10\nd (U+0064, freq=1): 11\n",
                     buffer_text(&out));
        buffer_reset(&out);
        check("four tree", hf_solver_tree(&solver, &out, &message));
        check_string("four tree text",
                     "freq=4 internal\n"
                     "  freq=2 internal\n"
                     "    freq=1 a (U+0061)\n"
                     "    freq=1 b (U+0062)\n"
                     "  freq=2 internal\n"
                     "    freq=1 c (U+0063)\n"
                     "    freq=1 d (U+0064)\n",
                     buffer_text(&out));
        check_size("four pushes", 7, solver.heap_pushes);
        check_size("four pops", 6, solver.heap_pops);
        check_size("four comparisons", 9, solver.comparisons);
        check_size("four merges", 3, solver.merges);
        check_size("four nodes", 7, solver.node_count);
        hf_solver_free(&solver);
    }

    /* abracadabra. */
    {
        hf_solver solver;
        hf_solver_init(&solver);
        hf_slice text = slice_of("abracadabra");
        check("abra set text", hf_solver_set_text(&solver, &text, &message));
        check("abra build", hf_solver_build(&solver, &message));
        buffer_reset(&out);
        check("abra codes", hf_solver_codes(&solver, &out, &message));
        check_string("abra codes text",
                     "a (U+0061, freq=5): 0\nb (U+0062, freq=2): 110\n"
                     "c (U+0063, freq=1): 100\nd (U+0064, freq=1): 101\n"
                     "r (U+0072, freq=2): 111\n",
                     buffer_text(&out));
        buffer_reset(&out);
        check("abra tree", hf_solver_tree(&solver, &out, &message));
        check_string("abra tree text",
                     "freq=11 internal\n"
                     "  freq=5 a (U+0061)\n"
                     "  freq=6 internal\n"
                     "    freq=2 internal\n"
                     "      freq=1 c (U+0063)\n"
                     "      freq=1 d (U+0064)\n"
                     "    freq=4 internal\n"
                     "      freq=2 b (U+0062)\n"
                     "      freq=2 r (U+0072)\n",
                     buffer_text(&out));
        check_size("abra pushes", 9, solver.heap_pushes);
        check_size("abra pops", 8, solver.heap_pops);
        check_size("abra comparisons", 17, solver.comparisons);
        check_size("abra merges", 4, solver.merges);

        /* Rebuild is deterministic and counts again. */
        hf_buffer first;
        hf_buffer_init(&first);
        check("abra first codes", hf_solver_codes(&solver, &first, &message));
        check("abra rebuild", hf_solver_build(&solver, &message));
        buffer_reset(&out);
        check("abra second codes", hf_solver_codes(&solver, &out, &message));
        check_string("abra rebuild deterministic", buffer_text(&first), buffer_text(&out));
        check_size("abra rebuild builds", 2, solver.builds);
        check_size("abra rebuild pushes", 18, solver.heap_pushes);
        check_size("abra rebuild pops", 16, solver.heap_pops);
        check_size("abra rebuild comparisons", 34, solver.comparisons);
        check_size("abra rebuild merges", 8, solver.merges);
        hf_buffer_free(&first);
        hf_solver_free(&solver);
    }

    /* Frequency overflow and exact boundary. */
    {
        uint32_t symbols[] = {'a', 'b'};
        int64_t freqs[] = {9223372036854775807LL, 1};
        hf_solver solver;
        set_freqs_solver(&solver, symbols, freqs, 2, &message);
        check("overflow fails", !hf_solver_build(&solver, &message));
        check_message("overflow message", "frequency overflow.", &message);
        check("overflow leaves state", !solver.built && solver.builds == 0
                                           && solver.heap_pushes == 0 && solver.merges == 0);
        hf_solver_free(&solver);

        int64_t boundary[] = {9223372036854775806LL, 1};
        set_freqs_solver(&solver, symbols, boundary, 2, &message);
        check("overflow boundary ok", hf_solver_build(&solver, &message));
        check("overflow boundary root", solver.node_count == 3
                                            && solver.nodes[solver.root].freq
                                                   == 9223372036854775807LL);
        hf_solver_free(&solver);

        uint32_t three_symbols[] = {'a', 'b', 'c'};
        int64_t three_freqs[] = {4611686018427387905LL, 4611686018427387905LL, 1};
        set_freqs_solver(&solver, three_symbols, three_freqs, 3, &message);
        check("overflow second merge", !hf_solver_build(&solver, &message));
        check_message("overflow second merge message", "frequency overflow.", &message);
        check("overflow second merge state", !solver.built);
        hf_solver_free(&solver);
    }

    /* Mutation invalidates the built tree. */
    {
        uint32_t symbols[] = {'a', 'b'};
        int64_t freqs[] = {1, 2};
        hf_solver solver;
        set_freqs_solver(&solver, symbols, freqs, 2, &message);
        check("invalidate build", hf_solver_build(&solver, &message));
        check_size("invalidate nodes", 3, solver.node_count);
        (void)hf_solver_set_freq(&solver, 'a', 3, &message);
        check("freq invalidates", !solver.built && solver.node_count == 0);
        check("codes after invalidation fails", !hf_solver_codes(&solver, &out, &message));
        check_message("codes after invalidation message", "no Huffman tree has been built.",
                      &message);
        hf_solver_free(&solver);

        hf_solver_init(&solver);
        hf_slice text = slice_of("ab");
        check("text invalidate set", hf_solver_set_text(&solver, &text, &message));
        check("text invalidate build", hf_solver_build(&solver, &message));
        hf_slice other = slice_of("abc");
        check("text invalidate change", hf_solver_set_text(&solver, &other, &message));
        check("text invalidates", !solver.built && solver.node_count == 0);
        hf_solver_free(&solver);
    }

    hf_buffer_free(&message);
    hf_buffer_free(&out);
}

/* 5. Solver: encode and decode -------------------------------------------- */

static void encode_decode_tests(void)
{
    hf_buffer message;
    hf_buffer_init(&message);
    hf_buffer out;
    hf_buffer_init(&out);

    hf_solver solver;
    hf_solver_init(&solver);
    hf_slice text = slice_of("abracadabra");
    (void)hf_solver_set_text(&solver, &text, &message);
    (void)hf_solver_build(&solver, &message);

    /* encode current text */
    check("encode current", hf_solver_encode(&solver, NULL, &out, &message));
    check_string("encode current text", "01101110100010101101110\n", buffer_text(&out));
    check_size("encode count", 1, solver.encodes);
    check_u64("encoded bits", 23, solver.encoded_bits);
    check("last code length set", solver.has_last_code_length
                                      && solver.last_code_length == 23);

    /* encode explicit token */
    buffer_reset(&out);
    hf_slice cab = slice_of("cab");
    check("encode token", hf_solver_encode(&solver, &cab, &out, &message));
    check_string("encode token text", "1000110\n", buffer_text(&out));
    check_u64("encoded bits cumulative", 30, solver.encoded_bits);
    check_size("last code length updated", 7, solver.last_code_length);

    /* encode empty token (omitted token -> "") */
    buffer_reset(&out);
    hf_slice empty = {NULL, 0};
    check("encode empty token", hf_solver_encode(&solver, &empty, &out, &message));
    check_string("encode empty token text", "\n", buffer_text(&out));
    check_size("empty encode counts", 3, solver.encodes);
    check_size("empty encode last length", 0, solver.last_code_length);

    /* encode unknown symbol: counters untouched */
    buffer_reset(&out);
    hf_slice az = slice_of("az");
    check("encode unknown fails", !hf_solver_encode(&solver, &az, &out, &message));
    check_message("encode unknown message",
                  "symbol z (U+007A) is not in the frequency table.", &message);
    check("encode unknown output untouched", out.length == 0);
    check_size("encode unknown no counter", 3, solver.encodes);

    /* emoji unknown */
    hf_slice emoji = slice_of("👋");
    check("encode unknown emoji fails", !hf_solver_encode(&solver, &emoji, &out, &message));
    check_message("encode unknown emoji message",
                  "symbol 👋 (U+1F44B) is not in the frequency table.", &message);

    /* decode round trip */
    buffer_reset(&out);
    hf_slice bits = slice_of("01101110100010101101110");
    check("decode round trip", hf_solver_decode(&solver, &bits, &out, &message));
    check_string("decode round trip text", "abracadabra\n", buffer_text(&out));
    check_size("decode count", 1, solver.decodes);
    check_u64("decoded chars", 11, solver.decoded_chars);

    /* decode empty (omitted) */
    buffer_reset(&out);
    check("decode omitted", hf_solver_decode(&solver, NULL, &out, &message));
    check_string("decode omitted text", "\n", buffer_text(&out));
    check_size("decode omitted count", 2, solver.decodes);

    /* decode incomplete */
    buffer_reset(&out);
    hf_slice incomplete = slice_of("11");
    check("decode incomplete fails", !hf_solver_decode(&solver, &incomplete, &out, &message));
    check_message("decode incomplete message",
                  "invalid bitstring: incomplete code at end.", &message);
    check_size("decode incomplete no counter", 2, solver.decodes);
    check_u64("decode incomplete no chars", 11, solver.decoded_chars);

    /* decode unexpected characters */
    const char *bad_bits[] = {"2", "0x", "안", "👋"};
    const char *bad_messages[] = {
        "invalid bitstring: unexpected character '2'.",
        "invalid bitstring: unexpected character 'x'.",
        "invalid bitstring: unexpected character '안'.",
        "invalid bitstring: unexpected character '👋'.",
    };
    for (size_t i = 0; i < 4; i++) {
        hf_slice bad = slice_of(bad_bits[i]);
        buffer_reset(&out);
        check("decode unexpected fails", !hf_solver_decode(&solver, &bad, &out, &message));
        check_message("decode unexpected message", bad_messages[i], &message);
    }
    check_size("decode unexpected no counter", 2, solver.decodes);
    hf_solver_free(&solver);

    /* control character escape in the message */
    {
        uint32_t symbols[] = {'a', 'b'};
        int64_t freqs[] = {1, 1};
        hf_solver small;
        set_freqs_solver(&small, symbols, freqs, 2, &message);
        check("small build", hf_solver_build(&small, &message));
        hf_slice bad = slice_n("0\x7F", 2);
        check("decode DEL fails", !hf_solver_decode(&small, &bad, &out, &message));
        check_message("decode DEL message",
                      "invalid bitstring: unexpected character '\\u007F'.", &message);
        hf_solver_free(&small);
    }

    /* single-symbol tree */
    {
        uint32_t symbols[] = {'x'};
        int64_t freqs[] = {5};
        hf_solver single;
        set_freqs_solver(&single, symbols, freqs, 1, &message);
        check("single encode build", hf_solver_build(&single, &message));
        hf_slice zeros = slice_of("000");
        buffer_reset(&out);
        check("single decode zeros", hf_solver_decode(&single, &zeros, &out, &message));
        check_string("single decode text", "xxx\n", buffer_text(&out));
        hf_slice empty_bits = {NULL, 0};
        buffer_reset(&out);
        check("single decode empty", hf_solver_decode(&single, &empty_bits, &out, &message));
        check_string("single decode empty text", "\n", buffer_text(&out));
        hf_slice one_bit = slice_of("1");
        check("single decode 1 fails", !hf_solver_decode(&single, &one_bit, &out, &message));
        check_message("single decode 1 message",
                      "invalid bitstring: bit '1' does not match any code.", &message);
        hf_slice mixed = slice_of("0001");
        check("single decode 0001 fails", !hf_solver_decode(&single, &mixed, &out, &message));
        check_message("single decode 0001 message",
                      "invalid bitstring: bit '1' does not match any code.", &message);
        hf_slice zero_two = slice_of("02");
        check("single decode 02 fails", !hf_solver_decode(&single, &zero_two, &out, &message));
        check_message("single decode 02 message",
                      "invalid bitstring: unexpected character '2'.", &message);
        hf_slice xxx = slice_of("xxx");
        buffer_reset(&out);
        check("single encode xxx", hf_solver_encode(&single, &xxx, &out, &message));
        check_string("single encode xxx text", "000\n", buffer_text(&out));
        hf_solver_free(&single);
    }

    /* two-symbol tree */
    {
        uint32_t symbols[] = {'a', 'b'};
        int64_t freqs[] = {1, 1};
        hf_solver two;
        set_freqs_solver(&two, symbols, freqs, 2, &message);
        check("two encode build", hf_solver_build(&two, &message));
        hf_slice bits = slice_of("0101");
        buffer_reset(&out);
        check("two decode abab", hf_solver_decode(&two, &bits, &out, &message));
        check_string("two decode text", "abab\n", buffer_text(&out));
        check_u64("two decoded chars", 4, two.decoded_chars);
        hf_solver_free(&two);
    }

    /* unicode and NUL round trip */
    {
        hf_solver uni;
        hf_solver_init(&uni);
        hf_slice uni_text = slice_of("가나가👋\xEE\x80\x80가");
        (void)hf_solver_set_text(&uni, &uni_text, &message);
        check("uni build", hf_solver_build(&uni, &message));
        buffer_reset(&out);
        check("uni encode", hf_solver_encode(&uni, NULL, &out, &message));
        size_t bits_len = out.length - 1;
        char *bits_copy = malloc(bits_len + 1);
        memcpy(bits_copy, out.data, bits_len);
        bits_copy[bits_len] = '\0';
        hf_slice encoded = {bits_copy, bits_len};
        buffer_reset(&out);
        check("uni decode", hf_solver_decode(&uni, &encoded, &out, &message));
        check_string("uni round trip text", "가나가👋\xEE\x80\x80가\n", buffer_text(&out));
        free(bits_copy);
        hf_solver_free(&uni);

        hf_solver nul;
        hf_solver_init(&nul);
        hf_slice nul_text = slice_n("a\x00" "b\x00" "a", 5);
        (void)hf_solver_set_text(&nul, &nul_text, &message);
        check("nul build", hf_solver_build(&nul, &message));
        buffer_reset(&out);
        check("nul encode", hf_solver_encode(&nul, NULL, &out, &message));
        size_t nul_bits_len = out.length - 1;
        char *nul_bits = malloc(nul_bits_len + 1);
        memcpy(nul_bits, out.data, nul_bits_len);
        nul_bits[nul_bits_len] = '\0';
        hf_slice nul_encoded = {nul_bits, nul_bits_len};
        buffer_reset(&out);
        check("nul decode", hf_solver_decode(&nul, &nul_encoded, &out, &message));
        check_bytes("nul round trip bytes", "a\x00" "b\x00" "a\n", 6, buffer_text(&out), out.length);
        check_u64("nul decoded chars", 5, nul.decoded_chars);
        free(nul_bits);
        hf_solver_free(&nul);
    }

    /* clear resets state, keeps counters, and preserves lastCodeLength until then */
    {
        uint32_t symbols[] = {'a', 'b'};
        int64_t freqs[] = {1, 2};
        hf_solver clearer;
        set_freqs_solver(&clearer, symbols, freqs, 2, &message);
        (void)hf_solver_build(&clearer, &message);
        hf_slice a = slice_of("a");
        buffer_reset(&out);
        check("clearer encode", hf_solver_encode(&clearer, &a, &out, &message));
        check_size("clearer last length", 1, clearer.last_code_length);
        (void)hf_solver_set_freq(&clearer, 'a', 4, &message);
        check("freq keeps last length", clearer.has_last_code_length
                                            && clearer.last_code_length == 1);
        (void)hf_solver_build(&clearer, &message);
        check("build keeps last length", clearer.last_code_length == 1);
        hf_solver_clear(&clearer);
        check("clear resets state", clearer.text_len == 0 && clearer.freq_count == 0
                                        && !clearer.built && !clearer.has_last_code_length
                                        && clearer.node_count == 0);
        check("clear keeps counters", clearer.builds == 2 && clearer.encodes == 1
                                          && clearer.encoded_bits == 1 && clearer.heap_pushes == 6);
        buffer_reset(&out);
        check("clear dump", hf_solver_dump(&clearer, &out));
        check_string("clear dump text", "symbols: 0\nbuilt: no\n", buffer_text(&out));
        hf_slice xy = slice_of("xy");
        (void)hf_solver_set_text(&clearer, &xy, &message);
        check("clear reuse build", hf_solver_build(&clearer, &message));
        buffer_reset(&out);
        check("clear reuse codes", hf_solver_codes(&clearer, &out, &message));
        check_string("clear reuse codes text",
                     "x (U+0078, freq=1): 0\ny (U+0079, freq=1): 1\n", buffer_text(&out));
        check_size("clear reuse builds", 3, clearer.builds);
        hf_solver_free(&clearer);
    }

    hf_buffer_free(&message);
    hf_buffer_free(&out);
}

/* 6. Properties: prefix-free, optimality, round trips --------------------- */

static bool prefix_free(const hf_solver *solver)
{
    for (size_t i = 0; i < solver->freq_count; i++) {
        for (size_t j = 0; j < solver->freq_count; j++) {
            if (i == j) {
                continue;
            }
            size_t left_len = solver->code_lens[i];
            size_t right_len = solver->code_lens[j];
            if (left_len <= right_len
                && memcmp(solver->codes[i], solver->codes[j], left_len) == 0) {
                return false;
            }
        }
    }
    return true;
}

static int64_t solver_wpl(const hf_solver *solver)
{
    int64_t total = 0;
    for (size_t index = 0; index < solver->freq_count; index++) {
        total += solver->freqs[index].freq * (int64_t)solver->code_lens[index];
    }
    return total;
}

static void properties_tests(void)
{
    hf_buffer message;
    hf_buffer_init(&message);
    hf_buffer out;
    hf_buffer_init(&out);

    /* Known distribution: 5, 2, 1, 1, 2 has WPL 23. */
    {
        hf_solver solver;
        hf_solver_init(&solver);
        hf_slice text = slice_of("abracadabra");
        (void)hf_solver_set_text(&solver, &text, &message);
        check("wpl build", hf_solver_build(&solver, &message));
        check("wpl prefix free", prefix_free(&solver));
        check_i64("wpl abracadabra", 23, solver_wpl(&solver));
        hf_solver_free(&solver);
    }

    /* Random distributions: prefix-free, optimal WPL, Kraft sum 1. */
    for (int round = 0; round < 60; round++) {
        size_t count = 1 + (size_t)(next_random() % 24);
        uint32_t symbols[24];
        int64_t freqs[24];
        for (size_t i = 0; i < count; i++) {
            symbols[i] = 0x20 + (uint32_t)(next_random() % 0x2FE0);
            for (size_t j = 0; j < i; j++) {
                if (symbols[j] == symbols[i]) {
                    symbols[i] = symbols[j] + 1;
                }
            }
            freqs[i] = 1 + (int64_t)(next_random() % 200);
        }
        hf_solver solver;
        set_freqs_solver(&solver, symbols, freqs, count, &message);
        bool ok = hf_solver_build(&solver, &message);
        check("random build", ok);
        if (ok) {
            check("random prefix free", prefix_free(&solver));
            check_i64("random optimal wpl", reference_wpl(freqs, count), solver_wpl(&solver));
            if (count > 1) {
                uint64_t numerator = 0;
                for (size_t i = 0; i < count; i++) {
                    numerator += (uint64_t)1 << (40 - solver.code_lens[i]);
                }
                check_u64("random kraft sum", (uint64_t)1 << 40, numerator);
            }
            /* Round trip of a random string over the symbols. */
            hf_buffer script_bits;
            hf_buffer_init(&script_bits);
            size_t token_len = 1 + (size_t)(next_random() % 40);
            char *token = malloc(token_len * 4 + 1);
            size_t token_bytes = 0;
            for (size_t k = 0; k < token_len; k++) {
                uint32_t symbol = symbols[next_random() % count];
                /* Encode via API: build the token in UTF-8. */
                if (!hf_buffer_append_code_point(&script_bits, symbol)) {
                    break;
                }
            }
            memcpy(token, script_bits.data == NULL ? "" : script_bits.data,
                   script_bits.length);
            token_bytes = script_bits.length;
            token[token_bytes] = '\0';
            hf_slice token_slice = {token, token_bytes};
            hf_buffer bits;
            hf_buffer_init(&bits);
            bool encoded = hf_solver_encode(&solver, &token_slice, &bits, &message);
            check("random round trip encode", encoded);
            if (encoded && bits.length > 0) {
                hf_slice bit_slice = {bits.data, bits.length - 1};
                hf_buffer decoded;
                hf_buffer_init(&decoded);
                bool dec_ok = hf_solver_decode(&solver, &bit_slice, &decoded, &message);
                check("random round trip decode", dec_ok);
                if (dec_ok) {
                    check_bytes("random round trip bytes", token, token_bytes,
                                decoded.data == NULL ? "" : decoded.data, decoded.length - 1);
                }
                hf_buffer_free(&decoded);
            }
            hf_buffer_free(&bits);
            hf_buffer_free(&script_bits);
            free(token);
        }
        hf_solver_free(&solver);
    }

    /* Fibonacci-skewed tree: 70 symbols, depth 69, iterative traversal. */
    {
        size_t count = 70;
        uint32_t symbols[70];
        int64_t freqs[70];
        int64_t first = 1;
        int64_t second = 1;
        for (size_t i = 0; i < count; i++) {
            symbols[i] = 0x1200 + (uint32_t)i;
            freqs[i] = first;
            int64_t next = first + second;
            first = second;
            second = next;
        }
        hf_solver solver;
        set_freqs_solver(&solver, symbols, freqs, count, &message);
        check("fib build", hf_solver_build(&solver, &message));
        check("fib prefix free", prefix_free(&solver));
        check_i64("fib optimal wpl", reference_wpl(freqs, count), solver_wpl(&solver));
        size_t max_len = 0;
        for (size_t i = 0; i < count; i++) {
            if (solver.code_lens[i] > max_len) {
                max_len = solver.code_lens[i];
            }
        }
        check_size("fib max code length", count - 1, max_len);
        check_size("fib tree nodes", 2 * count - 1, solver.node_count);
        buffer_reset(&out);
        check("fib tree", hf_solver_tree(&solver, &out, &message));
        size_t lines = 0;
        size_t deepest = 0;
        size_t leading = 0;
        bool in_indent = true;
        for (size_t i = 0; i < out.length; i++) {
            if (out.data[i] == '\n') {
                lines++;
                if (leading > deepest) {
                    deepest = leading;
                }
                leading = 0;
                in_indent = true;
            } else if (in_indent && out.data[i] == ' ') {
                leading++;
            } else {
                in_indent = false;
            }
        }
        check_size("fib tree lines", 2 * count - 1, lines);
        check_size("fib deepest indentation", 2 * (count - 1), deepest);
        hf_solver_free(&solver);
    }

    /* Skewed powers of two: deepest symbol has 29 zeros. */
    {
        uint32_t symbols[30];
        int64_t freqs[30];
        for (size_t i = 0; i < 30; i++) {
            symbols[i] = (uint32_t)('a' + i);
            freqs[i] = (int64_t)1 << i;
        }
        hf_solver solver;
        set_freqs_solver(&solver, symbols, freqs, 30, &message);
        check("powers build", hf_solver_build(&solver, &message));
        check_size("powers deepest length", 29, solver.code_lens[0]);
        bool all_zero = true;
        for (size_t i = 0; i < 29; i++) {
            if (solver.codes[0][i] != '0') {
                all_zero = false;
            }
        }
        check("powers deepest code all zeros", all_zero);
        buffer_reset(&out);
        check("powers encode", hf_solver_encode(&solver, NULL, &out, &message));
        /* solve roundtrip of "abcdefghijklmnopqrstuvwxyzabcd" via API */
        hf_slice text = slice_of("abcdefghijklmnopqrstuvwxyzabcd");
        buffer_reset(&out);
        check("powers encode token", hf_solver_encode(&solver, &text, &out, &message));
        size_t bits_len = out.length - 1;
        hf_slice bits = {out.data, bits_len};
        hf_buffer decoded;
        hf_buffer_init(&decoded);
        check("powers decode token", hf_solver_decode(&solver, &bits, &decoded, &message));
        check_string("powers round trip", "abcdefghijklmnopqrstuvwxyzabcd\n",
                     buffer_text(&decoded));
        hf_buffer_free(&decoded);
        hf_solver_free(&solver);
    }

    /* Ten equal symbols: WPL 34, deterministic counts. */
    {
        uint32_t symbols[10];
        int64_t freqs[10];
        for (size_t i = 0; i < 10; i++) {
            symbols[i] = (uint32_t)('A' + i);
            freqs[i] = 1;
        }
        hf_solver solver;
        set_freqs_solver(&solver, symbols, freqs, 10, &message);
        check("ten build", hf_solver_build(&solver, &message));
        check_size("ten pushes", 19, solver.heap_pushes);
        check_size("ten pops", 18, solver.heap_pops);
        check_size("ten comparisons", 63, solver.comparisons);
        check_size("ten merges", 9, solver.merges);
        check_i64("ten wpl", 34, solver_wpl(&solver));
        check("ten prefix free", prefix_free(&solver));
        hf_solver_free(&solver);
    }

    hf_buffer_free(&message);
    hf_buffer_free(&out);
}

/* 7. Engine tests --------------------------------------------------------- */

static void engine_tests(void)
{
    hf_buffer error;
    hf_buffer_init(&error);
    hf_result result;

    /* Empty script. */
    check("engine empty", run_bytes("", 0, &result, &error));
    check_string("engine empty output", "", buffer_text(&result.output));
    check_size("engine empty operations", 0, result.operations);
    check("engine empty last length", !result.has_last_code_length && result.symbol_count == 0
                                          && result.tree_nodes == 0);
    hf_result_free(&result);

    /* Comments and blanks only. */
    check("engine comments", run_text("# hi\n\n   \n\t# there\n", &result, &error));
    check_size("engine comments operations", 0, result.operations);
    hf_result_free(&result);

    /* Full session. */
    const char *full = "text abracadabra\n"
                       "build\n"
                       "codes\n"
                       "encode\n"
                       "decode 01101110100010101101110\n"
                       "tree\n"
                       "dump\n"
                       "clear\n";
    check("engine full", run_text(full, &result, &error));
    check_string("engine full output",
                 "a (U+0061, freq=5): 0\n"
                 "b (U+0062, freq=2): 110\n"
                 "c (U+0063, freq=1): 100\n"
                 "d (U+0064, freq=1): 101\n"
                 "r (U+0072, freq=2): 111\n"
                 "01101110100010101101110\n"
                 "abracadabra\n"
                 "freq=11 internal\n"
                 "  freq=5 a (U+0061)\n"
                 "  freq=6 internal\n"
                 "    freq=2 internal\n"
                 "      freq=1 c (U+0063)\n"
                 "      freq=1 d (U+0064)\n"
                 "    freq=4 internal\n"
                 "      freq=2 b (U+0062)\n"
                 "      freq=2 r (U+0072)\n"
                 "symbols: 5\n"
                 "built: yes\n"
                 "a (U+0061): 5\n"
                 "b (U+0062): 2\n"
                 "c (U+0063): 1\n"
                 "d (U+0064): 1\n"
                 "r (U+0072): 2\n",
                 buffer_text(&result.output));
    check_size("engine full operations", 8, result.operations);
    check_size("engine full builds", 1, result.builds);
    check_size("engine full encodes", 1, result.encodes);
    check_size("engine full decodes", 1, result.decodes);
    check_u64("engine full encoded bits", 23, result.encoded_bits);
    check_u64("engine full decoded chars", 11, result.decoded_chars);
    check("engine full clear resets last length", !result.has_last_code_length
                                                      && result.symbol_count == 0
                                                      && result.tree_nodes == 0);
    hf_result_free(&result);

    /* text and freq together */
    check("engine mixed", run_text("freq a 3\nfreq b 1\ntext ab\nfreq b 4\nbuild\nencode\n",
                                   &result, &error));
    check_string("engine mixed output", "01\n", buffer_text(&result.output));
    check("engine mixed state", result.symbol_count == 2 && result.tree_nodes == 3
                                    && result.builds == 1);
    hf_result_free(&result);

    /* runtime error carries the command position */
    message_reset(&error);
    check("engine runtime fails",
          !run_text("text ab\nbuild\n  encode z\n", &result, &error));
    check_message("engine runtime error",
                  "<test>: line 3, column 3: symbol z (U+007A) is not in the frequency table.",
                  &error);

    /* parse error wins over earlier runtime failure */
    message_reset(&error);
    check("engine syntax wins", !run_text("build\nbogus\n", &result, &error));
    check_message("engine syntax error", "<test>: line 2, column 1: unknown command 'bogus'.",
                  &error);

    /* no tree positions */
    message_reset(&error);
    check("engine no tree codes", !run_text("  codes\n", &result, &error));
    check_message("engine no tree codes error",
                  "<test>: line 1, column 3: no Huffman tree has been built.", &error);
    message_reset(&error);
    check("engine no tree decode", !run_text("decode 0\n", &result, &error));
    check_message("engine no tree decode error",
                  "<test>: line 1, column 1: no Huffman tree has been built.", &error);
    message_reset(&error);
    check("engine build empty", !run_text("build\n", &result, &error));
    check_message("engine build empty error",
                  "<test>: line 1, column 1: cannot build a Huffman tree with no symbols.",
                  &error);

    /* decode of NUL and Korean output */
    {
        const char script[] = "freq 가 1\nfreq \x00 2\nbuild\ncodes\nencode \x00가\x00\n";
        check("engine nul codes", run_bytes(script, sizeof script - 1, &result, &error));
        check_string("engine nul output",
                     "\\u0000 (U+0000, freq=2): 1\n가 (U+AC00, freq=1): 0\n101\n",
                     buffer_text(&result.output));
        hf_result_free(&result);
        const char decode_script[] = "freq 가 1\nfreq \x00 2\nbuild\ndecode 101\n";
        check("engine nul decode", run_bytes(decode_script, sizeof decode_script - 1,
                                             &result, &error));
        check_bytes("engine nul decode output", "\x00가\x00\n", 6, buffer_text(&result.output),
                    result.output.length);
        check_u64("engine nul decoded chars", 3, result.decoded_chars);
        hf_result_free(&result);
    }

    hf_buffer_free(&error);
}

/* 8. Renderer tests ------------------------------------------------------- */

static void report_tests(void)
{
    hf_buffer error;
    hf_buffer_init(&error);
    hf_result result;
    check("report sample", run_text("text abracadabra\nbuild\nencode\ndecode 01101110100010101101110\n",
                                    &result, &error));

    hf_buffer out;
    hf_buffer_init(&out);
    check("stats render", hf_render_stats(&result, &out));
    check_string("stats exact",
                 "operations            4\n"
                 "builds                1\n"
                 "heapPushes            9\n"
                 "heapPops              8\n"
                 "comparisons           17\n"
                 "merges                4\n"
                 "encodes               1\n"
                 "decodes               1\n"
                 "encodedBits           23\n"
                 "decodedChars          11\n"
                 "symbolCount           5\n"
                 "treeNodes             9\n"
                 "lastCodeLength        23\n",
                 buffer_text(&out));

    buffer_reset(&out);
    check("json render", hf_render_json(&result, &out));
    check_string("json exact",
                 "{\n"
                 "  \"operations\": 4,\n"
                 "  \"builds\": 1,\n"
                 "  \"heapPushes\": 9,\n"
                 "  \"heapPops\": 8,\n"
                 "  \"comparisons\": 17,\n"
                 "  \"merges\": 4,\n"
                 "  \"encodes\": 1,\n"
                 "  \"decodes\": 1,\n"
                 "  \"encodedBits\": 23,\n"
                 "  \"decodedChars\": 11,\n"
                 "  \"symbolCount\": 5,\n"
                 "  \"treeNodes\": 9,\n"
                 "  \"lastCodeLength\": 23\n"
                 "}\n",
                 buffer_text(&out));
    hf_result_free(&result);

    /* Before any encode: dash and null. */
    check("report no encode", run_text("text ab\nbuild\n", &result, &error));
    buffer_reset(&out);
    check("stats dash", hf_render_stats(&result, &out));
    check("stats dash ends with dash",
          strstr(buffer_text(&out), "lastCodeLength        -\n") != NULL);
    buffer_reset(&out);
    check("json null", hf_render_json(&result, &out));
    check("json null field", strstr(buffer_text(&out), "\"lastCodeLength\": null\n") != NULL);
    hf_result_free(&result);

    /* Key padding: every stats line has two spaces at columns 20..21. */
    check("report pad sample", run_text("text ab\nbuild\nencode\n", &result, &error));
    buffer_reset(&out);
    check("stats pad", hf_render_stats(&result, &out));
    bool padding_ok = true;
    size_t line_start = 0;
    for (size_t i = 0; i < out.length; i++) {
        if (out.data[i] == '\n') {
            if (i - line_start < 22 || out.data[line_start + 20] != ' '
                || out.data[line_start + 21] != ' ') {
                padding_ok = false;
            }
            line_start = i + 1;
        }
    }
    check("stats columns padded to 20", padding_ok);
    hf_result_free(&result);

    /* json_quote */
    buffer_reset(&out);
    check("json quote basic", hf_json_quote(&out, "abc", 3));
    check_string("json quote basic text", "\"abc\"", buffer_text(&out));
    buffer_reset(&out);
    check("json quote unicode", hf_json_quote(&out, "가👋", strlen("가👋")));
    check_string("json quote unicode text", "\"가👋\"", buffer_text(&out));
    buffer_reset(&out);
    check("json quote escapes", hf_json_quote(&out, "a\"b\\c\n\r\t\b\f", strlen("a\"b\\c\n\r\t\b\f")));
    check_string("json quote escapes text", "\"a\\\"b\\\\c\\n\\r\\t\\b\\f\"",
                 buffer_text(&out));
    buffer_reset(&out);
    check("json quote control", hf_json_quote(&out, "\x00\x1f", 2));
    check_string("json quote control text", "\"\\u0000\\u001f\"", buffer_text(&out));

    hf_buffer_free(&out);
    hf_buffer_free(&error);
}

int main(void)
{
    source_tests();
    parser_tests();
    freq_tests();
    build_tests();
    encode_decode_tests();
    properties_tests();
    engine_tests();
    report_tests();

    if (checks_failed > 0) {
        fprintf(stderr, "%d of %d checks failed.\n", checks_failed, checks_run);
        return 1;
    }
    printf("%d checks passed.\n", checks_run);
    return 0;
}
