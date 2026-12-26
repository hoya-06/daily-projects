/*
 * Day 14 — disjoint set union (union-find) and Kruskal minimum spanning tree
 * (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer, UTF-8 helpers and slice comparison
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns and weight validation
 *   5. disjoint set union over parent/size arrays, the hand-written stable
 *      merge sort for edge records and Kruskal's algorithm on a fresh DSU
 *   6. the engine: running a program and collecting outputs and statistics
 *   7. stats and JSON renderers
 */
#include "dsuops.h"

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
    {"add", 1, DU_ADD},
    {"union", 2, DU_UNION},
    {"find", 1, DU_FIND},
    {"same", 2, DU_SAME},
    {"size", 1, DU_SIZE},
    {"components", 0, DU_COMPONENTS},
    {"edge", 3, DU_EDGE},
    {"mst", 0, DU_MST},
    {"dump", 0, DU_DUMP},
    {"clear", 0, DU_CLEAR},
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

    if (info->kind == DU_EDGE) {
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


/* 5. Disjoint set union, hand-written merge sort and Kruskal ------------- */

static bool append_out_oom(du_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory while formatting the output.");
    return false;
}



void du_set_init(du_set *set)
{
    memset(set, 0, sizeof *set);
}

void du_set_free(du_set *set)
{
    free(set->names);
    free(set->parent);
    free(set->sizes);
    free(set->edges);
    memset(set, 0, sizeof *set);
}

void du_set_clear(du_set *set)
{
    set->vertex_count = 0;
    set->edge_count = 0;
    set->component_count = 0;
    set->has_mst_weight = false;
    set->last_mst_weight = 0;
}

static bool set_oom(du_buffer *message)
{
    message_reset(message);
    error_append(message, "out of memory while growing the disjoint set union.");
    return false;
}

static bool set_grow_vertices(du_set *set, du_buffer *message)
{
    if (set->vertex_count < set->vertex_capacity) {
        return true;
    }
    size_t capacity = set->vertex_capacity == 0 ? 8 : set->vertex_capacity * 2;
    du_slice *names = realloc(set->names, capacity * sizeof *names);
    if (names == NULL) {
        return set_oom(message);
    }
    set->names = names;
    size_t *parent = realloc(set->parent, capacity * sizeof *parent);
    if (parent == NULL) {
        return set_oom(message);
    }
    set->parent = parent;
    size_t *sizes = realloc(set->sizes, capacity * sizeof *sizes);
    if (sizes == NULL) {
        return set_oom(message);
    }
    set->sizes = sizes;
    set->vertex_capacity = capacity;
    return true;
}

static bool set_grow_edges(du_set *set, du_buffer *message)
{
    if (set->edge_count < set->edge_capacity) {
        return true;
    }
    size_t capacity = set->edge_capacity == 0 ? 8 : set->edge_capacity * 2;
    du_edge *edges = realloc(set->edges, capacity * sizeof *edges);
    if (edges == NULL) {
        return set_oom(message);
    }
    set->edges = edges;
    set->edge_capacity = capacity;
    return true;
}

/* Linear scan over the vertex names; writes the index when found. */
static bool set_lookup(const du_set *set, du_slice name, size_t *index)
{
    for (size_t at = 0; at < set->vertex_count; at++) {
        if (du_slice_equal(set->names[at], name)) {
            *index = at;
            return true;
        }
    }
    return false;
}

static bool set_require(const du_set *set, du_slice name, size_t *index, du_buffer *message)
{
    if (set_lookup(set, name, index)) {
        return true;
    }
    message_reset(message);
    error_append(message, "vertex '");
    error_append_slice(message, &name);
    error_append(message, "' does not exist.");
    return false;
}

bool du_set_add(du_set *set, du_slice name, du_buffer *message)
{
    message_reset(message);
    size_t existing = 0;
    if (set_lookup(set, name, &existing)) {
        error_append(message, "vertex '");
        error_append_slice(message, &name);
        error_append(message, "' already exists.");
        return false;
    }
    if (!set_grow_vertices(set, message)) {
        return false;
    }
    size_t index = set->vertex_count++;
    set->names[index] = name;
    set->parent[index] = index;
    set->sizes[index] = 1;
    set->adds++;
    set->component_count++;
    return true;
}

/* Iterative find with full path compression; counted. Returns the root index. */
static size_t set_find(du_set *set, size_t vertex)
{
    set->finds++;
    size_t root = vertex;
    size_t steps = 0;
    while (set->parent[root] != root) {
        root = set->parent[root];
        steps++;
    }
    set->find_steps += steps;
    size_t node = vertex;
    while (set->parent[node] != root) {
        size_t following = set->parent[node];
        set->parent[node] = root;
        set->path_compressions++;
        node = following;
    }
    return root;
}

/* Joins two roots by size (smaller index wins a tie); returns the new root. */
static size_t set_union_roots(du_set *set, size_t left, size_t right)
{
    size_t keep;
    size_t lose;
    if (set->sizes[left] < set->sizes[right]
        || (set->sizes[left] == set->sizes[right] && right < left)) {
        keep = right;
        lose = left;
    } else {
        keep = left;
        lose = right;
    }
    set->parent[lose] = keep;
    set->sizes[keep] += set->sizes[lose];
    return keep;
}

bool du_set_union(du_set *set, du_slice first, du_slice second, du_buffer *message)
{
    message_reset(message);
    size_t left = 0;
    size_t right = 0;
    if (!set_require(set, first, &left, message)) {
        return false;
    }
    if (!set_require(set, second, &right, message)) {
        return false;
    }
    size_t left_root = set_find(set, left);
    size_t right_root = set_find(set, right);
    if (left_root == right_root) {
        set->noops++;
        return true;
    }
    set_union_roots(set, left_root, right_root);
    set->unions++;
    set->component_count--;
    return true;
}

bool du_set_find(du_set *set, du_slice name, du_buffer *out, du_buffer *message)
{
    message_reset(message);
    size_t index = 0;
    if (!set_require(set, name, &index, message)) {
        return false;
    }
    size_t root = set_find(set, index);
    du_slice root_name = set->names[root];
    if (!du_buffer_append_n(out, root_name.ptr, root_name.len)) {
        return append_out_oom(message);
    }
    return true;
}

bool du_set_same(du_set *set, du_slice first, du_slice second, bool *result,
                 du_buffer *message)
{
    message_reset(message);
    size_t left = 0;
    size_t right = 0;
    if (!set_require(set, first, &left, message)) {
        return false;
    }
    if (!set_require(set, second, &right, message)) {
        return false;
    }
    *result = set_find(set, left) == set_find(set, right);
    return true;
}

bool du_set_size_of(du_set *set, du_slice name, size_t *result, du_buffer *message)
{
    message_reset(message);
    size_t index = 0;
    if (!set_require(set, name, &index, message)) {
        return false;
    }
    size_t root = set_find(set, index);
    *result = set->sizes[root];
    return true;
}

bool du_set_components(du_set *set, du_buffer *out, du_buffer *message)
{
    message_reset(message);
    size_t count = set->vertex_count;
    if (count == 0) {
        if (!du_buffer_append(out, "[]")) {
            return append_out_oom(message);
        }
        return true;
    }

    size_t *roots = malloc(count * sizeof *roots);
    size_t *group_of = malloc(count * sizeof *group_of);
    size_t *group_counts = malloc(count * sizeof *group_counts);
    size_t *group_starts = malloc(count * sizeof *group_starts);
    size_t *group_order = malloc(count * sizeof *group_order);
    du_slice *members = malloc(count * sizeof *members);
    if (roots == NULL || group_of == NULL || group_counts == NULL
        || group_starts == NULL || group_order == NULL || members == NULL) {
        free(roots);
        free(group_of);
        free(group_counts);
        free(group_starts);
        free(group_order);
        free(members);
        return append_out_oom(message);
    }

    /* One counted find per vertex, in vertex-index order. */
    size_t group_count = 0;
    for (size_t vertex = 0; vertex < count; vertex++) {
        size_t root = set_find(set, vertex);
        size_t group = group_count;
        for (size_t at = 0; at < group_count; at++) {
            if (roots[at] == root) {
                group = at;
                break;
            }
        }
        if (group == group_count) {
            roots[group] = root;
            group_counts[group] = 0;
            group_count++;
        }
        group_of[vertex] = group;
        group_counts[group]++;
    }

    size_t offset = 0;
    for (size_t group = 0; group < group_count; group++) {
        group_starts[group] = offset;
        offset += group_counts[group];
    }
    for (size_t group = 0; group < group_count; group++) {
        roots[group] = group_starts[group]; /* reuse as a write cursor */
    }
    for (size_t vertex = 0; vertex < count; vertex++) {
        size_t group = group_of[vertex];
        members[roots[group]++] = set->names[vertex];
    }

    /* Insertion sort the members of each group in code-point order. */
    for (size_t group = 0; group < group_count; group++) {
        size_t start = group_starts[group];
        size_t length = group_counts[group];
        for (size_t index = 1; index < length; index++) {
            du_slice value = members[start + index];
            size_t position = index;
            while (position > 0
                   && du_slice_compare(members[start + position - 1], value) > 0) {
                members[start + position] = members[start + position - 1];
                position--;
            }
            members[start + position] = value;
        }
        group_order[group] = group;
    }
    /* Insertion sort the groups by their smallest member. */
    for (size_t index = 1; index < group_count; index++) {
        size_t value = group_order[index];
        size_t position = index;
        while (position > 0
               && du_slice_compare(members[group_starts[group_order[position - 1]]],
                                   members[group_starts[value]]) > 0) {
            group_order[position] = group_order[position - 1];
            position--;
        }
        group_order[position] = value;
    }

    bool ok = du_buffer_append_char(out, '[');
    for (size_t order = 0; ok && order < group_count; order++) {
        size_t group = group_order[order];
        if (order > 0) {
            ok = du_buffer_append(out, ", ");
        }
        if (ok) {
            ok = du_buffer_append_char(out, '[');
        }
        for (size_t at = 0; ok && at < group_counts[group]; at++) {
            if (at > 0) {
                ok = du_buffer_append(out, ", ");
            }
            if (ok) {
                du_slice member = members[group_starts[group] + at];
                ok = du_buffer_append_n(out, member.ptr, member.len);
            }
        }
        if (ok) {
            ok = du_buffer_append_char(out, ']');
        }
    }
    if (ok) {
        ok = du_buffer_append_char(out, ']');
    }

    free(roots);
    free(group_of);
    free(group_counts);
    free(group_starts);
    free(group_order);
    free(members);
    return ok ? true : append_out_oom(message);
}

bool du_set_add_edge(du_set *set, du_slice first, du_slice second, int64_t weight,
                     du_buffer *message)
{
    message_reset(message);
    size_t left = 0;
    size_t right = 0;
    if (!set_require(set, first, &left, message)) {
        return false;
    }
    if (!set_require(set, second, &right, message)) {
        return false;
    }
    if (left == right) {
        error_append(message, "self-loop on '");
        error_append_slice(message, &first);
        error_append(message, "' is not allowed.");
        return false;
    }
    if (du_slice_compare(set->names[right], set->names[left]) < 0) {
        size_t swap = left;
        left = right;
        right = swap;
    }
    if (!set_grow_edges(set, message)) {
        return false;
    }
    set->edges[set->edge_count].u = left;
    set->edges[set->edge_count].v = right;
    set->edges[set->edge_count].weight = weight;
    set->edge_count++;
    return true;
}

/* Whether `left` has a smaller Kruskal key than `right`. */
static bool edge_before(const du_set *set, du_edge left, du_edge right)
{
    if (left.weight != right.weight) {
        return left.weight < right.weight;
    }
    int by_first = du_slice_compare(set->names[left.u], set->names[right.u]);
    if (by_first != 0) {
        return by_first < 0;
    }
    return du_slice_compare(set->names[left.v], set->names[right.v]) < 0;
}

/*
 * Stable bottom-up iterative merge sort of edge records. One `comparison` is
 * counted for every edge-key comparison performed while merging; the test
 * that ends a merge when one run is exhausted is not a key comparison. The
 * right run is taken only when it is strictly smaller, so equal keys keep
 * their insertion order. Returns whichever buffer holds the sorted result.
 */
static du_edge *merge_sort_edges(du_set *set, du_edge *buffer_a, du_edge *buffer_b,
                                 size_t count)
{
    du_edge *source = buffer_a;
    du_edge *target = buffer_b;
    size_t width = 1;
    while (width < count) {
        for (size_t start = 0; start < count; start += 2 * width) {
            size_t middle = start + width < count ? start + width : count;
            size_t high = start + 2 * width < count ? start + 2 * width : count;
            if (middle >= high) {
                for (size_t index = start; index < high; index++) {
                    target[index] = source[index];
                }
                continue;
            }
            size_t left = start;
            size_t right = middle;
            size_t out_index = start;
            while (left < middle && right < high) {
                set->comparisons++;
                if (edge_before(set, source[right], source[left])) {
                    target[out_index++] = source[right++];
                } else {
                    target[out_index++] = source[left++];
                }
            }
            while (left < middle) {
                target[out_index++] = source[left++];
            }
            while (right < high) {
                target[out_index++] = source[right++];
            }
        }
        du_edge *swap = source;
        source = target;
        target = swap;
        width *= 2;
    }
    return source;
}

/* Iterative find with path compression over a fresh parent array (uncounted). */
static size_t fresh_find(size_t *fresh_parent, size_t vertex)
{
    size_t root = vertex;
    while (fresh_parent[root] != root) {
        root = fresh_parent[root];
    }
    size_t node = vertex;
    while (fresh_parent[node] != root) {
        size_t following = fresh_parent[node];
        fresh_parent[node] = root;
        node = following;
    }
    return root;
}

bool du_set_mst(du_set *set, du_buffer *out, du_buffer *message)
{
    message_reset(message);
    set->mst_runs++;
    set->sorts++;

    size_t count = set->vertex_count;
    size_t edge_count = set->edge_count;

    du_edge *buffer_a = NULL;
    du_edge *buffer_b = NULL;
    du_edge *sorted = NULL;
    size_t *fresh_parent = NULL;
    size_t *fresh_size = NULL;
    if (edge_count > 0) {
        buffer_a = malloc(edge_count * sizeof *buffer_a);
        buffer_b = malloc(edge_count * sizeof *buffer_b);
        if (buffer_a == NULL || buffer_b == NULL) {
            free(buffer_a);
            free(buffer_b);
            return append_out_oom(message);
        }
        memcpy(buffer_a, set->edges, edge_count * sizeof *buffer_a);
        sorted = merge_sort_edges(set, buffer_a, buffer_b, edge_count);
    }
    if (count > 0) {
        fresh_parent = malloc(count * sizeof *fresh_parent);
        fresh_size = malloc(count * sizeof *fresh_size);
        if (fresh_parent == NULL || fresh_size == NULL) {
            free(buffer_a);
            free(buffer_b);
            free(fresh_parent);
            free(fresh_size);
            return append_out_oom(message);
        }
        for (size_t index = 0; index < count; index++) {
            fresh_parent[index] = index;
            fresh_size[index] = 1;
        }
    }

    int64_t total = 0;
    size_t accepted_count = 0;
    bool overflow = false;
    du_buffer line;
    du_buffer_init(&line);
    bool ok = du_buffer_append_char(&line, '[');
    for (size_t index = 0; ok && index < edge_count; index++) {
        du_edge edge = sorted[index];
        set->edges_examined++;
        size_t left_root = fresh_find(fresh_parent, edge.u);
        size_t right_root = fresh_find(fresh_parent, edge.v);
        if (left_root == right_root) {
            continue;
        }
        if (total > DU_MAX_WEIGHT - edge.weight) {
            error_append(message, "total weight overflow on edge '");
            error_append_slice(message, &set->names[edge.u]);
            error_append(message, "-");
            error_append_slice(message, &set->names[edge.v]);
            error_append(message, "'.");
            overflow = true;
            ok = false;
            break;
        }
        size_t keep;
        size_t lose;
        if (fresh_size[left_root] < fresh_size[right_root]
            || (fresh_size[left_root] == fresh_size[right_root] && right_root < left_root)) {
            keep = right_root;
            lose = left_root;
        } else {
            keep = left_root;
            lose = right_root;
        }
        fresh_parent[lose] = keep;
        fresh_size[keep] += fresh_size[lose];
        accepted_count++;
        set->edges_accepted++;
        total += edge.weight;
        if (accepted_count > 1) {
            ok = du_buffer_append(&line, ", ");
        }
        if (ok) {
            ok = du_buffer_append_n(&line, set->names[edge.u].ptr, set->names[edge.u].len);
        }
        if (ok) {
            ok = du_buffer_append_char(&line, '-');
        }
        if (ok) {
            ok = du_buffer_append_n(&line, set->names[edge.v].ptr, set->names[edge.v].len);
        }
        if (ok) {
            ok = du_buffer_append_char(&line, '(');
        }
        if (ok) {
            ok = du_buffer_append_i64(&line, edge.weight);
        }
        if (ok) {
            ok = du_buffer_append_char(&line, ')');
        }
    }

    if (!overflow && ok) {
        set->has_mst_weight = true;
        set->last_mst_weight = total;
        ok = du_buffer_append(&line, "] = ") && du_buffer_append_i64(&line, total);
        if (ok && count >= 2 && accepted_count < count - 1) {
            ok = du_buffer_append(&line, " (disconnected: ")
                 && du_buffer_append_size(&line, count - accepted_count)
                 && du_buffer_append(&line, " components)");
        }
        if (ok) {
            ok = du_buffer_append_char(&line, '\n');
        }
    }

    if (ok) {
        ok = du_buffer_append_n(out, line.data == NULL ? "" : line.data, line.length);
    }
    du_buffer_free(&line);
    free(buffer_a);
    free(buffer_b);
    free(fresh_parent);
    free(fresh_size);
    if (overflow) {
        return false;
    }
    return ok ? true : append_out_oom(message);
}

bool du_set_dump_lines(du_set *set, du_buffer *out)
{
    for (size_t vertex = 0; vertex < set->vertex_count; vertex++) {
        size_t root = vertex;
        while (set->parent[root] != root) {
            root = set->parent[root];
        }
        du_slice name = set->names[vertex];
        du_slice parent_name = set->names[set->parent[vertex]];
        du_slice root_name = set->names[root];
        if (!du_buffer_append_n(out, name.ptr, name.len)
            || !du_buffer_append(out, ": parent=")
            || !du_buffer_append_n(out, parent_name.ptr, parent_name.len)
            || !du_buffer_append(out, ", size=")
            || !du_buffer_append_size(out, set->sizes[root])
            || !du_buffer_append(out, ", root=")
            || !du_buffer_append_n(out, root_name.ptr, root_name.len)
            || !du_buffer_append_char(out, '\n')) {
            return false;
        }
    }
    return true;
}

/* 6. The engine ----------------------------------------------------------- */

bool du_execute(const du_source *source, const du_program *program,
                du_result *result, du_buffer *error)
{
    memset(result, 0, sizeof *result);
    error_reset(error);
    du_buffer_init(&result->output);

    du_set set;
    du_set_init(&set);
    du_buffer message;
    du_buffer_init(&message);

    size_t operations = 0;
    size_t peak_vertices = 0;
    bool ok = true;

    for (size_t op_index = 0; op_index < program->count && ok; op_index++) {
        const du_op *op = &program->ops[op_index];
        bool failed = false;

        switch (op->kind) {
        case DU_ADD:
            if (!du_set_add(&set, op->args[0], &message)) {
                failed = true;
            }
            break;
        case DU_UNION:
            if (!du_set_union(&set, op->args[0], op->args[1], &message)) {
                failed = true;
            }
            break;
        case DU_FIND:
            if (!du_set_find(&set, op->args[0], &result->output, &message)) {
                failed = true;
            } else if (!du_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case DU_SAME: {
            bool same = false;
            if (!du_set_same(&set, op->args[0], op->args[1], &same, &message)) {
                failed = true;
            } else if (!du_buffer_append(&result->output, same ? "true\n" : "false\n")) {
                failed = append_out_oom(&message);
            }
            break;
        }
        case DU_SIZE: {
            size_t size = 0;
            if (!du_set_size_of(&set, op->args[0], &size, &message)) {
                failed = true;
            } else if (!du_buffer_append_size(&result->output, size)
                       || !du_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        }
        case DU_COMPONENTS:
            if (!du_set_components(&set, &result->output, &message)) {
                failed = true;
            } else if (!du_buffer_append_char(&result->output, '\n')) {
                failed = append_out_oom(&message);
            }
            break;
        case DU_EDGE:
            if (!du_set_add_edge(&set, op->args[0], op->args[1], op->weight, &message)) {
                failed = true;
            }
            break;
        case DU_MST:
            if (!du_set_mst(&set, &result->output, &message)) {
                failed = true;
            }
            break;
        case DU_DUMP:
            if (!du_set_dump_lines(&set, &result->output)) {
                failed = append_out_oom(&message);
            }
            break;
        case DU_CLEAR:
            du_set_clear(&set);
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
        if (set.vertex_count > peak_vertices) {
            peak_vertices = set.vertex_count;
        }
    }

    if (!ok) {
        du_set_free(&set);
        du_buffer_free(&message);
        du_buffer_free(&result->output);
        memset(&result->output, 0, sizeof result->output);
        return false;
    }

    result->vertices = set.vertex_count;
    result->peak_vertices = peak_vertices;
    result->edges = set.edge_count;
    result->component_count = set.component_count;
    result->operations = operations;
    result->adds = set.adds;
    result->unions = set.unions;
    result->noops = set.noops;
    result->finds = set.finds;
    result->find_steps = set.find_steps;
    result->path_compressions = set.path_compressions;
    result->mst_runs = set.mst_runs;
    result->sorts = set.sorts;
    result->comparisons = set.comparisons;
    result->edges_examined = set.edges_examined;
    result->edges_accepted = set.edges_accepted;
    result->has_mst_weight = set.has_mst_weight;
    result->last_mst_weight = set.last_mst_weight;

    du_set_free(&set);
    du_buffer_free(&message);
    return true;
}

void du_result_free(du_result *result)
{
    du_buffer_free(&result->output);
    memset(result, 0, sizeof *result);
}

/* 7. Renderers ------------------------------------------------------------ */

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

bool du_render_stats(const du_result *result, du_buffer *out)
{
    if (!stats_row_size(out, "vertices", result->vertices)
        || !stats_row_size(out, "peakVertices", result->peak_vertices)
        || !stats_row_size(out, "edges", result->edges)
        || !stats_row_size(out, "componentCount", result->component_count)
        || !stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "adds", result->adds)
        || !stats_row_size(out, "unions", result->unions)
        || !stats_row_size(out, "noops", result->noops)
        || !stats_row_size(out, "finds", result->finds)
        || !stats_row_size(out, "findSteps", result->find_steps)
        || !stats_row_size(out, "pathCompressions", result->path_compressions)
        || !stats_row_size(out, "mstRuns", result->mst_runs)
        || !stats_row_size(out, "sorts", result->sorts)
        || !stats_row_size(out, "comparisons", result->comparisons)
        || !stats_row_size(out, "edgesExamined", result->edges_examined)
        || !stats_row_size(out, "edgesAccepted", result->edges_accepted)) {
        return false;
    }
    if (result->has_mst_weight) {
        return stats_row_i64(out, "lastMstWeight", result->last_mst_weight);
    }
    return stats_row(out, "lastMstWeight", "-");
}

bool du_render_json(const du_result *result, du_buffer *out)
{
    if (!du_buffer_append(out, "{\n  \"vertices\": ")
        || !du_buffer_append_size(out, result->vertices)
        || !du_buffer_append(out, ",\n  \"peakVertices\": ")
        || !du_buffer_append_size(out, result->peak_vertices)
        || !du_buffer_append(out, ",\n  \"edges\": ")
        || !du_buffer_append_size(out, result->edges)
        || !du_buffer_append(out, ",\n  \"componentCount\": ")
        || !du_buffer_append_size(out, result->component_count)
        || !du_buffer_append(out, ",\n  \"operations\": ")
        || !du_buffer_append_size(out, result->operations)
        || !du_buffer_append(out, ",\n  \"adds\": ")
        || !du_buffer_append_size(out, result->adds)
        || !du_buffer_append(out, ",\n  \"unions\": ")
        || !du_buffer_append_size(out, result->unions)
        || !du_buffer_append(out, ",\n  \"noops\": ")
        || !du_buffer_append_size(out, result->noops)
        || !du_buffer_append(out, ",\n  \"finds\": ")
        || !du_buffer_append_size(out, result->finds)
        || !du_buffer_append(out, ",\n  \"findSteps\": ")
        || !du_buffer_append_size(out, result->find_steps)
        || !du_buffer_append(out, ",\n  \"pathCompressions\": ")
        || !du_buffer_append_size(out, result->path_compressions)
        || !du_buffer_append(out, ",\n  \"mstRuns\": ")
        || !du_buffer_append_size(out, result->mst_runs)
        || !du_buffer_append(out, ",\n  \"sorts\": ")
        || !du_buffer_append_size(out, result->sorts)
        || !du_buffer_append(out, ",\n  \"comparisons\": ")
        || !du_buffer_append_size(out, result->comparisons)
        || !du_buffer_append(out, ",\n  \"edgesExamined\": ")
        || !du_buffer_append_size(out, result->edges_examined)
        || !du_buffer_append(out, ",\n  \"edgesAccepted\": ")
        || !du_buffer_append_size(out, result->edges_accepted)
        || !du_buffer_append(out, ",\n  \"lastMstWeight\": ")) {
        return false;
    }
    if (result->has_mst_weight) {
        if (!du_buffer_append_i64(out, result->last_mst_weight)) {
            return false;
        }
    } else if (!du_buffer_append(out, "null")) {
        return false;
    }
    return du_buffer_append(out, "\n}\n");
}
