/*
 * Day 3 — the test suite: parsing, numbers, profiling, reports, delimiters.
 *
 * A zero-dependency harness: every check is an expression, failures go to
 * stderr with the expected and the actual value, and the process exits with
 * status 1 when anything failed. Build and run with `make test`.
 */
#include "csvagg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t passed;
static size_t failed;
static char detail[512];

/* ------------------------------------------------------------------------- */
/* Harness                                                                   */
/* ------------------------------------------------------------------------- */

static void check(const char *name, bool ok);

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

static bool decode(const char *text, ca_text *out)
{
    size_t bad_offset = 0;
    if (ca_text_decode((const unsigned char *)text, strlen(text), out, &bad_offset) != CA_OK) {
        snprintf(detail, sizeof detail, "input is not valid UTF-8 at offset %zu", bad_offset);
        return false;
    }
    return true;
}

static bool parse_ok(const char *text, uint32_t delimiter, ca_table *table)
{
    ca_text decoded;
    ca_status status;
    char message[CA_ERROR_LEN] = {0};

    if (!decode(text, &decoded)) {
        return false;
    }
    status = ca_csv_parse(&decoded, delimiter, table, message, sizeof message);
    ca_text_free(&decoded);
    if (status != CA_OK) {
        snprintf(detail, sizeof detail, "parse failed: %s", message);
        return false;
    }
    return true;
}

static bool parse_fails(const char *text, uint32_t delimiter, const char *expected)
{
    ca_text decoded;
    ca_table table;
    ca_status status;
    char message[CA_ERROR_LEN] = {0};

    if (!decode(text, &decoded)) {
        return false;
    }
    status = ca_csv_parse(&decoded, delimiter, &table, message, sizeof message);
    ca_text_free(&decoded);
    if (status == CA_OK) {
        ca_table_free(&table);
        snprintf(detail, sizeof detail, "expected the error <%s>", expected);
        return false;
    }
    ca_table_free(&table);
    if (strcmp(message, expected) != 0) {
        snprintf(detail, sizeof detail, "expected <%s> but was <%s>", expected, message);
        return false;
    }
    return true;
}

static bool table_shape(const char *text, uint32_t delimiter, size_t rows, size_t width)
{
    ca_table table;
    bool ok;

    if (!parse_ok(text, delimiter, &table)) {
        return false;
    }
    ok = table.rows == rows && table.width == width;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected %zu rows x %zu columns, got %zu x %zu", rows,
                 width, table.rows, table.width);
    }
    ca_table_free(&table);
    return ok;
}

static bool header_is(const char *text, uint32_t delimiter, size_t index, const char *expected)
{
    ca_table table;
    bool ok;

    if (!parse_ok(text, delimiter, &table)) {
        return false;
    }
    if (index >= table.width) {
        snprintf(detail, sizeof detail, "there is no column %zu", index);
        ca_table_free(&table);
        return false;
    }
    ok = strcmp(table.header[index], expected) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "header %zu: expected <%s> but was <%s>", index, expected,
                 table.header[index]);
    }
    ca_table_free(&table);
    return ok;
}

