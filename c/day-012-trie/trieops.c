/*
 * Day 12 — character trie (prefix tree) over Unicode code points (C11),
 * implementation.
 *
 * Sections:
 *   1. growable byte buffer and UTF-8 helpers
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns
 *   5. the trie: sorted child-edge arrays, counters, bottom-up pruning
 *   6. word collection, dump and height
 *   7. the engine: running a program and collecting outputs and statistics
 *   8. stats and JSON renderers
 */
#include "trieops.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer and UTF-8 helpers -------------------------------- */

void to_buffer_init(to_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void to_buffer_free(to_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(to_buffer *buffer, size_t extra)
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

bool to_buffer_append_n(to_buffer *buffer, const char *text, size_t length)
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

bool to_buffer_append(to_buffer *buffer, const char *text)
{
    return to_buffer_append_n(buffer, text, strlen(text));
}

bool to_buffer_append_char(to_buffer *buffer, char c)
{
    return to_buffer_append_n(buffer, &c, 1);
}

bool to_buffer_append_size(to_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return to_buffer_append_n(buffer, digits, (size_t)written);
}

size_t to_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point)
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

bool to_buffer_append_code_point(to_buffer *buffer, uint32_t code_point)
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
    return to_buffer_append_n(buffer, (const char *)bytes, length);
}

static void error_reset(to_buffer *error)
{
    error->length = 0;
    if (error->data != NULL) {
        error->data[0] = '\0';
    }
}

static void error_append(to_buffer *error, const char *text)
{
    (void)to_buffer_append(error, text);
}

static void error_append_size(to_buffer *error, size_t value)
{
    (void)to_buffer_append_size(error, value);
}

static void error_append_slice(to_buffer *error, const to_slice *slice)
{
    (void)to_buffer_append_n(error, slice->ptr, slice->len);
}

/* Appends "NAME: line N, column M: " to error. */
static void error_prefix(to_buffer *error, const to_source *source, size_t line, size_t column)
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
                          to_buffer *error)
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

bool to_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          to_source *source, to_buffer *error)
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
        to_source_free(source);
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

bool to_read_source(const char *path, FILE *stdin_stream, to_source *source, to_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        to_buffer buffer;
        to_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!to_buffer_append_n(&buffer, chunk, got)) {
                to_buffer_free(&buffer);
                error_append(error, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            to_buffer_free(&buffer);
            error_append(error, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = to_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, error);
        to_buffer_free(&buffer);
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

    to_buffer buffer;
    to_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!to_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            to_buffer_free(&buffer);
            error_append(error, "out of memory while reading '");
            error_append(error, path);
            error_append(error, "'.");
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        to_buffer_free(&buffer);
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = to_source_from_bytes(bytes, length, path, source, error);
    to_buffer_free(&buffer);
    return ok;
}

void to_source_free(to_source *source)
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
static size_t column_at(const to_slice *line, size_t offset)
{
    return count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const to_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

typedef struct {
    const char *name;
    int arity; /* -1 for variadic build */
    to_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"insert", 1, TO_INSERT},
    {"contains", 1, TO_CONTAINS},
    {"startsWith", 1, TO_STARTS_WITH},
    {"count", 1, TO_COUNT},
    {"delete", 1, TO_DELETE},
    {"keys", 1, TO_KEYS},
    {"longestPrefix", 1, TO_LONGEST_PREFIX},
    {"build", -1, TO_BUILD},
    {"size", 0, TO_SIZE},
    {"nodes", 0, TO_NODES},
    {"height", 0, TO_HEIGHT},
    {"empty", 0, TO_EMPTY},
    {"clear", 0, TO_CLEAR},
    {"dump", 0, TO_DUMP},
};

static const command_info *find_command(const to_slice *slice)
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
    to_slice slice;
    size_t start; /* byte offset within the line */
} token;

static size_t scan_tokens(const to_slice *line, size_t start, token *tokens, size_t limit)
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

static size_t count_tokens(const to_slice *line, size_t start)
{
    size_t index = start;
    size_t found = 0;
    while (true) {
        while (index < line->len && is_blank(line->ptr[index])) {
            index++;
        }
        if (index >= line->len) {
            return found;
        }
        while (index < line->len && !is_blank(line->ptr[index])) {
            index++;
        }
        found++;
    }
}

