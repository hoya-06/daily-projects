/*
 * Day 8 — double-ended queue with two interchangeable backends (C11),
 * implementation.
 *
 * Sections:
 *   1. growable byte buffer
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns
 *   5. the two backends: circular array and doubly linked list
 *   6. the engine: running a program and collecting outputs and statistics
 *   7. stats, contents and JSON renderers
 */
#include "dequeops.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer ------------------------------------------------- */

void dq_buffer_init(dq_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void dq_buffer_free(dq_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(dq_buffer *buffer, size_t extra)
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

bool dq_buffer_append_n(dq_buffer *buffer, const char *text, size_t length)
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

bool dq_buffer_append(dq_buffer *buffer, const char *text)
{
    return dq_buffer_append_n(buffer, text, strlen(text));
}

bool dq_buffer_append_char(dq_buffer *buffer, char c)
{
    return dq_buffer_append_n(buffer, &c, 1);
}

bool dq_buffer_append_size(dq_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return dq_buffer_append_n(buffer, digits, (size_t)written);
}

static char *duplicate_string(const char *text)
{
    size_t length = strlen(text);
    char *copy = malloc(length + 1);
    if (copy != NULL) {
        memcpy(copy, text, length + 1);
    }
    return copy;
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
                          char *message, size_t message_len)
{
    size_t index = 0;
    while (index < length) {
        size_t width = 0;
        if (!utf8_sequence(bytes, length, index, &width)) {
            snprintf(message, message_len, "'%s' is not valid UTF-8 (byte offset %zu).", name,
                     index);
            return false;
        }
        index += width;
    }
    return true;
}

/* 3. Source reading and line splitting ------------------------------------ */

bool dq_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          dq_source *source, char *message, size_t message_len)
{
    memset(source, 0, sizeof *source);
    if (!validate_utf8(bytes, length, name, message, message_len)) {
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
        snprintf(message, message_len, "out of memory while reading '%s'.", name);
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
        dq_source_free(source);
        snprintf(message, message_len, "out of memory while splitting '%s'.", name);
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

bool dq_read_source(const char *path, FILE *stdin_stream, dq_source *source, char *message,
                    size_t message_len)
{
    memset(source, 0, sizeof *source);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        dq_buffer buffer;
        dq_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!dq_buffer_append_n(&buffer, chunk, got)) {
                dq_buffer_free(&buffer);
                snprintf(message, message_len, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            dq_buffer_free(&buffer);
            snprintf(message, message_len, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = dq_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, message, message_len);
        dq_buffer_free(&buffer);
        return ok;
    }

    FILE *handle = fopen(path, "rb");
    if (handle == NULL) {
        snprintf(message, message_len, "cannot read '%s': %s", path, strerror(errno));
        return false;
    }

    dq_buffer buffer;
    dq_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!dq_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            dq_buffer_free(&buffer);
            snprintf(message, message_len, "out of memory while reading '%s'.", path);
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        dq_buffer_free(&buffer);
        snprintf(message, message_len, "cannot read '%s': %s", path, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = dq_source_from_bytes(bytes, length, path, source, message, message_len);
    dq_buffer_free(&buffer);
    return ok;
}

void dq_source_free(dq_source *source)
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
static size_t column_at(const dq_slice *line, size_t offset)
{
    return count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const dq_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

typedef struct {
    const char *name;
    int arity;
    dq_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"push_front", 1, DQ_PUSH_FRONT}, {"push_back", 1, DQ_PUSH_BACK},
    {"pop_front", 0, DQ_POP_FRONT},   {"pop_back", 0, DQ_POP_BACK},
    {"peek_front", 0, DQ_PEEK_FRONT}, {"peek_back", 0, DQ_PEEK_BACK},
    {"get", 1, DQ_GET},               {"size", 0, DQ_SIZE},
    {"empty", 0, DQ_EMPTY},           {"clear", 0, DQ_CLEAR},
    {"dump", 0, DQ_DUMP},
};

static const command_info *find_command(const dq_slice *slice)
{
    size_t count = sizeof COMMANDS / sizeof COMMANDS[0];
    for (size_t index = 0; index < count; index++) {
        if (slice_equals(slice, COMMANDS[index].name)) {
            return &COMMANDS[index];
        }
    }
    return NULL;
}

static bool parse_index(const dq_slice *token, const dq_source *source, size_t line_number,
                        size_t column, size_t *out, char *message, size_t message_len)
{
    bool valid = token->len > 0;
    size_t number = 0;
    for (size_t index = 0; index < token->len && valid; index++) {
        char c = token->ptr[index];
        if (c < '0' || c > '9') {
            valid = false;
        } else {
            number = number * 10 + (size_t)(c - '0');
            if (number > DQ_MAX_INDEX) {
                valid = false;
            }
        }
    }
    if (!valid) {
        snprintf(message, message_len, "%s: line %zu, column %zu: invalid index '%.*s': "
                                       "expected a non-negative integer.",
                 source->name, line_number, column, (int)token->len, token->ptr);
        return false;
    }
    *out = number;
    return true;
}

typedef struct {
    dq_slice slice;
    size_t start; /* byte offset within the line */
} token;

/* Collects at most two tokens after `start`; `count` reports the found number. */
static size_t scan_tokens(const dq_slice *line, size_t start, token *first, token *second)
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
        size_t token_start = index;
        while (index < line->len && !is_blank(line->ptr[index])) {
            index++;
        }
        dq_slice slice = {line->ptr + token_start, index - token_start};
        if (found == 0) {
            first->slice = slice;
            first->start = token_start;
            found = 1;
        } else {
            second->slice = slice;
            second->start = token_start;
            return 2;
        }
    }
}

static bool parse_line(const dq_source *source, const dq_slice *line, size_t line_number,
                       dq_op *out, bool *has_op, char *message, size_t message_len)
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
    dq_slice command = {line->ptr + command_start, index - command_start};
    size_t command_column = column_at(line, command_start);

    const command_info *info = find_command(&command);
    if (info == NULL) {
        snprintf(message, message_len,
                 "%s: line %zu, column %zu: unknown command '%.*s'.", source->name,
                 line_number, command_column, (int)command.len, command.ptr);
        return false;
    }

    token first;
    token second;
    memset(&first, 0, sizeof first);
    memset(&second, 0, sizeof second);
    size_t token_count = scan_tokens(line, index, &first, &second);

    *has_op = true;
    memset(out, 0, sizeof *out);
    out->kind = info->kind;
    out->line = line_number;
    out->column = command_column;

    if (info->arity == 0) {
        if (token_count > 0) {
            snprintf(message, message_len, "%s: line %zu, column %zu: unexpected argument "
                                           "'%.*s'.",
                     source->name, line_number, column_at(line, first.start), (int)first.slice.len,
                     first.slice.ptr);
            return false;
        }
        return true;
    }

    if (token_count == 0) {
        size_t column = command_column + count_code_points(command.ptr, command.len);
        snprintf(message, message_len, "%s: line %zu, column %zu: %s requires an argument.",
                 source->name, line_number, column, info->name);
        return false;
    }
    if (token_count > 1) {
        snprintf(message, message_len, "%s: line %zu, column %zu: unexpected argument '%.*s'.",
                 source->name, line_number, column_at(line, second.start),
                 (int)second.slice.len, second.slice.ptr);
        return false;
    }
    if (info->kind == DQ_GET) {
        size_t argument_column = column_at(line, first.start);
        if (!parse_index(&first.slice, source, line_number, argument_column, &out->index,
                         message, message_len)) {
            return false;
        }
        return true;
    }
    out->value = first.slice;
    return true;
}

bool dq_parse_source(const dq_source *source, dq_program *program, char *message,
                     size_t message_len)
{
    memset(program, 0, sizeof *program);
    if (source->line_count == 0) {
        return true;
    }
    program->ops = calloc(source->line_count, sizeof *program->ops);
    if (program->ops == NULL) {
        snprintf(message, message_len, "out of memory while parsing '%s'.", source->name);
        return false;
    }
    size_t count = 0;
    for (size_t number = 0; number < source->line_count; number++) {
        dq_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[number], number + 1, &op, &has_op, message,
                        message_len)) {
            dq_program_free(program);
            return false;
        }
        if (has_op) {
            program->ops[count++] = op;
        }
    }
    program->count = count;
    return true;
}

