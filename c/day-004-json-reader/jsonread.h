/*
 * Day 4 — strict JSON reading, path queries and tree summaries (core).
 *
 * The rules are the same specification the Python and Java versions implement:
 *
 *   Value    object, array, string, number, true, false or null.
 *   Object   member names in document order; duplicate names are an error.
 *   Number   RFC 8259 grammar, kept as the literal text that was written.
 *   String   escapes, \uXXXX with surrogate pairs, no raw control characters.
 *   Input    strict UTF-8; one leading U+FEFF is ignored.
 *   Position errors read "line N, column M: ...", counted in code points with
 *            \r\n, bare \r and \n each one line break.
 *
 * The functions here never print: results go into caller-supplied buffers and
 * failures into a status code, which keeps the core testable and lets main.c
 * own all console I/O.
 */
#ifndef JSONREAD_H
#define JSONREAD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Recommended size for caller error buffers. */
#define JR_ERROR_LEN 512

/** Maximum nesting of containers, root included. */
#define JR_MAX_DEPTH 256

/** Code points shown in a longest-string preview before the ellipsis. */
#define JR_PREVIEW_LIMIT 32

/** Status codes returned by this module. */
typedef enum {
    JR_OK = 0,
    JR_ERR_ARGUMENT,       /* NULL or otherwise unusable argument */
    JR_ERR_INVALID_UTF8,   /* the input is not valid UTF-8 */
    JR_ERR_NO_MEMORY,      /* an allocation failed */
    JR_ERR_JSON,           /* the document breaks the JSON grammar */
    JR_ERR_PATH_SYNTAX,    /* --path does not follow the path grammar */
    JR_ERR_PATH_LOOKUP     /* a well-formed path has no value in the document */
} jr_status;

/* ------------------------------------------------------------------------- */
/* Text and buffers                                                          */
/* ------------------------------------------------------------------------- */

/** A decoded document: its code points. */
typedef struct {
    uint32_t *code_points;
    size_t length;
} jr_text;

/**
 * Decodes @p length bytes at @p data as UTF-8.
 *
 * On #JR_ERR_INVALID_UTF8 the byte offset of the first invalid sequence is
 * written to @p bad_offset when it is not NULL — the same offset the Python and
 * Java versions report for the same input.
 */
jr_status jr_text_decode(const unsigned char *data, size_t length, jr_text *out,
                         size_t *bad_offset);

/** Releases the code points of @p text and zeroes the struct. */
void jr_text_free(jr_text *text);

/** A growable byte buffer, always NUL-terminated after its length. */
typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} jr_buffer;

/** Prepares an empty buffer; always call @c jr_buffer_free afterwards. */
void jr_buffer_init(jr_buffer *buffer);

/** Releases the buffer and zeroes the struct. */
void jr_buffer_free(jr_buffer *buffer);

/** Appends a NUL-terminated string. */
jr_status jr_buffer_append(jr_buffer *buffer, const char *text);

/** Appends @p length bytes of @p text (which may contain NUL bytes). */
jr_status jr_buffer_append_n(jr_buffer *buffer, const char *text, size_t length);

/** Appends one byte. */
jr_status jr_buffer_append_char(jr_buffer *buffer, char ch);

/** Appends one code point in UTF-8. */
jr_status jr_buffer_append_code_point(jr_buffer *buffer, uint32_t code_point);

/**
 * Quotes bytes as a JSON string, keeping non-ASCII text readable.
 * @p length lets a string contain U+0000 without ending early.
 */
jr_status jr_buffer_append_json_string(jr_buffer *out, const char *text, size_t length);

/** Number of Unicode code points in @p length bytes of valid UTF-8. */
size_t jr_utf8_length(const char *text, size_t length);

/* ------------------------------------------------------------------------- */
/* Node model                                                                */
/* ------------------------------------------------------------------------- */

/** The six value kinds, in the fixed order the reports print them. */
typedef enum {
    JR_OBJECT = 0,
    JR_ARRAY,
    JR_STRING,
    JR_NUMBER,
    JR_BOOLEAN,
    JR_NULL
} jr_kind;

typedef struct jr_node jr_node;

/** One object member: an owned UTF-8 key and an owned value. */
typedef struct {
    char *key;
    size_t key_length;
    jr_node *value;
} jr_member;

