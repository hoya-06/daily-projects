/*
 * Day 18 — Huffman coding over Unicode code points (C11).
 *
 * A script is read as strict UTF-8 (one leading BOM dropped, invalid bytes
 * reported with their byte offset), split into lines at LF, CRLF or bare CR
 * and parsed into operations. The operations run against a Huffman coder
 * built entirely from scratch:
 *
 *   - symbols are Unicode code points (uint32_t, decoded from UTF-8, so
 *     Korean, emoji, U+E000 and an embedded NUL are each distinct);
 *   - the frequency table is a sorted array searched and inserted by binary
 *     search (no hash map);
 *   - the tree is built with a hand-written array-backed binary min-heap of
 *     (frequency, order_seq, node_id) entries, ordered by smallest frequency
 *     then smallest sequence number — leaves get sequences 0..n-1 in
 *     code-point order and each merged internal node gets the next strictly
 *     increasing sequence;
 *   - left edges are 0 and right edges 1; codes are read off an iterative
 *     traversal with an explicit stack and listed in Unicode code-point
 *     order; a single-symbol tree gives that symbol the code "0";
 *   - encode prints a bitstring and decode validates every bit strictly.
 *
 * Python, Java and C produce the same output, counters and errors byte for
 * byte.
 */
#ifndef HUFFOPS_H
#define HUFFOPS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} hf_buffer;

void hf_buffer_init(hf_buffer *buffer);
void hf_buffer_free(hf_buffer *buffer);
bool hf_buffer_append_n(hf_buffer *buffer, const char *text, size_t length);
bool hf_buffer_append(hf_buffer *buffer, const char *text);
bool hf_buffer_append_char(hf_buffer *buffer, char c);
bool hf_buffer_append_size(hf_buffer *buffer, size_t value);
bool hf_buffer_append_u64(hf_buffer *buffer, uint64_t value);
bool hf_buffer_append_i64(hf_buffer *buffer, int64_t value);
bool hf_buffer_append_code_point(hf_buffer *buffer, uint32_t code_point);

/* -- byte slices --------------------------------------------------------- */

/* A slice does not own its bytes and is not NUL-terminated. */
typedef struct {
    const char *ptr;
    size_t len;
} hf_slice;

/* Decodes one UTF-8 code point at bytes[index]; returns its byte width. */
size_t hf_decode_utf8(const char *bytes, size_t length, size_t index, uint32_t *code_point);

/* Number of code points in a valid UTF-8 slice. */
size_t hf_count_code_points(const char *text, size_t length);

/* -- decoded sources ----------------------------------------------------- */

typedef struct {
    char *name;      /* display name: the path, or "<stdin>" */
    char *text;      /* decoded UTF-8 (owned), NUL-terminated for convenience */
    size_t text_len;
    hf_slice *lines; /* lines without terminators, pointing into text */
    size_t line_count;
} hf_source;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * appends the message (without the "Error: " prefix) to error.
 */
bool hf_source_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                          hf_source *source, hf_buffer *error);

/*
 * Reads a path (or standard input when path is "-"), then decodes and splits
 * it with hf_source_from_bytes. The display name for standard input is
 * "<stdin>".
 */
bool hf_read_source(const char *path, FILE *stdin_stream, hf_source *source, hf_buffer *error);

void hf_source_free(hf_source *source);

/* -- operations ---------------------------------------------------------- */

typedef enum {
    HF_TEXT,
    HF_CLEAR_TEXT,
    HF_FREQ,
    HF_BUILD,
    HF_CODES,
    HF_ENCODE,
    HF_DECODE,
    HF_TREE,
    HF_DUMP,
    HF_CLEAR
} hf_op_kind;

typedef struct {
    hf_op_kind kind;
    size_t line;      /* 1-based line number */
    size_t column;    /* 1-based column of the command, in code points */
    hf_slice args[1]; /* text / encode / decode token, when present */
    size_t arg_count; /* 0 or 1 */
    uint32_t symbol;  /* freq symbol, else 0 */
    int64_t freq;     /* freq count, else 0 */
} hf_op;

typedef struct {
    hf_op *ops;
    size_t count;
} hf_program;

/*
 * Parses every line of source into program. A line whose first non-blank
 * character is '#' is a comment; blank lines are skipped. text / encode /
 * decode take zero or one token; freq takes a single-code-point symbol and
 * a non-negative int64 count validated at their token columns. The first
 * problem stops the parse and appends the complete "NAME: line N, column M:
 * ..." text to error.
 */
