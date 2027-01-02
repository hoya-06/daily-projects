/*
 * Day 21 — greedy interval scheduling & activity selection (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer, UTF-8 helpers and slice comparison
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns and number validation
 *   5. interval catalog sorted by name (binary search)
 *   6. hand-written stable bottom-up iterative merge sort with key comparisons
 *   7. greedy schedule, weighted DP + binary search, interval merge, dump
 *   8. the engine: running a program and collecting outputs and statistics
 *   9. stats and JSON renderers
 */
#include "intervalops.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer, UTF-8 helpers and slice comparison -------------- */

void iv_buffer_init(iv_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void iv_buffer_free(iv_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(iv_buffer *buffer, size_t extra)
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

bool iv_buffer_append_n(iv_buffer *buffer, const char *text, size_t length)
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

bool iv_buffer_append(iv_buffer *buffer, const char *text)
{
    return iv_buffer_append_n(buffer, text, strlen(text));
}

bool iv_buffer_append_char(iv_buffer *buffer, char c)
{
    return iv_buffer_append_n(buffer, &c, 1);
}

bool iv_buffer_append_size(iv_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return iv_buffer_append_n(buffer, digits, (size_t)written);
}

bool iv_buffer_append_i64(iv_buffer *buffer, int64_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%lld", (long long)value);
    if (written < 0) {
        return false;
    }
    return iv_buffer_append_n(buffer, digits, (size_t)written);
}

size_t iv_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point)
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

size_t iv_count_code_points(const char *text, size_t length)
{
    size_t count = 0;
    for (size_t index = 0; index < length; index++) {
        if (((unsigned char)text[index] & 0xC0) != 0x80) {
            count++;
        }
    }
    return count;
}

int iv_slice_compare(iv_slice left, iv_slice right)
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

bool iv_slice_equal(iv_slice left, iv_slice right)
{
    return left.len == right.len
           && (left.len == 0 || memcmp(left.ptr, right.ptr, left.len) == 0);
}

static void error_reset(iv_buffer *error)
{
    error->length = 0;
    if (error->data != NULL) {
        error->data[0] = '\0';
    }
}

static void message_reset(iv_buffer *message)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
}

static bool message_set(iv_buffer *message, const char *text)
{
    message_reset(message);
    return iv_buffer_append(message, text);
}

static void error_append(iv_buffer *error, const char *text)
{
    (void)iv_buffer_append(error, text);
}

static void error_append_size(iv_buffer *error, size_t value)
{
    (void)iv_buffer_append_size(error, value);
}

static void error_append_bytes(iv_buffer *error, const char *bytes, size_t length)
{
    (void)iv_buffer_append_n(error, bytes, length);
}

static void error_append_slice(iv_buffer *error, const iv_slice *slice)
{
    (void)iv_buffer_append_n(error, slice->ptr, slice->len);
}

/* Appends "NAME: line N, column M: " to error. */
static void error_prefix(iv_buffer *error, const iv_source *source, size_t line, size_t column)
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
                          iv_buffer *error)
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

bool iv_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          iv_source *source, iv_buffer *error)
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
        iv_source_free(source);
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

bool iv_read_source(const char *path, FILE *stdin_stream, iv_source *source, iv_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        iv_buffer buffer;
        iv_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!iv_buffer_append_n(&buffer, chunk, got)) {
                iv_buffer_free(&buffer);
                error_append(error, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            iv_buffer_free(&buffer);
            error_append(error, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = iv_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, error);
        iv_buffer_free(&buffer);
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

    iv_buffer buffer;
    iv_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!iv_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            iv_buffer_free(&buffer);
            error_append(error, "out of memory while reading '");
            error_append(error, path);
            error_append(error, "'.");
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        iv_buffer_free(&buffer);
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = iv_source_from_bytes(bytes, length, path, source, error);
    iv_buffer_free(&buffer);
    return ok;
}

void iv_source_free(iv_source *source)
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
static size_t column_at(const iv_slice *line, size_t offset)
{
    return iv_count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const iv_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

typedef struct {
    const char *name;
    int min_arity;
    int max_arity;
    iv_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"add", 3, 4, IV_ADD},
    {"remove", 1, 1, IV_REMOVE},
    {"schedule", 0, 0, IV_SCHEDULE},
    {"weighted", 0, 0, IV_WEIGHTED},
    {"merge", 0, 0, IV_MERGE},
    {"dump", 0, 0, IV_DUMP},
    {"clear", 0, 0, IV_CLEAR},
};

static const command_info *find_command(const iv_slice *slice)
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
    iv_slice slice;
    size_t start; /* byte offset within the line */
} token;

