/*
 * Day 4 — the test suite: parsing, number comparison, paths, summary, reports.
 *
 * A zero-dependency harness: every check is a boolean helper, failures go to
 * stderr with the expected and the actual value, and the process exits with
 * status 1 when anything failed. Build and run with `make test`.
 */
#include "jsonread.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t passed;
static size_t failed;
static char detail[512];

/* ------------------------------------------------------------------------- */
/* Harness                                                                   */
/* ------------------------------------------------------------------------- */

static void check(const char *name, bool ok)
{
    if (ok) {
        passed++;
    } else {
        failed++;
        fprintf(stderr, "FAIL: %s — %s\n", name, detail[0] == '\0' ? "check failed" : detail);
    }
    detail[0] = '\0';
}

static bool decode(const char *text, jr_text *out)
{
    size_t bad_offset = 0;
    if (jr_text_decode((const unsigned char *)text, strlen(text), out, &bad_offset) != JR_OK) {
        snprintf(detail, sizeof detail, "input is not valid UTF-8 at offset %zu", bad_offset);
        return false;
    }
    return true;
}

static bool parse_ok(const char *text, jr_node **out)
{
    jr_text decoded;
    char message[JR_ERROR_LEN] = {0};
    jr_status status;

    *out = NULL;
    if (!decode(text, &decoded)) {
        return false;
    }
    status = jr_parse(&decoded, out, message, sizeof message);
    jr_text_free(&decoded);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "parse failed: %s", message);
        return false;
    }
    return true;
}

static bool parse_fails_n(const char *text, size_t length, const char *expected)
{
    jr_text decoded;
    jr_node *node = NULL;
    char message[JR_ERROR_LEN] = {0};
    size_t bad_offset = 0;
    jr_status status;

    if (jr_text_decode((const unsigned char *)text, length, &decoded, &bad_offset) != JR_OK) {
        snprintf(detail, sizeof detail, "input is not valid UTF-8 at offset %zu", bad_offset);
        return false;
    }
    status = jr_parse(&decoded, &node, message, sizeof message);
    jr_text_free(&decoded);
    if (status != JR_ERR_JSON) {
        jr_node_free(node);
        snprintf(detail, sizeof detail, "expected the error <%s>, got status %d", expected,
                 (int)status);
        return false;
    }
    if (strcmp(message, expected) != 0) {
        snprintf(detail, sizeof detail, "expected <%s> but was <%s>", expected, message);
        return false;
    }
    return true;
}

static bool parse_fails(const char *text, const char *expected)
{
    return parse_fails_n(text, strlen(text), expected);
}

static bool number_is(const char *text, const char *expected)
{
    jr_node *node = NULL;
    bool ok;

    if (!parse_ok(text, &node)) {
        return false;
    }
    ok = node->kind == JR_NUMBER && strcmp(node->as.number.literal, expected) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected number literal <%s>", expected);
    }
    jr_node_free(node);
    return ok;
}

static bool kind_is(const char *text, jr_kind expected)
{
    jr_node *node = NULL;
    bool ok;

    if (!parse_ok(text, &node)) {
        return false;
    }
    ok = node->kind == expected;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected kind %s, got %s", jr_kind_name(expected),
                 jr_kind_name(node->kind));
    }
    jr_node_free(node);
    return ok;
}

static bool boolean_is(const char *text, bool expected)
{
    jr_node *node = NULL;
    bool ok;

    if (!parse_ok(text, &node)) {
        return false;
    }
    ok = node->kind == JR_BOOLEAN && node->as.boolean == expected;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected boolean %s", expected ? "true" : "false");
    }
    jr_node_free(node);
    return ok;
}

static bool string_is_n(const char *text, const char *expected, size_t expected_len)
{
    jr_node *node = NULL;
    bool ok;

    if (!parse_ok(text, &node)) {
        return false;
    }
    ok = node->kind == JR_STRING && node->as.string.length == expected_len &&
         memcmp(node->as.string.data, expected, expected_len) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "string value differed (length %zu, expected %zu)",
                 node->kind == JR_STRING ? node->as.string.length : 0, expected_len);
    }
    jr_node_free(node);
    return ok;
}

static bool string_is(const char *text, const char *expected)
{
    return string_is_n(text, expected, strlen(expected));
}

static bool array_count_is(const char *text, size_t expected)
{
    jr_node *node = NULL;
    bool ok;

    if (!parse_ok(text, &node)) {
        return false;
    }
    ok = node->kind == JR_ARRAY && node->as.array.count == expected;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected array of length %zu", expected);
    }
    jr_node_free(node);
    return ok;
}

static bool array_number_is(const char *text, size_t index, const char *expected)
{
    jr_node *node = NULL;
    bool ok = false;

    if (!parse_ok(text, &node)) {
        return false;
    }
    if (node->kind == JR_ARRAY && index < node->as.array.count &&
        node->as.array.items[index]->kind == JR_NUMBER) {
        ok = strcmp(node->as.array.items[index]->as.number.literal, expected) == 0;
    }
    if (!ok) {
        snprintf(detail, sizeof detail, "expected array[%zu] to be <%s>", index, expected);
    }
    jr_node_free(node);
    return ok;
}

static bool object_count_is(const char *text, size_t expected)
{
    jr_node *node = NULL;
    bool ok;

    if (!parse_ok(text, &node)) {
        return false;
    }
    ok = node->kind == JR_OBJECT && node->as.object.count == expected;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected object with %zu members", expected);
    }
    jr_node_free(node);
    return ok;
}

static bool object_key_is(const char *text, size_t index, const char *expected)
{
    jr_node *node = NULL;
    bool ok = false;

    if (!parse_ok(text, &node)) {
        return false;
    }
    if (node->kind == JR_OBJECT && index < node->as.object.count) {
        ok = node->as.object.members[index].key_length == strlen(expected) &&
             memcmp(node->as.object.members[index].key, expected, strlen(expected)) == 0;
    }
    if (!ok) {
        snprintf(detail, sizeof detail, "expected member %zu key <%s>", index, expected);
    }
    jr_node_free(node);
    return ok;
}

