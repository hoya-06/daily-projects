/*
 * Day 13 — weighted graph with sorted adjacency lists, BFS, DFS and Dijkstra
 * (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer, UTF-8 helpers and slice comparison
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns and weight validation
 *   5. the binary min-heap
 *   6. the graph: sorted vertex/edge arrays, BFS, DFS, components, Dijkstra
 *   7. the engine: running a program and collecting outputs and statistics
 *   8. stats and JSON renderers
 */
#include "graphops.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer, UTF-8 helpers and slice comparison -------------- */

void go_buffer_init(go_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void go_buffer_free(go_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(go_buffer *buffer, size_t extra)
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

bool go_buffer_append_n(go_buffer *buffer, const char *text, size_t length)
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

bool go_buffer_append(go_buffer *buffer, const char *text)
{
    return go_buffer_append_n(buffer, text, strlen(text));
}

bool go_buffer_append_char(go_buffer *buffer, char c)
{
    return go_buffer_append_n(buffer, &c, 1);
}

bool go_buffer_append_size(go_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return go_buffer_append_n(buffer, digits, (size_t)written);
}

bool go_buffer_append_i64(go_buffer *buffer, int64_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%lld", (long long)value);
    if (written < 0) {
        return false;
    }
    return go_buffer_append_n(buffer, digits, (size_t)written);
}

size_t go_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point)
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

bool go_buffer_append_code_point(go_buffer *buffer, uint32_t code_point)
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
    return go_buffer_append_n(buffer, (const char *)bytes, length);
}

int go_slice_compare(go_slice left, go_slice right)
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

bool go_slice_equal(go_slice left, go_slice right)
{
    return left.len == right.len
           && (left.len == 0 || memcmp(left.ptr, right.ptr, left.len) == 0);
}

static void error_reset(go_buffer *error)
{
    error->length = 0;
    if (error->data != NULL) {
        error->data[0] = '\0';
    }
}

static void message_reset(go_buffer *message)
{
    message->length = 0;
    if (message->data != NULL) {
        message->data[0] = '\0';
    }
}

static void error_append(go_buffer *error, const char *text)
{
    (void)go_buffer_append(error, text);
}

static void error_append_size(go_buffer *error, size_t value)
{
    (void)go_buffer_append_size(error, value);
}

static void error_append_slice(go_buffer *error, const go_slice *slice)
{
    (void)go_buffer_append_n(error, slice->ptr, slice->len);
}

/* Appends "NAME: line N, column M: " to error. */
static void error_prefix(go_buffer *error, const go_source *source, size_t line, size_t column)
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
                          go_buffer *error)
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

bool go_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          go_source *source, go_buffer *error)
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
        go_source_free(source);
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

bool go_read_source(const char *path, FILE *stdin_stream, go_source *source, go_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        go_buffer buffer;
        go_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!go_buffer_append_n(&buffer, chunk, got)) {
                go_buffer_free(&buffer);
                error_append(error, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            go_buffer_free(&buffer);
            error_append(error, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = go_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, error);
        go_buffer_free(&buffer);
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

    go_buffer buffer;
    go_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!go_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            go_buffer_free(&buffer);
            error_append(error, "out of memory while reading '");
            error_append(error, path);
            error_append(error, "'.");
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        go_buffer_free(&buffer);
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = go_source_from_bytes(bytes, length, path, source, error);
    go_buffer_free(&buffer);
    return ok;
}

void go_source_free(go_source *source)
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
static size_t column_at(const go_slice *line, size_t offset)
{
    return count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const go_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

typedef struct {
    const char *name;
    int arity;
    go_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"addVertex", 1, GO_ADD_VERTEX},
    {"addEdge", 3, GO_ADD_EDGE},
    {"removeEdge", 2, GO_REMOVE_EDGE},
    {"hasEdge", 2, GO_HAS_EDGE},
    {"neighbors", 1, GO_NEIGHBORS},
    {"degree", 1, GO_DEGREE},
    {"vertices", 0, GO_VERTICES},
    {"edges", 0, GO_EDGES},
    {"empty", 0, GO_EMPTY},
    {"clear", 0, GO_CLEAR},
    {"bfs", 1, GO_BFS},
    {"dfs", 1, GO_DFS},
    {"connected", 2, GO_CONNECTED},
    {"components", 0, GO_COMPONENTS},
    {"distances", 1, GO_DISTANCES},
    {"shortestPath", 2, GO_SHORTEST_PATH},
    {"dump", 0, GO_DUMP},
};

static const command_info *find_command(const go_slice *slice)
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
    go_slice slice;
    size_t start; /* byte offset within the line */
} token;

static size_t scan_tokens(const go_slice *line, size_t start, token *tokens, size_t limit)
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
static bool parse_weight(const go_source *source, size_t line_number, size_t column,
                         const go_slice *token, int64_t *weight, go_buffer *error)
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
    const uint64_t limit = (uint64_t)GO_MAX_WEIGHT;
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

