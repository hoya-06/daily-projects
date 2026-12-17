#include "iniconf.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static bool is_continuation(unsigned char byte)
{
    return (byte & 0xC0) == 0x80;
}

static ic_status grow(void **data, size_t *capacity, size_t needed, size_t item_size)
{
    size_t grown;
    void *moved;

    if (needed <= *capacity) {
        return IC_OK;
    }
    grown = *capacity == 0 ? 8 : *capacity;
    while (grown < needed) {
        if (grown > ((size_t)-1) / 2) {
            return IC_ERR_NO_MEMORY;
        }
        grown *= 2;
    }
    if (grown > ((size_t)-1) / item_size) {
        return IC_ERR_NO_MEMORY;
    }
    moved = realloc(*data, grown * item_size);
    if (moved == NULL) {
        return IC_ERR_NO_MEMORY;
    }
    *data = moved;
    *capacity = grown;
    return IC_OK;
}

/* ------------------------------------------------------------------------- */
/* Unicode text                                                              */
/* ------------------------------------------------------------------------- */

ic_status ic_chars_decode(const unsigned char *data, size_t length, ic_chars *out,
                          size_t *bad_offset)
{
    uint32_t *code_points = NULL;
    size_t capacity = 0;
    size_t used = 0;
    size_t index = 0;

    out->code_points = NULL;
    out->length = 0;

    while (index < length) {
        unsigned char first = data[index];
        uint32_t value;
        size_t extra;

        if (first < 0x80) {
            value = first;
            extra = 0;
        } else if (first >= 0xC2 && first <= 0xDF) {
            value = first & 0x1F;
            extra = 1;
        } else if (first >= 0xE0 && first <= 0xEF) {
            value = first & 0x0F;
            extra = 2;
        } else if (first >= 0xF0 && first <= 0xF4) {
            value = first & 0x07;
            extra = 3;
        } else {
            goto invalid;
        }

        if (extra > 0) {
            size_t step;
            if (index + extra >= length) {
                goto invalid;
            }
            for (step = 1; step <= extra; step++) {
                unsigned char continuation = data[index + step];
                if (!is_continuation(continuation)) {
                    goto invalid;
                }
                value = (value << 6) | (continuation & 0x3F);
            }
            if ((extra == 1 && value < 0x80)
                || (extra == 2 && value < 0x800)
                || (extra == 3 && value < 0x10000)
                || value > 0x10FFFF
                || (value >= 0xD800 && value <= 0xDFFF)) {
                goto invalid;
            }
        }

        if (grow((void **)&code_points, &capacity, used + 1, sizeof *code_points) != IC_OK) {
            free(code_points);
            return IC_ERR_NO_MEMORY;
        }
        code_points[used++] = value;
        index += extra + 1;
        continue;

    invalid:
        if (bad_offset != NULL) {
            *bad_offset = index;
        }
        free(code_points);
        return IC_ERR_INVALID_UTF8;
    }

    /* One leading byte-order mark is dropped, like the other two versions:
       editors add one on purpose and it carries no configuration. */
    if (used > 0 && code_points[0] == 0xFEFF) {
        memmove(code_points, code_points + 1, (used - 1) * sizeof *code_points);
        used--;
    }

    out->code_points = code_points;
    out->length = used;
    return IC_OK;
}

void ic_chars_free(ic_chars *chars)
{
    if (chars == NULL) {
        return;
    }
    free(chars->code_points);
    chars->code_points = NULL;
    chars->length = 0;
}

void ic_text_free(ic_text *text)
{
    if (text == NULL) {
        return;
    }
    free(text->data);
    text->data = NULL;
    text->length = 0;
}

ic_status ic_text_copy(const char *text, size_t length, ic_text *out)
{
    out->data = NULL;
    out->length = 0;
    if (length == 0) {
        return IC_OK;
    }
    out->data = malloc(length);
    if (out->data == NULL) {
        return IC_ERR_NO_MEMORY;
    }
    memcpy(out->data, text, length);
    out->length = length;
    return IC_OK;
}

size_t ic_utf8_length(const char *text, size_t length)
{
    size_t count = 0;
    size_t index;

    for (index = 0; index < length; index++) {
        if (!is_continuation((unsigned char)text[index])) {
            count++;
        }
    }
    return count;
}

/* ------------------------------------------------------------------------- */
/* Buffers                                                                   */
/* ------------------------------------------------------------------------- */