static bool object_member_number_is(const char *text, size_t index, const char *expected)
{
    jr_node *node = NULL;
    bool ok = false;

    if (!parse_ok(text, &node)) {
        return false;
    }
    if (node->kind == JR_OBJECT && index < node->as.object.count) {
        jr_node *value = node->as.object.members[index].value;
        ok = value->kind == JR_NUMBER && strcmp(value->as.number.literal, expected) == 0;
    }
    if (!ok) {
        snprintf(detail, sizeof detail, "expected member %zu value <%s>", index, expected);
    }
    jr_node_free(node);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Parser                                                                    */
/* ------------------------------------------------------------------------- */

static void scalar_checks(void)
{
    check("number literal is kept", number_is("123.4500", "123.4500"));
    check("negative number", number_is("-7", "-7"));
    check("zero", number_is("0", "0"));
    check("string is decoded", string_is("\"hello\"", "hello"));
    check("true", boolean_is("true", true));
    check("false", boolean_is("false", false));
    check("null", kind_is("null", JR_NULL));
    check("surrounding whitespace", number_is(" \t\r\n 42 \r\n\t ", "42"));
    check("empty input",
          parse_fails("", "line 1, column 1: unexpected end of input where a value was expected."));
    check("whitespace only input",
          parse_fails(" \n ", "line 2, column 2: unexpected end of input where a value was expected."));
    check("trailing content",
          parse_fails("1 2", "line 1, column 3: unexpected character '2' after the root value."));
    check("trailing content after string",
          parse_fails("\"a\" x", "line 1, column 5: unexpected character 'x' after the root value."));
    check("trailing content after true",
          parse_fails("truee", "line 1, column 5: unexpected character 'e' after the root value."));
    check("non-json whitespace",
          parse_fails("\xC2\xA0" "1", "line 1, column 1: expected a value, found '\xC2\xA0'."));
    check("form feed is not whitespace",
          parse_fails("\x0c" "1", "line 1, column 1: expected a value, found U+000C."));
    check("unexpected character when value expected",
          parse_fails("{\"a\": }", "line 1, column 7: expected a value, found '}'."));
    check("broken true", parse_fails("tru", "line 1, column 1: invalid literal: expected 'true'."));
    check("broken true with character",
          parse_fails("trux", "line 1, column 1: invalid literal: expected 'true'."));
    check("broken false", parse_fails("fals", "line 1, column 1: invalid literal: expected 'false'."));
    check("broken null", parse_fails("nul", "line 1, column 1: invalid literal: expected 'null'."));
    check("true with wrong case",
          parse_fails("True", "line 1, column 1: expected a value, found 'T'."));
}

static void number_checks(void)
{
    static const char *const valid[] = {
        "0", "-0", "1", "-1", "10", "1234567890", "0.5", "-0.5", "1e3",
        "1E3", "1e+3", "1e-3", "0.0e0", "123.456e-78"
    };
    size_t index;
    for (index = 0; index < sizeof valid / sizeof valid[0]; index++) {
        char name[64];
        snprintf(name, sizeof name, "valid number %s", valid[index]);
        check(name, number_is(valid[index], valid[index]));
    }
    check("leading zero",
          parse_fails("01", "line 1, column 2: invalid number: leading zeros are not allowed."));
    check("negative leading zero",
          parse_fails("-01", "line 1, column 3: invalid number: leading zeros are not allowed."));
    check("double zero",
          parse_fails("00", "line 1, column 2: invalid number: leading zeros are not allowed."));
    check("leading zero with fraction",
          parse_fails("00.5", "line 1, column 2: invalid number: leading zeros are not allowed."));
    check("number starting with dot",
          parse_fails(".5", "line 1, column 1: invalid number: a number cannot start with '.'."));
    check("leading plus",
          parse_fails("+1", "line 1, column 1: invalid number: a leading '+' is not allowed."));
    check("dot without fraction digit",
          parse_fails("1.", "line 1, column 3: invalid number: expected a digit after the decimal point."));
    check("dot followed by bracket",
          parse_fails("[1.]", "line 1, column 4: invalid number: expected a digit after the decimal point."));
    check("exponent without digits",
          parse_fails("1e", "line 1, column 3: invalid number: expected a digit in the exponent."));
    check("exponent sign without digits",
          parse_fails("1e+", "line 1, column 4: invalid number: expected a digit in the exponent."));
    check("minus without digits",
          parse_fails("-", "line 1, column 2: invalid number: expected a digit after '-'."));
    check("minus followed by letter",
          parse_fails("-a", "line 1, column 2: invalid number: expected a digit after '-'."));
    check("unicode digit is not a json digit",
          parse_fails("\xD9\xA1", "line 1, column 1: expected a value, found '\xD9\xA1'."));
    check("two numbers need a separator",
          parse_fails("[1 2]", "line 1, column 4: expected ',' or ']', found '2'."));
    check("second decimal point is after the root",
          parse_fails("1.2.3", "line 1, column 4: unexpected character '.' after the root value."));
}

static void string_checks(void)
{
    check("empty string", string_is("\"\"", ""));
    check("simple escapes", string_is("\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"", "\"\\/\b\f\n\r\t"));
    check("unicode escape", string_is("\"\\u0041\\u00e9\"", "A\xC3\xA9"));
    check("surrogate pair", string_is("\"\\uD83D\\uDE00\"", "\xF0\x9F\x98\x80"));
    check("gothic surrogate pair", string_is("\"\\ud834\\udd1e\"", "\xF0\x9D\x84\x9E"));
    check("raw korean", string_is("\"안성호\"", "안성호"));
    check("raw emoji", string_is("\"😀\"", "😀"));
    check("escaped slash", string_is("\"a\\/b\"", "a/b"));
    check("nul code point keeps its length", string_is_n("\"a\\u0000b\"", "a\0b", 3));
    check("unterminated string", parse_fails("\"abc", "line 1, column 5: unterminated string."));
    check("unterminated after backslash", parse_fails("\"a\\", "line 1, column 4: unterminated string."));
    check("newline in string is rejected",
          parse_fails("\"a\nb\"", "line 1, column 3: control character U+000A must be escaped in a string."));
    check("tab in string is rejected",
          parse_fails("\"\t\"", "line 1, column 2: control character U+0009 must be escaped in a string."));
    check("nul in string is rejected",
          parse_fails_n("\"a\0b\"", 5,
                        "line 1, column 3: control character U+0000 must be escaped in a string."));
    check("invalid escape", parse_fails("\"\\x\"", "line 1, column 2: invalid escape sequence '\\x'."));
    check("invalid escape control character",
          parse_fails("\"\\\n\"", "line 1, column 2: invalid escape sequence: backslash followed by U+000A."));
    check("short unicode escape", parse_fails("\"\\u12\"", "line 1, column 2: invalid Unicode escape sequence."));
    check("non hex unicode escape", parse_fails("\"\\u12G4\"", "line 1, column 2: invalid Unicode escape sequence."));
    check("unpaired high surrogate",
          parse_fails("\"\\uD800\"", "line 1, column 2: unpaired high surrogate in Unicode escape sequence."));
    check("high surrogate followed by normal escape",
          parse_fails("\"\\uD800\\u0041\"", "line 1, column 2: unpaired high surrogate in Unicode escape sequence."));
    check("high surrogate followed by text",
          parse_fails("\"\\uD800x\"", "line 1, column 2: unpaired high surrogate in Unicode escape sequence."));
    check("high surrogate followed by two highs",
          parse_fails("\"\\uD800\\uD800\"", "line 1, column 2: unpaired high surrogate in Unicode escape sequence."));
    check("low surrogate alone",
          parse_fails("\"\\uDC00\"", "line 1, column 2: unpaired low surrogate in Unicode escape sequence."));
    check("bad hex in low surrogate",
          parse_fails("\"\\uD800\\uZZZZ\"", "line 1, column 8: invalid Unicode escape sequence."));
}

static void container_checks(void)
{
    check("empty object", kind_is("{}", JR_OBJECT));
    check("empty array", kind_is("[]", JR_ARRAY));
    check("empty object has no members", object_count_is("{}", 0));
    check("empty array has no items", array_count_is("[]", 0));
    check("object keeps order (first key)", object_key_is("{\"b\": 2, \"a\": 1}", 0, "b"));
    check("object keeps order (second key)", object_key_is("{\"b\": 2, \"a\": 1}", 1, "a"));
    check("object keeps values in order", object_member_number_is("{\"b\": 2, \"a\": 1}", 0, "2"));
    check("array keeps order first", array_number_is("[3, 1, 2]", 0, "3"));
    check("array keeps order last", array_number_is("[3, 1, 2]", 2, "2"));
    check("nested document parses", kind_is("{\"a\": [1, {\"b\": true}, []]}", JR_OBJECT));
    check("whitespace between tokens", object_count_is("{ \"a\" : [ 1 , 2 ] , \"b\" : null }", 2));
    check("empty string key", object_key_is("{\"\": 1, \"a b\": 2, \"지점\": 3}", 0, ""));
    check("key with spaces", object_key_is("{\"\": 1, \"a b\": 2, \"지점\": 3}", 1, "a b"));
    check("key with hangul", object_key_is("{\"\": 1, \"a b\": 2, \"지점\": 3}", 2, "지점"));
    check("trailing comma in object",
          parse_fails("{\"a\": 1,}", "line 1, column 9: trailing comma in an object is not allowed."));
    check("comma first in object",
          parse_fails("{,}", "line 1, column 2: expected a member name or '}' in the object, found ','."));
    check("trailing comma in array",
          parse_fails("[1,]", "line 1, column 4: trailing comma in an array is not allowed."));
    check("double comma in array",
          parse_fails("[1,,2]", "line 1, column 4: expected a value, found ','."));
    check("missing colon", parse_fails("{\"a\" 1}", "line 1, column 6: expected ':', found '1'."));
    check("missing comma between members",
          parse_fails("{\"a\": 1 \"b\": 2}", "line 1, column 9: expected ',' or '}', found '\"'."));
    check("member name must be a string",
          parse_fails("{1: 2}", "line 1, column 2: expected a member name or '}' in the object, found '1'."));
    check("member name after comma must be a string",
          parse_fails("{\"a\": 1, 2: 3}", "line 1, column 10: expected a member name in the object, found '2'."));
    check("duplicate key",
          parse_fails("{\"a\": 1, \"a\": 2}", "line 1, column 10: duplicate key \"a\" in the object."));
    check("duplicate key after escape",
          parse_fails("{\"\\u0061\": 1, \"a\": 2}", "line 1, column 15: duplicate key \"a\" in the object."));
    check("duplicate key message escapes the key",
          parse_fails("{\"a\\\"b\": 1, \"a\\\"b\": 2}",
                      "line 1, column 13: duplicate key \"a\\\"b\" in the object."));
    check("object eof after open",
          parse_fails("{", "line 1, column 2: unexpected end of input in an object."));
    check("object eof after comma",
          parse_fails("{\"a\": 1,", "line 1, column 9: unexpected end of input in an object."));
    check("object eof expecting colon",
          parse_fails("{\"a\"", "line 1, column 5: unexpected end of input, expected ':'."));
    check("object eof expecting value",
          parse_fails("{\"a\":", "line 1, column 6: unexpected end of input where a value was expected."));
    check("object eof expecting comma or close",
          parse_fails("{\"a\": 1", "line 1, column 8: unexpected end of input, expected ',' or '}'."));
    check("array eof after open",
          parse_fails("[", "line 1, column 2: unexpected end of input in an array."));
    check("array eof after comma",
          parse_fails("[1,", "line 1, column 4: unexpected end of input in an array."));
    check("array eof expecting comma or close",
          parse_fails("[1", "line 1, column 3: unexpected end of input, expected ',' or ']'."));
    check("unexpected character in array",
          parse_fails("[1}", "line 1, column 3: expected ',' or ']', found '}'."));
}

static void position_checks(void)
{
    check("line and column after lf",
          parse_fails("{\n  \"a\": 1,\n  \"b\": ?\n}", "line 3, column 8: expected a value, found '?'."));
    check("crlf counts as one line break",
          parse_fails("{\r\n  \"a\": 1,\r\n  \"b\": ?\r\n}", "line 3, column 8: expected a value, found '?'."));
    check("bare cr counts as a line break",
          parse_fails("{\r  \"a\": ?\r}", "line 2, column 8: expected a value, found '?'."));
    check("column counts code points",
          parse_fails("{\"한글\": ?}", "line 1, column 8: expected a value, found '?'."));
    check("column counts astral code points as one",
          parse_fails("{\"a😀\": ?}", "line 1, column 8: expected a value, found '?'."));
    check("eof position after newline",
          parse_fails("[\n", "line 2, column 1: unexpected end of input in an array."));
}

static void bom_and_depth_checks(void)
{
    check("leading bom is ignored", array_count_is("\xEF\xBB\xBF[1, 2]", 2));
    check("two boms are one too many",
          parse_fails("\xEF\xBB\xBF\xEF\xBB\xBF" "1", "line 1, column 1: expected a value, found '\xEF\xBB\xBF'."));
    check("bom inside a string is content", string_is("\"\xEF\xBB\xBF\"", "\xEF\xBB\xBF"));
    check("bom only is empty",
          parse_fails("\xEF\xBB\xBF", "line 1, column 1: unexpected end of input where a value was expected."));
    {
        size_t depth = JR_MAX_DEPTH;
        char *text = malloc(depth * 2 + 1);
        size_t index;
        jr_node *node = NULL;
        char name[64];
        snprintf(name, sizeof name, "maximum depth %d is accepted", JR_MAX_DEPTH);
        if (text == NULL) {
            snprintf(detail, sizeof detail, "out of memory in test");
            check(name, false);
        } else {
            for (index = 0; index < depth; index++) text[index] = '[';
            for (index = 0; index < depth; index++) text[depth + index] = ']';
            text[depth * 2] = '\0';
            check(name, parse_ok(text, &node) && node->kind == JR_ARRAY);
            jr_node_free(node);
            free(text);
        }
    }
    {
        size_t depth = JR_MAX_DEPTH + 1;
        char *text = malloc(depth * 2 + 1);
        size_t index;
        char expected[128];
        char name[64];
        snprintf(name, sizeof name, "depth over the limit %d is rejected", JR_MAX_DEPTH);
        snprintf(expected, sizeof expected, "line 1, column %d: nesting is too deep (limit %d).",
                 (int)(JR_MAX_DEPTH + 1), JR_MAX_DEPTH);
        if (text == NULL) {
            snprintf(detail, sizeof detail, "out of memory in test");
            check(name, false);
        } else {
            for (index = 0; index < depth; index++) text[index] = '[';
            for (index = 0; index < depth; index++) text[depth + index] = ']';
            text[depth * 2] = '\0';
            check(name, parse_fails(text, expected));
            free(text);
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Number comparison                                                         */
/* ------------------------------------------------------------------------- */

static bool compare_is(const char *a, const char *b, int expected)
{
    int result = 0;
    jr_status status = jr_compare_numbers(a, b, &result);

    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "compare failed with status %d", (int)status);
        return false;
    }
    if (result != expected) {
        snprintf(detail, sizeof detail, "compare(%s, %s): expected %d but was %d", a, b,
                 expected, result);
        return false;
    }
    return true;
}

static void comparison_checks(void)
{
    check("1 equals 1.0", compare_is("1", "1.0", 0));
    check("1 equals 1e0", compare_is("1", "1e0", 0));
    check("0.1 equals 1e-1", compare_is("0.1", "1e-1", 0));
    check("100 equals 1e2", compare_is("100", "1e2", 0));
    check("1.2300 equals 1.23", compare_is("1.2300", "1.23", 0));
    check("12e3 equals 12000", compare_is("12e3", "12000", 0));
    check("-1.5 equals -15e-1", compare_is("-1.5", "-15e-1", 0));
    check("0 equals -0", compare_is("0", "-0", 0));
    check("0.0 equals 0e5", compare_is("0.0", "0e5", 0));
    check("-0 equals -0.0", compare_is("-0", "-0.0", 0));
    check("1 < 2", compare_is("1", "2", -1));
    check("2 > 1", compare_is("2", "1", 1));
    check("-1 < 1", compare_is("-1", "1", -1));
    check("1 > -1", compare_is("1", "-1", 1));
    check("-2 < -1", compare_is("-2", "-1", -1));
    check("-1 > -2", compare_is("-1", "-2", 1));
    check("100 > 99.999", compare_is("100", "99.999", 1));
    check("0.0001 > 1e-5", compare_is("0.0001", "1e-5", 1));
    check("1e10 > 9e9", compare_is("1e10", "9e9", 1));
    check("123 < 124", compare_is("123", "124", -1));
    check("123.45 < 123.46", compare_is("123.45", "123.46", -1));
    check("long fraction greater", compare_is("1.0000000000000000001", "1.0", 1));
    check("1e400 > 9.9e399", compare_is("1e400", "9.9e399", 1));
    check("1e-400 < 2e-400", compare_is("1e-400", "2e-400", -1));
    check("1e400 > 1e-400", compare_is("1e400", "1e-400", 1));
    check("-1e400 < -1e-400", compare_is("-1e400", "-1e-400", -1));
    check("huge exponent digits greater",
          compare_is("1e999999999999999999999999999999", "9e99999999999999999999999999999", 1));
    check("huge negative exponent digits less",
          compare_is("-1e999999999999999999999999999999", "-9e99999999999999999999999999999", -1));
    check("same huge exponent compares digits",
          compare_is("1e999999999999999999999999999999", "2e999999999999999999999999999999", -1));
    check("huge negative exponents compare digits",
          compare_is("1e-999999999999999999999999999999", "2e-999999999999999999999999999999", -1));
    check("28 nines exponent is larger than 29 nines",
          compare_is("1e-9999999999999999999999999999", "1e-99999999999999999999999999999", 1));
    check("huge exponents that differ by one",
          compare_is("1e1000000000000000001", "1e1000000000000000000", 1));
    check("10eX equals 1eX+1",
          compare_is("10e1000000000000000000", "1e1000000000000000001", 0));
    check("long fraction with exponent equals one",
          compare_is("100000000000000000000e-20", "1", 0));
    check("long fraction with exponent less than one",
          compare_is("100000000000000000000e-21", "1", -1));
    check("compare zero with nonzero", compare_is("0", "1e-999999999999999999999999999", -1));
}

/* ------------------------------------------------------------------------- */
/* Paths                                                                     */
/* ------------------------------------------------------------------------- */

static bool path_syntax_fails(const char *path, const char *expected)
{
    jr_path parsed;
    char message[JR_ERROR_LEN] = {0};
    jr_status status = jr_path_parse(path, &parsed, message, sizeof message);

    if (status != JR_ERR_PATH_SYNTAX) {
        if (status == JR_OK) {
            jr_path_free(&parsed);
        }
        snprintf(detail, sizeof detail, "expected path syntax error <%s>, got status %d", expected,
                 (int)status);
        return false;
    }
    if (strcmp(message, expected) != 0) {
        snprintf(detail, sizeof detail, "expected <%s> but was <%s>", expected, message);
        return false;
    }
    return true;
}

static bool path_parses(const char *text, size_t count)
{
    jr_path parsed;
    char message[JR_ERROR_LEN] = {0};
    jr_status status = jr_path_parse(text, &parsed, message, sizeof message);

    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "path <%s> failed: %s", text, message);
        return false;
    }
    if (parsed.count != count) {
        snprintf(detail, sizeof detail, "path <%s>: expected %zu segments, got %zu", text, count,
                 parsed.count);
        jr_path_free(&parsed);
        return false;
    }
    jr_path_free(&parsed);
    return true;
}

