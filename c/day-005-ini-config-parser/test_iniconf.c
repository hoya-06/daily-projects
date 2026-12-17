/*
 * Day 5 — tests for decoding, values, the line grammar, merging, queries, the
 * summary and the reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are listed,
 * and the process exits with status 1 if anything failed. Run with `make test`.
 */
#include "iniconf.h"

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

static void check_string(const char *name, const char *expected, const char *actual)
{
    checks_run++;
    if (strcmp(expected, actual) != 0) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%s>\n  but was  <%s>\n", name, expected,
                actual);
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

/* -- fixtures ------------------------------------------------------------- */

/** Parses @p text as one file and returns the status. */
static ic_status load(ic_config *config, const char *text, const char *source,
                      char *message, size_t message_len)
{
    ic_chars chars;
    ic_status status;

    ic_config_init(config);
    status = ic_chars_decode((const unsigned char *)text, strlen(text), &chars, NULL);
    if (status != IC_OK) {
        return status;
    }
    status = ic_config_read(config, source, &chars, message, message_len);
    ic_chars_free(&chars);
    return status;
}

/** Renders the swallowed view of @p text: every assignment as section|key|kind|text. */
static bool view_into(const char *text, ic_buffer *out)
{
    ic_config config;
    char message[IC_ERROR_LEN];
    size_t section_index;
    size_t key_index;

    if (load(&config, text, "config.ini", message, sizeof message) != IC_OK) {
        ic_config_free(&config);
        return false;
    }

    for (section_index = 0; section_index < config.count; section_index++) {
        const ic_section *section = config.sections[section_index];
        for (key_index = 0; key_index < section->count; key_index++) {
            const ic_key *key = &section->keys[key_index];

            if (out->length > 0 && ic_buffer_append_char(out, '\n') != IC_OK) {
                ic_config_free(&config);
                return false;
            }
            if (ic_buffer_append(out, section->name, section->name_length) != IC_OK
                || ic_buffer_append_char(out, '|') != IC_OK
                || ic_buffer_append(out, key->name, key->name_length) != IC_OK
                || ic_buffer_append_char(out, '|') != IC_OK
                || ic_buffer_append_string(out, ic_kind_name(key->value.kind)) != IC_OK
                || ic_buffer_append_char(out, '|') != IC_OK
                || ic_buffer_append(out, key->value.text.data == NULL ? ""
                                                                     : key->value.text.data,
                                    key->value.text.length)
                       != IC_OK) {
                ic_config_free(&config);
                return false;
            }
        }
    }
    ic_config_free(&config);
    return true;
}

/** The swallowed view of @p text as a NUL-terminated string (caller frees). */
static char *views(const char *text)
{
    ic_buffer buffer;

    ic_buffer_init(&buffer);
    if (!view_into(text, &buffer)) {
        ic_buffer_free(&buffer);
        return NULL;
    }
    if (buffer.data == NULL) {
        return calloc(1, 1);
    }
    return buffer.data;
}

static void expect_view(const char *name, const char *text, const char *expected)
{
    char *actual = views(text);

    if (actual == NULL) {
        checks_run++;
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  unexpected parse error\n", name);
        return;
    }
    check_string(name, expected, actual);
    free(actual);
}

static void expect_error(const char *name, const char *text, const char *expected)
{
    ic_config config;
    char message[IC_ERROR_LEN];
    ic_status status = load(&config, text, "config.ini", message, sizeof message);

    checks_run++;
    if (status != IC_ERR_INI) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected an error, status %d\n", name, (int)status);
    } else if (strcmp(message, expected) != 0) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%s>\n  but was  <%s>\n", name, expected,
                message);
    }
    ic_config_free(&config);
}

static void expect_ok(const char *name, const char *text)
{
    ic_config config;
    char message[IC_ERROR_LEN];
    ic_status status = load(&config, text, "config.ini", message, sizeof message);

    checks_run++;
    if (status != IC_OK) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  unexpected error <%s>\n", name, message);
    }
    ic_config_free(&config);
}

/** Renders the text report of @p text (caller frees the string). */
static char *render_text_of(const char *text)
{
    ic_config config;
    ic_summary summary;
    ic_buffer out;
    char message[IC_ERROR_LEN];

    ic_buffer_init(&out);
    if (load(&config, text, "config.ini", message, sizeof message) != IC_OK) {
        ic_buffer_free(&out);
        return NULL;
    }
    if (ic_summarize(&config, &summary) != IC_OK) {
        ic_config_free(&config);
        ic_buffer_free(&out);
        return NULL;
    }
    if (ic_render_summary_text(&config, &summary, &out) != IC_OK) {
        ic_summary_free(&summary);
        ic_config_free(&config);
        ic_buffer_free(&out);
        return NULL;
    }
    ic_summary_free(&summary);
    ic_config_free(&config);
    return out.data == NULL ? calloc(1, 1) : out.data;
}

/** Whether the text report of @p text contains @p needle. */
static bool report_contains(const char *text, const char *needle)
{
    char *report = render_text_of(text);
    bool found = report != NULL && strstr(report, needle) != NULL;

    free(report);
    return found;
}

/* -- decoding ------------------------------------------------------------- */