void ic_buffer_init(ic_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void ic_buffer_free(ic_buffer *buffer)
{
    if (buffer == NULL) {
        return;
    }
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static ic_status reserve(ic_buffer *buffer, size_t extra)
{
    ic_status status = grow((void **)&buffer->data, &buffer->capacity,
                            buffer->length + extra + 1, 1);
    if (status != IC_OK) {
        return status;
    }
    buffer->data[buffer->length] = '\0';
    return IC_OK;
}

ic_status ic_buffer_append(ic_buffer *buffer, const char *text, size_t length)
{
    ic_status status;

    if (length == 0) {
        return IC_OK;
    }
    status = reserve(buffer, length);
    if (status != IC_OK) {
        return status;
    }
    memcpy(buffer->data + buffer->length, text, length);
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return IC_OK;
}

ic_status ic_buffer_append_string(ic_buffer *buffer, const char *text)
{
    return ic_buffer_append(buffer, text, strlen(text));
}

ic_status ic_buffer_append_char(ic_buffer *buffer, char ch)
{
    return ic_buffer_append(buffer, &ch, 1);
}

ic_status ic_buffer_append_code_point(ic_buffer *buffer, uint32_t code_point)
{
    char bytes[4];
    size_t length;

    if (code_point < 0x80) {
        bytes[0] = (char)code_point;
        length = 1;
    } else if (code_point < 0x800) {
        bytes[0] = (char)(0xC0 | (code_point >> 6));
        bytes[1] = (char)(0x80 | (code_point & 0x3F));
        length = 2;
    } else if (code_point < 0x10000) {
        bytes[0] = (char)(0xE0 | (code_point >> 12));
        bytes[1] = (char)(0x80 | ((code_point >> 6) & 0x3F));
        bytes[2] = (char)(0x80 | (code_point & 0x3F));
        length = 3;
    } else {
        bytes[0] = (char)(0xF0 | (code_point >> 18));
        bytes[1] = (char)(0x80 | ((code_point >> 12) & 0x3F));
        bytes[2] = (char)(0x80 | ((code_point >> 6) & 0x3F));
        bytes[3] = (char)(0x80 | (code_point & 0x3F));
        length = 4;
    }
    return ic_buffer_append(buffer, bytes, length);
}

ic_status ic_buffer_append_size(ic_buffer *buffer, size_t value)
{
    char digits[32];

    snprintf(digits, sizeof digits, "%zu", value);
    return ic_buffer_append_string(buffer, digits);
}

/** Appends @p length bytes escaped for a JSON string body, without the quotes. */
static ic_status append_escaped(ic_buffer *buffer, const char *text, size_t length)
{
    size_t index;

    for (index = 0; index < length; index++) {
        unsigned char byte = (unsigned char)text[index];
        const char *escape = NULL;
        char unicode_escape[8];
        ic_status status;

        switch (byte) {
        case '"': escape = "\\\""; break;
        case '\\': escape = "\\\\"; break;
        case '\n': escape = "\\n"; break;
        case '\r': escape = "\\r"; break;
        case '\t': escape = "\\t"; break;
        case '\b': escape = "\\b"; break;
        case '\f': escape = "\\f"; break;
        default: break;
        }
        if (escape != NULL) {
            status = ic_buffer_append_string(buffer, escape);
        } else if (byte < 0x20) {
            snprintf(unicode_escape, sizeof unicode_escape, "\\u%04x", (unsigned)byte);
            status = ic_buffer_append_string(buffer, unicode_escape);
        } else {
            status = ic_buffer_append_char(buffer, (char)byte);
        }
        if (status != IC_OK) {
            return status;
        }
    }
    return IC_OK;
}

ic_status ic_buffer_append_json_string(ic_buffer *buffer, const char *text, size_t length)
{
    ic_status status = ic_buffer_append_char(buffer, '"');

    if (status != IC_OK) {
        return status;
    }
    status = append_escaped(buffer, text, length);
    if (status != IC_OK) {
        return status;
    }
    return ic_buffer_append_char(buffer, '"');
}

ic_status ic_chars_encode(const uint32_t *code_points, size_t length, ic_text *out)
{
    ic_buffer buffer;
    size_t index;
    ic_status status;

    ic_buffer_init(&buffer);
    for (index = 0; index < length; index++) {
        status = ic_buffer_append_code_point(&buffer, code_points[index]);
        if (status != IC_OK) {
            ic_buffer_free(&buffer);
            return status;
        }
    }

    out->data = buffer.data;
    out->length = buffer.length;
    buffer.data = NULL;
    ic_buffer_free(&buffer);
    return IC_OK;
}

/* ------------------------------------------------------------------------- */
/* Values                                                                    */
/* ------------------------------------------------------------------------- */

const char *ic_kind_name(ic_kind kind)
{
    switch (kind) {
    case IC_INTEGER: return "integer";
    case IC_DECIMAL: return "decimal";
    case IC_BOOLEAN: return "boolean";
    case IC_STRING: return "string";
    }
    return "string";
}

static bool is_digits(const char *text, size_t length)
{
    size_t index;

    if (length == 0) {
        return false;
    }
    for (index = 0; index < length; index++) {
        if (text[index] < '0' || text[index] > '9') {
            return false;
        }
    }
    return true;
}

static void unsigned_part(const char *text, size_t length, const char **out, size_t *out_length)
{
    if (length > 0 && (text[0] == '+' || text[0] == '-')) {
        *out = text + 1;
        *out_length = length - 1;
    } else {
        *out = text;
        *out_length = length;
    }
}

static bool is_unsigned_integer(const char *text, size_t length)
{
    if (length == 1 && text[0] == '0') {
        return true;
    }
    if (length == 0 || text[0] < '1' || text[0] > '9') {
        return false;
    }
    return is_digits(text, length);
}

bool ic_is_integer_literal(const char *text, size_t length)
{
    const char *unsigned_text;
    size_t unsigned_length;

    unsigned_part(text, length, &unsigned_text, &unsigned_length);
    return is_unsigned_integer(unsigned_text, unsigned_length);
}

bool ic_is_decimal_literal(const char *text, size_t length)
{
    const char *unsigned_text;
    size_t unsigned_length;
    size_t point;

    unsigned_part(text, length, &unsigned_text, &unsigned_length);
    for (point = 0; point < unsigned_length; point++) {
        if (unsigned_text[point] == '.') {
            return is_unsigned_integer(unsigned_text, point)
                && is_digits(unsigned_text + point + 1, unsigned_length - point - 1);
        }
    }
    return false;
}

ic_status ic_value_string(const char *text, size_t length, ic_value *out)
{
    out->kind = IC_STRING;
    return ic_text_copy(text, length, &out->text);
}

ic_status ic_value_infer(const char *text, size_t length, ic_value *out)
{
    if (length == 4 && memcmp(text, "true", 4) == 0) {
        out->kind = IC_BOOLEAN;
    } else if (length == 5 && memcmp(text, "false", 5) == 0) {
        out->kind = IC_BOOLEAN;
    } else if (ic_is_integer_literal(text, length)) {
        out->kind = IC_INTEGER;
    } else if (ic_is_decimal_literal(text, length)) {
        out->kind = IC_DECIMAL;
    } else {
        out->kind = IC_STRING;
    }
    return ic_text_copy(text, length, &out->text);
}

void ic_value_free(ic_value *value)
{
    if (value == NULL) {
        return;
    }
    ic_text_free(&value->text);
    value->kind = IC_STRING;
}

/* ------------------------------------------------------------------------- */
/* Configuration                                                             */
/* ------------------------------------------------------------------------- */

void ic_config_init(ic_config *config)
{
    memset(config, 0, sizeof *config);
}

static void section_free(ic_section *section)
{
    size_t index;

    if (section == NULL) {
        return;
    }
    for (index = 0; index < section->count; index++) {
        free(section->keys[index].name);
        ic_value_free(&section->keys[index].value);
    }
    free(section->keys);
    free(section->name);
    free(section);
}

void ic_config_free(ic_config *config)
{
    size_t index;

    if (config == NULL) {
        return;
    }
    for (index = 0; index < config->count; index++) {
        section_free(config->sections[index]);
    }
    for (index = 0; index < config->source_count; index++) {
        free(config->sources[index]);
    }
    free(config->sections);
    free(config->sources);
    memset(config, 0, sizeof *config);
}

ic_section *ic_config_section(const ic_config *config, const char *name, size_t length)
{
    size_t index;

    for (index = 0; index < config->count; index++) {
        ic_section *section = config->sections[index];
        if (section->name_length == length && memcmp(section->name, name, length) == 0) {
            return section;
        }
    }
    return NULL;
}

static ic_status config_require(ic_config *config, const char *name, size_t length,
                                ic_section **out)
{
    ic_section *existing = ic_config_section(config, name, length);
    ic_section *created;
    ic_status status;

    if (existing != NULL) {
        *out = existing;
        return IC_OK;
    }

    created = calloc(1, sizeof *created);
    if (created == NULL) {
        return IC_ERR_NO_MEMORY;
    }
    created->name = malloc(length == 0 ? 1 : length);
    if (created->name == NULL) {
        free(created);
        return IC_ERR_NO_MEMORY;
    }
    if (length > 0) {
        memcpy(created->name, name, length);
    }
    created->name_length = length;

    status = grow((void **)&config->sections, &config->capacity, config->count + 1,
                  sizeof *config->sections);
    if (status != IC_OK) {
        section_free(created);
        return status;
    }
    config->sections[config->count++] = created;
    *out = created;
    return IC_OK;
}

static ic_status config_add_source(ic_config *config, const char *name)
{
    size_t length = strlen(name);
    char *copy;
    ic_status status;

    copy = malloc(length + 1);
    if (copy == NULL) {
        return IC_ERR_NO_MEMORY;
    }
    memcpy(copy, name, length + 1);

    status = grow((void **)&config->sources, &config->source_capacity,
                  config->source_count + 1, sizeof *config->sources);
    if (status != IC_OK) {
        free(copy);
        return status;
    }
    config->sources[config->source_count++] = copy;
    return IC_OK;
}

static long section_find(const ic_section *section, const char *name, size_t length)
{
    size_t index;

    for (index = 0; index < section->count; index++) {
        if (section->keys[index].name_length == length
            && memcmp(section->keys[index].name, name, length) == 0) {
            return (long)index;
        }
    }
    return -1;
}

static ic_status section_add(ic_section *section, const char *name, size_t length,
                             ic_value *value, size_t *index_out)
{
    ic_key *key;
    char *copy;
    ic_status status;

    status = grow((void **)&section->keys, &section->capacity, section->count + 1,
                  sizeof *section->keys);
    if (status != IC_OK) {
        return status;
    }
    copy = malloc(length == 0 ? 1 : length);
    if (copy == NULL) {
        return IC_ERR_NO_MEMORY;
    }
    if (length > 0) {
        memcpy(copy, name, length);
    }

    key = &section->keys[section->count];
    key->name = copy;
    key->name_length = length;
    key->value = *value;
    *index_out = section->count;
    section->count++;
    return IC_OK;
}

size_t ic_config_key_count(const ic_config *config)
{
    size_t total = 0;
    size_t index;

    for (index = 0; index < config->count; index++) {
        total += config->sections[index]->count;
    }
    return total;
}

/* ------------------------------------------------------------------------- */
/* Parsing                                                                   */
/* ------------------------------------------------------------------------- */

typedef struct {
    size_t *items;
    size_t length;
    size_t capacity;
} size_list;

typedef struct {
    uint32_t *items;
    size_t length;
    size_t capacity;
} code_point_list;

typedef struct {
    const char *source;
    const uint32_t *code_points;
    size_t line_start;
    size_t line_end;
    size_t line_number;
    char *message;
    size_t message_len;
} line_parser;

static bool cp_is_control(uint32_t code_point)
{
    return code_point < 0x20 || code_point == 0x7F;
}

static bool cp_is_blank(uint32_t code_point)
{
    return code_point == ' ' || code_point == '\t';
}

/** Encodes one code point as UTF-8 into @p buffer, NUL-terminated. */
static void cp_utf8(uint32_t code_point, char *buffer)
{
    size_t used = 0;

    if (code_point < 0x80) {
        buffer[used++] = (char)code_point;
    } else if (code_point < 0x800) {
        buffer[used++] = (char)(0xC0 | (code_point >> 6));
        buffer[used++] = (char)(0x80 | (code_point & 0x3F));
    } else if (code_point < 0x10000) {
        buffer[used++] = (char)(0xE0 | (code_point >> 12));
        buffer[used++] = (char)(0x80 | ((code_point >> 6) & 0x3F));
        buffer[used++] = (char)(0x80 | (code_point & 0x3F));
    } else {
        buffer[used++] = (char)(0xF0 | (code_point >> 18));
        buffer[used++] = (char)(0x80 | ((code_point >> 12) & 0x3F));
        buffer[used++] = (char)(0x80 | ((code_point >> 6) & 0x3F));
        buffer[used++] = (char)(0x80 | (code_point & 0x3F));
    }
    buffer[used] = '\0';
}

/** Writes the label used for a character inside an error message. */
static void cp_label(uint32_t code_point, char *buffer, size_t buffer_len)
{
    if (cp_is_control(code_point)) {
        snprintf(buffer, buffer_len, "U+%04X", (unsigned)code_point);
    } else {
        char utf8[5];
        cp_utf8(code_point, utf8);
        snprintf(buffer, buffer_len, "'%s'", utf8);
    }
}

/** Reports an error at the code-point index @p index of the current line. */
static ic_status fail_at(line_parser *parser, size_t index, const char *fmt, ...)
{
    char detail[IC_ERROR_LEN];
    va_list arguments;

    va_start(arguments, fmt);
    vsnprintf(detail, sizeof detail, fmt, arguments);
    va_end(arguments);

    snprintf(parser->message, parser->message_len, "%s: line %zu, column %zu: %s",
             parser->source, parser->line_number, index - parser->line_start + 1, detail);
    return IC_ERR_INI;
}

static size_t skip_blanks(const line_parser *parser, size_t index)
{
    while (index < parser->line_end && cp_is_blank(parser->code_points[index])) {
        index++;
    }
    return index;
}

/* -- quoted values -------------------------------------------------------- */

static int hex_value(uint32_t code_point)
{
    if (code_point >= '0' && code_point <= '9') {
        return (int)(code_point - '0');
    }
    if (code_point >= 'a' && code_point <= 'f') {
        return (int)(code_point - 'a') + 10;
    }
    if (code_point >= 'A' && code_point <= 'F') {
        return (int)(code_point - 'A') + 10;
    }
    return -1;
}

/** Reads the four hex digits of a backslash-u escape that start at @p at. */
static ic_status read_hex(line_parser *parser, size_t escape, size_t at, uint32_t *out)
{
    uint32_t value = 0;
    size_t step;

    if (at + 4 > parser->line_end) {
        return fail_at(parser, escape,
                       "an escape needs four hexadecimal digits: '\\uXXXX'.");
    }
    for (step = 0; step < 4; step++) {
        int digit = hex_value(parser->code_points[at + step]);
        if (digit < 0) {
            return fail_at(parser, escape,
                           "an escape needs four hexadecimal digits: '\\uXXXX'.");
        }
        value = value * 16 + (uint32_t)digit;
    }
    *out = value;
    return IC_OK;
}

/** Parses one backslash escape at @p index; returns the index after it. */
static ic_status parse_escape(line_parser *parser, size_t index, code_point_list *pieces,
                              size_t *next)
{
    uint32_t kind;
    ic_status status = IC_OK;

    if (index + 1 >= parser->line_end) {
        return fail_at(parser, index, "unterminated string.");
    }
    kind = parser->code_points[index + 1];

    switch (kind) {
    case '\\': case '"': case '\'':
        status = grow((void **)&pieces->items, &pieces->capacity, pieces->length + 1,
                      sizeof *pieces->items);
        if (status == IC_OK) {
            pieces->items[pieces->length++] = kind;
            *next = index + 2;
        }
        return status;
    case 'n': kind = '\n'; break;
    case 'r': kind = '\r'; break;
    case 't': kind = '\t'; break;
    case '0': kind = '\0'; break;
    case 'u': {
        uint32_t high;
        status = read_hex(parser, index, index + 2, &high);
        if (status != IC_OK) {
            return status;
        }
        if (high >= 0xD800 && high <= 0xDBFF) {
            uint32_t low;
            if (index + 8 > parser->line_end
                || parser->code_points[index + 6] != '\\'
                || parser->code_points[index + 7] != 'u') {
                return fail_at(parser, index, "a high surrogate escape must be followed by a "
                                              "low surrogate escape.");
            }
            status = read_hex(parser, index, index + 8, &low);
            if (status != IC_OK) {
                return status;
            }
            if (low < 0xDC00 || low > 0xDFFF) {
                return fail_at(parser, index, "a high surrogate escape must be followed by a "
                                              "low surrogate escape.");
            }
            kind = 0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00);
            status = grow((void **)&pieces->items, &pieces->capacity, pieces->length + 1,
                          sizeof *pieces->items);
            if (status != IC_OK) {
                return status;
            }
            pieces->items[pieces->length++] = kind;
            *next = index + 12;
            return IC_OK;
        }
        if (high >= 0xDC00 && high <= 0xDFFF) {
            return fail_at(parser, index,
                           "a low surrogate escape must follow a high surrogate escape.");
        }
        status = grow((void **)&pieces->items, &pieces->capacity, pieces->length + 1,
                      sizeof *pieces->items);
        if (status != IC_OK) {
            return status;
        }
        pieces->items[pieces->length++] = high;
        *next = index + 6;
        return IC_OK;
    }
    default: {
        char utf8[5];
        cp_utf8(kind, utf8);
        return fail_at(parser, index, "unknown escape '\\%s'.", utf8);
    }
    }

    status = grow((void **)&pieces->items, &pieces->capacity, pieces->length + 1,
                  sizeof *pieces->items);
    if (status != IC_OK) {
        return status;
    }
    pieces->items[pieces->length++] = kind;
    *next = index + 2;
    return IC_OK;
}

static ic_status check_after_quote(line_parser *parser, size_t index)
{
    size_t after = skip_blanks(parser, index);

    if (after < parser->line_end) {
        return fail_at(parser, after, "unexpected text after a closing quote.");
    }
    return IC_OK;
}

/** Parses a quoted value starting at @p start and stores it as a string. */
static ic_status parse_string(line_parser *parser, size_t start, ic_value *out)
{
    uint32_t quote = parser->code_points[start];
    code_point_list pieces = {NULL, 0, 0};
    size_t index = start + 1;
    ic_status status = IC_OK;

    while (index < parser->line_end) {
        uint32_t code_point = parser->code_points[index];

        if (code_point == quote) {
            status = check_after_quote(parser, index + 1);
            if (status == IC_OK) {
                status = ic_chars_encode(pieces.items, pieces.length, &out->text);
                out->kind = IC_STRING;
            }
            free(pieces.items);
            return status;
        }
        if (quote == '"' && code_point == '\\') {
            status = parse_escape(parser, index, &pieces, &index);
            if (status != IC_OK) {
                free(pieces.items);
                return status;
            }
            continue;
        }
        if (cp_is_control(code_point)) {
            char label[16];
            cp_label(code_point, label, sizeof label);
            free(pieces.items);
            return fail_at(parser, index, "invalid control character %s inside a string.",
                           label);
        }
        status = grow((void **)&pieces.items, &pieces.capacity, pieces.length + 1,
                      sizeof *pieces.items);
        if (status != IC_OK) {
            free(pieces.items);
            return status;
        }
        pieces.items[pieces.length++] = code_point;
        index++;
    }

    free(pieces.items);
    return fail_at(parser, start, "unterminated string.");
}

/** Parses the value part of a key/value line, blanks already skipped. */
static ic_status parse_value(line_parser *parser, size_t start, ic_value *out)
{
    uint32_t first;
    size_t end;
    size_t index;

    if (start >= parser->line_end) {
        return ic_value_string("", 0, out);
    }

    first = parser->code_points[start];
    if (first == '"' || first == '\'') {
        return parse_string(parser, start, out);
    }

    end = parser->line_end;
    while (end > start && cp_is_blank(parser->code_points[end - 1])) {
        end--;
    }
    for (index = start; index < end; index++) {
        uint32_t code_point = parser->code_points[index];
        if (cp_is_control(code_point) && code_point != '\t') {
            char label[16];
            cp_label(code_point, label, sizeof label);
            return fail_at(parser, index, "invalid control character %s inside a value.",
                           label);
        }
    }

    {
        ic_text text;
        ic_status status = ic_chars_encode(parser->code_points + start, end - start, &text);
        if (status != IC_OK) {
            return status;
        }
        status = ic_value_infer(text.data == NULL ? "" : text.data, text.length, out);
        ic_text_free(&text);
        return status;
    }
}

/* -- sections and pairs --------------------------------------------------- */

static ic_status parse_section(line_parser *parser, size_t start, ic_text *name_out)
{
    size_t close;
    size_t index;
    size_t name_start;
    size_t name_end;
    size_t after;
    ic_status status;

    for (close = start + 1; close < parser->line_end; close++) {
        if (parser->code_points[close] == ']') {
            break;
        }
    }
    if (close >= parser->line_end) {
        return fail_at(parser, start, "section header is missing its closing ']'.");
    }

    for (index = start + 1; index < close; index++) {
        if (cp_is_control(parser->code_points[index])) {
            char label[16];
            cp_label(parser->code_points[index], label, sizeof label);
            return fail_at(parser, index, "invalid control character %s in a section name.",
                           label);
        }
    }

    name_start = skip_blanks(parser, start + 1);
    name_end = close;
    while (name_end > name_start && cp_is_blank(parser->code_points[name_end - 1])) {
        name_end--;
    }
    if (name_end == name_start) {
        return fail_at(parser, start, "section header has an empty name.");
    }

    after = skip_blanks(parser, close + 1);
    if (after < parser->line_end) {
        return fail_at(parser, after, "unexpected text after a section header.");
    }

    status = ic_chars_encode(parser->code_points + name_start, name_end - name_start,
                             name_out);
    return status;
}

/** A key a file has already written, for the duplicate check within one file. */
typedef struct {
    ic_section *section;
    size_t index;
} key_ref;

/**
 * Parses one decoded file and merges it into @p config.
 *
 * Sections and keys a file defines twice are errors; a key a later file defines
 * again replaces the value and counts as an override. A header only says where
 * the following keys go, so a section with no key never reaches the report.
 */
ic_status ic_config_read(ic_config *config, const char *source, const ic_chars *text,
                         char *message, size_t message_len)
{
    line_parser parser;
    ic_text *seen_names = NULL;
    size_t seen_count = 0;
    size_t seen_capacity = 0;
    key_ref *touched = NULL;
    size_t touched_count = 0;
    size_t touched_capacity = 0;
    char *current_name = NULL;
    size_t current_length = 0;
    size_t index = 0;
    ic_status status;

    status = config_add_source(config, source);
    if (status != IC_OK) {
        return status;
    }

    parser.source = source;
    parser.code_points = text->code_points;
    parser.message = message;
    parser.message_len = message_len;
    parser.line_number = 0;

    while (index < text->length && status == IC_OK) {
        size_t line_end = index;
        size_t start;

        while (line_end < text->length
               && text->code_points[line_end] != '\r'
               && text->code_points[line_end] != '\n') {
            line_end++;
        }

        parser.line_start = index;
        parser.line_end = line_end;
        parser.line_number++;

        start = skip_blanks(&parser, index);
        if (start < line_end) {
            uint32_t first = text->code_points[start];

            if (first != '#' && first != ';') {
                if (first == '[') {
                    ic_text name;
                    size_t position;

                    status = parse_section(&parser, start, &name);
                    for (position = 0; status == IC_OK && position < seen_count; position++) {
                        const char *seen = seen_names[position].length == 0
                                               ? "" : seen_names[position].data;
                        const char *wanted = name.length == 0 ? "" : name.data;

                        if (seen_names[position].length == name.length
                            && memcmp(seen, wanted, name.length) == 0) {
                            snprintf(message, message_len,
                                     "%s: line %zu, column %zu: section \"%s\" is already "
                                     "defined.",
                                     source, parser.line_number,
                                     start - parser.line_start + 1, wanted);
                            status = IC_ERR_INI;
                        }
                    }
                    if (status == IC_OK) {
                        status = grow((void **)&seen_names, &seen_capacity, seen_count + 1,
                                      sizeof *seen_names);
                    }
                    if (status == IC_OK) {
                        /* The section list owns its copy of the name and the parser
                           owns the one the following keys are written against. */
                        char *copy = malloc(name.length + 1);

                        if (copy == NULL) {
                            status = IC_ERR_NO_MEMORY;
                        } else {
                            if (name.length > 0) {
                                memcpy(copy, name.data, name.length);
                            }
                            copy[name.length] = '\0';
                            free(current_name);
                            current_name = copy;
                            current_length = name.length;
                            seen_names[seen_count++] = name;
                            name.data = NULL;
                            name.length = 0;
                        }
                    }
                    ic_text_free(&name);
                } else {
                    ic_section *section;
                    size_t equals;
                    size_t key_end;
                    size_t value_start;
                    size_t step;
                    ic_text key;
                    ic_value value;
                    long existing;

                    for (equals = start; equals < line_end; equals++) {
                        if (text->code_points[equals] == '=') {
                            break;
                        }
                    }
                    if (equals >= line_end) {
                        status = fail_at(&parser, start, "a key/value line needs an '='.");
                        break;
                    }

                    key_end = equals;
                    while (key_end > start && cp_is_blank(text->code_points[key_end - 1])) {
                        key_end--;
                    }
                    if (key_end == start) {
                        status = fail_at(&parser, equals, "missing key before '='.");
                        break;
                    }
                    for (step = start; step < key_end; step++) {
                        uint32_t code_point = text->code_points[step];
                        char label[16];

                        cp_label(code_point, label, sizeof label);
                        if (cp_is_blank(code_point)) {
                            status = fail_at(&parser, step,
                                             "whitespace is not allowed inside a key.");
                            break;
                        }
                        if (code_point == '[' || code_point == ']' || code_point == '.') {
                            status = fail_at(&parser, step, "a key must not contain %s.",
                                             label);
                            break;
                        }
                        if (cp_is_control(code_point)) {
                            status = fail_at(&parser, step,
                                             "invalid control character %s in a key.", label);
                            break;
                        }
                    }
                    if (status != IC_OK) {
                        break;
                    }

                    value_start = skip_blanks(&parser, equals + 1);
                    status = ic_chars_encode(text->code_points + start, key_end - start, &key);
                    if (status != IC_OK) {
                        break;
                    }
                    status = parse_value(&parser, value_start, &value);
                    if (status != IC_OK) {
                        ic_text_free(&key);
                        break;
                    }

                    status = config_require(config, current_name == NULL ? "" : current_name,
                                            current_length, &section);
                    if (status != IC_OK) {
                        ic_text_free(&key);
                        ic_value_free(&value);
                        break;
                    }

                    existing = section_find(section, key.data == NULL ? "" : key.data,
                                            key.length);
                    if (existing >= 0) {
                        /* A key this file already wrote is a duplicate; one from an
                           earlier file is an override. */
                        bool duplicate = false;

                        for (step = 0; step < touched_count; step++) {
                            if (touched[step].section == section
                                && touched[step].index == (size_t)existing) {
                                duplicate = true;
                            }
                        }
                        if (duplicate) {
                            if (current_length == 0) {
                                snprintf(message, message_len,
                                         "%s: line %zu, column %zu: duplicate key \"%s\" in "
                                         "the global section.",
                                         source, parser.line_number,
                                         start - parser.line_start + 1,
                                         key.data == NULL ? "" : key.data);
                            } else {
                                snprintf(message, message_len,
                                         "%s: line %zu, column %zu: duplicate key \"%s\" in "
                                         "section \"%s\".",
                                         source, parser.line_number,
                                         start - parser.line_start + 1,
                                         key.data == NULL ? "" : key.data, current_name);
                            }
                            ic_text_free(&key);
                            ic_value_free(&value);
                            status = IC_ERR_INI;
                            break;
                        }
                        ic_value_free(&section->keys[existing].value);
                        section->keys[existing].value = value;
                        config->overrides++;
                    } else {
                        size_t added = 0;

                        status = section_add(section, key.data == NULL ? "" : key.data,
                                             key.length, &value, &added);
                        if (status == IC_OK) {
                            status = grow((void **)&touched, &touched_capacity,
                                          touched_count + 1, sizeof *touched);
                            if (status == IC_OK) {
                                touched[touched_count].section = section;
                                touched[touched_count].index = added;
                                touched_count++;
                            }
                        }
                        if (status != IC_OK) {
                            ic_value_free(&value);
                            ic_text_free(&key);
                            break;
                        }
                    }
                    ic_text_free(&key);
                }
            }
        }

        index = line_end;
        if (index < text->length) {
            if (text->code_points[index] == '\r' && index + 1 < text->length
                && text->code_points[index + 1] == '\n') {
                index += 2;
            } else {
                index++;
            }
        }
    }

    for (index = 0; index < seen_count; index++) {
        ic_text_free(&seen_names[index]);
    }
    free(seen_names);
    free(touched);
    free(current_name);
    return status;
}

/* ------------------------------------------------------------------------- */
/* Summary                                                                   */
/* ------------------------------------------------------------------------- */

void ic_summary_free(ic_summary *summary)
{
    if (summary == NULL) {
        return;
    }
    ic_text_free(&summary->longest_key);
    ic_text_free(&summary->longest_value);
    if (summary->sections != NULL) {
        size_t index;
        for (index = 0; index < summary->section_entries; index++) {
            free(summary->sections[index].name);
        }
        free(summary->sections);
    }
    memset(summary, 0, sizeof *summary);
}

/** The report order: the global section first, then the order they appeared. */
static ic_section *report_section(const ic_config *config, size_t position)
{
    ic_section *global = ic_config_section(config, "", 0);
    size_t index;
    size_t seen = 0;

    if (global != NULL) {
        if (position == 0) {
            return global;
        }
        seen = 1;
    }
    for (index = 0; index < config->count; index++) {
        ic_section *section = config->sections[index];
        if (section->name_length == 0) {
            continue;
        }
        if (seen == position) {
            return section;
        }
        seen++;
    }
    return NULL;
}

static size_t report_section_count(const ic_config *config)
{
    size_t count = 0;
    size_t index;

    for (index = 0; index < config->count; index++) {
        if (config->sections[index]->name_length > 0) {
            count++;
        }
    }
    if (ic_config_section(config, "", 0) != NULL) {
        count++;
    }
    return count;
}

static ic_status remember_longest(ic_text *stored, size_t *stored_length, const char *text,
                                  size_t length)
{
    size_t code_points = ic_utf8_length(text, length);

    if (code_points > *stored_length) {
        ic_text replacement;
        ic_status status = ic_text_copy(text, length, &replacement);
        if (status != IC_OK) {
            return status;
        }
        ic_text_free(stored);
        *stored = replacement;
        *stored_length = code_points;
    }
    return IC_OK;
}

ic_status ic_summarize(const ic_config *config, ic_summary *out)
{
    size_t position;
    size_t index;
    size_t entries = report_section_count(config);
    ic_status status = IC_OK;

    memset(out, 0, sizeof *out);
    out->key_count = ic_config_key_count(config);
    out->overrides = config->overrides;
    for (index = 0; index < config->count; index++) {
        if (config->sections[index]->name_length > 0) {
            out->section_count++;
        }
    }

    out->sections = calloc(entries == 0 ? 1 : entries, sizeof *out->sections);
    if (out->sections == NULL) {
        return IC_ERR_NO_MEMORY;
    }

    for (position = 0; position < entries; position++) {
        ic_section *section = report_section(config, position);

        if (section == NULL) {
            ic_summary_free(out);
            return IC_ERR_ARGUMENT;
        }
        out->sections[position].is_global = section->name_length == 0;
        out->sections[position].keys = section->count;
        if (!out->sections[position].is_global) {
            out->sections[position].name = malloc(section->name_length == 0
                                                  ? 1 : section->name_length);
            if (out->sections[position].name == NULL) {
                ic_summary_free(out);
                return IC_ERR_NO_MEMORY;
            }
            memcpy(out->sections[position].name, section->name, section->name_length);
            out->sections[position].name_length = section->name_length;
        }
        out->section_entries = position + 1;

        for (index = 0; index < section->count; index++) {
            ic_key *key = &section->keys[index];
            ic_buffer path;
            size_t path_length;

            if (section->name_length == 0) {
                out->global_key_count++;
            }
            out->type_counts[key->value.kind]++;

            ic_buffer_init(&path);
            if (section->name_length > 0) {
                status = ic_buffer_append(&path, section->name, section->name_length);
                if (status == IC_OK) {
                    status = ic_buffer_append_char(&path, '.');
                }
            }
            if (status == IC_OK) {
                status = ic_buffer_append(&path, key->name, key->name_length);
            }
            if (status != IC_OK) {
                ic_buffer_free(&path);
                ic_summary_free(out);
                return status;
            }
            path_length = path.length;
            status = remember_longest(&out->longest_key, &out->longest_key_length,
                                      path.data == NULL ? "" : path.data, path_length);
            ic_buffer_free(&path);
            if (status != IC_OK) {
                ic_summary_free(out);
                return status;
            }
            out->has_key = true;

            status = remember_longest(&out->longest_value, &out->longest_value_length,
                                      key->value.text.data == NULL ? "" : key->value.text.data,
                                      key->value.text.length);
            if (status != IC_OK) {
                ic_summary_free(out);
                return status;
            }
            out->has_value = true;
        }
    }

    out->section_key_count = out->key_count - out->global_key_count;
    return IC_OK;
}

/* ------------------------------------------------------------------------- */
/* Queries                                                                   */
/* ------------------------------------------------------------------------- */

ic_status ic_query_check(const char *text, char *message, size_t message_len)
{
    size_t length = strlen(text);
    size_t index;

    if (length == 0) {
        snprintf(message, message_len, "invalid query '': a query must not be empty.");
        return IC_ERR_QUERY_SYNTAX;
    }
    if (text[length - 1] == '.') {
        snprintf(message, message_len,
                 "invalid query '%s': a key name is missing after the last '.'.", text);
        return IC_ERR_QUERY_SYNTAX;
    }
    for (index = 0; index + 1 < length; index++) {
        if (text[index] == '.' && text[index + 1] == '.') {
            snprintf(message, message_len,
                     "invalid query '%s': a section or key name is missing between two dots.",
                     text);
            return IC_ERR_QUERY_SYNTAX;
        }
    }
    return IC_OK;
}

ic_status ic_query_resolve(const ic_config *config, const char *text, const ic_value **out,
                           char *message, size_t message_len)
{
    size_t length = strlen(text);
    const char *section_name;
    size_t section_length;
    const char *key_name;
    ic_section *section;

    if (length > 0 && text[0] == '.') {
        section_name = "";
        section_length = 0;
        key_name = text + 1;
    } else {
        size_t first = (size_t)-1;
        size_t position;

        for (position = 0; position < length; position++) {
            if (text[position] == '.') {
                if (first == (size_t)-1) {
                    first = position;
                }
            }
        }
        if (first == (size_t)-1) {
            section_name = "";
            section_length = 0;
            key_name = text;
        } else {
            section_name = text;
            section_length = first;
            key_name = text + first + 1;
            for (position = length; position > 0; position--) {
                if (text[position - 1] == '.'
                    && ic_config_section(config, text, position - 1) != NULL) {
                    section_length = position - 1;
                    key_name = text + position;
                    break;
                }
            }
        }
    }

    section = ic_config_section(config, section_name, section_length);
    if (section == NULL) {
        if (section_length == 0) {
            snprintf(message, message_len, "query '%s': there are no global keys.", text);
        } else {
            snprintf(message, message_len, "query '%s': no section named \"%.*s\".", text,
                     (int)section_length, section_name);
        }
        return IC_ERR_QUERY_LOOKUP;
    }

    {
        long found = section_find(section, key_name, strlen(key_name));
        if (found < 0) {
            if (section_length == 0) {
                snprintf(message, message_len,
                         "query '%s': the global section has no key \"%s\".", text, key_name);
            } else {
                snprintf(message, message_len,
                         "query '%s': section \"%.*s\" has no key \"%s\".", text,
                         (int)section_length, section_name, key_name);
            }
            return IC_ERR_QUERY_LOOKUP;
        }
        *out = &section->keys[found].value;
    }
    return IC_OK;
}

/* ------------------------------------------------------------------------- */
/* Rendering                                                                 */
/* ------------------------------------------------------------------------- */

static ic_status append_label(ic_buffer *out, const char *label)
{
    ic_status status = ic_buffer_append_string(out, label);
    size_t width = strlen(label);

    while (status == IC_OK && width < 16) {
        status = ic_buffer_append_char(out, ' ');
        width++;
    }
    if (status == IC_OK) {
        status = ic_buffer_append_char(out, ' ');
    }
    return status;
}

static ic_status append_count_label(ic_buffer *out, const char *label)
{
    ic_status status = ic_buffer_append_string(out, "  ");
    size_t width = strlen(label) + 2;

    if (status == IC_OK) {
        status = ic_buffer_append_string(out, label);
    }
    while (status == IC_OK && width < 16) {
        status = ic_buffer_append_char(out, ' ');
        width++;
    }
    if (status == IC_OK) {
        status = ic_buffer_append_char(out, ' ');
    }
    return status;
}

/** Appends a JSON-quoted preview of at most 32 code points, cut with an ellipsis. */
static ic_status append_quoted_preview(ic_buffer *out, const char *text, size_t length)
{
    size_t code_points = ic_utf8_length(text, length);
    size_t prefix = length;
    ic_status status;

    if (code_points > IC_PREVIEW_LIMIT) {
        size_t seen = 0;
        size_t index = 0;

        while (index < length && seen < IC_PREVIEW_LIMIT) {
            index++;
            while (index < length && is_continuation((unsigned char)text[index])) {
                index++;
            }
            seen++;
        }
        prefix = index;
    }

    status = ic_buffer_append_char(out, '"');
    if (status != IC_OK) {
        return status;
    }
    status = append_escaped(out, text, prefix);
    if (status != IC_OK) {
        return status;
    }
    if (code_points > IC_PREVIEW_LIMIT) {
        status = ic_buffer_append_string(out, "…");
        if (status != IC_OK) {
            return status;
        }
    }
    return ic_buffer_append_char(out, '"');
}

ic_status ic_render_summary_text(const ic_config *config, const ic_summary *summary,
                                 ic_buffer *out)
{
    size_t index;
    ic_status status = IC_OK;
    static const char *const kind_labels[4] = {"integers", "decimals", "booleans", "strings"};

    for (index = 0; index < config->source_count && status == IC_OK; index++) {
        status = append_label(out, "source");
        if (status == IC_OK) {
            status = ic_buffer_append_string(out, config->sources[index]);
        }
        if (status == IC_OK) {
            status = ic_buffer_append_char(out, '\n');
        }
    }

    if (status == IC_OK) {
        status = append_label(out, "sections");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, summary->section_count);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_char(out, '\n');
    }
    if (status == IC_OK) {
        status = append_label(out, "keys");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, summary->key_count);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_char(out, '\n');
    }
    if (status == IC_OK) {
        status = append_count_label(out, "global");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, summary->global_key_count);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_char(out, '\n');
    }
    if (status == IC_OK) {
        status = append_count_label(out, "section");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, summary->section_key_count);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_char(out, '\n');
    }

    for (index = 0; index < 4 && status == IC_OK; index++) {
        status = append_label(out, kind_labels[index]);
        if (status == IC_OK) {
            status = ic_buffer_append_size(out, summary->type_counts[index]);
        }
        if (status == IC_OK) {
            status = ic_buffer_append_char(out, '\n');
        }
    }

    if (status == IC_OK) {
        status = append_label(out, "overrides");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, summary->overrides);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_char(out, '\n');
    }

    if (status == IC_OK) {
        status = append_label(out, "longestKey");
    }
    if (status == IC_OK) {
        if (!summary->has_key) {
            status = ic_buffer_append_string(out, "-\n");
        } else {
            status = ic_buffer_append_size(out, summary->has_key ? summary->longest_key_length : 0);
            if (status == IC_OK) {
                status = ic_buffer_append_string(out, "  ");
            }
            if (status == IC_OK) {
                status = append_quoted_preview(out,
                                               summary->longest_key.data == NULL
                                                   ? "" : summary->longest_key.data,
                                               summary->longest_key.length);
            }
            if (status == IC_OK) {
                status = ic_buffer_append_char(out, '\n');
            }
        }
    }

    if (status == IC_OK) {
        status = append_label(out, "longestValue");
    }
    if (status == IC_OK) {
        if (!summary->has_value) {
            status = ic_buffer_append_string(out, "-\n");
        } else {
            status = ic_buffer_append_size(out, summary->longest_value_length);
            if (status == IC_OK) {
                status = ic_buffer_append_string(out, "  ");
            }
            if (status == IC_OK) {
                status = append_quoted_preview(out,
                                               summary->longest_value.data == NULL
                                                   ? "" : summary->longest_value.data,
                                               summary->longest_value.length);
            }
            if (status == IC_OK) {
                status = ic_buffer_append_char(out, '\n');
            }
        }
    }

    for (index = 0; index < summary->section_entries && status == IC_OK; index++) {
        const ic_section_count *entry = &summary->sections[index];

        status = append_label(out, "section");
        if (status == IC_OK) {
            if (entry->is_global) {
                status = ic_buffer_append_string(out, "(global) ");
            } else {
                status = ic_buffer_append_char(out, '[');
                if (status == IC_OK) {
                    status = ic_buffer_append(out, entry->name, entry->name_length);
                }
                if (status == IC_OK) {
                    status = ic_buffer_append_string(out, "] ");
                }
            }
        }
        if (status == IC_OK) {
            status = ic_buffer_append_size(out, entry->keys);
        }
        if (status == IC_OK) {
            status = ic_buffer_append_string(out, entry->keys == 1 ? " key\n" : " keys\n");
        }
    }

    return status;
}

