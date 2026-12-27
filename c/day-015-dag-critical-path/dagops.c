/*
 * Day 15 — DAG topological ordering and critical path (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer, UTF-8 helpers and slice comparison
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns and weight validation
 *   5. the array-backed binary min-heap of vertex indices
 *   6. the directed weighted graph, Kahn's algorithm and the forward/backward
 *      DP passes with the deterministic critical path
 *   7. the engine: running a program and collecting outputs and statistics
 *   8. stats and JSON renderers
 */
#include "dagops.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer, UTF-8 helpers and slice comparison -------------- */

void du_buffer_init(du_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void du_buffer_free(du_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(du_buffer *buffer, size_t extra)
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

bool du_buffer_append_n(du_buffer *buffer, const char *text, size_t length)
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

bool du_buffer_append(du_buffer *buffer, const char *text)
{
    return du_buffer_append_n(buffer, text, strlen(text));
}

bool du_buffer_append_char(du_buffer *buffer, char c)
{
    return du_buffer_append_n(buffer, &c, 1);
}

bool du_buffer_append_size(du_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return du_buffer_append_n(buffer, digits, (size_t)written);
}

bool du_buffer_append_i64(du_buffer *buffer, int64_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%lld", (long long)value);
    if (written < 0) {
        return false;
    }
    return du_buffer_append_n(buffer, digits, (size_t)written);
}

size_t du_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point)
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

bool du_buffer_append_code_point(du_buffer *buffer, uint32_t code_point)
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
    return du_buffer_append_n(buffer, (const char *)bytes, length);
}

int du_slice_compare(du_slice left, du_slice right)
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

bool du_slice_equal(du_slice left, du_slice right)
{
    return left.len == right.len
           && (left.len == 0 || memcmp(left.ptr, right.ptr, left.len) == 0);
}

static void error_reset(du_buffer *error)
{
    error->length = 0;
    if (error->data != NULL) {
        error->data[0] = '\0';
    }
}

static void message_reset(du_buffer *message)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
}

static void error_append(du_buffer *error, const char *text)
{
    (void)du_buffer_append(error, text);
}

static void error_append_size(du_buffer *error, size_t value)
{
    (void)du_buffer_append_size(error, value);
}

static void error_append_slice(du_buffer *error, const du_slice *slice)
{
    (void)du_buffer_append_n(error, slice->ptr, slice->len);
}

/* Appends "NAME: line N, column M: " to error. */
static void error_prefix(du_buffer *error, const du_source *source, size_t line, size_t column)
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
                          du_buffer *error)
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

bool du_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          du_source *source, du_buffer *error)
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
        du_source_free(source);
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

bool du_read_source(const char *path, FILE *stdin_stream, du_source *source, du_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        du_buffer buffer;
        du_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!du_buffer_append_n(&buffer, chunk, got)) {
                du_buffer_free(&buffer);
                error_append(error, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            du_buffer_free(&buffer);
            error_append(error, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = du_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, error);
        du_buffer_free(&buffer);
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

    du_buffer buffer;
    du_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!du_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            du_buffer_free(&buffer);
            error_append(error, "out of memory while reading '");
            error_append(error, path);
            error_append(error, "'.");
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        du_buffer_free(&buffer);
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = du_source_from_bytes(bytes, length, path, source, error);
    du_buffer_free(&buffer);
    return ok;
}

void du_source_free(du_source *source)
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
static size_t column_at(const du_slice *line, size_t offset)
{
    return count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const du_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

typedef struct {
    const char *name;
    int arity;
    du_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"addVertex", 1, DU_ADD_VERTEX},
    {"addEdge", 3, DU_ADD_EDGE},
    {"vertices", 0, DU_VERTICES},
    {"edges", 0, DU_EDGES},
    {"empty", 0, DU_EMPTY},
    {"clear", 0, DU_CLEAR},
    {"toposort", 0, DU_TOPOSORT},
    {"schedule", 0, DU_SCHEDULE},
    {"criticalPath", 0, DU_CRITICAL_PATH},
    {"dump", 0, DU_DUMP},
};

static const command_info *find_command(const du_slice *slice)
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
    du_slice slice;
    size_t start; /* byte offset within the line */
} token;

static size_t scan_tokens(const du_slice *line, size_t start, token *tokens, size_t limit)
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
 * Parses a non-negative int64 weight. On failure appends the complete
 * "NAME: line N, column M: invalid weight ..." text to error.
 */
static bool parse_weight(const du_source *source, size_t line_number, size_t column,
                         const du_slice *token, int64_t *weight, du_buffer *error)
{
    for (size_t index = 0; index < token->len; index++) {
        char c = token->ptr[index];
        if (c < '0' || c > '9') {
            error_prefix(error, source, line_number, column);
            error_append(error, "invalid weight '");
            error_append_slice(error, token);
            error_append(error, "': expected a non-negative integer.");
            return false;
        }
    }
    uint64_t value = 0;
    const uint64_t limit = (uint64_t)DU_MAX_WEIGHT;
    for (size_t index = 0; index < token->len; index++) {
        uint64_t digit = (uint64_t)(token->ptr[index] - '0');
        if (value > (limit - digit) / 10) {
            error_prefix(error, source, line_number, column);
            error_append(error, "invalid weight '");
            error_append_slice(error, token);
            error_append(error, "': exceeds 9223372036854775807.");
            return false;
        }
        value = value * 10 + digit;
    }
    *weight = (int64_t)value;
    return true;
}

