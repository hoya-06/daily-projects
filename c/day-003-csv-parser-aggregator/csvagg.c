#include "csvagg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static size_t encode_utf8(uint32_t code_point, char out[4])
{
    if (code_point < 0x80) {
        out[0] = (char)code_point;
        return 1;
    }
    if (code_point < 0x800) {
        out[0] = (char)(0xC0 | (code_point >> 6));
        out[1] = (char)(0x80 | (code_point & 0x3F));
        return 2;
    }
    if (code_point < 0x10000) {
        out[0] = (char)(0xE0 | (code_point >> 12));
        out[1] = (char)(0x80 | ((code_point >> 6) & 0x3F));
        out[2] = (char)(0x80 | (code_point & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (code_point >> 18));
    out[1] = (char)(0x80 | ((code_point >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((code_point >> 6) & 0x3F));
    out[3] = (char)(0x80 | (code_point & 0x3F));
    return 4;
}

static void set_message(char *message, size_t message_len, const char *text)
{
    if (message != NULL && message_len > 0) {
        snprintf(message, message_len, "%s", text);
    }
}

/* ------------------------------------------------------------------------- */
/* Decoding                                                                  */
/* ------------------------------------------------------------------------- */

ca_status ca_text_decode(const unsigned char *data, size_t length, ca_text *out,
                         size_t *bad_offset)
{
    uint32_t *code_points;
    size_t index = 0;
    size_t count = 0;

    if (out == NULL || (data == NULL && length > 0)) {
        return CA_ERR_ARGUMENT;
    }
    out->code_points = NULL;
    out->length = 0;
    if (length == 0) {
        return CA_OK;
    }

    /* UTF-8 never decodes to more code points than it has bytes. */
    code_points = malloc(length * sizeof *code_points);
    if (code_points == NULL) {
        return CA_ERR_NO_MEMORY;
    }

    while (index < length) {
        unsigned char first = data[index];
        unsigned char low = 0x80;
        unsigned char high = 0xBF;
        size_t needed;
        size_t offset;
        uint32_t value;

        if (first < 0x80) {
            code_points[count++] = first;
            index++;
            continue;
        } else if (first >= 0xC2 && first <= 0xDF) {
            needed = 2;
            value = (uint32_t)(first & 0x1F);
        } else if (first == 0xE0) {
            needed = 3;
            value = (uint32_t)(first & 0x0F);
            low = 0xA0; /* no overlong three-byte forms */
        } else if (first >= 0xE1 && first <= 0xEC) {
            needed = 3;
            value = (uint32_t)(first & 0x0F);
        } else if (first == 0xED) {
            needed = 3;
            value = (uint32_t)(first & 0x0F);
            high = 0x9F; /* no UTF-16 surrogates */
        } else if (first >= 0xEE && first <= 0xEF) {
            needed = 3;
            value = (uint32_t)(first & 0x0F);
        } else if (first == 0xF0) {
            needed = 4;
            value = (uint32_t)(first & 0x07);
            low = 0x90; /* no overlong four-byte forms */
        } else if (first >= 0xF1 && first <= 0xF3) {
            needed = 4;
            value = (uint32_t)(first & 0x07);
        } else if (first == 0xF4) {
            needed = 4;
            value = (uint32_t)(first & 0x07);
            high = 0x8F; /* nothing above U+10FFFF */
        } else {
            goto invalid;
        }

        if (index + needed > length) {
            goto invalid;
        }
        for (offset = 1; offset < needed; offset++) {
            unsigned char next = data[index + offset];
            unsigned char limit_low = (offset == 1) ? low : 0x80;
            unsigned char limit_high = (offset == 1) ? high : 0xBF;
            if (next < limit_low || next > limit_high) {
                goto invalid;
            }
            value = (value << 6) | (uint32_t)(next & 0x3F);
        }

        code_points[count++] = value;
        index += needed;
    }

    out->code_points = code_points;
    out->length = count;
    return CA_OK;

invalid:
    free(code_points);
    if (bad_offset != NULL) {
        *bad_offset = index;
    }
    return CA_ERR_INVALID_UTF8;
}

void ca_text_free(ca_text *text)
{
    if (text == NULL) {
        return;
    }
    free(text->code_points);
    text->code_points = NULL;
    text->length = 0;
}

size_t ca_code_point_length(const char *text)
{
    size_t length = 0;
    const unsigned char *cursor = (const unsigned char *)text;

    for (; *cursor != '\0'; cursor++) {
        if ((*cursor & 0xC0) != 0x80) {
            length++;
        }
    }
    return length;
}

/* ------------------------------------------------------------------------- */
/* Buffers                                                                   */
/* ------------------------------------------------------------------------- */

#define CA_BUFFER_MIN_CAPACITY 64

void ca_buffer_init(ca_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void ca_buffer_free(ca_buffer *buffer)
{
    if (buffer == NULL) {
        return;
    }
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static ca_status buffer_reserve(ca_buffer *buffer, size_t extra)
{
    size_t needed;
    size_t capacity;
    char *grown;

    if (extra > SIZE_MAX - buffer->length - 1) {
        return CA_ERR_NO_MEMORY;
    }
    needed = buffer->length + extra + 1;
    if (needed <= buffer->capacity) {
        return CA_OK;
    }

    capacity = buffer->capacity == 0 ? CA_BUFFER_MIN_CAPACITY : buffer->capacity;
    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2) {
            capacity = needed;
            break;
        }
        capacity *= 2;
    }

    grown = realloc(buffer->data, capacity);
    if (grown == NULL) {
        return CA_ERR_NO_MEMORY;
    }
    buffer->data = grown;
    buffer->capacity = capacity;
    return CA_OK;
}

ca_status ca_buffer_append_n(ca_buffer *buffer, const char *text, size_t length)
{
    ca_status status = buffer_reserve(buffer, length);
    if (status != CA_OK) {
        return status;
    }
    if (length > 0) {
        memcpy(buffer->data + buffer->length, text, length);
    }
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return CA_OK;
}

ca_status ca_buffer_append(ca_buffer *buffer, const char *text)
{
    return ca_buffer_append_n(buffer, text, strlen(text));
}

ca_status ca_buffer_append_char(ca_buffer *buffer, char ch)
{
    return ca_buffer_append_n(buffer, &ch, 1);
}

ca_status ca_buffer_append_code_point(ca_buffer *buffer, uint32_t code_point)
{
    char encoded[4];
    size_t length = encode_utf8(code_point, encoded);
    return ca_buffer_append_n(buffer, encoded, length);
}

/* Takes the text out of @p buffer, leaving the buffer empty. */
static char *buffer_take(ca_buffer *buffer)
{
    char *text = buffer->data;

    if (text == NULL) {
        text = malloc(1);
        if (text == NULL) {
            return NULL;
        }
        text[0] = '\0';
    }
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
    return text;
}

/* ------------------------------------------------------------------------- */
/* Numbers                                                                   */
/* ------------------------------------------------------------------------- */

static bool is_digit_char(char ch)
{
    return ch >= '0' && ch <= '9';
}

static bool ascii_digits(const char *text)
{
    if (*text == '\0') {
        return false;
    }
    for (; *text != '\0'; text++) {
        if (!is_digit_char(*text)) {
            return false;
        }
    }
    return true;
}

static const char *skip_sign(const char *text, bool *negative)
{
    *negative = false;
    if (*text == '+' || *text == '-') {
        *negative = *text == '-';
        return text + 1;
    }
    return text;
}

bool ca_parse_integer(const char *text, int64_t *value)
{
    bool negative;
    const char *digits;
    int64_t magnitude = 0;

    if (text == NULL) {
        return false;
    }
    digits = skip_sign(text, &negative);
    if (!ascii_digits(digits)) {
        return false;
    }
    while (*digits == '0') {
        digits++;
    }
    if (strlen(digits) > 13) {
        return false; /* more digits than 10^12 has */
    }
    for (; *digits != '\0'; digits++) {
        magnitude = magnitude * 10 + (*digits - '0');
    }
    if (magnitude > CA_MAX_MAGNITUDE) {
        return false;
    }
    *value = negative ? -magnitude : magnitude;
    return true;
}

bool ca_parse_decimal(const char *text, int64_t *units)
{
    bool negative;
    const char *body;
    const char *dot;
    const char *whole;
    const char *fraction;
    size_t whole_length;
    size_t fraction_length;
    size_t index;
    int64_t whole_value = 0;
    int64_t fraction_value = 0;

    if (text == NULL) {
        return false;
    }
    body = skip_sign(text, &negative);
    dot = strchr(body, '.');

    whole = body;
    if (dot == NULL) {
        if (!ascii_digits(body)) {
            return false;
        }
        whole_length = strlen(body);
        fraction = body + whole_length;
        fraction_length = 0;
    } else {
        whole_length = (size_t)(dot - body);
        fraction = dot + 1;
        fraction_length = strlen(fraction);
        if (!ascii_digits(fraction) || fraction_length > CA_FRACTION_DIGITS) {
            return false;
        }
        for (index = 0; index < whole_length; index++) {
            if (!is_digit_char(whole[index])) {
                return false;
            }
        }
    }

    while (whole_length > 0 && *whole == '0') {
        whole++;
        whole_length--;
    }
    if (whole_length > 13) {
        return false;
    }
    for (index = 0; index < whole_length; index++) {
        whole_value = whole_value * 10 + (whole[index] - '0');
    }
    if (whole_value > CA_MAX_MAGNITUDE) {
        return false;
    }

    for (index = 0; index < fraction_length; index++) {
        fraction_value = fraction_value * 10 + (fraction[index] - '0');
    }
    for (index = fraction_length; index < (size_t)CA_FRACTION_DIGITS; index++) {
        fraction_value *= 10;
    }

    {
        int64_t scaled = whole_value * (int64_t)CA_SCALE + fraction_value;
        if (scaled > CA_MAX_UNITS) {
            return false;
        }
        *units = negative ? -scaled : scaled;
    }
    return true;
}

static uint64_t magnitude_of(int64_t value)
{
    if (value < 0) {
        return (uint64_t)(-(value + 1)) + 1;
    }
    return (uint64_t)value;
}

static size_t format_scaled(int64_t units, char *buffer, size_t buffer_len)
{
    uint64_t magnitude = magnitude_of(units);
    uint64_t whole = magnitude / (uint64_t)CA_SCALE;
    uint64_t fraction = magnitude % (uint64_t)CA_SCALE;
    char fraction_text[8];
    size_t end;
    int written;

    if (fraction == 0) {
        written = snprintf(buffer, buffer_len, "%s%llu", units < 0 ? "-" : "",
                           (unsigned long long)whole);
        return written < 0 ? 0 : (size_t)written;
    }

    snprintf(fraction_text, sizeof fraction_text, "%06llu", (unsigned long long)fraction);
    end = CA_FRACTION_DIGITS;
    while (end > 0 && fraction_text[end - 1] == '0') {
        end--;
    }
    written = snprintf(buffer, buffer_len, "%s%llu.%.*s", units < 0 ? "-" : "",
                       (unsigned long long)whole, (int)end, fraction_text);
    return written < 0 ? 0 : (size_t)written;
}

size_t ca_format_value(int64_t units, bool decimal, char *buffer, size_t buffer_len)
{
    int written;

    if (!decimal) {
        written = snprintf(buffer, buffer_len, "%lld", (long long)units);
        return written < 0 ? 0 : (size_t)written;
    }
    return format_scaled(units, buffer, buffer_len);
}

size_t ca_format_hundredths(int64_t hundredths, char *buffer, size_t buffer_len)
{
    uint64_t magnitude = magnitude_of(hundredths);
    int written = snprintf(buffer, buffer_len, "%s%llu.%02llu", hundredths < 0 ? "-" : "",
                           (unsigned long long)(magnitude / 100),
                           (unsigned long long)(magnitude % 100));
    return written < 0 ? 0 : (size_t)written;
}

int64_t ca_round_half_away(int64_t numerator, int64_t denominator)
{
    int64_t quotient = numerator / denominator;
    int64_t remainder = numerator - quotient * denominator;
    int64_t magnitude = remainder < 0 ? -remainder : remainder;

    if (2 * magnitude >= denominator) {
        quotient += numerator > 0 ? 1 : -1;
    }
    return quotient;
}

int64_t ca_mean_hundredths(int64_t total, int64_t count, bool decimal)
{
    if (decimal) {
        return ca_round_half_away(total, count * (int64_t)(CA_SCALE / 100));
    }

    {
        int64_t whole = total / count;
        int64_t remainder = total - whole * count;
        return whole * 100 + ca_round_half_away(remainder * 100, count);
    }
}

/* Compares ASCII case-insensitively; the delimiter names are all ASCII. */
static bool equals_ignore_case(const char *left, const char *right)
{
    for (; *left != '\0' && *right != '\0'; left++, right++) {
        char a = *left;
        char b = *right;
        if (a >= 'A' && a <= 'Z') {
            a = (char)(a - 'A' + 'a');
        }
        if (b >= 'A' && b <= 'Z') {
            b = (char)(b - 'A' + 'a');
        }
        if (a != b) {
            return false;
        }
    }
    return *left == '\0' && *right == '\0';
}

/* Turns the value of --delimiter into one code point. */

bool ca_parse_delimiter(const char *raw, uint32_t *delimiter, char *message,
                            size_t message_len)
{
    ca_text text;
    size_t bad_offset = 0;
    uint32_t point;

    if (equals_ignore_case(raw, "tab") || strcmp(raw, "\\t") == 0) {
        *delimiter = '\t';
        return true;
    }
    if (equals_ignore_case(raw, "comma")) {
        *delimiter = ',';
        return true;
    }
    if (equals_ignore_case(raw, "semicolon")) {
        *delimiter = ';';
        return true;
    }
    if (equals_ignore_case(raw, "pipe")) {
        *delimiter = '|';
        return true;
    }

    if (ca_text_decode((const unsigned char *)raw, strlen(raw), &text, &bad_offset) != CA_OK) {
        set_message(message, message_len, "delimiter must be a printable ASCII character.");
        return false;
    }
    if (text.length != 1) {
        snprintf(message, message_len, "delimiter must be exactly one character, got '%s'.", raw);
        ca_text_free(&text);
        return false;
    }
    point = text.code_points[0];
    ca_text_free(&text);

    if (point < 0x20 || point > 0x7E) {
        set_message(message, message_len, "delimiter must be a printable ASCII character.");
        return false;
    }
    if (point == (uint32_t)'"') {
        set_message(message, message_len, "the delimiter cannot be a double quote.");
        return false;
    }
    *delimiter = point;
    return true;
}


/* ------------------------------------------------------------------------- */
/* Parsing                                                                   */
/* ------------------------------------------------------------------------- */

#define CA_QUOTE 0x22u
#define CA_CARRIAGE_RETURN 0x0Du
#define CA_LINE_FEED 0x0Au
#define CA_BYTE_ORDER_MARK 0xFEFFu

typedef struct {
    const uint32_t *points;
    size_t length;
    size_t index;
    size_t line;
    size_t column;
    uint32_t delimiter;
} ca_parser;

/** A growable list of strings, used for the fields of one record. */
typedef struct {
    char **items;
    size_t length;
    size_t capacity;
} ca_strings;

static void strings_free(ca_strings *list)
{
    size_t index;
    for (index = 0; index < list->length; index++) {
        free(list->items[index]);
    }
    free(list->items);
    list->items = NULL;
    list->length = 0;
    list->capacity = 0;
}

static ca_status strings_push(ca_strings *list, char *item)
{
    if (list->length == list->capacity) {
        size_t grown_capacity = list->capacity == 0 ? 8 : list->capacity * 2;
        char **grown = realloc(list->items, grown_capacity * sizeof *grown);
        if (grown == NULL) {
            return CA_ERR_NO_MEMORY;
        }
        list->items = grown;
        list->capacity = grown_capacity;
    }
    list->items[list->length++] = item;
    return CA_OK;
}

static bool is_terminator(uint32_t point)
{
    return point == CA_CARRIAGE_RETURN || point == CA_LINE_FEED;
}

/**
 * Consumes one character, or a CRLF pair as a single line break, and appends
 * what it consumed to @p sink when that is not NULL.
 */
static ca_status take_unit(ca_parser *parser, ca_buffer *sink)
{
    uint32_t point;

    if (parser->points[parser->index] == CA_CARRIAGE_RETURN &&
        parser->index + 1 < parser->length &&
        parser->points[parser->index + 1] == CA_LINE_FEED) {
        parser->index += 2;
        parser->line += 1;
        parser->column = 1;
        if (sink != NULL) {
            return ca_buffer_append(sink, "\r\n");
        }
        return CA_OK;
    }

    point = parser->points[parser->index++];
    if (is_terminator(point)) {
        parser->line += 1;
        parser->column = 1;
    } else {
        parser->column += 1;
    }
    if (sink != NULL) {
        return ca_buffer_append_code_point(sink, point);
    }
    return CA_OK;
}

static ca_status parse_unquoted_field(ca_parser *parser, char **out, char *message,
                                      size_t message_len)
{
    ca_buffer field;

    ca_buffer_init(&field);
    while (parser->index < parser->length) {
        uint32_t point = parser->points[parser->index];

        if (point == parser->delimiter || is_terminator(point)) {
            break;
        }
        if (point == CA_QUOTE) {
            if (message != NULL && message_len > 0) {
                snprintf(message, message_len, "line %zu, column %zu: quote in unquoted field.",
                         parser->line, parser->column);
            }
            ca_buffer_free(&field);
            return CA_ERR_CSV;
        }
        if (ca_buffer_append_code_point(&field, point) != CA_OK) {
            ca_buffer_free(&field);
            return CA_ERR_NO_MEMORY;
        }
        parser->index += 1;
        parser->column += 1;
    }

    *out = buffer_take(&field);
    return *out == NULL ? CA_ERR_NO_MEMORY : CA_OK;
}

static ca_status parse_quoted_field(ca_parser *parser, char **out, char *message,
                                    size_t message_len)
{
    size_t open_line = parser->line;
    size_t open_column = parser->column;
    ca_buffer field;

    ca_buffer_init(&field);
    parser->index += 1; /* the opening quote */
    parser->column += 1;

    for (;;) {
        if (parser->index >= parser->length) {
            if (message != NULL && message_len > 0) {
                snprintf(message, message_len, "line %zu, column %zu: unterminated quoted field.",
                         open_line, open_column);
            }
            ca_buffer_free(&field);
            return CA_ERR_CSV;
        }
        if (parser->points[parser->index] != CA_QUOTE) {
            if (take_unit(parser, &field) != CA_OK) {
                ca_buffer_free(&field);
                return CA_ERR_NO_MEMORY;
            }
            continue;
        }

        parser->index += 1;
        parser->column += 1;
        if (parser->index < parser->length && parser->points[parser->index] == CA_QUOTE) {
            parser->index += 1;
            parser->column += 1;
            if (ca_buffer_append_char(&field, '"') != CA_OK) {
                ca_buffer_free(&field);
                return CA_ERR_NO_MEMORY;
            }
            continue;
        }

        if (parser->index < parser->length) {
            uint32_t following = parser->points[parser->index];
            if (following != parser->delimiter && !is_terminator(following)) {
                if (message != NULL && message_len > 0) {
                    snprintf(message, message_len,
                             "line %zu, column %zu: unexpected character after closing quote.",
                             parser->line, parser->column);
                }
                ca_buffer_free(&field);
                return CA_ERR_CSV;
            }
        }

        *out = buffer_take(&field);
        return *out == NULL ? CA_ERR_NO_MEMORY : CA_OK;
    }
}

static ca_status parse_record(ca_parser *parser, ca_strings *fields, char *message,
                              size_t message_len)
{
    for (;;) {
        char *field = NULL;
        ca_status status;

        if (parser->index < parser->length && parser->points[parser->index] == CA_QUOTE) {
            status = parse_quoted_field(parser, &field, message, message_len);
        } else {
            status = parse_unquoted_field(parser, &field, message, message_len);
        }
        if (status != CA_OK) {
            return status;
        }
        if (strings_push(fields, field) != CA_OK) {
            free(field);
            return CA_ERR_NO_MEMORY;
        }

        if (parser->index >= parser->length) {
            return CA_OK;
        }
        {
            uint32_t current = parser->points[parser->index];
            status = take_unit(parser, NULL);
            if (status != CA_OK) {
                return status;
            }
            if (current != parser->delimiter) {
                return CA_OK;
            }
        }
    }
}

static ca_status validate_header(const ca_strings *header, char *message, size_t message_len)
{
    size_t index;
    size_t earlier;

    for (index = 0; index < header->length; index++) {
        if (header->items[index][0] == '\0') {
            if (message != NULL && message_len > 0) {
                snprintf(message, message_len, "empty column name in header (column %zu).",
                         index + 1);
            }
            return CA_ERR_CSV;
        }
        for (earlier = 0; earlier < index; earlier++) {
            if (strcmp(header->items[index], header->items[earlier]) == 0) {
                if (message != NULL && message_len > 0) {
                    snprintf(message, message_len,
                             "duplicate column name '%s' (columns %zu and %zu).",
                             header->items[index], earlier + 1, index + 1);
                }
                return CA_ERR_CSV;
            }
        }
    }
    return CA_OK;
}

ca_status ca_csv_parse(const ca_text *text, uint32_t delimiter, ca_table *out,
                       char *message, size_t message_len)
{
    ca_parser parser;
    ca_strings header = {NULL, 0, 0};
    size_t capacity = 0;
    ca_status status;

    if (text == NULL || out == NULL) {
        return CA_ERR_ARGUMENT;
    }
    out->header = NULL;
    out->width = 0;
    out->cells = NULL;
    out->rows = 0;

    parser.points = text->code_points;
    parser.length = text->length;
    parser.index = 0;
    parser.line = 1;
    parser.column = 1;
    parser.delimiter = delimiter;

    /* A leading byte-order mark is dropped: Excel writes one, and a header
     * called U+FEFF + "id" would be a column nobody can name. */
    if (parser.length > 0 && parser.points[0] == CA_BYTE_ORDER_MARK) {
        parser.index = 1;
    }
    if (parser.index >= parser.length) {
        set_message(message, message_len, "input is empty: no header row.");
        return CA_ERR_CSV;
    }

    status = parse_record(&parser, &header, message, message_len);
    if (status != CA_OK) {
        strings_free(&header);
        return status;
    }
    status = validate_header(&header, message, message_len);
    if (status != CA_OK) {
        strings_free(&header);
        return status;
    }

    out->header = header.items;
    out->width = header.length;

    while (parser.index < parser.length) {
        ca_strings record = {NULL, 0, 0};
        size_t start_line = parser.line;

        status = parse_record(&parser, &record, message, message_len);
        if (status != CA_OK) {
            strings_free(&record);
            ca_table_free(out);
            return status;
        }
        if (record.length != out->width) {
            if (message != NULL && message_len > 0) {
                snprintf(message, message_len,
                         "line %zu: this record has %zu %s, but the header has %zu.",
                         start_line, record.length, record.length == 1 ? "field" : "fields",
                         out->width);
            }
            strings_free(&record);
            ca_table_free(out);
            return CA_ERR_CSV;
        }

        if (out->rows == capacity) {
            size_t grown_capacity = capacity == 0 ? 8 : capacity * 2;
            char **grown;
            if (grown_capacity > SIZE_MAX / out->width) {
                strings_free(&record);
                ca_table_free(out);
                return CA_ERR_NO_MEMORY;
            }
            grown = realloc(out->cells, grown_capacity * out->width * sizeof *grown);
            if (grown == NULL) {
                strings_free(&record);
                ca_table_free(out);
                return CA_ERR_NO_MEMORY;
            }
            out->cells = grown;
            capacity = grown_capacity;
        }

        memcpy(out->cells + out->rows * out->width, record.items,
               record.length * sizeof *record.items);
        out->rows += 1;
        free(record.items); /* the strings themselves now belong to the table */
    }

    return CA_OK;
}

void ca_table_free(ca_table *table)
{
    size_t index;
    size_t total;

    if (table == NULL) {
        return;
    }
    for (index = 0; index < table->width; index++) {
        free(table->header[index]);
    }
    free(table->header);

    total = table->rows * table->width;
    for (index = 0; index < total; index++) {
        free(table->cells[index]);
    }
    free(table->cells);

    table->header = NULL;
    table->width = 0;
    table->cells = NULL;
    table->rows = 0;
}

/* ------------------------------------------------------------------------- */
/* Profiling                                                                 */
/* ------------------------------------------------------------------------- */

static int compare_strings(const void *left, const void *right)
{
    const char *const *first = left;
    const char *const *second = right;
    return strcmp(*first, *second);
}

static int compare_int64(const void *left, const void *right)
{
    int64_t first = *(const int64_t *)left;
    int64_t second = *(const int64_t *)right;
    return (first > second) - (first < second);
}

const char *ca_kind_name(ca_kind kind)
{
    switch (kind) {
    case CA_KIND_INTEGER:
        return "integer";
    case CA_KIND_DECIMAL:
        return "decimal";
    case CA_KIND_TEXT:
        return "text";
    case CA_KIND_EMPTY:
        break;
    }
    return "empty";
}

/* Counts distinct strings among @p count pointers, sorting them in place. */
static size_t distinct_strings(char **items, size_t count)
{
    size_t distinct = 0;
    size_t index;

    if (count == 0) {
        return 0;
    }
    qsort(items, count, sizeof *items, compare_strings);
    distinct = 1;
    for (index = 1; index < count; index++) {
        if (strcmp(items[index - 1], items[index]) != 0) {
            distinct++;
        }
    }
    return distinct;
}

static size_t distinct_numbers(int64_t *values, size_t count)
{
    size_t distinct = 0;
    size_t index;

    if (count == 0) {
        return 0;
    }
    qsort(values, count, sizeof *values, compare_int64);
    distinct = 1;
    for (index = 1; index < count; index++) {
        if (values[index - 1] != values[index]) {
            distinct++;
        }
    }
    return distinct;
}

static ca_status profile_column(const ca_table *table, size_t index, ca_column *out,
                                char *message, size_t message_len)
{
    size_t rows = table->rows;
    size_t row;
    size_t count = 0;
    int64_t *values;
    size_t parsed_count = 0;
    bool all_integers = true;
    bool all_decimals = true;

    out->name = table->header[index];
    out->kind = CA_KIND_EMPTY;
    out->count = 0;
    out->empty = 0;
    out->distinct = 0;
    out->has_numbers = false;
    out->minimum = 0;
    out->maximum = 0;
    out->total = 0;
    out->mean_hundredths = 0;

    for (row = 0; row < rows; row++) {
        if (table->cells[row * table->width + index][0] != '\0') {
            count++;
        }
    }
    out->count = count;
    out->empty = rows - count;

    if (count == 0) {
        return CA_OK;
    }

    values = malloc(count * sizeof *values);
    if (values == NULL) {
        return CA_ERR_NO_MEMORY;
    }

    for (row = 0; row < rows; row++) {
        const char *value = table->cells[row * table->width + index];
        int64_t parsed;
        if (*value == '\0') {
            continue;
        }
        if (ca_parse_integer(value, &parsed)) {
            values[parsed_count++] = parsed;
        } else {
            all_integers = false;
            break;
        }
    }

    if (!all_integers) {
        parsed_count = 0;
        for (row = 0; row < rows; row++) {
            const char *value = table->cells[row * table->width + index];
            int64_t parsed;
            if (*value == '\0') {
                continue;
            }
            if (!ca_parse_decimal(value, &parsed)) {
                all_decimals = false;
                break;
            }
            values[parsed_count++] = parsed;
        }
    }

    if (!all_integers && !all_decimals) {
        char **texts = malloc(count * sizeof *texts);
        size_t written = 0;
        free(values);
        if (texts == NULL) {
            return CA_ERR_NO_MEMORY;
        }
        for (row = 0; row < rows; row++) {
            const char *value = table->cells[row * table->width + index];
            if (*value != '\0') {
                texts[written++] = (char *)value;
            }
        }
        out->kind = CA_KIND_TEXT;
        out->distinct = distinct_strings(texts, written);
        free(texts);
        return CA_OK;
    }

    {
        int64_t total = 0;
        int64_t minimum = values[0];
        int64_t maximum = values[0];
        int64_t *sorted;
        size_t position;

        for (position = 0; position < count; position++) {
            int64_t value = values[position];
            if ((value > 0 && total > INT64_MAX - value) ||
                (value < 0 && total < INT64_MIN - value)) {
                if (message != NULL && message_len > 0) {
                    snprintf(message, message_len,
                             "column '%s': the sum does not fit in a 64-bit integer.",
                             table->header[index]);
                }
                free(values);
                return CA_ERR_RANGE;
            }
            total += value;
            if (value < minimum) {
                minimum = value;
            }
            if (value > maximum) {
                maximum = value;
            }
        }

        sorted = malloc(count * sizeof *sorted);
        if (sorted == NULL) {
            free(values);
            return CA_ERR_NO_MEMORY;
        }
        memcpy(sorted, values, count * sizeof *sorted);

        out->kind = all_integers ? CA_KIND_INTEGER : CA_KIND_DECIMAL;
        out->distinct = distinct_numbers(sorted, count);
        out->has_numbers = true;
        out->minimum = minimum;
        out->maximum = maximum;
        out->total = total;
        out->mean_hundredths = ca_mean_hundredths(total, count, !all_integers);
        free(sorted);
        free(values);
    }

    return CA_OK;
}

ca_status ca_profile_table(const ca_table *table, const char *source, uint32_t delimiter,
                           bool include_stats, ca_profile *out, char *message,
                           size_t message_len)
{
    size_t index;
    ca_status status;

    if (table == NULL || out == NULL) {
        return CA_ERR_ARGUMENT;
    }
    out->source = source;
    out->delimiter = delimiter;
    out->rows = table->rows;
    out->include_stats = include_stats;
    out->columns = NULL;
    out->width = table->width;

    if (table->width == 0) {
        return CA_OK;
    }

    out->columns = malloc(table->width * sizeof *out->columns);
    if (out->columns == NULL) {
        return CA_ERR_NO_MEMORY;
    }

    for (index = 0; index < table->width; index++) {
        status = profile_column(table, index, &out->columns[index], message, message_len);
        if (status != CA_OK) {
            ca_profile_free(out);
            return status;
        }
    }
    return CA_OK;
}

void ca_profile_free(ca_profile *profile)
{
    if (profile == NULL) {
        return;
    }
    free(profile->columns);
    profile->columns = NULL;
    profile->width = 0;
    profile->rows = 0;
    profile->source = NULL;
}

/* ------------------------------------------------------------------------- */
/* Rendering                                                                 */
/* ------------------------------------------------------------------------- */

#define SUMMARY_LABEL_WIDTH 10

static ca_status append_padded(ca_buffer *line, const char *text, size_t width,
                               bool right_aligned)
{
    size_t text_width = ca_code_point_length(text);
    size_t padding = width > text_width ? width - text_width : 0;
    size_t index;
    ca_status status;

    if (right_aligned) {
        for (index = 0; index < padding; index++) {
            status = ca_buffer_append_char(line, ' ');
            if (status != CA_OK) {
                return status;
            }
        }
    }
    status = ca_buffer_append(line, text);
    if (status != CA_OK) {
        return status;
    }
    if (!right_aligned) {
        for (index = 0; index < padding; index++) {
            status = ca_buffer_append_char(line, ' ');
            if (status != CA_OK) {
                return status;
            }
        }
    }
    return CA_OK;
}

/* Appends @p line to @p out without its trailing spaces, then a newline. */
static ca_status append_line(ca_buffer *out, ca_buffer *line)
{
    size_t end = line->length;
    ca_status status;

    while (end > 0 && line->data[end - 1] == ' ') {
        end--;
    }
    status = ca_buffer_append_n(out, line->data, end);
    if (status != CA_OK) {
        return status;
    }
    return ca_buffer_append_char(out, '\n');
}

static ca_status append_summary(ca_buffer *out, const char *label, const char *value)
{
    ca_status status = append_padded(out, label, SUMMARY_LABEL_WIDTH, false);

    if (status != CA_OK) {
        return status;
    }
    status = ca_buffer_append_char(out, ' ');
    if (status != CA_OK) {
        return status;
    }
    status = ca_buffer_append(out, value);
    if (status != CA_OK) {
        return status;
    }
    return ca_buffer_append_char(out, '\n');
}

/* Renders one table cell; @p scratch holds a number between calls. */
static const char *column_cell(const ca_column *column, size_t position,
                               bool include_stats, char *scratch, size_t scratch_len)
{
    switch (position) {
    case 0:
        return column->name;
    case 1:
        return ca_kind_name(column->kind);
    case 2:
        snprintf(scratch, scratch_len, "%zu", column->count);
        return scratch;
    case 3:
        snprintf(scratch, scratch_len, "%zu", column->empty);
        return scratch;
    case 4:
        snprintf(scratch, scratch_len, "%zu", column->distinct);
        return scratch;
    default:
        break;
    }

    if (!include_stats || !column->has_numbers) {
        return "-";
    }
    switch (position) {
    case 5:
        ca_format_value(column->minimum, column->kind == CA_KIND_DECIMAL, scratch, scratch_len);
        return scratch;
    case 6:
        ca_format_value(column->maximum, column->kind == CA_KIND_DECIMAL, scratch, scratch_len);
        return scratch;
    case 7:
        ca_format_value(column->total, column->kind == CA_KIND_DECIMAL, scratch, scratch_len);
        return scratch;
    default:
        ca_format_hundredths(column->mean_hundredths, scratch, scratch_len);
        return scratch;
    }
}

static bool is_right_aligned(size_t position, bool include_stats)
{
    if (position >= 2 && position <= 4) {
        return true;
    }
    return include_stats && position >= 5 && position <= 8;
}

static const char *delimiter_label(uint32_t delimiter)
{
    if (delimiter == (uint32_t)'\t') {
        return "\\t";
    }
    if (delimiter == (uint32_t)' ') {
        return "space";
    }
    return NULL; /* the caller encodes the code point */
}

ca_status ca_render_text(const ca_profile *profile, ca_buffer *out)
{
    static const char *LABELS[9] = {"column", "type", "count", "empty", "distinct",
                                    "min",    "max",  "sum",   "mean"};
    size_t table_columns = profile->include_stats ? 9 : 5;
    size_t widths[9] = {0};
    char scratch[64];
    char delimiter_text[8];
    size_t index;
    size_t row;
    ca_buffer line;
    ca_status status;

    if (profile == NULL || out == NULL) {
        return CA_ERR_ARGUMENT;
    }

    {
        const char *label = delimiter_label(profile->delimiter);
        if (label == NULL) {
            size_t written = encode_utf8(profile->delimiter, delimiter_text);
            delimiter_text[written] = '\0';
            label = delimiter_text;
        }
        status = append_summary(out, "input", profile->source);
        if (status == CA_OK) {
            status = append_summary(out, "delimiter", label);
        }
        if (status == CA_OK) {
            snprintf(scratch, sizeof scratch, "%zu", profile->rows);
            status = append_summary(out, "rows", scratch);
        }
        if (status == CA_OK) {
            snprintf(scratch, sizeof scratch, "%zu", profile->width);
            status = append_summary(out, "columns", scratch);
        }
        if (status != CA_OK) {
            return status;
        }
        status = ca_buffer_append_char(out, '\n');
        if (status != CA_OK) {
            return status;
        }
    }

    for (index = 0; index < table_columns; index++) {
        widths[index] = ca_code_point_length(LABELS[index]);
    }
    for (index = 0; index < profile->width; index++) {
        size_t position;
        for (position = 0; position < table_columns; position++) {
            const char *cell =
                column_cell(&profile->columns[index], position, profile->include_stats,
                            scratch, sizeof scratch);
            size_t width = ca_code_point_length(cell);
            if (width > widths[position]) {
                widths[position] = width;
            }
        }
    }

    ca_buffer_init(&line);

    for (row = 0; row <= profile->width; row++) {
        line.length = 0;
        if (line.data != NULL) {
            line.data[0] = '\0';
        }
        for (index = 0; index < table_columns; index++) {
            const char *cell;
            if (index > 0) {
                status = ca_buffer_append_n(&line, "  ", 2);
                if (status != CA_OK) {
                    ca_buffer_free(&line);
                    return status;
                }
            }
            cell = row == 0 ? LABELS[index]
                            : column_cell(&profile->columns[row - 1], index,
                                          profile->include_stats, scratch, sizeof scratch);
            status = append_padded(&line, cell, widths[index],
                                   is_right_aligned(index, profile->include_stats));
            if (status != CA_OK) {
                ca_buffer_free(&line);
                return status;
            }
        }
        status = append_line(out, &line);
        if (status != CA_OK) {
            ca_buffer_free(&line);
            return status;
        }
    }

    ca_buffer_free(&line);
    return CA_OK;
}

ca_status ca_json_string(ca_buffer *out, const char *text)
{
    const unsigned char *cursor = (const unsigned char *)text;
    ca_status status = ca_buffer_append_char(out, '"');

    if (status != CA_OK) {
        return status;
    }
    for (; *cursor != '\0'; cursor++) {
        unsigned char byte = *cursor;
        if (byte == '"') {
            status = ca_buffer_append(out, "\\\"");
        } else if (byte == '\\') {
            status = ca_buffer_append(out, "\\\\");
        } else if (byte == '\n') {
            status = ca_buffer_append(out, "\\n");
        } else if (byte == '\r') {
            status = ca_buffer_append(out, "\\r");
        } else if (byte == '\t') {
            status = ca_buffer_append(out, "\\t");
        } else if (byte == '\b') {
            status = ca_buffer_append(out, "\\b");
        } else if (byte == '\f') {
            status = ca_buffer_append(out, "\\f");
        } else if (byte < 0x20) {
            char escape[8];
            snprintf(escape, sizeof escape, "\\u%04x", (unsigned int)byte);
            status = ca_buffer_append(out, escape);
        } else {
            status = ca_buffer_append_char(out, (char)byte);
        }
        if (status != CA_OK) {
            return status;
        }
    }
    return ca_buffer_append_char(out, '"');
}

static ca_status append_json_number(ca_buffer *out, size_t value)
{
    char text[32];
    snprintf(text, sizeof text, "%zu", value);
    return ca_buffer_append(out, text);
}

static ca_status append_json_column(ca_buffer *out, const ca_column *column,
                                    bool include_stats)
{
    char scratch[64];
    ca_status status;

    status = ca_buffer_append(out, "{\"name\": ");
    if (status == CA_OK) {
        status = ca_json_string(out, column->name);
    }
    if (status == CA_OK) {
        status = ca_buffer_append(out, ", \"type\": ");
    }
    if (status == CA_OK) {
        status = ca_json_string(out, ca_kind_name(column->kind));
    }
    if (status == CA_OK) {
        status = ca_buffer_append(out, ", \"count\": ");
    }
    if (status == CA_OK) {
        status = append_json_number(out, column->count);
    }
    if (status == CA_OK) {
        status = ca_buffer_append(out, ", \"empty\": ");
    }
    if (status == CA_OK) {
        status = append_json_number(out, column->empty);
    }
    if (status == CA_OK) {
        status = ca_buffer_append(out, ", \"distinct\": ");
    }
    if (status == CA_OK) {
        status = append_json_number(out, column->distinct);
    }

    if (include_stats && column->has_numbers) {
        bool decimal = column->kind == CA_KIND_DECIMAL;

        if (status == CA_OK) {
            status = ca_buffer_append(out, ", \"min\": ");
        }
        if (status == CA_OK) {
            ca_format_value(column->minimum, decimal, scratch, sizeof scratch);
            status = ca_buffer_append(out, scratch);
        }
        if (status == CA_OK) {
            status = ca_buffer_append(out, ", \"max\": ");
        }
        if (status == CA_OK) {
            ca_format_value(column->maximum, decimal, scratch, sizeof scratch);
            status = ca_buffer_append(out, scratch);
        }
        if (status == CA_OK) {
            status = ca_buffer_append(out, ", \"sum\": ");
        }
        if (status == CA_OK) {
            ca_format_value(column->total, decimal, scratch, sizeof scratch);
            status = ca_buffer_append(out, scratch);
        }
        if (status == CA_OK) {
            status = ca_buffer_append(out, ", \"mean\": ");
        }
        if (status == CA_OK) {
            ca_format_hundredths(column->mean_hundredths, scratch, sizeof scratch);
            status = ca_buffer_append(out, scratch);
        }
    }

    if (status == CA_OK) {
        status = ca_buffer_append_char(out, '}');
    }
    return status;
}

ca_status ca_render_json(const ca_profile *profile, ca_buffer *out)
{
    size_t index;
    ca_status status;

    if (profile == NULL || out == NULL) {
        return CA_ERR_ARGUMENT;
    }

    status = ca_buffer_append(out, "{\n  \"input\": ");
    if (status == CA_OK) {
        status = ca_json_string(out, profile->source);
    }
    if (status == CA_OK) {
        status = ca_buffer_append(out, ",\n  \"delimiter\": ");
    }
    if (status == CA_OK) {
        char delimiter_text[8];
        size_t written = encode_utf8(profile->delimiter, delimiter_text);
        delimiter_text[written] = '\0';
        status = ca_json_string(out, delimiter_text);
    }
    if (status == CA_OK) {
        status = ca_buffer_append(out, ",\n  \"rows\": ");
    }
    if (status == CA_OK) {
        status = append_json_number(out, profile->rows);
    }
    if (status == CA_OK) {
        status = ca_buffer_append(out, ",\n  \"columns\": ");
    }
    if (status == CA_OK) {
        status = append_json_number(out, profile->width);
    }
    if (status == CA_OK) {
        status = ca_buffer_append(out, profile->include_stats ? ",\n  \"stats\": true"
                                                              : ",\n  \"stats\": false");
    }
    if (status == CA_OK) {
        status = ca_buffer_append(out, ",\n  \"columnProfiles\": [\n");
    }

    for (index = 0; status == CA_OK && index < profile->width; index++) {
        status = ca_buffer_append(out, "    ");
        if (status == CA_OK) {
            status = append_json_column(out, &profile->columns[index], profile->include_stats);
        }
        if (status == CA_OK && index + 1 < profile->width) {
            status = ca_buffer_append_char(out, ',');
        }
        if (status == CA_OK) {
            status = ca_buffer_append_char(out, '\n');
        }
    }

    if (status == CA_OK) {
        status = ca_buffer_append(out, "  ]\n}\n");
    }
    return status;
}