static bool path_segment_is_key(const char *text, size_t index, const char *expected)
{
    jr_path parsed;
    char message[JR_ERROR_LEN] = {0};
    bool ok = false;

    if (jr_path_parse(text, &parsed, message, sizeof message) != JR_OK) {
        snprintf(detail, sizeof detail, "path <%s> failed: %s", text, message);
        return false;
    }
    if (index < parsed.count && !parsed.segments[index].is_index &&
        parsed.segments[index].key_length == strlen(expected) &&
        memcmp(parsed.segments[index].key, expected, strlen(expected)) == 0) {
        ok = true;
    }
    if (!ok) {
        snprintf(detail, sizeof detail, "path <%s> segment %zu key expected <%s>", text, index,
                 expected);
    }
    jr_path_free(&parsed);
    return ok;
}

static bool path_segment_is_index(const char *text, size_t index, int64_t expected)
{
    jr_path parsed;
    char message[JR_ERROR_LEN] = {0};
    bool ok = false;

    if (jr_path_parse(text, &parsed, message, sizeof message) != JR_OK) {
        snprintf(detail, sizeof detail, "path <%s> failed: %s", text, message);
        return false;
    }
    if (index < parsed.count && parsed.segments[index].is_index &&
        parsed.segments[index].index == expected) {
        ok = true;
    }
    if (!ok) {
        snprintf(detail, sizeof detail, "path <%s> segment %zu expected index %lld", text, index,
                 (long long)expected);
    }
    jr_path_free(&parsed);
    return ok;
}

