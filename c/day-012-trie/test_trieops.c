/*
 * Day 12 — tests for strict UTF-8 decoding, line splitting, parsing, the
 * character trie, the engine and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "trieops.h"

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
                "FAIL: %s\n  expected <%.*s> (%zu bytes)\n  but was  <%.*s> (%zu bytes)\n", name,
                (int)expected_len, expected ? expected : "", expected_len, (int)actual_len,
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

static void check_message(const char *name, const char *expected, const to_buffer *error)
{
    check_bytes(name, expected, strlen(expected), error->data == NULL ? "" : error->data,
                error->length);
}

static to_slice slice_of(const char *text)
{
    to_slice slice = {text, strlen(text)};
    return slice;
}

static const char *buffer_text(const to_buffer *buffer)
{
    return buffer->data == NULL ? "" : buffer->data;
}

/* Runs a script through decode, parse and execute. */
static bool run_bytes(const char *data, size_t length, to_result *result, to_buffer *error)
{
    to_source source;
    if (!to_source_from_bytes((const unsigned char *)data, length, "<test>", &source, error)) {
        return false;
    }
    to_program program;
    if (!to_parse_source(&source, &program, error)) {
        to_source_free(&source);
        return false;
    }
    bool ok = to_execute(&source, &program, result, error);
    to_program_free(&program);
    to_source_free(&source);
    return ok;
}

static bool run_text(const char *text, to_result *result, to_buffer *error)
{
    return run_bytes(text, strlen(text), result, error);
}

/* Runs a script and checks its stdout byte for byte. */
static void check_run(const char *name, const char *script, const char *expected)
{
    to_result result;
    to_buffer error;
    to_buffer_init(&error);
    if (!run_text(script, &result, &error)) {
        checks_run++;
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  run failed: %s\n", name, buffer_text(&error));
    } else {
        check_bytes(name, expected, strlen(expected), buffer_text(&result.output),
                    result.output.length);
        to_result_free(&result);
    }
    to_buffer_free(&error);
}

/* Runs a script that must fail and checks the complete error text. */
static void check_error(const char *name, const char *script, const char *expected)
{
    to_result result;
    to_buffer error;
    to_buffer_init(&error);
    bool ok = run_text(script, &result, &error);
    checks_run++;
    if (ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but run succeeded\n", name);
        to_result_free(&result);
    }
    check_message(name, expected, &error);
    to_buffer_free(&error);
}

static void check_error_bytes(const char *name, const char *script, size_t script_len,
                              const char *expected, size_t expected_len)
{
    to_result result;
    to_buffer error;
    to_buffer_init(&error);
    bool ok = run_bytes(script, script_len, &result, &error);
    checks_run++;
    if (ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but run succeeded\n", name);
        to_result_free(&result);
    }
    check_bytes(name, expected, expected_len, error.data == NULL ? "" : error.data,
                error.length);
    to_buffer_free(&error);
}

/* -- UTF-8 helpers and buffers ------------------------------------------- */

static void buffer_checks(void)
{
    to_buffer buffer;
    to_buffer_init(&buffer);
    check("buffer append", to_buffer_append(&buffer, "abc"));
    check_string("buffer text", "abc", buffer_text(&buffer));
    check("buffer append n keeps NUL", to_buffer_append_n(&buffer, "x\0y", 3));
    check_size("buffer length with NUL", 6, buffer.length);
    check_bytes("buffer bytes with NUL", "abcx\0y", 6, buffer.data, buffer.length);
    check("buffer append char", to_buffer_append_char(&buffer, '!'));
    check("buffer append size", to_buffer_append_size(&buffer, 1234));
    check_string("buffer tail", "1234", buffer.data + 7);
    to_buffer_free(&buffer);
    check("buffer freed is empty", buffer.data == NULL && buffer.length == 0);

    uint32_t cp = 0;
    check_size("decode ascii", 1, to_decode_utf8("A", 1, 0, &cp));
    check_int("decode ascii cp", 0x41, (int)cp);
    check_size("decode 2-byte", 2, to_decode_utf8("\xC3\xA9", 2, 0, &cp));
    check_int("decode 2-byte cp", 0xE9, (int)cp);
    check_size("decode 3-byte", 3, to_decode_utf8("\xEC\x95\x88", 3, 0, &cp));
    check_int("decode 3-byte cp", 0xC548, (int)cp);
    check_size("decode 4-byte", 4, to_decode_utf8("\xF0\x9F\x91\x8B", 4, 0, &cp));
    check_int("decode 4-byte cp", 0x1F44B, (int)cp);

    const uint32_t points[] = {0x00, 0x41, 0x7F, 0x80, 0x7FF, 0x800, 0xC548, 0xE000, 0xFFFF,
                               0x10000, 0x1F44B};
    bool roundtrip = true;
    for (size_t index = 0; index < sizeof points / sizeof points[0]; index++) {
        to_buffer encoded;
        to_buffer_init(&encoded);
        if (!to_buffer_append_code_point(&encoded, points[index])) {
            roundtrip = false;
        } else {
            uint32_t decoded = 0;
            size_t width = to_decode_utf8(encoded.data, encoded.length, 0, &decoded);
            if (width != encoded.length || decoded != points[index]) {
                roundtrip = false;
            }
        }
        to_buffer_free(&encoded);
    }
    check("utf-8 encode/decode round trip", roundtrip);
}

/* -- source decoding and line splitting ---------------------------------- */