static bool parse_line(const go_source *source, const go_slice *line, size_t line_number,
                       go_op *out, bool *has_op, go_buffer *error)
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
    go_slice command = {line->ptr + command_start, index - command_start};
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

    if (info->kind == GO_ADD_EDGE) {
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

bool go_parse_source(const go_source *source, go_program *program, go_buffer *error)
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
        go_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[index], index + 1, &op, &has_op, error)) {
            program->count = count;
            go_program_free(program);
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

void go_program_free(go_program *program)
{
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. The binary min-heap -------------------------------------------------- */

void go_min_heap_init(go_min_heap *heap)
{
    heap->items = NULL;
    heap->count = 0;
    heap->capacity = 0;
}

void go_min_heap_free(go_min_heap *heap)
{
    free(heap->items);
    heap->items = NULL;
    heap->count = 0;
    heap->capacity = 0;
}

static bool heap_entry_less(go_heap_entry left, go_heap_entry right)
{
    if (left.distance != right.distance) {
        return left.distance < right.distance;
    }
    return left.vertex < right.vertex;
}

bool go_min_heap_push(go_min_heap *heap, int64_t distance, size_t vertex)
{
    if (heap->count == heap->capacity) {
        size_t capacity = heap->capacity == 0 ? 8 : heap->capacity * 2;
        go_heap_entry *grown = realloc(heap->items, capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        heap->items = grown;
        heap->capacity = capacity;
    }
    size_t index = heap->count;
    heap->count++;
    heap->items[index].distance = distance;
    heap->items[index].vertex = vertex;
    while (index > 0) {
        size_t parent = (index - 1) / 2;
        if (!heap_entry_less(heap->items[index], heap->items[parent])) {
            break;
        }
        go_heap_entry swap = heap->items[index];
        heap->items[index] = heap->items[parent];
        heap->items[parent] = swap;
        index = parent;
    }
    return true;
}

bool go_min_heap_pop(go_min_heap *heap, go_heap_entry *out)
{
    if (heap->count == 0) {
        return false;
    }
    *out = heap->items[0];
    go_heap_entry last = heap->items[heap->count - 1];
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
            if (right < heap->count
                && heap_entry_less(heap->items[right], heap->items[left])) {
                best = right;
            }
            if (!heap_entry_less(heap->items[best], heap->items[index])) {
                break;
            }
            go_heap_entry swap = heap->items[index];
            heap->items[index] = heap->items[best];
            heap->items[best] = swap;
            index = best;
        }
    }
    return true;
}

/* 6. The graph ------------------------------------------------------------ */

void go_graph_init(go_graph *graph, bool directed)
{
    memset(graph, 0, sizeof *graph);
    graph->directed = directed;
}

static void graph_clear(go_graph *graph)
{
    for (size_t vertex = 0; vertex < graph->vertex_count; vertex++) {
        go_vertex *current = &graph->vertices[vertex];
        for (size_t edge = 0; edge < current->edge_count; edge++) {
            free(current->edges[edge].name);
        }
        free(current->edges);
        free(current->name);
    }
    graph->vertex_count = 0;
    graph->edge_count = 0;
}

void go_graph_free(go_graph *graph)
{
    graph_clear(graph);
    free(graph->vertices);
    memset(graph, 0, sizeof *graph);
}

static char *copy_bytes(go_slice name, size_t *length_out)
{
    char *copy = malloc(name.len + 1);
    if (copy == NULL) {
        return NULL;
    }
    if (name.len > 0) {
        memcpy(copy, name.ptr, name.len);
    }
    copy[name.len] = '\0';
    *length_out = name.len;
    return copy;
}

static go_slice vertex_name_slice(const go_vertex *vertex)
{
    go_slice slice = {vertex->name, vertex->name_len};
    return slice;
}

static go_slice edge_name_slice(const go_edge *edge)
{
    go_slice slice = {edge->name, edge->name_len};
    return slice;
}

static size_t vertex_lower_bound(const go_graph *graph, go_slice name)
{
    size_t low = 0;
    size_t high = graph->vertex_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        go_slice current = vertex_name_slice(&graph->vertices[middle]);
        if (go_slice_compare(current, name) < 0) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return low;
}

static bool vertex_at_matches(const go_graph *graph, size_t index, go_slice name)
{
    if (index >= graph->vertex_count) {
        return false;
    }
    return go_slice_equal(vertex_name_slice(&graph->vertices[index]), name);
}

static bool find_vertex(const go_graph *graph, go_slice name, size_t *index)
{
    size_t at = vertex_lower_bound(graph, name);
    if (!vertex_at_matches(graph, at, name)) {
        return false;
    }
    *index = at;
    return true;
}

static bool require_vertex(const go_graph *graph, go_slice name, size_t *index,
                           go_buffer *message)
{
    if (!find_vertex(graph, name, index)) {
        message_reset(message);
        error_append(message, "vertex '");
        error_append_slice(message, &name);
        error_append(message, "' not found.");
        return false;
    }
    return true;
}

static size_t edge_lower_bound(const go_vertex *vertex, go_slice neighbor)
{
    size_t low = 0;
    size_t high = vertex->edge_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        go_slice current = edge_name_slice(&vertex->edges[middle]);
        if (go_slice_compare(current, neighbor) < 0) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return low;
}

static bool edge_at_matches(const go_vertex *vertex, size_t index, go_slice neighbor)
{
    if (index >= vertex->edge_count) {
        return false;
    }
    return go_slice_equal(edge_name_slice(&vertex->edges[index]), neighbor);
}

static bool ensure_vertex(go_graph *graph, go_slice name, go_buffer *message)
{
    size_t at = vertex_lower_bound(graph, name);
    if (vertex_at_matches(graph, at, name)) {
        return true;
    }
    if (graph->vertex_count == graph->vertex_capacity) {
        size_t capacity = graph->vertex_capacity == 0 ? 8 : graph->vertex_capacity * 2;
        go_vertex *grown = realloc(graph->vertices, capacity * sizeof *grown);
        if (grown == NULL) {
            message_reset(message);
            error_append(message, "out of memory while adding a vertex.");
            return false;
        }
        graph->vertices = grown;
        graph->vertex_capacity = capacity;
    }
    go_vertex fresh;
    memset(&fresh, 0, sizeof fresh);
    fresh.name = copy_bytes(name, &fresh.name_len);
    if (fresh.name == NULL) {
        message_reset(message);
        error_append(message, "out of memory while adding a vertex.");
        return false;
    }
    if (at < graph->vertex_count) {
        memmove(&graph->vertices[at + 1], &graph->vertices[at],
                (graph->vertex_count - at) * sizeof *graph->vertices);
    }
    graph->vertices[at] = fresh;
    graph->vertex_count++;
    return true;
}

/* Adds or replaces an edge; *created tells whether a new edge was inserted. */
static bool set_edge(go_graph *graph, size_t vertex_index, go_slice neighbor, int64_t weight,
                     bool *created, go_buffer *message)
{
    go_vertex *vertex = &graph->vertices[vertex_index];
    size_t at = edge_lower_bound(vertex, neighbor);
    if (edge_at_matches(vertex, at, neighbor)) {
        vertex->edges[at].weight = weight;
        *created = false;
        return true;
    }
    if (vertex->edge_count == vertex->edge_capacity) {
        size_t capacity = vertex->edge_capacity == 0 ? 4 : vertex->edge_capacity * 2;
        go_edge *grown = realloc(vertex->edges, capacity * sizeof *grown);
        if (grown == NULL) {
            message_reset(message);
            error_append(message, "out of memory while adding an edge.");
            return false;
        }
        vertex->edges = grown;
        vertex->edge_capacity = capacity;
    }
    go_edge fresh;
    memset(&fresh, 0, sizeof fresh);
    fresh.name = copy_bytes(neighbor, &fresh.name_len);
    if (fresh.name == NULL) {
        message_reset(message);
        error_append(message, "out of memory while adding an edge.");
        return false;
    }
    fresh.weight = weight;
    if (at < vertex->edge_count) {
        memmove(&vertex->edges[at + 1], &vertex->edges[at],
                (vertex->edge_count - at) * sizeof *vertex->edges);
    }
    vertex->edges[at] = fresh;
    vertex->edge_count++;
    *created = true;
    return true;
}

bool go_graph_add_vertex(go_graph *graph, go_slice name, go_buffer *message)
{
    message_reset(message);
    size_t index = vertex_lower_bound(graph, name);
    if (vertex_at_matches(graph, index, name)) {
        error_append(message, "vertex '");
        error_append_slice(message, &name);
        error_append(message, "' already exists.");
        return false;
    }
    if (!ensure_vertex(graph, name, message)) {
        return false;
    }
    graph->adds++;
    return true;
}

bool go_graph_add_edge(go_graph *graph, go_slice from, go_slice to, int64_t weight,
                       go_buffer *message)
{
    message_reset(message);
    if (go_slice_equal(from, to)) {
        error_append(message, "self-loop on '");
        error_append_slice(message, &from);
        error_append(message, "' is not allowed.");
        return false;
    }
    if (!ensure_vertex(graph, from, message)) {
        return false;
    }
    if (!ensure_vertex(graph, to, message)) {
        return false;
    }
    /* Look the indices up again: inserting the second endpoint may have
       shifted the first one inside the sorted vertex array. */
    size_t from_index = vertex_lower_bound(graph, from);
    size_t to_index = vertex_lower_bound(graph, to);
    bool created = false;
    if (!set_edge(graph, from_index, to, weight, &created, message)) {
        return false;
    }
    if (!graph->directed) {
        bool ignored = false;
        if (!set_edge(graph, to_index, from, weight, &ignored, message)) {
            return false;
        }
    }
    if (created) {
        graph->edge_count++;
    }
    graph->adds++;
    return true;
}

bool go_graph_remove_edge(go_graph *graph, go_slice from, go_slice to, go_buffer *message)
{
    message_reset(message);
    size_t from_index = 0;
    bool found = false;
    if (find_vertex(graph, from, &from_index)) {
        const go_vertex *vertex = &graph->vertices[from_index];
        size_t at = edge_lower_bound(vertex, to);
        if (edge_at_matches(vertex, at, to)) {
            found = true;
        }
    }
    if (!found) {
        error_append(message, "edge '");
        error_append_slice(message, &from);
        error_append(message, "' -> '");
        error_append_slice(message, &to);
        error_append(message, "' not found.");
        return false;
    }
    go_vertex *vertex = &graph->vertices[from_index];
    size_t at = edge_lower_bound(vertex, to);
    free(vertex->edges[at].name);
    if (at + 1 < vertex->edge_count) {
        memmove(&vertex->edges[at], &vertex->edges[at + 1],
                (vertex->edge_count - at - 1) * sizeof *vertex->edges);
    }
    vertex->edge_count--;
    if (!graph->directed) {
        size_t to_index = 0;
        if (find_vertex(graph, to, &to_index)) {
            go_vertex *back = &graph->vertices[to_index];
            size_t back_at = edge_lower_bound(back, from);
            if (edge_at_matches(back, back_at, from)) {
                free(back->edges[back_at].name);
                if (back_at + 1 < back->edge_count) {
                    memmove(&back->edges[back_at], &back->edges[back_at + 1],
                            (back->edge_count - back_at - 1) * sizeof *back->edges);
                }
                back->edge_count--;
            }
        }
    }
    graph->edge_count--;
    graph->removes++;
    return true;
}

bool go_graph_has_edge(go_graph *graph, go_slice from, go_slice to)
{
    graph->lookups++;
    size_t from_index = 0;
    if (!find_vertex(graph, from, &from_index)) {
        return false;
    }
    const go_vertex *vertex = &graph->vertices[from_index];
    size_t at = edge_lower_bound(vertex, to);
    return edge_at_matches(vertex, at, to);
}

size_t go_graph_query_vertices(go_graph *graph)
{
    graph->lookups++;
    return graph->vertex_count;
}

size_t go_graph_query_edges(go_graph *graph)
{
    graph->lookups++;
    return graph->edge_count;
}

bool go_graph_query_empty(go_graph *graph)
{
    graph->lookups++;
    return graph->vertex_count == 0;
}

static bool append_out_oom(go_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory while formatting the output.");
    return false;
}

bool go_graph_neighbors(go_graph *graph, go_slice name, go_buffer *out, go_buffer *message)
{
    message_reset(message);
    graph->lookups++;
    size_t index = 0;
    if (!require_vertex(graph, name, &index, message)) {
        return false;
    }
    const go_vertex *vertex = &graph->vertices[index];
    bool ok = go_buffer_append_char(out, '[');
    for (size_t edge = 0; ok && edge < vertex->edge_count; edge++) {
        if (edge > 0) {
            ok = go_buffer_append(out, ", ");
        }
        if (ok) {
            ok = go_buffer_append_n(out, vertex->edges[edge].name, vertex->edges[edge].name_len);
        }
        if (ok) {
            ok = go_buffer_append_char(out, '(')
                 && go_buffer_append_i64(out, vertex->edges[edge].weight)
                 && go_buffer_append_char(out, ')');
        }
    }
    if (ok) {
        ok = go_buffer_append_char(out, ']');
    }
    return ok ? true : append_out_oom(message);
}

bool go_graph_degree(go_graph *graph, go_slice name, size_t *result, go_buffer *message)
{
    message_reset(message);
    graph->lookups++;
    size_t index = 0;
    if (!require_vertex(graph, name, &index, message)) {
        return false;
    }
    *result = graph->vertices[index].edge_count;
    return true;
}

static void sort_indices_ascending(size_t *values, size_t count)
{
    for (size_t index = 1; index < count; index++) {
        size_t value = values[index];
        size_t position = index;
        while (position > 0 && values[position - 1] > value) {
            values[position] = values[position - 1];
            position--;
        }
        values[position] = value;
    }
}

bool go_graph_bfs(go_graph *graph, go_slice start, go_buffer *out, go_buffer *message)
{
    message_reset(message);
    graph->traversals++;
    size_t start_index = 0;
    if (!require_vertex(graph, start, &start_index, message)) {
        return false;
    }
    size_t count = graph->vertex_count;
    bool *visited = calloc(count, sizeof *visited);
    size_t *queue = malloc(count * sizeof *queue);
    if (visited == NULL || queue == NULL) {
        free(visited);
        free(queue);
        return append_out_oom(message);
    }
    visited[start_index] = true;
    size_t head = 0;
    size_t tail = 0;
    queue[tail++] = start_index;
    bool ok = go_buffer_append_char(out, '[');
    bool first = true;
    while (ok && head < tail) {
        size_t current = queue[head++];
        const go_vertex *vertex = &graph->vertices[current];
        if (!first) {
            ok = go_buffer_append(out, ", ");
        }
        if (ok) {
            ok = go_buffer_append_n(out, vertex->name, vertex->name_len);
        }
        first = false;
        for (size_t edge = 0; ok && edge < vertex->edge_count; edge++) {
            size_t neighbor = 0;
            go_slice neighbor_name = edge_name_slice(&vertex->edges[edge]);
            find_vertex(graph, neighbor_name, &neighbor);
            if (!visited[neighbor]) {
                visited[neighbor] = true;
                queue[tail++] = neighbor;
            }
        }
    }
    if (ok) {
        ok = go_buffer_append_char(out, ']');
    }
    free(visited);
    free(queue);
    return ok ? true : append_out_oom(message);
}

bool go_graph_dfs(go_graph *graph, go_slice start, go_buffer *out, go_buffer *message)
{
    message_reset(message);
    graph->traversals++;
    size_t start_index = 0;
    if (!require_vertex(graph, start, &start_index, message)) {
        return false;
    }
    size_t count = graph->vertex_count;
    bool *visited = calloc(count, sizeof *visited);
    size_t *stack = malloc(count * sizeof *stack);
    if (visited == NULL || stack == NULL) {
        free(visited);
        free(stack);
        return append_out_oom(message);
    }
    visited[start_index] = true;
    size_t top = 0;
    stack[top++] = start_index;
    bool ok = go_buffer_append_char(out, '[');
    bool first = true;
    while (ok && top > 0) {
        size_t current = stack[--top];
        const go_vertex *vertex = &graph->vertices[current];
        if (!first) {
            ok = go_buffer_append(out, ", ");
        }
        if (ok) {
            ok = go_buffer_append_n(out, vertex->name, vertex->name_len);
        }
        first = false;
        /* Push neighbours in reverse so the smallest name is popped first. */
        for (size_t edge = vertex->edge_count; ok && edge > 0; edge--) {
            size_t neighbor = 0;
            go_slice neighbor_name = edge_name_slice(&vertex->edges[edge - 1]);
            find_vertex(graph, neighbor_name, &neighbor);
            if (!visited[neighbor]) {
                visited[neighbor] = true;
                stack[top++] = neighbor;
            }
        }
    }
    if (ok) {
        ok = go_buffer_append_char(out, ']');
    }
    free(visited);
    free(stack);
    return ok ? true : append_out_oom(message);
}

bool go_graph_connected(go_graph *graph, go_slice from, go_slice to, bool *result,
                        go_buffer *message)
{
    message_reset(message);
    graph->traversals++;
    size_t start = 0;
    if (!require_vertex(graph, from, &start, message)) {
        return false;
    }
    size_t target = 0;
    if (!require_vertex(graph, to, &target, message)) {
        return false;
    }
    if (start == target) {
        *result = true;
        return true;
    }
    size_t count = graph->vertex_count;
    bool *visited = calloc(count, sizeof *visited);
    size_t *stack = malloc(count * sizeof *stack);
    if (visited == NULL || stack == NULL) {
        free(visited);
        free(stack);
        return append_out_oom(message);
    }
    visited[start] = true;
    size_t top = 0;
    stack[top++] = start;
    bool found = false;
    while (top > 0 && !found) {
        size_t current = stack[--top];
        const go_vertex *vertex = &graph->vertices[current];
        for (size_t edge = 0; edge < vertex->edge_count; edge++) {
            size_t neighbor = 0;
            go_slice neighbor_name = edge_name_slice(&vertex->edges[edge]);
            find_vertex(graph, neighbor_name, &neighbor);
            if (neighbor == target) {
                found = true;
                break;
            }
            if (!visited[neighbor]) {
                visited[neighbor] = true;
                stack[top++] = neighbor;
            }
        }
    }
    free(visited);
    free(stack);
    *result = found;
    return true;
}

bool go_graph_components(go_graph *graph, go_buffer *out, go_buffer *message)
{
    message_reset(message);
    graph->traversals++;
    size_t count = graph->vertex_count;
    bool *visited = count == 0 ? NULL : calloc(count, sizeof *visited);
    size_t *queue = count == 0 ? NULL : malloc(count * sizeof *queue);
    size_t *members = count == 0 ? NULL : malloc(count * sizeof *members);
    if (count > 0 && (visited == NULL || queue == NULL || members == NULL)) {
        free(visited);
        free(queue);
        free(members);
        return append_out_oom(message);
    }
    bool ok = go_buffer_append_char(out, '[');
    bool first_component = true;
    for (size_t seed = 0; ok && seed < count; seed++) {
        if (visited[seed]) {
            continue;
        }
        visited[seed] = true;
        size_t head = 0;
        size_t tail = 0;
        size_t member_count = 0;
        queue[tail++] = seed;
        while (head < tail) {
            size_t current = queue[head++];
            members[member_count++] = current;
            const go_vertex *vertex = &graph->vertices[current];
            for (size_t edge = 0; edge < vertex->edge_count; edge++) {
                size_t neighbor = 0;
                go_slice neighbor_name = edge_name_slice(&vertex->edges[edge]);
                find_vertex(graph, neighbor_name, &neighbor);
                if (!visited[neighbor]) {
                    visited[neighbor] = true;
                    queue[tail++] = neighbor;
                }
            }
            if (graph->directed) {
                /* Weak connectivity: also walk incoming arcs backwards. */
                for (size_t other = 0; other < count; other++) {
                    if (visited[other]) {
                        continue;
                    }
                    const go_vertex *candidate = &graph->vertices[other];
                    size_t at = edge_lower_bound(candidate, vertex_name_slice(vertex));
                    if (edge_at_matches(candidate, at, vertex_name_slice(vertex))) {
                        visited[other] = true;
                        queue[tail++] = other;
                    }
                }
            }
        }
        sort_indices_ascending(members, member_count);
        if (!first_component) {
            ok = go_buffer_append(out, ", ");
        }
        first_component = false;
        if (ok) {
            ok = go_buffer_append_char(out, '[');
        }
        for (size_t index = 0; ok && index < member_count; index++) {
            if (index > 0) {
                ok = go_buffer_append(out, ", ");
            }
            const go_vertex *member = &graph->vertices[members[index]];
            if (ok) {
                ok = go_buffer_append_n(out, member->name, member->name_len);
            }
        }
        if (ok) {
            ok = go_buffer_append_char(out, ']');
        }
    }
    if (ok) {
        ok = go_buffer_append_char(out, ']');
    }
    free(visited);
    free(queue);
    free(members);
    return ok ? true : append_out_oom(message);
}

/*
 * Runs Dijkstra from start_index with the hand-written binary min-heap.
 * known, dist and prev must each hold vertex_count entries. Returns false
 * and fills message on overflow or allocation failure.
 */
static bool run_dijkstra(go_graph *graph, size_t start_index, bool *known, int64_t *dist,
                         size_t *prev, go_buffer *message)
{
    size_t count = graph->vertex_count;
    bool *settled = calloc(count, sizeof *settled);
    if (settled == NULL) {
        return append_out_oom(message);
    }
    for (size_t index = 0; index < count; index++) {
        known[index] = false;
        dist[index] = 0;
        prev[index] = (size_t)-1;
    }
    go_min_heap heap;
    go_min_heap_init(&heap);
    known[start_index] = true;
    if (!go_min_heap_push(&heap, 0, start_index)) {
        go_min_heap_free(&heap);
        free(settled);
        return append_out_oom(message);
    }
    graph->heap_pushes++;
    bool ok = true;
    while (ok && heap.count > 0) {
        go_heap_entry entry;
        go_min_heap_pop(&heap, &entry);
        graph->heap_pops++;
        size_t current = entry.vertex;
        if (settled[current]) {
            continue;
        }
        settled[current] = true;
        const go_vertex *vertex = &graph->vertices[current];
        for (size_t edge_index = 0; ok && edge_index < vertex->edge_count; edge_index++) {
            const go_edge *edge = &vertex->edges[edge_index];
            graph->relaxations++;
            if (entry.distance > GO_MAX_WEIGHT - edge->weight) {
                message_reset(message);
                error_append(message, "distance overflow on edge '");
                (void)go_buffer_append_n(message, vertex->name, vertex->name_len);
                error_append(message, "' -> '");
                (void)go_buffer_append_n(message, edge->name, edge->name_len);
                error_append(message, "'.");
                ok = false;
                break;
            }
            int64_t candidate = entry.distance + edge->weight;
            size_t neighbor = 0;
            find_vertex(graph, edge_name_slice(edge), &neighbor);
            if (!known[neighbor] || candidate < dist[neighbor]) {
                known[neighbor] = true;
                dist[neighbor] = candidate;
                prev[neighbor] = current;
                if (!go_min_heap_push(&heap, candidate, neighbor)) {
                    ok = append_out_oom(message);
                    break;
                }
                graph->heap_pushes++;
            }
        }
    }
    go_min_heap_free(&heap);
    free(settled);
    return ok;
}

bool go_graph_distances(go_graph *graph, go_slice start, go_buffer *out, go_buffer *message)
{
    message_reset(message);
    graph->dijkstra_runs++;
    size_t start_index = 0;
    if (!require_vertex(graph, start, &start_index, message)) {
        return false;
    }
    size_t count = graph->vertex_count;
    bool *known = malloc(count * sizeof *known);
    int64_t *dist = malloc(count * sizeof *dist);
    size_t *prev = malloc(count * sizeof *prev);
    if (known == NULL || dist == NULL || prev == NULL) {
        free(known);
        free(dist);
        free(prev);
        return append_out_oom(message);
    }
    bool ok = run_dijkstra(graph, start_index, known, dist, prev, message);
    if (ok) {
        ok = go_buffer_append_char(out, '[');
        for (size_t index = 0; ok && index < count; index++) {
            const go_vertex *vertex = &graph->vertices[index];
            if (index > 0) {
                ok = go_buffer_append(out, ", ");
            }
            if (ok) {
                ok = go_buffer_append_n(out, vertex->name, vertex->name_len)
                     && go_buffer_append_char(out, '=');
            }
            if (ok) {
                ok = known[index] ? go_buffer_append_i64(out, dist[index])
                                  : go_buffer_append(out, "inf");
            }
        }
        if (ok) {
            ok = go_buffer_append_char(out, ']');
        }
        if (!ok) {
            append_out_oom(message);
        }
    }
    free(known);
    free(dist);
    free(prev);
    return ok;
}

bool go_graph_shortest_path(go_graph *graph, go_slice from, go_slice to, go_buffer *out,
                            go_buffer *message)
{
    message_reset(message);
    graph->dijkstra_runs++;
    size_t start_index = 0;
    if (!require_vertex(graph, from, &start_index, message)) {
        return false;
    }
    size_t end_index = 0;
    if (!require_vertex(graph, to, &end_index, message)) {
        return false;
    }
    size_t count = graph->vertex_count;
    bool *known = malloc(count * sizeof *known);
    int64_t *dist = malloc(count * sizeof *dist);
    size_t *prev = malloc(count * sizeof *prev);
    size_t *path = malloc(count * sizeof *path);
    if (known == NULL || dist == NULL || prev == NULL || path == NULL) {
        free(known);
        free(dist);
        free(prev);
        free(path);
        return append_out_oom(message);
    }
    bool ok = run_dijkstra(graph, start_index, known, dist, prev, message);
    if (ok && !known[end_index]) {
        message_reset(message);
        error_append(message, "no path from '");
        (void)go_buffer_append_n(message, from.ptr, from.len);
        error_append(message, "' to '");
        (void)go_buffer_append_n(message, to.ptr, to.len);
        error_append(message, "'.");
        ok = false;
    }
    if (ok) {
        size_t path_count = 0;
        size_t current = end_index;
        path[path_count++] = current;
        while (current != start_index) {
            current = prev[current];
            path[path_count++] = current;
        }
        ok = go_buffer_append_char(out, '[');
        for (size_t index = 0; ok && index < path_count; index++) {
            const go_vertex *vertex = &graph->vertices[path[path_count - 1 - index]];
            if (index > 0) {
                ok = go_buffer_append(out, ", ");
            }
            if (ok) {
                ok = go_buffer_append_n(out, vertex->name, vertex->name_len);
            }
        }
        if (ok) {
            ok = go_buffer_append(out, "] = ")
                 && go_buffer_append_i64(out, dist[end_index]);
        }
        if (!ok) {
            append_out_oom(message);
        }
    }
    free(known);
    free(dist);
    free(prev);
    free(path);
    return ok;
}

bool go_graph_dump_lines(go_graph *graph, go_buffer *out)
{
    for (size_t index = 0; index < graph->vertex_count; index++) {
        const go_vertex *vertex = &graph->vertices[index];
        if (!go_buffer_append_n(out, vertex->name, vertex->name_len)
            || !go_buffer_append(out, ": [")) {
            return false;
        }
        for (size_t edge = 0; edge < vertex->edge_count; edge++) {
            if (edge > 0 && !go_buffer_append(out, ", ")) {
                return false;
            }
            if (!go_buffer_append_n(out, vertex->edges[edge].name, vertex->edges[edge].name_len)
                || !go_buffer_append_char(out, '(')
                || !go_buffer_append_i64(out, vertex->edges[edge].weight)
                || !go_buffer_append_char(out, ')')) {
                return false;
            }
        }
        if (!go_buffer_append(out, "]\n")) {
            return false;
        }
    }
    return true;
}

/* -- vertex name list ----------------------------------------------------- */

void go_name_list_init(go_name_list *list)
{
    go_buffer_init(&list->data);
    list->offsets = NULL;
    list->lengths = NULL;
    list->count = 0;
    list->capacity = 0;
}

void go_name_list_free(go_name_list *list)
{
    go_buffer_free(&list->data);
    free(list->offsets);
    free(list->lengths);
    memset(list, 0, sizeof *list);
}

bool go_graph_collect_names(const go_graph *graph, go_name_list *list)
{
    if (graph->vertex_count > list->capacity) {
        size_t capacity = graph->vertex_count;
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
    list->count = 0;
    list->data.length = 0;
    if (list->data.data != NULL) {
        list->data.data[0] = '\0';
    }
    for (size_t index = 0; index < graph->vertex_count; index++) {
        const go_vertex *vertex = &graph->vertices[index];
        list->offsets[list->count] = list->data.length;
        list->lengths[list->count] = vertex->name_len;
        if (!go_buffer_append_n(&list->data, vertex->name, vertex->name_len)) {
            return false;
        }
        list->count++;
    }
    return true;
}

bool go_append_name_list(go_buffer *out, const go_name_list *list)
{
    if (!go_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < list->count; index++) {
        if (index > 0 && !go_buffer_append(out, ", ")) {
            return false;
        }
        const char *ptr = list->data.data == NULL ? "" : list->data.data + list->offsets[index];
        if (!go_buffer_append_n(out, ptr, list->lengths[index])) {
            return false;
        }
    }
    return go_buffer_append_char(out, ']');
}

/* 7. The engine ----------------------------------------------------------- */

bool go_execute(const go_source *source, const go_program *program, bool directed,
                go_result *result, go_buffer *error)
{
    memset(result, 0, sizeof *result);
    error_reset(error);
    result->directed = directed;
    go_buffer_init(&result->output);
    go_name_list_init(&result->names);

    go_graph graph;
    go_graph_init(&graph, directed);
    go_buffer message;
    go_buffer_init(&message);

    size_t operations = 0;
    size_t peak_vertices = 0;
    size_t peak_edges = 0;
    bool ok = true;

    for (size_t op_index = 0; op_index < program->count && ok; op_index++) {
        const go_op *op = &program->ops[op_index];
        bool failed = false;

        switch (op->kind) {
        case GO_ADD_VERTEX:
            if (!go_graph_add_vertex(&graph, op->args[0], &message)) {
                failed = true;
            }
            break;
        case GO_ADD_EDGE:
            if (!go_graph_add_edge(&graph, op->args[0], op->args[1], op->weight, &message)) {
                failed = true;
            }
            break;
        case GO_REMOVE_EDGE:
            if (!go_graph_remove_edge(&graph, op->args[0], op->args[1], &message)) {
                failed = true;
            }
            break;
        case GO_HAS_EDGE:
            if (!go_buffer_append(&result->output,
                                  go_graph_has_edge(&graph, op->args[0], op->args[1])
                                      ? "true\n" : "false\n")) {
                failed = append_out_oom(&message);
            }
            break;
        case GO_NEIGHBORS:
            if (!go_graph_neighbors(&graph, op->args[0], &result->output, &message)) {
                failed = true;
            } else if (!go_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case GO_DEGREE: {
            size_t degree = 0;
            if (!go_graph_degree(&graph, op->args[0], &degree, &message)) {
                failed = true;
            } else if (!go_buffer_append_size(&result->output, degree)
                       || !go_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        }
        case GO_VERTICES:
            if (!go_buffer_append_size(&result->output, go_graph_query_vertices(&graph))
                || !go_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case GO_EDGES:
            if (!go_buffer_append_size(&result->output, go_graph_query_edges(&graph))
                || !go_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case GO_EMPTY:
            if (!go_buffer_append(&result->output,
                                  go_graph_query_empty(&graph) ? "true\n" : "false\n")) {
                failed = append_out_oom(&message);
            }
            break;
        case GO_CLEAR:
            graph_clear(&graph);
            break;
        case GO_BFS:
            if (!go_graph_bfs(&graph, op->args[0], &result->output, &message)) {
                failed = true;
            } else if (!go_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case GO_DFS:
            if (!go_graph_dfs(&graph, op->args[0], &result->output, &message)) {
                failed = true;
            } else if (!go_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case GO_CONNECTED: {
            bool connected = false;
            if (!go_graph_connected(&graph, op->args[0], op->args[1], &connected, &message)) {
                failed = true;
            } else if (!go_buffer_append(&result->output, connected ? "true\n" : "false\n")) {
                failed = append_out_oom(&message);
            }
            break;
        }
        case GO_COMPONENTS:
            if (!go_graph_components(&graph, &result->output, &message)) {
                failed = true;
            } else if (!go_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case GO_DISTANCES:
            if (!go_graph_distances(&graph, op->args[0], &result->output, &message)) {
                failed = true;
            } else if (!go_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case GO_SHORTEST_PATH:
            if (!go_graph_shortest_path(&graph, op->args[0], op->args[1], &result->output,
                                        &message)) {
                failed = true;
            } else if (!go_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case GO_DUMP:
            if (!go_graph_dump_lines(&graph, &result->output)) {
                failed = append_out_oom(&message);
            }
            break;
        }

        if (failed) {
            error_prefix(error, source, op->line, op->column);
            if (message.data != NULL) {
                (void)go_buffer_append_n(error, message.data, message.length);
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
        go_graph_free(&graph);
        go_buffer_free(&message);
        go_buffer_free(&result->output);
        go_name_list_free(&result->names);
        memset(&result->output, 0, sizeof result->output);
        return false;
    }

    if (!go_graph_collect_names(&graph, &result->names)) {
        error_append(error, "out of memory while collecting vertex names.");
        go_graph_free(&graph);
        go_buffer_free(&message);
        go_buffer_free(&result->output);
        go_name_list_free(&result->names);
        return false;
    }

    result->vertices = graph.vertex_count;
    result->peak_vertices = peak_vertices;
    result->edges = graph.edge_count;
    result->peak_edges = peak_edges;
    result->operations = operations;
    result->adds = graph.adds;
    result->removes = graph.removes;
    result->lookups = graph.lookups;
    result->traversals = graph.traversals;
    result->dijkstra_runs = graph.dijkstra_runs;
    result->relaxations = graph.relaxations;
    result->heap_pushes = graph.heap_pushes;
    result->heap_pops = graph.heap_pops;

    go_graph_free(&graph);
    go_buffer_free(&message);
    return true;
}

void go_result_free(go_result *result)
{
    go_buffer_free(&result->output);
    go_name_list_free(&result->names);
    memset(result, 0, sizeof *result);
}

/* 8. Renderers ------------------------------------------------------------ */

bool go_json_quote(go_buffer *out, const char *text, size_t length)
{
    if (!go_buffer_append_char(out, '"')) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        unsigned char c = (unsigned char)text[index];
        bool ok;
        switch (c) {
        case '"':
            ok = go_buffer_append(out, "\\\"");
            break;
        case '\\':
            ok = go_buffer_append(out, "\\\\");
            break;
        case '\n':
            ok = go_buffer_append(out, "\\n");
            break;
        case '\r':
            ok = go_buffer_append(out, "\\r");
            break;
        case '\t':
            ok = go_buffer_append(out, "\\t");
            break;
        case '\b':
            ok = go_buffer_append(out, "\\b");
            break;
        case '\f':
            ok = go_buffer_append(out, "\\f");
            break;
        default:
            if (c < 0x20) {
                char escaped[8];
                snprintf(escaped, sizeof escaped, "\\u%04x", (int)c);
                ok = go_buffer_append(out, escaped);
            } else {
                ok = go_buffer_append_char(out, (char)c);
            }
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return go_buffer_append_char(out, '"');
}

static bool stats_row_n(go_buffer *out, const char *key, const char *value, size_t value_len)
{
    if (!go_buffer_append(out, key)) {
        return false;
    }
    size_t width = count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 20; pad++) {
        if (!go_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return go_buffer_append(out, "  ") && go_buffer_append_n(out, value, value_len)
           && go_buffer_append_char(out, '\n');
}

static bool stats_row(go_buffer *out, const char *key, const char *value)
{
    return stats_row_n(out, key, value, strlen(value));
}

static bool stats_row_size(go_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

bool go_render_stats(const go_result *result, go_buffer *out)
{
    if (!stats_row(out, "variant", result->directed ? "directed" : "undirected")
        || !stats_row_size(out, "vertices", result->vertices)
        || !stats_row_size(out, "peakVertices", result->peak_vertices)
        || !stats_row_size(out, "edges", result->edges)
        || !stats_row_size(out, "peakEdges", result->peak_edges)
        || !stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "adds", result->adds)
        || !stats_row_size(out, "removes", result->removes)
        || !stats_row_size(out, "lookups", result->lookups)
        || !stats_row_size(out, "traversals", result->traversals)
        || !stats_row_size(out, "dijkstraRuns", result->dijkstra_runs)
        || !stats_row_size(out, "relaxations", result->relaxations)
        || !stats_row_size(out, "heapPushes", result->heap_pushes)
        || !stats_row_size(out, "heapPops", result->heap_pops)) {
        return false;
    }
    go_buffer names;
    go_buffer_init(&names);
    bool ok = go_append_name_list(&names, &result->names)
              && stats_row_n(out, "vertexNames", names.data == NULL ? "" : names.data,
                             names.length);
    go_buffer_free(&names);
    return ok;
}

static bool render_names_json(go_buffer *out, const go_name_list *list)
{
    if (!go_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < list->count; index++) {
        if (index > 0 && !go_buffer_append(out, ", ")) {
            return false;
        }
        const char *ptr = list->data.data == NULL ? "" : list->data.data + list->offsets[index];
        if (!go_json_quote(out, ptr, list->lengths[index])) {
            return false;
        }
    }
    return go_buffer_append_char(out, ']');
}

bool go_render_json(const go_result *result, go_buffer *out)
{
    if (!go_buffer_append(out, "{\n  \"variant\": \"")
        || !go_buffer_append(out, result->directed ? "directed" : "undirected")
        || !go_buffer_append(out, "\",\n  \"vertices\": ")
        || !go_buffer_append_size(out, result->vertices)
        || !go_buffer_append(out, ",\n  \"peakVertices\": ")
        || !go_buffer_append_size(out, result->peak_vertices)
        || !go_buffer_append(out, ",\n  \"edges\": ")
        || !go_buffer_append_size(out, result->edges)
        || !go_buffer_append(out, ",\n  \"peakEdges\": ")
        || !go_buffer_append_size(out, result->peak_edges)
        || !go_buffer_append(out, ",\n  \"operations\": ")
        || !go_buffer_append_size(out, result->operations)
        || !go_buffer_append(out, ",\n  \"adds\": ")
        || !go_buffer_append_size(out, result->adds)
        || !go_buffer_append(out, ",\n  \"removes\": ")
        || !go_buffer_append_size(out, result->removes)
        || !go_buffer_append(out, ",\n  \"lookups\": ")
        || !go_buffer_append_size(out, result->lookups)
        || !go_buffer_append(out, ",\n  \"traversals\": ")
        || !go_buffer_append_size(out, result->traversals)
        || !go_buffer_append(out, ",\n  \"dijkstraRuns\": ")
        || !go_buffer_append_size(out, result->dijkstra_runs)
        || !go_buffer_append(out, ",\n  \"relaxations\": ")
        || !go_buffer_append_size(out, result->relaxations)
        || !go_buffer_append(out, ",\n  \"heapPushes\": ")
        || !go_buffer_append_size(out, result->heap_pushes)
        || !go_buffer_append(out, ",\n  \"heapPops\": ")
        || !go_buffer_append_size(out, result->heap_pops)
        || !go_buffer_append(out, ",\n  \"vertexNames\": ")
        || !render_names_json(out, &result->names) || !go_buffer_append(out, "\n}\n")) {
        return false;
    }
    return true;
}