static bool parse_build(const to_source *source, const to_slice *line, size_t line_number,
                        size_t token_start, size_t command_column, size_t command_width,
                        to_op *out, to_buffer *error)
{
    size_t count = count_tokens(line, token_start);
    if (count == 0) {
        error_prefix(error, source, line_number, command_column + command_width);
        error_append(error, "build requires at least one argument.");
        return false;
    }

    to_slice *words = calloc(count, sizeof *words);
    if (words == NULL) {
        error_prefix(error, source, line_number, command_column);
        error_append(error, "out of memory while parsing build words.");
        return false;
    }

    size_t index = token_start;
    size_t filled = 0;
    while (filled < count) {
        while (index < line->len && is_blank(line->ptr[index])) {
            index++;
        }
        size_t start = index;
        while (index < line->len && !is_blank(line->ptr[index])) {
            index++;
        }
        words[filled].ptr = line->ptr + start;
        words[filled].len = index - start;
        filled++;
    }

    memset(out, 0, sizeof *out);
    out->kind = TO_BUILD;
    out->line = line_number;
    out->column = command_column;
    out->words = words;
    out->word_count = count;
    return true;
}

static bool parse_line(const to_source *source, const to_slice *line, size_t line_number,
                       to_op *out, bool *has_op, to_buffer *error)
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
    to_slice command = {line->ptr + command_start, index - command_start};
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

    if (info->arity == -1) {
        if (!parse_build(source, line, line_number, index, command_column, command_width, out,
                         error)) {
            return false;
        }
        *has_op = true;
        return true;
    }

    token tokens[2];
    memset(tokens, 0, sizeof tokens);
    size_t limit = info->arity == 0 ? 1 : 2;
    size_t token_count = scan_tokens(line, index, tokens, limit);

    if (token_count < (size_t)info->arity) {
        error_prefix(error, source, line_number, command_column + command_width);
        error_append(error, info->name);
        error_append(error, " requires an argument.");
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
    if (info->arity == 1) {
        out->word = tokens[0].slice;
    }
    return true;
}

bool to_parse_source(const to_source *source, to_program *program, to_buffer *error)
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
    for (size_t number = 0; number < source->line_count; number++) {
        to_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[number], number + 1, &op, &has_op, error)) {
            to_program_free(program);
            return false;
        }
        if (has_op) {
            program->ops[count++] = op;
        }
    }
    program->count = count;
    return true;
}

