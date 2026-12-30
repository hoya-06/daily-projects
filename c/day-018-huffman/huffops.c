/*
 * Day 18 — Huffman coding over Unicode code points (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer, UTF-8 helpers
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns and number validation
 *   5. the Huffman coder: sorted frequency table, hand-written binary
 *      min-heap, deterministic tree, iterative code generation, encode/decode
 *   6. the engine: running a program and collecting outputs and statistics
 *   7. stats and JSON renderers
 */
#include "huffops.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer, UTF-8 helpers ---------------------------------- */

void hf_buffer_init(hf_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void hf_buffer_free(hf_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(hf_buffer *buffer, size_t extra)
{
    if (extra > (size_t)-1 - buffer->length - 1) {
        return false;
    }
    size_t needed = buffer->length + extra + 1;
    if (needed <= buffer->capacity) {
        return true;
    }
    size_t capacity = buffer->capacity == 0 ? 64 : buffer->capacity;
    while (capacity < needed) {
        if (capacity > (size_t)-1 / 2) {
            capacity = needed;
            break;
        }
        capacity *= 2;
    }
    char *grown = realloc(buffer->data, capacity);
    if (grown == NULL) {
        return false;
    }
    buffer->data = grown;
    buffer->capacity = capacity;
    return true;
}

bool hf_buffer_append_n(hf_buffer *buffer, const char *text, size_t length)
{
    if (!buffer_reserve(buffer, length)) {
        return false;
    }
    if (length > 0) {
        memcpy(buffer->data + buffer->length, text, length);
    }
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return true;
}

bool hf_buffer_append(hf_buffer *buffer, const char *text)
{
    return hf_buffer_append_n(buffer, text, strlen(text));
}

bool hf_buffer_append_char(hf_buffer *buffer, char c)
{
    return hf_buffer_append_n(buffer, &c, 1);
}

bool hf_buffer_append_size(hf_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return hf_buffer_append_n(buffer, digits, (size_t)written);
}

bool hf_buffer_append_u64(hf_buffer *buffer, uint64_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%llu", (unsigned long long)value);
    if (written < 0) {
        return false;
    }
    return hf_buffer_append_n(buffer, digits, (size_t)written);
}

bool hf_buffer_append_i64(hf_buffer *buffer, int64_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%lld", (long long)value);
    if (written < 0) {
        return false;
    }
    return hf_buffer_append_n(buffer, digits, (size_t)written);
}

size_t hf_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point)
{
    (void)length;
    unsigned char first = (unsigned char)bytes[index];
    if (first < 0x80) {
        *code_point = first;
        return 1;
    }
    if (first < 0xE0) {
        *code_point = ((uint32_t)(first & 0x1F) << 6)
                      | (uint32_t)((unsigned char)bytes[index + 1] & 0x3F);
        return 2;
    }
    if (first < 0xF0) {
        *code_point = ((uint32_t)(first & 0x0F) << 12)
                      | ((uint32_t)((unsigned char)bytes[index + 1] & 0x3F) << 6)
                      | (uint32_t)((unsigned char)bytes[index + 2] & 0x3F);
        return 3;
    }
    *code_point = ((uint32_t)(first & 0x07) << 18)
                  | ((uint32_t)((unsigned char)bytes[index + 1] & 0x3F) << 12)
                  | ((uint32_t)((unsigned char)bytes[index + 2] & 0x3F) << 6)
                  | (uint32_t)((unsigned char)bytes[index + 3] & 0x3F);
    return 4;
}

size_t hf_count_code_points(const char *text, size_t length)
{
    size_t count = 0;
    for (size_t index = 0; index < length; index++) {
        if (((unsigned char)text[index] & 0xC0) != 0x80) {
            count++;
        }
    }
    return count;
}

bool hf_buffer_append_code_point(hf_buffer *buffer, uint32_t code_point)
{
    unsigned char bytes[4];
    size_t length;
    if (code_point < 0x80) {
        bytes[0] = (unsigned char)code_point;
        length = 1;
    } else if (code_point < 0x800) {
        bytes[0] = (unsigned char)(0xC0 | (code_point >> 6));
        bytes[1] = (unsigned char)(0x80 | (code_point & 0x3F));
        length = 2;
    } else if (code_point < 0x10000) {
        bytes[0] = (unsigned char)(0xE0 | (code_point >> 12));
        bytes[1] = (unsigned char)(0x80 | ((code_point >> 6) & 0x3F));
        bytes[2] = (unsigned char)(0x80 | (code_point & 0x3F));
        length = 3;
    } else {
        bytes[0] = (unsigned char)(0xF0 | (code_point >> 18));
        bytes[1] = (unsigned char)(0x80 | ((code_point >> 12) & 0x3F));
        bytes[2] = (unsigned char)(0x80 | ((code_point >> 6) & 0x3F));
        bytes[3] = (unsigned char)(0x80 | (code_point & 0x3F));
        length = 4;
    }
    return hf_buffer_append_n(buffer, (const char *)bytes, length);
}

/* Appends the character itself, or "\uXXXX" for C0 controls and DEL. */
static bool append_display_char(hf_buffer *buffer, uint32_t code_point)
{
    if (code_point < 0x20 || code_point == 0x7F) {
        char escaped[16];
        int written = snprintf(escaped, sizeof escaped, "\\u%04X", (unsigned)code_point);
        if (written < 0) {
            return false;
        }
        return hf_buffer_append_n(buffer, escaped, (size_t)written);
    }
    return hf_buffer_append_code_point(buffer, code_point);
}

/* Appends a "U+XXXX" style label: uppercase hex, at least four digits. */
static bool append_code_point_label(hf_buffer *buffer, uint32_t code_point)
{
    char label[16];
    int written = snprintf(label, sizeof label, "U+%04X", (unsigned)code_point);
    if (written < 0) {
        return false;
    }
    return hf_buffer_append_n(buffer, label, (size_t)written);
}

static void error_reset(hf_buffer *error)
{
    error->length = 0;
    if (error->data != NULL) {
        error->data[0] = '\0';
    }
}

static void error_append(hf_buffer *error, const char *text)
{
    (void)hf_buffer_append(error, text);
}

static void error_append_size(hf_buffer *error, size_t value)
{
    (void)hf_buffer_append_size(error, value);
}

static void error_append_slice(hf_buffer *error, const hf_slice *slice)
{
    (void)hf_buffer_append_n(error, slice->ptr, slice->len);
}

/* Appends "NAME: line N, column M: " to error. */
static void error_prefix(hf_buffer *error, const hf_source *source, size_t line, size_t column)
{
    error_append(error, source->name);
    error_append(error, ": line ");
    error_append_size(error, line);
    error_append(error, ", column ");
    error_append_size(error, column);
    error_append(error, ": ");
}

/* 2. Strict UTF-8 validation ---------------------------------------------- */

static bool utf8_sequence(const unsigned char *bytes, size_t length, size_t index, size_t *width)
{
    if (index >= length) {
        return false;
    }
    unsigned char first = bytes[index];

    if (first < 0x80) {
        *width = 1;
        return true;
    }

    if (first >= 0xC2 && first <= 0xDF) {
        if (index + 1 >= length) {
            return false;
        }
        if ((bytes[index + 1] & 0xC0) != 0x80) {
            return false;
        }
        *width = 2;
        return true;
    }

    if (first >= 0xE0 && first <= 0xEF) {
        if (index + 2 >= length) {
            return false;
        }
        unsigned char second = bytes[index + 1];
        unsigned char third = bytes[index + 2];
        if ((third & 0xC0) != 0x80) {
            return false;
        }
        if (first == 0xE0 && (second < 0xA0 || second > 0xBF)) {
            return false;
        }
        if (first == 0xED && (second < 0x80 || second > 0x9F)) {
            return false;
        }
        if (first != 0xE0 && first != 0xED && (second & 0xC0) != 0x80) {
            return false;
        }
        *width = 3;
        return true;
    }

    if (first >= 0xF0 && first <= 0xF4) {
        if (index + 3 >= length) {
            return false;
        }
        unsigned char second = bytes[index + 1];
        unsigned char third = bytes[index + 2];
        unsigned char fourth = bytes[index + 3];
        if ((third & 0xC0) != 0x80 || (fourth & 0xC0) != 0x80) {
            return false;
        }
        if (first == 0xF0 && (second < 0x90 || second > 0xBF)) {
            return false;
        }
        if (first == 0xF4 && (second < 0x80 || second > 0x8F)) {
            return false;
        }
        if (first != 0xF0 && first != 0xF4 && (second & 0xC0) != 0x80) {
            return false;
        }
        *width = 4;
        return true;
    }

    return false;
}

static bool validate_utf8(const unsigned char *bytes, size_t length, const char *name,
                          hf_buffer *error)
{
    size_t index = 0;
    while (index < length) {
        size_t width = 0;
        if (!utf8_sequence(bytes, length, index, &width)) {
            error_reset(error);
            error_append(error, "'");
            error_append(error, name);
            error_append(error, "' is not valid UTF-8 (byte offset ");
            error_append_size(error, index);
            error_append(error, ").");
            return false;
        }
        index += width;
    }
    return true;
}

/* 3. Source reading and line splitting ------------------------------------ */

static char *duplicate_string(const char *text)
{
    size_t length = strlen(text);
    char *copy = malloc(length + 1);
    if (copy != NULL) {
        memcpy(copy, text, length + 1);
    }
    return copy;
}

bool hf_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          hf_source *source, hf_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    if (!validate_utf8(bytes, length, name, error)) {
        return false;
    }

    size_t start = 0;
    if (length >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) {
        start = 3;
    }
    size_t text_len = length - start;

    source->name = duplicate_string(name);
    source->text = malloc(text_len + 1);
    if (source->name == NULL || source->text == NULL) {
        free(source->name);
        free(source->text);
        memset(source, 0, sizeof *source);
        error_append(error, "out of memory while reading '");
        error_append(error, name);
        error_append(error, "'.");
        return false;
    }
    if (text_len > 0) {
        memcpy(source->text, bytes + start, text_len);
    }
    source->text[text_len] = '\0';
    source->text_len = text_len;

    size_t line_count = 0;
    size_t index = 0;
    size_t line_start = 0;
    while (index < text_len) {
        char c = source->text[index];
        if (c == '\n') {
            line_count++;
            index++;
            line_start = index;
        } else if (c == '\r') {
            line_count++;
            index++;
            if (index < text_len && source->text[index] == '\n') {
                index++;
            }
            line_start = index;
        } else {
            index++;
        }
    }
    if (line_start < text_len) {
        line_count++;
    }

    source->lines = line_count == 0 ? NULL : malloc(line_count * sizeof *source->lines);
    if (line_count > 0 && source->lines == NULL) {
        hf_source_free(source);
        error_append(error, "out of memory while splitting '");
        error_append(error, name);
        error_append(error, "'.");
        return false;
    }

    size_t line_index = 0;
    index = 0;
    line_start = 0;
    while (index < text_len) {
        char c = source->text[index];
        if (c == '\n') {
            source->lines[line_index].ptr = source->text + line_start;
            source->lines[line_index].len = index - line_start;
            line_index++;
            index++;
            line_start = index;
        } else if (c == '\r') {
            source->lines[line_index].ptr = source->text + line_start;
            source->lines[line_index].len = index - line_start;
            line_index++;
            index++;
            if (index < text_len && source->text[index] == '\n') {
                index++;
            }
            line_start = index;
        } else {
            index++;
        }
    }
    if (line_start < text_len) {
        source->lines[line_index].ptr = source->text + line_start;
        source->lines[line_index].len = text_len - line_start;
        line_index++;
    }
    source->line_count = line_index;
    return true;
}

