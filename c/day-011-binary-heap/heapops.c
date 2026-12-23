/*
 * Day 11 — binary heap (priority queue) from scratch with two variants (C11),
 * implementation.
 *
 * Sections:
 *   1. growable byte buffer
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns
 *   5. key order over UTF-8 slices
 *   6. the heap: array-backed complete binary tree, min or max, FIFO ties
 *   7. the engine: running a program and collecting outputs and statistics
 *   8. stats and JSON renderers
 */
#include "heapops.h"

#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer -------------------------------------------------- */

void bo_buffer_init(bo_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void bo_buffer_free(bo_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(bo_buffer *buffer, size_t extra)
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

bool bo_buffer_append_n(bo_buffer *buffer, const char *text, size_t length)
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

bool bo_buffer_append(bo_buffer *buffer, const char *text)
{
    return bo_buffer_append_n(buffer, text, strlen(text));
}

bool bo_buffer_append_char(bo_buffer *buffer, char c)
{
    return bo_buffer_append_n(buffer, &c, 1);
}

bool bo_buffer_append_size(bo_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return bo_buffer_append_n(buffer, digits, (size_t)written);
}

static void error_reset(bo_buffer *error)
{
    error->length = 0;
    if (error->data != NULL) {
        error->data[0] = '\0';
    }
}

static void error_append(bo_buffer *error, const char *text)
{
    (void)bo_buffer_append(error, text);
}

static void error_append_size(bo_buffer *error, size_t value)
{
    (void)bo_buffer_append_size(error, value);
}

static void error_append_slice(bo_buffer *error, const bo_slice *slice)
{
    (void)bo_buffer_append_n(error, slice->ptr, slice->len);
}

/* Appends "NAME: line N, column M: " to error. */
static void error_prefix(bo_buffer *error, const bo_source *source, size_t line,
                         size_t column)
{
    error_append(error, source->name);
    error_append(error, ": line ");
    error_append_size(error, line);
    error_append(error, ", column ");
    error_append_size(error, column);
    error_append(error, ": ");
}

/* 2. Strict UTF-8 validation ---------------------------------------------- */

static bool utf8_sequence(const unsigned char *bytes, size_t length, size_t index,
                          size_t *width)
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
                          bo_buffer *error)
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

bool bo_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          bo_source *source, bo_buffer *error)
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

    /* Count lines: a line ends at LF, CRLF or a bare CR. */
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
        bo_source_free(source);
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