static void decode_checks(void)
{
    ic_chars chars;
    size_t bad_offset = 0;
    ic_text encoded;

    check("ascii decodes",
          ic_chars_decode((const unsigned char *)"abc", 3, &chars, NULL) == IC_OK
              && chars.length == 3 && chars.code_points[2] == 'c');
    ic_chars_free(&chars);

    check("two-byte sequence decodes",
          ic_chars_decode((const unsigned char *)"\xc3\xa9", 2, &chars, NULL) == IC_OK
              && chars.length == 1 && chars.code_points[0] == 0xE9);
    ic_chars_free(&chars);

    check("three-byte sequence decodes",
          ic_chars_decode((const unsigned char *)"\xec\x9d\xb4", 3, &chars, NULL) == IC_OK
              && chars.code_points[0] == 0xC774);
    ic_chars_free(&chars);

    check("four-byte sequence decodes",
          ic_chars_decode((const unsigned char *)"\xf0\x9f\x98\x80", 4, &chars, NULL)
                  == IC_OK
              && chars.code_points[0] == 0x1F600);
    ic_chars_free(&chars);

    check("a leading bom is dropped",
          ic_chars_decode((const unsigned char *)"\xef\xbb\xbf" "a", 4, &chars, NULL) == IC_OK
              && chars.length == 1 && chars.code_points[0] == 'a');
    ic_chars_free(&chars);

    check("only one bom is dropped",
          ic_chars_decode((const unsigned char *)"\xef\xbb\xbf\xef\xbb\xbf" "a", 7, &chars, NULL)
                  == IC_OK
              && chars.length == 2 && chars.code_points[0] == 0xFEFF);
    ic_chars_free(&chars);

    check("a lone continuation byte is invalid",
          ic_chars_decode((const unsigned char *)"\x80", 1, &chars, &bad_offset)
                  == IC_ERR_INVALID_UTF8
              && bad_offset == 0);

    check("a truncated sequence is invalid",
          ic_chars_decode((const unsigned char *)"\xec\x9d", 2, &chars, &bad_offset)
                  == IC_ERR_INVALID_UTF8
              && bad_offset == 0);

    check("an overlong sequence is invalid",
          ic_chars_decode((const unsigned char *)"\xc0\xaf", 2, &chars, &bad_offset)
              == IC_ERR_INVALID_UTF8);

    check("a surrogate is invalid",
          ic_chars_decode((const unsigned char *)"\xed\xa0\x80", 3, &chars, &bad_offset)
              == IC_ERR_INVALID_UTF8);

    check("a byte past the end is invalid",
          ic_chars_decode((const unsigned char *)"a\xff", 2, &chars, &bad_offset)
                  == IC_ERR_INVALID_UTF8
              && bad_offset == 1);

    check("encoding a code point", ic_chars_encode((const uint32_t[]){0x1F600}, 1, &encoded)
                                       == IC_OK
                                   && encoded.length == 4
                                   && memcmp(encoded.data, "\xf0\x9f\x98\x80", 4) == 0);
    ic_text_free(&encoded);

    check("encoding nothing", ic_chars_encode(NULL, 0, &encoded) == IC_OK
                                  && encoded.length == 0 && encoded.data == NULL);

    check("utf8 length of ascii", ic_utf8_length("abc", 3) == 3);
    check("utf8 length of korean", ic_utf8_length("\xec\x9d\xb4", 3) == 1);
    check("utf8 length of an emoji", ic_utf8_length("\xf0\x9f\x98\x80", 4) == 1);
    check("utf8 length of mixed text",
          ic_utf8_length("a\xec\x9d\xb4\xf0\x9f\x98\x80", 8) == 3);
    check("utf8 length of an empty string", ic_utf8_length("", 0) == 0);
}

/* -- buffers -------------------------------------------------------------- */

static void buffer_checks(void)
{
    ic_buffer buffer;

    ic_buffer_init(&buffer);
    check("a new buffer is empty", buffer.length == 0 && buffer.data == NULL);
    check("appending a string", ic_buffer_append_string(&buffer, "ab") == IC_OK
                                   && buffer.length == 2);
    check("the buffer stays NUL-terminated", strcmp(buffer.data, "ab") == 0);
    check("appending bytes with a NUL", ic_buffer_append(&buffer, "c\0d", 3) == IC_OK
                                           && buffer.length == 5);
    check("the length counts the NUL byte", buffer.data[3] == '\0');
    ic_buffer_free(&buffer);
    check("freeing zeroes the buffer", buffer.data == NULL && buffer.length == 0);

    ic_buffer_init(&buffer);
    check("appending a size", ic_buffer_append_size(&buffer, 1234) == IC_OK
                                  && strcmp(buffer.data, "1234") == 0);
    ic_buffer_free(&buffer);

    ic_buffer_init(&buffer);
    check("appending a code point", ic_buffer_append_code_point(&buffer, 0xC548) == IC_OK
                                       && buffer.length == 3);
    ic_buffer_free(&buffer);
}