static void source_checks(void)
{
    to_source source;
    to_buffer error;
    to_buffer_init(&error);

    check("ascii source", to_source_from_bytes((const unsigned char *)"insert cat\n", 11, "a",
                                               &source, &error));
    check_size("ascii line count", 1, source.line_count);
    check_bytes("ascii line", "insert cat", 10, source.lines[0].ptr, source.lines[0].len);
    to_source_free(&source);

    const unsigned char bom[] = {0xEF, 0xBB, 0xBF, 'i', 'n', 's', 'e', 'r', 't', ' ', 'a'};
    check("bom source", to_source_from_bytes(bom, sizeof bom, "a", &source, &error));
    check_bytes("bom dropped", "insert a", 8, source.lines[0].ptr, source.lines[0].len);
    to_source_free(&source);

    const unsigned char double_bom[] = {0xEF, 0xBB, 0xBF, 0xEF, 0xBB, 0xBF, 's', 'i', 'z', 'e'};
    check("double bom source", to_source_from_bytes(double_bom, sizeof double_bom, "a", &source,
                                                    &error));
    check_size("only one bom dropped", 7, source.lines[0].len);
    check_bytes("second bom kept", "\xEF\xBB\xBFsize", 7, source.lines[0].ptr,
                source.lines[0].len);
    to_source_free(&source);

    const unsigned char bad_ff[] = {'a', 'b', 'c', 0xFF, 'd'};
    check("bad ff rejected", !to_source_from_bytes(bad_ff, sizeof bad_ff, "script.trie", &source,
                                                   &error));
    check_message("bad ff message", "'script.trie' is not valid UTF-8 (byte offset 3).", &error);

    const unsigned char bad_after_korean[] = {0xEC, 0x95, 0x88, 0x80};
    check("bad after korean rejected", !to_source_from_bytes(bad_after_korean,
                                                             sizeof bad_after_korean, "s",
                                                             &source, &error));
    check_message("bad after korean offset", "'s' is not valid UTF-8 (byte offset 3).", &error);

    const unsigned char overlong[] = {0xC0, 0xAF};
    check("overlong rejected", !to_source_from_bytes(overlong, sizeof overlong, "s", &source,
                                                     &error));
    const unsigned char surrogate[] = {0xED, 0xA0, 0x80};
    check("surrogate rejected", !to_source_from_bytes(surrogate, sizeof surrogate, "s", &source,
                                                      &error));
    const unsigned char above_max[] = {0xF4, 0x90, 0x80, 0x80};
    check("above max rejected", !to_source_from_bytes(above_max, sizeof above_max, "s", &source,
                                                      &error));
    const unsigned char truncated[] = {'a', 'b', 0xE2, 0x82};
    check("truncated rejected", !to_source_from_bytes(truncated, sizeof truncated, "s", &source,
                                                      &error));
    check_message("truncated offset", "'s' is not valid UTF-8 (byte offset 2).", &error);

    check("lf lines", to_source_from_bytes((const unsigned char *)"a\nb\n", 4, "s", &source,
                                           &error));
    check_size("lf line count", 2, source.line_count);
    check_bytes("lf first", "a", 1, source.lines[0].ptr, source.lines[0].len);
    check_bytes("lf second", "b", 1, source.lines[1].ptr, source.lines[1].len);
    to_source_free(&source);

    check("crlf lines", to_source_from_bytes((const unsigned char *)"a\r\nb", 4, "s", &source,
                                             &error));
    check_size("crlf line count", 2, source.line_count);
    check_bytes("crlf first", "a", 1, source.lines[0].ptr, source.lines[0].len);
    check_bytes("crlf second", "b", 1, source.lines[1].ptr, source.lines[1].len);
    to_source_free(&source);

    check("bare cr lines", to_source_from_bytes((const unsigned char *)"a\rb\r", 4, "s", &source,
                                                &error));
    check_size("bare cr line count", 2, source.line_count);
    check_bytes("bare cr first", "a", 1, source.lines[0].ptr, source.lines[0].len);
    check_bytes("bare cr second", "b", 1, source.lines[1].ptr, source.lines[1].len);
    to_source_free(&source);

    check("mixed eol", to_source_from_bytes((const unsigned char *)"a\nb\r\nc\rd", 8, "s",
                                            &source, &error));
    check_size("mixed eol line count", 4, source.line_count);
    to_source_free(&source);

    check("empty source", to_source_from_bytes((const unsigned char *)"", 0, "s", &source,
                                               &error));
    check_size("empty line count", 0, source.line_count);
    to_source_free(&source);

    check("only newline", to_source_from_bytes((const unsigned char *)"\n", 1, "s", &source,
                                               &error));
    check_size("only newline line count", 1, source.line_count);
    check_size("only newline empty line", 0, source.lines[0].len);
    to_source_free(&source);

    check("trailing crlf no extra line", to_source_from_bytes((const unsigned char *)"a\r\n", 3,
                                                              "s", &source, &error));
    check_size("trailing crlf line count", 1, source.line_count);
    to_source_free(&source);

    /* Reading a missing file reports the OS reason. */
    check("missing file fails", !to_read_source("/nonexistent-day12/nope.trie", stdin, &source,
                                                &error));
    check_contains("missing file message", buffer_text(&error), "cannot read '/nonexistent-day12/nope.trie': ");

    /* Reading stdin through a temporary stream. */
    FILE *stream = tmpfile();
    check("tmpfile opened", stream != NULL);
    if (stream != NULL) {
        fputs("insert a\nsize\n", stream);
        rewind(stream);
        check("stdin source", to_read_source("-", stream, &source, &error));
        check_string("stdin name", "<stdin>", source.name);
        check_size("stdin line count", 2, source.line_count);
        to_source_free(&source);
        fclose(stream);
    }
    to_buffer_free(&error);
}

/* -- script parsing ------------------------------------------------------ */