static bool parse_line(const du_source *source, const du_slice *line, size_t line_number,
                       du_op *out, bool *has_op, du_buffer *error)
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
    du_slice command = {line->ptr + command_start, index - command_start};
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

    if (info->kind == DU_ADD_EDGE) {
        int64_t weight = 0;
        if (!parse_weight(source, line_number, column_at(line, tokens[2].start),
                          &tokens[2].slice, &weight, error)) {
            *has_op = false;
            return false;
        }
        out->args[0] = tokens[0].slice;
        out->args[1] = tokens[1].slice;
        out->arg_count = 2;
        out->weight = weight;
        return true;
    }

    out->arg_count = (size_t)info->arity;
    for (size_t arg = 0; arg < (size_t)info->arity; arg++) {
        out->args[arg] = tokens[arg].slice;
    }
    return true;
}

bool du_parse_source(const du_source *source, du_program *program, du_buffer *error)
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
        du_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[index], index + 1, &op, &has_op, error)) {
            program->count = count;
            du_program_free(program);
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

void du_program_free(du_program *program)
{
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}


/* 5. The binary min-heap of vertex indices --------------------------------- */

void du_index_heap_init(du_index_heap *heap)
{
    heap->items = NULL;
    heap->count = 0;
    heap->capacity = 0;
    heap->pushes = 0;
    heap->pops = 0;
    heap->comparisons = 0;
}

void du_index_heap_free(du_index_heap *heap)
{
    free(heap->items);
    memset(heap, 0, sizeof *heap);
}

bool du_index_heap_push(du_index_heap *heap, size_t vertex)
{
    if (heap->count == heap->capacity) {
        size_t capacity = heap->capacity == 0 ? 8 : heap->capacity * 2;
        size_t *grown = realloc(heap->items, capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        heap->items = grown;
        heap->capacity = capacity;
    }
    size_t index = heap->count;
    heap->count++;
    heap->pushes++;
    heap->items[index] = vertex;
    while (index > 0) {
        size_t parent = (index - 1) / 2;
        heap->comparisons++;
        if (!(heap->items[index] < heap->items[parent])) {
            break;
        }
        size_t swap = heap->items[index];
        heap->items[index] = heap->items[parent];
        heap->items[parent] = swap;
        index = parent;
    }
    return true;
}

bool du_index_heap_pop(du_index_heap *heap, size_t *out_vertex)
{
    if (heap->count == 0) {
        return false;
    }
    heap->pops++;
    *out_vertex = heap->items[0];
    size_t last = heap->items[heap->count - 1];
    heap->count--;
    if (heap->count > 0) {
        heap->items[0] = last;
        size_t index = 0;
        while (true) {
            size_t left = 2 * index + 1;
            if (left >= heap->count) {
                break;
            }
            size_t right = left + 1;
            size_t best = left;
            if (right < heap->count) {
                heap->comparisons++;
                if (heap->items[right] < heap->items[left]) {
                    best = right;
                }
            }
            heap->comparisons++;
            if (!(heap->items[best] < heap->items[index])) {
                break;
            }
            size_t swap = heap->items[index];
            heap->items[index] = heap->items[best];
            heap->items[best] = swap;
            index = best;
        }
    }
    return true;
}

/* 6. The graph, Kahn's algorithm and the critical path --------------------- */

static bool append_out_oom(du_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory while formatting the output.");
    return false;
}

static bool dag_oom(du_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory while growing the graph.");
    return false;
}

static void error_append_bytes(du_buffer *error, const char *bytes, size_t length)
{
    (void)du_buffer_append_n(error, bytes, length);
}

/* -- name lists ----------------------------------------------------------- */

void du_name_list_init(du_name_list *list)
{
    du_buffer_init(&list->data);
    list->offsets = NULL;
    list->lengths = NULL;
    list->count = 0;
    list->capacity = 0;
}

void du_name_list_free(du_name_list *list)
{
    du_buffer_free(&list->data);
    free(list->offsets);
    free(list->lengths);
    memset(list, 0, sizeof *list);
}

static void name_list_reset(du_name_list *list)
{
    list->count = 0;
    list->data.length = 0;
    if (list->data.data != NULL) {
        list->data.data[0] = '\0';
    }
}

bool du_name_list_set(du_name_list *list, const du_slice *names, size_t count)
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
        if (!du_buffer_append_n(&list->data, names[index].ptr, names[index].len)) {
            return false;
        }
        list->count++;
    }
    return true;
}

static const char *name_list_ptr(const du_name_list *list, size_t index)
{
    return list->data.data == NULL ? "" : list->data.data + list->offsets[index];
}

bool du_name_list_append(du_buffer *out, const du_name_list *list)
{
    if (!du_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < list->count; index++) {
        if (index > 0 && !du_buffer_append(out, ", ")) {
            return false;
        }
        if (!du_buffer_append_n(out, name_list_ptr(list, index), list->lengths[index])) {
            return false;
        }
    }
    return du_buffer_append_char(out, ']');
}