static size_t scan_tokens(const iv_slice *line, size_t start, token *tokens, size_t limit)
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
static bool parse_non_negative(const iv_source *source, size_t line_number, size_t column,
                               const iv_slice *token, const char *what, uint64_t limit,
                               int64_t *out, iv_buffer *error)
{
    if (token->len == 0) {
        error_prefix(error, source, line_number, column);
        error_append(error, "invalid ");
        error_append(error, what);
        error_append(error, " '");
        error_append_slice(error, token);
        error_append(error, "': expected a non-negative integer.");
        return false;
    }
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
            (void)iv_buffer_append_i64(error, (int64_t)limit);
            error_append(error, ".");
            return false;
        }
        value = value * 10 + digit;
    }
    *out = (int64_t)value;
    return true;
}

static bool parse_line(const iv_source *source, const iv_slice *line, size_t line_number,
                       iv_op *out, bool *has_op, iv_buffer *error)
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
    iv_slice command = {line->ptr + command_start, index - command_start};
    size_t command_column = column_at(line, command_start);
    size_t command_width = iv_count_code_points(command.ptr, command.len);

    const command_info *info = find_command(&command);
    if (info == NULL) {
        error_prefix(error, source, line_number, command_column);
        error_append(error, "unknown command '");
        error_append_slice(error, &command);
        error_append(error, "'.");
        return false;
    }

    token tokens[5];
    memset(tokens, 0, sizeof tokens);
    size_t limit = (size_t)info->max_arity + 1;
    size_t token_count = scan_tokens(line, index, tokens, limit);

    if (token_count < (size_t)info->min_arity) {
        error_prefix(error, source, line_number, command_column + command_width);
        error_append(error, info->name);
        if (info->min_arity == 1) {
            error_append(error, " requires an argument.");
        } else {
            error_append(error, " requires ");
            error_append_size(error, (size_t)info->min_arity);
            error_append(error, " arguments.");
        }
        return false;
    }
    if (token_count > (size_t)info->max_arity) {
        const token *extra = &tokens[info->max_arity];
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

    if (info->kind == IV_ADD) {
        int64_t start = 0;
        int64_t end = 0;
        int64_t weight = IV_DEFAULT_WEIGHT;
        size_t start_column = column_at(line, tokens[1].start);
        size_t end_column = column_at(line, tokens[2].start);
        if (!parse_non_negative(source, line_number, start_column, &tokens[1].slice, "start",
                                (uint64_t)IV_MAX_VALUE, &start, error)
            || !parse_non_negative(source, line_number, end_column, &tokens[2].slice, "end",
                                   (uint64_t)IV_MAX_VALUE, &end, error)) {
            *has_op = false;
            return false;
        }
        if (token_count == 4) {
            size_t weight_column = column_at(line, tokens[3].start);
            if (!parse_non_negative(source, line_number, weight_column, &tokens[3].slice,
                                    "weight", (uint64_t)IV_MAX_VALUE, &weight, error)) {
                *has_op = false;
                return false;
            }
        }
        if (start >= end) {
            error_prefix(error, source, line_number, end_column);
            error_append(error, "invalid interval: start ");
            (void)iv_buffer_append_i64(error, start);
            error_append(error, " must be less than end ");
            (void)iv_buffer_append_i64(error, end);
            error_append(error, ".");
            *has_op = false;
            return false;
        }
        out->has_name = true;
        out->name = tokens[0].slice;
        out->start = start;
        out->end = end;
        out->weight = weight;
        return true;
    }
    if (info->kind == IV_REMOVE) {
        out->has_name = true;
        out->name = tokens[0].slice;
        return true;
    }
    return true;
}

