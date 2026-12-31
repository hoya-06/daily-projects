/*
 * Day 19 — N-Queens backtracking solver (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer, UTF-8 helpers
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns and number validation
 *   5. the N-Queens solver: fixed queens, iterative explicit-stack
 *      backtracking with plain boolean constraint arrays, deterministic
 *      counters, solve / count / list / dump
 *   6. the engine: running a program and collecting outputs and statistics
 *   7. stats and JSON renderers
 */
#include "nqueensops.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer, UTF-8 helpers ---------------------------------- */

void nq_buffer_init(nq_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void nq_buffer_free(nq_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(nq_buffer *buffer, size_t extra)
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

bool nq_buffer_append_n(nq_buffer *buffer, const char *text, size_t length)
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

bool nq_buffer_append(nq_buffer *buffer, const char *text)
{
    return nq_buffer_append_n(buffer, text, strlen(text));
}

bool nq_buffer_append_char(nq_buffer *buffer, char c)
{
    return nq_buffer_append_n(buffer, &c, 1);
}

bool nq_buffer_append_size(nq_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return nq_buffer_append_n(buffer, digits, (size_t)written);
}

bool nq_buffer_append_u64(nq_buffer *buffer, uint64_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%llu", (unsigned long long)value);
    if (written < 0) {
        return false;
    }
    return nq_buffer_append_n(buffer, digits, (size_t)written);
}

size_t nq_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point)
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

size_t nq_count_code_points(const char *text, size_t length)
{
    size_t count = 0;
    for (size_t index = 0; index < length; index++) {
        if (((unsigned char)text[index] & 0xC0) != 0x80) {
            count++;
        }
    }
    return count;
}

static void error_reset(nq_buffer *error)
{
    error->length = 0;
    if (error->data != NULL) {
        error->data[0] = '\0';
    }
}

static void error_append(nq_buffer *error, const char *text)
{
    (void)nq_buffer_append(error, text);
}

static void error_append_size(nq_buffer *error, size_t value)
{
    (void)nq_buffer_append_size(error, value);
}

static void error_append_slice(nq_buffer *error, const nq_slice *slice)
{
    (void)nq_buffer_append_n(error, slice->ptr, slice->len);
}

/* Appends "NAME: line N, column M: " to error. */
static void error_prefix(nq_buffer *error, const nq_source *source, size_t line, size_t column)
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
                          nq_buffer *error)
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

bool nq_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          nq_source *source, nq_buffer *error)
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
        nq_source_free(source);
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

bool nq_read_source(const char *path, FILE *stdin_stream, nq_source *source, nq_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        nq_buffer buffer;
        nq_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!nq_buffer_append_n(&buffer, chunk, got)) {
                nq_buffer_free(&buffer);
                error_append(error, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            nq_buffer_free(&buffer);
            error_append(error, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = nq_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, error);
        nq_buffer_free(&buffer);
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

    nq_buffer buffer;
    nq_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!nq_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            nq_buffer_free(&buffer);
            error_append(error, "out of memory while reading '");
            error_append(error, path);
            error_append(error, "'.");
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        nq_buffer_free(&buffer);
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = nq_source_from_bytes(bytes, length, path, source, error);
    nq_buffer_free(&buffer);
    return ok;
}

void nq_source_free(nq_source *source)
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
static size_t column_at(const nq_slice *line, size_t offset)
{
    return nq_count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const nq_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

typedef struct {
    const char *name;
    int arity; /* -1 for list: zero or one token */
    nq_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"size", 1, NQ_SIZE},
    {"place", 2, NQ_PLACE},
    {"remove", 2, NQ_REMOVE},
    {"solve", 0, NQ_SOLVE},
    {"count", 0, NQ_COUNT},
    {"list", -1, NQ_LIST},
    {"dump", 0, NQ_DUMP},
    {"clear", 0, NQ_CLEAR},
};

static const command_info *find_command(const nq_slice *slice)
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
    nq_slice slice;
    size_t start; /* byte offset within the line */
} token;

