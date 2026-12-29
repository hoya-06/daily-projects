/*
 * Day 17 — Levenshtein edit distance and sequence alignment solver (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer, UTF-8 helpers and slice comparison
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns and number validation
 *   5. the edit-distance solver: code-point sequences, full bottom-up 2-D DP
 *      table, 4,000,000-cell cap, deterministic diagonal/delete/insert
 *      backtrack, alignment/ops/table/dump rendering
 *   6. the engine: running a program and collecting outputs and statistics
 *   7. stats and JSON renderers
 */
#include "editops.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer, UTF-8 helpers and slice comparison -------------- */

void ed_buffer_init(ed_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void ed_buffer_free(ed_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(ed_buffer *buffer, size_t extra)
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

bool ed_buffer_append_n(ed_buffer *buffer, const char *text, size_t length)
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

bool ed_buffer_append(ed_buffer *buffer, const char *text)
{
    return ed_buffer_append_n(buffer, text, strlen(text));
}

bool ed_buffer_append_char(ed_buffer *buffer, char c)
{
    return ed_buffer_append_n(buffer, &c, 1);
}

bool ed_buffer_append_size(ed_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return ed_buffer_append_n(buffer, digits, (size_t)written);
}

bool ed_buffer_append_i64(ed_buffer *buffer, int64_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%lld", (long long)value);
    if (written < 0) {
        return false;
    }
    return ed_buffer_append_n(buffer, digits, (size_t)written);
}

size_t ed_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point)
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

bool ed_buffer_append_code_point(ed_buffer *buffer, uint32_t code_point)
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
    return ed_buffer_append_n(buffer, (const char *)bytes, length);
}

int ed_slice_compare(ed_slice left, ed_slice right)
{
    size_t limit = left.len < right.len ? left.len : right.len;
    int cmp = limit == 0 ? 0 : memcmp(left.ptr, right.ptr, limit);
    if (cmp != 0) {
        return cmp < 0 ? -1 : 1;
    }
    if (left.len < right.len) {
        return -1;
    }
    if (left.len > right.len) {
        return 1;
    }
    return 0;
}

bool ed_slice_equal(ed_slice left, ed_slice right)
{
    return left.len == right.len
           && (left.len == 0 || memcmp(left.ptr, right.ptr, left.len) == 0);
}

static void error_reset(ed_buffer *error)
{
    error->length = 0;
    if (error->data != NULL) {
        error->data[0] = '\0';
    }
}

static void message_reset(ed_buffer *message)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
}

static void error_append(ed_buffer *error, const char *text)
{
    (void)ed_buffer_append(error, text);
}

static void error_append_size(ed_buffer *error, size_t value)
{
    (void)ed_buffer_append_size(error, value);
}

static void error_append_slice(ed_buffer *error, const ed_slice *slice)
{
    (void)ed_buffer_append_n(error, slice->ptr, slice->len);
}

/* Appends "NAME: line N, column M: " to error. */
static void error_prefix(ed_buffer *error, const ed_source *source, size_t line, size_t column)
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
                          ed_buffer *error)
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

bool ed_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          ed_source *source, ed_buffer *error)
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
        ed_source_free(source);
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

