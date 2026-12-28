/*
 * Day 16 — 0/1 knapsack dynamic programming solver (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer, UTF-8 helpers and slice comparison
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns and number validation
 *   5. name lists (for lastChosen)
 *   6. sorted item catalog, full bottom-up 2-D DP table, checked addition,
 *      cap limits and the deterministic prefer-skip reconstruction
 *   7. the engine: running a program and collecting outputs and statistics
 *   8. stats and JSON renderers
 */
#include "knapops.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer, UTF-8 helpers and slice comparison -------------- */

void kn_buffer_init(kn_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void kn_buffer_free(kn_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(kn_buffer *buffer, size_t extra)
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

bool kn_buffer_append_n(kn_buffer *buffer, const char *text, size_t length)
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

bool kn_buffer_append(kn_buffer *buffer, const char *text)
{
    return kn_buffer_append_n(buffer, text, strlen(text));
}

bool kn_buffer_append_char(kn_buffer *buffer, char c)
{
    return kn_buffer_append_n(buffer, &c, 1);
}

bool kn_buffer_append_size(kn_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return kn_buffer_append_n(buffer, digits, (size_t)written);
}

bool kn_buffer_append_i64(kn_buffer *buffer, int64_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%lld", (long long)value);
    if (written < 0) {
        return false;
    }
    return kn_buffer_append_n(buffer, digits, (size_t)written);
}

size_t kn_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point)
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

bool kn_buffer_append_code_point(kn_buffer *buffer, uint32_t code_point)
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
    return kn_buffer_append_n(buffer, (const char *)bytes, length);
}

int kn_slice_compare(kn_slice left, kn_slice right)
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

bool kn_slice_equal(kn_slice left, kn_slice right)
{
    return left.len == right.len
           && (left.len == 0 || memcmp(left.ptr, right.ptr, left.len) == 0);
}

static void error_reset(kn_buffer *error)
{
    error->length = 0;
    if (error->data != NULL) {
        error->data[0] = '\0';
    }
}

static void message_reset(kn_buffer *message)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
}

static void error_append(kn_buffer *error, const char *text)
{
    (void)kn_buffer_append(error, text);
}

static void error_append_size(kn_buffer *error, size_t value)
{
    (void)kn_buffer_append_size(error, value);
}

static void error_append_bytes(kn_buffer *error, const char *bytes, size_t length)
{
    (void)kn_buffer_append_n(error, bytes, length);
}

static void error_append_slice(kn_buffer *error, const kn_slice *slice)
{
    (void)kn_buffer_append_n(error, slice->ptr, slice->len);
}

/* Appends "NAME: line N, column M: " to error. */
static void error_prefix(kn_buffer *error, const kn_source *source, size_t line, size_t column)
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
                          kn_buffer *error)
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

bool kn_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          kn_source *source, kn_buffer *error)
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
        kn_source_free(source);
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

bool kn_read_source(const char *path, FILE *stdin_stream, kn_source *source, kn_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        kn_buffer buffer;
        kn_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!kn_buffer_append_n(&buffer, chunk, got)) {
                kn_buffer_free(&buffer);
                error_append(error, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            kn_buffer_free(&buffer);
            error_append(error, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = kn_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, error);
        kn_buffer_free(&buffer);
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

    kn_buffer buffer;
    kn_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!kn_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            kn_buffer_free(&buffer);
            error_append(error, "out of memory while reading '");
            error_append(error, path);
            error_append(error, "'.");
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        kn_buffer_free(&buffer);
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = kn_source_from_bytes(bytes, length, path, source, error);
    kn_buffer_free(&buffer);
    return ok;
}

void kn_source_free(kn_source *source)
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
static size_t column_at(const kn_slice *line, size_t offset)
{
    return count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const kn_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

typedef struct {
    const char *name;
    int arity;
    kn_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"add", 3, KN_ADD},
    {"remove", 1, KN_REMOVE},
    {"solve", 1, KN_SOLVE},
    {"table", 1, KN_TABLE},
    {"items", 0, KN_ITEMS},
    {"size", 0, KN_SIZE},
    {"empty", 0, KN_EMPTY},
    {"dump", 0, KN_DUMP},
    {"clear", 0, KN_CLEAR},
};

static const command_info *find_command(const kn_slice *slice)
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
    kn_slice slice;
    size_t start; /* byte offset within the line */
} token;