bool du_name_list_append_json(du_buffer *out, const du_name_list *list)
{
    if (!du_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < list->count; index++) {
        if (index > 0 && !du_buffer_append(out, ", ")) {
            return false;
        }
        if (!du_json_quote(out, name_list_ptr(list, index), list->lengths[index])) {
            return false;
        }
    }
    return du_buffer_append_char(out, ']');
}

/* -- graph lifecycle ------------------------------------------------------ */

void du_dag_init(du_dag_graph *graph)
{
    memset(graph, 0, sizeof *graph);
    du_name_list_init(&graph->last_order);
    du_name_list_init(&graph->last_critical_path);
}

static void dag_release_vertices(du_dag_graph *graph)
{
    for (size_t vertex = 0; vertex < graph->vertex_count; vertex++) {
        du_dag_vertex *current = &graph->vertices[vertex];
        for (size_t edge = 0; edge < current->edge_count; edge++) {
            free(current->edges[edge].name);
        }
        free(current->edges);
        free(current->name);
    }
    graph->vertex_count = 0;
    graph->edge_count = 0;
}

void du_dag_free(du_dag_graph *graph)
{
    dag_release_vertices(graph);
    free(graph->vertices);
    du_name_list_free(&graph->last_order);
    du_name_list_free(&graph->last_critical_path);
    memset(graph, 0, sizeof *graph);
}

void du_dag_clear(du_dag_graph *graph)
{
    dag_release_vertices(graph);
    graph->has_duration = false;
    graph->last_duration = 0;
    graph->has_order = false;
    name_list_reset(&graph->last_order);
    graph->has_critical_path = false;
    name_list_reset(&graph->last_critical_path);
}

/* -- vertex lookup -------------------------------------------------------- */

static du_slice vertex_slice(const du_dag_vertex *vertex)
{
    du_slice slice = {vertex->name, vertex->name_len};
    return slice;
}

static size_t vertex_lower_bound(const du_dag_graph *graph, du_slice name)
{
    size_t low = 0;
    size_t high = graph->vertex_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        du_slice current = vertex_slice(&graph->vertices[middle]);
        if (du_slice_compare(current, name) < 0) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return low;
}

static bool vertex_at_matches(const du_dag_graph *graph, size_t index, du_slice name)
{
    if (index >= graph->vertex_count) {
        return false;
    }
    return du_slice_equal(vertex_slice(&graph->vertices[index]), name);
}

static bool find_vertex(const du_dag_graph *graph, du_slice name, size_t *index)
{
    size_t at = vertex_lower_bound(graph, name);
    if (!vertex_at_matches(graph, at, name)) {
        return false;
    }
    *index = at;
    return true;
}

/*
 * Index of an existing neighbour name. Every stored edge names a vertex of
 * the graph (edges are only added between existing vertices), so the lower
 * bound is the vertex itself.
 */
static size_t find_vertex_index(const du_dag_graph *graph, const char *name, size_t name_len)
{
    du_slice slice = {name, name_len};
    return vertex_lower_bound(graph, slice);
}

static bool require_vertex(const du_dag_graph *graph, du_slice name, size_t *index,
                           du_buffer *message)
{
    if (!find_vertex(graph, name, index)) {
        message_reset(message);
        error_append(message, "vertex '");
        error_append_bytes(message, name.ptr, name.len);
        error_append(message, "' does not exist.");
        return false;
    }
    return true;
}

static bool copy_bytes(du_slice name, char **out_ptr, size_t *out_len)
{
    char *copy = malloc(name.len + 1);
    if (copy == NULL) {
        return false;
    }
    if (name.len > 0) {
        memcpy(copy, name.ptr, name.len);
    }
    copy[name.len] = '\0';
    *out_ptr = copy;
    *out_len = name.len;
    return true;
}

/* -- mutation ------------------------------------------------------------- */

bool du_dag_add_vertex(du_dag_graph *graph, du_slice name, du_buffer *message)
{
    message_reset(message);
    size_t at = vertex_lower_bound(graph, name);
    if (vertex_at_matches(graph, at, name)) {
        error_append(message, "vertex '");
        error_append_bytes(message, name.ptr, name.len);
        error_append(message, "' already exists.");
        return false;
    }
    if (graph->vertex_count == graph->vertex_capacity) {
        size_t capacity = graph->vertex_capacity == 0 ? 8 : graph->vertex_capacity * 2;
        du_dag_vertex *grown = realloc(graph->vertices, capacity * sizeof *grown);
        if (grown == NULL) {
            return dag_oom(message);
        }
        graph->vertices = grown;
        graph->vertex_capacity = capacity;
    }
    du_dag_vertex fresh;
    memset(&fresh, 0, sizeof fresh);
    if (!copy_bytes(name, &fresh.name, &fresh.name_len)) {
        return dag_oom(message);
    }
    if (at < graph->vertex_count) {
        memmove(&graph->vertices[at + 1], &graph->vertices[at],
                (graph->vertex_count - at) * sizeof *graph->vertices);
    }
    graph->vertices[at] = fresh;
    graph->vertex_count++;
    graph->adds++;
    return true;
}