bool hf_parse_source(const hf_source *source, hf_program *program, hf_buffer *error);

void hf_program_free(hf_program *program);

/* -- Huffman coder ------------------------------------------------------- */

/* Largest frequency accepted by freq and by frequency summation. */
#define HF_MAX_FREQUENCY ((int64_t)9223372036854775807LL)

typedef struct {
    uint32_t symbol;
    int64_t freq;
} hf_entry;

typedef struct {
    int64_t freq;
    size_t seq;
    size_t node_id;
} hf_heap_item;

typedef struct {
    int64_t freq;
    size_t seq;
    size_t node_id;
    int left;
    int right;
    int parent;
    int edge_bit;
    bool is_leaf;
    uint32_t symbol;
} hf_node;

typedef struct {
    uint32_t *text;
    size_t text_len;
    size_t text_capacity;

    hf_entry *freqs;
    size_t freq_count;
    size_t freq_capacity;

    hf_node *nodes;
    size_t node_count;
    bool built;
    int root;
    char **codes;      /* aligned with freqs when built */
    size_t *code_lens; /* aligned with freqs when built */
    size_t codes_count;

    /* Cumulative counters (kept across clear). */
    size_t builds;
    size_t heap_pushes;
    size_t heap_pops;
    size_t comparisons;
    size_t merges;
    size_t encodes;
    size_t decodes;
    uint64_t encoded_bits;
    uint64_t decoded_chars;

    /* Last encode result (reset by clear, not by text/freq/build). */
    char *last_encoded;
    size_t last_encoded_len;
    bool has_last_code_length;
    size_t last_code_length;
} hf_solver;

void hf_solver_init(hf_solver *solver);
void hf_solver_free(hf_solver *solver);
/* Drops text, frequencies, tree and lastCodeLength; keeps the counters. */
void hf_solver_clear(hf_solver *solver);

/* text / clearText. */
bool hf_solver_set_text(hf_solver *solver, const hf_slice *text, hf_buffer *message);
void hf_solver_clear_text(hf_solver *solver);
/* freq SYM COUNT (0 removes the symbol); invalidates the built tree. */
bool hf_solver_set_freq(hf_solver *solver, uint32_t symbol, int64_t count, hf_buffer *message);

/* build: builds the deterministic tree and code table. */
bool hf_solver_build(hf_solver *solver, hf_buffer *message);
/* codes / tree / dump: append their lines to out. */
bool hf_solver_codes(const hf_solver *solver, hf_buffer *out, hf_buffer *message);
bool hf_solver_tree(const hf_solver *solver, hf_buffer *out, hf_buffer *message);
bool hf_solver_dump(const hf_solver *solver, hf_buffer *out);
/* encode / decode: append the result line to out. */
bool hf_solver_encode(hf_solver *solver, const hf_slice *text, hf_buffer *out,
                      hf_buffer *message);
bool hf_solver_decode(hf_solver *solver, const hf_slice *bits, hf_buffer *out,
                      hf_buffer *message);

/* -- running a program --------------------------------------------------- */

typedef struct {
    hf_buffer output; /* operation output lines */
    size_t operations;
    size_t builds;
    size_t heap_pushes;
    size_t heap_pops;
    size_t comparisons;
    size_t merges;
    size_t encodes;
    size_t decodes;
    uint64_t encoded_bits;
    uint64_t decoded_chars;
    size_t symbol_count;
    size_t tree_nodes;
    bool has_last_code_length;
    size_t last_code_length;
} hf_result;

/*
 * Runs program on a fresh solver. A runtime failure leaves partial output
 * unreturned and appends the complete "NAME: line N, column M: ..." text to
 * error. Returns false on runtime failure or allocation failure.
 */
bool hf_execute(const hf_source *source, const hf_program *program,
                hf_result *result, hf_buffer *error);

void hf_result_free(hf_result *result);

/* -- renderers ----------------------------------------------------------- */

/* Appends bytes quoted as a JSON string, keeping non-ASCII text readable. */
bool hf_json_quote(hf_buffer *out, const char *text, size_t length);

/* Each renderer appends the complete report into out. */
bool hf_render_stats(const hf_result *result, hf_buffer *out);
bool hf_render_json(const hf_result *result, hf_buffer *out);

#endif