struct jr_node {
    jr_kind kind;
    union {
        bool boolean;
        struct {
            char *literal; /* ASCII, owned */
        } number;
        struct {
            char *data; /* UTF-8 decoded, owned, may contain NUL */
            size_t length;
        } string;
        struct {
            jr_node **items;
            size_t count;
        } array;
        struct {
            jr_member *members;
            size_t count;
        } object;
    } as;
};

/** The name a report uses for @p kind. */
const char *jr_kind_name(jr_kind kind);

/** Releases a node and everything it owns; NULL is allowed. */
void jr_node_free(jr_node *node);

/* ------------------------------------------------------------------------- */
/* Parsing                                                                   */
/* ------------------------------------------------------------------------- */

/**
 * Parses @p text into @p out.
 *
 * On #JR_ERR_JSON @p message carries "line N, column M: ..." for the user.
 * A single leading U+FEFF code point is ignored.
 */
jr_status jr_parse(const jr_text *text, jr_node **out, char *message, size_t message_len);

/* ------------------------------------------------------------------------- */
/* Numbers                                                                   */
/* ------------------------------------------------------------------------- */

/** Compares two valid JSON number literals by exact value; writes -1, 0 or 1 to @p out. */
jr_status jr_compare_numbers(const char *a, const char *b, int *out);

/* ------------------------------------------------------------------------- */
/* Summary                                                                   */
/* ------------------------------------------------------------------------- */

/** Everything the summary report prints. */
typedef struct {
    const char *source;    /* borrowed */
    const char *root_kind; /* static string */
    int depth;
    size_t nodes;
    size_t counts[6];      /* indexed by jr_kind */
    bool has_string;
    size_t longest_length; /* in code points */
    char *longest_preview; /* UTF-8 decoded preview, owned when has_string */
    size_t longest_preview_length;
    bool has_numbers;
    const char *min_number; /* borrowed from the tree */
    const char *max_number; /* borrowed from the tree */
} jr_summary;

/**
 * Computes the deterministic summary of @p root.
 *
 * The summary borrows strings from @p root, so the tree must outlive it; the
 * preview is owned and freed by @c jr_summary_free.
 */
jr_status jr_summarize(const jr_node *root, const char *source, jr_summary *out);

/** Releases what @p summary owns and zeroes the struct. */
void jr_summary_free(jr_summary *summary);

/* ------------------------------------------------------------------------- */
/* Path queries                                                              */
/* ------------------------------------------------------------------------- */

/** One parsed step of a path. */
typedef struct {
    bool is_index;
    char *key; /* owned when !is_index */
    size_t key_length;
    int64_t index;
} jr_segment;

/** A parsed --path value. */
typedef struct {
    jr_segment *segments;
    size_t count;
} jr_path;

/**
 * Parses a path such as @c user.name, @c items[0].price or @c [2].
 *
 * On #JR_ERR_PATH_SYNTAX @p message reads "invalid path '...': ...".
 */
jr_status jr_path_parse(const char *text, jr_path *out, char *message, size_t message_len);

/** Releases the segments of @p path and zeroes the struct. */
void jr_path_free(jr_path *path);

/**
 * Walks @p root along @p path.
 *
 * On #JR_ERR_PATH_LOOKUP @p message reads "path '...': ...".
 */
jr_status jr_path_lookup(const jr_node *root, const jr_path *path, const char *path_text,
                         const jr_node **out, char *message, size_t message_len);

/* ------------------------------------------------------------------------- */
/* Rendering                                                                 */
/* ------------------------------------------------------------------------- */

/** Renders the human-readable summary, ending with a newline. */
jr_status jr_render_summary_text(const jr_summary *summary, jr_buffer *out);

/** Renders the same summary as JSON, ending with a newline. */
jr_status jr_render_summary_json(const jr_summary *summary, jr_buffer *out);

/** Renders a node as compact JSON, preserving number literals and key order. */
jr_status jr_render_compact(const jr_node *node, jr_buffer *out);

/**
 * Renders the value a path selected, ending with a newline.
 *
 * With @p as_json the value is compact JSON. Without it, a string is printed
 * as its decoded text, a number as its literal, a boolean or null as its word,
 * and a container as compact JSON.
 */
jr_status jr_render_selected(const jr_node *node, bool as_json, jr_buffer *out);

#endif /* JSONREAD_H */