static bool lookup_fails(const char *document, const char *path_text, const char *expected)
{
    jr_node *root = NULL;
    jr_path path;
    const jr_node *found = NULL;
    char message[JR_ERROR_LEN] = {0};
    jr_status status;
    char path_message[JR_ERROR_LEN] = {0};

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_path_parse(path_text, &path, path_message, sizeof path_message);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "test path failed to parse: %s", path_message);
        jr_node_free(root);
        return false;
    }
    status = jr_path_lookup(root, &path, path_text, &found, message, sizeof message);
    jr_path_free(&path);
    jr_node_free(root);
    if (status != JR_ERR_PATH_LOOKUP) {
        snprintf(detail, sizeof detail, "expected lookup error <%s>, got status %d", expected,
                 (int)status);
        return false;
    }
    if (strcmp(message, expected) != 0) {
        snprintf(detail, sizeof detail, "expected <%s> but was <%s>", expected, message);
        return false;
    }
    return true;
}

static bool selected_is(const char *document, const char *path_text, bool as_json,
                        const char *expected)
{
    jr_node *root = NULL;
    jr_path path;
    const jr_node *found = NULL;
    jr_buffer out;
    char message[JR_ERROR_LEN] = {0};
    jr_status status;
    bool ok = false;

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_path_parse(path_text, &path, message, sizeof message);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "test path failed to parse: %s", message);
        jr_node_free(root);
        return false;
    }
    status = jr_path_lookup(root, &path, path_text, &found, message, sizeof message);
    jr_path_free(&path);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "lookup failed: %s", message);
        jr_node_free(root);
        return false;
    }
    jr_buffer_init(&out);
    status = jr_render_selected(found, as_json, &out);
    if (status == JR_OK && strcmp(out.data == NULL ? "" : out.data, expected) == 0) {
        ok = true;
    }
    if (!ok) {
        snprintf(detail, sizeof detail, "selected <%s> rendered <%s>, expected <%s>", path_text,
                 out.data == NULL ? "" : out.data, expected);
    }
    jr_buffer_free(&out);
    jr_node_free(root);
    return ok;
}