static void quote_checks(void)
{
    ic_buffer buffer;

    ic_buffer_init(&buffer);
    check("quoting plain text", ic_buffer_append_json_string(&buffer, "abc", 3) == IC_OK
                                   && strcmp(buffer.data, "\"abc\"") == 0);
    ic_buffer_free(&buffer);

    ic_buffer_init(&buffer);
    check("quoting a quote and a backslash",
          ic_buffer_append_json_string(&buffer, "a\"b\\c", 5) == IC_OK
              && strcmp(buffer.data, "\"a\\\"b\\\\c\"") == 0);
    ic_buffer_free(&buffer);

    ic_buffer_init(&buffer);
    check("quoting control characters",
          ic_buffer_append_json_string(&buffer, "\n\r\t\b\f", 5) == IC_OK
              && strcmp(buffer.data, "\"\\n\\r\\t\\b\\f\"") == 0);
    ic_buffer_free(&buffer);

    ic_buffer_init(&buffer);
    check("quoting other control characters",
          ic_buffer_append_json_string(&buffer, "\x01\x1f", 2) == IC_OK
              && strcmp(buffer.data, "\"\\u0001\\u001f\"") == 0);
    ic_buffer_free(&buffer);

    ic_buffer_init(&buffer);
    check("quoting a NUL byte", ic_buffer_append_json_string(&buffer, "\0", 1) == IC_OK
                                   && strcmp(buffer.data, "\"\\u0000\"") == 0);
    ic_buffer_free(&buffer);

    ic_buffer_init(&buffer);
    check("del is not escaped",
          ic_buffer_append_json_string(&buffer, "\x7f", 1) == IC_OK
              && strcmp(buffer.data, "\"\x7f\"") == 0);
    ic_buffer_free(&buffer);

    ic_buffer_init(&buffer);
    check("korean text is kept readable",
          ic_buffer_append_json_string(&buffer, "\xec\x95\x88", 3) == IC_OK
              && strcmp(buffer.data, "\"\xec\x95\x88\"") == 0);
    ic_buffer_free(&buffer);
}

/* -- values --------------------------------------------------------------- */

static void value_checks(void)
{
    static const char *const integers[] = {"0", "-0", "+17", "-17", "42",
                                           "123456789012345678901234567890"};
    static const char *const not_integers[] = {"", "-", "+", "007", "00", "--1", "1-",
                                               "1e3", "1.5", "4 2", "0x10", "true"};
    static const char *const decimals[] = {"1.5", "-0.25", "+2.75", "1.00", "0.0", "-0.0"};
    static const char *const not_decimals[] = {".5", "1.", ".", "1e3", "1.5e3", "1.2.3",
                                               "01.5", "1.5 "};
    char name[128];
    size_t index;

    for (index = 0; index < sizeof integers / sizeof *integers; index++) {
        snprintf(name, sizeof name, "integer literal <%s>", integers[index]);
        check(name, ic_is_integer_literal(integers[index], strlen(integers[index])));
    }
    for (index = 0; index < sizeof not_integers / sizeof *not_integers; index++) {
        snprintf(name, sizeof name, "not an integer <%s>", not_integers[index]);
        check(name, !ic_is_integer_literal(not_integers[index],
                                           strlen(not_integers[index])));
    }
    for (index = 0; index < sizeof decimals / sizeof *decimals; index++) {
        snprintf(name, sizeof name, "decimal literal <%s>", decimals[index]);
        check(name, ic_is_decimal_literal(decimals[index], strlen(decimals[index])));
    }
    for (index = 0; index < sizeof not_decimals / sizeof *not_decimals; index++) {
        snprintf(name, sizeof name, "not a decimal <%s>", not_decimals[index]);
        check(name, !ic_is_decimal_literal(not_decimals[index],
                                           strlen(not_decimals[index])));
    }

    {
        ic_value value;

        check("inferring a boolean", ic_value_infer("true", 4, &value) == IC_OK
                                         && value.kind == IC_BOOLEAN);
        ic_value_free(&value);
        check("inferring false", ic_value_infer("false", 5, &value) == IC_OK
                                     && value.kind == IC_BOOLEAN);
        ic_value_free(&value);
        check("upper case is a string", ic_value_infer("True", 4, &value) == IC_OK
                                            && value.kind == IC_STRING);
        ic_value_free(&value);
        check("an integer keeps its text", ic_value_infer("+7", 2, &value) == IC_OK
                                               && value.kind == IC_INTEGER
                                               && value.text.length == 2
                                               && memcmp(value.text.data, "+7", 2) == 0);
        ic_value_free(&value);
        check("a decimal keeps its text", ic_value_infer("1.500", 5, &value) == IC_OK
                                              && value.kind == IC_DECIMAL
                                              && memcmp(value.text.data, "1.500", 5) == 0);
        ic_value_free(&value);
        check("8kb is a string", ic_value_infer("8kb", 3, &value) == IC_OK
                                     && value.kind == IC_STRING);
        ic_value_free(&value);
        check("an empty value is a string", ic_value_infer("", 0, &value) == IC_OK
                                                && value.kind == IC_STRING
                                                && value.text.length == 0);
        ic_value_free(&value);
        check("a quoted number is a string", ic_value_string("42", 2, &value) == IC_OK
                                                 && value.kind == IC_STRING);
        ic_value_free(&value);
        check("kind names are in report order", strcmp(ic_kind_name(IC_INTEGER), "integer") == 0
                                                    && strcmp(ic_kind_name(IC_DECIMAL),
                                                              "decimal") == 0
                                                    && strcmp(ic_kind_name(IC_BOOLEAN),
                                                              "boolean") == 0
                                                    && strcmp(ic_kind_name(IC_STRING),
                                                              "string") == 0);
    }
}