bool ed_read_source(const char *path, FILE *stdin_stream, ed_source *source, ed_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        ed_buffer buffer;
        ed_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!ed_buffer_append_n(&buffer, chunk, got)) {
                ed_buffer_free(&buffer);
                error_append(error, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            ed_buffer_free(&buffer);
            error_append(error, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = ed_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, error);
        ed_buffer_free(&buffer);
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

    ed_buffer buffer;
    ed_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!ed_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            ed_buffer_free(&buffer);
            error_append(error, "out of memory while reading '");
            error_append(error, path);
            error_append(error, "'.");
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        ed_buffer_free(&buffer);
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = ed_source_from_bytes(bytes, length, path, source, error);
    ed_buffer_free(&buffer);
    return ok;
}

void ed_source_free(ed_source *source)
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

static size_t count_code_points(const char *text, size_t length)
{
    size_t count = 0;
    for (size_t index = 0; index < length; index++) {
        if (((unsigned char)text[index] & 0xC0) != 0x80) {
            count++;
        }
    }
    return count;
}

/* 1-based code-point column of byte offset `offset` within a line. */
static size_t column_at(const ed_slice *line, size_t offset)
{
    return count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const ed_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

typedef struct {
    const char *name;
    int arity; /* -1 for setA / setB: zero or one token */
    ed_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"setA", -1, ED_SET_A},
    {"setB", -1, ED_SET_B},
    {"clearA", 0, ED_CLEAR_A},
    {"clearB", 0, ED_CLEAR_B},
    {"costs", 3, ED_COSTS},
    {"distance", 0, ED_DISTANCE},
    {"align", 0, ED_ALIGN},
    {"ops", 0, ED_OPS},
    {"table", 0, ED_TABLE},
    {"dump", 0, ED_DUMP},
    {"clear", 0, ED_CLEAR},
};

static const command_info *find_command(const ed_slice *slice)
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
    ed_slice slice;
    size_t start; /* byte offset within the line */
} token;