static size_t scan_tokens(const nq_slice *line, size_t start, token *tokens, size_t limit)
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
static bool parse_non_negative(const nq_source *source, size_t line_number, size_t column,
                               const nq_slice *token_slice, const char *what, uint64_t limit,
                               uint64_t *out, nq_buffer *error)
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
    *out = value;
    return true;
}

/* Appends "invalid WHAT 'TOKEN': must be at least 1." and returns false. */
static bool error_below_one(nq_buffer *error, const nq_source *source, size_t line_number,
                            size_t column, const char *what, const nq_slice *token_slice)
{
    error_prefix(error, source, line_number, column);
    error_append(error, "invalid ");
    error_append(error, what);
    error_append(error, " '");
    error_append_slice(error, token_slice);
    error_append(error, "': must be at least 1.");
    return false;
}

static bool parse_line(const nq_source *source, const nq_slice *line, size_t line_number,
                       nq_op *out, bool *has_op, nq_buffer *error)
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
    nq_slice command = {line->ptr + command_start, index - command_start};
    size_t command_column = column_at(line, command_start);
    size_t command_width = nq_count_code_points(command.ptr, command.len);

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
        /* list [LIMIT]: zero or one token. */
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
            out->number = NQ_DEFAULT_LIST_LIMIT;
            return true;
        }
        const token *limit_token = &tokens[0];
        uint64_t value = 0;
        if (!parse_non_negative(source, line_number, column_at(line, limit_token->start),
                                &limit_token->slice, "limit", (uint64_t)NQ_MAX_LIST_LIMIT,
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

    if (info->kind == NQ_SIZE) {
        const token *size_token = &tokens[0];
        uint64_t value = 0;
        if (!parse_non_negative(source, line_number, column_at(line, size_token->start),
                                &size_token->slice, "size", (uint64_t)NQ_MAX_SIZE, &value,
                                error)) {
            *has_op = false;
            return false;
        }
        if (value < 1) {
            error_below_one(error, source, line_number, column_at(line, size_token->start),
                            "size", &size_token->slice);
            *has_op = false;
            return false;
        }
        out->number = (int)value;
        return true;
    }

    if (info->kind == NQ_PLACE || info->kind == NQ_REMOVE) {
        const token *row_token = &tokens[0];
        const token *col_token = &tokens[1];
        uint64_t row = 0;
        uint64_t col = 0;
        if (!parse_non_negative(source, line_number, column_at(line, row_token->start),
                                &row_token->slice, "row", (uint64_t)(NQ_MAX_SIZE - 1), &row,
                                error)) {
            *has_op = false;
            return false;
        }
        if (!parse_non_negative(source, line_number, column_at(line, col_token->start),
                                &col_token->slice, "column", (uint64_t)(NQ_MAX_SIZE - 1), &col,
                                error)) {
            *has_op = false;
            return false;
        }
        out->row = (int)row;
        out->col = (int)col;
        return true;
    }

    return true;
}

bool nq_parse_source(const nq_source *source, nq_program *program, nq_buffer *error)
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
        nq_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[index], index + 1, &op, &has_op, error)) {
            program->count = count;
            nq_program_free(program);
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

void nq_program_free(nq_program *program)
{
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. The N-Queens solver -------------------------------------------------- */

static void message_reset(nq_buffer *message)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
}

static bool solver_oom(nq_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory.");
    return false;
}

/* Appends a snprintf-formatted message and resets message first. */
static bool message_format(nq_buffer *message, const char *format, ...)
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
    return nq_buffer_append_n(message, text, (size_t)written);
}

void nq_solver_init(nq_solver *solver)
{
    memset(solver, 0, sizeof *solver);
    solver->size = NQ_DEFAULT_SIZE;
    for (int row = 0; row < NQ_MAX_SIZE; row++) {
        solver->fixed[row] = -1;
    }
}

void nq_solver_set_size(nq_solver *solver, int size)
{
    solver->size = size;
    for (int row = 0; row < NQ_MAX_SIZE; row++) {
        solver->fixed[row] = -1;
    }
    solver->has_last_solution = false;
}

void nq_solver_clear(nq_solver *solver)
{
    nq_solver_set_size(solver, NQ_DEFAULT_SIZE);
}