/* -- the line grammar ----------------------------------------------------- */

static void pair_checks(void)
{
    expect_view("a global pair", "name = demo", "|name|string|demo");
    expect_view("blanks around a pair", "\t name \t = \t demo \t ", "|name|string|demo");
    expect_view("an empty value", "name =", "|name|string|");
    expect_view("blanks only as a value", "name =   ", "|name|string|");
    expect_view("a quoted space", "name = \" \"", "|name|string| ");
    expect_view("types in one file", "a = 1\nb = 2.5\nc = true\nd = text",
                "|a|integer|1\n|b|decimal|2.5\n|c|boolean|true\n|d|string|text");
    expect_view("an equals inside a value", "query = a=b", "|query|string|a=b");
    expect_view("a hash inside a value", "note = #1 rule", "|note|string|#1 rule");
    expect_view("a semicolon inside a value", "note = a;b", "|note|string|a;b");
    expect_view("a korean key and value", "\xec\x9d\xb4\xeb\xa6\x84 = \xec\x95\x88\xec\x84"
                                          "\xb1\xed\x98\xb8",
                "|\xec\x9d\xb4\xeb\xa6\x84|string|\xec\x95\x88\xec\x84\xb1\xed\x98\xb8");
    expect_view("symbols in a key", "a-b_c$1 = 5", "|a-b_c$1|integer|5");
    expect_view("an internal tab in a bare value", "a = x\ty", "|a|string|x\ty");
    expect_view("comments are ignored", "# a = 1\n; a = 1\n   # a = 1\n\t; b = 2", "");
    expect_view("blank lines are ignored", "\n   \n\t\n", "");
    expect_view("comment content is not parsed", "# [unclosed = \"comment", "");
    expect_view("a quote inside a bare value is text", "a = x\"y", "|a|string|x\"y");
}

static void section_checks(void)
{
    expect_view("a header switches section", "a = 1\n[server]\nb = 2",
                "|a|integer|1\nserver|b|integer|2");
    expect_view("an indented header", "  [server]\n  port = 80", "server|port|integer|80");
    expect_view("a header name is trimmed", "[  server  ]\nx = 1", "server|x|integer|1");
    expect_view("a header name with spaces", "[my server]\nx = 1", "my server|x|integer|1");
    expect_view("a header name with dots", "[db.local]\nhost = x", "db.local|host|string|x");
    expect_view("a header name in korean", "[\xec\x84\xa4\xec\xa0\x95]\nx = 1",
                "\xec\x84\xa4\xec\xa0\x95|x|integer|1");
    expect_view("an empty section holds nothing", "[empty]\n[next]\nk = 1",
                "next|k|integer|1");
    expect_view("a section keeps its key order", "[s]\nb = 1\na = 2", "s|b|integer|1\ns|a|integer|2");
    expect_view("a header after keys returns to the global section", "[s]\nk = 1\n[next]\nm = 2",
                "s|k|integer|1\nnext|m|integer|2");
}

