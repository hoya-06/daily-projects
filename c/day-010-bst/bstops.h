/*
 * Day 10 — binary search tree from scratch with two variants (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against either an
 * unbalanced plain BST or a self-balancing AVL tree; both share the same
 * Unicode code-point key order (UTF-8 byte order), the same operation
 * semantics and produce the same bytes.
 *
 * Everything works without external libraries.
 */
#ifndef BSTOPS_H
#define BSTOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} bo_buffer;

void bo_buffer_init(bo_buffer *buffer);
void bo_buffer_free(bo_buffer *buffer);
bool bo_buffer_append_n(bo_buffer *buffer, const char *text, size_t length);
bool bo_buffer_append(bo_buffer *buffer, const char *text);
bool bo_buffer_append_char(bo_buffer *buffer, char c);
bool bo_buffer_append_size(bo_buffer *buffer, size_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} bo_slice;

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    bo_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} bo_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * writes the message into message (without the "Error: " prefix).
 */
bool bo_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          bo_source *source, char *message, size_t message_len);

/*
 * Reads a path (or standard input when source is "-"), then decodes and
 * splits it with bo_source_from_bytes. The display name for standard input
 * is "<stdin>".
 */
bool bo_read_source(const char *path, FILE *stdin_stream, bo_source *source, char *message,
                    size_t message_len);

void bo_source_free(bo_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    BO_INSERT,
    BO_SEARCH,
    BO_CONTAINS,
    BO_DELETE,
    BO_PREDECESSOR,
    BO_SUCCESSOR,
    BO_MIN,
    BO_MAX,
    BO_HEIGHT,
    BO_SIZE,
    BO_EMPTY,
    BO_CLEAR,
    BO_TRAVERSAL,
    BO_BETWEEN,
    BO_DUMP
} bo_op_kind;

typedef struct {
    bo_op_kind kind;
    size_t line;    /* 1-based line number */
    size_t column;  /* 1-based column of the command, in code points */
    bo_slice key;   /* first argument (key, range low, traversal order) */
    bo_slice value; /* second argument (insert value, range high) */
} bo_op;

typedef struct {
    bo_op *ops;
    size_t count;
} bo_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. The first problem
 * stops the parse and sets message to the complete
 * "NAME: line N, column M: ..." text.
 */
bool bo_parse_source(const bo_source *source, bo_program *program, char *message,
                     size_t message_len);

void bo_program_free(bo_program *program);

/* -- key lists ----------------------------------------------------------- */

typedef struct {
    bo_slice *items;
    size_t count;
    size_t capacity;
} bo_key_list;

void bo_key_list_init(bo_key_list *list);
void bo_key_list_free(bo_key_list *list);
bool bo_key_list_push(bo_key_list *list, bo_slice key);

/* -- tree ---------------------------------------------------------------- */

typedef enum {
    BO_VARIANT_PLAIN,
    BO_VARIANT_AVL
} bo_variant;

typedef enum {
    BO_TRAVERSAL_INORDER,
    BO_TRAVERSAL_PREORDER,
    BO_TRAVERSAL_POSTORDER,
    BO_TRAVERSAL_LEVEL
} bo_traversal;

typedef struct bo_node {
    bo_slice key;
    bo_slice value;
    struct bo_node *left;
    struct bo_node *right;
    int height;
} bo_node;

typedef struct {
    bo_variant variant;
    bo_node *root;
    size_t size;
    size_t comparisons;
    size_t rotations; /* basic single rotations */
    size_t ll;
    size_t rr;
    size_t lr;
    size_t rl;
    size_t deletes;
    size_t deletes_leaf;
    size_t deletes_one_child;
    size_t deletes_two_children;
} bo_tree;

void bo_tree_init(bo_tree *tree, bo_variant variant);
void bo_tree_clear(bo_tree *tree);
void bo_tree_free(bo_tree *tree);

/* Compares two keys in Unicode code-point order (UTF-8 byte order): -1, 0, 1. */
int bo_compare_keys(const bo_slice *left, const bo_slice *right);

/*
 * Inserts or updates a key. *overwritten is set to true when an existing
 * value was replaced. Returns false (with message) only on allocation failure.
 */
bool bo_tree_insert(bo_tree *tree, bo_slice key, bo_slice value, bool *overwritten,
                    char *message, size_t message_len);

/* Finds a key, counting the comparisons it took; NULL when absent. */
bo_node *bo_tree_find(bo_tree *tree, bo_slice key);
bool bo_tree_contains(bo_tree *tree, bo_slice key);

/* Deletes a key; a missing key fails with "key 'K' not found.". */
bool bo_tree_delete(bo_tree *tree, bo_slice key, char *message, size_t message_len);

bool bo_tree_min(const bo_tree *tree, bo_slice *out_key, char *message, size_t message_len);
bool bo_tree_max(const bo_tree *tree, bo_slice *out_key, char *message, size_t message_len);
bool bo_tree_predecessor(bo_tree *tree, bo_slice key, bo_slice *out_key, char *message,
                         size_t message_len);
bool bo_tree_successor(bo_tree *tree, bo_slice key, bo_slice *out_key, char *message,
                       size_t message_len);

int bo_tree_height(const bo_tree *tree);
bool bo_tree_leaves(const bo_tree *tree, size_t *out);

/* Appends the keys in the requested order. Returns false on allocation failure. */
bool bo_tree_traverse(const bo_tree *tree, bo_traversal order, bo_key_list *out);

/* Appends keys low <= key <= high in ascending order; counts comparisons. */
bool bo_tree_between(bo_tree *tree, bo_slice low, bo_slice high, bo_key_list *out,
                     char *message, size_t message_len);

/* Appends one line per node in pre-order: "<indent>key=value (h=H, bf=B)". */
bool bo_tree_dump(const bo_tree *tree, bo_buffer *out);

/* -- running a program --------------------------------------------------- */

typedef struct {
    bo_buffer output;      /* operation output lines */
    bo_variant variant;
    size_t nodes;
    size_t peak_nodes;
    size_t height;
    size_t leaves;
    size_t operations;
    size_t inserts;
    size_t overwrites;
    size_t deletes;
    size_t deletes_leaf;
    size_t deletes_one_child;
    size_t deletes_two_children;
    size_t lookups;
    size_t comparisons;
    bool has_rotations; /* true for avl; false for plain */
    size_t rotations;
    size_t ll;
    size_t rr;
    size_t lr;
    size_t rl;
    bo_slice *keys; /* final keys in ascending order, pointing into source text */
    size_t key_count;
} bo_result;

/*
 * Runs program on a fresh tree of the named variant ("plain" or "avl"). A
 * runtime failure leaves partial output unreturned and sets message to the
 * complete "NAME: line N, column M: ..." text.
 */
bool bo_execute(const bo_source *source, const bo_program *program, const char *variant,
                bo_result *result, char *message, size_t message_len);

void bo_result_free(bo_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Appends bytes quoted as a JSON string, keeping non-ASCII text readable. */
bool bo_json_quote(bo_buffer *out, const char *text, size_t length);

/* Each renderer appends the complete report into out. */
bool bo_render_stats(const bo_result *result, bo_buffer *out);
bool bo_render_json(const bo_result *result, bo_buffer *out);

#endif