bool hf_read_source(const char *path, FILE *stdin_stream, hf_source *source, hf_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        hf_buffer buffer;
        hf_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!hf_buffer_append_n(&buffer, chunk, got)) {
                hf_buffer_free(&buffer);
                error_append(error, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            hf_buffer_free(&buffer);
            error_append(error, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = hf_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, error);
        hf_buffer_free(&buffer);
        return ok;
    }

    FILE *handle = fopen(path, "rb");
    if (handle == NULL) {
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(errno));
        return false;
    }

    hf_buffer buffer;
    hf_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!hf_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            hf_buffer_free(&buffer);
            error_append(error, "out of memory while reading '");
            error_append(error, path);
            error_append(error, "'.");
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        hf_buffer_free(&buffer);
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = hf_source_from_bytes(bytes, length, path, source, error);
    hf_buffer_free(&buffer);
    return ok;
}

void hf_source_free(hf_source *source)
{
    free(source->name);
    free(source->text);
    free(source->lines);
    memset(source, 0, sizeof *source);
}

/* 4. Script parsing ------------------------------------------------------- */

static bool is_blank(char c)
{
    return c == ' ' || c == '\t';
}

/* 1-based code-point column of byte offset `offset` within a line. */
static size_t column_at(const hf_slice *line, size_t offset)
{
    return hf_count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const hf_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

typedef struct {
    const char *name;
    int arity; /* -1 for text / encode / decode: zero or one token */
    hf_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"text", -1, HF_TEXT},
    {"clearText", 0, HF_CLEAR_TEXT},
    {"freq", 2, HF_FREQ},
    {"build", 0, HF_BUILD},
    {"codes", 0, HF_CODES},
    {"encode", -1, HF_ENCODE},
    {"decode", -1, HF_DECODE},
    {"tree", 0, HF_TREE},
    {"dump", 0, HF_DUMP},
    {"clear", 0, HF_CLEAR},
};