bool bo_read_source(const char *path, FILE *stdin_stream, bo_source *source,
                    bo_buffer *error)
{
    memset(source, 0, sizeof *source);
    error_reset(error);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        bo_buffer buffer;
        bo_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!bo_buffer_append_n(&buffer, chunk, got)) {
                bo_buffer_free(&buffer);
                error_append(error, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            bo_buffer_free(&buffer);
            error_append(error, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = bo_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, error);
        bo_buffer_free(&buffer);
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

    bo_buffer buffer;
    bo_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!bo_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            bo_buffer_free(&buffer);
            error_append(error, "out of memory while reading '");
            error_append(error, path);
            error_append(error, "'.");
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        bo_buffer_free(&buffer);
        error_append(error, "cannot read '");
        error_append(error, path);
        error_append(error, "': ");
        error_append(error, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = bo_source_from_bytes(bytes, length, path, source, error);
    bo_buffer_free(&buffer);
    return ok;
}

void bo_source_free(bo_source *source)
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

/* Number of code points in a valid UTF-8 slice. */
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
static size_t column_at(const bo_slice *line, size_t offset)
{
    return count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const bo_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

static bool slice_equal_slice(const bo_slice *left, const bo_slice *right)
{
    return left->len == right->len
           && (left->len == 0 || memcmp(left->ptr, right->ptr, left->len) == 0);
}

typedef struct {
    const char *name;
    int arity; /* -1 for variadic build */
    bo_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"push", 2, BO_PUSH},
    {"pop", 0, BO_POP},
    {"peek", 0, BO_PEEK},
    {"size", 0, BO_SIZE},
    {"empty", 0, BO_EMPTY},
    {"clear", 0, BO_CLEAR},
    {"contains", 1, BO_CONTAINS},
    {"delete", 1, BO_DELETE},
    {"build", -1, BO_BUILD},
    {"sort", 0, BO_SORT},
    {"dump", 0, BO_DUMP},
};

static const command_info *find_command(const bo_slice *slice)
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
    bo_slice slice;
    size_t start; /* byte offset within the line */
} token;

/*
 * Collects at most `limit` tokens after `start`; returns how many were found
 * (capped at limit).
 */
static size_t scan_tokens(const bo_slice *line, size_t start, token *tokens, size_t limit)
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

/* Counts every token after `start` (no cap). */
static size_t count_tokens(const bo_slice *line, size_t start)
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

static bool parse_build(const bo_source *source, const bo_slice *line, size_t line_number,
                        int arity, size_t token_start, size_t command_column,
                        size_t command_width, bo_op *out, bo_buffer *error)
{
    (void)arity;
    size_t count = count_tokens(line, token_start);
    if (count == 0) {
        error_prefix(error, source, line_number, command_column + command_width);
        error_append(error, "build requires at least one argument.");
        return false;
    }

    bo_pair *pairs = calloc(count, sizeof *pairs);
    if (pairs == NULL) {
        error_prefix(error, source, line_number, command_column);
        error_append(error, "out of memory while parsing build entries.");
        return false;
    }

    size_t index = token_start;
    size_t filled = 0;
    while (filled < count) {
        while (index < line->len && is_blank(line->ptr[index])) {
            index++;
        }
        if (index >= line->len) {
            break;
        }
        size_t start = index;
        while (index < line->len && !is_blank(line->ptr[index])) {
            index++;
        }
        bo_slice entry = {line->ptr + start, index - start};
        size_t equals = entry.len;
        for (size_t pos = 0; pos < entry.len; pos++) {
            if (entry.ptr[pos] == '=') {
                equals = pos;
                break;
            }
        }
        if (equals == entry.len || equals == 0) {
            error_prefix(error, source, line_number, column_at(line, start));
            error_append(error, "invalid build entry '");
            error_append_slice(error, &entry);
            error_append(error, "': expected KEY=VALUE.");
            free(pairs);
            return false;
        }
        pairs[filled].key.ptr = entry.ptr;
        pairs[filled].key.len = equals;
        pairs[filled].value.ptr = entry.ptr + equals + 1;
        pairs[filled].value.len = entry.len - equals - 1;
        filled++;
    }

    memset(out, 0, sizeof *out);
    out->kind = BO_BUILD;
    out->line = line_number;
    out->column = command_column;
    out->pairs = pairs;
    out->pair_count = count;
    return true;
}

static bool parse_line(const bo_source *source, const bo_slice *line, size_t line_number,
                       bo_op *out, bool *has_op, bo_buffer *error)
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
    bo_slice command = {line->ptr + command_start, index - command_start};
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
        if (!parse_build(source, line, line_number, info->arity, index, command_column,
                         command_width, out, error)) {
            return false;
        }
        *has_op = true;
        return true;
    }

    token tokens[3];
    memset(tokens, 0, sizeof tokens);
    size_t token_count = scan_tokens(line, index, tokens, 3);

    if (token_count < (size_t)info->arity) {
        size_t column = command_column + command_width;
        error_prefix(error, source, line_number, column);
        error_append(error, info->name);
        if (info->arity == 2) {
            error_append(error, " requires two arguments.");
        } else {
            error_append(error, " requires an argument.");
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
    if (info->arity >= 1) {
        out->key = tokens[0].slice;
    }
    if (info->arity >= 2) {
        out->value = tokens[1].slice;
    }
    return true;
}

bool bo_parse_source(const bo_source *source, bo_program *program, bo_buffer *error)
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
        bo_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[number], number + 1, &op, &has_op, error)) {
            bo_program_free(program);
            return false;
        }
        if (has_op) {
            program->ops[count++] = op;
        }
    }
    program->count = count;
    return true;
}