bool nq_solver_place(nq_solver *solver, int row, int column, nq_buffer *message)
{
    int size = solver->size;
    if (row >= size || column >= size) {
        message_format(message, "position (%d, %d) is outside the %d x %d board.",
                       row, column, size, size);
        return false;
    }
    if (solver->fixed[row] == column) {
        message_format(message, "a queen is already fixed at (%d, %d).", row, column);
        return false;
    }
    for (int other_row = 0; other_row < size; other_row++) {
        int other_column = solver->fixed[other_row];
        if (other_column < 0) {
            continue;
        }
        if (other_row == row || other_column == column
            || other_row - other_column == row - column
            || other_row + other_column == row + column) {
            message_format(message,
                           "queen at (%d, %d) conflicts with fixed queen at (%d, %d).",
                           row, column, other_row, other_column);
            return false;
        }
    }
    solver->fixed[row] = column;
    solver->has_last_solution = false;
    return true;
}

bool nq_solver_remove(nq_solver *solver, int row, int column, nq_buffer *message)
{
    int size = solver->size;
    if (row >= size || column >= size) {
        message_format(message, "position (%d, %d) is outside the %d x %d board.",
                       row, column, size, size);
        return false;
    }
    if (solver->fixed[row] != column) {
        message_format(message, "no fixed queen at (%d, %d).", row, column);
        return false;
    }
    solver->fixed[row] = -1;
    solver->has_last_solution = false;
    return true;
}

/* Appends "[c0, c1, ...]\n". */
static bool append_solution_line(nq_buffer *out, const int *solution, int size)
{
    if (!nq_buffer_append_char(out, '[')) {
        return false;
    }
    for (int row = 0; row < size; row++) {
        if (row > 0 && !nq_buffer_append(out, ", ")) {
            return false;
        }
        if (!nq_buffer_append_size(out, (size_t)solution[row])) {
            return false;
        }
    }
    return nq_buffer_append(out, "]\n");
}

/* Appends one line per row: "Q" and "." cells separated by single spaces. */
static bool append_board(nq_buffer *out, const int *solution, int size)
{
    for (int row = 0; row < size; row++) {
        for (int column = 0; column < size; column++) {
            if (column > 0 && !nq_buffer_append_char(out, ' ')) {
                return false;
            }
            if (!nq_buffer_append_char(out, solution[row] == column ? 'Q' : '.')) {
                return false;
            }
        }
        if (!nq_buffer_append_char(out, '\n')) {
            return false;
        }
    }
    return true;
}

bool nq_solver_dump(const nq_solver *solver, nq_buffer *out)
{
    int size = solver->size;
    if (!nq_buffer_append(out, "size: ") || !nq_buffer_append_size(out, (size_t)size)
        || !nq_buffer_append_char(out, '\n') || !nq_buffer_append(out, "fixed: [")) {
        return false;
    }
    bool first = true;
    for (int row = 0; row < size; row++) {
        if (solver->fixed[row] >= 0) {
            if (!first && !nq_buffer_append(out, ", ")) {
                return false;
            }
            if (!nq_buffer_append_char(out, '(') || !nq_buffer_append_size(out, (size_t)row)
                || !nq_buffer_append(out, ", ")
                || !nq_buffer_append_size(out, (size_t)solver->fixed[row])
                || !nq_buffer_append_char(out, ')')) {
                return false;
            }
            first = false;
        }
    }
    if (!nq_buffer_append(out, "]\n") || !nq_buffer_append(out, "board:\n")) {
        return false;
    }
    for (int row = 0; row < size; row++) {
        for (int column = 0; column < size; column++) {
            if (column > 0 && !nq_buffer_append_char(out, ' ')) {
                return false;
            }
            if (!nq_buffer_append_char(out, solver->fixed[row] == column ? 'Q' : '.')) {
                return false;
            }
        }
        if (!nq_buffer_append_char(out, '\n')) {
            return false;
        }
    }
    return true;
}

/* What the search does with a complete solution. */
typedef enum {
    SEARCH_COUNT_ONLY, /* just count (count) */
    SEARCH_SOLVE,      /* first solution: coordinate line + board (solve) */
    SEARCH_LIST        /* coordinate lines only (list) */
} search_mode;

