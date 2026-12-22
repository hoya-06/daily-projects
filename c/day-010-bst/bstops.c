/*
 * Day 10 — binary search tree from scratch with two variants (C11),
 * implementation.
 *
 * Sections:
 *   1. growable byte buffer and key lists
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. source reading, line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. script parsing with code-point columns
 *   5. key order over UTF-8 slices
 *   6. the tree: plain BST and AVL insert/delete with iterative path repair
 *   7. the engine: running a program and collecting outputs and statistics
 *   8. stats and JSON renderers
 */
#include "bstops.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer and key lists ----------------------------------- */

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

static bool append_int(bo_buffer *buffer, int value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%d", value);
    if (written < 0) {
        return false;
    }
    return bo_buffer_append_n(buffer, digits, (size_t)written);
}

void bo_key_list_init(bo_key_list *list)
{
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

void bo_key_list_free(bo_key_list *list)
{
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

bool bo_key_list_push(bo_key_list *list, bo_slice key)
{
    if (list->count == list->capacity) {
        size_t capacity = list->capacity == 0 ? 16 : list->capacity * 2;
        if (capacity < list->capacity) {
            return false;
        }
        bo_slice *grown = realloc(list->items, capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        list->items = grown;
        list->capacity = capacity;
    }
    list->items[list->count++] = key;
    return true;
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

/* Writes "before" + the raw key bytes + "after" into message. */
static void format_key_message(char *message, size_t message_len, const char *before,
                               const bo_slice *key, const char *after)
{
    if (message_len == 0) {
        return;
    }
    size_t used = 0;
    size_t before_len = strlen(before);
    for (size_t index = 0; index < before_len && used + 1 < message_len; index++) {
        message[used++] = before[index];
    }
    for (size_t index = 0; index < key->len && used + 1 < message_len; index++) {
        message[used++] = key->ptr[index];
    }
    size_t after_len = strlen(after);
    for (size_t index = 0; index < after_len && used + 1 < message_len; index++) {
        message[used++] = after[index];
    }
    message[used] = '\0';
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

bool bo_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          bo_source *source, char *message, size_t message_len)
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
        bo_source_free(source);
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

bool bo_read_source(const char *path, FILE *stdin_stream, bo_source *source, char *message,
                    size_t message_len)
{
    memset(source, 0, sizeof *source);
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
                snprintf(message, message_len, "cannot read <stdin>: out of memory");
                return false;
            }
        }
        if (ferror(stdin_stream)) {
            bo_buffer_free(&buffer);
            snprintf(message, message_len, "cannot read <stdin>: read error");
            return false;
        }
        bool ok = bo_source_from_bytes((const unsigned char *)buffer.data, buffer.length, name,
                                       source, message, message_len);
        bo_buffer_free(&buffer);
        return ok;
    }

    FILE *handle = fopen(path, "rb");
    if (handle == NULL) {
        snprintf(message, message_len, "cannot read '%s': %s", path, strerror(errno));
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
            snprintf(message, message_len, "out of memory while reading '%s'.", path);
            return false;
        }
    }
    if (ferror(handle)) {
        int saved = errno;
        fclose(handle);
        bo_buffer_free(&buffer);
        snprintf(message, message_len, "cannot read '%s': %s", path, strerror(saved));
        return false;
    }
    fclose(handle);
    bytes = (unsigned char *)buffer.data;
    length = buffer.length;
    bool ok = bo_source_from_bytes(bytes, length, path, source, message, message_len);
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

typedef struct {
    const char *name;
    int arity;
    bo_op_kind kind;
} command_info;

static const command_info COMMANDS[] = {
    {"insert", 2, BO_INSERT},
    {"search", 1, BO_SEARCH},
    {"contains", 1, BO_CONTAINS},
    {"delete", 1, BO_DELETE},
    {"predecessor", 1, BO_PREDECESSOR},
    {"successor", 1, BO_SUCCESSOR},
    {"min", 0, BO_MIN},
    {"max", 0, BO_MAX},
    {"height", 0, BO_HEIGHT},
    {"size", 0, BO_SIZE},
    {"empty", 0, BO_EMPTY},
    {"clear", 0, BO_CLEAR},
    {"traversal", 1, BO_TRAVERSAL},
    {"between", 2, BO_BETWEEN},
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

/* Collects at most three tokens after `start`; returns how many were found. */
static size_t scan_tokens(const bo_slice *line, size_t start, token *tokens)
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

static bool valid_traversal_order(const bo_slice *order)
{
    return slice_equals(order, "inorder") || slice_equals(order, "preorder")
           || slice_equals(order, "postorder") || slice_equals(order, "level");
}

static bool parse_line(const bo_source *source, const bo_slice *line, size_t line_number,
                       bo_op *out, bool *has_op, char *message, size_t message_len)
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
    if (info->kind == BO_TRAVERSAL && !valid_traversal_order(&tokens[0].slice)) {
        snprintf(message, message_len,
                 "%s: line %zu, column %zu: invalid traversal order '%.*s': expected inorder, "
                 "preorder, postorder or level.",
                 source->name, line_number, column_at(line, tokens[0].start),
                 (int)tokens[0].slice.len, tokens[0].slice.ptr);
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

bool bo_parse_source(const bo_source *source, bo_program *program, char *message,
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
        bo_op op;
        bool has_op = false;
        if (!parse_line(source, &source->lines[number], number + 1, &op, &has_op, message,
                        message_len)) {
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

/* 6. The tree ------------------------------------------------------------- */

void bo_tree_init(bo_tree *tree, bo_variant variant)
{
    memset(tree, 0, sizeof *tree);
    tree->variant = variant;
}

static void free_nodes(bo_node *root)
{
    /* In-order pointer walk without recursion or extra memory. */
    bo_node *node = root;
    while (node != NULL) {
        if (node->left != NULL) {
            bo_node *left = node->left;
            node->left = left->right;
            left->right = node;
            node = left;
        } else {
            bo_node *right = node->right;
            free(node);
            node = right;
        }
    }
}

void bo_tree_clear(bo_tree *tree)
{
    free_nodes(tree->root);
    tree->root = NULL;
    tree->size = 0;
}

void bo_tree_free(bo_tree *tree)
{
    bo_tree_clear(tree);
}

static int height_of(const bo_node *node)
{
    return node == NULL ? 0 : node->height;
}

static int balance_of(const bo_node *node)
{
    if (node == NULL) {
        return 0;
    }
    return height_of(node->left) - height_of(node->right);
}

/* Single right rotation (LL case): the left child becomes the root. */
static bo_node *rotate_right(bo_node *node)
{
    bo_node *pivot = node->left;
    node->left = pivot->right;
    pivot->right = node;
    int left_height = height_of(node->left);
    int right_height = height_of(node->right);
    node->height = 1 + (left_height > right_height ? left_height : right_height);
    left_height = height_of(pivot->left);
    right_height = height_of(pivot->right);
    pivot->height = 1 + (left_height > right_height ? left_height : right_height);
    return pivot;
}

/* Single left rotation (RR case): the right child becomes the root. */
static bo_node *rotate_left(bo_node *node)
{
    bo_node *pivot = node->right;
    node->right = pivot->left;
    pivot->left = node;
    int left_height = height_of(node->left);
    int right_height = height_of(node->right);
    node->height = 1 + (left_height > right_height ? left_height : right_height);
    left_height = height_of(pivot->left);
    right_height = height_of(pivot->right);
    pivot->height = 1 + (left_height > right_height ? left_height : right_height);
    return pivot;
}

static bo_node *fix_node(bo_tree *tree, bo_node *node)
{
    if (tree->variant != BO_VARIANT_AVL) {
        return node;
    }
    int balance = balance_of(node);
    if (balance > 1) {
        bo_node *left = node->left;
        if (balance_of(left) >= 0) {
            tree->ll++;
            tree->rotations++;
            return rotate_right(node);
        }
        tree->lr++;
        tree->rotations += 2;
        node->left = rotate_left(left);
        return rotate_right(node);
    }
    if (balance < -1) {
        bo_node *right = node->right;
        if (balance_of(right) <= 0) {
            tree->rr++;
            tree->rotations++;
            return rotate_left(node);
        }
        tree->rl++;
        tree->rotations += 2;
        node->right = rotate_right(right);
        return rotate_left(node);
    }
    return node;
}

typedef struct {
    bo_node *node;
    int right; /* 0 = left child, 1 = right child */
} bo_step;

typedef struct {
    bo_step *items;
    size_t count;
    size_t capacity;
} bo_path;

static void path_free(bo_path *path)
{
    free(path->items);
    path->items = NULL;
    path->count = 0;
    path->capacity = 0;
}

static bool path_push(bo_path *path, bo_node *node, int right)
{
    if (path->count == path->capacity) {
        size_t capacity = path->capacity == 0 ? 32 : path->capacity * 2;
        if (capacity < path->capacity) {
            return false;
        }
        bo_step *grown = realloc(path->items, capacity * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        path->items = grown;
        path->capacity = capacity;
    }
    path->items[path->count].node = node;
    path->items[path->count].right = right;
    path->count++;
    return true;
}

/* Reattaches subtree along the path (top to bottom), fixing heights/balance. */
static bo_node *walk_up(bo_tree *tree, const bo_path *chain, bo_node *subtree)
{
    for (size_t index = chain->count; index > 0; index--) {
        bo_step step = chain->items[index - 1];
        if (step.right) {
            step.node->right = subtree;
        } else {
            step.node->left = subtree;
        }
        int left_height = height_of(step.node->left);
        int right_height = height_of(step.node->right);
        step.node->height = 1 + (left_height > right_height ? left_height : right_height);
        subtree = fix_node(tree, step.node);
    }
    return subtree;
}

bool bo_tree_insert(bo_tree *tree, bo_slice key, bo_slice value, bool *overwritten,
                    char *message, size_t message_len)
{
    *overwritten = false;
    bo_path chain = {NULL, 0, 0};
    bo_node *node = tree->root;
    while (node != NULL) {
        tree->comparisons++;
        int cmp = bo_compare_keys(&key, &node->key);
        if (cmp == 0) {
            node->value = value;
            *overwritten = true;
            path_free(&chain);
            return true;
        }
        int right = cmp > 0 ? 1 : 0;
        if (!path_push(&chain, node, right)) {
            path_free(&chain);
            snprintf(message, message_len, "out of memory while inserting a key.");
            return false;
        }
        node = right ? node->right : node->left;
    }
    bo_node *leaf = malloc(sizeof *leaf);
    if (leaf == NULL) {
        path_free(&chain);
        snprintf(message, message_len, "out of memory while inserting a key.");
        return false;
    }
    leaf->key = key;
    leaf->value = value;
    leaf->left = NULL;
    leaf->right = NULL;
    leaf->height = 1;
    tree->root = walk_up(tree, &chain, leaf);
    tree->size++;
    path_free(&chain);
    return true;
}

bo_node *bo_tree_find(bo_tree *tree, bo_slice key)
{
    bo_node *node = tree->root;
    while (node != NULL) {
        tree->comparisons++;
        int cmp = bo_compare_keys(&key, &node->key);
        if (cmp == 0) {
            return node;
        }
        node = cmp < 0 ? node->left : node->right;
    }
    return NULL;
}

bool bo_tree_contains(bo_tree *tree, bo_slice key)
{
    return bo_tree_find(tree, key) != NULL;
}

bool bo_tree_delete(bo_tree *tree, bo_slice key, char *message, size_t message_len)
{
    bo_path chain = {NULL, 0, 0};
    bo_node *node = tree->root;
    while (node != NULL) {
        tree->comparisons++;
        int cmp = bo_compare_keys(&key, &node->key);
        if (cmp == 0) {
            break;
        }
        int right = cmp > 0 ? 1 : 0;
        if (!path_push(&chain, node, right)) {
            path_free(&chain);
            snprintf(message, message_len, "out of memory while deleting a key.");
            return false;
        }
        node = right ? node->right : node->left;
    }
    if (node == NULL) {
        path_free(&chain);
        format_key_message(message, message_len, "key '", &key, "' not found.");
        return false;
    }

    bo_node *target = node;
    int delete_case;
    if (target->left == NULL && target->right == NULL) {
        delete_case = 0;
        tree->root = walk_up(tree, &chain, NULL);
        free(target);
    } else if (target->left == NULL || target->right == NULL) {
        delete_case = 1;
        bo_node *only_child = target->left == NULL ? target->right : target->left;
        tree->root = walk_up(tree, &chain, only_child);
        free(target);
    } else {
        delete_case = 2;
        bo_path successor_chain = {NULL, 0, 0};
        bo_node *successor = target->right;
        while (successor->left != NULL) {
            if (!path_push(&successor_chain, successor, 0)) {
                path_free(&successor_chain);
                path_free(&chain);
                snprintf(message, message_len, "out of memory while deleting a key.");
                return false;
            }
            successor = successor->left;
        }
        if (!path_push(&chain, target, 1)) {
            path_free(&successor_chain);
            path_free(&chain);
            snprintf(message, message_len, "out of memory while deleting a key.");
            return false;
        }
        target->key = successor->key;
        target->value = successor->value;
        bo_node *new_right = walk_up(tree, &successor_chain, successor->right);
        free(successor);
        path_free(&successor_chain);
        tree->root = walk_up(tree, &chain, new_right);
    }

    path_free(&chain);
    tree->size--;
    tree->deletes++;
    if (delete_case == 0) {
        tree->deletes_leaf++;
    } else if (delete_case == 1) {
        tree->deletes_one_child++;
    } else {
        tree->deletes_two_children++;
    }
    return true;
}

bool bo_tree_min(const bo_tree *tree, bo_slice *out_key, char *message, size_t message_len)
{
    if (tree->root == NULL) {
        snprintf(message, message_len, "tree is empty.");
        return false;
    }
    bo_node *node = tree->root;
    while (node->left != NULL) {
        node = node->left;
    }
    *out_key = node->key;
    return true;
}

bool bo_tree_max(const bo_tree *tree, bo_slice *out_key, char *message, size_t message_len)
{
    if (tree->root == NULL) {
        snprintf(message, message_len, "tree is empty.");
        return false;
    }
    bo_node *node = tree->root;
    while (node->right != NULL) {
        node = node->right;
    }
    *out_key = node->key;
    return true;
}

bool bo_tree_predecessor(bo_tree *tree, bo_slice key, bo_slice *out_key, char *message,
                         size_t message_len)
{
    bo_node *node = tree->root;
    bo_node *candidate = NULL;
    while (node != NULL) {
        tree->comparisons++;
        if (bo_compare_keys(&key, &node->key) <= 0) {
            node = node->left;
        } else {
            candidate = node;
            node = node->right;
        }
    }
    if (candidate == NULL) {
        format_key_message(message, message_len, "key '", &key, "' has no predecessor.");
        return false;
    }
    *out_key = candidate->key;
    return true;
}

bool bo_tree_successor(bo_tree *tree, bo_slice key, bo_slice *out_key, char *message,
                       size_t message_len)
{
    bo_node *node = tree->root;
    bo_node *candidate = NULL;
    while (node != NULL) {
        tree->comparisons++;
        if (bo_compare_keys(&key, &node->key) >= 0) {
            node = node->right;
        } else {
            candidate = node;
            node = node->left;
        }
    }
    if (candidate == NULL) {
        format_key_message(message, message_len, "key '", &key, "' has no successor.");
        return false;
    }
    *out_key = candidate->key;
    return true;
}

int bo_tree_height(const bo_tree *tree)
{
    return height_of(tree->root);
}

static bool node_vec_push(bo_node ***items, size_t *count, size_t *capacity, bo_node *node)
{
    if (*count == *capacity) {
        size_t next = *capacity == 0 ? 32 : *capacity * 2;
        if (next < *capacity) {
            return false;
        }
        bo_node **grown = realloc(*items, next * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        *items = grown;
        *capacity = next;
    }
    (*items)[(*count)++] = node;
    return true;
}

bool bo_tree_leaves(const bo_tree *tree, size_t *out)
{
    *out = 0;
    if (tree->root == NULL) {
        return true;
    }
    bo_node **stack = NULL;
    size_t count = 0;
    size_t capacity = 0;
    if (!node_vec_push(&stack, &count, &capacity, tree->root)) {
        free(stack);
        return false;
    }
    size_t leaves = 0;
    while (count > 0) {
        bo_node *node = stack[--count];
        if (node->left == NULL && node->right == NULL) {
            leaves++;
            continue;
        }
        if (node->left != NULL
            && !node_vec_push(&stack, &count, &capacity, node->left)) {
            free(stack);
            return false;
        }
        if (node->right != NULL
            && !node_vec_push(&stack, &count, &capacity, node->right)) {
            free(stack);
            return false;
        }
    }
    free(stack);
    *out = leaves;
    return true;
}

typedef struct {
    bo_node *node;
    bool visited;
} post_item;

static bool post_vec_push(post_item **items, size_t *count, size_t *capacity, bo_node *node,
                          bool visited)
{
    if (*count == *capacity) {
        size_t next = *capacity == 0 ? 32 : *capacity * 2;
        if (next < *capacity) {
            return false;
        }
        post_item *grown = realloc(*items, next * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        *items = grown;
        *capacity = next;
    }
    (*items)[*count].node = node;
    (*items)[*count].visited = visited;
    (*count)++;
    return true;
}

bool bo_tree_traverse(const bo_tree *tree, bo_traversal order, bo_key_list *out)
{
    if (tree->root == NULL) {
        return true;
    }
    if (order == BO_TRAVERSAL_INORDER) {
        bo_node **stack = NULL;
        size_t count = 0;
        size_t capacity = 0;
        bo_node *node = tree->root;
        bool ok = true;
        while (ok && (count > 0 || node != NULL)) {
            while (node != NULL) {
                if (!node_vec_push(&stack, &count, &capacity, node)) {
                    ok = false;
                    break;
                }
                node = node->left;
            }
            if (!ok) {
                break;
            }
            node = stack[--count];
            if (!bo_key_list_push(out, node->key)) {
                ok = false;
                break;
            }
            node = node->right;
        }
        free(stack);
        return ok;
    }
    if (order == BO_TRAVERSAL_PREORDER) {
        bo_node **stack = NULL;
        size_t count = 0;
        size_t capacity = 0;
        if (!node_vec_push(&stack, &count, &capacity, tree->root)) {
            free(stack);
            return false;
        }
        bool ok = true;
        while (ok && count > 0) {
            bo_node *node = stack[--count];
            if (!bo_key_list_push(out, node->key)) {
                ok = false;
                break;
            }
            if (node->right != NULL
                && !node_vec_push(&stack, &count, &capacity, node->right)) {
                ok = false;
                break;
            }
            if (node->left != NULL
                && !node_vec_push(&stack, &count, &capacity, node->left)) {
                ok = false;
                break;
            }
        }
        free(stack);
        return ok;
    }
    if (order == BO_TRAVERSAL_POSTORDER) {
        post_item *stack = NULL;
        size_t count = 0;
        size_t capacity = 0;
        if (!post_vec_push(&stack, &count, &capacity, tree->root, false)) {
            free(stack);
            return false;
        }
        bool ok = true;
        while (ok && count > 0) {
            post_item item = stack[--count];
            if (item.visited) {
                if (!bo_key_list_push(out, item.node->key)) {
                    ok = false;
                }
                continue;
            }
            if (!post_vec_push(&stack, &count, &capacity, item.node, true)) {
                ok = false;
                break;
            }
            if (item.node->right != NULL
                && !post_vec_push(&stack, &count, &capacity, item.node->right, false)) {
                ok = false;
                break;
            }
            if (item.node->left != NULL
                && !post_vec_push(&stack, &count, &capacity, item.node->left, false)) {
                ok = false;
                break;
            }
        }
        free(stack);
        return ok;
    }
    /* level order: simple array queue with a head index */
    bo_node **queue = NULL;
    size_t count = 0;
    size_t capacity = 0;
    if (!node_vec_push(&queue, &count, &capacity, tree->root)) {
        free(queue);
        return false;
    }
    bool ok = true;
    for (size_t head = 0; ok && head < count; head++) {
        bo_node *node = queue[head];
        if (!bo_key_list_push(out, node->key)) {
            ok = false;
            break;
        }
        if (node->left != NULL && !node_vec_push(&queue, &count, &capacity, node->left)) {
            ok = false;
            break;
        }
        if (node->right != NULL && !node_vec_push(&queue, &count, &capacity, node->right)) {
            ok = false;
            break;
        }
    }
    free(queue);
    return ok;
}

typedef struct {
    bo_node *node;
    int stage;
    int cmp_low;
    int cmp_high;
} range_frame;

static bool frame_vec_push(range_frame **items, size_t *count, size_t *capacity,
                           bo_node *node)
{
    if (*count == *capacity) {
        size_t next = *capacity == 0 ? 32 : *capacity * 2;
        if (next < *capacity) {
            return false;
        }
        range_frame *grown = realloc(*items, next * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        *items = grown;
        *capacity = next;
    }
    (*items)[*count].node = node;
    (*items)[*count].stage = 0;
    (*items)[*count].cmp_low = 0;
    (*items)[*count].cmp_high = 0;
    (*count)++;
    return true;
}

bool bo_tree_between(bo_tree *tree, bo_slice low, bo_slice high, bo_key_list *out,
                     char *message, size_t message_len)
{
    if (tree->root == NULL) {
        return true;
    }
    range_frame *stack = NULL;
    size_t count = 0;
    size_t capacity = 0;
    if (!frame_vec_push(&stack, &count, &capacity, tree->root)) {
        free(stack);
        snprintf(message, message_len, "out of memory while collecting keys.");
        return false;
    }
    bool ok = true;
    while (ok && count > 0) {
        range_frame *frame = &stack[count - 1];
        bo_node *node = frame->node;
        if (frame->stage == 0) {
            tree->comparisons++;
            frame->cmp_low = bo_compare_keys(&low, &node->key);
            frame->stage = 1;
            if (frame->cmp_low <= 0 && node->left != NULL
                && !frame_vec_push(&stack, &count, &capacity, node->left)) {
                ok = false;
            }
        } else if (frame->stage == 1) {
            tree->comparisons++;
            frame->cmp_high = bo_compare_keys(&node->key, &high);
            if (frame->cmp_low <= 0 && frame->cmp_high <= 0) {
                if (!bo_key_list_push(out, node->key)) {
                    ok = false;
                }
            }
            frame->stage = 2;
            if (ok && frame->cmp_high <= 0 && node->right != NULL
                && !frame_vec_push(&stack, &count, &capacity, node->right)) {
                ok = false;
            }
        } else {
            count--;
        }
    }
    free(stack);
    if (!ok) {
        snprintf(message, message_len, "out of memory while collecting keys.");
        return false;
    }
    return true;
}

typedef struct {
    bo_node *node;
    size_t depth;
} dump_item;

static bool dump_vec_push(dump_item **items, size_t *count, size_t *capacity, bo_node *node,
                          size_t depth)
{
    if (*count == *capacity) {
        size_t next = *capacity == 0 ? 32 : *capacity * 2;
        if (next < *capacity) {
            return false;
        }
        dump_item *grown = realloc(*items, next * sizeof *grown);
        if (grown == NULL) {
            return false;
        }
        *items = grown;
        *capacity = next;
    }
    (*items)[*count].node = node;
    (*items)[*count].depth = depth;
    (*count)++;
    return true;
}

bool bo_tree_dump(const bo_tree *tree, bo_buffer *out)
{
    if (tree->root == NULL) {
        return true;
    }
    dump_item *stack = NULL;
    size_t count = 0;
    size_t capacity = 0;
    if (!dump_vec_push(&stack, &count, &capacity, tree->root, 0)) {
        free(stack);
        return false;
    }
    bool ok = true;
    while (ok && count > 0) {
        dump_item item = stack[--count];
        bo_node *node = item.node;
        for (size_t space = 0; space < item.depth * 2; space++) {
            if (!bo_buffer_append_char(out, ' ')) {
                ok = false;
                break;
            }
        }
        if (ok
            && (!bo_buffer_append_n(out, node->key.ptr, node->key.len)
                || !bo_buffer_append_char(out, '=')
                || !bo_buffer_append_n(out, node->value.ptr, node->value.len)
                || !bo_buffer_append(out, " (h=")
                || !bo_buffer_append_size(out, (size_t)node->height)
                || !bo_buffer_append(out, ", bf=")
                || !append_int(out, balance_of(node))
                || !bo_buffer_append(out, ")\n"))) {
            ok = false;
            break;
        }
        if (node->right != NULL
            && !dump_vec_push(&stack, &count, &capacity, node->right, item.depth + 1)) {
            ok = false;
            break;
        }
        if (node->left != NULL
            && !dump_vec_push(&stack, &count, &capacity, node->left, item.depth + 1)) {
            ok = false;
            break;
        }
    }
    free(stack);
    return ok;
}

/* 7. Engine ---------------------------------------------------------------- */

static bool append_key_list_line(bo_buffer *out, const bo_key_list *keys)
{
    if (!bo_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < keys->count; index++) {
        if (index > 0 && !bo_buffer_append(out, ", ")) {
            return false;
        }
        if (!bo_buffer_append_n(out, keys->items[index].ptr, keys->items[index].len)) {
            return false;
        }
    }
    return bo_buffer_append(out, "]\n");
}

static bool append_value_line(bo_buffer *out, const bo_slice *value)
{
    return bo_buffer_append_n(out, value->ptr, value->len)
           && bo_buffer_append_char(out, '\n');
}

bool bo_execute(const bo_source *source, const bo_program *program, const char *variant,
                bo_result *result, char *message, size_t message_len)
{
    memset(result, 0, sizeof *result);
    bo_buffer_init(&result->output);

    bo_variant chosen;
    if (strcmp(variant, "plain") == 0) {
        chosen = BO_VARIANT_PLAIN;
    } else if (strcmp(variant, "avl") == 0) {
        chosen = BO_VARIANT_AVL;
    } else {
        snprintf(message, message_len, "unknown variant '%s'", variant);
        return false;
    }

    bo_tree tree;
    bo_tree_init(&tree, chosen);

    size_t operations = 0;
    size_t inserts = 0;
    size_t overwrites = 0;
    size_t lookups = 0;
    size_t peak_nodes = 0;

    for (size_t index = 0; index < program->count; index++) {
        const bo_op *op = &program->ops[index];
        bool ok = true;
        char reason[256];
        reason[0] = '\0';

        switch (op->kind) {
        case BO_INSERT: {
            bool overwritten = false;
            ok = bo_tree_insert(&tree, op->key, op->value, &overwritten, reason,
                                sizeof reason);
            if (ok) {
                inserts++;
                if (overwritten) {
                    overwrites++;
                }
            }
            break;
        }
        case BO_SEARCH: {
            bo_node *found = bo_tree_find(&tree, op->key);
            lookups++;
            if (found == NULL) {
                ok = false;
                format_key_message(reason, sizeof reason, "key '", &op->key, "' not found.");
            } else if (!append_value_line(&result->output, &found->value)) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            break;
        }
        case BO_CONTAINS: {
            bool present = bo_tree_contains(&tree, op->key);
            lookups++;
            if (!bo_buffer_append(&result->output, present ? "true\n" : "false\n")) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            break;
        }
        case BO_DELETE:
            ok = bo_tree_delete(&tree, op->key, reason, sizeof reason);
            break;
        case BO_PREDECESSOR: {
            bo_slice found_key = {NULL, 0};
            ok = bo_tree_predecessor(&tree, op->key, &found_key, reason, sizeof reason);
            if (ok && !append_value_line(&result->output, &found_key)) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            break;
        }
        case BO_SUCCESSOR: {
            bo_slice found_key = {NULL, 0};
            ok = bo_tree_successor(&tree, op->key, &found_key, reason, sizeof reason);
            if (ok && !append_value_line(&result->output, &found_key)) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            break;
        }
        case BO_MIN: {
            bo_slice found_key = {NULL, 0};
            ok = bo_tree_min(&tree, &found_key, reason, sizeof reason);
            if (ok && !append_value_line(&result->output, &found_key)) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            break;
        }
        case BO_MAX: {
            bo_slice found_key = {NULL, 0};
            ok = bo_tree_max(&tree, &found_key, reason, sizeof reason);
            if (ok && !append_value_line(&result->output, &found_key)) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            break;
        }
        case BO_HEIGHT:
            if (!bo_buffer_append_size(&result->output, (size_t)bo_tree_height(&tree))
                || !bo_buffer_append_char(&result->output, '\n')) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            break;
        case BO_SIZE:
            if (!bo_buffer_append_size(&result->output, tree.size)
                || !bo_buffer_append_char(&result->output, '\n')) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            break;
        case BO_EMPTY:
            if (!bo_buffer_append(&result->output, tree.size == 0 ? "true\n" : "false\n")) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            break;
        case BO_CLEAR:
            bo_tree_clear(&tree);
            break;
        case BO_TRAVERSAL: {
            bo_traversal order;
            if (slice_equals(&op->key, "inorder")) {
                order = BO_TRAVERSAL_INORDER;
            } else if (slice_equals(&op->key, "preorder")) {
                order = BO_TRAVERSAL_PREORDER;
            } else if (slice_equals(&op->key, "postorder")) {
                order = BO_TRAVERSAL_POSTORDER;
            } else {
                order = BO_TRAVERSAL_LEVEL;
            }
            bo_key_list keys;
            bo_key_list_init(&keys);
            if (!bo_tree_traverse(&tree, order, &keys)) {
                ok = false;
                snprintf(reason, sizeof reason, "out of memory while collecting keys.");
            } else if (!append_key_list_line(&result->output, &keys)) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            bo_key_list_free(&keys);
            break;
        }
        case BO_BETWEEN: {
            bo_key_list keys;
            bo_key_list_init(&keys);
            ok = bo_tree_between(&tree, op->key, op->value, &keys, reason, sizeof reason);
            if (ok && !append_key_list_line(&result->output, &keys)) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            bo_key_list_free(&keys);
            break;
        }
        case BO_DUMP:
            if (!bo_tree_dump(&tree, &result->output)) {
                ok = false;
                snprintf(reason, sizeof reason,
                         "out of memory while formatting the output.");
            }
            break;
        }

        if (!ok) {
            snprintf(message, message_len, "%s: line %zu, column %zu: %s", source->name,
                     op->line, op->column, reason);
            bo_tree_free(&tree);
            bo_buffer_free(&result->output);
            memset(&result->output, 0, sizeof result->output);
            return false;
        }

        operations++;
        if (tree.size > peak_nodes) {
            peak_nodes = tree.size;
        }
    }

    result->variant = chosen;
    result->nodes = tree.size;
    result->peak_nodes = peak_nodes;
    result->height = (size_t)bo_tree_height(&tree);
    result->operations = operations;
    result->inserts = inserts;
    result->overwrites = overwrites;
    result->deletes = tree.deletes;
    result->deletes_leaf = tree.deletes_leaf;
    result->deletes_one_child = tree.deletes_one_child;
    result->deletes_two_children = tree.deletes_two_children;
    result->lookups = lookups;
    result->comparisons = tree.comparisons;
    result->has_rotations = chosen == BO_VARIANT_AVL;
    result->rotations = tree.rotations;
    result->ll = tree.ll;
    result->rr = tree.rr;
    result->lr = tree.lr;
    result->rl = tree.rl;

    if (!bo_tree_leaves(&tree, &result->leaves)) {
        snprintf(message, message_len, "out of memory while counting leaves.");
        bo_tree_free(&tree);
        bo_buffer_free(&result->output);
        memset(&result->output, 0, sizeof result->output);
        return false;
    }

    bo_key_list keys;
    bo_key_list_init(&keys);
    if (!bo_tree_traverse(&tree, BO_TRAVERSAL_INORDER, &keys)) {
        snprintf(message, message_len, "out of memory while collecting keys.");
        bo_tree_free(&tree);
        bo_buffer_free(&result->output);
        memset(&result->output, 0, sizeof result->output);
        return false;
    }
    result->keys = keys.items;
    result->key_count = keys.count;

    bo_tree_free(&tree);
    return true;
}

void bo_result_free(bo_result *result)
{
    bo_buffer_free(&result->output);
    free(result->keys);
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

static bool stats_row(bo_buffer *out, const char *key, const char *value)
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
    return bo_buffer_append(out, "  ") && bo_buffer_append(out, value)
           && bo_buffer_append_char(out, '\n');
}

static bool stats_row_size(bo_buffer *out, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return stats_row(out, key, digits);
}

static bool stats_row_optional(bo_buffer *out, const char *key, bool present, size_t value)
{
    if (!present) {
        return stats_row(out, key, "-");
    }
    return stats_row_size(out, key, value);
}

static bool render_keys_plain(bo_buffer *out, const bo_result *result)
{
    if (!bo_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < result->key_count; index++) {
        if (index > 0 && !bo_buffer_append(out, ", ")) {
            return false;
        }
        if (!bo_buffer_append_n(out, result->keys[index].ptr, result->keys[index].len)) {
            return false;
        }
    }
    return bo_buffer_append_char(out, ']');
}

bool bo_render_stats(const bo_result *result, bo_buffer *out)
{
    const char *variant = result->variant == BO_VARIANT_PLAIN ? "plain" : "avl";
    if (!stats_row(out, "variant", variant)
        || !stats_row_size(out, "nodes", result->nodes)
        || !stats_row_size(out, "peakNodes", result->peak_nodes)
        || !stats_row_size(out, "height", result->height)
        || !stats_row_size(out, "leaves", result->leaves)
        || !stats_row_size(out, "operations", result->operations)
        || !stats_row_size(out, "inserts", result->inserts)
        || !stats_row_size(out, "overwrites", result->overwrites)
        || !stats_row_size(out, "deletes", result->deletes)
        || !stats_row_size(out, "deletesLeaf", result->deletes_leaf)
        || !stats_row_size(out, "deletesOneChild", result->deletes_one_child)
        || !stats_row_size(out, "deletesTwoChildren", result->deletes_two_children)
        || !stats_row_size(out, "lookups", result->lookups)
        || !stats_row_size(out, "comparisons", result->comparisons)
        || !stats_row_optional(out, "rotations", result->has_rotations, result->rotations)
        || !stats_row_optional(out, "ll", result->has_rotations, result->ll)
        || !stats_row_optional(out, "rr", result->has_rotations, result->rr)
        || !stats_row_optional(out, "lr", result->has_rotations, result->lr)
        || !stats_row_optional(out, "rl", result->has_rotations, result->rl)
        || !bo_buffer_append(out, "keys                  ")
        || !render_keys_plain(out, result) || !bo_buffer_append_char(out, '\n')) {
        return false;
    }
    return true;
}

static bool optional_number(bo_buffer *out, bool present, size_t value)
{
    if (present) {
        return bo_buffer_append_size(out, value);
    }
    return bo_buffer_append(out, "null");
}

static bool render_keys_json(bo_buffer *out, const bo_result *result)
{
    if (!bo_buffer_append_char(out, '[')) {
        return false;
    }
    for (size_t index = 0; index < result->key_count; index++) {
        if (index > 0 && !bo_buffer_append(out, ", ")) {
            return false;
        }
        if (!bo_json_quote(out, result->keys[index].ptr, result->keys[index].len)) {
            return false;
        }
    }
    return bo_buffer_append_char(out, ']');
}

bool bo_render_json(const bo_result *result, bo_buffer *out)
{
    const char *variant = result->variant == BO_VARIANT_PLAIN ? "plain" : "avl";
    if (!bo_buffer_append(out, "{\n  \"variant\": ")
        || !bo_json_quote(out, variant, strlen(variant))
        || !bo_buffer_append(out, ",\n  \"nodes\": ")
        || !bo_buffer_append_size(out, result->nodes)
        || !bo_buffer_append(out, ",\n  \"peakNodes\": ")
        || !bo_buffer_append_size(out, result->peak_nodes)
        || !bo_buffer_append(out, ",\n  \"height\": ")
        || !bo_buffer_append_size(out, result->height)
        || !bo_buffer_append(out, ",\n  \"leaves\": ")
        || !bo_buffer_append_size(out, result->leaves)
        || !bo_buffer_append(out, ",\n  \"operations\": ")
        || !bo_buffer_append_size(out, result->operations)
        || !bo_buffer_append(out, ",\n  \"inserts\": ")
        || !bo_buffer_append_size(out, result->inserts)
        || !bo_buffer_append(out, ",\n  \"overwrites\": ")
        || !bo_buffer_append_size(out, result->overwrites)
        || !bo_buffer_append(out, ",\n  \"deletes\": ")
        || !bo_buffer_append_size(out, result->deletes)
        || !bo_buffer_append(out, ",\n  \"deletesLeaf\": ")
        || !bo_buffer_append_size(out, result->deletes_leaf)
        || !bo_buffer_append(out, ",\n  \"deletesOneChild\": ")
        || !bo_buffer_append_size(out, result->deletes_one_child)
        || !bo_buffer_append(out, ",\n  \"deletesTwoChildren\": ")
        || !bo_buffer_append_size(out, result->deletes_two_children)
        || !bo_buffer_append(out, ",\n  \"lookups\": ")
        || !bo_buffer_append_size(out, result->lookups)
        || !bo_buffer_append(out, ",\n  \"comparisons\": ")
        || !bo_buffer_append_size(out, result->comparisons)
        || !bo_buffer_append(out, ",\n  \"rotations\": ")
        || !optional_number(out, result->has_rotations, result->rotations)
        || !bo_buffer_append(out, ",\n  \"ll\": ")
        || !optional_number(out, result->has_rotations, result->ll)
        || !bo_buffer_append(out, ",\n  \"rr\": ")
        || !optional_number(out, result->has_rotations, result->rr)
        || !bo_buffer_append(out, ",\n  \"lr\": ")
        || !optional_number(out, result->has_rotations, result->lr)
        || !bo_buffer_append(out, ",\n  \"rl\": ")
        || !optional_number(out, result->has_rotations, result->rl)
        || !bo_buffer_append(out, ",\n  \"keys\": ")
        || !render_keys_json(out, result) || !bo_buffer_append(out, "\n}\n")) {
        return false;
    }
    return true;
}