bool du_dag_add_edge(du_dag_graph *graph, du_slice from, du_slice to, int64_t weight,
                     du_buffer *message)
{
    message_reset(message);
    size_t from_index = 0;
    size_t to_index = 0;
    if (!require_vertex(graph, from, &from_index, message)) {
        return false;
    }
    if (!require_vertex(graph, to, &to_index, message)) {
        return false;
    }
    if (from_index == to_index) {
        error_append(message, "self-loop on '");
        error_append_bytes(message, from.ptr, from.len);
        error_append(message, "' is not allowed.");
        return false;
    }
    du_dag_vertex *vertex = &graph->vertices[from_index];
    if (vertex->edge_count == vertex->edge_capacity) {
        size_t capacity = vertex->edge_capacity == 0 ? 4 : vertex->edge_capacity * 2;
        du_dag_edge *grown = realloc(vertex->edges, capacity * sizeof *grown);
        if (grown == NULL) {
            return dag_oom(message);
        }
        vertex->edges = grown;
        vertex->edge_capacity = capacity;
    }
    du_dag_edge fresh;
    memset(&fresh, 0, sizeof fresh);
    if (!copy_bytes(to, &fresh.name, &fresh.name_len)) {
        return dag_oom(message);
    }
    fresh.weight = weight;
    vertex->edges[vertex->edge_count] = fresh;
    vertex->edge_count++;
    graph->edge_count++;
    graph->adds++;
    return true;
}

/* -- Kahn's algorithm ----------------------------------------------------- */

/*
 * Runs Kahn's algorithm with the binary min-heap. On success returns true and
 * fills *order_out (vertex indices in topological order, vertex_count long)
 * and *in_degree_out (the original in-degrees, vertex_count long). On a cycle
 * returns false with message "cycle detected: [u, v, ...]." listing the
 * vertices still holding an in-degree above zero, in code-point order.
 */
static bool dag_kahn(du_dag_graph *graph, size_t **order_out, size_t **in_degree_out,
                     du_buffer *message)
{
    size_t count = graph->vertex_count;
    *order_out = NULL;
    *in_degree_out = NULL;

    size_t *in_degree = NULL;
    size_t *original = NULL;
    size_t *order = NULL;
    if (count > 0) {
        in_degree = malloc(count * sizeof *in_degree);
        original = malloc(count * sizeof *original);
        order = malloc(count * sizeof *order);
        if (in_degree == NULL || original == NULL || order == NULL) {
            free(in_degree);
            free(original);
            free(order);
            return dag_oom(message);
        }
        for (size_t v = 0; v < count; v++) {
            in_degree[v] = 0;
            original[v] = 0;
        }
    }

    for (size_t u = 0; u < count; u++) {
        const du_dag_vertex *vertex = &graph->vertices[u];
        for (size_t edge = 0; edge < vertex->edge_count; edge++) {
            size_t v = find_vertex_index(graph, vertex->edges[edge].name,
                                         vertex->edges[edge].name_len);
            in_degree[v]++;
            original[v]++;
            graph->edges_examined++;
        }
    }

    du_index_heap heap;
    du_index_heap_init(&heap);
    size_t emitted = 0;
    bool oom = false;
    for (size_t v = 0; v < count && !oom; v++) {
        if (in_degree[v] == 0 && !du_index_heap_push(&heap, v)) {
            oom = true;
        }
    }
    while (!oom && heap.count > 0) {
        size_t u = 0;
        (void)du_index_heap_pop(&heap, &u);
        order[emitted++] = u;
        const du_dag_vertex *vertex = &graph->vertices[u];
        for (size_t edge = 0; edge < vertex->edge_count; edge++) {
            size_t v = find_vertex_index(graph, vertex->edges[edge].name,
                                         vertex->edges[edge].name_len);
            graph->edges_examined++;
            in_degree[v]--;
            if (in_degree[v] == 0 && !du_index_heap_push(&heap, v)) {
                oom = true;
                break;
            }
        }
    }

    graph->heap_pushes += heap.pushes;
    graph->heap_pops += heap.pops;
    graph->comparisons += heap.comparisons;
    du_index_heap_free(&heap);

    if (oom) {
        free(in_degree);
        free(original);
        free(order);
        return dag_oom(message);
    }

    if (emitted < count) {
        message_reset(message);
        error_append(message, "cycle detected: [");
        bool first = true;
        for (size_t v = 0; v < count; v++) {
            if (in_degree[v] > 0) {
                if (!first) {
                    error_append(message, ", ");
                }
                error_append_bytes(message, graph->vertices[v].name,
                                   graph->vertices[v].name_len);
                first = false;
            }
        }
        error_append(message, "].");
        free(in_degree);
        free(original);
        free(order);
        return false;
    }

    free(in_degree);
    *order_out = order;
    *in_degree_out = original;
    return true;
}

/* -- index lists and name lists ------------------------------------------- */

static bool set_names_from_indices(du_dag_graph *graph, du_name_list *list,
                                   const size_t *indices, size_t count)
{
    du_slice *names = NULL;
    if (count > 0) {
        names = malloc(count * sizeof *names);
        if (names == NULL) {
            return false;
        }
        for (size_t index = 0; index < count; index++) {
            names[index] = vertex_slice(&graph->vertices[indices[index]]);
        }
    }
    bool ok = du_name_list_set(list, names, count);
    free(names);
    return ok;
}