static void error_checks(void)
{
    expect_error("a line without an equals", "justtext",
                 "config.ini: line 1, column 1: a key/value line needs an '='.");
    expect_error("a line without an equals when indented", "  justtext",
                 "config.ini: line 1, column 3: a key/value line needs an '='.");
    expect_error("a missing key", " = 1",
                 "config.ini: line 1, column 2: missing key before '='.");
    expect_error("a space inside a key", "a b = 1",
                 "config.ini: line 1, column 2: whitespace is not allowed inside a key.");
    expect_error("a closing bracket in a key", "a] = 1",
                 "config.ini: line 1, column 2: a key must not contain ']'.");
    expect_error("an opening bracket in a key", "a[ = 1",
                 "config.ini: line 1, column 2: a key must not contain '['.");
    expect_error("a dot in a key", "a.b = 1",
                 "config.ini: line 1, column 2: a key must not contain '.'.");
    expect_error("a control character in a key", "a\x01" "b = 1",
                 "config.ini: line 1, column 2: invalid control character U+0001 in a key.");
    expect_error("a duplicate key in a section", "[s]\nport = 1\nport = 2",
                 "config.ini: line 3, column 1: duplicate key \"port\" in section \"s\".");
    expect_error("a duplicate key in the global section", "port = 1\nport = 2",
                 "config.ini: line 2, column 1: duplicate key \"port\" in the global section.");
    expect_error("a duplicate key when indented", "  port = 1\n  port = 2",
                 "config.ini: line 2, column 3: duplicate key \"port\" in the global section.");
    expect_error("a missing closing bracket", "[server\nx = 1",
                 "config.ini: line 1, column 1: section header is missing its closing ']'.");
    expect_error("an empty section name", "[]",
                 "config.ini: line 1, column 1: section header has an empty name.");
    expect_error("a section name of blanks", "[   ]",
                 "config.ini: line 1, column 1: section header has an empty name.");
    expect_error("text after a header", "[server] extra",
                 "config.ini: line 1, column 10: unexpected text after a section header.");
    expect_error("a comment after a header is text", "[server] # main",
                 "config.ini: line 1, column 10: unexpected text after a section header.");
    expect_error("a duplicate section", "[server]\na = 1\n[server]",
                 "config.ini: line 3, column 1: section \"server\" is already defined.");
    expect_error("a control character in a section name", "[ser\x01ver]",
                 "config.ini: line 1, column 5: invalid control character U+0001 in a section "
                 "name.");
    expect_error("the second bracket closes the header", "[a]b]",
                 "config.ini: line 1, column 4: unexpected text after a section header.");
    expect_error("lines are counted across crlf", "a = 1\r\n[b\r\nx = 2",
                 "config.ini: line 2, column 1: section header is missing its closing ']'.");
    expect_error("columns are counted in code points",
                 "\xec\x9d\xb4\xeb\xa6\x84 = 1\n  \xec\x9d\xb4 = 2\n  \xec\x9d\xb4 = 3",
                 "config.ini: line 3, column 3: duplicate key \"\xec\x9d\xb4\" in the global "
                 "section.");
    expect_error("an error on line two", "a = 1\nb c = 2",
                 "config.ini: line 2, column 2: whitespace is not allowed inside a key.");
    expect_error("an unterminated string", "a = \"x",
                 "config.ini: line 1, column 5: unterminated string.");
    expect_error("an unterminated single quoted string", "a = 'x",
                 "config.ini: line 1, column 5: unterminated string.");
    expect_error("text after a closing quote", "a = \"x\" y",
                 "config.ini: line 1, column 9: unexpected text after a closing quote.");
    expect_error("an unknown escape", "a = \"x\\qy\"",
                 "config.ini: line 1, column 7: unknown escape '\\q'.");
    expect_error("an escape at the end of a line", "a = \"x\\",
                 "config.ini: line 1, column 7: unterminated string.");
    expect_error("a short unicode escape", "a = \"\\u12\"",
                 "config.ini: line 1, column 6: an escape needs four hexadecimal digits: "
                 "'\\uXXXX'.");
    expect_error("a non-hex digit in a unicode escape", "a = \"\\u12g4\"",
                 "config.ini: line 1, column 6: an escape needs four hexadecimal digits: "
                 "'\\uXXXX'.");
    expect_error("a high surrogate alone", "a = \"\\ud83d\"",
                 "config.ini: line 1, column 6: a high surrogate escape must be followed by a "
                 "low surrogate escape.");
    expect_error("a high surrogate then a plain escape", "a = \"\\ud83d\\u0041\"",
                 "config.ini: line 1, column 6: a high surrogate escape must be followed by a "
                 "low surrogate escape.");
    expect_error("a lone low surrogate", "a = \"\\ude00\"",
                 "config.ini: line 1, column 6: a low surrogate escape must follow a high "
                 "surrogate escape.");
    expect_error("a tab inside a quoted string", "a = \"x\ty\"",
                 "config.ini: line 1, column 7: invalid control character U+0009 inside a "
                 "string.");
    expect_error("a control character in a single quoted string", "a = 'x\x01y'",
                 "config.ini: line 1, column 7: invalid control character U+0001 inside a "
                 "string.");
    expect_error("a control character in a bare value", "a = x\x01y",
                 "config.ini: line 1, column 6: invalid control character U+0001 inside a "
                 "value.");
    expect_ok("the same key in two sections", "[a]\nk = 1\n[b]\nk = 2");
}

static void quoted_value_checks(void)
{
    expect_view("double quoted text", "a = \"hello world\"", "|a|string|hello world");
    expect_view("a quoted number stays a string", "a = \"123\"", "|a|string|123");
    expect_view("simple escapes", "a = \"x\\n\\ty\\\\z\\\"q\\0\"",
                "|a|string|x\n\ty\\z\"q\0");
    expect_view("a unicode escape", "a = \"\\uc548\"", "|a|string|\xec\x95\x88");
    expect_view("a surrogate pair escape", "a = \"\\ud83d\\ude00\"",
                "|a|string|\xf0\x9f\x98\x80");
    expect_view("single quoted text is literal", "a = 'C:\\Temp\\new'",
                "|a|string|C:\\Temp\\new");
    expect_view("single quotes may hold a double quote", "a = 'say \"hi\"'",
                "|a|string|say \"hi\"");
    expect_view("double quotes may hold an apostrophe", "a = \"it's\"", "|a|string|it's");
    expect_view("blanks after a closing quote", "a = \"x\"   ", "|a|string|x");
    expect_view("a value that is only blanks in quotes", "a = \"  \"", "|a|string|  ");
}

/* -- merging -------------------------------------------------------------- */