static size_t scan_tokens(const ed_slice *line, size_t start, token *tokens, size_t limit)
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
static bool parse_non_negative(const ed_source *source, size_t line_number, size_t column,
                               const ed_slice *token, const char *what, uint64_t limit,
                               int64_t *out, ed_buffer *error)
{
    for (size_t index = 0; index < token->len; index++) {
        char c = token->ptr[index];
        if (c < '0' || c > '9') {
            error_prefix(error, source, line_number, column);
            error_append(error, "invalid ");
            error_append(error, what);
            error_append(error, " '");
            error_append_slice(error, token);
            error_append(error, "': expected a non-negative integer.");
            return false;
        }
    }
    uint64_t value = 0;
    for (size_t index = 0; index < token->len; index++) {
        uint64_t digit = (uint64_t)(token->ptr[index] - '0');
        if (value > (limit - digit) / 10) {
            error_prefix(error, source, line_number, column);
            error_append(error, "invalid ");
            error_append(error, what);
            error_append(error, " '");
            error_append_slice(error, token);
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

static bool parse_line(const ed_source *source, const ed_slice *line, size_t line_number,
                       ed_op *out, bool *has_op, ed_buffer *error)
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
    ed_slice command = {line->ptr + command_start, index - command_start};
    size_t command_column = column_at(line, command_start);
    size_t command_width = count_code_points(command.ptr, command.len);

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
        /* setA [STR] / setB [STR]: zero or one token. */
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

    if (info->kind == ED_COSTS) {
        int64_t ins = 0;
        int64_t del = 0;
        int64_t sub = 0;
        if (!parse_non_negative(source, line_number, column_at(line, tokens[0].start),
                                &tokens[0].slice, "cost", (uint64_t)ED_MAX_COST, &ins, error)
            || !parse_non_negative(source, line_number, column_at(line, tokens[1].start),
                                   &tokens[1].slice, "cost", (uint64_t)ED_MAX_COST, &del, error)
            || !parse_non_negative(source, line_number, column_at(line, tokens[2].start),
                                   &tokens[2].slice, "cost", (uint64_t)ED_MAX_COST, &sub,
                                   error)) {
            *has_op = false;
            return false;
        }
        out->ins_cost = ins;
        out->del_cost = del;
        out->sub_cost = sub;
        return true;
    }
    return true;
}

bool ed_parse_source(const ed_source *source, ed_program *program, ed_buffer *error)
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
        ed_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[index], index + 1, &op, &has_op, error)) {
            program->count = count;
            ed_program_free(program);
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

void ed_program_free(ed_program *program)
{
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. The edit-distance solver --------------------------------------------- */

static bool solver_oom(ed_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory.");
    return false;
}

/* Replaces *data (code-point array) with the code points of text. */
static bool copy_code_points(ed_slice text, uint32_t **data, size_t *length, size_t *capacity,
                             ed_buffer *message)
{
    size_t count = count_code_points(text.ptr, text.len);
    if (count > *capacity) {
        uint32_t *grown = realloc(*data, count * sizeof *grown);
        if (grown == NULL) {
            return solver_oom(message);
        }
        *data = grown;
        *capacity = count;
    }
    size_t out = 0;
    size_t index = 0;
    while (index < text.len) {
        uint32_t code_point = 0;
        size_t width = ed_decode_utf8(text.ptr, text.len, index, &code_point);
        (*data)[out++] = code_point;
        index += width;
    }
    *length = count;
    return true;
}

void ed_solver_init(ed_solver *solver)
{
    memset(solver, 0, sizeof *solver);
    solver->ins_cost = 1;
    solver->del_cost = 1;
    solver->sub_cost = 1;
}

void ed_solver_free(ed_solver *solver)
{
    free(solver->a);
    free(solver->b);
    memset(solver, 0, sizeof *solver);
}

void ed_solver_clear(ed_solver *solver)
{
    solver->a_len = 0;
    solver->b_len = 0;
    solver->ins_cost = 1;
    solver->del_cost = 1;
    solver->sub_cost = 1;
    solver->has_last = false;
    solver->last_distance = 0;
}

bool ed_solver_set_a(ed_solver *solver, ed_slice text, ed_buffer *message)
{
    return copy_code_points(text, &solver->a, &solver->a_len, &solver->a_capacity, message);
}

bool ed_solver_set_b(ed_solver *solver, ed_slice text, ed_buffer *message)
{
    return copy_code_points(text, &solver->b, &solver->b_len, &solver->b_capacity, message);
}

void ed_solver_clear_a(ed_solver *solver)
{
    solver->a_len = 0;
}

void ed_solver_clear_b(ed_solver *solver)
{
    solver->b_len = 0;
}

void ed_solver_set_costs(ed_solver *solver, int64_t ins, int64_t del, int64_t sub)
{
    solver->ins_cost = ins;
    solver->del_cost = del;
    solver->sub_cost = sub;
}

static bool append_code_point_row(ed_buffer *out, const char *label, const uint32_t *sequence,
                                  size_t length)
{
    if (!ed_buffer_append(out, label) || !ed_buffer_append_char(out, ':')) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        if (!ed_buffer_append_char(out, ' ')
            || !ed_buffer_append_code_point(out, sequence[index])) {
            return false;
        }
    }
    return ed_buffer_append_char(out, '\n');
}

bool ed_solver_dump(const ed_solver *solver, ed_buffer *out)
{
    return append_code_point_row(out, "A", solver->a, solver->a_len)
           && append_code_point_row(out, "B", solver->b, solver->b_len)
           && ed_buffer_append(out, "costs: ") && ed_buffer_append_i64(out, solver->ins_cost)
           && ed_buffer_append_char(out, ' ') && ed_buffer_append_i64(out, solver->del_cost)
           && ed_buffer_append_char(out, ' ') && ed_buffer_append_i64(out, solver->sub_cost)
           && ed_buffer_append_char(out, '\n');
}

/* One alignment column; source and target are used per kind (gap = unused). */
typedef enum {
    ED_STEP_KEEP,
    ED_STEP_REPLACE,
    ED_STEP_DELETE,
    ED_STEP_INSERT
} ed_step_kind;

typedef struct {
    ed_step_kind kind;
    uint32_t source;
    uint32_t target;
} ed_step;

typedef struct {
    ed_step *items;
    size_t count;
    size_t capacity;
} ed_steps;

static void steps_init(ed_steps *steps)
{
    steps->items = NULL;
    steps->count = 0;
    steps->capacity = 0;
}

static void steps_free(ed_steps *steps)
{
    free(steps->items);
    steps->items = NULL;
    steps->count = 0;
    steps->capacity = 0;
}

static bool steps_push(ed_steps *steps, ed_step step)
{
    if (steps->count == steps->capacity) {
        size_t capacity = steps->capacity == 0 ? 16 : steps->capacity * 2;
        if (capacity > (size_t)-1 / sizeof *steps->items) {
            return false;
        }
        ed_step *grown = realloc(steps->items, capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        steps->items = grown;
        steps->capacity = capacity;
    }
    steps->items[steps->count++] = step;
    return true;
}

static bool check_cell_cap(ed_buffer *message, uint64_t rows, uint64_t cols, uint64_t cells)
{
    if (cells > ED_MAX_CELLS) {
        message_reset(message);
        error_append(message, "DP table needs ");
        char digits[32];
        snprintf(digits, sizeof digits, "%llu", (unsigned long long)rows);
        error_append(message, digits);
        error_append(message, " x ");
        snprintf(digits, sizeof digits, "%llu", (unsigned long long)cols);
        error_append(message, digits);
        error_append(message, " = ");
        snprintf(digits, sizeof digits, "%llu", (unsigned long long)cells);
        error_append(message, digits);
        error_append(message, " cells, exceeding the 4000000-cell limit.");
        return false;
    }
    return true;
}

static bool dp_oom(ed_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory while building the DP table.");
    return false;
}

static uint64_t saturated_cells(uint64_t rows, uint64_t cols)
{
    if (rows != 0 && cols > UINT64_MAX / rows) {
        return UINT64_MAX;
    }
    return rows * cols;
}

/*
 * Allocates and fills the full (m+1) x (n+1) DP table bottom-up in a flat
 * row-major int64_t array. Counters are touched only in record_run.
 */
static bool build_table(const ed_solver *solver, int64_t **out_dp, size_t *out_m, size_t *out_n,
                        ed_buffer *message)
{
    size_t m = solver->a_len;
    size_t n = solver->b_len;
    uint64_t rows = (uint64_t)m + 1;
    uint64_t cols = (uint64_t)n + 1;
    uint64_t cells = saturated_cells(rows, cols);
    if (!check_cell_cap(message, rows, cols, cells)) {
        return false;
    }

    int64_t *dp = malloc((size_t)cells * sizeof *dp);
    if (dp == NULL) {
        return dp_oom(message);
    }

    size_t cols_sz = (size_t)cols;
    int64_t ins = solver->ins_cost;
    int64_t del = solver->del_cost;
    int64_t sub = solver->sub_cost;
    for (size_t j = 0; j <= n; j++) {
        dp[j] = (int64_t)j * ins;
    }
    for (size_t i = 1; i <= m; i++) {
        size_t row = i * cols_sz;
        size_t previous = row - cols_sz;
        dp[row] = (int64_t)i * del;
        uint32_t ai = solver->a[i - 1];
        for (size_t j = 1; j <= n; j++) {
            int64_t diagonal = dp[previous + j - 1]
                               + (ai == solver->b[j - 1] ? 0 : sub);
            int64_t up = dp[previous + j] + del;
            int64_t left = dp[row + j - 1] + ins;
            int64_t best = diagonal <= up ? diagonal : up;
            if (left < best) {
                best = left;
            }
            dp[row + j] = best;
        }
    }
    *out_dp = dp;
    *out_m = m;
    *out_n = n;
    return true;
}

/*
 * Backtracks (m, n) -> (0, 0) with the deterministic tie-break: diagonal
 * (keep or replace) first, then delete from the source, then insert into
 * the target. Steps are reversed into forward order.
 */
static bool backtrack(const ed_solver *solver, const int64_t *dp, size_t m, size_t n,
                      size_t cols, ed_steps *steps, ed_buffer *message)
{
    size_t i = m;
    size_t j = n;
    while (i > 0 || j > 0) {
        if (i > 0 && j > 0) {
            bool equal = solver->a[i - 1] == solver->b[j - 1];
            int64_t diagonal = dp[(i - 1) * cols + (j - 1)]
                               + (equal ? 0 : solver->sub_cost);
            if (dp[i * cols + j] == diagonal) {
                ed_step step;
                step.kind = equal ? ED_STEP_KEEP : ED_STEP_REPLACE;
                step.source = solver->a[i - 1];
                step.target = solver->b[j - 1];
                if (!steps_push(steps, step)) {
                    return dp_oom(message);
                }
                i--;
                j--;
                continue;
            }
        }
        if (i > 0 && dp[i * cols + j] == dp[(i - 1) * cols + j] + solver->del_cost) {
            ed_step step;
            step.kind = ED_STEP_DELETE;
            step.source = solver->a[i - 1];
            step.target = 0;
            if (!steps_push(steps, step)) {
                return dp_oom(message);
            }
            i--;
            continue;
        }
        ed_step step;
        step.kind = ED_STEP_INSERT;
        step.source = 0;
        step.target = solver->b[j - 1];
        if (!steps_push(steps, step)) {
            return dp_oom(message);
        }
        j--;
    }
    for (size_t k = 0; k < steps->count / 2; k++) {
        ed_step swap = steps->items[k];
        steps->items[k] = steps->items[steps->count - 1 - k];
        steps->items[steps->count - 1 - k] = swap;
    }
    return true;
}

static int64_t record_run(ed_solver *solver, const int64_t *dp, size_t m, size_t n,
                          const ed_steps *steps)
{
    solver->runs++;
    solver->dp_cells += (m + 1) * (n + 1);
    solver->comparisons += m * n;
    for (size_t k = 0; k < steps->count; k++) {
        switch (steps->items[k].kind) {
        case ED_STEP_KEEP:
            solver->matches++;
            break;
        case ED_STEP_REPLACE:
            solver->substitutions++;
            break;
        case ED_STEP_DELETE:
            solver->deletions++;
            break;
        case ED_STEP_INSERT:
            solver->insertions++;
            break;
        }
    }
    int64_t distance = dp[m * (n + 1) + n];
    solver->has_last = true;
    solver->last_distance = distance;
    return distance;
}

/* Builds the table, backtracks and records one completed run. */
static bool run_dp(ed_solver *solver, int64_t **out_dp, size_t *out_m, size_t *out_n,
                   ed_steps *steps, int64_t *out_distance, ed_buffer *message)
{
    int64_t *dp = NULL;
    size_t m = 0;
    size_t n = 0;
    if (!build_table(solver, &dp, &m, &n, message)) {
        return false;
    }
    steps_init(steps);
    if (!backtrack(solver, dp, m, n, n + 1, steps, message)) {
        steps_free(steps);
        free(dp);
        return false;
    }
    *out_distance = record_run(solver, dp, m, n, steps);
    *out_dp = dp;
    *out_m = m;
    *out_n = n;
    return true;
}

bool ed_solver_distance(ed_solver *solver, ed_buffer *out, ed_buffer *message)
{
    int64_t *dp = NULL;
    size_t m = 0;
    size_t n = 0;
    ed_steps steps;
    int64_t distance = 0;
    if (!run_dp(solver, &dp, &m, &n, &steps, &distance, message)) {
        return false;
    }
    free(dp);
    steps_free(&steps);
    if (!ed_buffer_append_i64(out, distance) || !ed_buffer_append_char(out, '\n')) {
        return dp_oom(message);
    }
    return true;
}

/* Appends one align row: row 0 source tokens, row 1 symbols, row 2 target. */
static bool append_align_row(ed_buffer *out, const char *label, const ed_steps *steps, int row)
{
    if (!ed_buffer_append(out, label) || !ed_buffer_append_char(out, ':')) {
        return false;
    }
    for (size_t k = 0; k < steps->count; k++) {
        const ed_step *step = &steps->items[k];
        if (!ed_buffer_append_char(out, ' ')) {
            return false;
        }
        if (row == 0) {
            if (step->kind == ED_STEP_INSERT) {
                if (!ed_buffer_append_char(out, '-')) {
                    return false;
                }
            } else if (!ed_buffer_append_code_point(out, step->source)) {
                return false;
            }
        } else if (row == 1) {
            const char *symbol = "|";
            switch (step->kind) {
            case ED_STEP_KEEP:
                symbol = "|";
                break;
            case ED_STEP_REPLACE:
                symbol = "*";
                break;
            case ED_STEP_DELETE:
                symbol = "<";
                break;
            case ED_STEP_INSERT:
                symbol = ">";
                break;
            }
            if (!ed_buffer_append(out, symbol)) {
                return false;
            }
        } else {
            if (step->kind == ED_STEP_DELETE) {
                if (!ed_buffer_append_char(out, '-')) {
                    return false;
                }
            } else if (!ed_buffer_append_code_point(out, step->target)) {
                return false;
            }
        }
    }
    return ed_buffer_append_char(out, '\n');
}

bool ed_solver_align(ed_solver *solver, ed_buffer *out, ed_buffer *message)
{
    int64_t *dp = NULL;
    size_t m = 0;
    size_t n = 0;
    ed_steps steps;
    int64_t distance = 0;
    if (!run_dp(solver, &dp, &m, &n, &steps, &distance, message)) {
        return false;
    }
    bool ok = append_align_row(out, "source", &steps, 0)
              && append_align_row(out, "symbol", &steps, 1)
              && append_align_row(out, "target", &steps, 2);
    free(dp);
    steps_free(&steps);
    if (!ok) {
        return dp_oom(message);
    }
    return true;
}

bool ed_solver_ops(ed_solver *solver, ed_buffer *out, ed_buffer *message)
{
    int64_t *dp = NULL;
    size_t m = 0;
    size_t n = 0;
    ed_steps steps;
    int64_t distance = 0;
    if (!run_dp(solver, &dp, &m, &n, &steps, &distance, message)) {
        return false;
    }
    bool ok = true;
    for (size_t k = 0; k < steps.count && ok; k++) {
        const ed_step *step = &steps.items[k];
        ok = ed_buffer_append_size(out, k + 1) && ed_buffer_append(out, ": ");
        if (!ok) {
            break;
        }
        switch (step->kind) {
        case ED_STEP_KEEP:
            ok = ed_buffer_append(out, "keep ")
                 && ed_buffer_append_code_point(out, step->source);
            break;
        case ED_STEP_REPLACE:
            ok = ed_buffer_append(out, "replace ")
                 && ed_buffer_append_code_point(out, step->source)
                 && ed_buffer_append(out, "->")
                 && ed_buffer_append_code_point(out, step->target);
            break;
        case ED_STEP_DELETE:
            ok = ed_buffer_append(out, "delete ")
                 && ed_buffer_append_code_point(out, step->source);
            break;
        case ED_STEP_INSERT:
            ok = ed_buffer_append(out, "insert ")
                 && ed_buffer_append_code_point(out, step->target);
            break;
        }
        if (ok) {
            ok = ed_buffer_append_char(out, '\n');
        }
    }
    free(dp);
    steps_free(&steps);
    if (!ok) {
        return dp_oom(message);
    }
    return true;
}

bool ed_solver_table(ed_solver *solver, ed_buffer *out, ed_buffer *message)
{
    size_t m = solver->a_len;
    size_t n = solver->b_len;
    uint64_t rows = (uint64_t)m + 1;
    uint64_t cols = (uint64_t)n + 1;
    uint64_t cells = saturated_cells(rows, cols);
    if (!check_cell_cap(message, rows, cols, cells)) {
        return false;
    }
    if (cells > ED_MAX_TABLE_CELLS) {
        message_reset(message);
        error_append(message, "table output is limited to 2000 cells (this table needs ");
        char digits[32];
        snprintf(digits, sizeof digits, "%llu", (unsigned long long)cells);
        error_append(message, digits);
        error_append(message, ").");
        return false;
    }

    int64_t *dp = NULL;
    size_t solved_m = 0;
    size_t solved_n = 0;
    ed_steps steps;
    int64_t distance = 0;
    if (!run_dp(solver, &dp, &solved_m, &solved_n, &steps, &distance, message)) {
        return false;
    }
    steps_free(&steps);

    size_t cols_sz = n + 1;
    bool ok = true;
    for (size_t i = 0; i <= m && ok; i++) {
        if (i == 0) {
            ok = ed_buffer_append(out, "0: ");
        } else {
            ok = ed_buffer_append_size(out, i) && ed_buffer_append_char(out, '(')
                 && ed_buffer_append_code_point(out, solver->a[i - 1])
                 && ed_buffer_append(out, "): ");
        }
        for (size_t j = 0; j <= n && ok; j++) {
            if (j > 0) {
                ok = ed_buffer_append_char(out, ' ');
            }
            if (ok) {
                ok = ed_buffer_append_i64(out, dp[i * cols_sz + j]);
            }
        }
        if (ok) {
            ok = ed_buffer_append_char(out, '\n');
        }
    }
    free(dp);
    if (!ok) {
        return dp_oom(message);
    }
    return true;
}

/* 6. The engine ----------------------------------------------------------- */

static bool append_out_oom(ed_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory while formatting the output.");
    return false;
}

bool ed_execute(const ed_source *source, const ed_program *program,
                ed_result *result, ed_buffer *error)
{
    memset(result, 0, sizeof *result);
    error_reset(error);
    ed_buffer_init(&result->output);

    ed_solver solver;
    ed_solver_init(&solver);
    ed_buffer message;
    ed_buffer_init(&message);

    size_t operations = 0;
    bool ok = true;

    for (size_t op_index = 0; op_index < program->count && ok; op_index++) {
        const ed_op *op = &program->ops[op_index];
        bool failed = false;

        switch (op->kind) {
        case ED_SET_A: {
            ed_slice text = {NULL, 0};
            if (op->arg_count == 1) {
                text = op->args[0];
            }
            if (!ed_solver_set_a(&solver, text, &message)) {
                failed = true;
            }
            break;
        }
        case ED_SET_B: {
            ed_slice text = {NULL, 0};
            if (op->arg_count == 1) {
                text = op->args[0];
            }
            if (!ed_solver_set_b(&solver, text, &message)) {
                failed = true;
            }
            break;
        }
        case ED_CLEAR_A:
            ed_solver_clear_a(&solver);
            break;
        case ED_CLEAR_B:
            ed_solver_clear_b(&solver);
            break;
        case ED_COSTS:
            ed_solver_set_costs(&solver, op->ins_cost, op->del_cost, op->sub_cost);
            break;
        case ED_DISTANCE:
            if (!ed_solver_distance(&solver, &result->output, &message)) {
                failed = true;
            }
            break;
        case ED_ALIGN:
            if (!ed_solver_align(&solver, &result->output, &message)) {
                failed = true;
            }
            break;
        case ED_OPS:
            if (!ed_solver_ops(&solver, &result->output, &message)) {
                failed = true;
            }
            break;
        case ED_TABLE:
            if (!ed_solver_table(&solver, &result->output, &message)) {
                failed = true;
            }
            break;
        case ED_DUMP:
            if (!ed_solver_dump(&solver, &result->output)) {
                failed = append_out_oom(&message);
            }
            break;
        case ED_CLEAR:
            ed_solver_clear(&solver);
            break;
        }

        if (failed) {
            error_prefix(error, source, op->line, op->column);
            if (message.data != NULL) {
                (void)ed_buffer_append_n(error, message.data, message.length);
            }
            ok = false;
            break;
        }
        operations++;
    }

    if (!ok) {
        ed_solver_free(&solver);
        ed_buffer_free(&message);
        ed_result_free(result);
        return false;
    }

    result->operations = operations;
    result->runs = solver.runs;
    result->dp_cells = solver.dp_cells;
    result->comparisons = solver.comparisons;
    result->matches = solver.matches;
    result->substitutions = solver.substitutions;
    result->deletions = solver.deletions;
    result->insertions = solver.insertions;
    result->has_last = solver.has_last;
    result->last_distance = solver.last_distance;
    result->len_a = solver.a_len;
    result->len_b = solver.b_len;

    ed_solver_free(&solver);
    ed_buffer_free(&message);
    return true;
}

void ed_result_free(ed_result *result)
{
    ed_buffer_free(&result->output);
    memset(result, 0, sizeof *result);
}

/* 7. Renderers ------------------------------------------------------------ */

bool ed_json_quote(ed_buffer *out, const char *text, size_t length)
{
    if (!ed_buffer_append_char(out, '"')) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        unsigned char c = (unsigned char)text[index];
        bool ok;
        switch (c) {
        case '"':
            ok = ed_buffer_append(out, "\\\"");
            break;
        case '\\':
            ok = ed_buffer_append(out, "\\\\");
            break;
        case '\n':
            ok = ed_buffer_append(out, "\\n");
            break;
        case '\r':
            ok = ed_buffer_append(out, "\\r");
            break;
        case '\t':
            ok = ed_buffer_append(out, "\\t");
            break;
        case '\b':
            ok = ed_buffer_append(out, "\\b");
            break;
        case '\f':
            ok = ed_buffer_append(out, "\\f");
            break;
        default:
            if (c < 0x20) {
                char escaped[8];
                snprintf(escaped, sizeof escaped, "\\u%04x", (int)c);
                ok = ed_buffer_append(out, escaped);
            } else {
                ok = ed_buffer_append_char(out, (char)c);
            }
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return ed_buffer_append_char(out, '"');
}

static bool stats_row_n(ed_buffer *out, const char *key, const char *value, size_t value_len)
{
    if (!ed_buffer_append(out, key)) {
        return false;
    }
    size_t width = count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 20; pad++) {
        if (!ed_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return ed_buffer_append(out, "  ") && ed_buffer_append_n(out, value, value_len)
           && ed_buffer_append_char(out, '\n');
}

static bool stats_row(ed_buffer *out, const char *key, const char *value)
{
    return stats_row_n(out, key, value, strlen(value));
}

static bool stats_row_size(ed_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

static bool stats_row_i64(ed_buffer *out, const char *key, int64_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%lld", (long long)value);
    return stats_row(out, key, digits);
}

bool ed_render_stats(const ed_result *result, ed_buffer *out)
{
    if (!stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "runs", result->runs)
        || !stats_row_size(out, "dpCells", result->dp_cells)
        || !stats_row_size(out, "comparisons", result->comparisons)
        || !stats_row_size(out, "matches", result->matches)
        || !stats_row_size(out, "substitutions", result->substitutions)
        || !stats_row_size(out, "deletions", result->deletions)
        || !stats_row_size(out, "insertions", result->insertions)) {
        return false;
    }
    if (result->has_last) {
        if (!stats_row_i64(out, "lastDistance", result->last_distance)) {
            return false;
        }
    } else if (!stats_row(out, "lastDistance", "-")) {
        return false;
    }
    return stats_row_size(out, "lenA", result->len_a)
           && stats_row_size(out, "lenB", result->len_b);
}

bool ed_render_json(const ed_result *result, ed_buffer *out)
{
    if (!ed_buffer_append(out, "{\n  \"operations\": ")
        || !ed_buffer_append_size(out, result->operations)
        || !ed_buffer_append(out, ",\n  \"runs\": ")
        || !ed_buffer_append_size(out, result->runs)
        || !ed_buffer_append(out, ",\n  \"dpCells\": ")
        || !ed_buffer_append_size(out, result->dp_cells)
        || !ed_buffer_append(out, ",\n  \"comparisons\": ")
        || !ed_buffer_append_size(out, result->comparisons)
        || !ed_buffer_append(out, ",\n  \"matches\": ")
        || !ed_buffer_append_size(out, result->matches)
        || !ed_buffer_append(out, ",\n  \"substitutions\": ")
        || !ed_buffer_append_size(out, result->substitutions)
        || !ed_buffer_append(out, ",\n  \"deletions\": ")
        || !ed_buffer_append_size(out, result->deletions)
        || !ed_buffer_append(out, ",\n  \"insertions\": ")
        || !ed_buffer_append_size(out, result->insertions)
        || !ed_buffer_append(out, ",\n  \"lastDistance\": ")) {
        return false;
    }
    if (result->has_last) {
        if (!ed_buffer_append_i64(out, result->last_distance)) {
            return false;
        }
    } else if (!ed_buffer_append(out, "null")) {
        return false;
    }
    return ed_buffer_append(out, ",\n  \"lenA\": ")
           && ed_buffer_append_size(out, result->len_a)
           && ed_buffer_append(out, ",\n  \"lenB\": ")
           && ed_buffer_append_size(out, result->len_b)
           && ed_buffer_append(out, "\n}\n");
}