static bool append_names_from_indices(du_buffer *out, const du_dag_graph *graph,
                                      const size_t *indices, size_t count)
{
    if (!du_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < count; index++) {
        if (index > 0 && !du_buffer_append(out, ", ")) {
            return false;
        }
        const du_dag_vertex *vertex = &graph->vertices[indices[index]];
        if (!du_buffer_append_n(out, vertex->name, vertex->name_len)) {
            return false;
        }
    }
    return du_buffer_append_char(out, ']');
}

/* -- toposort ------------------------------------------------------------- */

bool du_dag_toposort(du_dag_graph *graph, du_buffer *out, du_buffer *message)
{
    message_reset(message);
    graph->topo_runs++;
    size_t *order = NULL;
    size_t *in_degree = NULL;
    if (!dag_kahn(graph, &order, &in_degree, message)) {
        return false;
    }
    size_t count = graph->vertex_count;
    bool ok = set_names_from_indices(graph, &graph->last_order, order, count);
    if (ok) {
        graph->has_order = true;
        ok = append_names_from_indices(out, graph, order, count)
             && du_buffer_append_char(out, '\n');
    }
    free(order);
    free(in_degree);
    if (!ok) {
        return append_out_oom(message);
    }
    return true;
}

/* -- forward and backward passes ------------------------------------------ */

typedef struct {
    size_t *order;
    size_t *in_degree;
    int64_t *earliest;
    int64_t *latest;
    int64_t *slack;
    int64_t duration;
} dag_schedule;

static void dag_schedule_free(dag_schedule *schedule)
{
    free(schedule->order);
    free(schedule->in_degree);
    free(schedule->earliest);
    free(schedule->latest);
    free(schedule->slack);
    memset(schedule, 0, sizeof *schedule);
}

/*
 * Runs Kahn's algorithm, the forward pass (earliest, with checked 64-bit
 * addition) and the backward pass (latest, slack). On overflow or a cycle
 * returns false and fills message.
 */
static bool dag_compute_schedule(du_dag_graph *graph, dag_schedule *schedule,
                                 du_buffer *message)
{
    memset(schedule, 0, sizeof *schedule);
    size_t *order = NULL;
    size_t *in_degree = NULL;
    if (!dag_kahn(graph, &order, &in_degree, message)) {
        return false;
    }
    size_t count = graph->vertex_count;
    int64_t *earliest = NULL;
    int64_t *latest = NULL;
    int64_t *slack = NULL;
    if (count > 0) {
        earliest = calloc(count, sizeof *earliest);
        latest = malloc(count * sizeof *latest);
        slack = malloc(count * sizeof *slack);
        if (earliest == NULL || latest == NULL || slack == NULL) {
            free(order);
            free(in_degree);
            free(earliest);
            free(latest);
            free(slack);
            return dag_oom(message);
        }
    }

    /* Forward pass over the topological order. */
    for (size_t position = 0; position < count; position++) {
        size_t u = order[position];
        int64_t base = earliest[u];
        const du_dag_vertex *vertex = &graph->vertices[u];
        for (size_t edge_index = 0; edge_index < vertex->edge_count; edge_index++) {
            const du_dag_edge *edge = &vertex->edges[edge_index];
            graph->edges_examined++;
            if (base > DU_MAX_WEIGHT - edge->weight) {
                message_reset(message);
                error_append(message, "earliest time overflow on edge '");
                error_append_bytes(message, vertex->name, vertex->name_len);
                error_append(message, "' -> '");
                error_append_bytes(message, edge->name, edge->name_len);
                error_append(message, "'.");
                free(order);
                free(in_degree);
                free(earliest);
                free(latest);
                free(slack);
                return false;
            }
            int64_t candidate = base + edge->weight;
            size_t v = find_vertex_index(graph, edge->name, edge->name_len);
            if (candidate > earliest[v]) {
                earliest[v] = candidate;
            }
        }
    }

    int64_t duration = 0;
    for (size_t v = 0; v < count; v++) {
        if (earliest[v] > duration) {
            duration = earliest[v];
        }
    }

    /* Backward pass over the reverse topological order. */
    for (size_t v = 0; v < count; v++) {
        latest[v] = duration;
    }
    for (size_t position = count; position > 0; position--) {
        size_t u = order[position - 1];
        int64_t current = latest[u];
        const du_dag_vertex *vertex = &graph->vertices[u];
        for (size_t edge_index = 0; edge_index < vertex->edge_count; edge_index++) {
            const du_dag_edge *edge = &vertex->edges[edge_index];
            graph->edges_examined++;
            size_t v = find_vertex_index(graph, edge->name, edge->name_len);
            /* latest[v] >= earliest[v] >= earliest[u] + weight >= weight, so no
               underflow is possible once the forward pass succeeded. */
            int64_t candidate = latest[v] - edge->weight;
            if (candidate < current) {
                current = candidate;
            }
        }
        latest[u] = current;
    }

    for (size_t v = 0; v < count; v++) {
        slack[v] = latest[v] - earliest[v];
    }

    schedule->order = order;
    schedule->in_degree = in_degree;
    schedule->earliest = earliest;
    schedule->latest = latest;
    schedule->slack = slack;
    schedule->duration = duration;
    return true;
}