static void merge_checks(void)
{
    ic_config config;
    char message[IC_ERROR_LEN];
    ic_chars first;
    ic_chars second;

    ic_config_init(&config);
    ic_chars_decode((const unsigned char *)"a = 1\n[s]\nb = 2", 15, &first, NULL);
    ic_config_read(&config, "first.ini", &first, message, sizeof message);
    ic_chars_decode((const unsigned char *)"[s]\nb = 9\nc = 3", 14, &second, NULL);
    ic_config_read(&config, "second.ini", &second, message, sizeof message);
    ic_chars_free(&first);
    ic_chars_free(&second);

    check_size("two sources", 2, config.source_count);
    check_string("the first source name", "first.ini", config.sources[0]);
    check_string("the second source name", "second.ini", config.sources[1]);
    check_size("the override count", 1, config.overrides);
    check_size("the key count", 3, ic_config_key_count(&config));
    {
        ic_section *section = ic_config_section(&config, "s", 1);
        check("the section survives", section != NULL && section->count == 2);
        check("the overridden value is the later one",
              section != NULL && section->keys[0].value.kind == IC_INTEGER
                  && memcmp(section->keys[0].value.text.data, "9", 1) == 0);
    }
    {
        ic_section *global = ic_config_section(&config, "", 0);
        check("the global section exists", global != NULL && global->count == 1);
    }
    ic_config_free(&config);

    expect_view("a later layer can add global keys", "[a]\nx = 1", "a|x|integer|1");
    expect_ok("an empty file", "");
    expect_ok("a file of comments only", "# nothing\n; nothing\n");
}

/* -- queries -------------------------------------------------------------- */

static void query_checks(void)
{
    ic_config config;
    char message[IC_ERROR_LEN];
    const ic_value *value = NULL;
    static const char *const sample =
        "name = demo\n[server]\nport = 8080\nhost = 0.0.0.0\n[db.local]\nhost = localhost\n"
        "[db]\nhost = shadowed\n";

    if (load(&config, sample, "config.ini", message, sizeof message) != IC_OK) {
        check("the query fixture parses", false);
        return;
    }

    check("a valid bare query", ic_query_check("name", message, sizeof message) == IC_OK);
    check("a valid section query",
          ic_query_check("server.port", message, sizeof message) == IC_OK);
    check("a valid leading dot query",
          ic_query_check(".name", message, sizeof message) == IC_OK);

    check("an empty query is a syntax error",
          ic_query_check("", message, sizeof message) == IC_ERR_QUERY_SYNTAX
              && strcmp(message, "invalid query '': a query must not be empty.") == 0);
    check("a trailing dot is a syntax error",
          ic_query_check("server.", message, sizeof message) == IC_ERR_QUERY_SYNTAX
              && strcmp(message, "invalid query 'server.': a key name is missing after the "
                                 "last '.'.") == 0);
    check("a double dot is a syntax error",
          ic_query_check("a..b", message, sizeof message) == IC_ERR_QUERY_SYNTAX
              && strcmp(message, "invalid query 'a..b': a section or key name is missing "
                                 "between two dots.") == 0);

    check("a global value", ic_query_resolve(&config, "name", &value, message, sizeof message)
                                == IC_OK
                            && memcmp(value->text.data, "demo", 4) == 0);
    check("a global value with a leading dot",
          ic_query_resolve(&config, ".name", &value, message, sizeof message) == IC_OK
              && memcmp(value->text.data, "demo", 4) == 0);
    check("a section value",
          ic_query_resolve(&config, "server.port", &value, message, sizeof message) == IC_OK
              && value->kind == IC_INTEGER && memcmp(value->text.data, "8080", 4) == 0);
    check("the longest section prefix wins",
          ic_query_resolve(&config, "db.local.host", &value, message, sizeof message) == IC_OK
              && memcmp(value->text.data, "localhost", 9) == 0);
    check("a short section prefix is used when it is the better match",
          ic_query_resolve(&config, "db.host", &value, message, sizeof message) == IC_OK
              && memcmp(value->text.data, "shadowed", 8) == 0);

    check("a missing key",
          ic_query_resolve(&config, "server.nope", &value, message, sizeof message)
                  == IC_ERR_QUERY_LOOKUP
              && strcmp(message, "query 'server.nope': section \"server\" has no key "
                                 "\"nope\".") == 0);
    check("a missing global key",
          ic_query_resolve(&config, "nope", &value, message, sizeof message)
                  == IC_ERR_QUERY_LOOKUP
              && strcmp(message, "query 'nope': the global section has no key \"nope\".")
                  == 0);
    check("a missing section",
          ic_query_resolve(&config, "nope.key", &value, message, sizeof message)
                  == IC_ERR_QUERY_LOOKUP
              && strcmp(message, "query 'nope.key': no section named \"nope\".") == 0);
    check("a missing nested section",
          ic_query_resolve(&config, "nope.key.more", &value, message, sizeof message)
                  == IC_ERR_QUERY_LOOKUP
              && strcmp(message, "query 'nope.key.more': no section named \"nope\".") == 0);
    ic_config_free(&config);

    if (load(&config, "[server]\nport = 1\n", "config.ini", message, sizeof message)
        == IC_OK) {
        check("no global keys",
              ic_query_resolve(&config, ".name", &value, message, sizeof message)
                      == IC_ERR_QUERY_LOOKUP
                  && strcmp(message, "query '.name': there are no global keys.") == 0);
        ic_config_free(&config);
    }
    if (load(&config, "", "config.ini", message, sizeof message) == IC_OK) {
        check("an empty configuration",
              ic_query_resolve(&config, "name", &value, message, sizeof message)
                      == IC_ERR_QUERY_LOOKUP
                  && strcmp(message, "query 'name': there are no global keys.") == 0);
        ic_config_free(&config);
    }
}

