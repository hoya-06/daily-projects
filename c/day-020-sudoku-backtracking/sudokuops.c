/*
 * Day 20 — Sudoku backtracking solver (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer, UTF-8 helpers
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns and number/puzzle validation
 *   5. the Sudoku solver: givens, iterative explicit-stack backtracking with
 *      plain boolean tables, deterministic counters, solve / count / dump /
 *      candidates
 *   6. the engine: running a program and collecting outputs and statistics
 *   7. stats and JSON renderers
 */
#include "sudokuops.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer, UTF-8 helpers ---------------------------------- */

void sd_buffer_init(sd_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void sd_buffer_free(sd_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(sd_buffer *buffer, size_t extra)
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

bool sd_buffer_append_n(sd_buffer *buffer, const char *text, size_t length)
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

bool sd_buffer_append(sd_buffer *buffer, const char *text)
{
    return sd_buffer_append_n(buffer, text, strlen(text));
}

bool sd_buffer_append_char(sd_buffer *buffer, char c)
{
    return sd_buffer_append_n(buffer, &c, 1);
}

bool sd_buffer_append_size(sd_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return sd_buffer_append_n(buffer, digits, (size_t)written);
}

bool sd_buffer_append_u64(sd_buffer *buffer, uint64_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%llu", (unsigned long long)value);
    if (written < 0) {
        return false;
    }
    return sd_buffer_append_n(buffer, digits, (size_t)written);
}

size_t sd_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point)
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

size_t sd_count_code_points(const char *text, size_t length)
{
    size_t count = 0;
    for (size_t index = 0; index < length; index++) {
        if (((unsigned char)text[index] & 0xC0) != 0x80) {
            count++;
        }
    }
    return count;
}

static void error_reset(sd_buffer *error)
{
    error->length = 0;
    if (error->data != NULL) {
        error->data[0] = '\0';
    }
}

static void error_append(sd_buffer *error, const char *text)
{
    (void)sd_buffer_append(error, text);
}

static void error_append_size(sd_buffer *error, size_t value)
{
    (void)sd_buffer_append_size(error, value);
}

static void error_append_slice(sd_buffer *error, const sd_slice *slice)
{
    (void)sd_buffer_append_n(error, slice->ptr, slice->len);
}

/* Appends "NAME: line N, column M: " to error. */
static void error_prefix(sd_buffer *error, const sd_source *source, size_t line, size_t column)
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
                          sd_buffer *error)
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

bool sd_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          sd_source *source, sd_buffer *error)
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
        sd_source_free(source);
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

bool sd_read_source(const char *path, FILE *stdin_stream, sd_source *source, sd_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        sd_buffer buffer;
        sd_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!sd_buffer_append_n(&buffer, chunk, got)) {
                sd_buffer_free(&buffer);
                error_append(error, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            sd_buffer_free(&buffer);
            error_append(error, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = sd_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, error);
        sd_buffer_free(&buffer);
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

    sd_buffer buffer;
    sd_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!sd_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            sd_buffer_free(&buffer);
            error_append(error, "out of memory while reading '");
            error_append(error, path);
            error_append(error, "'.");
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        sd_buffer_free(&buffer);
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = sd_source_from_bytes(bytes, length, path, source, error);
    sd_buffer_free(&buffer);
    return ok;
}

void sd_source_free(sd_source *source)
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
static size_t column_at(const sd_slice *line, size_t offset)
{
    return sd_count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const sd_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

typedef struct {
    const char *name;
    int arity; /* -1 for count: zero or one token */
    sd_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"set", 3, SD_SET},
    {"unset", 2, SD_UNSET},
    {"puzzle", 1, SD_PUZZLE},
    {"candidates", 2, SD_CANDIDATES},
    {"solve", 0, SD_SOLVE},
    {"count", -1, SD_COUNT},
    {"dump", 0, SD_DUMP},
    {"clear", 0, SD_CLEAR},
};

static const command_info *find_command(const sd_slice *slice)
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
    sd_slice slice;
    size_t start; /* byte offset within the line */
} token;