static bool row_is(const char *text, uint32_t delimiter, size_t row, const char *const *cells,
                   size_t width)
{
    ca_table table;
    size_t column;
    bool ok = true;

    if (!parse_ok(text, delimiter, &table)) {
        return false;
    }
    if (row >= table.rows) {
        snprintf(detail, sizeof detail, "there is no row %zu", row);
        ca_table_free(&table);
        return false;
    }
    if (table.width != width) {
        snprintf(detail, sizeof detail, "expected width %zu but was %zu", width, table.width);
        ca_table_free(&table);
        return false;
    }
    for (column = 0; column < width && ok; column++) {
        const char *actual = table.cells[row * width + column];
        if (strcmp(actual, cells[column]) != 0) {
            snprintf(detail, sizeof detail, "cell [%zu][%zu]: expected <%s> but was <%s>", row,
                     column, cells[column], actual);
            ok = false;
        }
    }
    ca_table_free(&table);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Profiling helpers                                                         */
/* ------------------------------------------------------------------------- */

typedef struct {
    ca_kind kind;
    size_t count;
    size_t empty;
    size_t distinct;
    bool has_numbers;
    int64_t minimum;
    int64_t maximum;
    int64_t total;
    int64_t mean_hundredths;
} column_expectation;

#define INTEGER_COLUMN(count_, empty_, distinct_, min_, max_, total_, mean_)                       \
    ((column_expectation){CA_KIND_INTEGER, count_, empty_, distinct_, true, min_, max_, total_,     \
                          mean_})

#define DECIMAL_COLUMN(count_, empty_, distinct_, min_, max_, total_, mean_)                       \
    ((column_expectation){CA_KIND_DECIMAL, count_, empty_, distinct_, true, min_, max_, total_,     \
                          mean_})

#define TEXT_COLUMN(count_, empty_, distinct_)                                                     \
    ((column_expectation){CA_KIND_TEXT, count_, empty_, distinct_, false, 0, 0, 0, 0})

#define EMPTY_COLUMN(empty_)                                                                       \
    ((column_expectation){CA_KIND_EMPTY, 0, empty_, 0, false, 0, 0, 0, 0})

/* A parsed document plus its profile. The profile borrows the column names
 * from the table, so the two have to live and die together. */
typedef struct {
    ca_table table;
    ca_profile profile;
} sample;

static void sample_init(sample *out)
{
    out->table.header = NULL;
    out->table.width = 0;
    out->table.cells = NULL;
    out->table.rows = 0;
    out->profile.columns = NULL;
    out->profile.width = 0;
    out->profile.rows = 0;
    out->profile.source = NULL;
}

static void sample_free(sample *out)
{
    ca_profile_free(&out->profile);
    ca_table_free(&out->table);
}

static bool sample_of(const char *text, uint32_t delimiter, bool include_stats, sample *out)
{
    ca_text decoded;
    ca_status status;
    char message[CA_ERROR_LEN] = {0};

    sample_init(out);
    if (!decode(text, &decoded)) {
        return false;
    }
    status = ca_csv_parse(&decoded, delimiter, &out->table, message, sizeof message);
    ca_text_free(&decoded);
    if (status != CA_OK) {
        snprintf(detail, sizeof detail, "parse failed: %s", message);
        return false;
    }
    status = ca_profile_table(&out->table, "<stdin>", delimiter, include_stats, &out->profile,
                              message, sizeof message);
    if (status != CA_OK) {
        ca_table_free(&out->table);
        snprintf(detail, sizeof detail, "profiling failed: %s", message);
        return false;
    }
    return true;
}

static bool column_is(const char *text, uint32_t delimiter, bool include_stats, size_t index,
                      column_expectation expected)
{
    sample data;
    const ca_column *column;
    bool ok = true;

    if (!sample_of(text, delimiter, include_stats, &data)) {
        return false;
    }
    if (index >= data.profile.width) {
        snprintf(detail, sizeof detail, "there is no column %zu", index);
        sample_free(&data);
        return false;
    }
    column = &data.profile.columns[index];
    if (column->kind != expected.kind) {
        snprintf(detail, sizeof detail, "kind: expected %s but was %s",
                 ca_kind_name(expected.kind), ca_kind_name(column->kind));
        ok = false;
    } else if (column->count != expected.count) {
        snprintf(detail, sizeof detail, "count: expected %zu but was %zu", expected.count,
                 column->count);
        ok = false;
    } else if (column->empty != expected.empty) {
        snprintf(detail, sizeof detail, "empty: expected %zu but was %zu", expected.empty,
                 column->empty);
        ok = false;
    } else if (column->distinct != expected.distinct) {
        snprintf(detail, sizeof detail, "distinct: expected %zu but was %zu", expected.distinct,
                 column->distinct);
        ok = false;
    } else if (column->has_numbers != expected.has_numbers) {
        snprintf(detail, sizeof detail, "has_numbers: expected %d but was %d",
                 (int)expected.has_numbers, (int)column->has_numbers);
        ok = false;
    } else if (expected.has_numbers) {
        if (column->minimum != expected.minimum || column->maximum != expected.maximum ||
            column->total != expected.total || column->mean_hundredths != expected.mean_hundredths) {
            snprintf(detail, sizeof detail,
                     "aggregates: expected min %lld max %lld sum %lld mean %lld but was "
                     "min %lld max %lld sum %lld mean %lld",
                     (long long)expected.minimum, (long long)expected.maximum,
                     (long long)expected.total, (long long)expected.mean_hundredths,
                     (long long)column->minimum, (long long)column->maximum,
                     (long long)column->total, (long long)column->mean_hundredths);
            ok = false;
        }
    }
    sample_free(&data);
    return ok;
}

static bool profile_fails(const char *text, uint32_t delimiter, const char *expected)
{
    ca_text decoded;
    ca_table table;
    ca_profile profile;
    ca_status status;
    char message[CA_ERROR_LEN] = {0};

    if (!decode(text, &decoded)) {
        return false;
    }
    if (ca_csv_parse(&decoded, delimiter, &table, message, sizeof message) != CA_OK) {
        ca_text_free(&decoded);
        snprintf(detail, sizeof detail, "parse failed: %s", message);
        return false;
    }
    ca_text_free(&decoded);
    status = ca_profile_table(&table, "<stdin>", delimiter, true, &profile, message,
                              sizeof message);
    ca_table_free(&table);
    if (status != CA_ERR_RANGE) {
        ca_profile_free(&profile);
        snprintf(detail, sizeof detail, "expected a range error");
        return false;
    }
    if (strcmp(message, expected) != 0) {
        snprintf(detail, sizeof detail, "expected <%s> but was <%s>", expected, message);
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------------- */
/* Report helpers                                                            */
/* ------------------------------------------------------------------------- */

static bool render(const char *text, uint32_t delimiter, bool include_stats, bool as_json,
                   ca_buffer *out)
{
    sample data;
    ca_status status;

    ca_buffer_init(out);
    if (!sample_of(text, delimiter, include_stats, &data)) {
        ca_buffer_free(out);
        return false;
    }
    status = as_json ? ca_render_json(&data.profile, out) : ca_render_text(&data.profile, out);
    sample_free(&data);
    if (status != CA_OK) {
        ca_buffer_free(out);
        snprintf(detail, sizeof detail, "rendering failed");
        return false;
    }
    return true;
}

static bool text_report_is(const char *text, uint32_t delimiter, bool include_stats,
                           const char *expected)
{
    ca_buffer out;
    bool ok;

    if (!render(text, delimiter, include_stats, false, &out)) {
        return false;
    }
    ok = strcmp(out.data, expected) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected:\n%s\nbut was:\n%s", expected, out.data);
    }
    ca_buffer_free(&out);
    return ok;
}

static bool json_report_is(const char *text, uint32_t delimiter, bool include_stats,
                           const char *expected)
{
    ca_buffer out;
    bool ok;

    if (!render(text, delimiter, include_stats, true, &out)) {
        return false;
    }
    ok = strcmp(out.data, expected) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected:\n%s\nbut was:\n%s", expected, out.data);
    }
    ca_buffer_free(&out);
    return ok;
}

static bool report_contains(const char *text, uint32_t delimiter, bool include_stats, bool as_json,
                            const char *needle)
{
    ca_buffer out;
    bool ok;

    if (!render(text, delimiter, include_stats, as_json, &out)) {
        return false;
    }
    ok = strstr(out.data, needle) != NULL;
    if (!ok) {
        snprintf(detail, sizeof detail, "<%s> is not in:\n%s", needle, out.data);
    }
    ca_buffer_free(&out);
    return ok;
}

static bool report_avoids(const char *text, uint32_t delimiter, bool include_stats, bool as_json,
                          const char *needle)
{
    ca_buffer out;
    bool ok;

    if (!render(text, delimiter, include_stats, as_json, &out)) {
        return false;
    }
    ok = strstr(out.data, needle) == NULL;
    if (!ok) {
        snprintf(detail, sizeof detail, "<%s> should not be in:\n%s", needle, out.data);
    }
    ca_buffer_free(&out);
    return ok;
}

static bool json_string_is(const char *text, const char *expected)
{
    ca_buffer out;
    bool ok;

    ca_buffer_init(&out);
    if (ca_json_string(&out, text) != CA_OK) {
        ca_buffer_free(&out);
        snprintf(detail, sizeof detail, "json string failed");
        return false;
    }
    ok = strcmp(out.data, expected) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected <%s> but was <%s>", expected, out.data);
    }
    ca_buffer_free(&out);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Number helpers                                                            */
/* ------------------------------------------------------------------------- */

static bool integer_is(const char *text, int64_t expected)
{
    int64_t value = 12345;
    bool ok;

    if (!ca_parse_integer(text, &value)) {
        snprintf(detail, sizeof detail, "<%s> is not an integer, expected %lld", text,
                 (long long)expected);
        return false;
    }
    ok = value == expected;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected %lld but was %lld", (long long)expected,
                 (long long)value);
    }
    return ok;
}