static const char *const SAMPLE =
    "{\"user\": {\"name\": \"안성호\", \"tags\": [\"a\", \"b\"]}, "
    "\"items\": [{\"price\": 12.5}, {\"price\": 3}], \"ok\": true, \"none\": null}";

static void path_checks(void)
{
    check("simple key path", path_parses("name", 1));
    check("simple key text", path_segment_is_key("name", 0, "name"));
    check("nested keys path", path_parses("user.name", 2));
    check("nested keys first", path_segment_is_key("user.name", 0, "user"));
    check("nested keys second", path_segment_is_key("user.name", 1, "name"));
    check("index at root", path_segment_is_index("[2]", 0, 2));
    check("key then index then key count", path_parses("items[0].price", 3));
    check("key then index value", path_segment_is_index("items[0].price", 1, 0));
    check("key then index then key last", path_segment_is_key("items[0].price", 2, "price"));
    check("consecutive indexes count", path_parses("a[0][1]", 3));
    check("consecutive indexes second", path_segment_is_index("a[0][1]", 2, 1));
    check("index then key", path_segment_is_key("[0].name", 1, "name"));
    check("key may contain spaces and hangul", path_segment_is_key("첫 번째 값", 0, "첫 번째 값"));
    check("key may contain quotes", path_segment_is_key("a\"b", 0, "a\"b"));
    check("leading zeros in index", path_segment_is_index("a[007]", 1, 7));
    check("largest index is accepted", path_segment_is_index("a[2147483647]", 1, 2147483647LL));

    check("empty path", path_syntax_fails("", "invalid path '': the path must not be empty."));
    check("leading dot", path_syntax_fails(".a", "invalid path '.a': empty key at position 1."));
    check("trailing dot", path_syntax_fails("a.", "invalid path 'a.': empty key at position 3."));
    check("double dot", path_syntax_fails("a..b", "invalid path 'a..b': empty key at position 3."));
    check("dot before index", path_syntax_fails("a.[0]", "invalid path 'a.[0]': empty key at position 3."));
    check("close bracket at start", path_syntax_fails("]", "invalid path ']': unexpected ']' at position 1."));
    check("close bracket after key", path_syntax_fails("a]", "invalid path 'a]': unexpected ']' at position 2."));
    check("key immediately after index",
          path_syntax_fails("a[0]b", "invalid path 'a[0]b': unexpected 'b' at position 5."));
    check("unterminated index open only",
          path_syntax_fails("a[", "invalid path 'a[': unterminated index at position 2."));
    check("unterminated index digits",
          path_syntax_fails("a[12", "invalid path 'a[12': unterminated index at position 2."));
    check("empty index", path_syntax_fails("a[]", "invalid path 'a[]': expected a digit at position 3."));
    check("non digit index", path_syntax_fails("a[x]", "invalid path 'a[x]': expected a digit at position 3."));
    check("letter inside index",
          path_syntax_fails("a[12x]", "invalid path 'a[12x]': unexpected 'x' in index at position 5."));
    check("index too large",
          path_syntax_fails("a[2147483648]", "invalid path 'a[2147483648]': index is too large at position 3."));

    check("selected string prints decoded text", selected_is(SAMPLE, "user.name", false, "안성호\n"));
    check("selected number prints its literal", selected_is(SAMPLE, "items[0].price", false, "12.5\n"));
    check("selected boolean prints word", selected_is(SAMPLE, "ok", false, "true\n"));
    check("selected null prints word", selected_is(SAMPLE, "none", false, "null\n"));
    check("selected object prints compact json", selected_is(SAMPLE, "user", false,
          "{\"name\":\"안성호\",\"tags\":[\"a\",\"b\"]}\n"));
    check("selected array prints compact json", selected_is(SAMPLE, "user.tags", false,
          "[\"a\",\"b\"]\n"));
    check("json mode quotes a string", selected_is(SAMPLE, "user.name", true, "\"안성호\"\n"));
    check("json mode keeps a number literal", selected_is(SAMPLE, "items[0].price", true, "12.5\n"));
    check("json mode on array", selected_is(SAMPLE, "items", true, "[{\"price\":12.5},{\"price\":3}]\n"));
    check("string with escape prints raw",
          selected_is("{\"s\": \"line\\nbreak\"}", "s", false, "line\nbreak\n"));
    check("string with escape prints quoted in json mode",
          selected_is("{\"s\": \"line\\nbreak\"}", "s", true, "\"line\\nbreak\"\n"));
    check("missing key",
          lookup_fails(SAMPLE, "user.age", "path 'user.age': key \"age\" was not found."));
    check("key on array",
          lookup_fails(SAMPLE, "user.tags.name",
                       "path 'user.tags.name': cannot look up key \"name\" on a value of type array."));
    check("key on string",
          lookup_fails(SAMPLE, "user.name.first",
                       "path 'user.name.first': cannot look up key \"first\" on a value of type string."));
    check("index on object",
          lookup_fails(SAMPLE, "user[0]",
                       "path 'user[0]': cannot look up index [0] on a value of type object."));
    check("index out of range",
          lookup_fails(SAMPLE, "items[2]",
                       "path 'items[2]': index 2 is out of range (array length 2)."));
    check("index out of range on empty array",
          lookup_fails("[]", "[0]", "path '[0]': index 0 is out of range (array length 0)."));
    check("missing key quotes special characters",
          lookup_fails("{\"a\": 1}", "b\"c", "path 'b\"c': key \"b\\\"c\" was not found."));
}

/* ------------------------------------------------------------------------- */
/* Summary                                                                   */
/* ------------------------------------------------------------------------- */