static size_t scan_tokens(const kn_slice *line, size_t start, token *tokens, size_t limit)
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
static bool parse_non_negative(const kn_source *source, size_t line_number, size_t column,
                               const kn_slice *token, const char *what, uint64_t limit,
                               int64_t *out, kn_buffer *error)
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

static bool parse_line(const kn_source *source, const kn_slice *line, size_t line_number,
                       kn_op *out, bool *has_op, kn_buffer *error)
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
    kn_slice command = {line->ptr + command_start, index - command_start};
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
    size_t limit = (size_t)info->arity + 1;
    size_t token_count = scan_tokens(line, index, tokens, limit);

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
    out->weight = 0;
    out->value = 0;
    out->capacity = 0;

    if (info->kind == KN_ADD) {
        int64_t weight = 0;
        int64_t value = 0;
        if (!parse_non_negative(source, line_number, column_at(line, tokens[1].start),
                                &tokens[1].slice, "weight", (uint64_t)KN_MAX_VALUE, &weight,
                                error)
            || !parse_non_negative(source, line_number, column_at(line, tokens[2].start),
                                   &tokens[2].slice, "value", (uint64_t)KN_MAX_VALUE, &value,
                                   error)) {
            *has_op = false;
            return false;
        }
        out->args[0] = tokens[0].slice;
        out->arg_count = 1;
        out->weight = weight;
        out->value = value;
        return true;
    }
    if (info->kind == KN_SOLVE || info->kind == KN_TABLE) {
        int64_t capacity = 0;
        if (!parse_non_negative(source, line_number, column_at(line, tokens[0].start),
                                &tokens[0].slice, "capacity", (uint64_t)KN_MAX_CAPACITY,
                                &capacity, error)) {
            *has_op = false;
            return false;
        }
        out->capacity = capacity;
        return true;
    }

    out->arg_count = (size_t)info->arity;
    for (size_t arg = 0; arg < (size_t)info->arity; arg++) {
        out->args[arg] = tokens[arg].slice;
    }
    return true;
}