static void parser_checks(void)
{
    to_source source;
    to_program program;
    to_buffer error;
    to_buffer_init(&error);

    const char *script =
        "# comment\n"
        "\n"
        "insert a\n"
        "  insert b\n"
        "keys a\n"
        "\tsize\n"
        "build w1 w2 w3\n"
        "longestPrefix ab\n";
    check("parse script", to_source_from_bytes((const unsigned char *)script, strlen(script), "s",
                                               &source, &error));
    check("parse source", to_parse_source(&source, &program, &error));
    check_size("parsed op count", 6, program.count);
    check("op0 insert", program.ops[0].kind == TO_INSERT && program.ops[0].line == 3 &&
                            program.ops[0].column == 1);
    check("op1 insert indented", program.ops[1].kind == TO_INSERT && program.ops[1].line == 4 &&
                                     program.ops[1].column == 3);
    check("op2 keys", program.ops[2].kind == TO_KEYS);
    check("op3 size", program.ops[3].kind == TO_SIZE && program.ops[3].line == 6 &&
                          program.ops[3].column == 2);
    check("op4 build", program.ops[4].kind == TO_BUILD && program.ops[4].word_count == 3);
    check("op4 build words", program.ops[4].word_count == 3 &&
                                 memcmp(program.ops[4].words[0].ptr, "w1", 2) == 0 &&
                                 memcmp(program.ops[4].words[2].ptr, "w3", 2) == 0);
    check("op5 longestPrefix", program.ops[5].kind == TO_LONGEST_PREFIX &&
                                   program.ops[5].word.len == 2);
    to_program_free(&program);
    to_source_free(&source);

    check_error("unknown command", "frobnicate a\n", "<test>: line 1, column 1: unknown command 'frobnicate'.");
    check_error("unknown command indented", "  bogus\n", "<test>: line 1, column 3: unknown command 'bogus'.");
    check_error("unknown command unicode", " \t안녕 x\n", "<test>: line 1, column 3: unknown command '안녕'.");
    check_error("missing insert arg", "  insert\n", "<test>: line 1, column 9: insert requires an argument.");
    check_error("missing contains arg", "contains\n", "<test>: line 1, column 9: contains requires an argument.");
    check_error("missing startsWith arg", "startsWith\n", "<test>: line 1, column 11: startsWith requires an argument.");
    check_error("missing count arg", "count\n", "<test>: line 1, column 6: count requires an argument.");
    check_error("missing delete arg", "delete\n", "<test>: line 1, column 7: delete requires an argument.");
    check_error("missing keys arg", "keys\n", "<test>: line 1, column 5: keys requires an argument.");
    check_error("missing longestPrefix arg", "longestPrefix\n", "<test>: line 1, column 14: longestPrefix requires an argument.");
    check_error("extra contains arg", "contains cat dog\n", "<test>: line 1, column 14: unexpected argument 'dog'.");
    check_error("extra size arg", "size  foo\n", "<test>: line 1, column 7: unexpected argument 'foo'.");
    check_error("extra unicode arg", "size 안녕\n", "<test>: line 1, column 6: unexpected argument '안녕'.");
    check_error("extra after unicode arg", "contains 안녕 hi\n", "<test>: line 1, column 13: unexpected argument 'hi'.");
    check_error("extra height arg", "height 3\n", "<test>: line 1, column 8: unexpected argument '3'.");
    check_error("build without words", "  build\n", "<test>: line 1, column 8: build requires at least one argument.");
    check_error("build without words tabs", "build\t\t\n", "<test>: line 1, column 6: build requires at least one argument.");
    check_error("first error stops parse", "insert a\nbogus\ninsert b\noops\n", "<test>: line 2, column 1: unknown command 'bogus'.");

    /* Inline hash is part of the token, not the start of a comment. */
    check_run("inline hash token", "# c\ninsert a#b\ncontains a#b\n", "true\n");

    /* Empty script parses to zero operations. */
    check("parse empty", to_source_from_bytes((const unsigned char *)"", 0, "s", &source, &error));
    check("parse source empty", to_parse_source(&source, &program, &error));
    check_size("empty program", 0, program.count);
    to_program_free(&program);
    to_source_free(&source);

    to_buffer_free(&error);
}

/* -- trie direct checks -------------------------------------------------- */