static bool summary_counts_are(const char *document, size_t o, size_t a, size_t s, size_t n,
                               size_t b, size_t z)
{
    jr_node *root = NULL;
    jr_summary summary;
    jr_status status;
    bool ok;

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_summarize(root, "doc.json", &summary);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "summarize failed with status %d", (int)status);
        jr_node_free(root);
        return false;
    }
    ok = summary.counts[JR_OBJECT] == o && summary.counts[JR_ARRAY] == a &&
         summary.counts[JR_STRING] == s && summary.counts[JR_NUMBER] == n &&
         summary.counts[JR_BOOLEAN] == b && summary.counts[JR_NULL] == z;
    if (!ok) {
        snprintf(detail, sizeof detail, "counts were %zu/%zu/%zu/%zu/%zu/%zu",
                 summary.counts[JR_OBJECT], summary.counts[JR_ARRAY],
                 summary.counts[JR_STRING], summary.counts[JR_NUMBER],
                 summary.counts[JR_BOOLEAN], summary.counts[JR_NULL]);
    }
    jr_summary_free(&summary);
    jr_node_free(root);
    return ok;
}

static bool summary_depth_is(const char *document, int expected)
{
    jr_node *root = NULL;
    jr_summary summary;
    jr_status status;
    bool ok;

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_summarize(root, "doc.json", &summary);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "summarize failed");
        jr_node_free(root);
        return false;
    }
    ok = summary.depth == expected;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected depth %d but was %d", expected, summary.depth);
    }
    jr_summary_free(&summary);
    jr_node_free(root);
    return ok;
}

static bool summary_nodes_is(const char *document, size_t expected)
{
    jr_node *root = NULL;
    jr_summary summary;
    jr_status status;
    bool ok;

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_summarize(root, "doc.json", &summary);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "summarize failed");
        jr_node_free(root);
        return false;
    }
    ok = summary.nodes == expected;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected %zu nodes but was %zu", expected, summary.nodes);
    }
    jr_summary_free(&summary);
    jr_node_free(root);
    return ok;
}

static bool summary_root_is(const char *document, const char *expected)
{
    jr_node *root = NULL;
    jr_summary summary;
    jr_status status;
    bool ok;

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_summarize(root, "doc.json", &summary);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "summarize failed");
        jr_node_free(root);
        return false;
    }
    ok = strcmp(summary.root_kind, expected) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected root %s but was %s", expected, summary.root_kind);
    }
    jr_summary_free(&summary);
    jr_node_free(root);
    return ok;
}

static bool summary_longest_is(const char *document, size_t expected_length,
                               const char *expected_preview)
{
    jr_node *root = NULL;
    jr_summary summary;
    jr_status status;
    bool ok;

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_summarize(root, "doc.json", &summary);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "summarize failed");
        jr_node_free(root);
        return false;
    }
    ok = summary.has_string && summary.longest_length == expected_length &&
         summary.longest_preview_length == strlen(expected_preview) &&
         memcmp(summary.longest_preview, expected_preview, summary.longest_preview_length) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "longest was <%s> (len %zu), expected <%s> (len %zu)",
                 summary.has_string ? summary.longest_preview : "(none)",
                 summary.has_string ? summary.longest_length : 0, expected_preview,
                 expected_length);
    }
    jr_summary_free(&summary);
    jr_node_free(root);
    return ok;
}

static bool summary_has_no_strings(const char *document)
{
    jr_node *root = NULL;
    jr_summary summary;
    jr_status status;
    bool ok;

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_summarize(root, "doc.json", &summary);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "summarize failed");
        jr_node_free(root);
        return false;
    }
    ok = !summary.has_string && summary.longest_preview == NULL;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected no strings");
    }
    jr_summary_free(&summary);
    jr_node_free(root);
    return ok;
}

static bool summary_number_extreme_is(const char *document, bool want_min, const char *expected)
{
    jr_node *root = NULL;
    jr_summary summary;
    jr_status status;
    const char *actual;
    bool ok;

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_summarize(root, "doc.json", &summary);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "summarize failed");
        jr_node_free(root);
        return false;
    }
    actual = want_min ? summary.min_number : summary.max_number;
    if (expected == NULL) {
        ok = !summary.has_numbers && actual == NULL;
    } else {
        ok = summary.has_numbers && actual != NULL && strcmp(actual, expected) == 0;
    }
    if (!ok) {
        snprintf(detail, sizeof detail, "expected %s <%s> but was <%s>", want_min ? "min" : "max",
                 expected == NULL ? "(null)" : expected, actual == NULL ? "(null)" : actual);
    }
    jr_summary_free(&summary);
    jr_node_free(root);
    return ok;
}

static bool summary_text_is(const char *document, const char *source, const char *expected)
{
    jr_node *root = NULL;
    jr_summary summary;
    jr_buffer out;
    jr_status status;
    bool ok = false;

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_summarize(root, source, &summary);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "summarize failed");
        jr_node_free(root);
        return false;
    }
    jr_buffer_init(&out);
    status = jr_render_summary_text(&summary, &out);
    if (status == JR_OK && out.data != NULL && strcmp(out.data, expected) == 0) {
        ok = true;
    } else if (status == JR_OK) {
        snprintf(detail, sizeof detail, "text was <%s>", out.data == NULL ? "" : out.data);
    } else {
        snprintf(detail, sizeof detail, "render failed with status %d", (int)status);
    }
    jr_buffer_free(&out);
    jr_summary_free(&summary);
    jr_node_free(root);
    return ok;
}

static bool summary_json_is(const char *document, const char *source, const char *expected)
{
    jr_node *root = NULL;
    jr_summary summary;
    jr_buffer out;
    jr_status status;
    bool ok = false;

    if (!parse_ok(document, &root)) {
        return false;
    }
    status = jr_summarize(root, source, &summary);
    if (status != JR_OK) {
        snprintf(detail, sizeof detail, "summarize failed");
        jr_node_free(root);
        return false;
    }
    jr_buffer_init(&out);
    status = jr_render_summary_json(&summary, &out);
    if (status == JR_OK && out.data != NULL && strcmp(out.data, expected) == 0) {
        ok = true;
    } else if (status == JR_OK) {
        snprintf(detail, sizeof detail, "json was <%s>", out.data == NULL ? "" : out.data);
    } else {
        snprintf(detail, sizeof detail, "render failed with status %d", (int)status);
    }
    jr_buffer_free(&out);
    jr_summary_free(&summary);
    jr_node_free(root);
    return ok;
}

static bool json_quote_is(const char *text, const char *expected)
{
    jr_buffer out;
    bool ok;

    jr_buffer_init(&out);
    if (jr_buffer_append_json_string(&out, text, strlen(text)) != JR_OK) {
        snprintf(detail, sizeof detail, "append failed");
        jr_buffer_free(&out);
        return false;
    }
    ok = out.data != NULL && strcmp(out.data, expected) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "quoted <%s>, expected <%s>",
                 out.data == NULL ? "" : out.data, expected);
    }
    jr_buffer_free(&out);
    return ok;
}

static bool json_quote_n_is(const char *text, size_t length, const char *expected)
{
    jr_buffer out;
    bool ok;

    jr_buffer_init(&out);
    if (jr_buffer_append_json_string(&out, text, length) != JR_OK) {
        snprintf(detail, sizeof detail, "append failed");
        jr_buffer_free(&out);
        return false;
    }
    ok = out.data != NULL && strcmp(out.data, expected) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "quoted <%s>, expected <%s>",
                 out.data == NULL ? "" : out.data, expected);
    }
    jr_buffer_free(&out);
    return ok;
}