bool iv_parse_source(const iv_source *source, iv_program *program, iv_buffer *error)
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
        iv_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[index], index + 1, &op, &has_op, error)) {
            program->count = count;
            iv_program_free(program);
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

void iv_program_free(iv_program *program)
{
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. Interval catalog ------------------------------------------------------ */

static iv_slice interval_name_slice(const iv_interval *item)
{
    iv_slice slice = {item->name, item->name_len};
    return slice;
}

void iv_scheduler_init(iv_scheduler *scheduler)
{
    memset(scheduler, 0, sizeof *scheduler);
}

void iv_scheduler_free(iv_scheduler *scheduler)
{
    for (size_t index = 0; index < scheduler->count; index++) {
        free(scheduler->items[index].name);
    }
    free(scheduler->items);
    memset(scheduler, 0, sizeof *scheduler);
}

static void scheduler_reset_last(iv_scheduler *scheduler)
{
    scheduler->has_last_schedule_count = false;
    scheduler->last_schedule_count = 0;
    scheduler->has_last_weighted_value = false;
    scheduler->last_weighted_value = 0;
}

void iv_scheduler_clear(iv_scheduler *scheduler)
{
    for (size_t index = 0; index < scheduler->count; index++) {
        free(scheduler->items[index].name);
    }
    scheduler->count = 0;
    scheduler_reset_last(scheduler);
}

/*
 * Binary search by name. Returns the index of a match, or if there is none
 * the insertion point and *found = false.
 */
static size_t catalog_search(const iv_scheduler *scheduler, iv_slice name, bool *found)
{
    size_t low = 0;
    size_t high = scheduler->count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        iv_slice current = interval_name_slice(&scheduler->items[middle]);
        if (iv_slice_compare(current, name) < 0) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    *found = low < scheduler->count
             && iv_slice_equal(interval_name_slice(&scheduler->items[low]), name);
    return low;
}

static bool scheduler_reserve(iv_scheduler *scheduler, size_t extra)
{
    if (extra > (size_t)-1 - scheduler->count) {
        return false;
    }
    size_t needed = scheduler->count + extra;
    if (needed <= scheduler->capacity) {
        return true;
    }
    size_t capacity = scheduler->capacity == 0 ? 8 : scheduler->capacity;
    while (capacity < needed) {
        if (capacity > (size_t)-1 / 2) {
            capacity = needed;
            break;
        }
        capacity *= 2;
    }
    iv_interval *grown = realloc(scheduler->items, capacity * sizeof *grown);
    if (grown == NULL) {
        return false;
    }
    scheduler->items = grown;
    scheduler->capacity = capacity;
    return true;
}

static char *copy_name(iv_slice name, size_t *out_length)
{
    char *copy = malloc(name.len + 1);
    if (copy == NULL) {
        return NULL;
    }
    if (name.len > 0) {
        memcpy(copy, name.ptr, name.len);
    }
    copy[name.len] = '\0';
    *out_length = name.len;
    return copy;
}

bool iv_scheduler_add(iv_scheduler *scheduler, iv_slice name, int64_t start, int64_t end,
                      int64_t weight, iv_buffer *message)
{
    message_reset(message);
    bool found = false;
    size_t position = catalog_search(scheduler, name, &found);
    if (found) {
        (void)iv_buffer_append(message, "interval '");
        (void)iv_buffer_append_n(message, name.ptr, name.len);
        (void)iv_buffer_append(message, "' already exists.");
        return false;
    }
    if (!scheduler_reserve(scheduler, 1)) {
        return message_set(message, "out of memory.");
    }
    iv_interval item;
    item.name = copy_name(name, &item.name_len);
    if (item.name == NULL) {
        return message_set(message, "out of memory.");
    }
    item.start = start;
    item.end = end;
    item.weight = weight;
    if (position < scheduler->count) {
        memmove(&scheduler->items[position + 1], &scheduler->items[position],
                (scheduler->count - position) * sizeof *scheduler->items);
    }
    scheduler->items[position] = item;
    scheduler->count++;
    scheduler->adds++;
    scheduler_reset_last(scheduler);
    return true;
}

bool iv_scheduler_remove(iv_scheduler *scheduler, iv_slice name, iv_buffer *message)
{
    message_reset(message);
    bool found = false;
    size_t position = catalog_search(scheduler, name, &found);
    if (!found) {
        (void)iv_buffer_append(message, "interval '");
        (void)iv_buffer_append_n(message, name.ptr, name.len);
        (void)iv_buffer_append(message, "' does not exist.");
        return false;
    }
    free(scheduler->items[position].name);
    if (position + 1 < scheduler->count) {
        memmove(&scheduler->items[position], &scheduler->items[position + 1],
                (scheduler->count - position - 1) * sizeof *scheduler->items);
    }
    scheduler->count--;
    scheduler->removes++;
    scheduler_reset_last(scheduler);
    return true;
}

/* 6. Stable bottom-up iterative merge sort --------------------------------- */

typedef enum {
    IV_KEY_FINISH, /* (end, start, name) */
    IV_KEY_START   /* (start, end, name) */
} iv_key_mode;

static int compare_key(const iv_interval *left, const iv_interval *right, iv_key_mode mode)
{
    if (mode == IV_KEY_FINISH) {
        if (left->end != right->end) {
            return left->end < right->end ? -1 : 1;
        }
        if (left->start != right->start) {
            return left->start < right->start ? -1 : 1;
        }
    } else {
        if (left->start != right->start) {
            return left->start < right->start ? -1 : 1;
        }
        if (left->end != right->end) {
            return left->end < right->end ? -1 : 1;
        }
    }
    return iv_slice_compare(interval_name_slice(left), interval_name_slice(right));
}

/*
 * Returns a newly allocated, sorted copy of the catalog (NULL when empty) and
 * the number of key comparisons made. The left run wins on equal keys. One
 * comparison is counted per element comparison while both runs hold an item.
 */
static bool sorted_copy(const iv_scheduler *scheduler, iv_key_mode mode,
                        iv_interval **out_items, uint64_t *out_comparisons)
{
    size_t n = scheduler->count;
    *out_items = NULL;
    *out_comparisons = 0;
    if (n == 0) {
        return true;
    }
    iv_interval *a = malloc(n * sizeof *a);
    iv_interval *b = malloc(n * sizeof *b);
    if (a == NULL || b == NULL) {
        free(a);
        free(b);
        return false;
    }
    memcpy(a, scheduler->items, n * sizeof *a);

    uint64_t comparisons = 0;
    iv_interval *source = a;
    iv_interval *target = b;
    size_t width = 1;
    while (width < n) {
        for (size_t left = 0; left < n; left += 2 * width) {
            size_t mid = left + width;
            if (mid > n) {
                mid = n;
            }
            size_t right = left + 2 * width;
            if (right > n) {
                right = n;
            }
            size_t i = left;
            size_t j = mid;
            size_t k = left;
            while (i < mid && j < right) {
                comparisons++;
                if (compare_key(&source[j], &source[i], mode) < 0) {
                    target[k++] = source[j++];
                } else {
                    target[k++] = source[i++];
                }
            }
            while (i < mid) {
                target[k++] = source[i++];
            }
            while (j < right) {
                target[k++] = source[j++];
            }
        }
        iv_interval *swap = source;
        source = target;
        target = swap;
        if (width > n / 2) {
            break; /* the next doubling would reach or pass n */
        }
        width *= 2;
    }
    if (source == a) {
        free(b);
    } else {
        free(a);
    }
    *out_items = source;
    *out_comparisons = comparisons;
    return true;
}

/* 7. Scheduling, weighted DP, merging and dump ----------------------------- */

bool iv_scheduler_dump(const iv_scheduler *scheduler, iv_buffer *out)
{
    for (size_t index = 0; index < scheduler->count; index++) {
        const iv_interval *item = &scheduler->items[index];
        if (!iv_buffer_append_n(out, item->name, item->name_len)
            || !iv_buffer_append(out, ": [")
            || !iv_buffer_append_i64(out, item->start)
            || !iv_buffer_append(out, ", ")
            || !iv_buffer_append_i64(out, item->end)
            || !iv_buffer_append(out, ") w=")
            || !iv_buffer_append_i64(out, item->weight)
            || !iv_buffer_append_char(out, '\n')) {
            return false;
        }
    }
    return true;
}

bool iv_scheduler_schedule(iv_scheduler *scheduler, iv_buffer *out, iv_buffer *message)
{
    message_reset(message);
    iv_interval *ordered = NULL;
    uint64_t comparisons = 0;
    if (!sorted_copy(scheduler, IV_KEY_FINISH, &ordered, &comparisons)) {
        return message_set(message, "out of memory.");
    }
    bool ok = iv_buffer_append_char(out, '[');
    size_t chosen = 0;
    bool have_last = false;
    int64_t last_end = 0;
    for (size_t index = 0; ok && index < scheduler->count; index++) {
        const iv_interval *item = &ordered[index];
        if (!have_last || item->start >= last_end) {
            if (chosen > 0) {
                ok = iv_buffer_append(out, ", ");
            }
            if (ok) {
                ok = iv_buffer_append_n(out, item->name, item->name_len);
            }
            chosen++;
            last_end = item->end;
            have_last = true;
        }
    }
    if (ok) {
        ok = iv_buffer_append(out, "] (count=")
             && iv_buffer_append_size(out, chosen)
             && iv_buffer_append(out, ")\n");
    }
    free(ordered);
    if (!ok) {
        return message_set(message, "out of memory.");
    }
    scheduler->sorts++;
    scheduler->comparisons += comparisons;
    scheduler->schedules++;
    scheduler->has_last_schedule_count = true;
    scheduler->last_schedule_count = chosen;
    return true;
}

bool iv_scheduler_weighted(iv_scheduler *scheduler, iv_buffer *out, iv_buffer *message)
{
    message_reset(message);
    iv_interval *ordered = NULL;
    uint64_t comparisons = 0;
    if (!sorted_copy(scheduler, IV_KEY_FINISH, &ordered, &comparisons)) {
        return message_set(message, "out of memory.");
    }
    size_t n = scheduler->count;

    int64_t *predecessors = n == 0 ? NULL : malloc(n * sizeof *predecessors);
    size_t *chosen = n == 0 ? NULL : malloc(n * sizeof *chosen);
    int64_t *dp = malloc((n + 1) * sizeof *dp);
    if ((n > 0 && (predecessors == NULL || chosen == NULL)) || dp == NULL) {
        free(ordered);
        free(predecessors);
        free(chosen);
        free(dp);
        return message_set(message, "out of memory.");
    }

    for (size_t i = 0; i < n; i++) {
        int64_t target = ordered[i].start;
        int64_t low = 0;
        int64_t high = (int64_t)i - 1;
        int64_t best = -1;
        while (low <= high) {
            int64_t middle = low + (high - low) / 2;
            if (ordered[middle].end <= target) {
                best = middle;
                low = middle + 1;
            } else {
                high = middle - 1;
            }
        }
        predecessors[i] = best;
    }

    dp[0] = 0;
    for (size_t i = 1; i <= n; i++) {
        const iv_interval *item = &ordered[i - 1];
        int64_t base = dp[predecessors[i - 1] + 1];
        if (base > IV_MAX_VALUE - item->weight) {
            message_reset(message);
            (void)iv_buffer_append(message, "weight overflow on interval '");
            (void)iv_buffer_append_n(message, item->name, item->name_len);
            (void)iv_buffer_append(message, "'.");
            free(ordered);
            free(predecessors);
            free(chosen);
            free(dp);
            return false;
        }
        int64_t take = base + item->weight;
        int64_t skip = dp[i - 1];
        dp[i] = take > skip ? take : skip;
    }

    size_t chosen_count = 0;
    size_t position = n;
    while (position > 0) {
        const iv_interval *item = &ordered[position - 1];
        int64_t base = dp[predecessors[position - 1] + 1];
        int64_t take = base + item->weight;
        if (take > dp[position - 1]) {
            chosen[chosen_count++] = position - 1;
            position = (size_t)(predecessors[position - 1] + 1);
        } else {
            position--;
        }
    }
    int64_t total = dp[n];

    bool ok = iv_buffer_append_char(out, '[');
    for (size_t k = chosen_count; ok && k > 0; k--) {
        const iv_interval *item = &ordered[chosen[k - 1]];
        if (k != chosen_count) {
            ok = iv_buffer_append(out, ", ");
        }
        if (ok) {
            ok = iv_buffer_append_n(out, item->name, item->name_len);
        }
    }
    if (ok) {
        ok = iv_buffer_append(out, "] = ")
             && iv_buffer_append_i64(out, total)
             && iv_buffer_append(out, " (count=")
             && iv_buffer_append_size(out, chosen_count)
             && iv_buffer_append(out, ")\n");
    }
    free(ordered);
    free(predecessors);
    free(chosen);
    free(dp);
    if (!ok) {
        return message_set(message, "out of memory.");
    }
    scheduler->sorts++;
    scheduler->comparisons += comparisons;
    scheduler->weighteds++;
    scheduler->has_last_weighted_value = true;
    scheduler->last_weighted_value = total;
    return true;
}

bool iv_scheduler_merge(iv_scheduler *scheduler, iv_buffer *out, iv_buffer *message)
{
    message_reset(message);
    iv_interval *ordered = NULL;
    uint64_t comparisons = 0;
    if (!sorted_copy(scheduler, IV_KEY_START, &ordered, &comparisons)) {
        return message_set(message, "out of memory.");
    }
    bool ok = true;
    if (scheduler->count > 0) {
        int64_t current_start = ordered[0].start;
        int64_t current_end = ordered[0].end;
        for (size_t index = 1; ok && index < scheduler->count; index++) {
            const iv_interval *item = &ordered[index];
            if (item->start <= current_end) {
                if (item->end > current_end) {
                    current_end = item->end;
                }
            } else {
                ok = iv_buffer_append_char(out, '[')
                     && iv_buffer_append_i64(out, current_start)
                     && iv_buffer_append(out, ", ")
                     && iv_buffer_append_i64(out, current_end)
                     && iv_buffer_append(out, ")\n");
                current_start = item->start;
                current_end = item->end;
            }
        }
        if (ok) {
            ok = iv_buffer_append_char(out, '[')
                 && iv_buffer_append_i64(out, current_start)
                 && iv_buffer_append(out, ", ")
                 && iv_buffer_append_i64(out, current_end)
                 && iv_buffer_append(out, ")\n");
        }
    }
    free(ordered);
    if (!ok) {
        return message_set(message, "out of memory.");
    }
    scheduler->sorts++;
    scheduler->comparisons += comparisons;
    scheduler->merges++;
    return true;
}

/* 8. The engine ------------------------------------------------------------ */

bool iv_execute(const iv_source *source, const iv_program *program,
                iv_result *result, iv_buffer *error)
{
    memset(result, 0, sizeof *result);
    iv_buffer_init(&result->output);

    iv_scheduler scheduler;
    iv_scheduler_init(&scheduler);
    iv_buffer message;
    iv_buffer_init(&message);

    bool ok = true;
    for (size_t index = 0; ok && index < program->count; index++) {
        const iv_op *op = &program->ops[index];
        bool success = true;
        switch (op->kind) {
        case IV_ADD:
            success = iv_scheduler_add(&scheduler, op->name, op->start, op->end, op->weight,
                                       &message);
            break;
        case IV_REMOVE:
            success = iv_scheduler_remove(&scheduler, op->name, &message);
            break;
        case IV_SCHEDULE:
            success = iv_scheduler_schedule(&scheduler, &result->output, &message);
            break;
        case IV_WEIGHTED:
            success = iv_scheduler_weighted(&scheduler, &result->output, &message);
            break;
        case IV_MERGE:
            success = iv_scheduler_merge(&scheduler, &result->output, &message);
            break;
        case IV_DUMP:
            success = iv_scheduler_dump(&scheduler, &result->output);
            if (!success) {
                (void)message_set(&message, "out of memory.");
            }
            break;
        case IV_CLEAR:
            iv_scheduler_clear(&scheduler);
            break;
        }
        if (!success) {
            error_reset(error);
            error_prefix(error, source, op->line, op->column);
            error_append_bytes(error, message.data == NULL ? "" : message.data, message.length);
            ok = false;
            break;
        }
        result->operations++;
        if (scheduler.count > result->peak_intervals) {
            result->peak_intervals = scheduler.count;
        }
    }

    if (ok) {
        result->adds = scheduler.adds;
        result->removes = scheduler.removes;
        result->sorts = scheduler.sorts;
        result->comparisons = scheduler.comparisons;
        result->schedules = scheduler.schedules;
        result->weighteds = scheduler.weighteds;
        result->merges = scheduler.merges;
        result->interval_count = scheduler.count;
        result->has_last_schedule_count = scheduler.has_last_schedule_count;
        result->last_schedule_count = scheduler.last_schedule_count;
        result->has_last_weighted_value = scheduler.has_last_weighted_value;
        result->last_weighted_value = scheduler.last_weighted_value;
    }

    iv_scheduler_free(&scheduler);
    iv_buffer_free(&message);
    if (!ok) {
        iv_buffer_free(&result->output);
        iv_buffer_init(&result->output);
    }
    return ok;
}

void iv_result_free(iv_result *result)
{
    iv_buffer_free(&result->output);
    memset(result, 0, sizeof *result);
}

/* 9. Renderers ------------------------------------------------------------- */

static bool stats_row(iv_buffer *out, const char *key, const char *value)
{
    if (!iv_buffer_append(out, key)) {
        return false;
    }
    size_t width = iv_count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 20; pad++) {
        if (!iv_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return iv_buffer_append(out, "  ") && iv_buffer_append(out, value)
           && iv_buffer_append_char(out, '\n');
}

static bool stats_row_size(iv_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

static bool stats_row_i64(iv_buffer *out, const char *key, int64_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%lld", (long long)value);
    return stats_row(out, key, digits);
}

bool iv_render_stats(const iv_result *result, iv_buffer *out)
{
    if (!stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "adds", result->adds)
        || !stats_row_size(out, "removes", result->removes)
        || !stats_row_size(out, "sorts", result->sorts)
        || !stats_row_i64(out, "comparisons", (int64_t)result->comparisons)
        || !stats_row_size(out, "schedules", result->schedules)
        || !stats_row_size(out, "weighteds", result->weighteds)
        || !stats_row_size(out, "merges", result->merges)
        || !stats_row_size(out, "intervalCount", result->interval_count)
        || !stats_row_size(out, "peakIntervals", result->peak_intervals)) {
        return false;
    }
    if (result->has_last_schedule_count) {
        if (!stats_row_size(out, "lastScheduleCount", result->last_schedule_count)) {
            return false;
        }
    } else if (!stats_row(out, "lastScheduleCount", "-")) {
        return false;
    }
    if (result->has_last_weighted_value) {
        return stats_row_i64(out, "lastWeightedValue", result->last_weighted_value);
    }
    return stats_row(out, "lastWeightedValue", "-");
}

bool iv_render_json(const iv_result *result, iv_buffer *out)
{
    bool ok = iv_buffer_append(out, "{\n  \"operations\": ")
              && iv_buffer_append_size(out, result->operations)
              && iv_buffer_append(out, ",\n  \"adds\": ")
              && iv_buffer_append_size(out, result->adds)
              && iv_buffer_append(out, ",\n  \"removes\": ")
              && iv_buffer_append_size(out, result->removes)
              && iv_buffer_append(out, ",\n  \"sorts\": ")
              && iv_buffer_append_size(out, result->sorts)
              && iv_buffer_append(out, ",\n  \"comparisons\": ")
              && iv_buffer_append_i64(out, (int64_t)result->comparisons)
              && iv_buffer_append(out, ",\n  \"schedules\": ")
              && iv_buffer_append_size(out, result->schedules)
              && iv_buffer_append(out, ",\n  \"weighteds\": ")
              && iv_buffer_append_size(out, result->weighteds)
              && iv_buffer_append(out, ",\n  \"merges\": ")
              && iv_buffer_append_size(out, result->merges)
              && iv_buffer_append(out, ",\n  \"intervalCount\": ")
              && iv_buffer_append_size(out, result->interval_count)
              && iv_buffer_append(out, ",\n  \"peakIntervals\": ")
              && iv_buffer_append_size(out, result->peak_intervals)
              && iv_buffer_append(out, ",\n  \"lastScheduleCount\": ");
    if (!ok) {
        return false;
    }
    if (result->has_last_schedule_count) {
        ok = iv_buffer_append_size(out, result->last_schedule_count);
    } else {
        ok = iv_buffer_append(out, "null");
    }
    if (!ok || !iv_buffer_append(out, ",\n  \"lastWeightedValue\": ")) {
        return false;
    }
    if (result->has_last_weighted_value) {
        if (!iv_buffer_append_i64(out, result->last_weighted_value)) {
            return false;
        }
    } else if (!iv_buffer_append(out, "null")) {
        return false;
    }
    return iv_buffer_append(out, "\n}\n");
}