static void basic_trie_checks(void)
{
    to_trie trie;
    to_trie_init(&trie);
    check("trie init root", trie.live_nodes == 1 && trie.node_count >= 1);
    check_size("trie init size", 0, trie.size);
    check_size("trie init height", 0, to_trie_height(&trie));
    to_word_list list;
    to_word_list_init(&list);
    check("trie init all words", to_trie_all_words(&trie, &list));
    check_size("trie init word count", 0, list.count);
    to_word_list_free(&list);

    check("insert cat", to_trie_insert(&trie, slice_of("cat")));
    check_size("single word size", 1, trie.size);
    check_size("single word nodes", 4, trie.live_nodes);
    check_size("single word height", 3, to_trie_height(&trie));
    check_size("single word inserts", 1, trie.inserts);
    check_size("single word duplicates", 0, trie.duplicates);
    check_size("single word chars visited", 3, trie.chars_visited);
    check("contains cat", to_trie_contains(&trie, slice_of("cat")));
    check_size("contains chars visited", 6, trie.chars_visited);
    check("contains missing", !to_trie_contains(&trie, slice_of("ca")));

    check("insert cat duplicate", to_trie_insert(&trie, slice_of("cat")));
    check_size("duplicate size unchanged", 1, trie.size);
    check_size("duplicate nodes unchanged", 4, trie.live_nodes);
    check_size("duplicate count", 1, trie.duplicates);
    check_size("duplicate inserts", 2, trie.inserts);

    check("insert car", to_trie_insert(&trie, slice_of("car")));
    check("insert card", to_trie_insert(&trie, slice_of("card")));
    check("insert care", to_trie_insert(&trie, slice_of("care")));
    check_size("shared prefix size", 4, trie.size);
    check_size("shared prefix nodes", 7, trie.live_nodes);
    check_size("shared prefix height", 4, to_trie_height(&trie));
    check_size("count ca", 4, to_trie_count(&trie, slice_of("ca")));
    check_size("count car", 3, to_trie_count(&trie, slice_of("car")));
    check_size("count cat", 1, to_trie_count(&trie, slice_of("cat")));
    check_size("count missing", 0, to_trie_count(&trie, slice_of("zzz")));
    check("starts_with ca", to_trie_starts_with(&trie, slice_of("ca")));
    check("starts_with card", to_trie_starts_with(&trie, slice_of("card")));
    check("starts_with cards missing", !to_trie_starts_with(&trie, slice_of("cards")));
    check("starts_with b missing", !to_trie_starts_with(&trie, slice_of("b")));

    to_buffer out;
    to_buffer_init(&out);
    check("keys ca", to_trie_keys(&trie, slice_of("ca"), &out));
    check_string("keys ca text", "[car, card, care, cat]\n", buffer_text(&out));
    out.length = 0;
    if (out.data != NULL) {
        out.data[0] = '\0';
    }
    check("keys missing", to_trie_keys(&trie, slice_of("zz"), &out));
    check_string("keys missing text", "[]\n", buffer_text(&out));
    out.length = 0;
    if (out.data != NULL) {
        out.data[0] = '\0';
    }
    check("keys prefix car", to_trie_keys(&trie, slice_of("car"), &out));
    check_string("keys prefix car text", "[car, card, care]\n", buffer_text(&out));
    to_buffer_free(&out);

    /* longestPrefix */
    to_buffer prefix_out;
    to_buffer_init(&prefix_out);
    bool found = false;
    check("longest prefix", to_trie_longest_prefix(&trie, slice_of("cardigan"), &prefix_out,
                                                   &found));
    check("longest prefix found", found);
    check_string("longest prefix value", "card", buffer_text(&prefix_out));
    prefix_out.length = 0;
    if (prefix_out.data != NULL) {
        prefix_out.data[0] = '\0';
    }
    check("longest prefix exact", to_trie_longest_prefix(&trie, slice_of("cat"), &prefix_out,
                                                         &found));
    check("longest prefix exact found", found);
    check_string("longest prefix exact value", "cat", buffer_text(&prefix_out));
    prefix_out.length = 0;
    if (prefix_out.data != NULL) {
        prefix_out.data[0] = '\0';
    }
    check("longest prefix absent call", to_trie_longest_prefix(&trie, slice_of("cab"), &prefix_out,
                                                               &found));
    check("longest prefix absent not found", !found);
    check_size("longest prefix absent output", 0, prefix_out.length);
    to_buffer_free(&prefix_out);

    check_size("lookups counted", 16, trie.lookups);
    to_trie_free(&trie);
}

static void deletion_trie_checks(void)
{
    to_trie trie;
    to_trie_init(&trie);
    bool found = false;

    check("insert cat", to_trie_insert(&trie, slice_of("cat")));
    check("delete missing", to_trie_delete(&trie, slice_of("car"), &found));
    check("delete missing not found", !found);
    check_size("delete missing keeps size", 1, trie.size);
    check_size("delete missing keeps deletes", 0, trie.deletes);

    check("delete cat", to_trie_delete(&trie, slice_of("cat"), &found));
    check("delete cat found", found);
    check_size("delete cat size", 0, trie.size);
    check_size("delete cat nodes", 1, trie.live_nodes);
    check_size("delete cat deletes", 1, trie.deletes);
    check_size("delete cat pruned", 3, trie.pruned_nodes);
    check_size("delete cat height", 0, to_trie_height(&trie));

    check("reinsert cat", to_trie_insert(&trie, slice_of("cat")));
    check("delete cat again", to_trie_delete(&trie, slice_of("cat"), &found));
    check("delete cat again found", found);
    check("delete cat second call", to_trie_delete(&trie, slice_of("cat"), &found));
    check("delete cat second time not found", !found);
    check_size("delete twice pruned", 6, trie.pruned_nodes);

    check("insert car", to_trie_insert(&trie, slice_of("car")));
    check("insert card", to_trie_insert(&trie, slice_of("card")));
    check("delete card", to_trie_delete(&trie, slice_of("card"), &found));
    check("delete card found", found);
    check_size("delete card size", 1, trie.size);
    check_size("delete card nodes", 4, trie.live_nodes);
    check_size("delete card pruned", 7, trie.pruned_nodes);

    check("insert app", to_trie_insert(&trie, slice_of("app")));
    check("insert apple", to_trie_insert(&trie, slice_of("apple")));
    check("delete app keeps children", to_trie_delete(&trie, slice_of("app"), &found));
    check("delete app found", found);
    check("contains apple", to_trie_contains(&trie, slice_of("apple")));
    check("contains app gone", !to_trie_contains(&trie, slice_of("app")));
    check_size("delete app pruned none", 7, trie.pruned_nodes);

    check("delete missing prefix cat", to_trie_delete(&trie, slice_of("c"), &found));
    check("delete missing prefix not found", !found);
    check("delete nul missing", to_trie_delete(&trie, (to_slice){"a\0b", 3}, &found));
    check("delete nul missing not found", !found);
    to_trie_free(&trie);

    /* delete every word returns to the root and pruned matches created nodes */
    to_trie_init(&trie);
    const char *words[] = {"a", "ab", "abc", "abd", "b", "ba", "안녕", "👋"};
    size_t word_count = sizeof words / sizeof words[0];
    for (size_t index = 0; index < word_count; index++) {
        check("insert every word", to_trie_insert(&trie, slice_of(words[index])));
    }
    size_t created = trie.live_nodes - 1;
    for (size_t index = 0; index < word_count; index++) {
        check("delete every word", to_trie_delete(&trie, slice_of(words[index]), &found));
        check("delete every word found", found);
    }
    check_size("all deleted size", 0, trie.size);
    check_size("all deleted nodes", 1, trie.live_nodes);
    check_size("all deleted pruned", created, trie.pruned_nodes);
    to_trie_free(&trie);
}