typedef struct {
    nq_solver *solver;
    search_mode mode;
    bool has_limit;
    int limit;
    nq_buffer *out;
    int found;
} search_state;

/*
 * The iterative backtracking walk over an explicit stack of row frames.
 * Returns false only when appending output fails (out of memory).
 */
static bool run_search(search_state *state)
{
    nq_solver *solver = state->solver;
    int size = solver->size;
    bool col_used[NQ_MAX_SIZE] = {false};
    bool diag_sum[2 * NQ_MAX_SIZE - 1] = {false};
    bool diag_diff[2 * NQ_MAX_SIZE - 1] = {false};
    int placed[NQ_MAX_SIZE];
    int next_candidate[NQ_MAX_SIZE] = {0};
    for (int row = 0; row < size; row++) {
        placed[row] = -1;
    }

    int row = 0;
    while (row >= 0) {
        int candidate_count = solver->fixed[row] >= 0 ? 1 : size;
        if (next_candidate[row] >= candidate_count) {
            /* This row is exhausted: step back to the previous row. */
            next_candidate[row] = 0;
            if (row == 0) {
                row = -1;
            } else {
                solver->backtracks++;
                row--;
                int column = placed[row];
                col_used[column] = false;
                diag_sum[row + column] = false;
                diag_diff[row - column + size - 1] = false;
                placed[row] = -1;
            }
            continue;
        }

        int candidate = next_candidate[row];
        next_candidate[row] = candidate + 1;
        int column = solver->fixed[row] >= 0 ? solver->fixed[row] : candidate;

        solver->nodes_visited++;
        solver->constraint_checks++;
        if (col_used[column]) {
            continue;
        }
        solver->constraint_checks++;
        if (diag_sum[row + column]) {
            continue;
        }
        solver->constraint_checks++;
        if (diag_diff[row - column + size - 1]) {
            continue;
        }

        placed[row] = column;
        col_used[column] = true;
        diag_sum[row + column] = true;
        diag_diff[row - column + size - 1] = true;
        solver->placements++;

        if (row == size - 1) {
            state->found++;
            if (state->mode == SEARCH_SOLVE) {
                for (int index = 0; index < size; index++) {
                    solver->last_solution[index] = placed[index];
                }
                solver->has_last_solution = true;
                if (!append_solution_line(state->out, placed, size)
                    || !append_board(state->out, placed, size)) {
                    return false;
                }
            } else if (state->mode == SEARCH_LIST) {
                if (!append_solution_line(state->out, placed, size)) {
                    return false;
                }
            }
            if (state->has_limit && state->found >= state->limit) {
                break;
            }
            /* Undo the last queen and keep looking in the same row. */
            col_used[column] = false;
            diag_sum[row + column] = false;
            diag_diff[row - column + size - 1] = false;
            placed[row] = -1;
        } else {
            row++;
            next_candidate[row] = 0;
        }
    }

    solver->solutions_found += (uint64_t)state->found;
    return true;
}

bool nq_solver_solve(nq_solver *solver, nq_buffer *out, nq_buffer *message)
{
    search_state state;
    memset(&state, 0, sizeof state);
    state.solver = solver;
    state.mode = SEARCH_SOLVE;
    state.has_limit = true;
    state.limit = 1;
    state.out = out;
    solver->has_last_solution = false;
    if (!run_search(&state)) {
        return solver_oom(message);
    }
    if (state.found == 0) {
        if (!nq_buffer_append(out, "no solution.\n")) {
            return solver_oom(message);
        }
    }
    solver->solves++;
    return true;
}

