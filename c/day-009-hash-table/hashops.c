/*
 * Day 9 — hash table from scratch with two interchangeable collision
 * strategies (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns
 *   5. FNV-1a 64-bit hashing
 *   6. the two strategies: separate chaining and linear probing with tombstones
 *   7. the engine: running a program and collecting outputs and statistics
 *   8. stats and JSON renderers
 */
#include "hashops.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* Slot states of the open-addressing table. */
#define SLOT_EMPTY 0
#define SLOT_OCCUPIED 1
#define SLOT_TOMBSTONE 2

/* 1. Growable byte buffer ------------------------------------------------- */

void ho_buffer_init(ho_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void ho_buffer_free(ho_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(ho_buffer *buffer, size_t extra)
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

bool ho_buffer_append_n(ho_buffer *buffer, const char *text, size_t length)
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

bool ho_buffer_append(ho_buffer *buffer, const char *text)
{
    return ho_buffer_append_n(buffer, text, strlen(text));
}

bool ho_buffer_append_char(ho_buffer *buffer, char c)
{
    return ho_buffer_append_n(buffer, &c, 1);
}

bool ho_buffer_append_size(ho_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return ho_buffer_append_n(buffer, digits, (size_t)written);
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

bool ho_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          ho_source *source, char *message, size_t message_len)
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
        ho_source_free(source);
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

bool ho_read_source(const char *path, FILE *stdin_stream, ho_source *source, char *message,
                    size_t message_len)
{
    memset(source, 0, sizeof *source);
    const char *name = path;
    unsigned char *bytes = NULL;
    size_t length = 0;

    if (strcmp(path, "-") == 0) {
        name = "<stdin>";
        ho_buffer buffer;
        ho_buffer_init(&buffer);
        char chunk[4096];
        size_t got;
        while ((got = fread(chunk, 1, sizeof chunk, stdin_stream)) > 0) {
            if (!ho_buffer_append_n(&buffer, chunk, got)) {
                ho_buffer_free(&buffer);
                snprintf(message, message_len, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            ho_buffer_free(&buffer);
            snprintf(message, message_len, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = ho_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, message, message_len);
        ho_buffer_free(&buffer);
        return ok;
    }

    FILE *handle = fopen(path, "rb");
    if (handle == NULL) {
        snprintf(message, message_len, "cannot read '%s': %s", path, strerror(errno));
        return false;
    }

    ho_buffer buffer;
    ho_buffer_init(&buffer);
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, handle)) > 0) {
        if (!ho_buffer_append_n(&buffer, chunk, got)) {
            fclose(handle);
            ho_buffer_free(&buffer);
            snprintf(message, message_len, "out of memory while reading '%s'.", path);
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        ho_buffer_free(&buffer);
        snprintf(message, message_len, "cannot read '%s': %s", path, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = ho_source_from_bytes(bytes, length, path, source, message, message_len);
    ho_buffer_free(&buffer);
    return ok;
}

void ho_source_free(ho_source *source)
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
static size_t column_at(const ho_slice *line, size_t offset)
{
    return count_code_points(line->ptr, offset) + 1;
}

static bool slice_equals(const ho_slice *slice, const char *text)
{
    size_t length = strlen(text);
    return slice->len == length && memcmp(slice->ptr, text, length) == 0;
}

static bool slice_equal(const ho_slice *left, const ho_slice *right)
{
    return left->len == right->len
           && (left->len == 0 || memcmp(left->ptr, right->ptr, left->len) == 0);
}

typedef struct {
    const char *name;
    int arity;
    ho_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"put", 2, HO_PUT},       {"get", 1, HO_GET},       {"delete", 1, HO_DELETE},
    {"has", 1, HO_HAS},       {"hash", 1, HO_HASH},     {"size", 0, HO_SIZE},
    {"empty", 0, HO_EMPTY},   {"clear", 0, HO_CLEAR},   {"keys", 0, HO_KEYS},
    {"load", 0, HO_LOAD},     {"dump", 0, HO_DUMP},
};

static const command_info *find_command(const ho_slice *slice)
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
    ho_slice slice;
    size_t start; /* byte offset within the line */
} token;

/* Collects at most three tokens after `start`; returns how many were found. */
static size_t scan_tokens(const ho_slice *line, size_t start, token *tokens)
{
    size_t index = start;
    size_t found = 0;
    while (found < 3) {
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

static bool parse_line(const ho_source *source, const ho_slice *line, size_t line_number,
                       ho_op *out, bool *has_op, char *message, size_t message_len)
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
    ho_slice command = {line->ptr + command_start, index - command_start};
    size_t command_column = column_at(line, command_start);

    const command_info *info = find_command(&command);
    if (info == NULL) {
        snprintf(message, message_len,
                 "%s: line %zu, column %zu: unknown command '%.*s'.", source->name,
                 line_number, command_column, (int)command.len, command.ptr);
        return false;
    }

    token tokens[3];
    memset(tokens, 0, sizeof tokens);
    size_t token_count = scan_tokens(line, index, tokens);

    if (token_count < (size_t)info->arity) {
        size_t column = command_column + count_code_points(command.ptr, command.len);
        if (info->arity == 2) {
            snprintf(message, message_len,
                     "%s: line %zu, column %zu: %s requires two arguments.", source->name,
                     line_number, column, info->name);
        } else {
            snprintf(message, message_len,
                     "%s: line %zu, column %zu: %s requires an argument.", source->name,
                     line_number, column, info->name);
        }
        return false;
    }
    if (token_count > (size_t)info->arity) {
        const token *extra = &tokens[info->arity];
        snprintf(message, message_len, "%s: line %zu, column %zu: unexpected argument '%.*s'.",
                 source->name, line_number, column_at(line, extra->start),
                 (int)extra->slice.len, extra->slice.ptr);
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

bool ho_parse_source(const ho_source *source, ho_program *program, char *message,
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
        ho_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[number], number + 1, &op, &has_op, message,
                        message_len)) {
            ho_program_free(program);
            return false;
        }
        if (has_op) {
            program->ops[count++] = op;
        }
    }
    program->count = count;
    return true;
}

void ho_program_free(ho_program *program)
{
    free(program->ops);
    program->ops = NULL;
    program->count = 0;
}

/* 5. FNV-1a 64-bit hashing ------------------------------------------------ */

uint64_t ho_fnv1a64(const char *bytes, size_t len)
{
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (size_t index = 0; index < len; index++) {
        hash ^= (uint64_t)(unsigned char)bytes[index];
        hash *= UINT64_C(0x100000001b3);
    }
    return hash;
}

void ho_format_hash(uint64_t hash, char out[17])
{
    static const char digits[] = "0123456789abcdef";
    for (int index = 15; index >= 0; index--) {
        out[index] = digits[hash & 0xFU];
        hash >>= 4;
    }
    out[16] = '\0';
}

/* 6. The two strategies --------------------------------------------------- */

bool ho_table_init(ho_table *table, ho_strategy strategy, size_t initial_capacity, char *message,
                   size_t message_len)
{
    memset(table, 0, sizeof *table);
    table->strategy = strategy;
    table->capacity = initial_capacity;
    if (strategy == HO_STRATEGY_CHAINING) {
        table->buckets = calloc(initial_capacity, sizeof *table->buckets);
        if (table->buckets == NULL) {
            snprintf(message, message_len, "out of memory while creating the table.");
            return false;
        }
        return true;
    }
    table->states = calloc(initial_capacity, sizeof *table->states);
    table->slots = calloc(initial_capacity, sizeof *table->slots);
    if (table->states == NULL || table->slots == NULL) {
        free(table->states);
        free(table->slots);
        memset(table, 0, sizeof *table);
        snprintf(message, message_len, "out of memory while creating the table.");
        return false;
    }
    return true;
}

void ho_table_free(ho_table *table)
{
    if (table->buckets != NULL) {
        for (size_t index = 0; index < table->capacity; index++) {
            ho_node *node = table->buckets[index];
            while (node != NULL) {
                ho_node *following = node->next;
                free(node);
                node = following;
            }
        }
        free(table->buckets);
    }
    free(table->states);
    free(table->slots);
    memset(table, 0, sizeof *table);
}

static bool capacity_error(char *message, size_t message_len)
{
    snprintf(message, message_len, "table exceeds the maximum capacity of %zu.",
             HO_MAX_CAPACITY);
    return false;
}

/* -- separate chaining ---------------------------------------------------- */

static bool chaining_grow(ho_table *table, char *message, size_t message_len)
{
    size_t new_capacity = table->capacity * 2;
    ho_node **grown = calloc(new_capacity, sizeof *grown);
    if (grown == NULL) {
        snprintf(message, message_len, "out of memory while growing the table.");
        return false;
    }
    for (size_t index = 0; index < table->capacity; index++) {
        ho_node *node = table->buckets[index];
        while (node != NULL) {
            ho_node *following = node->next;
            size_t target = (size_t)(node->hash & (uint64_t)(new_capacity - 1));
            node->next = grown[target];
            grown[target] = node;
            node = following;
        }
    }
    free(table->buckets);
    table->buckets = grown;
    table->capacity = new_capacity;
    table->resizes++;
    for (size_t index = 0; index < new_capacity; index++) {
        size_t length = 0;
        for (ho_node *node = table->buckets[index]; node != NULL; node = node->next) {
            length++;
        }
        if (length > table->max_chain) {
            table->max_chain = length;
        }
    }
    return true;
}

static bool chaining_put(ho_table *table, ho_slice key, ho_slice value, bool *replaced,
                         char *message, size_t message_len)
{
    uint64_t hash = ho_fnv1a64(key.ptr, key.len);
    size_t index = (size_t)(hash & (uint64_t)(table->capacity - 1));
    size_t examined = 0;
    for (ho_node *node = table->buckets[index]; node != NULL; node = node->next) {
        examined++;
        if (slice_equal(&node->key, &key)) {
            table->probes += examined;
            node->value = value;
            *replaced = true;
            return true;
        }
    }
    table->probes += examined;
    if ((table->size + 1) * 4 > table->capacity * 3) {
        if (table->capacity >= HO_MAX_CAPACITY) {
            return capacity_error(message, message_len);
        }
        if (!chaining_grow(table, message, message_len)) {
            return false;
        }
        index = (size_t)(hash & (uint64_t)(table->capacity - 1));
    }
    if (table->buckets[index] != NULL) {
        table->collisions++;
    }
    ho_node *node = malloc(sizeof *node);
    if (node == NULL) {
        snprintf(message, message_len, "out of memory while adding an entry.");
        return false;
    }
    node->key = key;
    node->value = value;
    node->hash = hash;
    node->next = table->buckets[index];
    table->buckets[index] = node;
    table->size++;
    size_t length = 0;
    for (ho_node *current = table->buckets[index]; current != NULL; current = current->next) {
        length++;
    }
    if (length > table->max_chain) {
        table->max_chain = length;
    }
    *replaced = false;
    return true;
}

static bool chaining_get(ho_table *table, ho_slice key, ho_slice *out, char *message,
                         size_t message_len)
{
    uint64_t hash = ho_fnv1a64(key.ptr, key.len);
    size_t index = (size_t)(hash & (uint64_t)(table->capacity - 1));
    size_t examined = 0;
    for (ho_node *node = table->buckets[index]; node != NULL; node = node->next) {
        examined++;
        if (slice_equal(&node->key, &key)) {
            table->probes += examined;
            *out = node->value;
            return true;
        }
    }
    table->probes += examined;
    snprintf(message, message_len, "key '%.*s' not found.", (int)key.len, key.ptr);
    return false;
}

static bool chaining_has(ho_table *table, ho_slice key, bool *out, char *message,
                         size_t message_len)
{
    (void)message;
    (void)message_len;
    uint64_t hash = ho_fnv1a64(key.ptr, key.len);
    size_t index = (size_t)(hash & (uint64_t)(table->capacity - 1));
    size_t examined = 0;
    for (ho_node *node = table->buckets[index]; node != NULL; node = node->next) {
        examined++;
        if (slice_equal(&node->key, &key)) {
            table->probes += examined;
            *out = true;
            return true;
        }
    }
    table->probes += examined;
    *out = false;
    return true;
}

static bool chaining_delete(ho_table *table, ho_slice key, char *message, size_t message_len)
{
    uint64_t hash = ho_fnv1a64(key.ptr, key.len);
    size_t index = (size_t)(hash & (uint64_t)(table->capacity - 1));
    size_t examined = 0;
    ho_node *previous = NULL;
    for (ho_node *node = table->buckets[index]; node != NULL; node = node->next) {
        examined++;
        if (slice_equal(&node->key, &key)) {
            table->probes += examined;
            if (previous == NULL) {
                table->buckets[index] = node->next;
            } else {
                previous->next = node->next;
            }
            free(node);
            table->size--;
            return true;
        }
        previous = node;
    }
    table->probes += examined;
    snprintf(message, message_len, "key '%.*s' not found.", (int)key.len, key.ptr);
    return false;
}

static bool chaining_clear(ho_table *table)
{
    for (size_t index = 0; index < table->capacity; index++) {
        ho_node *node = table->buckets[index];
        while (node != NULL) {
            ho_node *following = node->next;
            free(node);
            node = following;
        }
    }
    memset(table->buckets, 0, table->capacity * sizeof *table->buckets);
    table->size = 0;
    return true;
}

/* -- linear probing with tombstones --------------------------------------- */

static bool probing_grow(ho_table *table, char *message, size_t message_len)
{
    size_t new_capacity = table->capacity * 2;
    unsigned char *new_states = calloc(new_capacity, sizeof *new_states);
    ho_entry *new_slots = calloc(new_capacity, sizeof *new_slots);
    if (new_states == NULL || new_slots == NULL) {
        free(new_states);
        free(new_slots);
        snprintf(message, message_len, "out of memory while growing the table.");
        return false;
    }
    size_t mask = new_capacity - 1;
    for (size_t index = 0; index < table->capacity; index++) {
        if (table->states[index] != SLOT_OCCUPIED) {
            continue;
        }
        uint64_t hash = table->slots[index].hash;
        size_t target = (size_t)(hash & (uint64_t)mask);
        while (new_states[target] == SLOT_OCCUPIED) {
            target = (target + 1) & mask;
        }
        new_states[target] = SLOT_OCCUPIED;
        new_slots[target] = table->slots[index];
    }
    free(table->states);
    free(table->slots);
    table->states = new_states;
    table->slots = new_slots;
    table->capacity = new_capacity;
    table->used = table->size;
    table->tombstones = 0;
    table->resizes++;
    return true;
}

/*
 * Probes for key. When not found, *index_out is the slot to insert into: the
 * first tombstone on the probe path, or the empty slot where probing stopped.
 */
static void probing_search(const ho_table *table, ho_slice key, uint64_t hash, bool *found,
                           size_t *index_out, size_t *probes_out)
{
    size_t mask = table->capacity - 1;
    size_t index = (size_t)(hash & (uint64_t)mask);
    size_t count = 0;
    size_t first_tombstone = (size_t)-1;
    for (size_t step = 0; step < table->capacity; step++) {
        count++;
        unsigned char state = table->states[index];
        if (state == SLOT_EMPTY) {
            *found = false;
            *index_out = first_tombstone != (size_t)-1 ? first_tombstone : index;
            *probes_out = count;
            return;
        }
        if (state == SLOT_TOMBSTONE) {
            if (first_tombstone == (size_t)-1) {
                first_tombstone = index;
            }
        } else if (slice_equal(&table->slots[index].key, &key)) {
            *found = true;
            *index_out = index;
            *probes_out = count;
            return;
        }
        index = (index + 1) & mask;
    }
    /* Unreachable while the load invariant keeps EMPTY slots present. */
    *found = false;
    *index_out = first_tombstone != (size_t)-1 ? first_tombstone : 0;
    *probes_out = count;
}

static void record_probes(ho_table *table, size_t count)
{
    table->probes += count;
    if (count > table->max_probe) {
        table->max_probe = count;
    }
}

static bool probing_put(ho_table *table, ho_slice key, ho_slice value, bool *replaced,
                        char *message, size_t message_len)
{
    uint64_t hash = ho_fnv1a64(key.ptr, key.len);
    bool found = false;
    size_t index = 0;
    size_t count = 0;
    probing_search(table, key, hash, &found, &index, &count);
    record_probes(table, count);
    if (found) {
        table->slots[index].value = value;
        *replaced = true;
        return true;
    }
    if ((table->used + 1) * 4 > table->capacity * 3) {
        if (table->capacity >= HO_MAX_CAPACITY) {
            return capacity_error(message, message_len);
        }
        if (!probing_grow(table, message, message_len)) {
            return false;
        }
        probing_search(table, key, hash, &found, &index, &count);
        record_probes(table, count);
    }
    size_t home = (size_t)(hash & (uint64_t)(table->capacity - 1));
    if (table->states[home] == SLOT_OCCUPIED) {
        table->collisions++;
    }
    if (table->states[index] == SLOT_TOMBSTONE) {
        table->tombstones--;
    } else {
        table->used++;
    }
    table->states[index] = SLOT_OCCUPIED;
    table->slots[index].key = key;
    table->slots[index].value = value;
    table->slots[index].hash = hash;
    table->size++;
    *replaced = false;
    return true;
}

static bool probing_get(ho_table *table, ho_slice key, ho_slice *out, char *message,
                        size_t message_len)
{
    uint64_t hash = ho_fnv1a64(key.ptr, key.len);
    bool found = false;
    size_t index = 0;
    size_t count = 0;
    probing_search(table, key, hash, &found, &index, &count);
    record_probes(table, count);
    if (!found) {
        snprintf(message, message_len, "key '%.*s' not found.", (int)key.len, key.ptr);
        return false;
    }
    *out = table->slots[index].value;
    return true;
}

static bool probing_has(ho_table *table, ho_slice key, bool *out, char *message,
                        size_t message_len)
{
    (void)message;
    (void)message_len;
    uint64_t hash = ho_fnv1a64(key.ptr, key.len);
    size_t index = 0;
    size_t count = 0;
    probing_search(table, key, hash, out, &index, &count);
    record_probes(table, count);
    return true;
}

static bool probing_delete(ho_table *table, ho_slice key, char *message, size_t message_len)
{
    uint64_t hash = ho_fnv1a64(key.ptr, key.len);
    bool found = false;
    size_t index = 0;
    size_t count = 0;
    probing_search(table, key, hash, &found, &index, &count);
    record_probes(table, count);
    if (!found) {
        snprintf(message, message_len, "key '%.*s' not found.", (int)key.len, key.ptr);
        return false;
    }
    table->states[index] = SLOT_TOMBSTONE;
    table->slots[index].key.ptr = NULL;
    table->slots[index].key.len = 0;
    table->slots[index].value.ptr = NULL;
    table->slots[index].value.len = 0;
    table->slots[index].hash = 0;
    table->tombstones++;
    table->size--;
    return true;
}

static bool probing_clear(ho_table *table)
{
    memset(table->states, 0, table->capacity * sizeof *table->states);
    memset(table->slots, 0, table->capacity * sizeof *table->slots);
    table->size = 0;
    table->used = 0;
    table->tombstones = 0;
    return true;
}

/* -- table interface ------------------------------------------------------ */

bool ho_table_put(ho_table *table, ho_slice key, ho_slice value, bool *replaced, char *message,
                  size_t message_len)
{
    if (table->strategy == HO_STRATEGY_CHAINING) {
        return chaining_put(table, key, value, replaced, message, message_len);
    }
    return probing_put(table, key, value, replaced, message, message_len);
}

bool ho_table_get(ho_table *table, ho_slice key, ho_slice *out, char *message, size_t message_len)
{
    if (table->strategy == HO_STRATEGY_CHAINING) {
        return chaining_get(table, key, out, message, message_len);
    }
    return probing_get(table, key, out, message, message_len);
}

bool ho_table_has(ho_table *table, ho_slice key, bool *out, char *message, size_t message_len)
{
    if (table->strategy == HO_STRATEGY_CHAINING) {
        return chaining_has(table, key, out, message, message_len);
    }
    return probing_has(table, key, out, message, message_len);
}

bool ho_table_delete(ho_table *table, ho_slice key, char *message, size_t message_len)
{
    if (table->strategy == HO_STRATEGY_CHAINING) {
        return chaining_delete(table, key, message, message_len);
    }
    return probing_delete(table, key, message, message_len);
}

bool ho_table_clear(ho_table *table, char *message, size_t message_len)
{
    (void)message;
    (void)message_len;
    if (table->strategy == HO_STRATEGY_CHAINING) {
        return chaining_clear(table);
    }
    return probing_clear(table);
}

size_t ho_table_buckets_used(const ho_table *table)
{
    if (table->strategy == HO_STRATEGY_PROBING) {
        return table->size;
    }
    size_t used = 0;
    for (size_t index = 0; index < table->capacity; index++) {
        if (table->buckets[index] != NULL) {
            used++;
        }
    }
    return used;
}

size_t ho_load_thousandths(const ho_table *table)
{
    return (table->size * 1000 + table->capacity / 2) / table->capacity;
}

static int compare_entries(const void *left, const void *right)
{
    const ho_entry *a = left;
    const ho_entry *b = right;
    size_t shorter = a->key.len < b->key.len ? a->key.len : b->key.len;
    if (shorter > 0) {
        int cmp = memcmp(a->key.ptr, b->key.ptr, shorter);
        if (cmp != 0) {
            return cmp;
        }
    }
    if (a->key.len < b->key.len) {
        return -1;
    }
    if (a->key.len > b->key.len) {
        return 1;
    }
    return 0;
}

bool ho_table_entries_sorted(const ho_table *table, ho_entry **out, size_t *count,
                             char *message, size_t message_len)
{
    *out = NULL;
    *count = 0;
    if (table->size == 0) {
        return true;
    }
    ho_entry *entries = malloc(table->size * sizeof *entries);
    if (entries == NULL) {
        snprintf(message, message_len, "out of memory while collecting the entries.");
        return false;
    }
    size_t filled = 0;
    if (table->strategy == HO_STRATEGY_CHAINING) {
        for (size_t index = 0; index < table->capacity; index++) {
            for (ho_node *node = table->buckets[index]; node != NULL; node = node->next) {
                entries[filled].key = node->key;
                entries[filled].value = node->value;
                entries[filled].hash = node->hash;
                filled++;
            }
        }
    } else {
        for (size_t index = 0; index < table->capacity; index++) {
            if (table->states[index] == SLOT_OCCUPIED) {
                entries[filled] = table->slots[index];
                filled++;
            }
        }
    }
    qsort(entries, filled, sizeof *entries, compare_entries);
    *out = entries;
    *count = filled;
    return true;
}

bool ho_table_dump(const ho_table *table, ho_buffer *out)
{
    if (table->strategy == HO_STRATEGY_CHAINING) {
        for (size_t index = 0; index < table->capacity; index++) {
            ho_node *node = table->buckets[index];
            if (node == NULL) {
                continue;
            }
            if (!ho_buffer_append_size(out, index) || !ho_buffer_append(out, ": ")) {
                return false;
            }
            bool first = true;
            while (node != NULL) {
                if (!first && !ho_buffer_append(out, " -> ")) {
                    return false;
                }
                if (!ho_buffer_append_n(out, node->key.ptr, node->key.len)
                    || !ho_buffer_append_char(out, '=')
                    || !ho_buffer_append_n(out, node->value.ptr, node->value.len)) {
                    return false;
                }
                first = false;
                node = node->next;
            }
            if (!ho_buffer_append_char(out, '\n')) {
                return false;
            }
        }
        return true;
    }
    for (size_t index = 0; index < table->capacity; index++) {
        unsigned char state = table->states[index];
        if (state == SLOT_OCCUPIED) {
            if (!ho_buffer_append_size(out, index) || !ho_buffer_append(out, ": ")
                || !ho_buffer_append_n(out, table->slots[index].key.ptr,
                                       table->slots[index].key.len)
                || !ho_buffer_append_char(out, '=')
                || !ho_buffer_append_n(out, table->slots[index].value.ptr,
                                       table->slots[index].value.len)
                || !ho_buffer_append_char(out, '\n')) {
                return false;
            }
        } else if (state == SLOT_TOMBSTONE) {
            if (!ho_buffer_append_size(out, index) || !ho_buffer_append(out, ": <tombstone>\n")) {
                return false;
            }
        }
    }
    return true;
}

/* 7. Engine ---------------------------------------------------------------- */

static void format_thousandths(size_t thousandths, char out[32])
{
    snprintf(out, 32, "%zu.%03zu", thousandths / 1000, thousandths % 1000);
}

static bool append_line(ho_buffer *out, const char *text, size_t length)
{
    return ho_buffer_append_n(out, text, length) && ho_buffer_append_char(out, '\n');
}

bool ho_execute(const ho_source *source, const ho_program *program, const char *strategy,
                bool has_capacity, size_t capacity, ho_result *result, char *message,
                size_t message_len)
{
    memset(result, 0, sizeof *result);
    ho_buffer_init(&result->output);

    ho_strategy chosen;
    if (strcmp(strategy, "chaining") == 0) {
        chosen = HO_STRATEGY_CHAINING;
    } else if (strcmp(strategy, "probing") == 0) {
        chosen = HO_STRATEGY_PROBING;
    } else {
        snprintf(message, message_len, "unknown strategy '%s'", strategy);
        return false;
    }

    ho_table table;
    char reason[256];
    reason[0] = '\0';
    if (!ho_table_init(&table, chosen, has_capacity ? capacity : HO_INITIAL_CAPACITY, reason,
                       sizeof reason)) {
        snprintf(message, message_len, "%s", reason);
        return false;
    }

    size_t operations = 0;
    size_t puts = 0;
    size_t overwrites = 0;
    size_t deletes = 0;
    size_t lookups = 0;
    size_t peak_size = 0;

    for (size_t index = 0; index < program->count; index++) {
        const ho_op *op = &program->ops[index];
        bool ok = true;
        bool printed = false;
        ho_slice value = {NULL, 0};

        switch (op->kind) {
        case HO_PUT: {
            bool replaced = false;
            ok = ho_table_put(&table, op->key, op->value, &replaced, reason, sizeof reason);
            if (ok) {
                puts++;
                if (replaced) {
                    overwrites++;
                }
            }
            break;
        }
        case HO_GET:
            ok = ho_table_get(&table, op->key, &value, reason, sizeof reason);
            if (ok) {
                lookups++;
                printed = true;
            }
            break;
        case HO_HAS: {
            bool present = false;
            ok = ho_table_has(&table, op->key, &present, reason, sizeof reason);
            if (ok) {
                lookups++;
                if (!ho_buffer_append(&result->output, present ? "true\n" : "false\n")) {
                    ok = false;
                    snprintf(reason, sizeof reason, "out of memory while formatting the output.");
                }
            }
            break;
        }
        case HO_DELETE:
            ok = ho_table_delete(&table, op->key, reason, sizeof reason);
            if (ok) {
                deletes++;
            }
            break;
        case HO_HASH: {
            char hex[17];
            ho_format_hash(ho_fnv1a64(op->key.ptr, op->key.len), hex);
            if (!append_line(&result->output, hex, 16)) {
                ok = false;
                snprintf(reason, sizeof reason, "out of memory while formatting the output.");
            }
            break;
        }
        case HO_SIZE:
            if (!ho_buffer_append_size(&result->output, table.size)
                || !ho_buffer_append_char(&result->output, '\n')) {
                ok = false;
                snprintf(reason, sizeof reason, "out of memory while formatting the output.");
            }
            break;
        case HO_EMPTY:
            if (!ho_buffer_append(&result->output, table.size == 0 ? "true\n" : "false\n")) {
                ok = false;
                snprintf(reason, sizeof reason, "out of memory while formatting the output.");
            }
            break;
        case HO_CLEAR:
            ok = ho_table_clear(&table, reason, sizeof reason);
            break;
        case HO_KEYS: {
            ho_entry *entries = NULL;
            size_t count = 0;
            if (!ho_table_entries_sorted(&table, &entries, &count, reason, sizeof reason)) {
                ok = false;
                break;
            }
            if (!ho_buffer_append_char(&result->output, '[')) {
                ok = false;
            }
            for (size_t entry = 0; ok && entry < count; entry++) {
                if (entry > 0 && !ho_buffer_append(&result->output, ", ")) {
                    ok = false;
                }
                if (ok && !ho_buffer_append_n(&result->output, entries[entry].key.ptr,
                                              entries[entry].key.len)) {
                    ok = false;
                }
            }
            if (ok && !ho_buffer_append(&result->output, "]\n")) {
                ok = false;
            }
            free(entries);
            if (!ok) {
                snprintf(reason, sizeof reason, "out of memory while formatting the output.");
            }
            break;
        }
        case HO_LOAD: {
            char load[32];
            format_thousandths(ho_load_thousandths(&table), load);
            if (!append_line(&result->output, load, strlen(load))) {
                ok = false;
                snprintf(reason, sizeof reason, "out of memory while formatting the output.");
            }
            break;
        }
        case HO_DUMP:
            if (!ho_table_dump(&table, &result->output)) {
                ok = false;
                snprintf(reason, sizeof reason, "out of memory while formatting the output.");
            }
            break;
        }

        if (!ok) {
            snprintf(message, message_len, "%s: line %zu, column %zu: %s", source->name,
                     op->line, op->column, reason);
            ho_table_free(&table);
            ho_buffer_free(&result->output);
            memset(&result->output, 0, sizeof result->output);
            return false;
        }
        if (printed) {
            if (!append_line(&result->output, value.ptr, value.len)) {
                snprintf(message, message_len,
                         "%s: line %zu, column %zu: out of memory while formatting the output.",
                         source->name, op->line, op->column);
                ho_table_free(&table);
                ho_buffer_free(&result->output);
                memset(&result->output, 0, sizeof result->output);
                return false;
            }
        }

        operations++;
        if (table.size > peak_size) {
            peak_size = table.size;
        }
    }

    result->strategy = chosen;
    result->capacity = table.capacity;
    result->size = table.size;
    result->peak_size = peak_size;
    result->load_thousandths = ho_load_thousandths(&table);
    result->operations = operations;
    result->puts = puts;
    result->overwrites = overwrites;
    result->deletes = deletes;
    result->lookups = lookups;
    result->resizes = table.resizes;
    result->collisions = table.collisions;
    result->probes = table.probes;
    result->has_max_chain = chosen == HO_STRATEGY_CHAINING;
    result->max_chain = table.max_chain;
    result->has_max_probe = chosen == HO_STRATEGY_PROBING;
    result->max_probe = table.max_probe;
    result->has_tombstones = chosen == HO_STRATEGY_PROBING;
    result->tombstones = table.tombstones;
    result->buckets_used = ho_table_buckets_used(&table);

    if (!ho_table_entries_sorted(&table, &result->entries, &result->entry_count, message,
                                 message_len)) {
        ho_table_free(&table);
        ho_buffer_free(&result->output);
        memset(&result->output, 0, sizeof result->output);
        return false;
    }

    ho_table_free(&table);
    return true;
}

void ho_result_free(ho_result *result)
{
    ho_buffer_free(&result->output);
    free(result->entries);
    memset(result, 0, sizeof *result);
}

/* 8. Renderers ------------------------------------------------------------- */

bool ho_json_quote(ho_buffer *out, const char *text, size_t length)
{
    if (!ho_buffer_append_char(out, '"')) {
        return false;
    }
    for (size_t index = 0; index < length; index++) {
        unsigned char c = (unsigned char)text[index];
        bool ok;
        switch (c) {
        case '"':
            ok = ho_buffer_append(out, "\\\"");
            break;
        case '\\':
            ok = ho_buffer_append(out, "\\\\");
            break;
        case '\n':
            ok = ho_buffer_append(out, "\\n");
            break;
        case '\r':
            ok = ho_buffer_append(out, "\\r");
            break;
        case '\t':
            ok = ho_buffer_append(out, "\\t");
            break;
        case '\b':
            ok = ho_buffer_append(out, "\\b");
            break;
        case '\f':
            ok = ho_buffer_append(out, "\\f");
            break;
        default:
            if (c < 0x20) {
                char escaped[8];
                snprintf(escaped, sizeof escaped, "\\u%04x", (int)c);
                ok = ho_buffer_append(out, escaped);
            } else {
                ok = ho_buffer_append_char(out, (char)c);
            }
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return ho_buffer_append_char(out, '"');
}

static bool stats_row(ho_buffer *out, const char *key, const char *value)
{
    if (!ho_buffer_append(out, key)) {
        return false;
    }
    size_t width = count_code_points(key, strlen(key));
    for (size_t pad = width; pad < 14; pad++) {
        if (!ho_buffer_append_char(out, ' ')) {
            return false;
        }
    }
    return ho_buffer_append(out, "  ") && ho_buffer_append(out, value)
           && ho_buffer_append_char(out, '\n');
}

static bool stats_row_size(ho_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

static bool render_entries(ho_buffer *out, const ho_result *result)
{
    if (!ho_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < result->entry_count; index++) {
        if (index > 0 && !ho_buffer_append(out, ", ")) {
            return false;
        }
        if (!ho_buffer_append_n(out, result->entries[index].key.ptr,
                                result->entries[index].key.len)
            || !ho_buffer_append_char(out, '=')
            || !ho_buffer_append_n(out, result->entries[index].value.ptr,
                                   result->entries[index].value.len)) {
            return false;
        }
    }
    return ho_buffer_append_char(out, ']');
}

bool ho_render_stats(const ho_result *result, ho_buffer *out)
{
    char load[32];
    format_thousandths(result->load_thousandths, load);
    if (!stats_row(out, "strategy",
                   result->strategy == HO_STRATEGY_CHAINING ? "chaining" : "probing")
        || !stats_row_size(out, "capacity", result->capacity)
        || !stats_row_size(out, "size", result->size)
        || !stats_row_size(out, "peakSize", result->peak_size)
        || !stats_row(out, "loadFactor", load)
        || !stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "puts", result->puts)
        || !stats_row_size(out, "overwrites", result->overwrites)
        || !stats_row_size(out, "deletes", result->deletes)
        || !stats_row_size(out, "lookups", result->lookups)
        || !stats_row_size(out, "resizes", result->resizes)
        || !stats_row_size(out, "collisions", result->collisions)
        || !stats_row_size(out, "probes", result->probes)) {
        return false;
    }
    if (result->has_max_chain) {
        if (!stats_row_size(out, "maxChain", result->max_chain)) {
            return false;
        }
    } else if (!stats_row(out, "maxChain", "-")) {
        return false;
    }
    if (result->has_max_probe) {
        if (!stats_row_size(out, "maxProbe", result->max_probe)) {
            return false;
        }
    } else if (!stats_row(out, "maxProbe", "-")) {
        return false;
    }
    if (result->has_tombstones) {
        if (!stats_row_size(out, "tombstones", result->tombstones)) {
            return false;
        }
    } else if (!stats_row(out, "tombstones", "-")) {
        return false;
    }
    if (!stats_row_size(out, "bucketsUsed", result->buckets_used)
        || !ho_buffer_append(out, "entries         ")
        || !render_entries(out, result) || !ho_buffer_append_char(out, '\n')) {
        return false;
    }
    return true;
}

static bool optional_number(ho_buffer *out, bool present, size_t value)
{
    if (present) {
        return ho_buffer_append_size(out, value);
    }
    return ho_buffer_append(out, "null");
}

bool ho_render_json(const ho_result *result, ho_buffer *out)
{
    char load[32];
    format_thousandths(result->load_thousandths, load);
    const char *strategy = result->strategy == HO_STRATEGY_CHAINING ? "chaining" : "probing";
    if (!ho_buffer_append(out, "{\n  \"strategy\": ")
        || !ho_json_quote(out, strategy, strlen(strategy))
        || !ho_buffer_append(out, ",\n  \"capacity\": ")
        || !ho_buffer_append_size(out, result->capacity)
        || !ho_buffer_append(out, ",\n  \"size\": ")
        || !ho_buffer_append_size(out, result->size)
        || !ho_buffer_append(out, ",\n  \"peakSize\": ")
        || !ho_buffer_append_size(out, result->peak_size)
        || !ho_buffer_append(out, ",\n  \"loadFactor\": ")
        || !ho_buffer_append(out, load)
        || !ho_buffer_append(out, ",\n  \"operations\": ")
        || !ho_buffer_append_size(out, result->operations)
        || !ho_buffer_append(out, ",\n  \"puts\": ")
        || !ho_buffer_append_size(out, result->puts)
        || !ho_buffer_append(out, ",\n  \"overwrites\": ")
        || !ho_buffer_append_size(out, result->overwrites)
        || !ho_buffer_append(out, ",\n  \"deletes\": ")
        || !ho_buffer_append_size(out, result->deletes)
        || !ho_buffer_append(out, ",\n  \"lookups\": ")
        || !ho_buffer_append_size(out, result->lookups)
        || !ho_buffer_append(out, ",\n  \"resizes\": ")
        || !ho_buffer_append_size(out, result->resizes)
        || !ho_buffer_append(out, ",\n  \"collisions\": ")
        || !ho_buffer_append_size(out, result->collisions)
        || !ho_buffer_append(out, ",\n  \"probes\": ")
        || !ho_buffer_append_size(out, result->probes)
        || !ho_buffer_append(out, ",\n  \"maxChain\": ")
        || !optional_number(out, result->has_max_chain, result->max_chain)
        || !ho_buffer_append(out, ",\n  \"maxProbe\": ")
        || !optional_number(out, result->has_max_probe, result->max_probe)
        || !ho_buffer_append(out, ",\n  \"tombstones\": ")
        || !optional_number(out, result->has_tombstones, result->tombstones)
        || !ho_buffer_append(out, ",\n  \"bucketsUsed\": ")
        || !ho_buffer_append_size(out, result->buckets_used)
        || !ho_buffer_append(out, ",\n  \"entries\": ")) {
        return false;
    }
    if (result->entry_count == 0) {
        return ho_buffer_append(out, "[]\n}\n");
    }
    if (!ho_buffer_append(out, "[\n")) {
        return false;
    }
    for (size_t index = 0; index < result->entry_count; index++) {
        if (!ho_buffer_append(out, "    {\"key\": ")
            || !ho_json_quote(out, result->entries[index].key.ptr,
                              result->entries[index].key.len)
            || !ho_buffer_append(out, ", \"value\": ")
            || !ho_json_quote(out, result->entries[index].value.ptr,
                              result->entries[index].value.len)
            || !ho_buffer_append_char(out, '}')) {
            return false;
        }
        if (index + 1 < result->entry_count && !ho_buffer_append_char(out, ',')) {
            return false;
        }
        if (!ho_buffer_append_char(out, '\n')) {
            return false;
        }
    }
    return ho_buffer_append(out, "  ]\n}\n");
}