void to_program_free(to_program *program)
{
    if (program->ops != NULL) {
        for (size_t index = 0; index < program->count; index++) {
            free(program->ops[index].words);
        }
    }
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. The character trie --------------------------------------------------- */

static bool ensure_root(to_trie *trie);

void to_trie_init(to_trie *trie)
{
    memset(trie, 0, sizeof *trie);
    (void)ensure_root(trie);
}

void to_word_list_init(to_word_list *list)
{
    memset(list, 0, sizeof *list);
    to_buffer_init(&list->data);
}

void to_word_list_free(to_word_list *list)
{
    to_buffer_free(&list->data);
    free(list->offsets);
    free(list->lengths);
    memset(list, 0, sizeof *list);
}

static size_t trie_alloc_node(to_trie *trie)
{
    if (trie->node_count == trie->node_capacity) {
        size_t capacity = trie->node_capacity == 0 ? 16 : trie->node_capacity * 2;
        if (capacity < trie->node_capacity || capacity > (size_t)-1 / sizeof *trie->nodes) {
            return SIZE_MAX;
        }
        to_node *grown = realloc(trie->nodes, capacity * sizeof *grown);
        if (grown == NULL) {
            return SIZE_MAX;
        }
        trie->nodes = grown;
        trie->node_capacity = capacity;
    }
    size_t index = trie->node_count++;
    memset(&trie->nodes[index], 0, sizeof *trie->nodes);
    trie->live_nodes++;
    return index;
}

static bool ensure_root(to_trie *trie)
{
    if (trie->node_count > 0) {
        return true;
    }
    return trie_alloc_node(trie) != SIZE_MAX;
}

/* Index of the first edge whose code point is not below code_point. */
static size_t find_edge(const to_node *node, uint32_t code_point)
{
    size_t index = 0;
    while (index < node->edge_count && node->edges[index].code_point < code_point) {
        index++;
    }
    return index;
}

static bool edge_matches(const to_node *node, size_t index, uint32_t code_point)
{
    return index < node->edge_count && node->edges[index].code_point == code_point;
}

static bool node_add_edge(to_node *node, size_t index, uint32_t code_point, size_t child)
{
    if (node->edge_count == node->edge_capacity) {
        size_t capacity = node->edge_capacity == 0 ? 4 : node->edge_capacity * 2;
        if (capacity < node->edge_capacity || capacity > (size_t)-1 / sizeof *node->edges) {
            return false;
        }
        to_edge *grown = realloc(node->edges, capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        node->edges = grown;
        node->edge_capacity = capacity;
    }
    if (index < node->edge_count) {
        memmove(&node->edges[index + 1], &node->edges[index],
                (node->edge_count - index) * sizeof *node->edges);
    }
    node->edges[index].code_point = code_point;
    node->edges[index].child = child;
    node->edge_count++;
    return true;
}

/* Walks text from the root, counting one character step per code point. */
static bool walk_from_root(to_trie *trie, to_slice text, size_t *node_out)
{
    if (trie->node_count == 0) {
        return false;
    }
    size_t node = 0;
    size_t index = 0;
    while (index < text.len) {
        uint32_t code_point = 0;
        size_t width = to_decode_utf8(text.ptr, text.len, index, &code_point);
        trie->chars_visited++;
        size_t edge_index = find_edge(&trie->nodes[node], code_point);
        if (!edge_matches(&trie->nodes[node], edge_index, code_point)) {
            return false;
        }
        node = trie->nodes[node].edges[edge_index].child;
        index += width;
    }
    *node_out = node;
    return true;
}

bool to_trie_insert(to_trie *trie, to_slice word)
{
    if (!ensure_root(trie)) {
        return false;
    }
    trie->inserts++;
    size_t node = 0;
    size_t index = 0;
    while (index < word.len) {
        uint32_t code_point = 0;
        size_t width = to_decode_utf8(word.ptr, word.len, index, &code_point);
        index += width;
        trie->chars_visited++;
        size_t edge_index = find_edge(&trie->nodes[node], code_point);
        if (edge_matches(&trie->nodes[node], edge_index, code_point)) {
            node = trie->nodes[node].edges[edge_index].child;
        } else {
            size_t child = trie_alloc_node(trie);
            if (child == SIZE_MAX) {
                return false;
            }
            if (!node_add_edge(&trie->nodes[node], edge_index, code_point, child)) {
                return false;
            }
            node = child;
        }
    }

    if (trie->nodes[node].terminal) {
        trie->duplicates++;
        return true;
    }

    trie->nodes[node].terminal = true;
    trie->size++;

    size_t walk = 0;
    trie->nodes[walk].word_count++;
    index = 0;
    while (index < word.len) {
        uint32_t code_point = 0;
        size_t width = to_decode_utf8(word.ptr, word.len, index, &code_point);
        index += width;
        size_t edge_index = find_edge(&trie->nodes[walk], code_point);
        walk = trie->nodes[walk].edges[edge_index].child;
        trie->nodes[walk].word_count++;
    }
    return true;
}

/* Frees every node of the subtree rooted at start and counts them. */
static bool prune_subtree(to_trie *trie, size_t start, size_t *count)
{
    size_t *stack = malloc(trie->node_count * sizeof *stack);
    if (stack == NULL) {
        return false;
    }
    size_t top = 0;
    stack[top++] = start;
    size_t removed = 0;
    while (top > 0) {
        size_t current = stack[--top];
        to_node *node = &trie->nodes[current];
        for (size_t index = 0; index < node->edge_count; index++) {
            stack[top++] = node->edges[index].child;
        }
        free(node->edges);
        memset(node, 0, sizeof *node);
        removed++;
    }
    free(stack);
    *count = removed;
    return true;
}

bool to_trie_delete(to_trie *trie, to_slice word, bool *found)
{
    *found = false;
    if (trie->node_count == 0) {
        return true;
    }

    size_t node = 0;
    size_t index = 0;
    while (index < word.len) {
        uint32_t code_point = 0;
        size_t width = to_decode_utf8(word.ptr, word.len, index, &code_point);
        index += width;
        trie->chars_visited++;
        size_t edge_index = find_edge(&trie->nodes[node], code_point);
        if (!edge_matches(&trie->nodes[node], edge_index, code_point)) {
            return true;
        }
        node = trie->nodes[node].edges[edge_index].child;
    }
    if (!trie->nodes[node].terminal) {
        return true;
    }

    trie->nodes[node].terminal = false;
    trie->size--;
    trie->deletes++;

    size_t walk = 0;
    trie->nodes[walk].word_count--;
    index = 0;
    while (index < word.len) {
        uint32_t code_point = 0;
        size_t width = to_decode_utf8(word.ptr, word.len, index, &code_point);
        index += width;
        size_t edge_index = find_edge(&trie->nodes[walk], code_point);
        walk = trie->nodes[walk].edges[edge_index].child;
        trie->nodes[walk].word_count--;
    }

    size_t parent = 0;
    index = 0;
    while (index < word.len) {
        uint32_t code_point = 0;
        size_t width = to_decode_utf8(word.ptr, word.len, index, &code_point);
        index += width;
        size_t edge_index = find_edge(&trie->nodes[parent], code_point);
        size_t child = trie->nodes[parent].edges[edge_index].child;
        if (trie->nodes[child].word_count == 0) {
            size_t pruned = 0;
            if (!prune_subtree(trie, child, &pruned)) {
                return false;
            }
            to_node *parent_node = &trie->nodes[parent];
            if (edge_index + 1 < parent_node->edge_count) {
                memmove(&parent_node->edges[edge_index], &parent_node->edges[edge_index + 1],
                        (parent_node->edge_count - edge_index - 1) * sizeof *parent_node->edges);
            }
            parent_node->edge_count--;
            trie->pruned_nodes += pruned;
            trie->live_nodes -= pruned;
            *found = true;
            return true;
        }
        parent = child;
    }
    *found = true;
    return true;
}

void to_trie_clear(to_trie *trie)
{
    for (size_t index = 0; index < trie->node_count; index++) {
        free(trie->nodes[index].edges);
        memset(&trie->nodes[index], 0, sizeof trie->nodes[index]);
    }
    trie->node_count = trie->node_count > 0 ? 1 : 0;
    trie->live_nodes = trie->node_count;
    trie->size = 0;
}

void to_trie_free(to_trie *trie)
{
    for (size_t index = 0; index < trie->node_count; index++) {
        free(trie->nodes[index].edges);
    }
    free(trie->nodes);
    memset(trie, 0, sizeof *trie);
}

bool to_trie_build(to_trie *trie, const to_slice *words, size_t count)
{
    to_trie_clear(trie);
    if (!ensure_root(trie)) {
        return false;
    }
    trie->builds++;
    for (size_t index = 0; index < count; index++) {
        if (!to_trie_insert(trie, words[index])) {
            return false;
        }
    }
    return true;
}

bool to_trie_contains(to_trie *trie, to_slice word)
{
    trie->lookups++;
    size_t node = 0;
    if (!walk_from_root(trie, word, &node)) {
        return false;
    }
    return trie->nodes[node].terminal;
}

bool to_trie_starts_with(to_trie *trie, to_slice prefix)
{
    trie->lookups++;
    size_t node = 0;
    if (!walk_from_root(trie, prefix, &node)) {
        return false;
    }
    return trie->nodes[node].word_count > 0;
}

size_t to_trie_count(to_trie *trie, to_slice prefix)
{
    trie->lookups++;
    size_t node = 0;
    if (!walk_from_root(trie, prefix, &node)) {
        return 0;
    }
    return trie->nodes[node].word_count;
}

/* 6. Word collection, dump and height ------------------------------------- */

static bool word_list_add(to_word_list *list, const to_buffer *path)
{
    if (list->count == list->capacity) {
        size_t capacity = list->capacity == 0 ? 8 : list->capacity * 2;
        if (capacity > (size_t)-1 / sizeof *list->offsets) {
            return false;
        }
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
    size_t offset = list->data.length;
    if (path->length > 0 && !to_buffer_append_n(&list->data, path->data, path->length)) {
        return false;
    }
    list->offsets[list->count] = offset;
    list->lengths[list->count] = path->length;
    list->count++;
    return true;
}

typedef struct {
    size_t node;
    size_t next;
    size_t width; /* bytes appended to path to reach this frame */
} collect_frame;

static bool collect_from_node(const to_trie *trie, size_t start, const to_slice *prefix,
                              to_word_list *list)
{
    if (trie->node_count == 0) {
        return true;
    }
    to_buffer path;
    to_buffer_init(&path);
    bool ok = true;
    if (prefix != NULL && prefix->len > 0
        && !to_buffer_append_n(&path, prefix->ptr, prefix->len)) {
        ok = false;
    }
    if (ok && trie->nodes[start].terminal) {
        ok = word_list_add(list, &path);
    }

    collect_frame *stack = NULL;
    if (ok) {
        size_t capacity = trie->node_count == 0 ? 1 : trie->node_count;
        stack = malloc(capacity * sizeof *stack);
        if (stack == NULL) {
            ok = false;
        }
    }
    if (ok) {
        size_t depth = 0;
        stack[depth].node = start;
        stack[depth].next = 0;
        stack[depth].width = 0;
        depth++;
        while (ok && depth > 0) {
            collect_frame *frame = &stack[depth - 1];
            const to_node *node = &trie->nodes[frame->node];
            if (frame->next < node->edge_count) {
                to_edge edge = node->edges[frame->next++];
                size_t before = path.length;
                if (!to_buffer_append_code_point(&path, edge.code_point)) {
                    ok = false;
                    break;
                }
                size_t width = path.length - before;
                if (trie->nodes[edge.child].terminal) {
                    if (!word_list_add(list, &path)) {
                        ok = false;
                        break;
                    }
                }
                stack[depth].node = edge.child;
                stack[depth].next = 0;
                stack[depth].width = width;
                depth++;
            } else {
                size_t width = frame->width;
                depth--;
                if (depth > 0) {
                    path.length -= width;
                    if (path.data != NULL) {
                        path.data[path.length] = '\0';
                    }
                }
            }
        }
    }
    free(stack);
    to_buffer_free(&path);
    return ok;
}

bool to_trie_all_words(const to_trie *trie, to_word_list *list)
{
    return collect_from_node(trie, 0, NULL, list);
}

bool to_append_word_list(to_buffer *out, const to_word_list *list)
{
    if (!to_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < list->count; index++) {
        if (index > 0 && !to_buffer_append(out, ", ")) {
            return false;
        }
        if (list->lengths[index] > 0
            && !to_buffer_append_n(out, list->data.data + list->offsets[index],
                                   list->lengths[index])) {
            return false;
        }
    }
    return to_buffer_append_char(out, ']');
}

bool to_trie_keys(to_trie *trie, to_slice prefix, to_buffer *out)
{
    trie->lookups++;
    size_t node = 0;
    if (!walk_from_root(trie, prefix, &node)) {
        return to_buffer_append(out, "[]\n");
    }
    to_word_list list;
    to_word_list_init(&list);
    bool ok = collect_from_node(trie, node, &prefix, &list);
    if (ok) {
        ok = to_append_word_list(out, &list) && to_buffer_append_char(out, '\n');
    }
    to_word_list_free(&list);
    return ok;
}

bool to_trie_longest_prefix(to_trie *trie, to_slice text, to_buffer *out, bool *found)
{
    trie->lookups++;
    *found = false;
    if (trie->node_count == 0) {
        return true;
    }
    size_t node = 0;
    size_t index = 0;
    size_t best = 0;
    bool has_best = false;
    while (index < text.len) {
        uint32_t code_point = 0;
        size_t width = to_decode_utf8(text.ptr, text.len, index, &code_point);
        trie->chars_visited++;
        size_t edge_index = find_edge(&trie->nodes[node], code_point);
        if (!edge_matches(&trie->nodes[node], edge_index, code_point)) {
            break;
        }
        node = trie->nodes[node].edges[edge_index].child;
        index += width;
        if (trie->nodes[node].terminal) {
            best = index;
            has_best = true;
        }
    }
    if (!has_best) {
        return true;
    }
    *found = true;
    return to_buffer_append_n(out, text.ptr, best);
}

size_t to_trie_height(const to_trie *trie)
{
    if (trie->node_count == 0) {
        return 0;
    }
    size_t capacity = trie->node_count;
    size_t *stack_nodes = malloc(capacity * sizeof *stack_nodes);
    size_t *stack_depths = malloc(capacity * sizeof *stack_depths);
    if (stack_nodes == NULL || stack_depths == NULL) {
        free(stack_nodes);
        free(stack_depths);
        return 0;
    }
    size_t top = 0;
    stack_nodes[top] = 0;
    stack_depths[top] = 0;
    top++;
    size_t best = 0;
    while (top > 0) {
        top--;
        size_t node_index = stack_nodes[top];
        size_t depth = stack_depths[top];
        if (depth > best) {
            best = depth;
        }
        const to_node *node = &trie->nodes[node_index];
        for (size_t index = 0; index < node->edge_count; index++) {
            stack_nodes[top] = node->edges[index].child;
            stack_depths[top] = depth + 1;
            top++;
        }
    }
    free(stack_nodes);
    free(stack_depths);
    return best;
}

static bool append_formatted_node(to_buffer *out, size_t depth, uint32_t code_point,
                                  const to_node *node)
{
    for (size_t pad = 0; pad < depth * 2; pad++) {
        if (!to_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    char label[16];
    int written = snprintf(label, sizeof label, "U+%04X ", (unsigned)code_point);
    if (written < 0 || !to_buffer_append_n(out, label, (size_t)written)) {
        return false;
    }
    if (code_point < 0x20 || code_point == 0x7F) {
        written = snprintf(label, sizeof label, "\\u%04X", (unsigned)code_point);
        if (written < 0 || !to_buffer_append_n(out, label, (size_t)written)) {
            return false;
        }
    } else if (!to_buffer_append_code_point(out, code_point)) {
        return false;
    }
    if (!to_buffer_append(out, " (words=") || !to_buffer_append_size(out, node->word_count)) {
        return false;
    }
    if (node->terminal && !to_buffer_append(out, ", terminal")) {
        return false;
    }
    return to_buffer_append(out, ")\n");
}

typedef struct {
    size_t node;
    size_t depth;
    uint32_t code_point;
} dump_frame;

bool to_trie_dump_lines(const to_trie *trie, to_buffer *out)
{
    if (trie->node_count == 0 || trie->nodes[0].edge_count == 0) {
        return true;
    }
    size_t capacity = trie->node_count;
    dump_frame *stack = malloc(capacity * sizeof *stack);
    if (stack == NULL) {
        return false;
    }
    size_t top = 0;
    const to_node *root = &trie->nodes[0];
    for (size_t index = root->edge_count; index > 0; index--) {
        to_edge edge = root->edges[index - 1];
        stack[top].node = edge.child;
        stack[top].depth = 0;
        stack[top].code_point = edge.code_point;
        top++;
    }
    bool ok = true;
    while (ok && top > 0) {
        top--;
        dump_frame frame = stack[top];
        const to_node *node = &trie->nodes[frame.node];
        if (!append_formatted_node(out, frame.depth, frame.code_point, node)) {
            ok = false;
            break;
        }
        for (size_t index = node->edge_count; index > 0; index--) {
            to_edge edge = node->edges[index - 1];
            stack[top].node = edge.child;
            stack[top].depth = frame.depth + 1;
            stack[top].code_point = edge.code_point;
            top++;
        }
    }
    free(stack);
    return ok;
}

/* 7. The engine ----------------------------------------------------------- */

bool to_execute(const to_source *source, const to_program *program, to_result *result,
                to_buffer *error)
{
    memset(result, 0, sizeof *result);
    error_reset(error);
    to_buffer_init(&result->output);
    to_word_list_init(&result->words);

    to_trie trie;
    to_trie_init(&trie);
    if (!ensure_root(&trie)) {
        error_append(error, "out of memory while creating the trie.");
        return false;
    }

    size_t operations = 0;
    size_t peak_size = 0;
    size_t peak_nodes = 1;
    bool ok = true;

    for (size_t op_index = 0; op_index < program->count && ok; op_index++) {
        const to_op *op = &program->ops[op_index];
        bool runtime_missing = false;
        bool runtime_no_prefix = false;
        const char *reason = NULL;

        switch (op->kind) {
        case TO_INSERT:
            if (!to_trie_insert(&trie, op->word)) {
                ok = false;
                reason = "out of memory while inserting.";
            }
            break;
        case TO_CONTAINS:
            if (!to_buffer_append(&result->output,
                                  to_trie_contains(&trie, op->word) ? "true\n" : "false\n")) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case TO_STARTS_WITH:
            if (!to_buffer_append(&result->output,
                                  to_trie_starts_with(&trie, op->word) ? "true\n" : "false\n")) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case TO_COUNT:
            if (!to_buffer_append_size(&result->output, to_trie_count(&trie, op->word))
                || !to_buffer_append_char(&result->output, '\n')) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case TO_DELETE: {
            bool found = false;
            if (!to_trie_delete(&trie, op->word, &found)) {
                ok = false;
                reason = "out of memory while deleting.";
            } else if (!found) {
                runtime_missing = true;
            }
            break;
        }
        case TO_KEYS:
            if (!to_trie_keys(&trie, op->word, &result->output)) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case TO_LONGEST_PREFIX: {
            bool found = false;
            if (!to_trie_longest_prefix(&trie, op->word, &result->output, &found)) {
                ok = false;
                reason = "out of memory while formatting the output.";
            } else if (!found) {
                runtime_no_prefix = true;
            } else if (!to_buffer_append_char(&result->output, '\n')) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        }
        case TO_BUILD:
            if (!to_trie_build(&trie, op->words, op->word_count)) {
                ok = false;
                reason = "out of memory while building.";
            }
            break;
        case TO_SIZE:
            if (!to_buffer_append_size(&result->output, trie.size)
                || !to_buffer_append_char(&result->output, '\n')) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case TO_NODES:
            if (!to_buffer_append_size(&result->output, trie.live_nodes)
                || !to_buffer_append_char(&result->output, '\n')) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case TO_HEIGHT:
            if (!to_buffer_append_size(&result->output, to_trie_height(&trie))
                || !to_buffer_append_char(&result->output, '\n')) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case TO_EMPTY:
            if (!to_buffer_append(&result->output, trie.size == 0 ? "true\n" : "false\n")) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case TO_CLEAR:
            to_trie_clear(&trie);
            ensure_root(&trie);
            break;
        case TO_DUMP:
            if (!to_trie_dump_lines(&trie, &result->output)) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        }

        if (!ok || runtime_missing || runtime_no_prefix) {
            error_prefix(error, source, op->line, op->column);
            if (runtime_missing) {
                error_append(error, "word '");
                error_append_slice(error, &op->word);
                error_append(error, "' not found.");
            } else if (runtime_no_prefix) {
                error_append(error, "no stored word is a prefix of '");
                error_append_slice(error, &op->word);
                error_append(error, "'.");
            } else {
                error_append(error, reason == NULL ? "operation failed." : reason);
            }
            ok = false;
            break;
        }

        operations++;
        if (trie.size > peak_size) {
            peak_size = trie.size;
        }
        if (trie.live_nodes > peak_nodes) {
            peak_nodes = trie.live_nodes;
        }
    }

    if (!ok) {
        to_trie_free(&trie);
        to_buffer_free(&result->output);
        memset(&result->output, 0, sizeof result->output);
        to_word_list_free(&result->words);
        return false;
    }

    result->size = trie.size;
    result->peak_size = peak_size;
    result->nodes = trie.live_nodes;
    result->peak_nodes = peak_nodes;
    result->height = to_trie_height(&trie);
    result->operations = operations;
    result->inserts = trie.inserts;
    result->duplicates = trie.duplicates;
    result->deletes = trie.deletes;
    result->pruned_nodes = trie.pruned_nodes;
    result->lookups = trie.lookups;
    result->builds = trie.builds;
    result->chars_visited = trie.chars_visited;

    if (!to_trie_all_words(&trie, &result->words)) {
        error_append(error, "out of memory while collecting words.");
        to_trie_free(&trie);
        to_buffer_free(&result->output);
        memset(&result->output, 0, sizeof result->output);
        to_word_list_free(&result->words);
        return false;
    }

    to_trie_free(&trie);
    return true;
}

void to_result_free(to_result *result)
{
    to_buffer_free(&result->output);
    to_word_list_free(&result->words);
    memset(result, 0, sizeof *result);
}

/* 8. Renderers ------------------------------------------------------------ */

bool to_json_quote(to_buffer *out, const char *text, size_t length)
{
    if (!to_buffer_append_char(out, '"')) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        unsigned char c = (unsigned char)text[index];
        bool ok;
        switch (c) {
        case '"':
            ok = to_buffer_append(out, "\\\"");
            break;
        case '\\':
            ok = to_buffer_append(out, "\\\\");
            break;
        case '\n':
            ok = to_buffer_append(out, "\\n");
            break;
        case '\r':
            ok = to_buffer_append(out, "\\r");
            break;
        case '\t':
            ok = to_buffer_append(out, "\\t");
            break;
        case '\b':
            ok = to_buffer_append(out, "\\b");
            break;
        case '\f':
            ok = to_buffer_append(out, "\\f");
            break;
        default:
            if (c < 0x20) {
                char escaped[8];
                snprintf(escaped, sizeof escaped, "\\u%04x", (int)c);
                ok = to_buffer_append(out, escaped);
            } else {
                ok = to_buffer_append_char(out, (char)c);
            }
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return to_buffer_append_char(out, '"');
}

static bool stats_row_n(to_buffer *out, const char *key, const char *value, size_t value_len)
{
    if (!to_buffer_append(out, key)) {
        return false;
    }
    size_t width = count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 20; pad++) {
        if (!to_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return to_buffer_append(out, "  ") && to_buffer_append_n(out, value, value_len)
           && to_buffer_append_char(out, '\n');
}

static bool stats_row(to_buffer *out, const char *key, const char *value)
{
    return stats_row_n(out, key, value, strlen(value));
}

static bool stats_row_size(to_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

bool to_render_stats(const to_result *result, to_buffer *out)
{
    if (!stats_row_size(out, "size", result->size)
        || !stats_row_size(out, "peakSize", result->peak_size)
        || !stats_row_size(out, "nodes", result->nodes)
        || !stats_row_size(out, "peakNodes", result->peak_nodes)
        || !stats_row_size(out, "height", result->height)
        || !stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "inserts", result->inserts)
        || !stats_row_size(out, "duplicates", result->duplicates)
        || !stats_row_size(out, "deletes", result->deletes)
        || !stats_row_size(out, "prunedNodes", result->pruned_nodes)
        || !stats_row_size(out, "lookups", result->lookups)
        || !stats_row_size(out, "builds", result->builds)
        || !stats_row_size(out, "charsVisited", result->chars_visited)) {
        return false;
    }
    to_buffer words;
    to_buffer_init(&words);
    bool ok = to_append_word_list(&words, &result->words)
              && stats_row_n(out, "words", words.data == NULL ? "" : words.data, words.length);
    to_buffer_free(&words);
    return ok;
}

static bool render_words_json(to_buffer *out, const to_word_list *list)
{
    if (!to_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < list->count; index++) {
        if (index > 0 && !to_buffer_append(out, ", ")) {
            return false;
        }
        const char *ptr = list->data.data == NULL ? "" : list->data.data + list->offsets[index];
        if (!to_json_quote(out, ptr, list->lengths[index])) {
            return false;
        }
    }
    return to_buffer_append_char(out, ']');
}

bool to_render_json(const to_result *result, to_buffer *out)
{
    if (!to_buffer_append(out, "{\n  \"size\": ")
        || !to_buffer_append_size(out, result->size)
        || !to_buffer_append(out, ",\n  \"peakSize\": ")
        || !to_buffer_append_size(out, result->peak_size)
        || !to_buffer_append(out, ",\n  \"nodes\": ")
        || !to_buffer_append_size(out, result->nodes)
        || !to_buffer_append(out, ",\n  \"peakNodes\": ")
        || !to_buffer_append_size(out, result->peak_nodes)
        || !to_buffer_append(out, ",\n  \"height\": ")
        || !to_buffer_append_size(out, result->height)
        || !to_buffer_append(out, ",\n  \"operations\": ")
        || !to_buffer_append_size(out, result->operations)
        || !to_buffer_append(out, ",\n  \"inserts\": ")
        || !to_buffer_append_size(out, result->inserts)
        || !to_buffer_append(out, ",\n  \"duplicates\": ")
        || !to_buffer_append_size(out, result->duplicates)
        || !to_buffer_append(out, ",\n  \"deletes\": ")
        || !to_buffer_append_size(out, result->deletes)
        || !to_buffer_append(out, ",\n  \"prunedNodes\": ")
        || !to_buffer_append_size(out, result->pruned_nodes)
        || !to_buffer_append(out, ",\n  \"lookups\": ")
        || !to_buffer_append_size(out, result->lookups)
        || !to_buffer_append(out, ",\n  \"builds\": ")
        || !to_buffer_append_size(out, result->builds)
        || !to_buffer_append(out, ",\n  \"charsVisited\": ")
        || !to_buffer_append_size(out, result->chars_visited)
        || !to_buffer_append(out, ",\n  \"words\": ")
        || !render_words_json(out, &result->words) || !to_buffer_append(out, "\n}\n")) {
        return false;
    }
    return true;
}