static const command_info *find_command(const hf_slice *slice)
{
    size_t count = sizeof COMMANDS / sizeof COMMANDS[0];
    for (size_t index = 0; index < count; index++) {
        if (slice_equals(slice, COMMANDS[index].name)) {
            return &COMMANDS[index];
        }
    }
    return NULL;
}

typedef struct {
    hf_slice slice;
    size_t start; /* byte offset within the line */
} token;

static size_t scan_tokens(const hf_slice *line, size_t start, token *tokens, size_t limit)
{
    size_t index = start;
    size_t found = 0;
    while (found < limit) {
        while (index < line->len && is_blank(line->ptr[index])) {
            index++;
        }
        if (index >= line->len) {
            return found;
        }
        size_t token_start = index;
        while (index < line->len && !is_blank(line->ptr[index])) {
            index++;
        }
        tokens[found].slice.ptr = line->ptr + token_start;
        tokens[found].slice.len = index - token_start;
        tokens[found].start = token_start;
        found++;
    }
    return found;
}

/*
 * Parses a non-negative decimal integer no larger than limit into *out.
 * On failure appends the complete "NAME: line N, column M: invalid WHAT ..."
 * text to error.
 */
static bool parse_non_negative(const hf_source *source, size_t line_number, size_t column,
                               const hf_slice *token_slice, const char *what, uint64_t limit,
                               int64_t *out, hf_buffer *error)
{
    for (size_t index = 0; index < token_slice->len; index++) {
        char c = token_slice->ptr[index];
        if (c < '0' || c > '9') {
            error_prefix(error, source, line_number, column);
            error_append(error, "invalid ");
            error_append(error, what);
            error_append(error, " '");
            error_append_slice(error, token_slice);
            error_append(error, "': expected a non-negative integer.");
            return false;
        }
    }
    uint64_t value = 0;
    for (size_t index = 0; index < token_slice->len; index++) {
        uint64_t digit = (uint64_t)(token_slice->ptr[index] - '0');
        if (value > (limit - digit) / 10) {
            error_prefix(error, source, line_number, column);
            error_append(error, "invalid ");
            error_append(error, what);
            error_append(error, " '");
            error_append_slice(error, token_slice);
            error_append(error, "': exceeds ");
            char digits[32];
            snprintf(digits, sizeof digits, "%llu", (unsigned long long)limit);
            error_append(error, digits);
            error_append(error, ".");
            return false;
        }
        value = value * 10 + digit;
    }
    *out = (int64_t)value;
    return true;
}

static bool parse_line(const hf_source *source, const hf_slice *line, size_t line_number,
                       hf_op *out, bool *has_op, hf_buffer *error)
{
    *has_op = false;
    size_t index = 0;
    while (index < line->len && is_blank(line->ptr[index])) {
        index++;
    }
    if (index >= line->len || line->ptr[index] == '#') {
        return true;
    }

    size_t command_start = index;
    while (index < line->len && !is_blank(line->ptr[index])) {
        index++;
    }
    hf_slice command = {line->ptr + command_start, index - command_start};
    size_t command_column = column_at(line, command_start);
    size_t command_width = hf_count_code_points(command.ptr, command.len);

    const command_info *info = find_command(&command);
    if (info == NULL) {
        error_prefix(error, source, line_number, command_column);
        error_append(error, "unknown command '");
        error_append_slice(error, &command);
        error_append(error, "'.");
        return false;
    }

    token tokens[4];
    memset(tokens, 0, sizeof tokens);
    size_t limit = info->arity < 0 ? 2 : (size_t)info->arity + 1;
    size_t token_count = scan_tokens(line, index, tokens, limit);

    if (info->arity < 0) {
        /* text [STR] / encode [STR] / decode [BITS]: zero or one token. */
        if (token_count > 1) {
            const token *extra = &tokens[1];
            error_prefix(error, source, line_number, column_at(line, extra->start));
            error_append(error, "unexpected argument '");
            error_append_slice(error, &extra->slice);
            error_append(error, "'.");
            return false;
        }
        *has_op = true;
        memset(out, 0, sizeof *out);
        out->kind = info->kind;
        out->line = line_number;
        out->column = command_column;
        if (token_count == 1) {
            out->arg_count = 1;
            out->args[0] = tokens[0].slice;
        }
        return true;
    }

    if (token_count < (size_t)info->arity) {
        error_prefix(error, source, line_number, command_column + command_width);
        error_append(error, info->name);
        if (info->arity == 1) {
            error_append(error, " requires an argument.");
        } else {
            error_append(error, " requires ");
            error_append_size(error, (size_t)info->arity);
            error_append(error, " arguments.");
        }
        return false;
    }
    if (token_count > (size_t)info->arity) {
        const token *extra = &tokens[info->arity];
        error_prefix(error, source, line_number, column_at(line, extra->start));
        error_append(error, "unexpected argument '");
        error_append_slice(error, &extra->slice);
        error_append(error, "'.");
        return false;
    }

    *has_op = true;
    memset(out, 0, sizeof *out);
    out->kind = info->kind;
    out->line = line_number;
    out->column = command_column;

    if (info->kind == HF_FREQ) {
        const token *symbol_token = &tokens[0];
        const token *freq_token = &tokens[1];
        if (hf_count_code_points(symbol_token->slice.ptr, symbol_token->slice.len) != 1) {
            error_prefix(error, source, line_number, column_at(line, symbol_token->start));
            error_append(error, "invalid symbol '");
            error_append_slice(error, &symbol_token->slice);
            error_append(error, "': expected a single code point.");
            *has_op = false;
            return false;
        }
        uint32_t symbol = 0;
        (void)hf_decode_utf8(symbol_token->slice.ptr, symbol_token->slice.len, 0, &symbol);
        int64_t frequency = 0;
        if (!parse_non_negative(source, line_number, column_at(line, freq_token->start),
                                &freq_token->slice, "frequency", (uint64_t)HF_MAX_FREQUENCY,
                                &frequency, error)) {
            *has_op = false;
            return false;
        }
        out->symbol = symbol;
        out->freq = frequency;
        return true;
    }
    return true;
}