static bool not_an_integer(const char *text)
{
    int64_t value = 0;
    if (ca_parse_integer(text, &value)) {
        snprintf(detail, sizeof detail, "<%s> was read as %lld", text, (long long)value);
        return false;
    }
    return true;
}

static bool decimal_is(const char *text, int64_t expected)
{
    int64_t value = 0;
    bool ok;

    if (!ca_parse_decimal(text, &value)) {
        snprintf(detail, sizeof detail, "<%s> is not a decimal, expected %lld", text,
                 (long long)expected);
        return false;
    }
    ok = value == expected;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected %lld but was %lld", (long long)expected,
                 (long long)value);
    }
    return ok;
}

static bool not_a_decimal(const char *text)
{
    int64_t value = 0;
    if (ca_parse_decimal(text, &value)) {
        snprintf(detail, sizeof detail, "<%s> was read as %lld", text, (long long)value);
        return false;
    }
    return true;
}

static bool formatted_is(int64_t units, bool decimal, const char *expected)
{
    char buffer[64];
    bool ok;

    ca_format_value(units, decimal, buffer, sizeof buffer);
    ok = strcmp(buffer, expected) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected <%s> but was <%s>", expected, buffer);
    }
    return ok;
}

static bool hundredths_is(int64_t hundredths, const char *expected)
{
    char buffer[64];
    bool ok;

    ca_format_hundredths(hundredths, buffer, sizeof buffer);
    ok = strcmp(buffer, expected) == 0;
    if (!ok) {
        snprintf(detail, sizeof detail, "expected <%s> but was <%s>", expected, buffer);
    }
    return ok;
}

static bool mean_is(int64_t total, int64_t count, bool decimal, int64_t expected)
{
    int64_t actual = ca_mean_hundredths(total, count, decimal);
    if (actual != expected) {
        snprintf(detail, sizeof detail, "expected %lld but was %lld", (long long)expected,
                 (long long)actual);
        return false;
    }
    return true;
}