static void clear_build_checks(void)
{
    to_trie trie;
    to_trie_init(&trie);
    check("insert apple", to_trie_insert(&trie, slice_of("apple")));
    check("contains apple", to_trie_contains(&trie, slice_of("apple")));
    to_trie_clear(&trie);
    check_size("clear size", 0, trie.size);
    check_size("clear nodes", 1, trie.live_nodes);
    check_size("clear keeps inserts", 1, trie.inserts);
    check_size("clear keeps lookups", 1, trie.lookups);
    check_size("clear keeps chars visited", 10, trie.chars_visited);

    check("build", to_trie_build(&trie, (const to_slice[]){{"cat", 3}, {"car", 3}, {"cards", 5}},
                                 3));
    check_size("build size", 3, trie.size);
    check_size("build builds", 1, trie.builds);
    check("build clears old", !to_trie_contains(&trie, slice_of("old")));
    to_buffer out;
    to_buffer_init(&out);
    check("keys after build", to_trie_keys(&trie, slice_of(""), &out));
    check_string("keys after build text", "[car, cards, cat]\n", buffer_text(&out));
    to_buffer_free(&out);

    const to_slice duplicates[] = {{"a", 1}, {"ab", 2}, {"a", 1}};
    check("build duplicates", to_trie_build(&trie, duplicates, 3));
    check_size("build duplicates size", 2, trie.size);
    check_size("build duplicates inserts", 7, trie.inserts);
    check_size("build duplicates duplicates", 1, trie.duplicates);
    check_size("build duplicates builds", 2, trie.builds);
    check_size("build duplicates chars", 26, trie.chars_visited);

    check("build empty list", to_trie_build(&trie, NULL, 0));
    check_size("build empty size", 0, trie.size);
    check_size("build empty nodes", 1, trie.live_nodes);
    to_trie_free(&trie);
}

static void unicode_and_dump_checks(void)
{
    to_trie trie;
    to_trie_init(&trie);
    check("insert banana", to_trie_insert(&trie, slice_of("banana")));
    check("insert apple", to_trie_insert(&trie, slice_of("apple")));
    check("insert app", to_trie_insert(&trie, slice_of("app")));
    check("insert application", to_trie_insert(&trie, slice_of("application")));
    check("insert 안녕", to_trie_insert(&trie, slice_of("안녕")));
    check("insert U+E000", to_trie_insert(&trie, (to_slice){"\xEE\x80\x80", 3}));
    check("insert 👋", to_trie_insert(&trie, slice_of("👋")));
    to_buffer out;
    to_buffer_init(&out);
    check("unicode keys", to_trie_keys(&trie, slice_of(""), &out));
    check_string("unicode key order",
                 "[app, apple, application, banana, 안녕, \xEE\x80\x80, 👋]\n", buffer_text(&out));
    to_buffer_free(&out);

    check("insert nul words", to_trie_insert(&trie, (to_slice){"a\0b", 3}) &&
                                  to_trie_insert(&trie, (to_slice){"a\0c", 3}) &&
                                  to_trie_insert(&trie, slice_of("a")));
    check_size("nul size", 10, trie.size);
    check("contains nul word", to_trie_contains(&trie, (to_slice){"a\0b", 3}));
    check_size("count a", 6, to_trie_count(&trie, slice_of("a")));
    to_buffer_init(&out);
    check("keys nul prefix", to_trie_keys(&trie, (to_slice){"a\0", 2}, &out));
    check_string("keys nul prefix text", "[a\0b, a\0c]\n", buffer_text(&out));
    to_buffer_free(&out);
    to_trie_free(&trie);

    /* dump */
    to_trie_init(&trie);
    check("dump insert app", to_trie_insert(&trie, slice_of("app")));
    check("dump insert apple", to_trie_insert(&trie, slice_of("apple")));
    check("dump insert bat", to_trie_insert(&trie, slice_of("bat")));
    to_buffer_init(&out);
    check("dump lines", to_trie_dump_lines(&trie, &out));
    check_string("dump text",
                 "U+0061 a (words=2)\n"
                 "  U+0070 p (words=2)\n"
                 "    U+0070 p (words=2, terminal)\n"
                 "      U+006C l (words=1)\n"
                 "        U+0065 e (words=1, terminal)\n"
                 "U+0062 b (words=1)\n"
                 "  U+0061 a (words=1)\n"
                 "    U+0074 t (words=1, terminal)\n",
                 buffer_text(&out));
    to_buffer_free(&out);
    to_trie_free(&trie);

    to_trie_init(&trie);
    check("dump control insert", to_trie_insert(&trie, (to_slice){"a\0b", 3}) &&
                                     to_trie_insert(&trie, (to_slice){"a\x7f" "b", 3}));
    to_buffer_init(&out);
    check("dump control lines", to_trie_dump_lines(&trie, &out));
    check_string("dump control text",
                 "U+0061 a (words=2)\n"
                 "  U+0000 \\u0000 (words=1)\n"
                 "    U+0062 b (words=1, terminal)\n"
                 "  U+007F \\u007F (words=1)\n"
                 "    U+0062 b (words=1, terminal)\n",
                 buffer_text(&out));
    to_buffer_free(&out);
    to_trie_free(&trie);

    to_trie_init(&trie);
    check("dump korean insert", to_trie_insert(&trie, slice_of("안녕")));
    to_buffer_init(&out);
    check("dump korean lines", to_trie_dump_lines(&trie, &out));
    check_string("dump korean text", "U+C548 안 (words=1)\n  U+B155 녕 (words=1, terminal)\n",
                 buffer_text(&out));
    to_buffer_free(&out);
    to_trie_free(&trie);

    to_trie_init(&trie);
    check("dump emoji insert", to_trie_insert(&trie, slice_of("👋")));
    to_buffer_init(&out);
    check("dump emoji lines", to_trie_dump_lines(&trie, &out));
    check_string("dump emoji text", "U+1F44B 👋 (words=1, terminal)\n", buffer_text(&out));
    to_buffer_free(&out);
    to_trie_free(&trie);
}