void bo_program_free(bo_program *program)
{
    if (program->ops != NULL) {
        for (size_t index = 0; index < program->count; index++) {
            free(program->ops[index].pairs);
        }
    }
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. Key order over UTF-8 slices ------------------------------------------ */

int bo_compare_keys(const bo_slice *left, const bo_slice *right)
{
    size_t common = left->len < right->len ? left->len : right->len;
    int cmp = common == 0 ? 0 : memcmp(left->ptr, right->ptr, common);
    if (cmp < 0) {
        return -1;
    }
    if (cmp > 0) {
        return 1;
    }
    if (left->len < right->len) {
        return -1;
    }
    if (left->len > right->len) {
        return 1;
    }
    return 0;
}

/* 6. The binary heap ------------------------------------------------------- */

#define INITIAL_CAPACITY 8

void bo_heap_init(bo_heap *heap, bo_variant variant)
{
    memset(heap, 0, sizeof *heap);
    heap->variant = variant;
    heap->next_seq = 1;
}

void bo_heap_free(bo_heap *heap)
{
    free(heap->entries);
    memset(heap, 0, sizeof *heap);
}

static bool ensure_capacity(bo_heap *heap, size_t needed)
{
    if (needed <= heap->capacity) {
        return true;
    }
    size_t new_capacity = heap->capacity == 0 ? INITIAL_CAPACITY : heap->capacity;
    while (new_capacity < needed) {
        if (new_capacity > (size_t)-1 / 2) {
            new_capacity = needed;
            break;
        }
        new_capacity *= 2;
    }
    if (new_capacity > (size_t)-1 / sizeof *heap->entries) {
        return false;
    }
    bo_entry *grown = realloc(heap->entries, new_capacity * sizeof *grown);
    if (grown == NULL) {
        return false;
    }
    heap->entries = grown;
    heap->capacity = new_capacity;
    heap->reallocations++;
    return true;
}

static bool precedes(bo_heap *heap, const bo_entry *a, const bo_entry *b)
{
    heap->comparisons++;
    int cmp = bo_compare_keys(&a->key, &b->key);
    if (cmp != 0) {
        return heap->variant == BO_VARIANT_MIN ? cmp < 0 : cmp > 0;
    }
    return a->seq < b->seq;
}

static void swap_entries(bo_heap *heap, size_t left, size_t right)
{
    bo_entry temporary = heap->entries[left];
    heap->entries[left] = heap->entries[right];
    heap->entries[right] = temporary;
    heap->swaps++;
}

static void swap_on(bo_heap *heap, bo_entry *arr, size_t left, size_t right)
{
    bo_entry temporary = arr[left];
    arr[left] = arr[right];
    arr[right] = temporary;
    heap->swaps++;
}

static void sift_up(bo_heap *heap, size_t index)
{
    heap->sift_ups++;
    while (index > 0) {
        size_t parent = (index - 1) / 2;
        if (!precedes(heap, &heap->entries[index], &heap->entries[parent])) {
            return;
        }
        swap_entries(heap, index, parent);
        index = parent;
    }
}

static void sift_down_on(bo_heap *heap, bo_entry *arr, size_t index, size_t count)
{
    heap->sift_downs++;
    while (true) {
        size_t left = 2 * index + 1;
        if (left >= count) {
            return;
        }
        size_t right = left + 1;
        size_t best = left;
        if (right < count && precedes(heap, &arr[right], &arr[left])) {
            best = right;
        }
        if (precedes(heap, &arr[best], &arr[index])) {
            swap_on(heap, arr, index, best);
            index = best;
        } else {
            return;
        }
    }
}

static void repair(bo_heap *heap, size_t index)
{
    if (index > 0) {
        heap->sift_ups++;
        size_t parent = (index - 1) / 2;
        if (precedes(heap, &heap->entries[index], &heap->entries[parent])) {
            swap_entries(heap, index, parent);
            index = parent;
            while (index > 0) {
                parent = (index - 1) / 2;
                if (!precedes(heap, &heap->entries[index], &heap->entries[parent])) {
                    break;
                }
                swap_entries(heap, index, parent);
                index = parent;
            }
            return;
        }
    }
    sift_down_on(heap, heap->entries, index, heap->size);
}

bool bo_heap_push(bo_heap *heap, bo_slice key, bo_slice value)
{
    if (!ensure_capacity(heap, heap->size + 1)) {
        return false;
    }
    bo_entry entry;
    entry.key = key;
    entry.value = value;
    entry.seq = heap->next_seq++;
    heap->entries[heap->size] = entry;
    heap->size++;
    sift_up(heap, heap->size - 1);
    return true;
}

bool bo_heap_pop(bo_heap *heap, bo_entry *out)
{
    if (heap->size == 0) {
        return false;
    }
    *out = heap->entries[0];
    if (heap->size == 1) {
        heap->size = 0;
    } else {
        swap_entries(heap, 0, heap->size - 1);
        heap->size--;
        sift_down_on(heap, heap->entries, 0, heap->size);
    }
    return true;
}

bool bo_heap_peek(const bo_heap *heap, bo_entry *out)
{
    if (heap->size == 0) {
        return false;
    }
    *out = heap->entries[0];
    return true;
}

bool bo_heap_contains(bo_heap *heap, bo_slice key)
{
    for (size_t index = 0; index < heap->size; index++) {
        heap->comparisons++;
        if (slice_equal_slice(&heap->entries[index].key, &key)) {
            return true;
        }
    }
    return false;
}

static void remove_at(bo_heap *heap, size_t index)
{
    size_t last = heap->size - 1;
    if (index == last) {
        heap->size--;
        return;
    }
    swap_entries(heap, index, last);
    heap->size--;
    repair(heap, index);
}

bool bo_heap_delete(bo_heap *heap, bo_slice key)
{
    for (size_t index = 0; index < heap->size; index++) {
        heap->comparisons++;
        if (slice_equal_slice(&heap->entries[index].key, &key)) {
            remove_at(heap, index);
            return true;
        }
    }
    return false;
}

void bo_heap_clear(bo_heap *heap)
{
    heap->size = 0;
}

bool bo_heap_build(bo_heap *heap, const bo_pair *pairs, size_t count)
{
    if (count > 0 && !ensure_capacity(heap, count)) {
        return false;
    }
    for (size_t index = 0; index < count; index++) {
        bo_entry entry;
        entry.key = pairs[index].key;
        entry.value = pairs[index].value;
        entry.seq = heap->next_seq++;
        heap->entries[index] = entry;
    }
    heap->size = count;
    for (size_t index = count / 2; index > 0; index--) {
        sift_down_on(heap, heap->entries, index - 1, count);
    }
    return true;
}

static bool append_label_line(bo_buffer *out, const bo_entry *entry)
{
    return bo_buffer_append_n(out, entry->key.ptr, entry->key.len)
           && bo_buffer_append_char(out, '=')
           && bo_buffer_append_n(out, entry->value.ptr, entry->value.len)
           && bo_buffer_append_char(out, '\n');
}

bool bo_heap_sort_lines(bo_heap *heap, bo_buffer *out)
{
    size_t count = heap->size;
    if (count == 0) {
        return true;
    }
    bo_entry *copy = malloc(count * sizeof *copy);
    if (copy == NULL) {
        return false;
    }
    memcpy(copy, heap->entries, count * sizeof *copy);
    for (size_t end = count - 1; end >= 1; end--) {
        swap_on(heap, copy, 0, end);
        sift_down_on(heap, copy, 0, end);
    }
    bool ok = true;
    for (size_t index = count; index > 0 && ok; index--) {
        ok = append_label_line(out, &copy[index - 1]);
    }
    free(copy);
    return ok;
}

bool bo_heap_dump_lines(const bo_heap *heap, bo_buffer *out)
{
    if (heap->size == 0) {
        return true;
    }
    size_t *stack_index = malloc(heap->size * sizeof *stack_index);
    size_t *stack_depth = malloc(heap->size * sizeof *stack_depth);
    if (stack_index == NULL || stack_depth == NULL) {
        free(stack_index);
        free(stack_depth);
        return false;
    }
    size_t top = 0;
    stack_index[top] = 0;
    stack_depth[top] = 0;
    top++;
    bool ok = true;
    while (top > 0 && ok) {
        top--;
        size_t index = stack_index[top];
        size_t depth = stack_depth[top];
        for (size_t pad = 0; pad < depth && ok; pad++) {
            ok = bo_buffer_append(out, "  ");
        }
        if (ok) {
            ok = bo_buffer_append_size(out, index) && bo_buffer_append(out, ": ")
                 && append_label_line(out, &heap->entries[index]);
        }
        size_t right = 2 * index + 2;
        size_t left = 2 * index + 1;
        if (right < heap->size) {
            stack_index[top] = right;
            stack_depth[top] = depth + 1;
            top++;
        }
        if (left < heap->size) {
            stack_index[top] = left;
            stack_depth[top] = depth + 1;
            top++;
        }
    }
    free(stack_index);
    free(stack_depth);
    return ok;
}

/* 7. The engine ------------------------------------------------------------ */

bool bo_execute(const bo_source *source, const bo_program *program, const char *variant,
                bo_result *result, bo_buffer *error)
{
    memset(result, 0, sizeof *result);
    error_reset(error);
    bo_buffer_init(&result->output);

    bo_variant chosen;
    if (strcmp(variant, "min") == 0) {
        chosen = BO_VARIANT_MIN;
    } else if (strcmp(variant, "max") == 0) {
        chosen = BO_VARIANT_MAX;
    } else {
        error_append(error, "unknown variant '");
        error_append(error, variant);
        error_append(error, "'");
        return false;
    }

    bo_heap heap;
    bo_heap_init(&heap, chosen);

    size_t operations = 0;
    size_t pushes = 0;
    size_t pops = 0;
    size_t deletes = 0;
    size_t builds = 0;
    size_t sorts = 0;
    size_t peak_size = 0;

    for (size_t index = 0; index < program->count; index++) {
        const bo_op *op = &program->ops[index];
        bool ok = true;
        const char *reason = NULL;
        bool missing_key = false;
        bo_entry top;

        switch (op->kind) {
        case BO_PUSH:
            if (!bo_heap_push(&heap, op->key, op->value)) {
                ok = false;
                reason = "out of memory while growing the heap.";
            } else {
                pushes++;
            }
            break;
        case BO_POP:
            if (!bo_heap_pop(&heap, &top)) {
                ok = false;
                reason = "heap is empty.";
            } else if (!append_label_line(&result->output, &top)) {
                ok = false;
                reason = "out of memory while formatting the output.";
            } else {
                pops++;
            }
            break;
        case BO_PEEK:
            if (!bo_heap_peek(&heap, &top)) {
                ok = false;
                reason = "heap is empty.";
            } else if (!append_label_line(&result->output, &top)) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case BO_SIZE:
            if (!bo_buffer_append_size(&result->output, heap.size)
                || !bo_buffer_append_char(&result->output, '\n')) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case BO_EMPTY:
            if (!bo_buffer_append(&result->output, heap.size == 0 ? "true\n" : "false\n")) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case BO_CLEAR:
            bo_heap_clear(&heap);
            break;
        case BO_CONTAINS:
            if (!bo_buffer_append(&result->output,
                                  bo_heap_contains(&heap, op->key) ? "true\n" : "false\n")) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        case BO_DELETE:
            if (!bo_heap_delete(&heap, op->key)) {
                ok = false;
                missing_key = true;
            } else {
                deletes++;
            }
            break;
        case BO_BUILD:
            if (!bo_heap_build(&heap, op->pairs, op->pair_count)) {
                ok = false;
                reason = "out of memory while growing the heap.";
            } else {
                builds++;
            }
            break;
        case BO_SORT:
            if (!bo_heap_sort_lines(&heap, &result->output)) {
                ok = false;
                reason = "out of memory while sorting the heap.";
            } else {
                sorts++;
            }
            break;
        case BO_DUMP:
            if (!bo_heap_dump_lines(&heap, &result->output)) {
                ok = false;
                reason = "out of memory while formatting the output.";
            }
            break;
        }

        if (!ok) {
            error_prefix(error, source, op->line, op->column);
            if (missing_key) {
                error_append(error, "key '");
                error_append_slice(error, &op->key);
                error_append(error, "' not found.");
            } else {
                error_append(error, reason == NULL ? "operation failed." : reason);
            }
            bo_heap_free(&heap);
            bo_buffer_free(&result->output);
            memset(&result->output, 0, sizeof result->output);
            return false;
        }

        operations++;
        if (heap.size > peak_size) {
            peak_size = heap.size;
        }
    }

    result->variant = chosen;
    result->size = heap.size;
    result->peak_size = peak_size;
    result->capacity = heap.capacity;
    result->operations = operations;
    result->pushes = pushes;
    result->pops = pops;
    result->deletes = deletes;
    result->builds = builds;
    result->sorts = sorts;
    result->comparisons = heap.comparisons;
    result->swaps = heap.swaps;
    result->sift_ups = heap.sift_ups;
    result->sift_downs = heap.sift_downs;
    result->reallocations = heap.reallocations;

    if (heap.size > 0) {
        result->entries = malloc(heap.size * sizeof *result->entries);
        if (result->entries == NULL) {
            error_append(error, "out of memory while collecting entries.");
            bo_heap_free(&heap);
            bo_buffer_free(&result->output);
            memset(&result->output, 0, sizeof result->output);
            return false;
        }
        memcpy(result->entries, heap.entries, heap.size * sizeof *result->entries);
        result->entry_count = heap.size;
    }

    bo_heap_free(&heap);
    return true;
}

void bo_result_free(bo_result *result)
{
    bo_buffer_free(&result->output);
    free(result->entries);
    memset(result, 0, sizeof *result);
}

/* 8. Renderers ------------------------------------------------------------- */

bool bo_json_quote(bo_buffer *out, const char *text, size_t length)
{
    if (!bo_buffer_append_char(out, '"')) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        unsigned char c = (unsigned char)text[index];
        bool ok;
        switch (c) {
        case '"':
            ok = bo_buffer_append(out, "\\\"");
            break;
        case '\\':
            ok = bo_buffer_append(out, "\\\\");
            break;
        case '\n':
            ok = bo_buffer_append(out, "\\n");
            break;
        case '\r':
            ok = bo_buffer_append(out, "\\r");
            break;
        case '\t':
            ok = bo_buffer_append(out, "\\t");
            break;
        case '\b':
            ok = bo_buffer_append(out, "\\b");
            break;
        case '\f':
            ok = bo_buffer_append(out, "\\f");
            break;
        default:
            if (c < 0x20) {
                char escaped[8];
                snprintf(escaped, sizeof escaped, "\\u%04x", (int)c);
                ok = bo_buffer_append(out, escaped);
            } else {
                ok = bo_buffer_append_char(out, (char)c);
            }
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return bo_buffer_append_char(out, '"');
}

static bool stats_row_n(bo_buffer *out, const char *key, const char *value, size_t value_len)
{
    if (!bo_buffer_append(out, key)) {
        return false;
    }
    size_t width = count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 20; pad++) {
        if (!bo_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return bo_buffer_append(out, "  ") && bo_buffer_append_n(out, value, value_len)
           && bo_buffer_append_char(out, '\n');
}

static bool stats_row(bo_buffer *out, const char *key, const char *value)
{
    return stats_row_n(out, key, value, strlen(value));
}

static bool stats_row_size(bo_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

static bool render_entries_plain(bo_buffer *out, const bo_result *result)
{
    if (!bo_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < result->entry_count; index++) {
        if (index > 0 && !bo_buffer_append(out, ", ")) {
            return false;
        }
        const bo_entry *entry = &result->entries[index];
        if (!bo_buffer_append_n(out, entry->key.ptr, entry->key.len)
            || !bo_buffer_append_char(out, '=')
            || !bo_buffer_append_n(out, entry->value.ptr, entry->value.len)) {
            return false;
        }
    }
    return bo_buffer_append_char(out, ']');
}

bool bo_render_stats(const bo_result *result, bo_buffer *out)
{
    const char *variant = result->variant == BO_VARIANT_MIN ? "min" : "max";
    if (!stats_row(out, "variant", variant)
        || !stats_row_size(out, "size", result->size)
        || !stats_row_size(out, "peakSize", result->peak_size)
        || !stats_row_size(out, "capacity", result->capacity)
        || !stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "pushes", result->pushes)
        || !stats_row_size(out, "pops", result->pops)
        || !stats_row_size(out, "deletes", result->deletes)
        || !stats_row_size(out, "builds", result->builds)
        || !stats_row_size(out, "sorts", result->sorts)
        || !stats_row_size(out, "comparisons", result->comparisons)
        || !stats_row_size(out, "swaps", result->swaps)
        || !stats_row_size(out, "siftUps", result->sift_ups)
        || !stats_row_size(out, "siftDowns", result->sift_downs)
        || !stats_row_size(out, "reallocations", result->reallocations)) {
        return false;
    }
    bo_buffer entries;
    bo_buffer_init(&entries);
    bool ok = render_entries_plain(&entries, result)
              && stats_row_n(out, "entries", entries.data == NULL ? "" : entries.data,
                             entries.length);
    bo_buffer_free(&entries);
    return ok;
}

static bool render_entries_json(bo_buffer *out, const bo_result *result)
{
    if (!bo_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < result->entry_count; index++) {
        if (index > 0 && !bo_buffer_append(out, ", ")) {
            return false;
        }
        const bo_entry *entry = &result->entries[index];
        if (!bo_buffer_append(out, "{\"key\": ")
            || !bo_json_quote(out, entry->key.ptr, entry->key.len)
            || !bo_buffer_append(out, ", \"value\": ")
            || !bo_json_quote(out, entry->value.ptr, entry->value.len)
            || !bo_buffer_append_char(out, '}')) {
            return false;
        }
    }
    return bo_buffer_append_char(out, ']');
}

bool bo_render_json(const bo_result *result, bo_buffer *out)
{
    const char *variant = result->variant == BO_VARIANT_MIN ? "min" : "max";
    if (!bo_buffer_append(out, "{\n  \"variant\": ")
        || !bo_json_quote(out, variant, strlen(variant))
        || !bo_buffer_append(out, ",\n  \"size\": ")
        || !bo_buffer_append_size(out, result->size)
        || !bo_buffer_append(out, ",\n  \"peakSize\": ")
        || !bo_buffer_append_size(out, result->peak_size)
        || !bo_buffer_append(out, ",\n  \"capacity\": ")
        || !bo_buffer_append_size(out, result->capacity)
        || !bo_buffer_append(out, ",\n  \"operations\": ")
        || !bo_buffer_append_size(out, result->operations)
        || !bo_buffer_append(out, ",\n  \"pushes\": ")
        || !bo_buffer_append_size(out, result->pushes)
        || !bo_buffer_append(out, ",\n  \"pops\": ")
        || !bo_buffer_append_size(out, result->pops)
        || !bo_buffer_append(out, ",\n  \"deletes\": ")
        || !bo_buffer_append_size(out, result->deletes)
        || !bo_buffer_append(out, ",\n  \"builds\": ")
        || !bo_buffer_append_size(out, result->builds)
        || !bo_buffer_append(out, ",\n  \"sorts\": ")
        || !bo_buffer_append_size(out, result->sorts)
        || !bo_buffer_append(out, ",\n  \"comparisons\": ")
        || !bo_buffer_append_size(out, result->comparisons)
        || !bo_buffer_append(out, ",\n  \"swaps\": ")
        || !bo_buffer_append_size(out, result->swaps)
        || !bo_buffer_append(out, ",\n  \"siftUps\": ")
        || !bo_buffer_append_size(out, result->sift_ups)
        || !bo_buffer_append(out, ",\n  \"siftDowns\": ")
        || !bo_buffer_append_size(out, result->sift_downs)
        || !bo_buffer_append(out, ",\n  \"reallocations\": ")
        || !bo_buffer_append_size(out, result->reallocations)
        || !bo_buffer_append(out, ",\n  \"entries\": ")
        || !render_entries_json(out, result) || !bo_buffer_append(out, "\n}\n")) {
        return false;
    }
    return true;
}