static bool rounding_is(int64_t numerator, int64_t denominator, int64_t expected)
{
    int64_t actual = ca_round_half_away(numerator, denominator);
    if (actual != expected) {
        snprintf(detail, sizeof detail, "expected %lld but was %lld", (long long)expected,
                 (long long)actual);
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------------- */
/* Decoding                                                                  */
/* ------------------------------------------------------------------------- */

static bool decodes_to(const unsigned char *bytes, size_t length, const uint32_t *expected,
                       size_t count)
{
    ca_text text;
    size_t bad_offset = 0;
    size_t index;
    bool ok = true;

    if (ca_text_decode(bytes, length, &text, &bad_offset) != CA_OK) {
        snprintf(detail, sizeof detail, "input was rejected at offset %zu", bad_offset);
        return false;
    }
    if (text.length != count) {
        snprintf(detail, sizeof detail, "expected %zu code points but was %zu", count, text.length);
        ca_text_free(&text);
        return false;
    }
    for (index = 0; index < count && ok; index++) {
        if (text.code_points[index] != expected[index]) {
            snprintf(detail, sizeof detail, "code point %zu: expected U+%04X but was U+%04X", index,
                     (unsigned int)expected[index], (unsigned int)text.code_points[index]);
            ok = false;
        }
    }
    ca_text_free(&text);
    return ok;
}

static bool decode_fails_at(const unsigned char *bytes, size_t length, size_t expected_offset)
{
    ca_text text;
    size_t bad_offset = 0;

    if (ca_text_decode(bytes, length, &text, &bad_offset) != CA_ERR_INVALID_UTF8) {
        ca_text_free(&text);
        snprintf(detail, sizeof detail, "the input was accepted");
        return false;
    }
    if (bad_offset != expected_offset) {
        snprintf(detail, sizeof detail, "expected offset %zu but was %zu", expected_offset,
                 bad_offset);
        return false;
    }
    return true;
}

static void decoding_checks(void)
{
    static const uint32_t ascii[] = {'a', 'b', 'c'};
    static const uint32_t korean[] = {0xD55C, 0xAE00};
    static const uint32_t smiley[] = {0x1F642};
    static const uint32_t mixed[] = {0xC548, ' ', 0xBCC4};

    {
        const unsigned char bytes[] = {'a', 'b', 'c'};
        check("ascii decodes", decodes_to(bytes, sizeof bytes, ascii, 3));
    }
    {
        const unsigned char bytes[] = {0xED, 0x95, 0x9C, 0xEA, 0xB8, 0x80};
        check("korean decodes", decodes_to(bytes, sizeof bytes, korean, 2));
    }
    {
        const unsigned char bytes[] = {0xF0, 0x9F, 0x99, 0x82};
        check("four-byte code point decodes", decodes_to(bytes, sizeof bytes, smiley, 1));
    }
    {
        const unsigned char bytes[] = {0xEC, 0x95, 0x88, ' ', 0xEB, 0xB3, 0x84};
        check("mixed text decodes", decodes_to(bytes, sizeof bytes, mixed, 3));
    }
    {
        const unsigned char bytes[] = {'a', 0xFF};
        check("a lone 0xFF is rejected", decode_fails_at(bytes, sizeof bytes, 1));
    }
    {
        const unsigned char bytes[] = {0xED, 0xA0, 0x80};
        check("a UTF-16 surrogate is rejected", decode_fails_at(bytes, sizeof bytes, 0));
    }
    {
        const unsigned char bytes[] = {0xC0, 0xAF};
        check("a two-byte overlong form is rejected", decode_fails_at(bytes, sizeof bytes, 0));
    }
    {
        const unsigned char bytes[] = {0xE0, 0x80, 0xAF};
        check("a three-byte overlong form is rejected", decode_fails_at(bytes, sizeof bytes, 0));
    }
    {
        const unsigned char bytes[] = {0xF0, 0x80, 0x80, 0xAF};
        check("a four-byte overlong form is rejected", decode_fails_at(bytes, sizeof bytes, 0));
    }
    {
        const unsigned char bytes[] = {0xF4, 0x90, 0x80, 0x80};
        check("a code point above U+10FFFF is rejected", decode_fails_at(bytes, sizeof bytes, 0));
    }
    {
        const unsigned char bytes[] = {0xE2, 0x82};
        check("a truncated sequence is rejected", decode_fails_at(bytes, sizeof bytes, 0));
    }
    {
        const unsigned char bytes[] = {'o', 'k', ' ', 0xC3, 0x28};
        check("a bad continuation byte is rejected at the start of the sequence",
              decode_fails_at(bytes, sizeof bytes, 3));
    }
    check("an empty document decodes to nothing", decodes_to(NULL, 0, NULL, 0));
    check("code point length of ascii", ca_code_point_length("abc") == 3);
    check("code point length of korean", ca_code_point_length("한글") == 2);
    check("code point length of empty text", ca_code_point_length("") == 0);
}

/* ------------------------------------------------------------------------- */
/* Parsing                                                                   */
/* ------------------------------------------------------------------------- */

static void parsing_checks(void)
{
    static const char *const one_two[] = {"1", "2"};
    static const char *const one_two_three[] = {"1", "2", "3"};
    static const char *const quoted_comma[] = {"x,y", "2"};
    static const char *const escaped[] = {"x\"y"};
    static const char *const quote_only[] = {"\""};
    static const char *const quoted_both[] = {"\"x\""};
    static const char *const empty_then_two[] = {"", "2"};
    static const char *const newline_field[] = {"one\ntwo", "2"};
    static const char *const crlf_field[] = {"one\r\ntwo"};
    static const char *const cr_field[] = {"one\rtwo"};
    static const char *const quoted_at_end[] = {"x"};
    static const char *const spaces[] = {"  x  "};
    static const char *const spaced_cells[] = {" x ", " y "};
    static const char *const blank_between[] = {""};
    static const char *const korean_cells[] = {"성호", "대구"};
    static const char *const bom_cell[] = {"\xEF\xBB\xBFx"};
    static const char *const semicolon_cells[] = {"1,5", "2"};
    static const char *const quoted_semicolon[] = {"1;5", "2"};

    check("empty text is an error", parse_fails("", ',', "input is empty: no header row."));
    check("header only without a newline", table_shape("a,b,c", ',', 0, 3));
    check("header only with a newline", table_shape("a,b,c\n", ',', 0, 3));
    check("one row", row_is("a,b\n1,2\n", ',', 0, one_two, 2));
    check("table width", table_shape("a,b\n1,2\n", ',', 1, 2));
    check("spaces are content", row_is("a,b\n x , y \n", ',', 0, spaced_cells, 2));
    check("crlf records", row_is("a,b\r\n1,2\r\n", ',', 0, one_two, 2));
    check("bare cr records", row_is("a,b\r1,2\r", ',', 0, one_two, 2));
    check("mixed endings", table_shape("a\r\n1\r2\n3\n", ',', 3, 1));
    check("trailing newline opens no record", table_shape("a\n1\n", ',', 1, 1));
    check("blank line is a record with one empty field", row_is("a\n1\n\n2\n", ',', 1, blank_between, 1));
    check("two final newlines do not fit the header",
          parse_fails("a,b\n1,2\n\n", ',', "line 3: this record has 1 field, but the header has 2."));
    check("quoted field with a delimiter", row_is("a,b\n\"x,y\",2\n", ',', 0, quoted_comma, 2));
    check("escaped quote", row_is("a\n\"x\"\"y\"\n", ',', 0, escaped, 1));
    check("a field that is only an escaped quote", row_is("a\n\"\"\"\"\n", ',', 0, quote_only, 1));
    check("escaped quotes at both ends", row_is("a\n\"\"\"x\"\"\"\n", ',', 0, quoted_both, 1));
    check("empty quoted field", row_is("a,b\n\"\",2\n", ',', 0, empty_then_two, 2));
    check("quoted field with a newline", row_is("a,b\n\"one\ntwo\",2\n3,4\n", ',', 0, newline_field, 2));
    check("quoted field keeps crlf", row_is("a\n\"one\r\ntwo\"\n", ',', 0, crlf_field, 1));
    check("quoted field keeps a bare cr", row_is("a\n\"one\rtwo\"\n", ',', 0, cr_field, 1));
    check("quoted field at end of file", row_is("a\n\"x\"", ',', 0, quoted_at_end, 1));
    check("quoted header", header_is("\"a,b\",c\n1,2\n", ',', 0, "a,b"));
    check("spaces inside quotes are kept", row_is("a\n\"  x  \"\n", ',', 0, spaces, 1));
    check("quoted field then crlf", row_is("a\r\n\"x\"\r\n", ',', 0, quoted_at_end, 1));
    check("quote in an unquoted field",
          parse_fails("a,b\n1,x\"y\n", ',', "line 2, column 4: quote in unquoted field."));
    check("character after a closing quote",
          parse_fails("a,b\n1,\"x\"y\n", ',',
                      "line 2, column 6: unexpected character after closing quote."));
    check("character after a closing quote in the header",
          parse_fails("\"a\"b,c\n1,2\n", ',',
                      "line 1, column 4: unexpected character after closing quote."));
    check("unterminated quoted field",
          parse_fails("a,b\n1,\"x\n", ',', "line 2, column 3: unterminated quoted field."));
    check("unterminated quoted field after a line break",
          parse_fails("a\n\"x\ny", ',', "line 2, column 1: unterminated quoted field."));
    check("columns count code points",
          parse_fails("가,나\n1,x\"y\n", ',', "line 2, column 4: quote in unquoted field."));
    check("line numbers follow quoted line breaks",
          parse_fails("a\n\"x\ny\"\n1\"2\n", ',', "line 4, column 2: quote in unquoted field."));
    check("empty column name",
          parse_fails("a,,c\n1,2,3\n", ',', "empty column name in header (column 2)."));
    check("duplicate column name",
          parse_fails("id,name,id\n1,2,3\n", ',', "duplicate column name 'id' (columns 1 and 3)."));
    check("duplicate quoted column name",
          parse_fails("\"a\",a\n1,2\n", ',', "duplicate column name 'a' (columns 1 and 2)."));
    check("too many fields",
          parse_fails("a,b\n1,2,3\n", ',', "line 2: this record has 3 fields, but the header has 2."));
    check("too few fields",
          parse_fails("a,b\n1\n", ',', "line 2: this record has 1 field, but the header has 2."));
    check("line of the offending record",
          parse_fails("a\n1\n2\n3,4\n", ',', "line 4: this record has 2 fields, but the header has 1."));
    check("semicolon delimiter", row_is("a;b\n1;2\n", ';', 0, one_two, 2));
    check("tab delimiter", row_is("a\tb\n1\t2\n", '\t', 0, one_two, 2));
    check("pipe delimiter", row_is("a|b\n1|2\n", '|', 0, one_two, 2));
    check("comma is content when the delimiter is a semicolon",
          row_is("a;b\n1,5;2\n", ';', 0, semicolon_cells, 2));
    check("delimiter inside quotes", row_is("a;b\n\"1;5\";2\n", ';', 0, quoted_semicolon, 2));
    check("leading bom is dropped", header_is("\xEF\xBB\xBFid,name\n1,Ada\n", ',', 0, "id"));
    check("bom alone is empty input", parse_fails("\xEF\xBB\xBF", ',', "input is empty: no header row."));
    check("bom inside the document is content", row_is("a\n\xEF\xBB\xBFx\n", ',', 0, bom_cell, 1));
    check("korean content", row_is("이름,도시\n성호,대구\n", ',', 0, korean_cells, 2));
    check("a field may end the document unquoted", row_is("a\nx", ',', 0, quoted_at_end, 1));
    check("many rows", table_shape("a\n1\n2\n3\n", ',', 3, 1));
    check("three columns", row_is("a,b,c\n1,2,3\n", ',', 0, one_two_three, 3));
    check("header name with a space", header_is("a b,c\n1,2\n", ',', 0, "a b"));
    check("row order is preserved", table_shape("x\nb\na\n", ',', 2, 1));
}

/* ------------------------------------------------------------------------- */
/* Numbers                                                                   */
/* ------------------------------------------------------------------------- */

static void number_checks(void)
{
    check("integer zero", integer_is("0", 0));
    check("integer plus sign", integer_is("+42", 42));
    check("integer negative", integer_is("-42", -42));
    check("integer leading zeros", integer_is("007", 7));
    check("integer negative zero", integer_is("-0", 0));
    check("integer at the limit", integer_is("1000000000000", CA_MAX_MAGNITUDE));
    check("integer with leading zeros at the limit",
          integer_is("0001000000000000", CA_MAX_MAGNITUDE));
    check("integer beyond the limit", not_an_integer("1000000000001"));
    check("decimal is not an integer", not_an_integer("1.0"));
    check("exponent is not an integer", not_an_integer("1e3"));
    check("leading space is not a number", not_an_integer(" 5"));
    check("trailing space is not a number", not_an_integer("5 "));
    check("thousands separator is not a number", not_an_integer("1,000"));
    check("sign only is not a number", not_an_integer("-"));
    check("empty is not a number", not_an_integer(""));
    check("arabic-indic digits are not numbers", not_an_integer("١٢٣"));
    check("fullwidth digits are not numbers", not_an_integer("１２３"));
    check("letters are not numbers", not_an_integer("12a"));

    check("decimal value", decimal_is("1.5", 1500000));
    check("negative decimal", decimal_is("-0.125", -125000));
    check("leading point", decimal_is(".5", 500000));
    check("plus sign decimal", decimal_is("+3.25", 3250000));
    check("integer form as a decimal", decimal_is("12", 12 * 1000000));
    check("six fraction digits", decimal_is("0.123456", 123456));
    check("seven fraction digits are rejected", not_a_decimal("0.1234567"));
    check("trailing point is rejected", not_a_decimal("1."));
    check("two points are rejected", not_a_decimal("1.2.3"));
    check("point only is rejected", not_a_decimal("."));
    check("exponent is rejected as a decimal", not_a_decimal("1e3"));
    check("surrounding spaces are rejected as a decimal", not_a_decimal(" 1.5"));
    check("comma decimal is rejected", not_a_decimal("1,5"));
    check("decimal at the limit", decimal_is("1000000000000", CA_MAX_UNITS));
    check("decimal beyond the limit", not_a_decimal("1000000000000.000001"));

    check("integer column value", formatted_is(-7, false, "-7"));
    check("decimal column value", formatted_is(1500000, true, "1.5"));
    check("scaled whole number", formatted_is(2000000, true, "2"));
    check("scaled trailing zeros dropped", formatted_is(1250000, true, "1.25"));
    check("scaled negative", formatted_is(-250000, true, "-0.25"));
    check("scaled zero", formatted_is(0, true, "0"));
    check("scaled smallest unit", formatted_is(1, true, "0.000001"));
    check("scaled negative smallest unit", formatted_is(-1, true, "-0.000001"));

    check("hundredths whole", hundredths_is(100, "1.00"));
    check("hundredths padded", hundredths_is(5, "0.05"));
    check("hundredths negative", hundredths_is(-450, "-4.50"));
    check("hundredths zero", hundredths_is(0, "0.00"));
    check("hundredths large", hundredths_is(123456, "1234.56"));

    check("halves round away from zero", rounding_is(1, 2, 1) && rounding_is(3, 2, 2) &&
                                            rounding_is(-1, 2, -1) && rounding_is(-3, 2, -2));
    check("rounding below half goes to zero",
          rounding_is(1, 3, 0) && rounding_is(-1, 3, 0));
    check("rounding above half goes away from zero",
          rounding_is(2, 3, 1) && rounding_is(-2, 3, -1));

    check("integer mean", mean_is(36, 8, false, 450));
    check("integer mean half rounds up", mean_is(9, 8, false, 113));
    check("integer mean negative", mean_is(-9, 8, false, -113));
    check("integer mean zero", mean_is(0, 3, false, 0));
    check("integer mean of one value", mean_is(7, 1, false, 700));
    check("decimal mean", mean_is(576750000, 7, true, 8239));
    check("decimal mean negative", mean_is(-4500000, 1, true, -450));
    check("decimal mean of tiny values", mean_is(1, 3, true, 0));
}

/* ------------------------------------------------------------------------- */
/* Profiling                                                                 */
/* ------------------------------------------------------------------------- */

static void profiling_checks(void)
{
    check("integer column", column_is("n\n1\n-2\n+3\n", ',', true, 0,
                                      INTEGER_COLUMN(3, 0, 3, -2, 3, 2, 67)));
    check("mixed integer and decimal is decimal",
          column_is("n\n1\n2.5\n", ',', true, 0, DECIMAL_COLUMN(2, 0, 2, 1000000, 2500000,
                                                                 3500000, 175)));
    check("one unreadable value makes text",
          column_is("n\n1\nn/a\n2\n", ',', true, 0, TEXT_COLUMN(3, 0, 3)));
    check("an exponent makes text", column_is("n\n1e3\n", ',', true, 0, TEXT_COLUMN(1, 0, 1)));
    check("no values is an empty column", column_is("n\n\n", ',', true, 0, EMPTY_COLUMN(1)));
    check("all empty in a wider table", column_is("a,b\n1,\n2,\n", ',', true, 1, EMPTY_COLUMN(2)));
    check("counts and empties",
          column_is("n\n1\n\n3\n", ',', true, 0, INTEGER_COLUMN(2, 1, 2, 1, 3, 4, 200)));
    check("distinct integers", column_is("n\n1\n2\n2\n", ',', true, 0,
                                          INTEGER_COLUMN(3, 0, 2, 1, 2, 5, 167)));
    check("distinct compares values",
          column_is("n\n1\n01\n+1\n", ',', true, 0, INTEGER_COLUMN(3, 0, 1, 1, 1, 3, 100)));
    check("distinct decimals",
          column_is("n\n1.0\n1\n1.00\n", ',', true, 0,
                    DECIMAL_COLUMN(3, 0, 1, 1000000, 1000000, 3000000, 100)));
    check("distinct text is exact", column_is("n\nSeoul\nseoul\nSeoul \n", ',', true, 0,
                                              TEXT_COLUMN(3, 0, 3)));
    check("empty values are not distinct", column_is("n\n\n\n", ',', true, 0, EMPTY_COLUMN(2)));
    check("minimum and maximum", column_is("n\n3\n1\n2\n", ',', true, 0,
                                           INTEGER_COLUMN(3, 0, 3, 1, 3, 6, 200)));
    check("negative mean", column_is("n\n-1\n-2\n", ',', true, 0,
                                     INTEGER_COLUMN(2, 0, 2, -2, -1, -3, -150)));
    check("mean rounds half away", column_is("n\n1\n1\n1\n1\n1\n1\n1\n2\n", ',', true, 0,
                                             INTEGER_COLUMN(8, 0, 2, 1, 2, 9, 113)));
    check("negative mean rounds away from zero",
          column_is("n\n-1\n-1\n-1\n-1\n-1\n-1\n-1\n-2\n", ',', true, 0,
                    INTEGER_COLUMN(8, 0, 2, -2, -1, -9, -113)));
    check("decimal arithmetic is exact",
          column_is("n\n0.1\n0.2\n", ',', true, 0,
                    DECIMAL_COLUMN(2, 0, 2, 100000, 200000, 300000, 15)));
    check("decimal minimum keeps six places",
          column_is("n\n0.000001\n0.5\n", ',', true, 0,
                    DECIMAL_COLUMN(2, 0, 2, 1, 500000, 500001, 25)));
    check("text column has no aggregates", column_is("n\nalpha\nbeta\n", ',', true, 0,
                                                     TEXT_COLUMN(2, 0, 2)));
    check("aggregates exist without the flag",
          column_is("n\n1\n2\n", ',', false, 0, INTEGER_COLUMN(2, 0, 2, 1, 2, 3, 150)));
    check("korean text column", column_is("이름\n성호\n민수\n성호\n", ',', true, 0,
                                          TEXT_COLUMN(3, 0, 2)));
    check("sum overflow names the column",
          profile_fails("amount\n1000000000000.0\n1000000000000.0\n1000000000000.0\n"
                        "1000000000000.0\n1000000000000.0\n1000000000000.0\n"
                        "1000000000000.0\n1000000000000.0\n1000000000000.0\n"
                        "1000000000000.0\n",
                        ',', "column 'amount': the sum does not fit in a 64-bit integer."));
    check("sum within range is accepted",
          column_is("amount\n1000000000000.0\n1000000000000.0\n1000000000000.0\n"
                    "1000000000000.0\n1000000000000.0\n1000000000000.0\n"
                    "1000000000000.0\n1000000000000.0\n1000000000000.0\n",
                    ',', false, 0,
                    DECIMAL_COLUMN(9, 0, 1, 1000000000000000000LL, 1000000000000000000LL,
                                   9000000000000000000LL, 100000000000000LL)));
    check("column order follows the header", header_is("z,a,m\n1,2,3\n", ',', 1, "a"));
    check("header only document has empty columns",
          column_is("a,b\n", ',', true, 1, EMPTY_COLUMN(0)));
}

/* ------------------------------------------------------------------------- */
/* Reports                                                                   */
/* ------------------------------------------------------------------------- */

static bool ends_with_one_newline(const char *text, uint32_t delimiter, bool include_stats,
                                  bool as_json)
{
    ca_buffer out;
    bool ok;

    if (!render(text, delimiter, include_stats, as_json, &out)) {
        return false;
    }
    ok = out.length >= 2 && out.data[out.length - 1] == '\n' && out.data[out.length - 2] != '\n';
    if (!ok) {
        snprintf(detail, sizeof detail, "the report does not end with exactly one newline");
    }
    ca_buffer_free(&out);
    return ok;
}

static void report_checks(void)
{
    static const char TEXT_WITHOUT_STATS[] =
        "input      <stdin>\n"
        "delimiter  ,\n"
        "rows       2\n"
        "columns    2\n"
        "\n"
        "column  type     count  empty  distinct\n"
        "a       integer      2      0         2\n"
        "b       text         1      1         1\n";

    static const char TEXT_WITH_STATS[] =
        "input      <stdin>\n"
        "delimiter  ,\n"
        "rows       2\n"
        "columns    2\n"
        "\n"
        "column  type     count  empty  distinct  min  max  sum  mean\n"
        "a       integer      2      0         2    1    2    3  1.50\n"
        "b       text         1      1         1    -    -    -     -\n";

    static const char JSON_BODY[] =
        "{\n"
        "  \"input\": \"<stdin>\",\n"
        "  \"delimiter\": \",\",\n"
        "  \"rows\": 1,\n"
        "  \"columns\": 2,\n"
        "  \"stats\": true,\n"
        "  \"columnProfiles\": [\n"
        "    {\"name\": \"a\", \"type\": \"integer\", \"count\": 1, \"empty\": 0, "
        "\"distinct\": 1, \"min\": 1, \"max\": 1, \"sum\": 1, \"mean\": 1.00},\n"
        "    {\"name\": \"b\", \"type\": \"text\", \"count\": 1, \"empty\": 0, "
        "\"distinct\": 1}\n"
        "  ]\n"
        "}\n";

    check("text report without stats", text_report_is("a,b\n1,x\n2,\n", ',', false, TEXT_WITHOUT_STATS));
    check("text report with stats", text_report_is("a,b\n1,x\n2,\n", ',', true, TEXT_WITH_STATS));
    check("empty column shows dashes",
          report_contains("a\n\n", ',', true, false, "a       empty      0      1         0    -    -    -     -"));
    check("tab delimiter is shown as an escape",
          report_contains("a\tb\n1\t2\n", '\t', false, false, "delimiter  \\t\n"));
    check("space delimiter is named",
          report_contains("a b\n1 2\n", ' ', false, false, "delimiter  space\n"));
    check("korean padding counts code points",
          report_contains("이름,도시\n성호,대구\n민수,부산\n", ',', false, false, "이름      text"));
    check("long column name widens its column",
          report_contains("averylongcolumnname\n1\n", ',', false, false,
                          "averylongcolumnname  integer"));
    check("text report ends with one newline", ends_with_one_newline("a\n1\n", ',', false, false));
    check("json report ends with one newline", ends_with_one_newline("a\n1\n", ',', false, true));

    check("json report", json_report_is("a,b\n1,x\n", ',', true, JSON_BODY));
    check("json without stats has no aggregate keys",
          report_avoids("a\n1\n", ',', false, true, "\"min\""));
    check("json without stats says so", report_contains("a\n1\n", ',', false, true, "\"stats\": false"));
    check("decimal aggregates are json numbers",
          report_contains("n\n1.5\n2\n", ',', true, true, "\"sum\": 3.5, \"mean\": 1.75"));
    check("tab delimiter is escaped in json",
          report_contains("a\tb\n1\t2\n", '\t', false, true, "\"delimiter\": \"\\t\""));
    check("korean is readable in json", report_contains("이름\n성호\n", ',', false, true,
                                                        "\"name\": \"이름\""));
    check("quote is escaped in json", report_contains("\"a\"\"b\",c\n1,2\n", ',', false, true,
                                                      "\"name\": \"a\\\"b\""));
    check("backslash is escaped in json", report_contains("\"a\",c\\d\n1,2\n", ',', false, true,
                                                          "\"name\": \"c\\\\d\""));

    check("json string plain", json_string_is("abc", "\"abc\""));
    check("json string quote", json_string_is("a\"b", "\"a\\\"b\""));
    check("json string backslash", json_string_is("a\\b", "\"a\\\\b\""));
    check("json string newline and carriage return", json_string_is("a\nb\rc", "\"a\\nb\\rc\""));
    check("json string backspace and form feed", json_string_is("a\bb\fc", "\"a\\bb\\fc\""));
    check("json string control character", json_string_is("\x02", "\"\\u0002\""));
    check("json string korean", json_string_is("성호", "\"성호\""));
    check("json string empty", json_string_is("", "\"\""));
}

/* ------------------------------------------------------------------------- */
/* Delimiters                                                                */
/* ------------------------------------------------------------------------- */

static bool delimiter_is(const char *raw, uint32_t expected)
{
    uint32_t delimiter = 0;
    char message[CA_ERROR_LEN] = {0};

    if (!ca_parse_delimiter(raw, &delimiter, message, sizeof message)) {
        snprintf(detail, sizeof detail, "<%s> was rejected: %s", raw, message);
        return false;
    }
    if (delimiter != expected) {
        snprintf(detail, sizeof detail, "expected U+%04X but was U+%04X", (unsigned int)expected,
                 (unsigned int)delimiter);
        return false;
    }
    return true;
}

static bool delimiter_fails(const char *raw, const char *expected)
{
    uint32_t delimiter = 0;
    char message[CA_ERROR_LEN] = {0};

    if (ca_parse_delimiter(raw, &delimiter, message, sizeof message)) {
        snprintf(detail, sizeof detail, "<%s> was accepted", raw);
        return false;
    }
    if (strcmp(message, expected) != 0) {
        snprintf(detail, sizeof detail, "expected <%s> but was <%s>", expected, message);
        return false;
    }
    return true;
}

static void delimiter_checks(void)
{
    check("semicolon delimiter", delimiter_is(";", ';'));
    check("pipe delimiter", delimiter_is("|", '|'));
    check("named tab", delimiter_is("tab", '\t'));
    check("named tab in upper case", delimiter_is("TAB", '\t'));
    check("backslash-t is a tab", delimiter_is("\\t", '\t'));
    check("named comma", delimiter_is("comma", ','));
    check("named semicolon", delimiter_is("semicolon", ';'));
    check("named pipe", delimiter_is("PIPE", '|'));
    check("too long", delimiter_fails("ab", "delimiter must be exactly one character, got 'ab'."));
    check("empty", delimiter_fails("", "delimiter must be exactly one character, got ''."));
    check("not printable",
          delimiter_fails("\x01", "delimiter must be a printable ASCII character."));
    check("not ascii", delimiter_fails("\xC2\xB7", "delimiter must be a printable ASCII character."));
    check("double quote", delimiter_fails("\"", "the delimiter cannot be a double quote."));
}

/* ------------------------------------------------------------------------- */

int main(void);

int main(void)
{
    decoding_checks();
    parsing_checks();
    number_checks();
    profiling_checks();
    report_checks();
    delimiter_checks();

    printf("%zu/%zu checks passed\n", passed, passed + failed);
    return failed == 0 ? 0 : 1;
}