/* -- randomized model check ---------------------------------------------- */

static unsigned long next_random(unsigned long *state)
{
    *state = (*state * 1103515245UL + 12345UL) & 0x7FFFFFFFUL;
    return *state;
}

static bool model_contains(char model[][8], bool present[], size_t count, const char *word)
{
    for (size_t index = 0; index < count; index++) {
        if (present[index] && strcmp(model[index], word) == 0) {
            return true;
        }
    }
    return false;
}

static size_t model_size(char model[][8], bool present[], size_t count)
{
    (void)model;
    size_t total = 0;
    for (size_t index = 0; index < count; index++) {
        if (present[index]) {
            total++;
        }
    }
    return total;
}

static bool model_starts_with(char model[][8], bool present[], size_t count, const char *prefix)
{
    size_t length = strlen(prefix);
    for (size_t index = 0; index < count; index++) {
        if (present[index] && strncmp(model[index], prefix, length) == 0) {
            return true;
        }
    }
    return false;
}

static size_t model_count(char model[][8], bool present[], size_t count, const char *prefix)
{
    size_t length = strlen(prefix);
    size_t total = 0;
    for (size_t index = 0; index < count; index++) {
        if (present[index] && strncmp(model[index], prefix, length) == 0) {
            total++;
        }
    }
    return total;
}

/* Counts distinct non-empty prefixes of the present words (byte based). */
static size_t model_nodes(char model[][8], bool present[], size_t count)
{
    char prefixes[4096][8];
    size_t prefix_count = 0;
    for (size_t index = 0; index < count; index++) {
        if (!present[index]) {
            continue;
        }
        size_t length = strlen(model[index]);
        for (size_t end = 1; end <= length; end++) {
            bool found = false;
            for (size_t p = 0; p < prefix_count; p++) {
                if (strlen(prefixes[p]) == end && memcmp(prefixes[p], model[index], end) == 0) {
                    found = true;
                    break;
                }
            }
            if (!found && prefix_count < 4096) {
                memcpy(prefixes[prefix_count], model[index], end);
                prefixes[prefix_count][end] = '\0';
                prefix_count++;
            }
        }
    }
    return prefix_count;
}

static void randomized_checks(void)
{
    char model[60][8];
    bool present[60];
    size_t pool_size = 60;
    for (size_t index = 0; index < pool_size; index++) {
        model[index][0] = (char)('a' + (index % 5));
        model[index][1] = (char)('a' + ((index / 5) % 5));
        model[index][2] = (char)('a' + ((index / 25) % 5));
        model[index][3] = '\0';
        present[index] = false;
    }

    to_trie trie;
    to_trie_init(&trie);
    unsigned long state = 424242UL;
    bool all_ok = true;
    for (size_t step = 0; step < 600 && all_ok; step++) {
        size_t pick = next_random(&state) % pool_size;
        const char *word = model[pick];
        int choice = (int)(next_random(&state) % 6);
        if (choice == 0) {
            if (!to_trie_insert(&trie, slice_of(word))) {
                all_ok = false;
            }
            present[pick] = true;
        } else if (choice == 1 && present[pick]) {
            bool found = false;
            if (!to_trie_delete(&trie, slice_of(word), &found) || !found) {
                all_ok = false;
            }
            present[pick] = false;
        } else if (choice == 2) {
            if (to_trie_contains(&trie, slice_of(word)) != model_contains(model, present,
                                                                           pool_size, word)) {
                all_ok = false;
            }
        } else if (choice == 3) {
            if (to_trie_starts_with(&trie, slice_of(word))
                != model_starts_with(model, present, pool_size, word)) {
                all_ok = false;
            }
        } else if (choice == 4) {
            if (to_trie_count(&trie, slice_of(word))
                != model_count(model, present, pool_size, word)) {
                all_ok = false;
            }
        } else {
            to_buffer keys_out;
            to_buffer_init(&keys_out);
            if (!to_trie_keys(&trie, slice_of(word), &keys_out)) {
                all_ok = false;
            } else {
                size_t expected = model_count(model, present, pool_size, word);
                if (expected == 0) {
                    if (strcmp(buffer_text(&keys_out), "[]\n") != 0) {
                        all_ok = false;
                    }
                } else if (keys_out.length == 0 || keys_out.data[0] != '[') {
                    all_ok = false;
                }
            }
            to_buffer_free(&keys_out);
        }
        if (trie.size != model_size(model, present, pool_size)) {
            all_ok = false;
        }
        if (trie.live_nodes != 1 + model_nodes(model, present, pool_size)) {
            all_ok = false;
        }
        /* Full word list check via all_words after every step. */
        to_word_list list;
        to_word_list_init(&list);
        if (!to_trie_all_words(&trie, &list)) {
            all_ok = false;
        } else if (model_size(model, present, pool_size) != list.count) {
            all_ok = false;
        }
        to_word_list_free(&list);
    }
    check("random operations match reference model", all_ok);
    to_trie_free(&trie);
}

/* -- engine, errors, reports --------------------------------------------- */