void dq_program_free(dq_program *program)
{
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. Deque backends ------------------------------------------------------- */

bool dq_deque_init(dq_deque *deque, const char *backend, bool bounded, size_t limit,
                   char *message, size_t message_len)
{
    memset(deque, 0, sizeof *deque);
    deque->bounded = bounded;
    deque->limit = bounded ? limit : 0;
    if (strcmp(backend, "array") == 0) {
        deque->backend = "array";
        deque->capacity = bounded && limit < DQ_INITIAL_CAPACITY ? limit : DQ_INITIAL_CAPACITY;
        deque->slots = calloc(deque->capacity, sizeof *deque->slots);
        if (deque->slots == NULL) {
            snprintf(message, message_len, "out of memory while creating the deque.");
            return false;
        }
        return true;
    }
    if (strcmp(backend, "list") == 0) {
        deque->backend = "list";
        return true;
    }
    snprintf(message, message_len, "unknown backend '%s'", backend);
    return false;
}

void dq_deque_free(dq_deque *deque)
{
    free(deque->slots);
    dq_node *node = deque->list_head;
    while (node != NULL) {
        dq_node *following = node->next;
        free(node);
        node = following;
    }
    memset(deque, 0, sizeof *deque);
}

static bool array_grow(dq_deque *deque, char *message, size_t message_len)
{
    size_t doubled = deque->capacity * 2;
    size_t new_capacity = deque->bounded && doubled > deque->limit ? deque->limit : doubled;
    dq_slice *slots = malloc(new_capacity * sizeof *slots);
    if (slots == NULL) {
        snprintf(message, message_len, "out of memory while growing the deque.");
        return false;
    }
    for (size_t offset = 0; offset < deque->size; offset++) {
        slots[offset] = deque->slots[(deque->head + offset) % deque->capacity];
    }
    free(deque->slots);
    deque->slots = slots;
    deque->capacity = new_capacity;
    deque->head = 0;
    deque->reallocations++;
    return true;
}

static bool ensure_room(dq_deque *deque, const char *command, char *message,
                        size_t message_len)
{
    if (deque->bounded && deque->size == deque->limit) {
        snprintf(message, message_len, "%s exceeds the capacity of %zu.", command,
                 deque->limit);
        return false;
    }
    if (strcmp(deque->backend, "array") == 0 && deque->size == deque->capacity) {
        return array_grow(deque, message, message_len);
    }
    return true;
}

static bool require_element(const dq_deque *deque, const char *command, char *message,
                            size_t message_len)
{
    if (deque->size == 0) {
        snprintf(message, message_len, "%s on an empty deque.", command);
        return false;
    }
    return true;
}

bool dq_push_front(dq_deque *deque, dq_slice value, char *message, size_t message_len)
{
    if (!ensure_room(deque, "push_front", message, message_len)) {
        return false;
    }
    if (strcmp(deque->backend, "array") == 0) {
        deque->head = (deque->head + deque->capacity - 1) % deque->capacity;
        deque->slots[deque->head] = value;
    } else {
        dq_node *node = malloc(sizeof *node);
        if (node == NULL) {
            snprintf(message, message_len, "out of memory while adding a node.");
            return false;
        }
        node->value = value;
        node->prev = NULL;
        node->next = deque->list_head;
        if (deque->list_head != NULL) {
            deque->list_head->prev = node;
        } else {
            deque->list_tail = node;
        }
        deque->list_head = node;
    }
    deque->size++;
    return true;
}

bool dq_push_back(dq_deque *deque, dq_slice value, char *message, size_t message_len)
{
    if (!ensure_room(deque, "push_back", message, message_len)) {
        return false;
    }
    if (strcmp(deque->backend, "array") == 0) {
        deque->slots[(deque->head + deque->size) % deque->capacity] = value;
    } else {
        dq_node *node = malloc(sizeof *node);
        if (node == NULL) {
            snprintf(message, message_len, "out of memory while adding a node.");
            return false;
        }
        node->value = value;
        node->prev = deque->list_tail;
        node->next = NULL;
        if (deque->list_tail != NULL) {
            deque->list_tail->next = node;
        } else {
            deque->list_head = node;
        }
        deque->list_tail = node;
    }
    deque->size++;
    return true;
}

bool dq_pop_front(dq_deque *deque, dq_slice *out, char *message, size_t message_len)
{
    if (!require_element(deque, "pop_front", message, message_len)) {
        return false;
    }
    if (strcmp(deque->backend, "array") == 0) {
        *out = deque->slots[deque->head];
        deque->head = (deque->head + 1) % deque->capacity;
    } else {
        dq_node *node = deque->list_head;
        *out = node->value;
        deque->list_head = node->next;
        if (deque->list_head != NULL) {
            deque->list_head->prev = NULL;
        } else {
            deque->list_tail = NULL;
        }
        free(node);
    }
    deque->size--;
    return true;
}

bool dq_pop_back(dq_deque *deque, dq_slice *out, char *message, size_t message_len)
{
    if (!require_element(deque, "pop_back", message, message_len)) {
        return false;
    }
    if (strcmp(deque->backend, "array") == 0) {
        size_t index = (deque->head + deque->size - 1) % deque->capacity;
        *out = deque->slots[index];
    } else {
        dq_node *node = deque->list_tail;
        *out = node->value;
        deque->list_tail = node->prev;
        if (deque->list_tail != NULL) {
            deque->list_tail->next = NULL;
        } else {
            deque->list_head = NULL;
        }
        free(node);
    }
    deque->size--;
    return true;
}

bool dq_peek_front(const dq_deque *deque, dq_slice *out, char *message, size_t message_len)
{
    if (!require_element(deque, "peek_front", message, message_len)) {
        return false;
    }
    if (strcmp(deque->backend, "array") == 0) {
        *out = deque->slots[deque->head];
    } else {
        *out = deque->list_head->value;
    }
    return true;
}

bool dq_peek_back(const dq_deque *deque, dq_slice *out, char *message, size_t message_len)
{
    if (!require_element(deque, "peek_back", message, message_len)) {
        return false;
    }
    if (strcmp(deque->backend, "array") == 0) {
        *out = deque->slots[(deque->head + deque->size - 1) % deque->capacity];
    } else {
        *out = deque->list_tail->value;
    }
    return true;
}

bool dq_get(const dq_deque *deque, size_t index, dq_slice *out, char *message,
            size_t message_len)
{
    if (index >= deque->size) {
        snprintf(message, message_len, "index %zu is out of range for size %zu.", index,
                 deque->size);
        return false;
    }
    if (strcmp(deque->backend, "array") == 0) {
        *out = deque->slots[(deque->head + index) % deque->capacity];
        return true;
    }
    /* Walk from the nearer end: at most size / 2 steps either way. */
    if (index < deque->size - 1 - index) {
        const dq_node *node = deque->list_head;
        for (size_t step = 0; step < index; step++) {
            node = node->next;
        }
        *out = node->value;
    } else {
        const dq_node *node = deque->list_tail;
        for (size_t step = 0; step < deque->size - 1 - index; step++) {
            node = node->prev;
        }
        *out = node->value;
    }
    return true;
}

bool dq_clear(dq_deque *deque, char *message, size_t message_len)
{
    (void)message;
    (void)message_len;
    if (strcmp(deque->backend, "array") == 0) {
        memset(deque->slots, 0, deque->capacity * sizeof *deque->slots);
        deque->head = 0;
    } else {
        dq_node *node = deque->list_head;
        while (node != NULL) {
            dq_node *following = node->next;
            free(node);
            node = following;
        }
        deque->list_head = NULL;
        deque->list_tail = NULL;
    }
    deque->size = 0;
    return true;
}

bool dq_deque_join(const dq_deque *deque, dq_buffer *out)
{
    if (strcmp(deque->backend, "array") == 0) {
        for (size_t offset = 0; offset < deque->size; offset++) {
            if (offset > 0 && !dq_buffer_append(out, ", ")) {
                return false;
            }
            dq_slice value = deque->slots[(deque->head + offset) % deque->capacity];
            if (!dq_buffer_append_n(out, value.ptr, value.len)) {
                return false;
            }
        }
        return true;
    }
    size_t offset = 0;
    for (const dq_node *node = deque->list_head; node != NULL; node = node->next) {
        if (offset > 0 && !dq_buffer_append(out, ", ")) {
            return false;
        }
        if (!dq_buffer_append_n(out, node->value.ptr, node->value.len)) {
            return false;
        }
        offset++;
    }
    return true;
}

/* 6. Engine --------------------------------------------------------------- */

bool dq_execute(const dq_source *source, const dq_program *program, const char *backend,
                bool bounded, size_t limit, dq_result *result, char *message,
                size_t message_len)
{
    memset(result, 0, sizeof *result);
    dq_buffer_init(&result->output);

    dq_deque deque;
    char reason[256];
    reason[0] = '\0';
    if (!dq_deque_init(&deque, backend, bounded, limit, reason, sizeof reason)) {
        snprintf(message, message_len, "%s", reason);
        return false;
    }

    size_t operations = 0;
    size_t pushes = 0;
    size_t pops = 0;
    size_t peak_size = 0;

    for (size_t index = 0; index < program->count; index++) {
        const dq_op *op = &program->ops[index];
        dq_slice value = {NULL, 0};
        bool ok = true;
        bool printed = false;

        switch (op->kind) {
        case DQ_PUSH_FRONT:
            ok = dq_push_front(&deque, op->value, reason, sizeof reason);
            if (ok) {
                pushes++;
            }
            break;
        case DQ_PUSH_BACK:
            ok = dq_push_back(&deque, op->value, reason, sizeof reason);
            if (ok) {
                pushes++;
            }
            break;
        case DQ_POP_FRONT:
            ok = dq_pop_front(&deque, &value, reason, sizeof reason);
            if (ok) {
                pops++;
                printed = true;
            }
            break;
        case DQ_POP_BACK:
            ok = dq_pop_back(&deque, &value, reason, sizeof reason);
            if (ok) {
                pops++;
                printed = true;
            }
            break;
        case DQ_PEEK_FRONT:
            ok = dq_peek_front(&deque, &value, reason, sizeof reason);
            printed = ok;
            break;
        case DQ_PEEK_BACK:
            ok = dq_peek_back(&deque, &value, reason, sizeof reason);
            printed = ok;
            break;
        case DQ_GET:
            ok = dq_get(&deque, op->index, &value, reason, sizeof reason);
            printed = ok;
            break;
        case DQ_SIZE:
            if (!dq_buffer_append_size(&result->output, deque.size)) {
                ok = false;
                snprintf(reason, sizeof reason, "out of memory while formatting the output.");
            } else if (!dq_buffer_append_char(&result->output, '\n')) {
                ok = false;
                snprintf(reason, sizeof reason, "out of memory while formatting the output.");
            }
            break;
        case DQ_EMPTY:
            if (!dq_buffer_append(&result->output, deque.size == 0 ? "true\n" : "false\n")) {
                ok = false;
                snprintf(reason, sizeof reason, "out of memory while formatting the output.");
            }
            break;
        case DQ_CLEAR:
            ok = dq_clear(&deque, reason, sizeof reason);
            break;
        case DQ_DUMP:
            if (!dq_buffer_append_char(&result->output, '[')
                || !dq_deque_join(&deque, &result->output)
                || !dq_buffer_append(&result->output, "]\n")) {
                ok = false;
                snprintf(reason, sizeof reason, "out of memory while formatting the output.");
            }
            break;
        }

        if (!ok) {
            snprintf(message, message_len, "%s: line %zu, column %zu: %s", source->name,
                     op->line, op->column, reason);
            dq_deque_free(&deque);
            dq_buffer_free(&result->output);
            memset(&result->output, 0, sizeof result->output);
            return false;
        }
        if (printed) {
            if (!dq_buffer_append_n(&result->output, value.ptr, value.len)
                || !dq_buffer_append_char(&result->output, '\n')) {
                snprintf(message, message_len, "%s: line %zu, column %zu: out of memory "
                                               "while formatting the output.",
                         source->name, op->line, op->column);
                dq_deque_free(&deque);
                dq_buffer_free(&result->output);
                memset(&result->output, 0, sizeof result->output);
                return false;
            }
        }

        operations++;
        if (deque.size > peak_size) {
            peak_size = deque.size;
        }
    }

    result->backend = deque.backend;
    result->has_capacity = strcmp(deque.backend, "array") == 0;
    result->capacity = deque.capacity;
    result->bounded = deque.bounded;
    result->limit = deque.limit;
    result->size = deque.size;
    result->peak_size = peak_size;
    result->operations = operations;
    result->pushes = pushes;
    result->pops = pops;
    result->reallocations = deque.reallocations;
    result->has_nodes = strcmp(deque.backend, "list") == 0;
    result->nodes = deque.size;

    result->content_count = deque.size;
    if (deque.size > 0) {
        result->contents = malloc(deque.size * sizeof *result->contents);
        if (result->contents == NULL) {
            snprintf(message, message_len, "out of memory while collecting the contents.");
            result->content_count = 0;
            dq_deque_free(&deque);
            dq_buffer_free(&result->output);
            memset(&result->output, 0, sizeof result->output);
            return false;
        }
        if (strcmp(deque.backend, "array") == 0) {
            for (size_t offset = 0; offset < deque.size; offset++) {
                result->contents[offset] =
                    deque.slots[(deque.head + offset) % deque.capacity];
            }
        } else {
            size_t offset = 0;
            for (const dq_node *node = deque.list_head; node != NULL; node = node->next) {
                result->contents[offset++] = node->value;
            }
        }
    }

    dq_deque_free(&deque);
    return true;
}

void dq_result_free(dq_result *result)
{
    dq_buffer_free(&result->output);
    free(result->contents);
    memset(result, 0, sizeof *result);
}

/* 7. Renderers ------------------------------------------------------------ */

bool dq_json_quote(dq_buffer *out, const char *text, size_t length)
{
    if (!dq_buffer_append_char(out, '"')) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        unsigned char c = (unsigned char)text[index];
        bool ok;
        switch (c) {
        case '"':
            ok = dq_buffer_append(out, "\\\"");
            break;
        case '\\':
            ok = dq_buffer_append(out, "\\\\");
            break;
        case '\n':
            ok = dq_buffer_append(out, "\\n");
            break;
        case '\r':
            ok = dq_buffer_append(out, "\\r");
            break;
        case '\t':
            ok = dq_buffer_append(out, "\\t");
            break;
        case '\b':
            ok = dq_buffer_append(out, "\\b");
            break;
        case '\f':
            ok = dq_buffer_append(out, "\\f");
            break;
        default:
            if (c < 0x20) {
                char escaped[8];
                snprintf(escaped, sizeof escaped, "\\u%04x", (int)c);
                ok = dq_buffer_append(out, escaped);
            } else {
                ok = dq_buffer_append_char(out, (char)c);
            }
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return dq_buffer_append_char(out, '"');
}

static bool stats_row(dq_buffer *out, const char *key, const char *value)
{
    if (!dq_buffer_append(out, key)) {
        return false;
    }
    size_t width = count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 14; pad++) {
        if (!dq_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return dq_buffer_append(out, "  ") && dq_buffer_append(out, value)
           && dq_buffer_append_char(out, '\n');
}

static bool stats_row_size(dq_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

bool dq_render_contents(const dq_result *result, dq_buffer *out)
{
    if (!dq_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < result->content_count; index++) {
        if (index > 0 && !dq_buffer_append(out, ", ")) {
            return false;
        }
        if (!dq_buffer_append_n(out, result->contents[index].ptr,
                                result->contents[index].len)) {
            return false;
        }
    }
    return dq_buffer_append_char(out, ']');
}

bool dq_render_stats(const dq_result *result, dq_buffer *out)
{
    char digits[32];
    if (!stats_row(out, "backend", result->backend)) {
        return false;
    }
    if (result->has_capacity) {
        snprintf(digits, sizeof digits, "%zu", result->capacity);
        if (!stats_row(out, "capacity", digits)) {
            return false;
        }
    } else if (!stats_row(out, "capacity", "-")) {
        return false;
    }
    if (result->bounded) {
        snprintf(digits, sizeof digits, "%zu", result->limit);
        if (!stats_row(out, "limit", digits)) {
            return false;
        }
    } else if (!stats_row(out, "limit", "none")) {
        return false;
    }
    if (!stats_row_size(out, "size", result->size)
        || !stats_row_size(out, "peakSize", result->peak_size)
        || !stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "pushes", result->pushes)
        || !stats_row_size(out, "pops", result->pops)
        || !stats_row_size(out, "reallocations", result->reallocations)) {
        return false;
    }
    if (result->has_nodes) {
        if (!stats_row_size(out, "nodes", result->nodes)) {
            return false;
        }
    } else if (!stats_row(out, "nodes", "-")) {
        return false;
    }
    if (!dq_buffer_append(out, "contents        ")
        || !dq_render_contents(result, out)
        || !dq_buffer_append_char(out, '\n')) {
        return false;
    }
    return true;
}

bool dq_render_json(const dq_result *result, dq_buffer *out)
{
    char digits[32];
    if (!dq_buffer_append(out, "{\n  \"backend\": ")
        || !dq_json_quote(out, result->backend, strlen(result->backend))
        || !dq_buffer_append(out, ",\n  \"capacity\": ")) {
        return false;
    }
    if (result->has_capacity) {
        snprintf(digits, sizeof digits, "%zu", result->capacity);
        if (!dq_buffer_append(out, digits)) {
            return false;
        }
    } else if (!dq_buffer_append(out, "null")) {
        return false;
    }
    if (!dq_buffer_append(out, ",\n  \"limit\": ")) {
        return false;
    }
    if (result->bounded) {
        snprintf(digits, sizeof digits, "%zu", result->limit);
        if (!dq_buffer_append(out, digits)) {
            return false;
        }
    } else if (!dq_buffer_append(out, "null")) {
        return false;
    }
    if (!dq_buffer_append(out, ",\n  \"size\": ")
        || !dq_buffer_append_size(out, result->size)
        || !dq_buffer_append(out, ",\n  \"peakSize\": ")
        || !dq_buffer_append_size(out, result->peak_size)
        || !dq_buffer_append(out, ",\n  \"operations\": ")
        || !dq_buffer_append_size(out, result->operations)
        || !dq_buffer_append(out, ",\n  \"pushes\": ")
        || !dq_buffer_append_size(out, result->pushes)
        || !dq_buffer_append(out, ",\n  \"pops\": ")
        || !dq_buffer_append_size(out, result->pops)
        || !dq_buffer_append(out, ",\n  \"reallocations\": ")
        || !dq_buffer_append_size(out, result->reallocations)
        || !dq_buffer_append(out, ",\n  \"nodes\": ")) {
        return false;
    }
    if (result->has_nodes) {
        if (!dq_buffer_append_size(out, result->nodes)) {
            return false;
        }
    } else if (!dq_buffer_append(out, "null")) {
        return false;
    }
    if (!dq_buffer_append(out, ",\n  \"contents\": ")) {
        return false;
    }
    if (result->content_count == 0) {
        if (!dq_buffer_append(out, "[]\n}\n")) {
            return false;
        }
        return true;
    }
    if (!dq_buffer_append(out, "[\n")) {
        return false;
    }
    for (size_t index = 0; index < result->content_count; index++) {
        if (!dq_buffer_append(out, "    ")
            || !dq_json_quote(out, result->contents[index].ptr, result->contents[index].len)) {
            return false;
        }
        if (index + 1 < result->content_count && !dq_buffer_append_char(out, ',')) {
            return false;
        }
        if (!dq_buffer_append_char(out, '\n')) {
            return false;
        }
    }
    return dq_buffer_append(out, "  ]\n}\n");
}