bool hf_parse_source(const hf_source *source, hf_program *program, hf_buffer *error)
{
    memset(program, 0, sizeof *program);
    error_reset(error);
    if (source->line_count == 0) {
        return true;
    }
    program->ops = calloc(source->line_count, sizeof *program->ops);
    if (program->ops == NULL) {
        error_append(error, "out of memory while parsing '");
        error_append(error, source->name);
        error_append(error, "'.");
        return false;
    }
    size_t count = 0;
    for (size_t index = 0; index < source->line_count; index++) {
        hf_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[index], index + 1, &op, &has_op, error)) {
            program->count = count;
            hf_program_free(program);
            return false;
        }
        if (has_op) {
            program->ops[count] = op;
            count++;
        }
    }
    program->count = count;
    return true;
}

void hf_program_free(hf_program *program)
{
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. The Huffman coder ---------------------------------------------------- */

static bool solver_oom(hf_buffer *message)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
    error_append(message, "out of memory.");
    return false;
}

static void message_set(hf_buffer *message, const char *text)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
    error_append(message, text);
}

static void invalidate_tree(hf_solver *solver)
{
    if (solver->codes != NULL) {
        for (size_t index = 0; index < solver->codes_count; index++) {
            free(solver->codes[index]);
        }
        free(solver->codes);
    }
    free(solver->code_lens);
    free(solver->nodes);
    solver->nodes = NULL;
    solver->node_count = 0;
    solver->built = false;
    solver->root = -1;
    solver->codes = NULL;
    solver->code_lens = NULL;
    solver->codes_count = 0;
}

void hf_solver_init(hf_solver *solver)
{
    memset(solver, 0, sizeof *solver);
    solver->root = -1;
}

void hf_solver_free(hf_solver *solver)
{
    invalidate_tree(solver);
    free(solver->text);
    free(solver->freqs);
    free(solver->last_encoded);
    memset(solver, 0, sizeof *solver);
}

/* First index whose symbol is >= symbol. */
static size_t freq_lower_bound(const hf_solver *solver, uint32_t symbol)
{
    size_t low = 0;
    size_t high = solver->freq_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (solver->freqs[middle].symbol < symbol) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return low;
}

static bool reserve_freqs(hf_solver *solver, size_t needed, hf_buffer *message)
{
    if (needed <= solver->freq_capacity) {
        return true;
    }
    size_t capacity = solver->freq_capacity == 0 ? 8 : solver->freq_capacity;
    while (capacity < needed) {
        if (capacity > (size_t)-1 / 2) {
            capacity = needed;
            break;
        }
        capacity *= 2;
    }
    hf_entry *grown = realloc(solver->freqs, capacity * sizeof *grown);
    if (grown == NULL) {
        return solver_oom(message);
    }
    solver->freqs = grown;
    solver->freq_capacity = capacity;
    return true;
}

static bool insert_freq(hf_solver *solver, size_t index, uint32_t symbol, int64_t freq,
                        hf_buffer *message)
{
    if (!reserve_freqs(solver, solver->freq_count + 1, message)) {
        return false;
    }
    for (size_t pos = solver->freq_count; pos > index; pos--) {
        solver->freqs[pos] = solver->freqs[pos - 1];
    }
    solver->freqs[index].symbol = symbol;
    solver->freqs[index].freq = freq;
    solver->freq_count++;
    return true;
}

bool hf_solver_set_text(hf_solver *solver, const hf_slice *text, hf_buffer *message)
{
    size_t count = text == NULL ? 0 : hf_count_code_points(text->ptr, text->len);
    if (count > solver->text_capacity) {
        uint32_t *grown = realloc(solver->text, count * sizeof *grown);
        if (grown == NULL) {
            return solver_oom(message);
        }
        solver->text = grown;
        solver->text_capacity = count;
    }
    size_t out = 0;
    if (text != NULL) {
        size_t index = 0;
        while (index < text->len) {
            uint32_t code_point = 0;
            size_t width = hf_decode_utf8(text->ptr, text->len, index, &code_point);
            solver->text[out++] = code_point;
            index += width;
        }
    }
    solver->text_len = count;

    solver->freq_count = 0;
    for (size_t index = 0; index < count; index++) {
        uint32_t code_point = solver->text[index];
        size_t position = freq_lower_bound(solver, code_point);
        if (position < solver->freq_count && solver->freqs[position].symbol == code_point) {
            solver->freqs[position].freq++;
        } else if (!insert_freq(solver, position, code_point, 1, message)) {
            return false;
        }
    }
    invalidate_tree(solver);
    return true;
}

void hf_solver_clear_text(hf_solver *solver)
{
    solver->text_len = 0;
    solver->freq_count = 0;
    invalidate_tree(solver);
}

bool hf_solver_set_freq(hf_solver *solver, uint32_t symbol, int64_t count, hf_buffer *message)
{
    size_t index = freq_lower_bound(solver, symbol);
    bool found = index < solver->freq_count && solver->freqs[index].symbol == symbol;
    if (count == 0) {
        if (found) {
            for (size_t pos = index; pos + 1 < solver->freq_count; pos++) {
                solver->freqs[pos] = solver->freqs[pos + 1];
            }
            solver->freq_count--;
        }
    } else if (found) {
        solver->freqs[index].freq = count;
    } else if (!insert_freq(solver, index, symbol, count, message)) {
        return false;
    }
    invalidate_tree(solver);
    return true;
}

/* -- binary min-heap of (frequency, order_seq, node_id) ------------------ */

typedef struct {
    hf_heap_item *items;
    size_t size;
    size_t capacity;
    size_t pushes;
    size_t pops;
    size_t comparisons;
} hf_heap;