/* -- summary -------------------------------------------------------------- */

static void summary_checks(void)
{
    static const char *const sample = "name = demo\nversion = 1.4\n[server]\nhost = 0.0.0.0\n"
                                      "port = 8080\ndebug = true\n[db]\nhost = localhost\n";
    ic_config config;
    ic_summary summary;
    char message[IC_ERROR_LEN];

    if (load(&config, sample, "config.ini", message, sizeof message) != IC_OK
        || ic_summarize(&config, &summary) != IC_OK) {
        check("the summary fixture parses", false);
        ic_config_free(&config);
        return;
    }

    check_size("the section count", 2, summary.section_count);
    check_size("the key count", 6, summary.key_count);
    check_size("the global key count", 2, summary.global_key_count);
    check_size("the section key count", 4, summary.section_key_count);
    check_size("integers", 1, summary.type_counts[IC_INTEGER]);
    check_size("decimals", 1, summary.type_counts[IC_DECIMAL]);
    check_size("booleans", 1, summary.type_counts[IC_BOOLEAN]);
    check_size("strings", 3, summary.type_counts[IC_STRING]);
    check_size("overrides", 0, summary.overrides);
    check("the longest key", summary.has_key && summary.longest_key_length == 12
                                 && memcmp(summary.longest_key.data, "server.debug", 12) == 0);
    check("the longest value", summary.has_value && summary.longest_value_length == 9
                                   && memcmp(summary.longest_value.data, "localhost", 9) == 0);
    check_size("the section entry count", 3, summary.section_entries);
    check("the first section entry is global",
          summary.sections[0].is_global && summary.sections[0].keys == 2);
    check("the second section entry", !summary.sections[1].is_global
                                          && summary.sections[1].keys == 3
                                          && summary.sections[1].name_length == 6
                                          && memcmp(summary.sections[1].name, "server", 6) == 0);
    check("the third section entry", summary.sections[2].keys == 1);
    ic_summary_free(&summary);
    ic_config_free(&config);

    if (load(&config, "[aa]\nb = 1\n[ab]\na = 2\n", "config.ini", message, sizeof message)
            == IC_OK
        && ic_summarize(&config, &summary) == IC_OK) {
        check("the first key wins a tie", summary.has_key
                                              && memcmp(summary.longest_key.data, "aa.b", 4) == 0);
        ic_summary_free(&summary);
    }
    ic_config_free(&config);

    if (load(&config, "[\xec\x84\xa4\xec\xa0\x95]\n\xec\x9d\xb4\xeb\xa6\x84 = 1\n",
             "config.ini", message, sizeof message) == IC_OK
        && ic_summarize(&config, &summary) == IC_OK) {
        check("lengths count code points", summary.longest_key_length == 5);
        ic_summary_free(&summary);
    }
    ic_config_free(&config);

    if (load(&config, "[s]\n\xf0\x9f\x98\x80 = 1\n", "config.ini", message,
             sizeof message) == IC_OK
        && ic_summarize(&config, &summary) == IC_OK) {
        check("an emoji counts once", summary.longest_key_length == 3);
        ic_summary_free(&summary);
    }
    ic_config_free(&config);

    if (load(&config, "a = short\nb = muchlonger\n", "config.ini", message, sizeof message)
            == IC_OK
        && ic_summarize(&config, &summary) == IC_OK) {
        check("the longest value", summary.longest_value_length == 10);
        ic_summary_free(&summary);
    }
    ic_config_free(&config);

    if (load(&config, "a =\n", "config.ini", message, sizeof message) == IC_OK
        && ic_summarize(&config, &summary) == IC_OK) {
        check("an empty value is measured as zero",
              summary.has_value && summary.longest_value_length == 0);
        ic_summary_free(&summary);
    }
    ic_config_free(&config);

    if (load(&config, "", "config.ini", message, sizeof message) == IC_OK
        && ic_summarize(&config, &summary) == IC_OK) {
        check("an empty configuration has no keys",
              summary.key_count == 0 && !summary.has_key && !summary.has_value
                  && summary.section_entries == 0);
        ic_summary_free(&summary);
    }
    ic_config_free(&config);
}

/* -- reports -------------------------------------------------------------- */