bool nq_solver_count(nq_solver *solver, nq_buffer *out, nq_buffer *message)
{
    if (solver->size > NQ_COUNT_LIMIT) {
        message_reset(message);
        char text[128];
        int written = snprintf(text, sizeof text, "board size %d exceeds the count limit of %d.",
                               solver->size, NQ_COUNT_LIMIT);
        if (written < 0) {
            return solver_oom(message);
        }
        if (!nq_buffer_append_n(message, text, (size_t)written)) {
            return solver_oom(message);
        }
        return false;
    }
    search_state state;
    memset(&state, 0, sizeof state);
    state.solver = solver;
    state.mode = SEARCH_COUNT_ONLY;
    state.has_limit = false;
    state.out = out;
    if (!run_search(&state)) {
        return solver_oom(message);
    }
    if (!nq_buffer_append_size(out, (size_t)state.found) || !nq_buffer_append_char(out, '\n')) {
        return solver_oom(message);
    }
    solver->counts++;
    return true;
}

bool nq_solver_list(nq_solver *solver, int limit, nq_buffer *out, nq_buffer *message)
{
    search_state state;
    memset(&state, 0, sizeof state);
    state.solver = solver;
    state.mode = SEARCH_LIST;
    state.has_limit = true;
    state.limit = limit;
    state.out = out;
    if (!run_search(&state)) {
        return solver_oom(message);
    }
    solver->lists++;
    return true;
}

/* 6. The engine ----------------------------------------------------------- */

static bool append_out_oom(nq_buffer *message)
{
    return solver_oom(message);
}

bool nq_execute(const nq_source *source, const nq_program *program,
                nq_result *result, nq_buffer *error)
{
    memset(result, 0, sizeof *result);
    nq_buffer_init(&result->output);
    nq_buffer message;
    nq_buffer_init(&message);
    nq_solver solver;
    nq_solver_init(&solver);

    size_t operations = 0;
    bool ok = true;
    for (size_t index = 0; index < program->count && ok; index++) {
        const nq_op *op = &program->ops[index];
        bool failed = false;
        message_reset(&message);
        switch (op->kind) {
        case NQ_SIZE:
            nq_solver_set_size(&solver, op->number);
            break;
        case NQ_PLACE:
            if (!nq_solver_place(&solver, op->row, op->col, &message)) {
                failed = true;
            }
            break;
        case NQ_REMOVE:
            if (!nq_solver_remove(&solver, op->row, op->col, &message)) {
                failed = true;
            }
            break;
        case NQ_SOLVE:
            if (!nq_solver_solve(&solver, &result->output, &message)) {
                failed = true;
            }
            break;
        case NQ_COUNT:
            if (!nq_solver_count(&solver, &result->output, &message)) {
                failed = true;
            }
            break;
        case NQ_LIST:
            if (!nq_solver_list(&solver, op->number, &result->output, &message)) {
                failed = true;
            }
            break;
        case NQ_DUMP:
            if (!nq_solver_dump(&solver, &result->output)) {
                failed = append_out_oom(&message);
            }
            break;
        case NQ_CLEAR:
            nq_solver_clear(&solver);
            break;
        }

        if (failed) {
            error_reset(error);
            error_prefix(error, source, op->line, op->column);
            if (message.data != NULL) {
                (void)nq_buffer_append_n(error, message.data, message.length);
            }
            ok = false;
            break;
        }
        operations++;
    }

    if (!ok) {
        nq_buffer_free(&message);
        nq_result_free(result);
        return false;
    }

    result->operations = operations;
    result->solves = solver.solves;
    result->counts = solver.counts;
    result->lists = solver.lists;
    result->nodes_visited = solver.nodes_visited;
    result->placements = solver.placements;
    result->backtracks = solver.backtracks;
    result->constraint_checks = solver.constraint_checks;
    result->solutions_found = solver.solutions_found;
    result->board_size = solver.size;
    result->has_last_solution = solver.has_last_solution;
    for (int index = 0; index < NQ_MAX_SIZE; index++) {
        result->last_solution[index] = solver.last_solution[index];
    }
    int fixed_queens = 0;
    for (int row = 0; row < solver.size; row++) {
        if (solver.fixed[row] >= 0) {
            fixed_queens++;
        }
    }
    result->fixed_queens = fixed_queens;

    nq_buffer_free(&message);
    return true;
}

void nq_result_free(nq_result *result)
{
    nq_buffer_free(&result->output);
    memset(result, 0, sizeof *result);
}

/* 7. Renderers ------------------------------------------------------------ */