static void heap_init(hf_heap *heap)
{
    memset(heap, 0, sizeof *heap);
}

static void heap_free(hf_heap *heap)
{
    free(heap->items);
    memset(heap, 0, sizeof *heap);
}

static bool heap_item_less(hf_heap_item left, hf_heap_item right)
{
    if (left.freq != right.freq) {
        return left.freq < right.freq;
    }
    return left.seq < right.seq;
}

static bool heap_push(hf_heap *heap, hf_heap_item item)
{
    heap->pushes++;
    if (heap->size == heap->capacity) {
        size_t capacity = heap->capacity == 0 ? 8 : heap->capacity * 2;
        if (capacity < heap->capacity || capacity > (size_t)-1 / sizeof *heap->items) {
            return false;
        }
        hf_heap_item *grown = realloc(heap->items, capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        heap->items = grown;
        heap->capacity = capacity;
    }
    size_t index = heap->size;
    heap->items[index] = item;
    heap->size++;
    while (index > 0) {
        size_t parent = (index - 1) / 2;
        heap->comparisons++;
        if (heap_item_less(heap->items[index], heap->items[parent])) {
            hf_heap_item swap = heap->items[index];
            heap->items[index] = heap->items[parent];
            heap->items[parent] = swap;
            index = parent;
        } else {
            break;
        }
    }
    return true;
}

static hf_heap_item heap_pop(hf_heap *heap)
{
    heap->pops++;
    hf_heap_item top = heap->items[0];
    heap->size--;
    hf_heap_item last = heap->items[heap->size];
    if (heap->size == 0) {
        return top;
    }
    heap->items[0] = last;
    size_t index = 0;
    for (;;) {
        size_t left = 2 * index + 1;
        if (left >= heap->size) {
            break;
        }
        size_t best = left;
        size_t right = left + 1;
        if (right < heap->size) {
            heap->comparisons++;
            if (heap_item_less(heap->items[right], heap->items[left])) {
                best = right;
            }
        }
        heap->comparisons++;
        if (heap_item_less(heap->items[best], heap->items[index])) {
            hf_heap_item swap = heap->items[index];
            heap->items[index] = heap->items[best];
            heap->items[best] = swap;
            index = best;
        } else {
            break;
        }
    }
    return top;
}

static bool generate_codes(const hf_node *nodes, size_t node_count, int root, size_t count,
                           char **codes, size_t *code_lens, hf_buffer *message)
{
    if (count == 1) {
        codes[0] = malloc(2);
        if (codes[0] == NULL) {
            return solver_oom(message);
        }
        codes[0][0] = '0';
        codes[0][1] = '\0';
        code_lens[0] = 1;
        return true;
    }
    int *stack = malloc(node_count * sizeof *stack);
    char *reversed = malloc(node_count);
    if (stack == NULL || reversed == NULL) {
        free(stack);
        free(reversed);
        return solver_oom(message);
    }
    size_t top = 0;
    stack[top++] = root;
    while (top > 0) {
        int id = stack[--top];
        const hf_node *node = &nodes[id];
        if (node->is_leaf) {
            size_t length = 0;
            int current = id;
            while (nodes[current].parent != -1) {
                reversed[length++] = nodes[current].edge_bit == 1 ? '1' : '0';
                current = nodes[current].parent;
            }
            char *code = malloc(length + 1);
            if (code == NULL) {
                free(stack);
                free(reversed);
                return solver_oom(message);
            }
            for (size_t i = 0; i < length; i++) {
                code[i] = reversed[length - 1 - i];
            }
            code[length] = '\0';
            codes[id] = code;
            code_lens[id] = length;
        } else {
            stack[top++] = node->right;
            stack[top++] = node->left;
        }
    }
    free(stack);
    free(reversed);
    return true;
}

bool hf_solver_build(hf_solver *solver, hf_buffer *message)
{
    size_t count = solver->freq_count;
    if (count == 0) {
        message_set(message, "cannot build a Huffman tree with no symbols.");
        return false;
    }

    size_t max_nodes = 2 * count - 1;
    hf_node *nodes = calloc(max_nodes, sizeof *nodes);
    if (nodes == NULL) {
        return solver_oom(message);
    }
    for (size_t index = 0; index < count; index++) {
        nodes[index].freq = solver->freqs[index].freq;
        nodes[index].seq = index;
        nodes[index].node_id = index;
        nodes[index].left = -1;
        nodes[index].right = -1;
        nodes[index].parent = -1;
        nodes[index].edge_bit = 0;
        nodes[index].is_leaf = true;
        nodes[index].symbol = solver->freqs[index].symbol;
    }

    hf_heap heap;
    heap_init(&heap);
    bool ok = true;
    for (size_t index = 0; index < count && ok; index++) {
        hf_heap_item item = {nodes[index].freq, index, index};
        ok = heap_push(&heap, item);
        if (!ok) {
            solver_oom(message);
        }
    }

    size_t node_count = count;
    size_t merges = 0;
    while (ok && heap.size > 1) {
        hf_heap_item first = heap_pop(&heap);
        hf_heap_item second = heap_pop(&heap);
        if (first.freq > HF_MAX_FREQUENCY - second.freq) {
            message_set(message, "frequency overflow.");
            ok = false;
            break;
        }
        hf_node merged;
        memset(&merged, 0, sizeof merged);
        merged.freq = first.freq + second.freq;
        merged.seq = node_count;
        merged.node_id = node_count;
        merged.left = (int)first.node_id;
        merged.right = (int)second.node_id;
        merged.parent = -1;
        merged.edge_bit = 0;
        merged.is_leaf = false;
        merged.symbol = 0;
        nodes[first.node_id].parent = (int)node_count;
        nodes[first.node_id].edge_bit = 0;
        nodes[second.node_id].parent = (int)node_count;
        nodes[second.node_id].edge_bit = 1;
        nodes[node_count] = merged;
        hf_heap_item item = {merged.freq, node_count, node_count};
        ok = heap_push(&heap, item);
        if (!ok) {
            solver_oom(message);
        }
        node_count++;
        merges++;
    }

    char **codes = NULL;
    size_t *code_lens = NULL;
    if (ok) {
        codes = calloc(count, sizeof *codes);
        code_lens = calloc(count, sizeof *code_lens);
        if (codes == NULL || code_lens == NULL) {
            free(codes);
            free(code_lens);
            ok = solver_oom(message);
        } else {
            ok = generate_codes(nodes, node_count, (int)heap.items[0].node_id, count, codes,
                                code_lens, message);
            if (!ok) {
                for (size_t index = 0; index < count; index++) {
                    free(codes[index]);
                }
                free(codes);
                free(code_lens);
                codes = NULL;
                code_lens = NULL;
            }
        }
    }

    if (!ok) {
        free(nodes);
        heap_free(&heap);
        return false;
    }

    int root = (int)heap.items[0].node_id;

    /* Commit the tree and the counters only after the whole build worked. */
    invalidate_tree(solver);
    solver->nodes = nodes;
    solver->node_count = node_count;
    solver->root = root;
    solver->built = true;
    solver->codes = codes;
    solver->code_lens = code_lens;
    solver->codes_count = count;
    solver->builds++;
    solver->heap_pushes += heap.pushes;
    solver->heap_pops += heap.pops;
    solver->comparisons += heap.comparisons;
    solver->merges += merges;
    heap_free(&heap);
    return true;
}

bool hf_solver_codes(const hf_solver *solver, hf_buffer *out, hf_buffer *message)
{
    if (!solver->built) {
        message_set(message, "no Huffman tree has been built.");
        return false;
    }
    for (size_t index = 0; index < solver->freq_count; index++) {
        uint32_t symbol = solver->freqs[index].symbol;
        if (!append_display_char(out, symbol) || !hf_buffer_append(out, " (")
            || !append_code_point_label(out, symbol) || !hf_buffer_append(out, ", freq=")
            || !hf_buffer_append_i64(out, solver->freqs[index].freq)
            || !hf_buffer_append(out, "): ")
            || !hf_buffer_append_n(out, solver->codes[index], solver->code_lens[index])
            || !hf_buffer_append_char(out, '\n')) {
            return solver_oom(message);
        }
    }
    return true;
}

typedef struct {
    int id;
    size_t depth;
} tree_frame;

bool hf_solver_tree(const hf_solver *solver, hf_buffer *out, hf_buffer *message)
{
    if (!solver->built) {
        message_set(message, "no Huffman tree has been built.");
        return false;
    }
    tree_frame *stack = malloc(solver->node_count * sizeof *stack);
    if (stack == NULL) {
        return solver_oom(message);
    }
    size_t top = 0;
    stack[top].id = solver->root;
    stack[top].depth = 0;
    top++;
    bool ok = true;
    while (top > 0 && ok) {
        top--;
        tree_frame frame = stack[top];
        const hf_node *node = &solver->nodes[frame.id];
        for (size_t pad = 0; pad < frame.depth * 2 && ok; pad++) {
            ok = hf_buffer_append_char(out, ' ');
        }
        if (!ok) {
            break;
        }
        ok = hf_buffer_append(out, "freq=") && hf_buffer_append_i64(out, node->freq);
        if (ok) {
            if (node->is_leaf) {
                ok = hf_buffer_append_char(out, ' ')
                     && append_display_char(out, node->symbol)
                     && hf_buffer_append(out, " (")
                     && append_code_point_label(out, node->symbol)
                     && hf_buffer_append(out, ")\n");
            } else {
                ok = hf_buffer_append(out, " internal\n");
                if (ok) {
                    stack[top].id = node->right;
                    stack[top].depth = frame.depth + 1;
                    top++;
                    stack[top].id = node->left;
                    stack[top].depth = frame.depth + 1;
                    top++;
                }
            }
        }
    }
    free(stack);
    if (!ok) {
        return solver_oom(message);
    }
    return true;
}

bool hf_solver_dump(const hf_solver *solver, hf_buffer *out)
{
    if (!hf_buffer_append(out, "symbols: ") || !hf_buffer_append_size(out, solver->freq_count)
        || !hf_buffer_append(out, "\nbuilt: ")
        || !hf_buffer_append(out, solver->built ? "yes" : "no") || !hf_buffer_append_char(out, '\n')) {
        return false;
    }
    for (size_t index = 0; index < solver->freq_count; index++) {
        uint32_t symbol = solver->freqs[index].symbol;
        if (!append_display_char(out, symbol) || !hf_buffer_append(out, " (")
            || !append_code_point_label(out, symbol) || !hf_buffer_append(out, "): ")
            || !hf_buffer_append_i64(out, solver->freqs[index].freq)
            || !hf_buffer_append_char(out, '\n')) {
            return false;
        }
    }
    return true;
}

static bool message_symbol_not_in_table(hf_buffer *message, uint32_t code_point)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
    if (!hf_buffer_append(message, "symbol ") || !append_display_char(message, code_point)
        || !hf_buffer_append(message, " (") || !append_code_point_label(message, code_point)
        || !hf_buffer_append(message, ") is not in the frequency table.")) {
        message_set(message, "out of memory.");
    }
    return false;
}