static void engine_checks(void)
{
    to_result result;
    to_buffer error;
    to_buffer_init(&error);

    check("empty script succeeds", run_text("", &result, &error));
    check_string("empty script output", "", buffer_text(&result.output));
    check_size("empty script size", 0, result.size);
    check_size("empty script nodes", 1, result.nodes);
    check_size("empty script peak nodes", 1, result.peak_nodes);
    check_size("empty script operations", 0, result.operations);
    check_size("empty script words", 0, result.words.count);
    to_result_free(&result);

    check("basic script", run_text("insert car\ninsert card\nsize\nnodes\nheight\n", &result,
                                   &error));
    check_string("basic output", "2\n5\n4\n", buffer_text(&result.output));
    check_size("basic size", 2, result.size);
    check_size("basic nodes", 5, result.nodes);
    check_size("basic height", 4, result.height);
    check_size("basic peak size", 2, result.peak_size);
    check_size("basic peak nodes", 5, result.peak_nodes);
    to_result_free(&result);

    check_run("query outputs",
              "insert app\ninsert apple\ncontains app\ncontains ap\n"
              "startsWith app\nstartsWith ap\nstartsWith b\n"
              "count app\ncount ap\ncount z\n",
              "true\nfalse\ntrue\ntrue\nfalse\n2\n2\n0\n");
    check_run("keys output", "insert app\ninsert apple\ninsert ant\nkeys a\nkeys ap\nkeys z\n",
              "[ant, app, apple]\n[app, apple]\n[]\n");
    check_run("longest prefix output",
              "insert app\ninsert apple\nlongestPrefix applesauce\n", "apple\n");
    check_run("dump output", "insert ab\ninsert a\ndump\n",
              "U+0061 a (words=2, terminal)\n  U+0062 b (words=1, terminal)\n");
    check_run("empty and clear", "empty\ninsert a\nempty\nclear\nempty\nsize\nnodes\n",
              "true\nfalse\ntrue\n0\n1\n");
    check_run("unicode words",
              "insert 안녕\ninsert 안녕하세요\ninsert 👋\n"
              "keys 안\ncontains 안녕\nlongestPrefix 안녕하세요!\nstartsWith 👋\n",
              "[안녕, 안녕하세요]\ntrue\n안녕하세요\ntrue\n");

    check("build script", run_text("insert old\nbuild cat car card\nsize\nkeys c\n", &result,
                                   &error));
    check_string("build output", "3\n[car, card, cat]\n", buffer_text(&result.output));
    check_size("build builds", 1, result.builds);
    check_size("build inserts", 4, result.inserts);
    check_size("build size", 3, result.size);
    to_result_free(&result);

    check("delete script", run_text("insert card\ninsert care\ndelete care\nnodes\nsize\n",
                                    &result, &error));
    check_string("delete output", "5\n1\n", buffer_text(&result.output));
    check_size("delete count", 1, result.deletes);
    check_size("delete pruned", 1, result.pruned_nodes);
    to_result_free(&result);

    check("chars visited script", run_text("insert ab\ncontains ab\nstartsWith a\ncount abc\n"
                                           "delete ab\n",
                                           &result, &error));
    check_size("chars visited total", 10, result.chars_visited);
    to_result_free(&result);

    check("peak kept after clear", run_text("insert apple\ninsert ant\nclear\ninsert a\ndump\n",
                                            &result, &error));
    check_string("peak clear output", "U+0061 a (words=1, terminal)\n",
                 buffer_text(&result.output));
    check_size("peak clear size", 1, result.size);
    check_size("peak clear peak size", 2, result.peak_size);
    check("peak clear peak nodes greater", result.peak_nodes > result.nodes);
    to_result_free(&result);

    check("operations count", run_text("# comment\ninsert a\n\ncontains a\nsize\nclear\ndump\n",
                                       &result, &error));
    check_size("operations counted", 5, result.operations);
    to_result_free(&result);

    /* Runtime and syntax errors. */
    check_error("delete missing position", "insert cat\n  delete car\nsize\n",
                "<test>: line 2, column 3: word 'car' not found.");
    check_error("longest prefix absent position", "insert cat\nlongestPrefix cab\n",
                "<test>: line 2, column 1: no stored word is a prefix of 'cab'.");
    check_error("syntax wins over runtime", "delete missing\nbogus\n",
                "<test>: line 2, column 1: unknown command 'bogus'.");
    check_error("delete unicode missing", "delete 안녕\n",
                "<test>: line 1, column 1: word '안녕' not found.");
    check_error("longest prefix empty trie", "longestPrefix anything\n",
                "<test>: line 1, column 1: no stored word is a prefix of 'anything'.");
    check_error("syntax beats earlier delete", "delete ghost\nwhat\n",
                "<test>: line 2, column 1: unknown command 'what'.");

    /* NUL in a delete-error message is preserved byte for byte. */
    const char nul_script[] = "delete a\0b\n";
    const char nul_expected[] = "<test>: line 1, column 1: word 'a\0b' not found.";
    check_error_bytes("nul delete error bytes", nul_script, sizeof nul_script - 1, nul_expected,
                      sizeof nul_expected - 1);

    /* NUL words round trip through output. */
    const char nul_ok[] = "insert a\0b\ninsert a\0c\nkeys a\0\ncontains a\0b\n";
    const char nul_output[] = "[a\0b, a\0c]\ntrue\n";
    check("nul script runs", run_bytes(nul_ok, sizeof nul_ok - 1, &result, &error));
    check_bytes("nul script output", nul_output, sizeof nul_output - 1,
                buffer_text(&result.output), result.output.length);
    to_result_free(&result);

    to_buffer_free(&error);
}