static bool compact_is(const char *document, const char *expected)
{
    jr_node *root = NULL;
    jr_buffer out;
    jr_status status;
    bool ok = false;

    if (!parse_ok(document, &root)) {
        return false;
    }
    jr_buffer_init(&out);
    status = jr_render_compact(root, &out);
    if (status == JR_OK && out.data != NULL && strcmp(out.data, expected) == 0) {
        ok = true;
    } else if (status == JR_OK) {
        snprintf(detail, sizeof detail, "compact was <%s>", out.data == NULL ? "" : out.data);
    }
    jr_buffer_free(&out);
    jr_node_free(root);
    return ok;
}

static void summary_checks(void)
{
    check("scalar root summary", summary_root_is("42", "number"));
    check("scalar root counts", summary_counts_are("42", 0, 0, 0, 1, 0, 0));
    check("scalar root is one node", summary_nodes_is("42", 1));
    check("counts for every kind", summary_counts_are("{\"a\": [1, \"x\", true, null], \"b\": {\"c\": false}}",
                                                      2, 1, 1, 1, 2, 1));
    check("counts for every kind total", summary_nodes_is("{\"a\": [1, \"x\", true, null], \"b\": {\"c\": false}}", 8));
    check("object keys are not counted as strings", summary_counts_are("{\"hello\": \"world\"}", 1, 0, 1, 0, 0, 0));
    check("empty object is one node", summary_nodes_is("{}", 1));
    check("empty object depth", summary_depth_is("{}", 1));
    check("empty array is one node", summary_nodes_is("[]", 1));
    check("empty array depth", summary_depth_is("[]", 1));
    check("scalar depth is one", summary_depth_is("null", 1));
    check("one member depth", summary_depth_is("{\"a\": 1}", 2));
    check("nested depth", summary_depth_is("{\"a\": [1, {\"b\": \"x\"}]}", 4));
    check("deepest branch wins", summary_depth_is("[[1], [[[2]]], 3]", 5));
    check("no strings summary", summary_has_no_strings("[1, true, null]"));
    check("picks the longest string", summary_longest_is("[\"a\", \"abc\", \"ab\"]", 3, "abc"));
    check("tie keeps first in document order", summary_longest_is("{\"b\": \"first\", \"a\": \"other\"}", 5, "first"));
    check("escapes are decoded before measuring", summary_longest_is("\"a\\u0041b\"", 3, "aAb"));
    check("surrogate pair counts as one code point",
          summary_longest_is("\"\\uD83D\\uDE00\\uD83D\\uDE00\"", 2, "😀😀"));
    check("korean counts code points", summary_longest_is("\"안성호\"", 3, "안성호"));
    check("empty string is a string", summary_longest_is("\"\"", 0, ""));
    {
        char text[80];
        char expected[80];
        size_t index;
        for (index = 0; index < JR_PREVIEW_LIMIT; index++) text[index] = 'a';
        text[JR_PREVIEW_LIMIT] = '\0';
        snprintf(expected, sizeof expected, "\"%s\"", text);
        check("preview keeps a short string whole", summary_longest_is(expected, JR_PREVIEW_LIMIT, text));
    }
    {
        char text[80];
        char document[96];
        char expected[80];
        size_t index;
        for (index = 0; index < JR_PREVIEW_LIMIT + 5; index++) text[index] = 'a';
        text[JR_PREVIEW_LIMIT + 5] = '\0';
        snprintf(document, sizeof document, "\"%s\"", text);
        memcpy(expected, text, JR_PREVIEW_LIMIT);
        memcpy(expected + JR_PREVIEW_LIMIT, "\xE2\x80\xA6", 3);
        expected[JR_PREVIEW_LIMIT + 3] = '\0';
        check("preview truncates with ellipsis",
              summary_longest_is(document, JR_PREVIEW_LIMIT + 5, expected));
    }
    {
        jr_buffer document;
        char *expected;
        size_t index;
        bool ok;
        jr_buffer_init(&document);
        jr_buffer_append_char(&document, '"');
        for (index = 0; index < JR_PREVIEW_LIMIT + 1; index++) {
            jr_buffer_append(&document, "가");
        }
        jr_buffer_append_char(&document, '"');
        expected = malloc(JR_PREVIEW_LIMIT * 3 + 4);
        if (expected == NULL) {
            snprintf(detail, sizeof detail, "out of memory in test");
            check("truncation counts code points", false);
        } else {
            for (index = 0; index < JR_PREVIEW_LIMIT; index++) {
                memcpy(expected + index * 3, "가", 3);
            }
            memcpy(expected + JR_PREVIEW_LIMIT * 3, "\xE2\x80\xA6", 3);
            expected[JR_PREVIEW_LIMIT * 3 + 3] = '\0';
            ok = summary_longest_is(document.data, JR_PREVIEW_LIMIT + 1, expected);
            check("truncation counts code points", ok);
            free(expected);
        }
        jr_buffer_free(&document);
    }
    check("no numbers min", summary_number_extreme_is("[\"a\", null]", true, NULL));
    check("no numbers max", summary_number_extreme_is("[\"a\", null]", false, NULL));
    check("single number is min", summary_number_extreme_is("-4.5", true, "-4.5"));
    check("single number is max", summary_number_extreme_is("-4.5", false, "-4.5"));
    check("min keeps literal text", summary_number_extreme_is("[10, -2.50, 1e3, 0.5]", true, "-2.50"));
    check("max keeps literal text", summary_number_extreme_is("[10, -2.50, 1e3, 0.5]", false, "1e3"));
    check("comparison is numeric min", summary_number_extreme_is("[9, 10, 100, 2]", true, "2"));
    check("comparison is numeric max", summary_number_extreme_is("[9, 10, 100, 2]", false, "100"));
    check("negative decimal min", summary_number_extreme_is("[-0.0001, -0.001, -0.01]", true, "-0.01"));
    check("negative decimal max", summary_number_extreme_is("[-0.0001, -0.001, -0.01]", false, "-0.0001"));
    check("equal values keep first min", summary_number_extreme_is("[1.0, 1, 1e0]", true, "1.0"));
    check("equal values keep first max", summary_number_extreme_is("[1.0, 1, 1e0]", false, "1.0"));
    check("large exponent max", summary_number_extreme_is("[9.9e399, 1e400]", false, "1e400"));
    check("zero spellings compare equal min", summary_number_extreme_is("[-0, 0, 0.0]", true, "-0"));
    check("zero spellings compare equal max", summary_number_extreme_is("[-0, 0, 0.0]", false, "-0"));
}