bool kn_parse_source(const kn_source *source, kn_program *program, kn_buffer *error)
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
        kn_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[index], index + 1, &op, &has_op, error)) {
            program->count = count;
            kn_program_free(program);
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

void kn_program_free(kn_program *program)
{
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. Name lists ----------------------------------------------------------- */

void kn_name_list_init(kn_name_list *list)
{
    kn_buffer_init(&list->data);
    list->offsets = NULL;
    list->lengths = NULL;
    list->count = 0;
    list->capacity = 0;
}

void kn_name_list_free(kn_name_list *list)
{
    kn_buffer_free(&list->data);
    free(list->offsets);
    free(list->lengths);
    memset(list, 0, sizeof *list);
}

static void name_list_reset(kn_name_list *list)
{
    list->count = 0;
    list->data.length = 0;
    if (list->data.data != NULL) {
        list->data.data[0] = '\0';
    }
}

bool kn_name_list_set(kn_name_list *list, const kn_slice *names, size_t count)
{
    if (count > list->capacity) {
        size_t capacity = count;
        size_t *offsets = realloc(list->offsets, capacity * sizeof *offsets);
        if (offsets == NULL) {
            return false;
        }
        list->offsets = offsets;
        size_t *lengths = realloc(list->lengths, capacity * sizeof *lengths);
        if (lengths == NULL) {
            return false;
        }
        list->lengths = lengths;
        list->capacity = capacity;
    }
    name_list_reset(list);
    for (size_t index = 0; index < count; index++) {
        list->offsets[list->count] = list->data.length;
        list->lengths[list->count] = names[index].len;
        if (!kn_buffer_append_n(&list->data, names[index].ptr, names[index].len)) {
            return false;
        }
        list->count++;
    }
    return true;
}

static const char *name_list_ptr(const kn_name_list *list, size_t index)
{
    return list->data.data == NULL ? "" : list->data.data + list->offsets[index];
}

bool kn_name_list_append(kn_buffer *out, const kn_name_list *list)
{
    if (!kn_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < list->count; index++) {
        if (index > 0 && !kn_buffer_append(out, ", ")) {
            return false;
        }
        if (!kn_buffer_append_n(out, name_list_ptr(list, index), list->lengths[index])) {
            return false;
        }
    }
    return kn_buffer_append_char(out, ']');
}

bool kn_name_list_append_json(kn_buffer *out, const kn_name_list *list)
{
    if (!kn_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < list->count; index++) {
        if (index > 0 && !kn_buffer_append(out, ", ")) {
            return false;
        }
        if (!kn_json_quote(out, name_list_ptr(list, index), list->lengths[index])) {
            return false;
        }
    }
    return kn_buffer_append_char(out, ']');
}

/* 6. The knapsack catalog and the DP solver ------------------------------- */

static bool knap_oom(kn_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory while growing the item catalog.");
    return false;
}

static bool dp_oom(kn_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory while building the DP table.");
    return false;
}

void kn_knapsack_init(kn_knapsack *knap)
{
    memset(knap, 0, sizeof *knap);
    kn_name_list_init(&knap->last_chosen);
}

static void knapsack_release_items(kn_knapsack *knap)
{
    for (size_t index = 0; index < knap->item_count; index++) {
        free(knap->items[index].name);
    }
    knap->item_count = 0;
}

void kn_knapsack_free(kn_knapsack *knap)
{
    knapsack_release_items(knap);
    free(knap->items);
    kn_name_list_free(&knap->last_chosen);
    memset(knap, 0, sizeof *knap);
}

void kn_knapsack_clear(kn_knapsack *knap)
{
    knapsack_release_items(knap);
    knap->has_last = false;
    knap->last_capacity = 0;
    knap->last_value = 0;
    knap->last_weight = 0;
    name_list_reset(&knap->last_chosen);
}

static kn_slice item_slice(const kn_item *item)
{
    kn_slice slice = {item->name, item->name_len};
    return slice;
}

/* Lower bound: index of the first item whose name is >= name. */
static size_t item_lower_bound(const kn_knapsack *knap, kn_slice name)
{
    size_t low = 0;
    size_t high = knap->item_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (kn_slice_compare(item_slice(&knap->items[middle]), name) < 0) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return low;
}

bool kn_knapsack_add(kn_knapsack *knap, kn_slice name, int64_t weight, int64_t value,
                     kn_buffer *message)
{
    size_t index = item_lower_bound(knap, name);
    if (index < knap->item_count
        && kn_slice_equal(item_slice(&knap->items[index]), name)) {
        message_reset(message);
        error_append(message, "item '");
        error_append_bytes(message, name.ptr, name.len);
        error_append(message, "' already exists.");
        return false;
    }
    if (knap->item_count == knap->item_capacity) {
        size_t capacity = knap->item_capacity == 0 ? 8 : knap->item_capacity * 2;
        kn_item *grown = realloc(knap->items, capacity * sizeof *grown);
        if (grown == NULL) {
            return knap_oom(message);
        }
        knap->items = grown;
        knap->item_capacity = capacity;
    }
    char *copy = malloc(name.len + 1);
    if (copy == NULL) {
        return knap_oom(message);
    }
    if (name.len > 0) {
        memcpy(copy, name.ptr, name.len);
    }
    copy[name.len] = '\0';
    if (index < knap->item_count) {
        memmove(&knap->items[index + 1], &knap->items[index],
                (knap->item_count - index) * sizeof *knap->items);
    }
    knap->items[index].name = copy;
    knap->items[index].name_len = name.len;
    knap->items[index].weight = weight;
    knap->items[index].value = value;
    knap->item_count++;
    knap->adds++;
    return true;
}

bool kn_knapsack_remove(kn_knapsack *knap, kn_slice name, kn_buffer *message)
{
    size_t index = item_lower_bound(knap, name);
    if (index >= knap->item_count
        || !kn_slice_equal(item_slice(&knap->items[index]), name)) {
        message_reset(message);
        error_append(message, "item '");
        error_append_bytes(message, name.ptr, name.len);
        error_append(message, "' does not exist.");
        return false;
    }
    free(knap->items[index].name);
    if (index + 1 < knap->item_count) {
        memmove(&knap->items[index], &knap->items[index + 1],
                (knap->item_count - index - 1) * sizeof *knap->items);
    }
    knap->item_count--;
    knap->removes++;
    return true;
}

static bool append_item_description(kn_buffer *out, const kn_item *item)
{
    return kn_buffer_append_n(out, item->name, item->name_len)
           && kn_buffer_append(out, "(w=")
           && kn_buffer_append_i64(out, item->weight)
           && kn_buffer_append(out, ", v=")
           && kn_buffer_append_i64(out, item->value)
           && kn_buffer_append_char(out, ')');
}

bool kn_knapsack_items(const kn_knapsack *knap, kn_buffer *out)
{
    if (!kn_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < knap->item_count; index++) {
        if (index > 0 && !kn_buffer_append(out, ", ")) {
            return false;
        }
        if (!append_item_description(out, &knap->items[index])) {
            return false;
        }
    }
    return kn_buffer_append(out, "]\n");
}

bool kn_knapsack_dump(const kn_knapsack *knap, kn_buffer *out)
{
    for (size_t index = 0; index < knap->item_count; index++) {
        const kn_item *item = &knap->items[index];
        if (!kn_buffer_append_size(out, index + 1)
            || !kn_buffer_append(out, ": ")
            || !kn_buffer_append_n(out, item->name, item->name_len)
            || !kn_buffer_append(out, " (w=")
            || !kn_buffer_append_i64(out, item->weight)
            || !kn_buffer_append(out, ", v=")
            || !kn_buffer_append_i64(out, item->value)
            || !kn_buffer_append(out, ")\n")) {
            return false;
        }
    }
    return true;
}

/*
 * Fills the full 2-D DP table of rows = n+1 by cols = capacity+1. The caller
 * must already have checked the cell cap. On success *out_dp is owned by the
 * caller; on failure message holds the reason and nothing was counted.
 */
static bool build_dp_table(kn_knapsack *knap, int64_t capacity, int64_t **out_dp,
                           size_t *out_rows, size_t *out_cols, kn_buffer *message)
{
    size_t count = knap->item_count;
    size_t rows = count + 1;
    size_t cols = (size_t)capacity + 1;
    size_t cells = rows * cols;

    int64_t *dp = malloc(cells * sizeof *dp);
    if (dp == NULL) {
        dp_oom(message);
        return false;
    }
    memset(dp, 0, cells * sizeof *dp);

    size_t comparisons = 0;
    for (size_t i = 1; i < rows; i++) {
        const kn_item *item = &knap->items[i - 1];
        int64_t weight = item->weight;
        int64_t value = item->value;
        const int64_t *previous = dp + (i - 1) * cols;
        int64_t *current = dp + i * cols;
        for (size_t c = 0; c < cols; c++) {
            int64_t skip = previous[c];
            if (weight <= (int64_t)c) {
                int64_t base = previous[c - (size_t)weight];
                if (base > KN_MAX_VALUE - value) {
                    message_reset(message);
                    error_append(message, "value overflow on item '");
                    error_append_bytes(message, item->name, item->name_len);
                    error_append(message, "' at capacity ");
                    error_append_size(message, c);
                    error_append(message, ".");
                    free(dp);
                    return false;
                }
                comparisons++;
                int64_t take = base + value;
                current[c] = take > skip ? take : skip;
            } else {
                current[c] = skip;
            }
        }
    }

    knap->solves++;
    knap->dp_cells += cells;
    knap->transitions += count * cols;
    knap->comparisons += comparisons;

    *out_dp = dp;
    *out_rows = rows;
    *out_cols = cols;
    return true;
}

static bool check_cell_cap(kn_buffer *message, uint64_t rows, uint64_t cols, uint64_t cells)
{
    if (cells > KN_MAX_CELLS) {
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

/*
 * Backtracks from (n, capacity) with the prefer-skip tie-break and records
 * the last* fields and the chosen names in code-point order.
 */
static bool reconstruct_and_record(kn_knapsack *knap, const int64_t *dp, size_t cols,
                                   int64_t capacity, kn_buffer *message)
{
    size_t count = knap->item_count;
    size_t *chosen = malloc((count + 1) * sizeof *chosen);
    if (chosen == NULL) {
        return dp_oom(message);
    }
    size_t chosen_count = 0;
    size_t i = count;
    int64_t remaining = capacity;
    while (i > 0) {
        int64_t current = dp[i * cols + (size_t)remaining];
        int64_t above = dp[(i - 1) * cols + (size_t)remaining];
        if (current == above) {
            i--;
        } else {
            const kn_item *item = &knap->items[i - 1];
            chosen[chosen_count++] = i - 1;
            remaining -= item->weight;
            i--;
        }
    }

    kn_slice *names = malloc((chosen_count + 1) * sizeof *names);
    if (names == NULL) {
        free(chosen);
        return dp_oom(message);
    }
    for (size_t k = 0; k < chosen_count; k++) {
        const kn_item *item = &knap->items[chosen[chosen_count - 1 - k]];
        names[k].ptr = item->name;
        names[k].len = item->name_len;
    }
    bool ok = kn_name_list_set(&knap->last_chosen, names, chosen_count);
    free(names);
    free(chosen);
    if (!ok) {
        return dp_oom(message);
    }

    knap->has_last = true;
    knap->last_capacity = capacity;
    knap->last_value = dp[count * cols + (size_t)capacity];
    knap->last_weight = capacity - remaining;
    return true;
}

static bool append_result_line(kn_knapsack *knap, const int64_t *dp, size_t cols,
                               int64_t capacity, kn_buffer *out, kn_buffer *message)
{
    size_t count = knap->item_count;
    if (!reconstruct_and_record(knap, dp, cols, capacity, message)) {
        return false;
    }
    if (!kn_buffer_append_char(out, '[')) {
        goto oom;
    }
    for (size_t index = 0; index < knap->last_chosen.count; index++) {
        if (index > 0 && !kn_buffer_append(out, ", ")) {
            goto oom;
        }
        if (!kn_buffer_append_n(out, name_list_ptr(&knap->last_chosen, index),
                                knap->last_chosen.lengths[index])) {
            goto oom;
        }
    }
    if (!kn_buffer_append(out, "] = ")
        || !kn_buffer_append_i64(out, knap->last_value)
        || !kn_buffer_append(out, " (weight=")
        || !kn_buffer_append_i64(out, knap->last_weight)
        || !kn_buffer_append_char(out, '/')
        || !kn_buffer_append_i64(out, capacity)
        || !kn_buffer_append(out, ")\n")) {
        goto oom;
    }
    (void)count;
    return true;

oom:
    message_reset(message);
    error_append(message, "out of memory while formatting the output.");
    return false;
}

bool kn_knapsack_solve(kn_knapsack *knap, int64_t capacity, kn_buffer *out, kn_buffer *message)
{
    uint64_t rows64 = (uint64_t)knap->item_count + 1;
    uint64_t cols64 = (uint64_t)capacity + 1;
    uint64_t cells = rows64 * cols64;
    if (!check_cell_cap(message, rows64, cols64, cells)) {
        return false;
    }
    int64_t *dp = NULL;
    size_t rows = 0;
    size_t cols = 0;
    if (!build_dp_table(knap, capacity, &dp, &rows, &cols, message)) {
        return false;
    }
    bool ok = append_result_line(knap, dp, cols, capacity, out, message);
    free(dp);
    (void)rows;
    return ok;
}

bool kn_knapsack_table(kn_knapsack *knap, int64_t capacity, kn_buffer *out, kn_buffer *message)
{
    uint64_t rows64 = (uint64_t)knap->item_count + 1;
    uint64_t cols64 = (uint64_t)capacity + 1;
    uint64_t cells = rows64 * cols64;
    if (!check_cell_cap(message, rows64, cols64, cells)) {
        return false;
    }
    if (cells > KN_MAX_TABLE_CELLS) {
        message_reset(message);
        error_append(message, "table output is limited to 2000 cells (this table needs ");
        char digits[32];
        snprintf(digits, sizeof digits, "%llu", (unsigned long long)cells);
        error_append(message, digits);
        error_append(message, ").");
        return false;
    }
    int64_t *dp = NULL;
    size_t rows = 0;
    size_t cols = 0;
    if (!build_dp_table(knap, capacity, &dp, &rows, &cols, message)) {
        return false;
    }
    if (!reconstruct_and_record(knap, dp, cols, capacity, message)) {
        free(dp);
        return false;
    }

    bool ok = true;
    for (size_t i = 0; i < rows && ok; i++) {
        if (i == 0) {
            ok = kn_buffer_append(out, "0: ");
        } else {
            const kn_item *item = &knap->items[i - 1];
            ok = kn_buffer_append_size(out, i)
                 && kn_buffer_append_char(out, '(')
                 && kn_buffer_append_n(out, item->name, item->name_len)
                 && kn_buffer_append(out, "): ");
        }
        const int64_t *row = dp + i * cols;
        for (size_t c = 0; c < cols && ok; c++) {
            if (c > 0) {
                ok = kn_buffer_append_char(out, ' ');
            }
            if (ok) {
                ok = kn_buffer_append_i64(out, row[c]);
            }
        }
        if (ok) {
            ok = kn_buffer_append_char(out, '\n');
        }
    }
    free(dp);
    if (!ok) {
        message_reset(message);
        error_append(message, "out of memory while formatting the output.");
        return false;
    }
    return true;
}

/* 7. The engine ----------------------------------------------------------- */

static bool append_out_oom(kn_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory while formatting the output.");
    return false;
}

bool kn_execute(const kn_source *source, const kn_program *program,
                kn_result *result, kn_buffer *error)
{
    memset(result, 0, sizeof *result);
    error_reset(error);
    kn_buffer_init(&result->output);
    kn_name_list_init(&result->last_chosen);

    kn_knapsack knap;
    kn_knapsack_init(&knap);
    kn_buffer message;
    kn_buffer_init(&message);

    size_t operations = 0;
    size_t peak_items = 0;
    bool ok = true;

    for (size_t op_index = 0; op_index < program->count && ok; op_index++) {
        const kn_op *op = &program->ops[op_index];
        bool failed = false;

        switch (op->kind) {
        case KN_ADD:
            if (!kn_knapsack_add(&knap, op->args[0], op->weight, op->value, &message)) {
                failed = true;
            }
            break;
        case KN_REMOVE:
            if (!kn_knapsack_remove(&knap, op->args[0], &message)) {
                failed = true;
            }
            break;
        case KN_SOLVE:
            if (!kn_knapsack_solve(&knap, op->capacity, &result->output, &message)) {
                failed = true;
            }
            break;
        case KN_TABLE:
            if (!kn_knapsack_table(&knap, op->capacity, &result->output, &message)) {
                failed = true;
            }
            break;
        case KN_ITEMS:
            if (!kn_knapsack_items(&knap, &result->output)) {
                failed = append_out_oom(&message);
            }
            break;
        case KN_SIZE:
            if (!kn_buffer_append_size(&result->output, knap.item_count)
                || !kn_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case KN_EMPTY:
            if (!kn_buffer_append(&result->output,
                                  knap.item_count == 0 ? "true\n" : "false\n")) {
                failed = append_out_oom(&message);
            }
            break;
        case KN_DUMP:
            if (!kn_knapsack_dump(&knap, &result->output)) {
                failed = append_out_oom(&message);
            }
            break;
        case KN_CLEAR:
            kn_knapsack_clear(&knap);
            break;
        }

        if (failed) {
            error_prefix(error, source, op->line, op->column);
            if (message.data != NULL) {
                (void)kn_buffer_append_n(error, message.data, message.length);
            }
            ok = false;
            break;
        }

        operations++;
        if (knap.item_count > peak_items) {
            peak_items = knap.item_count;
        }
    }

    if (!ok) {
        kn_knapsack_free(&knap);
        kn_buffer_free(&message);
        kn_result_free(result);
        return false;
    }

    result->items = knap.item_count;
    result->peak_items = peak_items;
    result->operations = operations;
    result->adds = knap.adds;
    result->removes = knap.removes;
    result->solves = knap.solves;
    result->dp_cells = knap.dp_cells;
    result->transitions = knap.transitions;
    result->comparisons = knap.comparisons;
    result->has_last = knap.has_last;
    result->last_capacity = knap.last_capacity;
    result->last_value = knap.last_value;
    result->last_weight = knap.last_weight;
    if (knap.has_last) {
        result->last_chosen = knap.last_chosen;
        kn_name_list_init(&knap.last_chosen);
    }

    kn_knapsack_free(&knap);
    kn_buffer_free(&message);
    return true;
}

void kn_result_free(kn_result *result)
{
    kn_buffer_free(&result->output);
    kn_name_list_free(&result->last_chosen);
    memset(result, 0, sizeof *result);
}

/* 8. Renderers ------------------------------------------------------------ */

bool kn_json_quote(kn_buffer *out, const char *text, size_t length)
{
    if (!kn_buffer_append_char(out, '"')) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        unsigned char c = (unsigned char)text[index];
        bool ok;
        switch (c) {
        case '"':
            ok = kn_buffer_append(out, "\\\"");
            break;
        case '\\':
            ok = kn_buffer_append(out, "\\\\");
            break;
        case '\n':
            ok = kn_buffer_append(out, "\\n");
            break;
        case '\r':
            ok = kn_buffer_append(out, "\\r");
            break;
        case '\t':
            ok = kn_buffer_append(out, "\\t");
            break;
        case '\b':
            ok = kn_buffer_append(out, "\\b");
            break;
        case '\f':
            ok = kn_buffer_append(out, "\\f");
            break;
        default:
            if (c < 0x20) {
                char escaped[8];
                snprintf(escaped, sizeof escaped, "\\u%04x", (int)c);
                ok = kn_buffer_append(out, escaped);
            } else {
                ok = kn_buffer_append_char(out, (char)c);
            }
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return kn_buffer_append_char(out, '"');
}

static bool stats_row_n(kn_buffer *out, const char *key, const char *value, size_t value_len)
{
    if (!kn_buffer_append(out, key)) {
        return false;
    }
    size_t width = count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 20; pad++) {
        if (!kn_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return kn_buffer_append(out, "  ") && kn_buffer_append_n(out, value, value_len)
           && kn_buffer_append_char(out, '\n');
}

static bool stats_row(kn_buffer *out, const char *key, const char *value)
{
    return stats_row_n(out, key, value, strlen(value));
}

static bool stats_row_size(kn_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

static bool stats_row_i64(kn_buffer *out, const char *key, int64_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%lld", (long long)value);
    return stats_row(out, key, digits);
}

static bool stats_row_name_list(kn_buffer *out, const char *key, const kn_name_list *list)
{
    kn_buffer value;
    kn_buffer_init(&value);
    bool ok = kn_name_list_append(&value, list);
    if (ok) {
        ok = stats_row_n(out, key, value.data == NULL ? "" : value.data, value.length);
    }
    kn_buffer_free(&value);
    return ok;
}

bool kn_render_stats(const kn_result *result, kn_buffer *out)
{
    if (!stats_row_size(out, "items", result->items)
        || !stats_row_size(out, "peakItems", result->peak_items)
        || !stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "adds", result->adds)
        || !stats_row_size(out, "removes", result->removes)
        || !stats_row_size(out, "solves", result->solves)
        || !stats_row_size(out, "dpCells", result->dp_cells)
        || !stats_row_size(out, "transitions", result->transitions)
        || !stats_row_size(out, "comparisons", result->comparisons)) {
        return false;
    }
    if (result->has_last) {
        if (!stats_row_i64(out, "lastCapacity", result->last_capacity)
            || !stats_row_i64(out, "lastValue", result->last_value)
            || !stats_row_i64(out, "lastWeight", result->last_weight)) {
            return false;
        }
        if (!stats_row_name_list(out, "lastChosen", &result->last_chosen)) {
            return false;
        }
    } else {
        if (!stats_row(out, "lastCapacity", "-")
            || !stats_row(out, "lastValue", "-")
            || !stats_row(out, "lastWeight", "-")
            || !stats_row(out, "lastChosen", "-")) {
            return false;
        }
    }
    return true;
}

bool kn_render_json(const kn_result *result, kn_buffer *out)
{
    if (!kn_buffer_append(out, "{\n  \"items\": ")
        || !kn_buffer_append_size(out, result->items)
        || !kn_buffer_append(out, ",\n  \"peakItems\": ")
        || !kn_buffer_append_size(out, result->peak_items)
        || !kn_buffer_append(out, ",\n  \"operations\": ")
        || !kn_buffer_append_size(out, result->operations)
        || !kn_buffer_append(out, ",\n  \"adds\": ")
        || !kn_buffer_append_size(out, result->adds)
        || !kn_buffer_append(out, ",\n  \"removes\": ")
        || !kn_buffer_append_size(out, result->removes)
        || !kn_buffer_append(out, ",\n  \"solves\": ")
        || !kn_buffer_append_size(out, result->solves)
        || !kn_buffer_append(out, ",\n  \"dpCells\": ")
        || !kn_buffer_append_size(out, result->dp_cells)
        || !kn_buffer_append(out, ",\n  \"transitions\": ")
        || !kn_buffer_append_size(out, result->transitions)
        || !kn_buffer_append(out, ",\n  \"comparisons\": ")
        || !kn_buffer_append_size(out, result->comparisons)
        || !kn_buffer_append(out, ",\n  \"lastCapacity\": ")) {
        return false;
    }
    if (result->has_last) {
        if (!kn_buffer_append_i64(out, result->last_capacity)
            || !kn_buffer_append(out, ",\n  \"lastValue\": ")
            || !kn_buffer_append_i64(out, result->last_value)
            || !kn_buffer_append(out, ",\n  \"lastWeight\": ")
            || !kn_buffer_append_i64(out, result->last_weight)
            || !kn_buffer_append(out, ",\n  \"lastChosen\": ")
            || !kn_name_list_append_json(out, &result->last_chosen)) {
            return false;
        }
    } else {
        if (!kn_buffer_append(out, "null,\n  \"lastValue\": null,\n  \"lastWeight\": null,\n  \"lastChosen\": null")) {
            return false;
        }
    }
    return kn_buffer_append(out, "\n}\n");
}