static size_t scan_tokens(const sd_slice *line, size_t start, token *tokens, size_t limit)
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
static bool parse_non_negative(const sd_source *source, size_t line_number, size_t column,
                               const sd_slice *token_slice, const char *what, uint64_t limit,
                               uint64_t *out, sd_buffer *error)
{
    if (token_slice->len == 0) {
        error_prefix(error, source, line_number, column);
        error_append(error, "invalid ");
        error_append(error, what);
        error_append(error, " '");
        error_append_slice(error, token_slice);
        error_append(error, "': expected a non-negative integer.");
        return false;
    }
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
        if (value > limit / 10 || (value == limit / 10 && digit > limit % 10)) {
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
    *out = value;
    return true;
}

/* Appends "invalid WHAT 'TOKEN': must be at least 1." and returns false. */
static bool error_below_one(sd_buffer *error, const sd_source *source, size_t line_number,
                            size_t column, const char *what, const sd_slice *token_slice)
{
    error_prefix(error, source, line_number, column);
    error_append(error, "invalid ");
    error_append(error, what);
    error_append(error, " '");
    error_append_slice(error, token_slice);
    error_append(error, "': must be at least 1.");
    return false;
}

/*
 * Parses an 81-character puzzle token into 81 digits (0 = empty).
 * On failure appends the complete "NAME: line N, column M: invalid puzzle ..."
 * text to error.
 */
static bool parse_puzzle_token(const sd_source *source, size_t line_number, size_t column,
                               const sd_slice *token_slice, unsigned char *digits,
                               sd_buffer *error)
{
    size_t count = sd_count_code_points(token_slice->ptr, token_slice->len);
    if (count != SD_CELL_COUNT) {
        error_prefix(error, source, line_number, column);
        error_append(error, "invalid puzzle: expected ");
        error_append_size(error, SD_CELL_COUNT);
        error_append(error, " characters, got ");
        error_append_size(error, count);
        error_append(error, ".");
        return false;
    }
    size_t offset = 0;
    for (size_t position = 1; position <= SD_CELL_COUNT; position++) {
        uint32_t code_point = 0;
        size_t width = sd_decode_utf8(token_slice->ptr, token_slice->len, offset, &code_point);
        if (code_point == '0' || code_point == '.') {
            digits[position - 1] = 0;
        } else if (code_point >= '1' && code_point <= '9') {
            digits[position - 1] = (unsigned char)(code_point - '0');
        } else {
            error_prefix(error, source, line_number, column);
            error_append(error, "invalid puzzle: unexpected character '");
            (void)sd_buffer_append_n(error, token_slice->ptr + offset, width);
            error_append(error, "' at position ");
            error_append_size(error, position);
            error_append(error, ".");
            return false;
        }
        offset += width;
    }
    return true;
}

static bool parse_line(const sd_source *source, const sd_slice *line, size_t line_number,
                       sd_op *out, bool *has_op, sd_buffer *error)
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
    sd_slice command = {line->ptr + command_start, index - command_start};
    size_t command_column = column_at(line, command_start);
    size_t command_width = sd_count_code_points(command.ptr, command.len);

    const command_info *info = find_command(&command);
    if (info == NULL) {
        error_prefix(error, source, line_number, command_column);
        error_append(error, "unknown command '");
        error_append_slice(error, &command);
        error_append(error, "'.");
        return false;
    }

    token tokens[8];
    memset(tokens, 0, sizeof tokens);
    size_t limit = info->arity < 0 ? 2 : (size_t)info->arity + 1;
    size_t token_count = scan_tokens(line, index, tokens, limit);

    if (info->arity < 0) {
        /* count [LIMIT]: zero or one token. */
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
        if (token_count == 0) {
            out->number = SD_DEFAULT_COUNT_LIMIT;
            return true;
        }
        const token *limit_token = &tokens[0];
        uint64_t value = 0;
        if (!parse_non_negative(source, line_number, column_at(line, limit_token->start),
                                &limit_token->slice, "limit", (uint64_t)SD_MAX_COUNT_LIMIT,
                                &value, error)) {
            *has_op = false;
            return false;
        }
        if (value < 1) {
            error_below_one(error, source, line_number, column_at(line, limit_token->start),
                            "limit", &limit_token->slice);
            *has_op = false;
            return false;
        }
        out->number = (int)value;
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

    if (info->kind == SD_SET) {
        const token *row_token = &tokens[0];
        const token *col_token = &tokens[1];
        const token *value_token = &tokens[2];
        uint64_t row = 0;
        uint64_t col = 0;
        uint64_t value = 0;
        if (!parse_non_negative(source, line_number, column_at(line, row_token->start),
                                &row_token->slice, "row", (uint64_t)(SD_GRID - 1), &row,
                                error)) {
            *has_op = false;
            return false;
        }
        if (!parse_non_negative(source, line_number, column_at(line, col_token->start),
                                &col_token->slice, "column", (uint64_t)(SD_GRID - 1), &col,
                                error)) {
            *has_op = false;
            return false;
        }
        if (!parse_non_negative(source, line_number, column_at(line, value_token->start),
                                &value_token->slice, "value", 9, &value, error)) {
            *has_op = false;
            return false;
        }
        if (value < 1) {
            error_below_one(error, source, line_number, column_at(line, value_token->start),
                            "value", &value_token->slice);
            *has_op = false;
            return false;
        }
        out->row = (int)row;
        out->col = (int)col;
        out->value = (int)value;
        return true;
    }

    if (info->kind == SD_UNSET || info->kind == SD_CANDIDATES) {
        const token *row_token = &tokens[0];
        const token *col_token = &tokens[1];
        uint64_t row = 0;
        uint64_t col = 0;
        if (!parse_non_negative(source, line_number, column_at(line, row_token->start),
                                &row_token->slice, "row", (uint64_t)(SD_GRID - 1), &row,
                                error)) {
            *has_op = false;
            return false;
        }
        if (!parse_non_negative(source, line_number, column_at(line, col_token->start),
                                &col_token->slice, "column", (uint64_t)(SD_GRID - 1), &col,
                                error)) {
            *has_op = false;
            return false;
        }
        out->row = (int)row;
        out->col = (int)col;
        return true;
    }

    if (info->kind == SD_PUZZLE) {
        const token *puzzle_token = &tokens[0];
        if (!parse_puzzle_token(source, line_number, column_at(line, puzzle_token->start),
                                &puzzle_token->slice, out->puzzle, error)) {
            *has_op = false;
            return false;
        }
        return true;
    }

    return true;
}

bool sd_parse_source(const sd_source *source, sd_program *program, sd_buffer *error)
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
        sd_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[index], index + 1, &op, &has_op, error)) {
            program->count = count;
            sd_program_free(program);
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

void sd_program_free(sd_program *program)
{
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. The Sudoku solver ---------------------------------------------------- */

static void message_reset(sd_buffer *message)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
}

static bool solver_oom(sd_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory.");
    return false;
}

/* Appends a snprintf-formatted message and resets message first. */
static bool message_format(sd_buffer *message, const char *format, ...)
{
    message_reset(message);
    char text[256];
    va_list args;
    va_start(args, format);
    int written = vsnprintf(text, sizeof text, format, args);
    va_end(args);
    if (written < 0) {
        return false;
    }
    if ((size_t)written >= sizeof text) {
        written = (int)sizeof text - 1;
    }
    return sd_buffer_append_n(message, text, (size_t)written);
}

static int box_index(int row, int col)
{
    return (row / 3) * 3 + col / 3;
}

void sd_solver_init(sd_solver *solver)
{
    memset(solver, 0, sizeof *solver);
}

static int solver_given_count(const sd_solver *solver)
{
    int count = 0;
    for (int index = 0; index < SD_CELL_COUNT; index++) {
        if (solver->given[index] != 0) {
            count++;
        }
    }
    return count;
}

/* First given in row-major order conflicting with (row, col, value), or -1. */
static int find_conflict(const unsigned char *board, int row, int col, int value)
{
    int box = box_index(row, col);
    for (int index = 0; index < SD_CELL_COUNT; index++) {
        if (board[index] != value) {
            continue;
        }
        int other_row = index / SD_GRID;
        int other_col = index % SD_GRID;
        if (other_row == row || other_col == col
            || box_index(other_row, other_col) == box) {
            return index;
        }
    }
    return -1;
}

bool sd_solver_set_cell(sd_solver *solver, int row, int col, int value, sd_buffer *message)
{
    int index = row * SD_GRID + col;
    if (solver->given[index] != 0) {
        message_format(message, "a given is already set at (%d, %d).", row, col);
        return false;
    }
    int conflict = find_conflict(solver->given, row, col, value);
    if (conflict >= 0) {
        message_format(message, "given at (%d, %d) conflicts with given at (%d, %d).",
                       row, col, conflict / SD_GRID, conflict % SD_GRID);
        return false;
    }
    solver->given[index] = (unsigned char)value;
    solver->has_last_solution = false;
    return true;
}

bool sd_solver_unset_cell(sd_solver *solver, int row, int col, sd_buffer *message)
{
    int index = row * SD_GRID + col;
    if (solver->given[index] == 0) {
        message_format(message, "no given at (%d, %d).", row, col);
        return false;
    }
    solver->given[index] = 0;
    solver->has_last_solution = false;
    return true;
}

bool sd_solver_load_puzzle(sd_solver *solver, const unsigned char *digits, sd_buffer *message)
{
    for (int index = 0; index < SD_CELL_COUNT; index++) {
        int value = digits[index];
        if (value == 0) {
            continue;
        }
        int row = index / SD_GRID;
        int col = index % SD_GRID;
        int box = box_index(row, col);
        for (int earlier = 0; earlier < index; earlier++) {
            if (digits[earlier] != value) {
                continue;
            }
            int other_row = earlier / SD_GRID;
            int other_col = earlier % SD_GRID;
            if (other_row == row || other_col == col
                || box_index(other_row, other_col) == box) {
                message_format(message, "given at (%d, %d) conflicts with given at (%d, %d).",
                               row, col, other_row, other_col);
                return false;
            }
        }
    }
    memcpy(solver->given, digits, SD_CELL_COUNT);
    solver->has_last_solution = false;
    return true;
}

void sd_solver_clear(sd_solver *solver)
{
    memset(solver->given, 0, sizeof solver->given);
    solver->has_last_solution = false;
}

int sd_solver_candidates(const sd_solver *solver, int row, int col, int out_digits[9])
{
    int index = row * SD_GRID + col;
    if (solver->given[index] != 0) {
        out_digits[0] = solver->given[index];
        return 1;
    }
    bool used[10] = {false};
    for (int other_col = 0; other_col < SD_GRID; other_col++) {
        used[solver->given[row * SD_GRID + other_col]] = true;
    }
    for (int other_row = 0; other_row < SD_GRID; other_row++) {
        used[solver->given[other_row * SD_GRID + col]] = true;
    }
    for (int other_row = (row / 3) * 3; other_row < (row / 3) * 3 + 3; other_row++) {
        for (int other_col = (col / 3) * 3; other_col < (col / 3) * 3 + 3; other_col++) {
            used[solver->given[other_row * SD_GRID + other_col]] = true;
        }
    }
    int count = 0;
    for (int digit = 1; digit <= 9; digit++) {
        if (!used[digit]) {
            out_digits[count++] = digit;
        }
    }
    return count;
}

static bool append_border(sd_buffer *out)
{
    return sd_buffer_append(out, "+-------+-------+-------+\n");
}

static bool append_grid(sd_buffer *out, const unsigned char *board)
{
    if (!append_border(out)) {
        return false;
    }
    for (int row = 0; row < SD_GRID; row++) {
        if (row > 0 && row % 3 == 0 && !append_border(out)) {
            return false;
        }
        if (!sd_buffer_append(out, "|")) {
            return false;
        }
        for (int col = 0; col < SD_GRID; col++) {
            if (col % 3 == 0 && !sd_buffer_append(out, " ")) {
                return false;
            }
            int value = board[row * SD_GRID + col];
            if (!sd_buffer_append_char(out, value == 0 ? '.' : (char)('0' + value))) {
                return false;
            }
            if (!sd_buffer_append_char(out, ' ')) {
                return false;
            }
            if (col % 3 == 2 && !sd_buffer_append_char(out, '|')) {
                return false;
            }
        }
        if (!sd_buffer_append_char(out, '\n')) {
            return false;
        }
    }
    return append_border(out);
}

bool sd_solver_dump(const sd_solver *solver, sd_buffer *out)
{
    int given_count = solver_given_count(solver);
    if (!sd_buffer_append(out, "givens: ") || !sd_buffer_append_size(out, (size_t)given_count)
        || !sd_buffer_append_char(out, '\n') || !sd_buffer_append(out, "empty: ")
        || !sd_buffer_append_size(out, (size_t)(SD_CELL_COUNT - given_count))
        || !sd_buffer_append_char(out, '\n') || !sd_buffer_append(out, "board:\n")) {
        return false;
    }
    return append_grid(out, solver->given);
}

typedef enum {
    SEARCH_SOLVE, /* first solution: grid + last solution */
    SEARCH_COUNT  /* count solutions up to the limit */
} search_mode;

typedef struct {
    sd_solver *solver;
    search_mode mode;
    int limit;
    sd_buffer *out;
    int found;
    bool capped;
} search_state;

/* Writes the current solution board into board. */
static void build_solution(const sd_solver *solver, const int *cell_row, const int *cell_col,
                           const int *placed, int count_cells, unsigned char *board)
{
    memcpy(board, solver->given, SD_CELL_COUNT);
    for (int index = 0; index < count_cells; index++) {
        board[cell_row[index] * SD_GRID + cell_col[index]] = (unsigned char)placed[index];
    }
}

static void remember_solution(sd_solver *solver, const unsigned char *board)
{
    for (int index = 0; index < SD_CELL_COUNT; index++) {
        solver->last_solution[index] = (char)('0' + board[index]);
    }
    solver->last_solution[SD_CELL_COUNT] = '\0';
    solver->has_last_solution = true;
}

/*
 * The iterative backtracking walk over an explicit stack of empty-cell
 * frames. Returns false only when appending output fails (out of memory).
 */
static bool run_search(search_state *state)
{
    sd_solver *solver = state->solver;
    bool row_used[SD_GRID][10];
    bool col_used[SD_GRID][10];
    bool box_used[SD_BOX_COUNT][10];
    memset(row_used, 0, sizeof row_used);
    memset(col_used, 0, sizeof col_used);
    memset(box_used, 0, sizeof box_used);
    int cell_row[SD_CELL_COUNT];
    int cell_col[SD_CELL_COUNT];
    int cell_box[SD_CELL_COUNT];
    int count_cells = 0;

    for (int index = 0; index < SD_CELL_COUNT; index++) {
        int value = solver->given[index];
        int row = index / SD_GRID;
        int col = index % SD_GRID;
        int box = box_index(row, col);
        if (value != 0) {
            row_used[row][value] = true;
            col_used[col][value] = true;
            box_used[box][value] = true;
        } else {
            cell_row[count_cells] = row;
            cell_col[count_cells] = col;
            cell_box[count_cells] = box;
            count_cells++;
        }
    }

    if (count_cells == 0) {
        /* A completed, conflict-free board is its own single solution. */
        state->found = 1;
        if (state->found >= state->limit) {
            state->capped = true;
        }
        if (state->mode == SEARCH_SOLVE) {
            unsigned char board[SD_CELL_COUNT];
            memcpy(board, solver->given, SD_CELL_COUNT);
            remember_solution(solver, board);
            if (!append_grid(state->out, board)) {
                return false;
            }
        }
        solver->solutions_found += 1;
        return true;
    }

    int next_digit[SD_CELL_COUNT];
    int placed[SD_CELL_COUNT];
    for (int index = 0; index < count_cells; index++) {
        next_digit[index] = 1;
        placed[index] = 0;
    }
    int cell = 0;
    while (cell >= 0) {
        if (next_digit[cell] > 9) {
            /* This cell is exhausted: step back to the previous cell. */
            next_digit[cell] = 1;
            if (cell == 0) {
                cell = -1;
            } else {
                solver->backtracks++;
                cell--;
                int row = cell_row[cell];
                int col = cell_col[cell];
                int box = cell_box[cell];
                int digit = placed[cell];
                row_used[row][digit] = false;
                col_used[col][digit] = false;
                box_used[box][digit] = false;
                placed[cell] = 0;
            }
            continue;
        }

        int digit = next_digit[cell];
        next_digit[cell] = digit + 1;
        int row = cell_row[cell];
        int col = cell_col[cell];
        int box = cell_box[cell];

        solver->nodes_visited++;
        solver->constraint_checks++;
        if (row_used[row][digit]) {
            continue;
        }
        solver->constraint_checks++;
        if (col_used[col][digit]) {
            continue;
        }
        solver->constraint_checks++;
        if (box_used[box][digit]) {
            continue;
        }

        placed[cell] = digit;
        row_used[row][digit] = true;
        col_used[col][digit] = true;
        box_used[box][digit] = true;
        solver->placements++;

        if (cell == count_cells - 1) {
            state->found++;
            if (state->mode == SEARCH_SOLVE) {
                unsigned char board[SD_CELL_COUNT];
                build_solution(solver, cell_row, cell_col, placed, count_cells, board);
                remember_solution(solver, board);
                if (!append_grid(state->out, board)) {
                    return false;
                }
            }
            if (state->found >= state->limit) {
                state->capped = true;
                break;
            }
            /* Undo the last digit and keep looking in the same cell. */
            row_used[row][digit] = false;
            col_used[col][digit] = false;
            box_used[box][digit] = false;
            placed[cell] = 0;
        } else {
            cell++;
            next_digit[cell] = 1;
        }
    }

    solver->solutions_found += (uint64_t)state->found;
    return true;
}

bool sd_solver_solve(sd_solver *solver, sd_buffer *out, sd_buffer *message)
{
    search_state state;
    memset(&state, 0, sizeof state);
    state.solver = solver;
    state.mode = SEARCH_SOLVE;
    state.limit = 1;
    state.out = out;
    solver->has_last_solution = false;
    if (!run_search(&state)) {
        return solver_oom(message);
    }
    if (state.found == 0) {
        if (!sd_buffer_append(out, "no solution.\n")) {
            return solver_oom(message);
        }
    }
    solver->solves++;
    return true;
}

bool sd_solver_count(sd_solver *solver, int limit, sd_buffer *out, sd_buffer *message)
{
    search_state state;
    memset(&state, 0, sizeof state);
    state.solver = solver;
    state.mode = SEARCH_COUNT;
    state.limit = limit;
    state.out = out;
    if (!run_search(&state)) {
        return solver_oom(message);
    }
    if (!sd_buffer_append_size(out, (size_t)state.found)
        || !sd_buffer_append(out, state.capped ? " (capped)\n" : " (exact)\n")) {
        return solver_oom(message);
    }
    solver->counts++;
    return true;
}

/* 6. The engine ----------------------------------------------------------- */

bool sd_execute(const sd_source *source, const sd_program *program,
                sd_result *result, sd_buffer *error)
{
    memset(result, 0, sizeof *result);
    sd_buffer_init(&result->output);
    sd_buffer message;
    sd_buffer_init(&message);
    sd_solver solver;
    sd_solver_init(&solver);

    size_t operations = 0;
    bool ok = true;
    for (size_t index = 0; index < program->count && ok; index++) {
        const sd_op *op = &program->ops[index];
        bool failed = false;
        message_reset(&message);
        switch (op->kind) {
        case SD_SET:
            if (!sd_solver_set_cell(&solver, op->row, op->col, op->value, &message)) {
                failed = true;
            }
            break;
        case SD_UNSET:
            if (!sd_solver_unset_cell(&solver, op->row, op->col, &message)) {
                failed = true;
            }
            break;
        case SD_PUZZLE:
            if (!sd_solver_load_puzzle(&solver, op->puzzle, &message)) {
                failed = true;
            }
            break;
        case SD_CANDIDATES: {
            int digits[9];
            int count = sd_solver_candidates(&solver, op->row, op->col, digits);
            bool appended = sd_buffer_append_char(&result->output, '[');
            for (int d = 0; d < count && appended; d++) {
                if (d > 0) {
                    appended = sd_buffer_append(&result->output, ", ");
                }
                if (appended) {
                    appended = sd_buffer_append_size(&result->output, (size_t)digits[d]);
                }
            }
            if (!appended || !sd_buffer_append(&result->output, "]\n")) {
                failed = solver_oom(&message);
            }
            break;
        }
        case SD_SOLVE:
            if (!sd_solver_solve(&solver, &result->output, &message)) {
                failed = true;
            }
            break;
        case SD_COUNT:
            if (!sd_solver_count(&solver, op->number, &result->output, &message)) {
                failed = true;
            }
            break;
        case SD_DUMP:
            if (!sd_solver_dump(&solver, &result->output)) {
                failed = solver_oom(&message);
            }
            break;
        case SD_CLEAR:
            sd_solver_clear(&solver);
            break;
        }

        if (failed) {
            error_reset(error);
            error_prefix(error, source, op->line, op->column);
            if (message.data != NULL) {
                (void)sd_buffer_append_n(error, message.data, message.length);
            }
            ok = false;
            break;
        }
        operations++;
    }

    if (!ok) {
        sd_buffer_free(&message);
        sd_result_free(result);
        return false;
    }

    result->operations = operations;
    result->solves = solver.solves;
    result->counts = solver.counts;
    result->nodes_visited = solver.nodes_visited;
    result->placements = solver.placements;
    result->backtracks = solver.backtracks;
    result->constraint_checks = solver.constraint_checks;
    result->solutions_found = solver.solutions_found;
    result->given_count = solver_given_count(&solver);
    result->empty_cells = SD_CELL_COUNT - result->given_count;
    result->has_last_solution = solver.has_last_solution;
    memcpy(result->last_solution, solver.last_solution, sizeof result->last_solution);

    sd_buffer_free(&message);
    return true;
}

void sd_result_free(sd_result *result)
{
    sd_buffer_free(&result->output);
    memset(result, 0, sizeof *result);
}

/* 7. Renderers ------------------------------------------------------------ */

static bool stats_row(sd_buffer *out, const char *key, const char *value)
{
    if (!sd_buffer_append(out, key)) {
        return false;
    }
    size_t width = sd_count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 20; pad++) {
        if (!sd_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return sd_buffer_append(out, "  ") && sd_buffer_append(out, value)
           && sd_buffer_append_char(out, '\n');
}

static bool stats_row_size(sd_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

static bool stats_row_u64(sd_buffer *out, const char *key, uint64_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%llu", (unsigned long long)value);
    return stats_row(out, key, digits);
}

bool sd_render_stats(const sd_result *result, sd_buffer *out)
{
    return stats_row_size(out, "operations", result->operations)
           && stats_row_size(out, "solves", result->solves)
           && stats_row_size(out, "counts", result->counts)
           && stats_row_u64(out, "nodesVisited", result->nodes_visited)
           && stats_row_u64(out, "placements", result->placements)
           && stats_row_u64(out, "backtracks", result->backtracks)
           && stats_row_u64(out, "constraintChecks", result->constraint_checks)
           && stats_row_u64(out, "solutionsFound", result->solutions_found)
           && stats_row_size(out, "givenCount", (size_t)result->given_count)
           && stats_row_size(out, "emptyCells", (size_t)result->empty_cells)
           && stats_row(out, "lastSolution",
                        result->has_last_solution ? result->last_solution : "-");
}

bool sd_render_json(const sd_result *result, sd_buffer *out)
{
    if (!sd_buffer_append(out, "{\n  \"operations\": ")
        || !sd_buffer_append_size(out, result->operations)
        || !sd_buffer_append(out, ",\n  \"solves\": ")
        || !sd_buffer_append_size(out, result->solves)
        || !sd_buffer_append(out, ",\n  \"counts\": ")
        || !sd_buffer_append_size(out, result->counts)
        || !sd_buffer_append(out, ",\n  \"nodesVisited\": ")
        || !sd_buffer_append_u64(out, result->nodes_visited)
        || !sd_buffer_append(out, ",\n  \"placements\": ")
        || !sd_buffer_append_u64(out, result->placements)
        || !sd_buffer_append(out, ",\n  \"backtracks\": ")
        || !sd_buffer_append_u64(out, result->backtracks)
        || !sd_buffer_append(out, ",\n  \"constraintChecks\": ")
        || !sd_buffer_append_u64(out, result->constraint_checks)
        || !sd_buffer_append(out, ",\n  \"solutionsFound\": ")
        || !sd_buffer_append_u64(out, result->solutions_found)
        || !sd_buffer_append(out, ",\n  \"givenCount\": ")
        || !sd_buffer_append_size(out, (size_t)result->given_count)
        || !sd_buffer_append(out, ",\n  \"emptyCells\": ")
        || !sd_buffer_append_size(out, (size_t)result->empty_cells)
        || !sd_buffer_append(out, ",\n  \"lastSolution\": ")) {
        return false;
    }
    if (result->has_last_solution) {
        if (!sd_buffer_append_char(out, '"') || !sd_buffer_append(out, result->last_solution)
            || !sd_buffer_append_char(out, '"')) {
            return false;
        }
    } else if (!sd_buffer_append(out, "null")) {
        return false;
    }
    return sd_buffer_append(out, "\n}\n");
}