static void report_checks(void)
{
    static const char *const full_text =
        "input         doc.json\n"
        "root          object\n"
        "depth         3\n"
        "nodes         7\n"
        "  object      1\n"
        "  array       1\n"
        "  string      1\n"
        "  number      2\n"
        "  boolean     1\n"
        "  null        1\n"
        "longestString 2  \"hi\"\n"
        "minNumber     1\n"
        "maxNumber     2\n";
    static const char *const full_json =
        "{\n"
        "  \"input\": \"samples/sample.json\",\n"
        "  \"root\": \"object\",\n"
        "  \"depth\": 3,\n"
        "  \"nodes\": 8,\n"
        "  \"counts\": {\"object\": 2, \"array\": 1, \"string\": 1, \"number\": 2, "
        "\"boolean\": 1, \"null\": 1},\n"
        "  \"longestString\": {\"length\": 5, \"preview\": \"hello\"},\n"
        "  \"minNumber\": \"1\",\n"
        "  \"maxNumber\": \"2.5\"\n"
        "}\n";
    check("quote plain", json_quote_is("hello", "\"hello\""));
    check("quote non-ascii stays readable", json_quote_is("안성호", "\"안성호\""));
    check("quote quote and backslash", json_quote_is("a\"b\\c", "\"a\\\"b\\\\c\""));
    check("quote named escapes", json_quote_is("\b\f\n\r\t", "\"\\b\\f\\n\\r\\t\""));
    check("quote other control characters", json_quote_n_is("\x00\x01\x1f", 3, "\"\\u0000\\u0001\\u001f\""));
    check("quote del and slash are not escaped", json_quote_is("\x7f/", "\"\x7f/\""));
    check("compact object", compact_is("{\"a\": 1, \"b\": 2}", "{\"a\":1,\"b\":2}"));
    check("compact array", compact_is("[1, 2, 3]", "[1,2,3]"));
    check("compact nested", compact_is("{\"a\": [true, null, \"x\\ny\"]}", "{\"a\":[true,null,\"x\\ny\"]}"));
    check("compact keeps number literal", compact_is("1.50e+02", "1.50e+02"));
    check("compact string root", compact_is("\"a\\\"b\"", "\"a\\\"b\""));

    check("full text report",
          summary_text_is("{\"s\": \"hi\", \"n\": 1, \"b\": true, \"z\": null, \"a\": [2]}",
                          "doc.json", full_text));
    check("full json report",
          summary_json_is("{\"a\": [1, \"hello\", true], \"b\": null, \"c\": {\"d\": 2.5}}",
                          "samples/sample.json", full_json));
    {
        jr_node *root = NULL;
        jr_summary summary;
        jr_buffer out;
        bool ok = false;
        if (parse_ok("[true, null]", &root) &&
            jr_summarize(root, "<stdin>", &summary) == JR_OK) {
            jr_buffer_init(&out);
            if (jr_render_summary_text(&summary, &out) == JR_OK && out.data != NULL) {
                ok = strstr(out.data, "longestString -\n") != NULL &&
                     strstr(out.data, "minNumber     -\n") != NULL &&
                     strstr(out.data, "maxNumber     -\n") != NULL;
            }
            if (!ok) {
                snprintf(detail, sizeof detail, "missing dashes in <%s>", out.data == NULL ? "" : out.data);
            }
            jr_buffer_free(&out);
            jr_summary_free(&summary);
        }
        jr_node_free(root);
        check("text report without strings or numbers", ok);
    }
    {
        jr_node *root = NULL;
        jr_summary summary;
        jr_buffer out;
        bool ok = false;
        if (parse_ok("\"a\\\"b\"", &root) && jr_summarize(root, "x.json", &summary) == JR_OK) {
            jr_buffer_init(&out);
            if (jr_render_summary_text(&summary, &out) == JR_OK && out.data != NULL) {
                ok = strstr(out.data, "longestString 3  \"a\\\"b\"\n") != NULL;
            }
            jr_buffer_free(&out);
            jr_summary_free(&summary);
        }
        jr_node_free(root);
        if (!ok) snprintf(detail, sizeof detail, "escaped preview not found");
        check("string with quotes is escaped in preview", ok);
    }
    {
        jr_node *root = NULL;
        jr_summary summary;
        jr_buffer out;
        bool ok = false;
        if (parse_ok("1", &root) && jr_summarize(root, "x.json", &summary) == JR_OK) {
            jr_buffer_init(&out);
            if (jr_render_summary_text(&summary, &out) == JR_OK && out.data != NULL) {
                size_t len = strlen(out.data);
                ok = len > 0 && out.data[len - 1] == '\n' &&
                     (len < 2 || out.data[len - 2] != '\n');
            }
            jr_buffer_free(&out);
            jr_summary_free(&summary);
        }
        jr_node_free(root);
        if (!ok) snprintf(detail, sizeof detail, "trailing newline check failed");
        check("every line ends with newline", ok);
    }
    {
        jr_node *root = NULL;
        jr_summary summary;
        jr_buffer out;
        bool ok = false;
        if (parse_ok("true", &root) && jr_summarize(root, "x.json", &summary) == JR_OK) {
            jr_buffer_init(&out);
            if (jr_render_summary_json(&summary, &out) == JR_OK && out.data != NULL) {
                ok = strstr(out.data, "  \"longestString\": null,\n") != NULL &&
                     strstr(out.data, "  \"minNumber\": null,\n") != NULL &&
                     strstr(out.data, "  \"maxNumber\": null\n") != NULL;
            }
            if (!ok) snprintf(detail, sizeof detail, "missing nulls");
            jr_buffer_free(&out);
            jr_summary_free(&summary);
        }
        jr_node_free(root);
        check("json report nulls when absent", ok);
    }
    check("json report quotes input name",
          summary_json_is("1", "a \"b\".json",
                          "{\n  \"input\": \"a \\\"b\\\".json\",\n  \"root\": \"number\",\n"
                          "  \"depth\": 1,\n  \"nodes\": 1,\n  \"counts\": {\"object\": 0, "
                          "\"array\": 0, \"string\": 0, \"number\": 1, \"boolean\": 0, \"null\": 0},\n"
                          "  \"longestString\": null,\n  \"minNumber\": \"1\",\n  \"maxNumber\": \"1\"\n}\n"));
    {
        jr_node *root = NULL;
        jr_summary summary;
        jr_buffer out;
        bool ok = false;
        if (parse_ok("\"a\\nb\"", &root) && jr_summarize(root, "x.json", &summary) == JR_OK) {
            jr_buffer_init(&out);
            if (jr_render_summary_json(&summary, &out) == JR_OK && out.data != NULL) {
                ok = strstr(out.data, "\"preview\": \"a\\nb\"") != NULL;
            }
            jr_buffer_free(&out);
            jr_summary_free(&summary);
        }
        jr_node_free(root);
        if (!ok) snprintf(detail, sizeof detail, "escaped preview missing");
        check("json report escapes preview", ok);
    }
}

/* ------------------------------------------------------------------------- */

int main(void);

int main(void)
{
    scalar_checks();
    number_checks();
    string_checks();
    container_checks();
    position_checks();
    bom_and_depth_checks();
    comparison_checks();
    path_checks();
    summary_checks();
    report_checks();

    printf("%zu/%zu checks passed\n", passed, passed + failed);
    return failed == 0 ? 0 : 1;
}