bool du_dag_schedule(du_dag_graph *graph, du_buffer *out, du_buffer *message)
{
    message_reset(message);
    graph->schedule_runs++;
    dag_schedule schedule;
    if (!dag_compute_schedule(graph, &schedule, message)) {
        return false;
    }
    size_t count = graph->vertex_count;
    bool ok = set_names_from_indices(graph, &graph->last_order, schedule.order, count);
    if (!ok) {
        dag_schedule_free(&schedule);
        return append_out_oom(message);
    }
    graph->has_order = true;
    graph->has_duration = true;
    graph->last_duration = schedule.duration;
    for (size_t position = 0; position < count && ok; position++) {
        size_t u = schedule.order[position];
        const du_dag_vertex *vertex = &graph->vertices[u];
        ok = du_buffer_append_n(out, vertex->name, vertex->name_len)
             && du_buffer_append(out, ": earliest=")
             && du_buffer_append_i64(out, schedule.earliest[u])
             && du_buffer_append(out, ", latest=")
             && du_buffer_append_i64(out, schedule.latest[u])
             && du_buffer_append(out, ", slack=")
             && du_buffer_append_i64(out, schedule.slack[u])
             && du_buffer_append_char(out, '\n');
    }
    dag_schedule_free(&schedule);
    if (!ok) {
        return append_out_oom(message);
    }
    return true;
}

bool du_dag_critical_path(du_dag_graph *graph, du_buffer *out, du_buffer *message)
{
    message_reset(message);
    graph->critical_runs++;
    dag_schedule schedule;
    if (!dag_compute_schedule(graph, &schedule, message)) {
        return false;
    }
    size_t count = graph->vertex_count;
    bool ok = set_names_from_indices(graph, &graph->last_order, schedule.order, count);
    if (!ok) {
        dag_schedule_free(&schedule);
        return append_out_oom(message);
    }
    graph->has_order = true;
    graph->has_duration = true;
    graph->last_duration = schedule.duration;

    size_t *path = NULL;
    size_t path_count = 0;
    if (count > 0) {
        path = malloc(count * sizeof *path);
        if (path == NULL) {
            dag_schedule_free(&schedule);
            return append_out_oom(message);
        }
        size_t start = SIZE_MAX;
        for (size_t v = 0; v < count; v++) {
            if (schedule.in_degree[v] == 0 && schedule.slack[v] == 0) {
                start = v;
                break;
            }
        }
        if (start != SIZE_MAX) {
            path[path_count++] = start;
            size_t current = start;
            while (true) {
                size_t best = SIZE_MAX;
                const du_dag_vertex *vertex = &graph->vertices[current];
                for (size_t edge_index = 0; edge_index < vertex->edge_count; edge_index++) {
                    const du_dag_edge *edge = &vertex->edges[edge_index];
                    graph->edges_examined++;
                    size_t v = find_vertex_index(graph, edge->name, edge->name_len);
                    if (schedule.slack[v] == 0
                        && schedule.earliest[current] + edge->weight == schedule.earliest[v]) {
                        if (best == SIZE_MAX || v < best) {
                            best = v;
                        }
                    }
                }
                if (best == SIZE_MAX) {
                    break;
                }
                path[path_count++] = best;
                current = best;
            }
        }
    }

    ok = set_names_from_indices(graph, &graph->last_critical_path, path, path_count);
    if (ok) {
        graph->has_critical_path = true;
        ok = append_names_from_indices(out, graph, path, path_count)
             && du_buffer_append(out, " = ")
             && du_buffer_append_i64(out, schedule.duration)
             && du_buffer_append_char(out, '\n');
    }
    free(path);
    dag_schedule_free(&schedule);
    if (!ok) {
        return append_out_oom(message);
    }
    return true;
}

bool du_dag_dump_lines(du_dag_graph *graph, du_buffer *out)
{
    for (size_t index = 0; index < graph->vertex_count; index++) {
        const du_dag_vertex *vertex = &graph->vertices[index];
        if (!du_buffer_append_n(out, vertex->name, vertex->name_len)
            || !du_buffer_append(out, ": [")) {
            return false;
        }
        for (size_t edge = 0; edge < vertex->edge_count; edge++) {
            if (edge > 0 && !du_buffer_append(out, ", ")) {
                return false;
            }
            if (!du_buffer_append_n(out, vertex->edges[edge].name, vertex->edges[edge].name_len)
                || !du_buffer_append_char(out, '(')
                || !du_buffer_append_i64(out, vertex->edges[edge].weight)
                || !du_buffer_append_char(out, ')')) {
                return false;
            }
        }
        if (!du_buffer_append(out, "]\n")) {
            return false;
        }
    }
    return true;
}

/* 7. The engine ----------------------------------------------------------- */