static ic_status append_json_longest(ic_buffer *out, bool present, const char *label,
                                     const ic_text *text, size_t length)
{
    ic_status status;

    if (!present) {
        return ic_buffer_append_string(out, "null");
    }
    status = ic_buffer_append_string(out, "{\"");
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, label);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, "\": ");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_json_string(out, text->data == NULL ? "" : text->data,
                                             text->length);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, ", \"length\": ");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, length);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_char(out, '}');
    }
    return status;
}

ic_status ic_render_summary_json(const ic_config *config, const ic_summary *summary,
                                 ic_buffer *out)
{
    size_t index;
    ic_status status = IC_OK;

    status = ic_buffer_append_string(out, "{\n  \"sources\": [");
    for (index = 0; index < config->source_count && status == IC_OK; index++) {
        if (index > 0) {
            status = ic_buffer_append_string(out, ", ");
        }
        if (status == IC_OK) {
            status = ic_buffer_append_json_string(out, config->sources[index],
                                                  strlen(config->sources[index]));
        }
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, "],\n");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, "  \"sectionCount\": ");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, summary->section_count);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, ",\n  \"keyCount\": ");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, summary->key_count);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, ",\n  \"globalKeyCount\": ");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, summary->global_key_count);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, ",\n  \"sectionKeyCount\": ");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, summary->section_key_count);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, ",\n  \"typeCounts\": {");
    }
    for (index = 0; index < 4 && status == IC_OK; index++) {
        if (index > 0) {
            status = ic_buffer_append_string(out, ", ");
        }
        if (status == IC_OK) {
            char quoted[16];
            snprintf(quoted, sizeof quoted, "\"%s\"", ic_kind_name((ic_kind)index));
            status = ic_buffer_append_string(out, quoted);
        }
        if (status == IC_OK) {
            status = ic_buffer_append_string(out, ": ");
        }
        if (status == IC_OK) {
            status = ic_buffer_append_size(out, summary->type_counts[index]);
        }
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, "},\n  \"overrides\": ");
    }
    if (status == IC_OK) {
        status = ic_buffer_append_size(out, summary->overrides);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, ",\n  \"longestKey\": ");
    }
    if (status == IC_OK) {
        status = append_json_longest(out, summary->has_key, "path", &summary->longest_key,
                                     summary->longest_key_length);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, ",\n  \"longestValue\": ");
    }
    if (status == IC_OK) {
        status = append_json_longest(out, summary->has_value, "text", &summary->longest_value,
                                     summary->longest_value_length);
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, ",\n");
    }

    if (status == IC_OK) {
        if (summary->section_entries == 0) {
            status = ic_buffer_append_string(out, "  \"sections\": []\n");
        } else {
            status = ic_buffer_append_string(out, "  \"sections\": [\n");
            for (index = 0; index < summary->section_entries && status == IC_OK; index++) {
                const ic_section_count *entry = &summary->sections[index];

                status = ic_buffer_append_string(out, "    {\"name\": ");
                if (status == IC_OK) {
                    if (entry->is_global) {
                        status = ic_buffer_append_string(out, "null");
                    } else {
                        status = ic_buffer_append_json_string(out, entry->name,
                                                              entry->name_length);
                    }
                }
                if (status == IC_OK) {
                    status = ic_buffer_append_string(out, ", \"keys\": ");
                }
                if (status == IC_OK) {
                    status = ic_buffer_append_size(out, entry->keys);
                }
                if (status == IC_OK) {
                    status = ic_buffer_append_string(
                            out, index + 1 < summary->section_entries ? "},\n" : "}\n");
                }
            }
            if (status == IC_OK) {
                status = ic_buffer_append_string(out, "  ]\n");
            }
        }
    }
    if (status == IC_OK) {
        status = ic_buffer_append_string(out, "}\n");
    }
    return status;
}

ic_status ic_render_value(const ic_value *value, bool as_json, ic_buffer *out)
{
    ic_status status;

    if (as_json && value->kind == IC_STRING) {
        status = ic_buffer_append_json_string(out, value->text.data == NULL ? ""
                                                                          : value->text.data,
                                              value->text.length);
        if (status != IC_OK) {
            return status;
        }
        return ic_buffer_append_char(out, '\n');
    }
    status = ic_buffer_append(out, value->text.data == NULL ? "" : value->text.data,
                              value->text.length);
    if (status != IC_OK) {
        return status;
    }
    return ic_buffer_append_char(out, '\n');
}