static bool append_solution_text(nq_buffer *out, const int *solution, int size)
{
    if (!nq_buffer_append_char(out, '[')) {
        return false;
    }
    for (int row = 0; row < size; row++) {
        if (row > 0 && !nq_buffer_append(out, ", ")) {
            return false;
        }
        if (!nq_buffer_append_size(out, (size_t)solution[row])) {
            return false;
        }
    }
    return nq_buffer_append_char(out, ']');
}

static bool stats_row(nq_buffer *out, const char *key, const char *value)
{
    if (!nq_buffer_append(out, key)) {
        return false;
    }
    size_t width = nq_count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 20; pad++) {
        if (!nq_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return nq_buffer_append(out, "  ") && nq_buffer_append(out, value)
           && nq_buffer_append_char(out, '\n');
}

static bool stats_row_size(nq_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

static bool stats_row_u64(nq_buffer *out, const char *key, uint64_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%llu", (unsigned long long)value);
    return stats_row(out, key, digits);
}

bool nq_render_stats(const nq_result *result, nq_buffer *out)
{
    if (!stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "solves", result->solves)
        || !stats_row_size(out, "counts", result->counts)
        || !stats_row_size(out, "lists", result->lists)
        || !stats_row_u64(out, "nodesVisited", result->nodes_visited)
        || !stats_row_u64(out, "placements", result->placements)
        || !stats_row_u64(out, "backtracks", result->backtracks)
        || !stats_row_u64(out, "constraintChecks", result->constraint_checks)
        || !stats_row_u64(out, "solutionsFound", result->solutions_found)
        || !stats_row_size(out, "boardSize", (size_t)result->board_size)
        || !stats_row_size(out, "fixedQueens", (size_t)result->fixed_queens)) {
        return false;
    }
    nq_buffer value;
    nq_buffer_init(&value);
    bool ok;
    if (result->has_last_solution) {
        ok = append_solution_text(&value, result->last_solution, result->board_size);
    } else {
        ok = nq_buffer_append_char(&value, '-');
    }
    if (ok) {
        ok = stats_row(out, "lastSolution", value.data == NULL ? "" : value.data);
    }
    nq_buffer_free(&value);
    return ok;
}

bool nq_render_json(const nq_result *result, nq_buffer *out)
{
    if (!nq_buffer_append(out, "{\n  \"operations\": ")
        || !nq_buffer_append_size(out, result->operations)
        || !nq_buffer_append(out, ",\n  \"solves\": ")
        || !nq_buffer_append_size(out, result->solves)
        || !nq_buffer_append(out, ",\n  \"counts\": ")
        || !nq_buffer_append_size(out, result->counts)
        || !nq_buffer_append(out, ",\n  \"lists\": ")
        || !nq_buffer_append_size(out, result->lists)
        || !nq_buffer_append(out, ",\n  \"nodesVisited\": ")
        || !nq_buffer_append_u64(out, result->nodes_visited)
        || !nq_buffer_append(out, ",\n  \"placements\": ")
        || !nq_buffer_append_u64(out, result->placements)
        || !nq_buffer_append(out, ",\n  \"backtracks\": ")
        || !nq_buffer_append_u64(out, result->backtracks)
        || !nq_buffer_append(out, ",\n  \"constraintChecks\": ")
        || !nq_buffer_append_u64(out, result->constraint_checks)
        || !nq_buffer_append(out, ",\n  \"solutionsFound\": ")
        || !nq_buffer_append_u64(out, result->solutions_found)
        || !nq_buffer_append(out, ",\n  \"boardSize\": ")
        || !nq_buffer_append_size(out, (size_t)result->board_size)
        || !nq_buffer_append(out, ",\n  \"fixedQueens\": ")
        || !nq_buffer_append_size(out, (size_t)result->fixed_queens)
        || !nq_buffer_append(out, ",\n  \"lastSolution\": ")) {
        return false;
    }
    if (result->has_last_solution) {
        if (!append_solution_text(out, result->last_solution, result->board_size)) {
            return false;
        }
    } else if (!nq_buffer_append(out, "null")) {
        return false;
    }
    return nq_buffer_append(out, "\n}\n");
}