static void report_checks(void)
{
    static const char *const small = "name = demo\n[server]\nport = 8080\ndebug = true\n";
    static const char *const expected =
        "source           config.ini\n"
        "sections         1\n"
        "keys             3\n"
        "  global         1\n"
        "  section        2\n"
        "integers         1\n"
        "decimals         0\n"
        "booleans         1\n"
        "strings          1\n"
        "overrides        0\n"
        "longestKey       12  \"server.debug\"\n"
        "longestValue     4  \"demo\"\n"
        "section          (global) 1 key\n"
        "section          [server] 2 keys\n";
    char *report = render_text_of(small);

    check("the exact text report", report != NULL && strcmp(report, expected) == 0);
    if (report != NULL && strcmp(report, expected) != 0) {
        fprintf(stderr, "  but was:\n%s\n", report);
    }
    free(report);

    check("an empty configuration has dashes",
          report_contains("", "longestKey       -\n")
              && report_contains("", "longestValue     -\n"));
    check("an empty configuration has no section line",
          !report_contains("", "section          "));
    check("singular and plural",
          report_contains("[a]\nx = 1\n[b]\ny = 2\nz = 3", "section          [a] 1 key\n")
              && report_contains("[a]\nx = 1\n[b]\ny = 2\nz = 3",
                                 "section          [b] 2 keys\n"));
    check("korean text is not escaped",
          report_contains("a = \"\xec\x95\x88\xeb\x85\x95\"",
                          "longestValue     2  \"\xec\x95\x88\xeb\x85\x95\"\n"));
    check("a quote in a value is escaped",
          report_contains("a = 'say \"hi\"'", "longestValue     8  \"say \\\"hi\\\"\"\n"));
    check("overrides are shown", report_contains("a = 1", "overrides        0\n"));

    {
        ic_config config;
        ic_summary summary;
        ic_buffer out;
        char message[IC_ERROR_LEN];

        ic_buffer_init(&out);
        if (load(&config, small, "config.ini", message, sizeof message) == IC_OK) {
            if (ic_summarize(&config, &summary) == IC_OK) {
                if (ic_render_summary_json(&config, &summary, &out) == IC_OK) {
                    check_string("the exact json report",
                                 "{\n"
                                 "  \"sources\": [\"config.ini\"],\n"
                                 "  \"sectionCount\": 1,\n"
                                 "  \"keyCount\": 3,\n"
                                 "  \"globalKeyCount\": 1,\n"
                                 "  \"sectionKeyCount\": 2,\n"
                                 "  \"typeCounts\": {\"integer\": 1, \"decimal\": 0, "
                                 "\"boolean\": 1, \"string\": 1},\n"
                                 "  \"overrides\": 0,\n"
                                 "  \"longestKey\": {\"path\": \"server.debug\", \"length\": "
                                 "12},\n"
                                 "  \"longestValue\": {\"text\": \"demo\", \"length\": 4},\n"
                                 "  \"sections\": [\n"
                                 "    {\"name\": null, \"keys\": 1},\n"
                                 "    {\"name\": \"server\", \"keys\": 2}\n"
                                 "  ]\n"
                                 "}\n",
                                 out.data);
                } else {
                    check("the exact json report", false);
                }
                ic_summary_free(&summary);
            }
            ic_config_free(&config);
        }
        ic_buffer_free(&out);
    }

    {
        ic_config config;
        ic_summary summary;
        ic_buffer out;
        char message[IC_ERROR_LEN];

        ic_buffer_init(&out);
        if (load(&config, "", "config.ini", message, sizeof message) == IC_OK
            && ic_summarize(&config, &summary) == IC_OK
            && ic_render_summary_json(&config, &summary, &out) == IC_OK) {
            check("an empty configuration in json",
                  strstr(out.data, "\"longestKey\": null,") != NULL
                      && strstr(out.data, "\"longestValue\": null,") != NULL
                      && strstr(out.data, "\"sections\": []\n") != NULL);
            ic_summary_free(&summary);
        }
        ic_config_free(&config);
        ic_buffer_free(&out);
    }

    {
        ic_value value;
        ic_buffer out;

        ic_buffer_init(&out);
        value.kind = IC_STRING;
        value.text.data = "hello";
        value.text.length = 5;
        check("a plain string value",
              ic_render_value(&value, false, &out) == IC_OK
                  && strcmp(out.data, "hello\n") == 0);
        ic_buffer_free(&out);

        ic_buffer_init(&out);
        check("a string value as json",
              ic_render_value(&value, true, &out) == IC_OK
                  && strcmp(out.data, "\"hello\"\n") == 0);
        ic_buffer_free(&out);

        value.kind = IC_INTEGER;
        value.text.data = "1.500";
        value.text.length = 5;
        ic_buffer_init(&out);
        check("a number keeps its literal",
              ic_render_value(&value, true, &out) == IC_OK
                  && strcmp(out.data, "1.500\n") == 0);
        ic_buffer_free(&out);

        value.kind = IC_BOOLEAN;
        value.text.data = "false";
        value.text.length = 5;
        ic_buffer_init(&out);
        check("a boolean value",
              ic_render_value(&value, false, &out) == IC_OK
                  && strcmp(out.data, "false\n") == 0);
        ic_buffer_free(&out);
    }
}

int main(void)
{
    decode_checks();
    buffer_checks();
    quote_checks();
    value_checks();
    pair_checks();
    section_checks();
    error_checks();
    quoted_value_checks();
    summary_checks();
    merge_checks();
    query_checks();
    report_checks();

    if (checks_failed == 0) {
        printf("%d checks passed.\n", checks_run);
        return 0;
    }
    printf("%d passed, %d failed.\n", checks_run - checks_failed, checks_failed);
    return 1;
}