bool hf_solver_encode(hf_solver *solver, const hf_slice *text, hf_buffer *out,
                      hf_buffer *message)
{
    if (!solver->built) {
        message_set(message, "no Huffman tree has been built.");
        return false;
    }
    hf_buffer bits;
    hf_buffer_init(&bits);
    bool ok = true;

    if (text == NULL) {
        for (size_t index = 0; index < solver->text_len && ok; index++) {
            uint32_t code_point = solver->text[index];
            size_t position = freq_lower_bound(solver, code_point);
            if (position >= solver->freq_count
                || solver->freqs[position].symbol != code_point) {
                message_symbol_not_in_table(message, code_point);
                ok = false;
                break;
            }
            ok = hf_buffer_append_n(&bits, solver->codes[position],
                                    solver->code_lens[position]);
        }
    } else {
        size_t index = 0;
        while (index < text->len && ok) {
            uint32_t code_point = 0;
            size_t width = hf_decode_utf8(text->ptr, text->len, index, &code_point);
            index += width;
            size_t position = freq_lower_bound(solver, code_point);
            if (position >= solver->freq_count
                || solver->freqs[position].symbol != code_point) {
                message_symbol_not_in_table(message, code_point);
                ok = false;
                break;
            }
            ok = hf_buffer_append_n(&bits, solver->codes[position],
                                    solver->code_lens[position]);
        }
    }

    if (!ok) {
        hf_buffer_free(&bits);
        return false;
    }

    size_t length = bits.length;
    ok = hf_buffer_append_n(out, bits.data == NULL ? "" : bits.data, length)
         && hf_buffer_append_char(out, '\n');
    if (ok) {
        char *saved = realloc(solver->last_encoded, length + 1);
        if (saved == NULL) {
            solver_oom(message);
            hf_buffer_free(&bits);
            return false;
        }
        solver->last_encoded = saved;
        if (length > 0) {
            memcpy(solver->last_encoded, bits.data, length);
        }
        solver->last_encoded[length] = '\0';
        solver->last_encoded_len = length;
        solver->encodes++;
        solver->encoded_bits += (uint64_t)length;
        solver->has_last_code_length = true;
        solver->last_code_length = length;
    } else {
        solver_oom(message);
    }
    hf_buffer_free(&bits);
    return ok;
}