static void report_checks(void)
{
    to_result result;
    to_buffer error;
    to_buffer_init(&error);

    check("stats script", run_text("insert app\ninsert apple\ncontains app\n", &result, &error));
    to_buffer out;
    to_buffer_init(&out);
    check("render stats", to_render_stats(&result, &out));
    check_string("stats text",
                 "size                  2\n"
                 "peakSize              2\n"
                 "nodes                 6\n"
                 "peakNodes             6\n"
                 "height                5\n"
                 "operations            3\n"
                 "inserts               2\n"
                 "duplicates            0\n"
                 "deletes               0\n"
                 "prunedNodes           0\n"
                 "lookups               1\n"
                 "builds                0\n"
                 "charsVisited          11\n"
                 "words                 [app, apple]\n",
                 buffer_text(&out));
    to_buffer_free(&out);
    to_result_free(&result);

    check("json script", run_text("insert app\ninsert apple\ncontains app\ndelete apple\n",
                                   &result, &error));
    to_buffer_init(&out);
    check("render json", to_render_json(&result, &out));
    check_string("json text",
                 "{\n"
                 "  \"size\": 1,\n"
                 "  \"peakSize\": 2,\n"
                 "  \"nodes\": 4,\n"
                 "  \"peakNodes\": 6,\n"
                 "  \"height\": 3,\n"
                 "  \"operations\": 4,\n"
                 "  \"inserts\": 2,\n"
                 "  \"duplicates\": 0,\n"
                 "  \"deletes\": 1,\n"
                 "  \"prunedNodes\": 2,\n"
                 "  \"lookups\": 1,\n"
                 "  \"builds\": 0,\n"
                 "  \"charsVisited\": 16,\n"
                 "  \"words\": [\"app\"]\n"
                 "}\n",
                 buffer_text(&out));
    to_buffer_free(&out);
    to_result_free(&result);

    /* JSON escaping: quotes, backslash, NUL, controls, readable Korean. */
    const char escape_script[] = "insert a\"b\ninsert c\\d\ninsert a\0b\n";
    check("json escape script", run_bytes(escape_script, sizeof escape_script - 1, &result,
                                          &error));
    to_buffer_init(&out);
    check("render json escape", to_render_json(&result, &out));
    check_contains("json escape quote word", buffer_text(&out), "\"a\\\"b\"");
    check_contains("json escape backslash word", buffer_text(&out), "\"c\\\\d\"");
    check_contains("json escape nul word", buffer_text(&out), "\"a\\u0000b\"");
    check_contains("json escape order", buffer_text(&out), "\"words\": [\"a\\u0000b\", \"a\\\"b\", \"c\\\\d\"]");
    to_buffer_free(&out);
    to_result_free(&result);

    check("json korean", run_text("insert 안녕\n", &result, &error));
    to_buffer_init(&out);
    check("render json korean", to_render_json(&result, &out));
    check_contains("json korean readable", buffer_text(&out), "\"안녕\"");
    to_buffer_free(&out);
    to_result_free(&result);

    /* json_quote direct checks. */
    to_buffer_init(&out);
    check("json quote plain", to_json_quote(&out, "hello", 5));
    check_string("json quote plain text", "\"hello\"", buffer_text(&out));
    out.length = 0;
    if (out.data != NULL) {
        out.data[0] = '\0';
    }
    check("json quote controls", to_json_quote(&out, "\n\r\t\b\f\0\x01\x1f", 8));
    check_string("json quote controls text", "\"\\n\\r\\t\\b\\f\\u0000\\u0001\\u001f\"",
                 buffer_text(&out));
    to_buffer_free(&out);

    to_buffer_free(&error);
}

/* -- stress -------------------------------------------------------------- */

static void stress_checks(void)
{
    to_result result;
    to_buffer error;
    to_buffer_init(&error);

    to_buffer script;
    to_buffer_init(&script);
    bool built = true;
    for (int index = 0; index < 200 && built; index++) {
        char line[32];
        snprintf(line, sizeof line, "insert word%03d\n", index);
        built = to_buffer_append(&script, line);
    }
    built = built && to_buffer_append(&script, "size\nheight\nkeys word1\n");
    for (int index = 0; index < 200 && built; index++) {
        char line[32];
        snprintf(line, sizeof line, "delete word%03d\n", index);
        built = to_buffer_append(&script, line);
    }
    built = built && to_buffer_append(&script, "size\nnodes\n");
    check("stress script built", built);

    check("stress run", run_bytes(script.data, script.length, &result, &error));
    check_size("stress final size", 0, result.size);
    check_size("stress final nodes", 1, result.nodes);
    check_size("stress peak size", 200, result.peak_size);
    check_size("stress height at end", 0, result.height);
    check_size("stress deletes", 200, result.deletes);
    check_size("stress pruned equals peak nodes minus one", result.peak_nodes - 1,
               result.pruned_nodes);
    check_contains("stress keys output start", buffer_text(&result.output),
                   "200\n7\n[word100, word101");
    to_result_free(&result);
    to_buffer_free(&script);

    /* A 2000-character word never exhausts the stack (iterative walks). */
    to_buffer long_script;
    to_buffer_init(&long_script);
    built = to_buffer_append(&long_script, "insert ");
    for (int index = 0; index < 2000 && built; index++) {
        built = to_buffer_append_char(&long_script, 'a');
    }
    built = built && to_buffer_append(&long_script, "\nheight\ncontains ");
    for (int index = 0; index < 2000 && built; index++) {
        built = to_buffer_append_char(&long_script, 'a');
    }
    built = built && to_buffer_append(&long_script, "\ndelete ");
    for (int index = 0; index < 2000 && built; index++) {
        built = to_buffer_append_char(&long_script, 'a');
    }
    built = built && to_buffer_append(&long_script, "\nnodes\n");
    check("long script built", built);
    check("long run", run_bytes(long_script.data, long_script.length, &result, &error));
    check_contains("long height at insert", buffer_text(&result.output), "2000\ntrue\n");
    check_size("long final nodes", 1, result.nodes);
    check_size("long size", 0, result.size);
    to_result_free(&result);
    to_buffer_free(&long_script);

    to_buffer_free(&error);
}

int main(void)
{
    buffer_checks();
    source_checks();
    parser_checks();
    basic_trie_checks();
    deletion_trie_checks();
    clear_build_checks();
    unicode_and_dump_checks();
    randomized_checks();
    engine_checks();
    report_checks();
    stress_checks();

    printf("checks run: %d, failed: %d\n", checks_run, checks_failed);
    return checks_failed == 0 ? 0 : 1;
}
