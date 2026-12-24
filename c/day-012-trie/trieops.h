/*
 * Day 12 — character trie (prefix tree) from scratch over Unicode code points (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against a trie whose nodes
 * hold their children as a dynamic array of (code_point, child_index) edges
 * kept sorted ascending by code point; every traversal walks the children in
 * that order, so Python, Java and C produce the same output and counters.
 *
 * Everything works without external libraries.
 */
#ifndef TRIEOPS_H
#define TRIEOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} to_buffer;

void to_buffer_init(to_buffer *buffer);
void to_buffer_free(to_buffer *buffer);
bool to_buffer_append_n(to_buffer *buffer, const char *text, size_t length);
bool to_buffer_append(to_buffer *buffer, const char *text);
bool to_buffer_append_char(to_buffer *buffer, char c);
bool to_buffer_append_size(to_buffer *buffer, size_t value);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} to_slice;

/* Decodes one UTF-8 code point at bytes[index]; returns its byte width. */
size_t to_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point);

/* Appends the UTF-8 encoding of code_point (including U+0000 as one NUL byte). */
bool to_buffer_append_code_point(to_buffer *buffer, uint32_t code_point);

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    to_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} to_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * appends the message (without the "Error: " prefix) to error.
 */
bool to_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          to_source *source, to_buffer *error);

/*
 * Reads a path (or standard input when path is "-"), then decodes and splits
 * it with to_source_from_bytes. The display name for standard input is
 * "<stdin>".
 */
bool to_read_source(const char *path, FILE *stdin_stream, to_source *source, to_buffer *error);

void to_source_free(to_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    TO_INSERT,
    TO_CONTAINS,
    TO_STARTS_WITH,
    TO_COUNT,
    TO_DELETE,
    TO_KEYS,
    TO_LONGEST_PREFIX,
    TO_BUILD,
    TO_SIZE,
    TO_NODES,
    TO_HEIGHT,
    TO_EMPTY,
    TO_CLEAR,
    TO_DUMP
} to_op_kind;

typedef struct {
    to_op_kind kind;
    size_t line;      /* 1-based line number */
    size_t column;    /* 1-based column of the command, in code points */
    to_slice word;    /* unary argument (insert/contains/startsWith/count/delete/keys/longestPrefix) */
    to_slice *words;  /* build words (owned), NULL for other commands */
    size_t word_count;
} to_op;

typedef struct {
    to_op *ops;
    size_t count;
} to_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. The first problem
 * stops the parse and appends the complete "NAME: line N, column M: ..."
 * text to error.
 */
bool to_parse_source(const to_source *source, to_program *program, to_buffer *error);

void to_program_free(to_program *program);

/* -- character trie ------------------------------------------------------ */

typedef struct {
    uint32_t code_point;
    size_t child; /* index into to_trie.nodes */
} to_edge;

typedef struct {
    to_edge *edges; /* sorted ascending by code_point */
    size_t edge_count;
    size_t edge_capacity;
    bool terminal;
    size_t word_count; /* subtree word count, including this node's terminal */
} to_node;

typedef struct {
    to_node *nodes;
    size_t node_count; /* allocated slots in use (dead slots after pruning stay until clear) */
    size_t node_capacity;
    size_t live_nodes; /* live nodes, including the root */
    size_t size;
    size_t inserts;
    size_t duplicates;
    size_t deletes;
    size_t pruned_nodes;
    size_t lookups;
    size_t builds;
    size_t chars_visited;
} to_trie;

typedef struct {
    to_buffer data;    /* concatenated word bytes */
    size_t *offsets;   /* offset of each word inside data */
    size_t *lengths;   /* byte length of each word */
    size_t count;
    size_t capacity;
} to_word_list;

void to_trie_init(to_trie *trie);
void to_trie_free(to_trie *trie);
void to_word_list_init(to_word_list *list);
void to_word_list_free(to_word_list *list);

/* Inserts word; an already stored word only bumps duplicates. False on OOM. */
bool to_trie_insert(to_trie *trie, to_slice word);

/*
 * Removes word and prunes dead nodes bottom-up. *found is false when the word
 * is not stored. Returns false only on allocation failure.
 */
bool to_trie_delete(to_trie *trie, to_slice word, bool *found);

/* Whether word itself is stored. */
bool to_trie_contains(to_trie *trie, to_slice word);

/* Whether at least one stored word begins with prefix. */
bool to_trie_starts_with(to_trie *trie, to_slice prefix);

/* Number of stored words beginning with prefix. */
size_t to_trie_count(to_trie *trie, to_slice prefix);

/*
 * Appends "[w1, w2]\n" listing stored words beginning with prefix in
 * Unicode code-point order ("[]\n" when none). Counts one lookup and one
 * character step per processed code point along prefix.
 */
bool to_trie_keys(to_trie *trie, to_slice prefix, to_buffer *out);

/*
 * Collects every stored word in Unicode code-point order into list (which
 * must be empty or initialised) without touching any counter. False on OOM.
 */
bool to_trie_all_words(const to_trie *trie, to_word_list *list);

/*
 * Finds the longest stored word that is a prefix of text. Appends the word
 * bytes to out (no newline). *found is false when none matches.
 */
bool to_trie_longest_prefix(to_trie *trie, to_slice text, to_buffer *out, bool *found);

/* Maximum depth in edges (0 for an empty trie). */
size_t to_trie_height(const to_trie *trie);

/* Removes every word; counters are kept and the root remains. */
void to_trie_clear(to_trie *trie);

/* Clears the trie and inserts every word of words in order. */
bool to_trie_build(to_trie *trie, const to_slice *words, size_t count);

/* Appends pre-order dump lines (children ascending) to out. */
bool to_trie_dump_lines(const to_trie *trie, to_buffer *out);

/* Appends "[w1, w2]" (no newline) for the words in list. */
bool to_append_word_list(to_buffer *out, const to_word_list *list);

/* -- running a program --------------------------------------------------- */

typedef struct {
    to_buffer output; /* operation output lines */
    size_t size;
    size_t peak_size;
    size_t nodes;
    size_t peak_nodes;
    size_t height;
    size_t operations;
    size_t inserts;
    size_t duplicates;
    size_t deletes;
    size_t pruned_nodes;
    size_t lookups;
    size_t builds;
    size_t chars_visited;
    to_word_list words; /* every stored word in code-point order */
} to_result;

/*
 * Runs program on a fresh trie. A runtime failure leaves partial output
 * unreturned and appends the complete "NAME: line N, column M: ..." text to
 * error. Returns false on runtime failure or allocation failure.
 */
bool to_execute(const to_source *source, const to_program *program, to_result *result,
                to_buffer *error);

void to_result_free(to_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Appends bytes quoted as a JSON string, keeping non-ASCII text readable. */
bool to_json_quote(to_buffer *out, const char *text, size_t length);

/* Each renderer appends the complete report into out. */
bool to_render_stats(const to_result *result, to_buffer *out);
bool to_render_json(const to_result *result, to_buffer *out);

#endif