bool du_execute(const du_source *source, const du_program *program,
                du_result *result, du_buffer *error)
{
    memset(result, 0, sizeof *result);
    error_reset(error);
    du_buffer_init(&result->output);
    du_name_list_init(&result->last_order);
    du_name_list_init(&result->last_critical_path);

    du_dag_graph graph;
    du_dag_init(&graph);
    du_buffer message;
    du_buffer_init(&message);

    size_t operations = 0;
    size_t peak_vertices = 0;
    size_t peak_edges = 0;
    bool ok = true;

    for (size_t op_index = 0; op_index < program->count && ok; op_index++) {
        const du_op *op = &program->ops[op_index];
        bool failed = false;

        switch (op->kind) {
        case DU_ADD_VERTEX:
            if (!du_dag_add_vertex(&graph, op->args[0], &message)) {
                failed = true;
            }
            break;
        case DU_ADD_EDGE:
            if (!du_dag_add_edge(&graph, op->args[0], op->args[1], op->weight, &message)) {
                failed = true;
            }
            break;
        case DU_VERTICES:
            if (!du_buffer_append_size(&result->output, graph.vertex_count)
                || !du_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case DU_EDGES:
            if (!du_buffer_append_size(&result->output, graph.edge_count)
                || !du_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case DU_EMPTY:
            if (!du_buffer_append(&result->output,
                                  graph.vertex_count == 0 ? "true\n" : "false\n")) {
                failed = append_out_oom(&message);
            }
            break;
        case DU_CLEAR:
            du_dag_clear(&graph);
            break;
        case DU_TOPOSORT:
            if (!du_dag_toposort(&graph, &result->output, &message)) {
                failed = true;
            }
            break;
        case DU_SCHEDULE:
            if (!du_dag_schedule(&graph, &result->output, &message)) {
                failed = true;
            }
            break;
        case DU_CRITICAL_PATH:
            if (!du_dag_critical_path(&graph, &result->output, &message)) {
                failed = true;
            }
            break;
        case DU_DUMP:
            if (!du_dag_dump_lines(&graph, &result->output)) {
                failed = append_out_oom(&message);
            }
            break;
        }

        if (failed) {
            error_prefix(error, source, op->line, op->column);
            if (message.data != NULL) {
                (void)du_buffer_append_n(error, message.data, message.length);
            }
            ok = false;
            break;
        }

        operations++;
        if (graph.vertex_count > peak_vertices) {
            peak_vertices = graph.vertex_count;
        }
        if (graph.edge_count > peak_edges) {
            peak_edges = graph.edge_count;
        }
    }

    if (!ok) {
        du_dag_free(&graph);
        du_buffer_free(&message);
        du_result_free(result);
        return false;
    }

    result->vertices = graph.vertex_count;
    result->peak_vertices = peak_vertices;
    result->edges = graph.edge_count;
    result->peak_edges = peak_edges;
    result->operations = operations;
    result->adds = graph.adds;
    result->topo_runs = graph.topo_runs;
    result->schedule_runs = graph.schedule_runs;
    result->critical_runs = graph.critical_runs;
    result->heap_pushes = graph.heap_pushes;
    result->heap_pops = graph.heap_pops;
    result->comparisons = graph.comparisons;
    result->edges_examined = graph.edges_examined;
    result->has_duration = graph.has_duration;
    result->last_duration = graph.last_duration;
    result->has_order = graph.has_order;
    if (graph.has_order) {
        result->last_order = graph.last_order;
        du_name_list_init(&graph.last_order);
    }
    result->has_critical_path = graph.has_critical_path;
    if (graph.has_critical_path) {
        result->last_critical_path = graph.last_critical_path;
        du_name_list_init(&graph.last_critical_path);
    }

    du_dag_free(&graph);
    du_buffer_free(&message);
    return true;
}

void du_result_free(du_result *result)
{
    du_buffer_free(&result->output);
    du_name_list_free(&result->last_order);
    du_name_list_free(&result->last_critical_path);
    memset(result, 0, sizeof *result);
}

/* 8. Renderers ------------------------------------------------------------ */

bool du_json_quote(du_buffer *out, const char *text, size_t length)
{
    if (!du_buffer_append_char(out, '"')) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        unsigned char c = (unsigned char)text[index];
        bool ok;
        switch (c) {
        case '"':
            ok = du_buffer_append(out, "\\\"");
            break;
        case '\\':
            ok = du_buffer_append(out, "\\\\");
            break;
        case '\n':
            ok = du_buffer_append(out, "\\n");
            break;
        case '\r':
            ok = du_buffer_append(out, "\\r");
            break;
        case '\t':
            ok = du_buffer_append(out, "\\t");
            break;
        case '\b':
            ok = du_buffer_append(out, "\\b");
            break;
        case '\f':
            ok = du_buffer_append(out, "\\f");
            break;
        default:
            if (c < 0x20) {
                char escaped[8];
                snprintf(escaped, sizeof escaped, "\\u%04x", (int)c);
                ok = du_buffer_append(out, escaped);
            } else {
                ok = du_buffer_append_char(out, (char)c);
            }
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return du_buffer_append_char(out, '"');
}

static bool stats_row_n(du_buffer *out, const char *key, const char *value, size_t value_len)
{
    if (!du_buffer_append(out, key)) {
        return false;
    }
    size_t width = count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 20; pad++) {
        if (!du_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return du_buffer_append(out, "  ") && du_buffer_append_n(out, value, value_len)
           && du_buffer_append_char(out, '\n');
}

static bool stats_row(du_buffer *out, const char *key, const char *value)
{
    return stats_row_n(out, key, value, strlen(value));
}

static bool stats_row_size(du_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

static bool stats_row_i64(du_buffer *out, const char *key, int64_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%lld", (long long)value);
    return stats_row(out, key, digits);
}

static bool stats_row_name_list(du_buffer *out, const char *key, const du_name_list *list)
{
    du_buffer value;
    du_buffer_init(&value);
    bool ok = du_name_list_append(&value, list);
    if (ok) {
        ok = stats_row_n(out, key, value.data == NULL ? "" : value.data, value.length);
    }
    du_buffer_free(&value);
    return ok;
}

bool du_render_stats(const du_result *result, du_buffer *out)
{
    if (!stats_row_size(out, "vertices", result->vertices)
        || !stats_row_size(out, "peakVertices", result->peak_vertices)
        || !stats_row_size(out, "edges", result->edges)
        || !stats_row_size(out, "peakEdges", result->peak_edges)
        || !stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "adds", result->adds)
        || !stats_row_size(out, "topoRuns", result->topo_runs)
        || !stats_row_size(out, "scheduleRuns", result->schedule_runs)
        || !stats_row_size(out, "criticalRuns", result->critical_runs)
        || !stats_row_size(out, "heapPushes", result->heap_pushes)
        || !stats_row_size(out, "heapPops", result->heap_pops)
        || !stats_row_size(out, "comparisons", result->comparisons)
        || !stats_row_size(out, "edgesExamined", result->edges_examined)) {
        return false;
    }
    if (result->has_duration) {
        if (!stats_row_i64(out, "lastDuration", result->last_duration)) {
            return false;
        }
    } else if (!stats_row(out, "lastDuration", "-")) {
        return false;
    }
    if (result->has_order) {
        if (!stats_row_name_list(out, "lastOrder", &result->last_order)) {
            return false;
        }
    } else if (!stats_row(out, "lastOrder", "-")) {
        return false;
    }
    if (result->has_critical_path) {
        if (!stats_row_name_list(out, "lastCriticalPath", &result->last_critical_path)) {
            return false;
        }
    } else if (!stats_row(out, "lastCriticalPath", "-")) {
        return false;
    }
    return true;
}

bool du_render_json(const du_result *result, du_buffer *out)
{
    if (!du_buffer_append(out, "{\n  \"vertices\": ")
        || !du_buffer_append_size(out, result->vertices)
        || !du_buffer_append(out, ",\n  \"peakVertices\": ")
        || !du_buffer_append_size(out, result->peak_vertices)
        || !du_buffer_append(out, ",\n  \"edges\": ")
        || !du_buffer_append_size(out, result->edges)
        || !du_buffer_append(out, ",\n  \"peakEdges\": ")
        || !du_buffer_append_size(out, result->peak_edges)
        || !du_buffer_append(out, ",\n  \"operations\": ")
        || !du_buffer_append_size(out, result->operations)
        || !du_buffer_append(out, ",\n  \"adds\": ")
        || !du_buffer_append_size(out, result->adds)
        || !du_buffer_append(out, ",\n  \"topoRuns\": ")
        || !du_buffer_append_size(out, result->topo_runs)
        || !du_buffer_append(out, ",\n  \"scheduleRuns\": ")
        || !du_buffer_append_size(out, result->schedule_runs)
        || !du_buffer_append(out, ",\n  \"criticalRuns\": ")
        || !du_buffer_append_size(out, result->critical_runs)
        || !du_buffer_append(out, ",\n  \"heapPushes\": ")
        || !du_buffer_append_size(out, result->heap_pushes)
        || !du_buffer_append(out, ",\n  \"heapPops\": ")
        || !du_buffer_append_size(out, result->heap_pops)
        || !du_buffer_append(out, ",\n  \"comparisons\": ")
        || !du_buffer_append_size(out, result->comparisons)
        || !du_buffer_append(out, ",\n  \"edgesExamined\": ")
        || !du_buffer_append_size(out, result->edges_examined)
        || !du_buffer_append(out, ",\n  \"lastDuration\": ")) {
        return false;
    }
    if (result->has_duration) {
        if (!du_buffer_append_i64(out, result->last_duration)) {
            return false;
        }
    } else if (!du_buffer_append(out, "null")) {
        return false;
    }
    if (!du_buffer_append(out, ",\n  \"lastOrder\": ")) {
        return false;
    }
    if (result->has_order) {
        if (!du_name_list_append_json(out, &result->last_order)) {
            return false;
        }
    } else if (!du_buffer_append(out, "null")) {
        return false;
    }
    if (!du_buffer_append(out, ",\n  \"lastCriticalPath\": ")) {
        return false;
    }
    if (result->has_critical_path) {
        if (!du_name_list_append_json(out, &result->last_critical_path)) {
            return false;
        }
    } else if (!du_buffer_append(out, "null")) {
        return false;
    }
    return du_buffer_append(out, "\n}\n");
}
