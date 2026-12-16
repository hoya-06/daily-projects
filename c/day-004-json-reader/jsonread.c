#include "jsonread.h"

#include <stdarg.h>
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

/* ------------------------------------------------------------------------- */
/* Decoding                                                                  */
/* ------------------------------------------------------------------------- */

jr_status jr_text_decode(const unsigned char *data, size_t length, jr_text *out,
                         size_t *bad_offset)
{
    uint32_t *code_points;
    size_t index = 0;
    size_t count = 0;

    if (out == NULL || (data == NULL && length > 0)) {
        return JR_ERR_ARGUMENT;
    }
    out->code_points = NULL;
    out->length = 0;
    if (length == 0) {
        return JR_OK;
    }

    /* UTF-8 never decodes to more code points than it has bytes. */
    code_points = malloc(length * sizeof *code_points);
    if (code_points == NULL) {
        return JR_ERR_NO_MEMORY;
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
    return JR_OK;

invalid:
    free(code_points);
    if (bad_offset != NULL) {
        *bad_offset = index;
    }
    return JR_ERR_INVALID_UTF8;
}

void jr_text_free(jr_text *text)
{
    if (text == NULL) {
        return;
    }
    free(text->code_points);
    text->code_points = NULL;
    text->length = 0;
}

size_t jr_utf8_length(const char *text, size_t length)
{
    size_t count = 0;
    size_t index;

    for (index = 0; index < length; index++) {
        if (((unsigned char)text[index] & 0xC0) != 0x80) {
            count++;
        }
    }
    return count;
}

/* ------------------------------------------------------------------------- */
/* Buffers                                                                   */
/* ------------------------------------------------------------------------- */

#define JR_BUFFER_MIN_CAPACITY 64

void jr_buffer_init(jr_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void jr_buffer_free(jr_buffer *buffer)
{
    if (buffer == NULL) {
        return;
    }
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static jr_status buffer_reserve(jr_buffer *buffer, size_t extra)
{
    size_t needed;
    size_t capacity;
    char *grown;

    if (extra > SIZE_MAX - buffer->length - 1) {
        return JR_ERR_NO_MEMORY;
    }
    needed = buffer->length + extra + 1;
    if (needed <= buffer->capacity) {
        return JR_OK;
    }

    capacity = buffer->capacity == 0 ? JR_BUFFER_MIN_CAPACITY : buffer->capacity;
    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2) {
            capacity = needed;
            break;
        }
        capacity *= 2;
    }

    grown = realloc(buffer->data, capacity);
    if (grown == NULL) {
        return JR_ERR_NO_MEMORY;
    }
    buffer->data = grown;
    buffer->capacity = capacity;
    return JR_OK;
}

jr_status jr_buffer_append_n(jr_buffer *buffer, const char *text, size_t length)
{
    jr_status status = buffer_reserve(buffer, length);

    if (status != JR_OK) {
        return status;
    }
    if (length > 0) {
        memcpy(buffer->data + buffer->length, text, length);
    }
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return JR_OK;
}

jr_status jr_buffer_append(jr_buffer *buffer, const char *text)
{
    return jr_buffer_append_n(buffer, text, strlen(text));
}

jr_status jr_buffer_append_char(jr_buffer *buffer, char ch)
{
    return jr_buffer_append_n(buffer, &ch, 1);
}

jr_status jr_buffer_append_code_point(jr_buffer *buffer, uint32_t code_point)
{
    char encoded[4];
    size_t length = encode_utf8(code_point, encoded);

    return jr_buffer_append_n(buffer, encoded, length);
}

/* Takes the text out of @p buffer, leaving the buffer empty. */
static char *buffer_take(jr_buffer *buffer, size_t *length)
{
    char *text = buffer->data;

    if (text == NULL) {
        text = malloc(1);
        if (text == NULL) {
            return NULL;
        }
        text[0] = '\0';
    }
    if (length != NULL) {
        *length = buffer->length;
    }
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
    return text;
}

jr_status jr_buffer_append_json_string(jr_buffer *out, const char *text, size_t length)
{
    size_t index;
    jr_status status;

    status = jr_buffer_append_char(out, '"');
    if (status != JR_OK) {
        return status;
    }
    for (index = 0; index < length; index++) {
        unsigned char ch = (unsigned char)text[index];
        switch (ch) {
            case '"':
                status = jr_buffer_append(out, "\\\"");
                break;
            case '\\':
                status = jr_buffer_append(out, "\\\\");
                break;
            case '\n':
                status = jr_buffer_append(out, "\\n");
                break;
            case '\r':
                status = jr_buffer_append(out, "\\r");
                break;
            case '\t':
                status = jr_buffer_append(out, "\\t");
                break;
            case '\b':
                status = jr_buffer_append(out, "\\b");
                break;
            case '\f':
                status = jr_buffer_append(out, "\\f");
                break;
            default:
                if (ch < 0x20) {
                    char escape[7];
                    snprintf(escape, sizeof escape, "\\u%04x", (unsigned)ch);
                    status = jr_buffer_append(out, escape);
                } else {
                    status = jr_buffer_append_char(out, (char)ch);
                }
                break;
        }
        if (status != JR_OK) {
            return status;
        }
    }
    return jr_buffer_append_char(out, '"');
}

/* ------------------------------------------------------------------------- */
/* Node model                                                                */
/* ------------------------------------------------------------------------- */

static const char *const JR_KIND_NAMES[6] = {
    "object", "array", "string", "number", "boolean", "null"
};

const char *jr_kind_name(jr_kind kind)
{
    return JR_KIND_NAMES[(int)kind];
}

void jr_node_free(jr_node *node)
{
    size_t index;

    if (node == NULL) {
        return;
    }
    switch (node->kind) {
        case JR_NUMBER:
            free(node->as.number.literal);
            break;
        case JR_STRING:
            free(node->as.string.data);
            break;
        case JR_ARRAY:
            for (index = 0; index < node->as.array.count; index++) {
                jr_node_free(node->as.array.items[index]);
            }
            free(node->as.array.items);
            break;
        case JR_OBJECT:
            for (index = 0; index < node->as.object.count; index++) {
                free(node->as.object.members[index].key);
                jr_node_free(node->as.object.members[index].value);
            }
            free(node->as.object.members);
            break;
        default:
            break;
    }
    free(node);
}

static jr_node *node_new(jr_kind kind)
{
    jr_node *node = calloc(1, sizeof *node);

    if (node != NULL) {
        node->kind = kind;
    }
    return node;
}

/* ------------------------------------------------------------------------- */
/* Numbers                                                                   */
/* ------------------------------------------------------------------------- */

typedef struct {
    int sign;       /* -1, 0 or 1 */
    char *digits;   /* normalized decimal digits, NULL when sign is 0 */
    size_t length;
} decimal;

static void decimal_init(decimal *value)
{
    value->sign = 0;
    value->digits = NULL;
    value->length = 0;
}

static void decimal_free(decimal *value)
{
    free(value->digits);
    decimal_init(value);
}

static int compare_unsigned(const char *a, size_t alen, const char *b, size_t blen)
{
    int order;

    if (alen != blen) {
        return alen < blen ? -1 : 1;
    }
    if (alen == 0) {
        return 0;
    }
    order = memcmp(a, b, alen);
    return order == 0 ? 0 : (order < 0 ? -1 : 1);
}

static char *add_unsigned(const char *a, size_t alen, const char *b, size_t blen,
                          size_t *out_len)
{
    size_t width = alen > blen ? alen : blen;
    char *raw = malloc(width + 2);
    size_t i = alen;
    size_t j = blen;
    size_t pos = width + 1;
    int carry = 0;

    if (raw == NULL) {
        return NULL;
    }
    raw[pos] = '\0';
    do {
        int total = carry;
        if (i > 0) {
            total += a[--i] - '0';
        }
        if (j > 0) {
            total += b[--j] - '0';
        }
        raw[--pos] = (char)('0' + total % 10);
        carry = total / 10;
    } while (i > 0 || j > 0 || carry != 0);

    while (pos < width + 1 && raw[pos] == '0') {
        pos++;
    }
    {
        size_t len = (width + 1) - pos;
        if (len == 0) {
            raw[0] = '\0';
            *out_len = 0;
            return raw;
        }
        memmove(raw, raw + pos, len);
        raw[len] = '\0';
        *out_len = len;
        return raw;
    }
}

static char *subtract_unsigned(const char *a, size_t alen, const char *b, size_t blen,
                               size_t *out_len)
{
    char *raw = malloc(alen + 1);
    size_t i = alen;
    size_t j = blen;
    int borrow = 0;
    size_t start;

    if (raw == NULL) {
        return NULL;
    }
    raw[alen] = '\0';
    while (i > 0) {
        int digit = (a[i - 1] - '0') - borrow;
        if (j > 0) {
            digit -= b[--j] - '0';
        }
        if (digit < 0) {
            digit += 10;
            borrow = 1;
        } else {
            borrow = 0;
        }
        raw[--i] = (char)('0' + digit);
    }
    start = 0;
    while (start < alen && raw[start] == '0') {
        start++;
    }
    {
        size_t len = alen - start;
        if (len == 0) {
            raw[0] = '\0';
            *out_len = 0;
            return raw;
        }
        memmove(raw, raw + start, len);
        raw[len] = '\0';
        *out_len = len;
        return raw;
    }
}

static jr_status decimal_from_digits(int sign, const char *digits, size_t length,
                                     decimal *out)
{
    char *copy;

    while (length > 0 && digits[0] == '0') {
        digits++;
        length--;
    }
    if (length == 0 || sign == 0) {
        decimal_init(out);
        return JR_OK;
    }
    copy = malloc(length + 1);
    if (copy == NULL) {
        return JR_ERR_NO_MEMORY;
    }
    memcpy(copy, digits, length);
    copy[length] = '\0';
    out->sign = sign;
    out->digits = copy;
    out->length = length;
    return JR_OK;
}

static jr_status decimal_from_int64(int64_t value, decimal *out)
{
    char buffer[32];
    uint64_t magnitude;
    int sign;

    if (value == 0) {
        decimal_init(out);
        return JR_OK;
    }
    sign = value < 0 ? -1 : 1;
    magnitude = value < 0 ? (uint64_t)(-(value + 1)) + 1 : (uint64_t)value;
    snprintf(buffer, sizeof buffer, "%llu", (unsigned long long)magnitude);
    return decimal_from_digits(sign, buffer, strlen(buffer), out);
}

static jr_status copy_decimal(const decimal *source, decimal *out)
{
    return decimal_from_digits(source->sign, source->digits == NULL ? "" : source->digits,
                               source->length, out);
}

static jr_status decimal_add(const decimal *a, const decimal *b, decimal *out)
{
    size_t length;
    char *digits;

    decimal_init(out);
    if (a->sign == 0) {
        return copy_decimal(b, out);
    }
    if (b->sign == 0) {
        return copy_decimal(a, out);
    }
    if (a->sign == b->sign) {
        digits = add_unsigned(a->digits, a->length, b->digits, b->length, &length);
        if (digits == NULL) {
            return JR_ERR_NO_MEMORY;
        }
        if (length == 0) {
            free(digits);
            decimal_init(out);
            return JR_OK;
        }
        out->sign = a->sign;
        out->digits = digits;
        out->length = length;
        return JR_OK;
    }

    {
        int order = compare_unsigned(a->digits, a->length, b->digits, b->length);
        if (order == 0) {
            decimal_init(out);
            return JR_OK;
        }
        if (order > 0) {
            digits = subtract_unsigned(a->digits, a->length, b->digits, b->length, &length);
            if (digits == NULL) {
                return JR_ERR_NO_MEMORY;
            }
            out->sign = a->sign;
        } else {
            digits = subtract_unsigned(b->digits, b->length, a->digits, a->length, &length);
            if (digits == NULL) {
                return JR_ERR_NO_MEMORY;
            }
            out->sign = b->sign;
        }
        if (length == 0) {
            free(digits);
            decimal_init(out);
            return JR_OK;
        }
        out->digits = digits;
        out->length = length;
        return JR_OK;
    }
}

static int decimal_compare(const decimal *a, const decimal *b)
{
    int order;

    if (a->sign != b->sign) {
        return a->sign < b->sign ? -1 : 1;
    }
    if (a->sign == 0) {
        return 0;
    }
    order = compare_unsigned(a->digits, a->length, b->digits, b->length);
    return a->sign > 0 ? order : -order;
}

typedef struct {
    int sign;
    char *digits; /* owned normalized mantissa digits */
    size_t length;
    decimal scale;
} decomposed;

static void decomposed_free(decomposed *value)
{
    free(value->digits);
    decimal_free(&value->scale);
    value->digits = NULL;
    value->length = 0;
    value->sign = 0;
}

static void decompose_number_zero(decomposed *out);

static jr_status decompose_number(const char *literal, decomposed *out)
{
    const char *body = literal;
    const char *body_end;
    const char *marker;
    const char *dot;
    const char *exponent_text;
    int sign = 1;
    int exponent_sign = 1;
    decimal exponent;
    decimal offset_value;
    decimal_init(&exponent);
    decimal_init(&offset_value);
    out->sign = 0;
    out->digits = NULL;
    out->length = 0;
    decimal_init(&out->scale);

    if (*body == '-') {
        sign = -1;
        body++;
    }
    marker = strchr(body, 'e');
    if (marker == NULL) {
        marker = strchr(body, 'E');
    }
    body_end = marker != NULL ? marker : body + strlen(body);

    if (marker != NULL) {
        jr_status status;
        exponent_text = marker + 1;
        if (*exponent_text == '-') {
            exponent_sign = -1;
            exponent_text++;
        } else if (*exponent_text == '+') {
            exponent_text++;
        }
        status = decimal_from_digits(exponent_sign, exponent_text, strlen(exponent_text),
                                     &exponent);
        if (status != JR_OK) {
            return status;
        }
    }

    dot = memchr(body, '.', (size_t)(body_end - body));
    {
        size_t integer_len = (dot != NULL ? (size_t)(dot - body) : (size_t)(body_end - body));
        size_t fraction_len = dot != NULL ? (size_t)(body_end - dot - 1) : 0;
        size_t raw_len = integer_len + fraction_len;
        char *raw = malloc(raw_len + 1);
        size_t start = 0;
        size_t end;
        size_t trailing;
        int64_t offset;
        jr_status status;

        if (raw == NULL) {
            decimal_free(&exponent);
            return JR_ERR_NO_MEMORY;
        }
        memcpy(raw, body, integer_len);
        if (fraction_len > 0) {
            memcpy(raw + integer_len, dot + 1, fraction_len);
        }
        raw[raw_len] = '\0';

        while (start < raw_len && raw[start] == '0') {
            start++;
        }
        end = raw_len;
        while (end > start && raw[end - 1] == '0') {
            end--;
        }
        trailing = raw_len - end;
        if (end == start) {
            free(raw);
            decimal_free(&exponent);
            decompose_number_zero(out);
            return JR_OK;
        }

        out->digits = malloc(end - start + 1);
        if (out->digits == NULL) {
            free(raw);
            decimal_free(&exponent);
            return JR_ERR_NO_MEMORY;
        }
        memcpy(out->digits, raw + start, end - start);
        out->digits[end - start] = '\0';
        out->length = end - start;
        out->sign = sign;
        free(raw);

        offset = (int64_t)out->length + (int64_t)trailing - (int64_t)fraction_len;
        status = decimal_from_int64(offset, &offset_value);
        if (status == JR_OK) {
            status = decimal_add(&exponent, &offset_value, &out->scale);
        }
        decimal_free(&exponent);
        decimal_free(&offset_value);
        if (status != JR_OK) {
            decomposed_free(out);
            return status;
        }
        return JR_OK;
    }
}

static void decompose_number_zero(decomposed *out)
{
    out->sign = 0;
    out->digits = NULL;
    out->length = 0;
    decimal_init(&out->scale);
}

static int compare_magnitude(const decomposed *a, const decomposed *b)
{
    int order = decimal_compare(&a->scale, &b->scale);
    size_t width;
    size_t index;

    if (order != 0) {
        return order;
    }
    width = a->length > b->length ? a->length : b->length;
    for (index = 0; index < width; index++) {
        char left = index < a->length ? a->digits[index] : '0';
        char right = index < b->length ? b->digits[index] : '0';
        if (left != right) {
            return left < right ? -1 : 1;
        }
    }
    return 0;
}

jr_status jr_compare_numbers(const char *a, const char *b, int *out)
{
    decomposed left;
    decomposed right;
    jr_status status;

    if (a == NULL || b == NULL || out == NULL) {
        return JR_ERR_ARGUMENT;
    }
    status = decompose_number(a, &left);
    if (status != JR_OK) {
        return status;
    }
    status = decompose_number(b, &right);
    if (status != JR_OK) {
        decomposed_free(&left);
        return status;
    }

    if (left.sign != right.sign) {
        *out = left.sign < right.sign ? -1 : 1;
    } else if (left.sign == 0) {
        *out = 0;
    } else {
        int magnitude = compare_magnitude(&left, &right);
        *out = left.sign > 0 ? magnitude : -magnitude;
    }
    decomposed_free(&left);
    decomposed_free(&right);
    return JR_OK;
}

/* ------------------------------------------------------------------------- */
/* Parser                                                                    */
/* ------------------------------------------------------------------------- */

typedef struct {
    const uint32_t *code;
    size_t length;
    size_t pos;
    size_t line;
    size_t column;
    char *message;
    size_t message_len;
    jr_status status;
} parser;

static void parser_fail(parser *p, size_t line, size_t column, const char *format, ...)
{
    va_list args;
    int written;

    if (p->status != JR_OK) {
        return;
    }
    p->status = JR_ERR_JSON;
    if (p->message == NULL || p->message_len == 0) {
        return;
    }
    written = snprintf(p->message, p->message_len, "line %zu, column %zu: ", line, column);
    if (written < 0 || (size_t)written >= p->message_len) {
        return;
    }
    va_start(args, format);
    vsnprintf(p->message + written, p->message_len - (size_t)written, format, args);
    va_end(args);
}

static void parser_fail_here(parser *p, const char *format, ...)
{
    va_list args;
    int written;

    if (p->status != JR_OK) {
        return;
    }
    p->status = JR_ERR_JSON;
    if (p->message == NULL || p->message_len == 0) {
        return;
    }
    written = snprintf(p->message, p->message_len, "line %zu, column %zu: ", p->line,
                       p->column);
    if (written < 0 || (size_t)written >= p->message_len) {
        return;
    }
    va_start(args, format);
    vsnprintf(p->message + written, p->message_len - (size_t)written, format, args);
    va_end(args);
}

static void parser_fail_memory(parser *p)
{
    if (p->status == JR_OK) {
        p->status = JR_ERR_NO_MEMORY;
    }
}

static bool at_end(const parser *p)
{
    return p->pos >= p->length;
}

static uint32_t peek(const parser *p)
{
    return p->code[p->pos];
}

static uint32_t advance(parser *p)
{
    uint32_t cp = p->code[p->pos++];

    if (cp == '\r') {
        if (p->pos < p->length && p->code[p->pos] == '\n') {
            p->pos++;
        }
        p->line++;
        p->column = 1;
    } else if (cp == '\n') {
        p->line++;
        p->column = 1;
    } else {
        p->column++;
    }
    return cp;
}

static void skip_whitespace(parser *p)
{
    while (!at_end(p)) {
        uint32_t cp = peek(p);
        if (cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n') {
            advance(p);
        } else {
            break;
        }
    }
}

static bool is_digit(uint32_t cp)
{
    return cp >= '0' && cp <= '9';
}

static bool is_hex(uint32_t cp)
{
    return (cp >= '0' && cp <= '9') || (cp >= 'a' && cp <= 'f') ||
           (cp >= 'A' && cp <= 'F');
}

static int hex_value(uint32_t cp)
{
    if (cp >= '0' && cp <= '9') {
        return (int)(cp - '0');
    }
    if (cp >= 'a' && cp <= 'f') {
        return (int)(cp - 'a' + 10);
    }
    return (int)(cp - 'A' + 10);
}

static void char_label(uint32_t cp, char *out, size_t out_len)
{
    if (cp < 0x20 || cp == 0x7F) {
        snprintf(out, out_len, "U+%04X", (unsigned)cp);
    } else {
        char encoded[5];
        size_t length = encode_utf8(cp, encoded);
        encoded[length] = '\0';
        snprintf(out, out_len, "'%s'", encoded);
    }
}

static bool parse_value(parser *p, jr_node **out, int depth);

static bool parse_string(parser *p, char **out_data, size_t *out_length)
{
    jr_buffer buffer;
    jr_status status = JR_OK;

    advance(p); /* opening quote */
    jr_buffer_init(&buffer);

    for (;;) {
        uint32_t cp;

        if (at_end(p)) {
            parser_fail_here(p, "unterminated string.");
            goto fail;
        }
        cp = peek(p);
        if (cp == '"') {
            advance(p);
            *out_data = buffer_take(&buffer, out_length);
            if (*out_data == NULL) {
                parser_fail_memory(p);
                return false;
            }
            return true;
        }
        if (cp == '\\') {
            size_t escape_line = p->line;
            size_t escape_column = p->column;
            uint32_t escape;

            advance(p);
            if (at_end(p)) {
                parser_fail_here(p, "unterminated string.");
                goto fail;
            }
            escape = peek(p);
            switch (escape) {
                case '"':
                    status = jr_buffer_append_char(&buffer, '"');
                    advance(p);
                    break;
                case '\\':
                    status = jr_buffer_append_char(&buffer, '\\');
                    advance(p);
                    break;
                case '/':
                    status = jr_buffer_append_char(&buffer, '/');
                    advance(p);
                    break;
                case 'b':
                    status = jr_buffer_append_char(&buffer, '\b');
                    advance(p);
                    break;
                case 'f':
                    status = jr_buffer_append_char(&buffer, '\f');
                    advance(p);
                    break;
                case 'n':
                    status = jr_buffer_append_char(&buffer, '\n');
                    advance(p);
                    break;
                case 'r':
                    status = jr_buffer_append_char(&buffer, '\r');
                    advance(p);
                    break;
                case 't':
                    status = jr_buffer_append_char(&buffer, '\t');
                    advance(p);
                    break;
                case 'u': {
                    uint32_t value = 0;
                    int index;
                    int hex_digit;
                    advance(p);
                    for (index = 0; index < 4; index++) {
                        if (at_end(p) || !is_hex(peek(p))) {
                            parser_fail(p, escape_line, escape_column,
                                        "invalid Unicode escape sequence.");
                            goto fail;
                        }
                        hex_digit = hex_value(advance(p));
                        value = value * 16 + (uint32_t)hex_digit;
                    }
                    if (value >= 0xD800 && value <= 0xDBFF) {
                        uint32_t low = 0;
                        if (!(p->pos + 1 < p->length && p->code[p->pos] == '\\' &&
                              p->code[p->pos + 1] == 'u')) {
                            parser_fail(p, escape_line, escape_column,
                                        "unpaired high surrogate in Unicode escape sequence.");
                            goto fail;
                        }
                        {
                            size_t low_line = p->line;
                            size_t low_column = p->column;
                            advance(p); /* backslash */
                            advance(p); /* u */
                            for (index = 0; index < 4; index++) {
                                if (at_end(p) || !is_hex(peek(p))) {
                                    parser_fail(p, low_line, low_column,
                                                "invalid Unicode escape sequence.");
                                    goto fail;
                                }
                                hex_digit = hex_value(advance(p));
                                low = low * 16 + (uint32_t)hex_digit;
                            }
                        }
                        if (!(low >= 0xDC00 && low <= 0xDFFF)) {
                            parser_fail(p, escape_line, escape_column,
                                        "unpaired high surrogate in Unicode escape sequence.");
                            goto fail;
                        }
                        value = 0x10000 + ((value - 0xD800) << 10) + (low - 0xDC00);
                    } else if (value >= 0xDC00 && value <= 0xDFFF) {
                        parser_fail(p, escape_line, escape_column,
                                    "unpaired low surrogate in Unicode escape sequence.");
                        goto fail;
                    }
                    status = jr_buffer_append_code_point(&buffer, value);
                    break;
                }
                default:
                    if (escape < 0x20 || escape == 0x7F) {
                        parser_fail(p, escape_line, escape_column,
                                    "invalid escape sequence: backslash followed by U+%04X.",
                                    (unsigned)escape);
                    } else {
                        char encoded[5];
                        size_t encoded_len = encode_utf8(escape, encoded);
                        encoded[encoded_len] = '\0';
                        parser_fail(p, escape_line, escape_column,
                                    "invalid escape sequence '\\%s'.", encoded);
                    }
                    goto fail;
            }
            if (status != JR_OK) {
                parser_fail_memory(p);
                goto fail;
            }
        } else {
            if (cp < 0x20) {
                parser_fail_here(p,
                                 "control character U+%04X must be escaped in a string.",
                                 (unsigned)cp);
                goto fail;
            }
            status = jr_buffer_append_code_point(&buffer, cp);
            if (status != JR_OK) {
                parser_fail_memory(p);
                goto fail;
            }
            advance(p);
        }
    }

fail:
    jr_buffer_free(&buffer);
    return false;
}

static bool parse_number(parser *p, char **out_literal)
{
    size_t start = p->pos;
    size_t index;
    size_t length;
    char *literal;

    if (peek(p) == '-') {
        advance(p);
        if (at_end(p) || !is_digit(peek(p))) {
            parser_fail_here(p, "invalid number: expected a digit after '-'.");
            return false;
        }
    }
    if (at_end(p) || !is_digit(peek(p))) {
        parser_fail_here(p, "invalid number: expected a digit.");
        return false;
    }

    if (peek(p) == '0') {
        advance(p);
        if (!at_end(p) && is_digit(peek(p))) {
            parser_fail_here(p, "invalid number: leading zeros are not allowed.");
            return false;
        }
    } else {
        while (!at_end(p) && is_digit(peek(p))) {
            advance(p);
        }
    }

    if (!at_end(p) && peek(p) == '.') {
        advance(p);
        if (at_end(p) || !is_digit(peek(p))) {
            parser_fail_here(p, "invalid number: expected a digit after the decimal point.");
            return false;
        }
        while (!at_end(p) && is_digit(peek(p))) {
            advance(p);
        }
    }

    if (!at_end(p) && (peek(p) == 'e' || peek(p) == 'E')) {
        advance(p);
        if (!at_end(p) && (peek(p) == '+' || peek(p) == '-')) {
            advance(p);
        }
        if (at_end(p) || !is_digit(peek(p))) {
            parser_fail_here(p, "invalid number: expected a digit in the exponent.");
            return false;
        }
        while (!at_end(p) && is_digit(peek(p))) {
            advance(p);
        }
    }

    length = p->pos - start;
    literal = malloc(length + 1);
    if (literal == NULL) {
        parser_fail_memory(p);
        return false;
    }
    for (index = 0; index < length; index++) {
        literal[index] = (char)p->code[start + index];
    }
    literal[length] = '\0';
    *out_literal = literal;
    return true;
}

static bool parse_literal(parser *p, const char *word)
{
    size_t start_line = p->line;
    size_t start_column = p->column;
    size_t index;

    for (index = 0; word[index] != '\0'; index++) {
        if (at_end(p) || peek(p) != (uint32_t)(unsigned char)word[index]) {
            parser_fail(p, start_line, start_column, "invalid literal: expected '%s'.", word);
            return false;
        }
        advance(p);
    }
    return true;
}

static bool parse_object(parser *p, jr_node **out, int depth)
{
    jr_member *members = NULL;
    size_t count = 0;
    size_t capacity = 0;
    bool after_comma = false;

    advance(p); /* { */
    skip_whitespace(p);
    if (at_end(p)) {
        parser_fail_here(p, "unexpected end of input in an object.");
        return false;
    }
    if (peek(p) == '}') {
        jr_node *node;
        advance(p);
        node = node_new(JR_OBJECT);
        if (node == NULL) {
            parser_fail_memory(p);
            return false;
        }
        *out = node;
        return true;
    }

    for (;;) {
        char *key = NULL;
        size_t key_length = 0;
        size_t key_line;
        size_t key_column;
        size_t index;
        jr_node *value = NULL;
        uint32_t cp;

        if (peek(p) != '"') {
            char label[16];
            char_label(peek(p), label, sizeof label);
            if (after_comma && peek(p) == '}') {
                parser_fail_here(p, "trailing comma in an object is not allowed.");
            } else if (after_comma) {
                parser_fail_here(p, "expected a member name in the object, found %s.", label);
            } else {
                parser_fail_here(p, "expected a member name or '}' in the object, found %s.",
                                 label);
            }
            goto fail;
        }

        key_line = p->line;
        key_column = p->column;
        if (!parse_string(p, &key, &key_length)) {
            goto fail;
        }

        for (index = 0; index < count; index++) {
            if (members[index].key_length == key_length &&
                memcmp(members[index].key, key, key_length) == 0) {
                jr_buffer quoted;
                jr_buffer_init(&quoted);
                if (jr_buffer_append_json_string(&quoted, key, key_length) != JR_OK) {
                    jr_buffer_free(&quoted);
                    free(key);
                    parser_fail_memory(p);
                    goto fail;
                }
                parser_fail(p, key_line, key_column, "duplicate key %s in the object.",
                            quoted.data == NULL ? "\"\"" : quoted.data);
                jr_buffer_free(&quoted);
                free(key);
                goto fail;
            }
        }

        skip_whitespace(p);
        if (at_end(p)) {
            parser_fail_here(p, "unexpected end of input, expected ':'.");
            free(key);
            goto fail;
        }
        if (peek(p) != ':') {
            char label[16];
            char_label(peek(p), label, sizeof label);
            parser_fail_here(p, "expected ':', found %s.", label);
            free(key);
            goto fail;
        }
        advance(p);

        skip_whitespace(p);
        if (!parse_value(p, &value, depth + 1)) {
            free(key);
            goto fail;
        }

        if (count == capacity) {
            size_t grown_capacity = capacity == 0 ? 8 : capacity * 2;
            jr_member *grown = realloc(members, grown_capacity * sizeof *grown);
            if (grown == NULL) {
                free(key);
                jr_node_free(value);
                parser_fail_memory(p);
                goto fail;
            }
            members = grown;
            capacity = grown_capacity;
        }
        members[count].key = key;
        members[count].key_length = key_length;
        members[count].value = value;
        count++;

        skip_whitespace(p);
        if (at_end(p)) {
            parser_fail_here(p, "unexpected end of input, expected ',' or '}'.");
            goto fail;
        }
        cp = peek(p);
        if (cp == ',') {
            advance(p);
            skip_whitespace(p);
            if (at_end(p)) {
                parser_fail_here(p, "unexpected end of input in an object.");
                goto fail;
            }
            after_comma = true;
            continue;
        }
        if (cp == '}') {
            jr_node *node;
            advance(p);
            node = node_new(JR_OBJECT);
            if (node == NULL) {
                parser_fail_memory(p);
                goto fail;
            }
            node->as.object.members = members;
            node->as.object.count = count;
            *out = node;
            return true;
        }
        {
            char label[16];
            char_label(cp, label, sizeof label);
            parser_fail_here(p, "expected ',' or '}', found %s.", label);
        }
        goto fail;
    }

fail:
    for (size_t index = 0; index < count; index++) {
        free(members[index].key);
        jr_node_free(members[index].value);
    }
    free(members);
    return false;
}

static bool parse_array(parser *p, jr_node **out, int depth)
{
    jr_node **items = NULL;
    size_t count = 0;
    size_t capacity = 0;
    bool after_comma = false;

    advance(p); /* [ */
    skip_whitespace(p);
    if (at_end(p)) {
        parser_fail_here(p, "unexpected end of input in an array.");
        return false;
    }
    if (peek(p) == ']') {
        jr_node *node;
        advance(p);
        node = node_new(JR_ARRAY);
        if (node == NULL) {
            parser_fail_memory(p);
            return false;
        }
        *out = node;
        return true;
    }

    for (;;) {
        uint32_t cp;
        jr_node *value = NULL;

        if (after_comma && peek(p) == ']') {
            parser_fail_here(p, "trailing comma in an array is not allowed.");
            goto fail;
        }
        if (!parse_value(p, &value, depth + 1)) {
            goto fail;
        }
        if (count == capacity) {
            size_t grown_capacity = capacity == 0 ? 8 : capacity * 2;
            jr_node **grown = realloc(items, grown_capacity * sizeof *grown);
            if (grown == NULL) {
                jr_node_free(value);
                parser_fail_memory(p);
                goto fail;
            }
            items = grown;
            capacity = grown_capacity;
        }
        items[count++] = value;

        skip_whitespace(p);
        if (at_end(p)) {
            parser_fail_here(p, "unexpected end of input, expected ',' or ']'.");
            goto fail;
        }
        cp = peek(p);
        if (cp == ',') {
            advance(p);
            skip_whitespace(p);
            if (at_end(p)) {
                parser_fail_here(p, "unexpected end of input in an array.");
                goto fail;
            }
            after_comma = true;
            continue;
        }
        if (cp == ']') {
            jr_node *node;
            advance(p);
            node = node_new(JR_ARRAY);
            if (node == NULL) {
                parser_fail_memory(p);
                goto fail;
            }
            node->as.array.items = items;
            node->as.array.count = count;
            *out = node;
            return true;
        }
        {
            char label[16];
            char_label(cp, label, sizeof label);
            parser_fail_here(p, "expected ',' or ']', found %s.", label);
        }
        goto fail;
    }

fail:
    for (size_t index = 0; index < count; index++) {
        jr_node_free(items[index]);
    }
    free(items);
    return false;
}

static bool parse_value(parser *p, jr_node **out, int depth)
{
    uint32_t cp;
    jr_node *node;

    if (at_end(p)) {
        parser_fail_here(p, "unexpected end of input where a value was expected.");
        return false;
    }
    cp = peek(p);
    if (cp == '{') {
        if (depth > JR_MAX_DEPTH) {
            parser_fail_here(p, "nesting is too deep (limit %d).", JR_MAX_DEPTH);
            return false;
        }
        return parse_object(p, out, depth);
    }
    if (cp == '[') {
        if (depth > JR_MAX_DEPTH) {
            parser_fail_here(p, "nesting is too deep (limit %d).", JR_MAX_DEPTH);
            return false;
        }
        return parse_array(p, out, depth);
    }
    if (cp == '"') {
        char *data = NULL;
        size_t length = 0;
        if (!parse_string(p, &data, &length)) {
            return false;
        }
        node = node_new(JR_STRING);
        if (node == NULL) {
            free(data);
            parser_fail_memory(p);
            return false;
        }
        node->as.string.data = data;
        node->as.string.length = length;
        *out = node;
        return true;
    }
    if (cp == '-' || is_digit(cp)) {
        char *literal = NULL;
        if (!parse_number(p, &literal)) {
            return false;
        }
        node = node_new(JR_NUMBER);
        if (node == NULL) {
            free(literal);
            parser_fail_memory(p);
            return false;
        }
        node->as.number.literal = literal;
        *out = node;
        return true;
    }
    if (cp == 't' || cp == 'f' || cp == 'n') {
        bool value = false;
        const char *word = "null";
        if (cp == 't') {
            word = "true";
            value = true;
        } else if (cp == 'f') {
            word = "false";
        }
        if (!parse_literal(p, word)) {
            return false;
        }
        node = node_new(cp == 'n' ? JR_NULL : JR_BOOLEAN);
        if (node == NULL) {
            parser_fail_memory(p);
            return false;
        }
        if (cp != 'n') {
            node->as.boolean = value;
        }
        *out = node;
        return true;
    }
    if (cp == '.') {
        parser_fail_here(p, "invalid number: a number cannot start with '.'.");
        return false;
    }
    if (cp == '+') {
        parser_fail_here(p, "invalid number: a leading '+' is not allowed.");
        return false;
    }
    {
        char label[16];
        char_label(cp, label, sizeof label);
        parser_fail_here(p, "expected a value, found %s.", label);
    }
    return false;
}

jr_status jr_parse(const jr_text *text, jr_node **out, char *message, size_t message_len)
{
    parser p;
    jr_node *root = NULL;

    if (text == NULL || out == NULL || (text->length > 0 && text->code_points == NULL)) {
        return JR_ERR_ARGUMENT;
    }
    *out = NULL;
    if (message != NULL && message_len > 0) {
        message[0] = '\0';
    }

    memset(&p, 0, sizeof p);
    p.code = text->code_points;
    p.length = text->length;
    p.line = 1;
    p.column = 1;
    p.message = message;
    p.message_len = message_len;
    if (p.length > 0 && p.code[0] == 0xFEFF) {
        p.pos = 1;
    }

    skip_whitespace(&p);
    if (at_end(&p)) {
        parser_fail_here(&p, "unexpected end of input where a value was expected.");
        return p.status;
    }
    if (!parse_value(&p, &root, 1)) {
        return p.status == JR_OK ? JR_ERR_JSON : p.status;
    }
    skip_whitespace(&p);
    if (!at_end(&p)) {
        char label[16];
        char_label(peek(&p), label, sizeof label);
        parser_fail_here(&p, "unexpected character %s after the root value.", label);
        jr_node_free(root);
        return JR_ERR_JSON;
    }
    *out = root;
    return JR_OK;
}

/* ------------------------------------------------------------------------- */
/* Summary                                                                   */
/* ------------------------------------------------------------------------- */

typedef struct {
    jr_summary *summary;
    jr_status status;
    const char *longest_text;
    size_t longest_bytes;
    size_t longest_length;
    bool has_longest;
} summary_walker;

static void summary_visit(summary_walker *walker, const jr_node *node, int depth)
{
    jr_summary *summary = walker->summary;
    size_t index;

    if (walker->status != JR_OK) {
        return;
    }
    summary->counts[(int)node->kind]++;
    if (depth > summary->depth) {
        summary->depth = depth;
    }

    switch (node->kind) {
        case JR_STRING: {
            size_t length =
                jr_utf8_length(node->as.string.data, node->as.string.length);
            if (!walker->has_longest || length > walker->longest_length) {
                walker->has_longest = true;
                walker->longest_text = node->as.string.data;
                walker->longest_bytes = node->as.string.length;
                walker->longest_length = length;
            }
            break;
        }
        case JR_NUMBER: {
            int order;
            if (!summary->has_numbers) {
                summary->has_numbers = true;
                summary->min_number = node->as.number.literal;
                summary->max_number = node->as.number.literal;
            } else {
                if (jr_compare_numbers(node->as.number.literal, summary->min_number, &order) !=
                    JR_OK) {
                    walker->status = JR_ERR_NO_MEMORY;
                    return;
                }
                if (order < 0) {
                    summary->min_number = node->as.number.literal;
                }
                if (jr_compare_numbers(node->as.number.literal, summary->max_number, &order) !=
                    JR_OK) {
                    walker->status = JR_ERR_NO_MEMORY;
                    return;
                }
                if (order > 0) {
                    summary->max_number = node->as.number.literal;
                }
            }
            break;
        }
        case JR_ARRAY:
            for (index = 0; index < node->as.array.count; index++) {
                summary_visit(walker, node->as.array.items[index], depth + 1);
            }
            break;
        case JR_OBJECT:
            for (index = 0; index < node->as.object.count; index++) {
                summary_visit(walker, node->as.object.members[index].value, depth + 1);
            }
            break;
        default:
            break;
    }
}

static size_t utf8_prefix_bytes(const char *text, size_t length, size_t max_code_points)
{
    size_t bytes = 0;
    size_t code_points = 0;

    while (bytes < length && code_points < max_code_points) {
        unsigned char first = (unsigned char)text[bytes];
        size_t step = first < 0x80 ? 1 : (first < 0xE0 ? 2 : (first < 0xF0 ? 3 : 4));
        if (bytes + step > length) {
            step = length - bytes;
        }
        bytes += step;
        code_points++;
    }
    return bytes;
}

jr_status jr_summarize(const jr_node *root, const char *source, jr_summary *out)
{
    summary_walker walker;
    size_t index;

    if (root == NULL || out == NULL) {
        return JR_ERR_ARGUMENT;
    }
    memset(out, 0, sizeof *out);
    memset(&walker, 0, sizeof walker);
    walker.summary = out;
    walker.status = JR_OK;

    summary_visit(&walker, root, 1);
    if (walker.status != JR_OK) {
        return walker.status;
    }

    out->source = source == NULL ? "" : source;
    out->root_kind = jr_kind_name(root->kind);
    out->nodes = 0;
    for (index = 0; index < 6; index++) {
        out->nodes += out->counts[index];
    }

    if (walker.has_longest) {
        size_t prefix = walker.longest_bytes;
        size_t total;
        char *preview;
        bool truncated = walker.longest_length > JR_PREVIEW_LIMIT;

        if (truncated) {
            prefix = utf8_prefix_bytes(walker.longest_text, walker.longest_bytes,
                                       JR_PREVIEW_LIMIT);
        }
        total = prefix + (truncated ? 3 : 0);
        preview = malloc(total + 1);
        if (preview == NULL) {
            return JR_ERR_NO_MEMORY;
        }
        if (prefix > 0) {
            memcpy(preview, walker.longest_text, prefix);
        }
        if (truncated) {
            memcpy(preview + prefix, "\xE2\x80\xA6", 3);
        }
        preview[total] = '\0';
        out->has_string = true;
        out->longest_length = walker.longest_length;
        out->longest_preview = preview;
        out->longest_preview_length = total;
    }
    return JR_OK;
}

void jr_summary_free(jr_summary *summary)
{
    if (summary == NULL) {
        return;
    }
    free(summary->longest_preview);
    memset(summary, 0, sizeof *summary);
}

/* ------------------------------------------------------------------------- */
/* Rendering                                                                 */
/* ------------------------------------------------------------------------- */

static jr_status append_padded(jr_buffer *out, const char *text, size_t width)
{
    size_t length = strlen(text);
    jr_status status = jr_buffer_append(out, text);

    if (status != JR_OK) {
        return status;
    }
    while (length < width) {
        status = jr_buffer_append_char(out, ' ');
        if (status != JR_OK) {
            return status;
        }
        length++;
    }
    return JR_OK;
}

static jr_status append_size(jr_buffer *out, size_t value)
{
    char buffer[32];
    snprintf(buffer, sizeof buffer, "%zu", value);
    return jr_buffer_append(out, buffer);
}

static jr_status append_int(jr_buffer *out, int value)
{
    char buffer[32];
    snprintf(buffer, sizeof buffer, "%d", value);
    return jr_buffer_append(out, buffer);
}

jr_status jr_render_summary_text(const jr_summary *summary, jr_buffer *out)
{
    jr_status status;
    size_t index;

    if (summary == NULL || out == NULL) {
        return JR_ERR_ARGUMENT;
    }

#define APPEND_LINE(label, value_text)                                             \
    do {                                                                           \
        status = append_padded(out, label, 13);                                    \
        if (status == JR_OK) {                                                     \
            status = jr_buffer_append_char(out, ' ');                              \
        }                                                                          \
        if (status == JR_OK) {                                                     \
            status = jr_buffer_append(out, value_text);                            \
        }                                                                          \
        if (status == JR_OK) {                                                     \
            status = jr_buffer_append_char(out, '\n');                             \
        }                                                                          \
        if (status != JR_OK) {                                                     \
            return status;                                                         \
        }                                                                          \
    } while (0)

    APPEND_LINE("input", summary->source);
    APPEND_LINE("root", summary->root_kind);
    status = append_padded(out, "depth", 13);
    if (status == JR_OK) status = jr_buffer_append_char(out, ' ');
    if (status == JR_OK) status = append_int(out, summary->depth);
    if (status == JR_OK) status = jr_buffer_append_char(out, '\n');
    if (status != JR_OK) return status;

    status = append_padded(out, "nodes", 13);
    if (status == JR_OK) status = jr_buffer_append_char(out, ' ');
    if (status == JR_OK) status = append_size(out, summary->nodes);
    if (status == JR_OK) status = jr_buffer_append_char(out, '\n');
    if (status != JR_OK) return status;

    for (index = 0; index < 6; index++) {
        status = jr_buffer_append(out, "  ");
        if (status == JR_OK) {
            status = append_padded(out, JR_KIND_NAMES[index], 11);
        }
        if (status == JR_OK) status = jr_buffer_append_char(out, ' ');
        if (status == JR_OK) status = append_size(out, summary->counts[index]);
        if (status == JR_OK) status = jr_buffer_append_char(out, '\n');
        if (status != JR_OK) return status;
    }

    if (!summary->has_string) {
        APPEND_LINE("longestString", "-");
    } else {
        status = append_padded(out, "longestString", 13);
        if (status == JR_OK) status = jr_buffer_append_char(out, ' ');
        if (status == JR_OK) status = append_size(out, summary->longest_length);
        if (status == JR_OK) status = jr_buffer_append(out, "  ");
        if (status == JR_OK) {
            status = jr_buffer_append_json_string(out, summary->longest_preview,
                                                  summary->longest_preview_length);
        }
        if (status == JR_OK) status = jr_buffer_append_char(out, '\n');
        if (status != JR_OK) return status;
    }

    APPEND_LINE("minNumber", summary->has_numbers ? summary->min_number : "-");
    APPEND_LINE("maxNumber", summary->has_numbers ? summary->max_number : "-");
#undef APPEND_LINE
    return JR_OK;
}

jr_status jr_render_summary_json(const jr_summary *summary, jr_buffer *out)
{
    jr_status status;
    size_t index;

    if (summary == NULL || out == NULL) {
        return JR_ERR_ARGUMENT;
    }

    status = jr_buffer_append(out, "{\n  \"input\": ");
    if (status == JR_OK) {
        status = jr_buffer_append_json_string(out, summary->source, strlen(summary->source));
    }
    if (status == JR_OK) status = jr_buffer_append(out, ",\n  \"root\": ");
    if (status == JR_OK) {
        status = jr_buffer_append_json_string(out, summary->root_kind,
                                              strlen(summary->root_kind));
    }
    if (status == JR_OK) status = jr_buffer_append(out, ",\n  \"depth\": ");
    if (status == JR_OK) status = append_int(out, summary->depth);
    if (status == JR_OK) status = jr_buffer_append(out, ",\n  \"nodes\": ");
    if (status == JR_OK) status = append_size(out, summary->nodes);
    if (status == JR_OK) status = jr_buffer_append(out, ",\n  \"counts\": {");
    for (index = 0; status == JR_OK && index < 6; index++) {
        if (index > 0) {
            status = jr_buffer_append(out, ", ");
        }
        if (status == JR_OK) {
            status = jr_buffer_append_json_string(out, JR_KIND_NAMES[index],
                                                  strlen(JR_KIND_NAMES[index]));
        }
        if (status == JR_OK) status = jr_buffer_append(out, ": ");
        if (status == JR_OK) status = append_size(out, summary->counts[index]);
    }
    if (status == JR_OK) status = jr_buffer_append(out, "},\n  \"longestString\": ");
    if (status == JR_OK) {
        if (!summary->has_string) {
            status = jr_buffer_append(out, "null");
        } else {
            status = jr_buffer_append(out, "{\"length\": ");
            if (status == JR_OK) status = append_size(out, summary->longest_length);
            if (status == JR_OK) status = jr_buffer_append(out, ", \"preview\": ");
            if (status == JR_OK) {
                status = jr_buffer_append_json_string(out, summary->longest_preview,
                                                      summary->longest_preview_length);
            }
            if (status == JR_OK) status = jr_buffer_append_char(out, '}');
        }
    }
    if (status == JR_OK) status = jr_buffer_append(out, ",\n  \"minNumber\": ");
    if (status == JR_OK) {
        if (!summary->has_numbers) {
            status = jr_buffer_append(out, "null");
        } else {
            status = jr_buffer_append_json_string(out, summary->min_number,
                                                  strlen(summary->min_number));
        }
    }
    if (status == JR_OK) status = jr_buffer_append(out, ",\n  \"maxNumber\": ");
    if (status == JR_OK) {
        if (!summary->has_numbers) {
            status = jr_buffer_append(out, "null");
        } else {
            status = jr_buffer_append_json_string(out, summary->max_number,
                                                  strlen(summary->max_number));
        }
    }
    if (status == JR_OK) status = jr_buffer_append(out, "\n}\n");
    return status;
}

static jr_status append_compact(jr_buffer *out, const jr_node *node)
{
    jr_status status = JR_OK;
    size_t index;

    switch (node->kind) {
        case JR_OBJECT:
            status = jr_buffer_append_char(out, '{');
            for (index = 0; status == JR_OK && index < node->as.object.count; index++) {
                if (index > 0) {
                    status = jr_buffer_append_char(out, ',');
                }
                if (status == JR_OK) {
                    status = jr_buffer_append_json_string(
                        out, node->as.object.members[index].key,
                        node->as.object.members[index].key_length);
                }
                if (status == JR_OK) status = jr_buffer_append_char(out, ':');
                if (status == JR_OK) {
                    status = append_compact(out, node->as.object.members[index].value);
                }
            }
            if (status == JR_OK) status = jr_buffer_append_char(out, '}');
            break;
        case JR_ARRAY:
            status = jr_buffer_append_char(out, '[');
            for (index = 0; status == JR_OK && index < node->as.array.count; index++) {
                if (index > 0) {
                    status = jr_buffer_append_char(out, ',');
                }
                if (status == JR_OK) {
                    status = append_compact(out, node->as.array.items[index]);
                }
            }
            if (status == JR_OK) status = jr_buffer_append_char(out, ']');
            break;
        case JR_STRING:
            status = jr_buffer_append_json_string(out, node->as.string.data,
                                                  node->as.string.length);
            break;
        case JR_NUMBER:
            status = jr_buffer_append(out, node->as.number.literal);
            break;
        case JR_BOOLEAN:
            status = jr_buffer_append(out, node->as.boolean ? "true" : "false");
            break;
        case JR_NULL:
            status = jr_buffer_append(out, "null");
            break;
    }
    return status;
}

jr_status jr_render_compact(const jr_node *node, jr_buffer *out)
{
    if (node == NULL || out == NULL) {
        return JR_ERR_ARGUMENT;
    }
    return append_compact(out, node);
}

jr_status jr_render_selected(const jr_node *node, bool as_json, jr_buffer *out)
{
    jr_status status;

    if (node == NULL || out == NULL) {
        return JR_ERR_ARGUMENT;
    }
    if (as_json) {
        status = append_compact(out, node);
    } else {
        switch (node->kind) {
            case JR_STRING:
                status = jr_buffer_append_n(out, node->as.string.data, node->as.string.length);
                break;
            case JR_NUMBER:
                status = jr_buffer_append(out, node->as.number.literal);
                break;
            case JR_BOOLEAN:
                status = jr_buffer_append(out, node->as.boolean ? "true" : "false");
                break;
            case JR_NULL:
                status = jr_buffer_append(out, "null");
                break;
            default:
                status = append_compact(out, node);
                break;
        }
    }
    if (status == JR_OK) {
        status = jr_buffer_append_char(out, '\n');
    }
    return status;
}

/* ------------------------------------------------------------------------- */
/* Path queries                                                              */
/* ------------------------------------------------------------------------- */

static void path_message(char *message, size_t message_len, const char *path,
                         const char *format, ...)
{
    va_list args;
    int written;

    if (message == NULL || message_len == 0) {
        return;
    }
    written = snprintf(message, message_len, "invalid path '%s': ", path);
    if (written < 0 || (size_t)written >= message_len) {
        return;
    }
    va_start(args, format);
    vsnprintf(message + written, message_len - (size_t)written, format, args);
    va_end(args);
}

static bool is_path_delimiter(uint32_t cp)
{
    return cp == '.' || cp == '[' || cp == ']';
}

jr_status jr_path_parse(const char *text, jr_path *out, char *message, size_t message_len)
{
    jr_text decoded;
    size_t bad_offset = 0;
    const uint32_t *code;
    size_t length;
    size_t position = 0;
    size_t capacity = 0;
    jr_status status;

    if (text == NULL || out == NULL) {
        return JR_ERR_ARGUMENT;
    }
    out->segments = NULL;
    out->count = 0;
    if (message != NULL && message_len > 0) {
        message[0] = '\0';
    }

    status = jr_text_decode((const unsigned char *)text, strlen(text), &decoded, &bad_offset);
    if (status != JR_OK) {
        if (status == JR_ERR_NO_MEMORY) {
            return status;
        }
        path_message(message, message_len, text, "the path is not valid UTF-8.");
        return JR_ERR_PATH_SYNTAX;
    }
    code = decoded.code_points;
    length = decoded.length;

    if (length == 0) {
        path_message(message, message_len, text, "the path must not be empty.");
        jr_text_free(&decoded);
        return JR_ERR_PATH_SYNTAX;
    }

    /* The first segment may be a key or an index, but not a dot or a close bracket. */
    if (code[0] == '[') {
        /* handled by the shared index parser below */
    } else if (code[0] == '.') {
        path_message(message, message_len, text, "empty key at position 1.");
        jr_text_free(&decoded);
        return JR_ERR_PATH_SYNTAX;
    } else if (code[0] == ']') {
        path_message(message, message_len, text, "unexpected ']' at position 1.");
        jr_text_free(&decoded);
        return JR_ERR_PATH_SYNTAX;
    }

    for (;;) {
        uint32_t cp;
        jr_segment segment;

        if (position >= length) {
            break;
        }
        cp = code[position];
        if (cp == '[') {
            size_t open_position = position;
            size_t digits_start;
            int64_t value = 0;
            position++;
            if (position >= length) {
                path_message(message, message_len, text,
                             "unterminated index at position %zu.", open_position + 1);
                goto syntax_fail;
            }
            if (!is_digit(code[position])) {
                path_message(message, message_len, text,
                             "expected a digit at position %zu.", position + 1);
                goto syntax_fail;
            }
            digits_start = position;
            while (position < length && is_digit(code[position])) {
                value = value * 10 + (int64_t)(code[position] - '0');
                if (value > 2147483647LL) {
                    path_message(message, message_len, text,
                                 "index is too large at position %zu.", digits_start + 1);
                    goto syntax_fail;
                }
                position++;
            }
            if (position >= length) {
                path_message(message, message_len, text,
                             "unterminated index at position %zu.", open_position + 1);
                goto syntax_fail;
            }
            if (code[position] != ']') {
                char encoded[5];
                size_t encoded_len = encode_utf8(code[position], encoded);
                encoded[encoded_len] = '\0';
                path_message(message, message_len, text,
                             "unexpected '%s' in index at position %zu.", encoded,
                             position + 1);
                goto syntax_fail;
            }
            position++;
            segment.is_index = true;
            segment.key = NULL;
            segment.key_length = 0;
            segment.index = value;
        } else {
            size_t start = position;
            jr_buffer key;
            jr_status key_status = JR_OK;
            size_t index;

            /* A dot or a close bracket here means a key was expected after a dot. */
            if (cp == '.' || cp == ']') {
                path_message(message, message_len, text,
                             "empty key at position %zu.", position + 1);
                goto syntax_fail;
            }
            while (position < length && !is_path_delimiter(code[position])) {
                position++;
            }
            jr_buffer_init(&key);
            for (index = start; index < position; index++) {
                key_status = jr_buffer_append_code_point(&key, code[index]);
                if (key_status != JR_OK) {
                    break;
                }
            }
            if (key_status != JR_OK) {
                jr_buffer_free(&key);
                jr_text_free(&decoded);
                jr_path_free(out);
                return JR_ERR_NO_MEMORY;
            }
            segment.is_index = false;
            segment.key = buffer_take(&key, &segment.key_length);
            if (segment.key == NULL) {
                jr_text_free(&decoded);
                jr_path_free(out);
                return JR_ERR_NO_MEMORY;
            }
            segment.index = 0;
        }

        if (out->count == capacity) {
            size_t grown_capacity = capacity == 0 ? 4 : capacity * 2;
            jr_segment *grown = realloc(out->segments, grown_capacity * sizeof *grown);
            if (grown == NULL) {
                if (!segment.is_index) {
                    free(segment.key);
                }
                jr_text_free(&decoded);
                jr_path_free(out);
                return JR_ERR_NO_MEMORY;
            }
            out->segments = grown;
            capacity = grown_capacity;
        }
        out->segments[out->count++] = segment;

        if (position >= length) {
            break;
        }
        cp = code[position];
        if (cp == '.') {
            position++;
            if (position >= length || is_path_delimiter(code[position])) {
                path_message(message, message_len, text,
                             "empty key at position %zu.", position + 1);
                goto syntax_fail;
            }
            continue;
        }
        if (cp == '[') {
            continue;
        }
        {
            char encoded[5];
            size_t encoded_len = encode_utf8(cp, encoded);
            encoded[encoded_len] = '\0';
            path_message(message, message_len, text,
                         "unexpected '%s' at position %zu.", encoded, position + 1);
            goto syntax_fail;
        }
    }

    jr_text_free(&decoded);
    return JR_OK;

syntax_fail:
    jr_text_free(&decoded);
    jr_path_free(out);
    return JR_ERR_PATH_SYNTAX;
}

void jr_path_free(jr_path *path)
{
    size_t index;

    if (path == NULL) {
        return;
    }
    for (index = 0; index < path->count; index++) {
        free(path->segments[index].key);
    }
    free(path->segments);
    path->segments = NULL;
    path->count = 0;
}

jr_status jr_path_lookup(const jr_node *root, const jr_path *path, const char *path_text,
                         const jr_node **out, char *message, size_t message_len)
{
    const jr_node *node = root;
    size_t segment_index;

    if (root == NULL || path == NULL || out == NULL) {
        return JR_ERR_ARGUMENT;
    }

    for (segment_index = 0; segment_index < path->count; segment_index++) {
        const jr_segment *segment = &path->segments[segment_index];

        if (!segment->is_index) {
            if (node->kind != JR_OBJECT) {
                jr_buffer quoted;
                jr_status status;
                jr_buffer_init(&quoted);
                status = jr_buffer_append_json_string(&quoted, segment->key, segment->key_length);
                if (status != JR_OK) {
                    jr_buffer_free(&quoted);
                    return status;
                }
                if (message != NULL && message_len > 0) {
                    snprintf(message, message_len,
                             "path '%s': cannot look up key %s on a value of type %s.",
                             path_text, quoted.data == NULL ? "\"\"" : quoted.data,
                             jr_kind_name(node->kind));
                }
                jr_buffer_free(&quoted);
                return JR_ERR_PATH_LOOKUP;
            }
            {
                const jr_node *found = NULL;
                size_t index;
                for (index = 0; index < node->as.object.count; index++) {
                    if (node->as.object.members[index].key_length == segment->key_length &&
                        memcmp(node->as.object.members[index].key, segment->key,
                               segment->key_length) == 0) {
                        found = node->as.object.members[index].value;
                        break;
                    }
                }
                if (found == NULL) {
                    jr_buffer quoted;
                    jr_status status;
                    jr_buffer_init(&quoted);
                    status = jr_buffer_append_json_string(&quoted, segment->key,
                                                          segment->key_length);
                    if (status != JR_OK) {
                        jr_buffer_free(&quoted);
                        return status;
                    }
                    if (message != NULL && message_len > 0) {
                        snprintf(message, message_len, "path '%s': key %s was not found.",
                                 path_text, quoted.data == NULL ? "\"\"" : quoted.data);
                    }
                    jr_buffer_free(&quoted);
                    return JR_ERR_PATH_LOOKUP;
                }
                node = found;
            }
        } else {
            if (node->kind != JR_ARRAY) {
                if (message != NULL && message_len > 0) {
                    snprintf(message, message_len,
                             "path '%s': cannot look up index [%lld] on a value of type %s.",
                             path_text, (long long)segment->index, jr_kind_name(node->kind));
                }
                return JR_ERR_PATH_LOOKUP;
            }
            if (segment->index < 0 ||
                (uint64_t)segment->index >= (uint64_t)node->as.array.count) {
                if (message != NULL && message_len > 0) {
                    snprintf(message, message_len,
                             "path '%s': index %lld is out of range (array length %zu).",
                             path_text, (long long)segment->index, node->as.array.count);
                }
                return JR_ERR_PATH_LOOKUP;
            }
            node = node->as.array.items[segment->index];
        }
    }
    *out = node;
    return JR_OK;
}