static bool message_unexpected_char(hf_buffer *message, uint32_t code_point)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
    if (!hf_buffer_append(message, "invalid bitstring: unexpected character '")
        || !append_display_char(message, code_point) || !hf_buffer_append(message, "'.")) {
        message_set(message, "out of memory.");
    }
    return false;
}

static bool append_uint32(uint32_t **data, size_t *length, size_t *capacity, uint32_t value)
{
    if (*length == *capacity) {
        size_t grown_capacity = *capacity == 0 ? 16 : *capacity * 2;
        if (grown_capacity < *capacity || grown_capacity > (size_t)-1 / sizeof **data) {
            return false;
        }
        uint32_t *grown = realloc(*data, grown_capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        *data = grown;
        *capacity = grown_capacity;
    }
    (*data)[(*length)++] = value;
    return true;
}

bool hf_solver_decode(hf_solver *solver, const hf_slice *bits, hf_buffer *out,
                      hf_buffer *message)
{
    if (!solver->built) {
        message_set(message, "no Huffman tree has been built.");
        return false;
    }
    const char *raw = bits == NULL ? NULL : bits->ptr;
    size_t raw_len = bits == NULL ? 0 : bits->len;

    uint32_t *decoded = NULL;
    size_t decoded_len = 0;
    size_t decoded_capacity = 0;
    bool ok = true;

    if (solver->nodes[solver->root].is_leaf) {
        /* Single-symbol tree: the only code is "0". */
        uint32_t symbol = solver->nodes[solver->root].symbol;
        size_t index = 0;
        while (index < raw_len && ok) {
            uint32_t code_point = 0;
            size_t width = hf_decode_utf8(raw, raw_len, index, &code_point);
            index += width;
            if (code_point == '0') {
                if (!append_uint32(&decoded, &decoded_len, &decoded_capacity, symbol)) {
                    ok = solver_oom(message);
                }
            } else if (code_point == '1') {
                message_set(message, "invalid bitstring: bit '1' does not match any code.");
                ok = false;
            } else {
                ok = message_unexpected_char(message, code_point);
            }
        }
    } else {
        int current = solver->root;
        size_t index = 0;
        while (index < raw_len && ok) {
            uint32_t code_point = 0;
            size_t width = hf_decode_utf8(raw, raw_len, index, &code_point);
            index += width;
            if (code_point == '0') {
                current = solver->nodes[current].left;
            } else if (code_point == '1') {
                current = solver->nodes[current].right;
            } else {
                ok = message_unexpected_char(message, code_point);
                break;
            }
            if (solver->nodes[current].is_leaf) {
                if (!append_uint32(&decoded, &decoded_len, &decoded_capacity,
                                   solver->nodes[current].symbol)) {
                    ok = solver_oom(message);
                    break;
                }
                current = solver->root;
            }
        }
        if (ok && current != solver->root) {
            message_set(message, "invalid bitstring: incomplete code at end.");
            ok = false;
        }
    }

    if (!ok) {
        free(decoded);
        return false;
    }

    for (size_t index = 0; index < decoded_len && ok; index++) {
        ok = hf_buffer_append_code_point(out, decoded[index]);
    }
    if (ok) {
        ok = hf_buffer_append_char(out, '\n');
    }
    free(decoded);
    if (!ok) {
        return solver_oom(message);
    }
    solver->decodes++;
    solver->decoded_chars += (uint64_t)decoded_len;
    return true;
}

void hf_solver_clear(hf_solver *solver)
{
    solver->text_len = 0;
    solver->freq_count = 0;
    invalidate_tree(solver);
    free(solver->last_encoded);
    solver->last_encoded = NULL;
    solver->last_encoded_len = 0;
    solver->has_last_code_length = false;
    solver->last_code_length = 0;
}

/* 6. The engine ----------------------------------------------------------- */

static bool append_out_oom(hf_buffer *message)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
    error_append(message, "out of memory.");
    return false;
}

bool hf_execute(const hf_source *source, const hf_program *program,
                hf_result *result, hf_buffer *error)
{
    memset(result, 0, sizeof *result);
    hf_buffer_init(&result->output);
    hf_buffer message;
    hf_buffer_init(&message);
    hf_solver solver;
    hf_solver_init(&solver);

    size_t operations = 0;
    bool ok = true;
    for (size_t index = 0; index < program->count && ok; index++) {
        const hf_op *op = &program->ops[index];
        bool failed = false;
        switch (op->kind) {
        case HF_TEXT:
            if (!hf_solver_set_text(&solver,
                                    op->arg_count > 0 ? &op->args[0] : NULL,
                                    &message)) {
                failed = true;
            }
            break;
        case HF_CLEAR_TEXT:
            hf_solver_clear_text(&solver);
            break;
        case HF_FREQ:
            if (!hf_solver_set_freq(&solver, op->symbol, op->freq, &message)) {
                failed = true;
            }
            break;
        case HF_BUILD:
            if (!hf_solver_build(&solver, &message)) {
                failed = true;
            }
            break;
        case HF_CODES:
            if (!hf_solver_codes(&solver, &result->output, &message)) {
                failed = true;
            }
            break;
        case HF_ENCODE:
            if (!hf_solver_encode(&solver, op->arg_count > 0 ? &op->args[0] : NULL,
                                  &result->output, &message)) {
                failed = true;
            }
            break;
        case HF_DECODE:
            if (!hf_solver_decode(&solver, op->arg_count > 0 ? &op->args[0] : NULL,
                                  &result->output, &message)) {
                failed = true;
            }
            break;
        case HF_TREE:
            if (!hf_solver_tree(&solver, &result->output, &message)) {
                failed = true;
            }
            break;
        case HF_DUMP:
            if (!hf_solver_dump(&solver, &result->output)) {
                failed = append_out_oom(&message);
            }
            break;
        case HF_CLEAR:
            hf_solver_clear(&solver);
            break;
        }

        if (failed) {
            error_prefix(error, source, op->line, op->column);
            if (message.data != NULL) {
                (void)hf_buffer_append_n(error, message.data, message.length);
            }
            ok = false;
            break;
        }
        operations++;
    }

    if (!ok) {
        hf_solver_free(&solver);
        hf_buffer_free(&message);
        hf_result_free(result);
        return false;
    }

    result->operations = operations;
    result->builds = solver.builds;
    result->heap_pushes = solver.heap_pushes;
    result->heap_pops = solver.heap_pops;
    result->comparisons = solver.comparisons;
    result->merges = solver.merges;
    result->encodes = solver.encodes;
    result->decodes = solver.decodes;
    result->encoded_bits = solver.encoded_bits;
    result->decoded_chars = solver.decoded_chars;
    result->symbol_count = solver.freq_count;
    result->tree_nodes = solver.built ? solver.node_count : 0;
    result->has_last_code_length = solver.has_last_code_length;
    result->last_code_length = solver.last_code_length;

    hf_solver_free(&solver);
    hf_buffer_free(&message);
    return true;
}

void hf_result_free(hf_result *result)
{
    hf_buffer_free(&result->output);
    memset(result, 0, sizeof *result);
}

/* 7. Renderers ------------------------------------------------------------ */

bool hf_json_quote(hf_buffer *out, const char *text, size_t length)
{
    if (!hf_buffer_append_char(out, '"')) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        unsigned char c = (unsigned char)text[index];
        bool ok;
        switch (c) {
        case '"':
            ok = hf_buffer_append(out, "\\\"");
            break;
        case '\\':
            ok = hf_buffer_append(out, "\\\\");
            break;
        case '\n':
            ok = hf_buffer_append(out, "\\n");
            break;
        case '\r':
            ok = hf_buffer_append(out, "\\r");
            break;
        case '\t':
            ok = hf_buffer_append(out, "\\t");
            break;
        case '\b':
            ok = hf_buffer_append(out, "\\b");
            break;
        case '\f':
            ok = hf_buffer_append(out, "\\f");
            break;
        default:
            if (c < 0x20) {
                char escaped[8];
                snprintf(escaped, sizeof escaped, "\\u%04x", (int)c);
                ok = hf_buffer_append(out, escaped);
            } else {
                ok = hf_buffer_append_char(out, (char)c);
            }
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return hf_buffer_append_char(out, '"');
}

static bool stats_row(hf_buffer *out, const char *key, const char *value)
{
    if (!hf_buffer_append(out, key)) {
        return false;
    }
    size_t width = hf_count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 20; pad++) {
        if (!hf_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return hf_buffer_append(out, "  ") && hf_buffer_append(out, value)
           && hf_buffer_append_char(out, '\n');
}

static bool stats_row_size(hf_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

static bool stats_row_u64(hf_buffer *out, const char *key, uint64_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%llu", (unsigned long long)value);
    return stats_row(out, key, digits);
}

bool hf_render_stats(const hf_result *result, hf_buffer *out)
{
    if (!stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "builds", result->builds)
        || !stats_row_size(out, "heapPushes", result->heap_pushes)
        || !stats_row_size(out, "heapPops", result->heap_pops)
        || !stats_row_size(out, "comparisons", result->comparisons)
        || !stats_row_size(out, "merges", result->merges)
        || !stats_row_size(out, "encodes", result->encodes)
        || !stats_row_size(out, "decodes", result->decodes)
        || !stats_row_u64(out, "encodedBits", result->encoded_bits)
        || !stats_row_u64(out, "decodedChars", result->decoded_chars)
        || !stats_row_size(out, "symbolCount", result->symbol_count)
        || !stats_row_size(out, "treeNodes", result->tree_nodes)) {
        return false;
    }
    if (result->has_last_code_length) {
        return stats_row_size(out, "lastCodeLength", result->last_code_length);
    }
    return stats_row(out, "lastCodeLength", "-");
}

bool hf_render_json(const hf_result *result, hf_buffer *out)
{
    if (!hf_buffer_append(out, "{\n  \"operations\": ")
        || !hf_buffer_append_size(out, result->operations)
        || !hf_buffer_append(out, ",\n  \"builds\": ")
        || !hf_buffer_append_size(out, result->builds)
        || !hf_buffer_append(out, ",\n  \"heapPushes\": ")
        || !hf_buffer_append_size(out, result->heap_pushes)
        || !hf_buffer_append(out, ",\n  \"heapPops\": ")
        || !hf_buffer_append_size(out, result->heap_pops)
        || !hf_buffer_append(out, ",\n  \"comparisons\": ")
        || !hf_buffer_append_size(out, result->comparisons)
        || !hf_buffer_append(out, ",\n  \"merges\": ")
        || !hf_buffer_append_size(out, result->merges)
        || !hf_buffer_append(out, ",\n  \"encodes\": ")
        || !hf_buffer_append_size(out, result->encodes)
        || !hf_buffer_append(out, ",\n  \"decodes\": ")
        || !hf_buffer_append_size(out, result->decodes)
        || !hf_buffer_append(out, ",\n  \"encodedBits\": ")
        || !hf_buffer_append_u64(out, result->encoded_bits)
        || !hf_buffer_append(out, ",\n  \"decodedChars\": ")
        || !hf_buffer_append_u64(out, result->decoded_chars)
        || !hf_buffer_append(out, ",\n  \"symbolCount\": ")
        || !hf_buffer_append_size(out, result->symbol_count)
        || !hf_buffer_append(out, ",\n  \"treeNodes\": ")
        || !hf_buffer_append_size(out, result->tree_nodes)
        || !hf_buffer_append(out, ",\n  \"lastCodeLength\": ")) {
        return false;
    }
    if (result->has_last_code_length) {
        if (!hf_buffer_append_size(out, result->last_code_length)) {
            return false;
        }
    } else if (!hf_buffer_append(out, "null")) {
        return false;
    }
    return hf_buffer_append(out, "\n}\n");
}
