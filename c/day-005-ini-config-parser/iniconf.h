/*
 * Day 5 — strict INI reading, layered overrides and summaries (core).
 *
 * The rules are the same specification the Python and Java versions implement:
 *
 *   File     UTF-8, one leading U+FEFF ignored; lines end at \r\n, bare \r or \n.
 *   Comments a line whose first non-blank character is '#' or ';' is ignored,
 *            and a comment is never stripped from the end of another line.
 *   Section  [name] on a line of its own; the name is trimmed of blanks, may not
 *            be empty, and may not be defined twice in one file.
 *   Pair     key = value; the key may hold no blank, '[', ']' or '.'.
 *   Value    bare (typed as integer, decimal, boolean or string), or quoted with
 *            "..." (backslash escapes) or '...' (literal).
 *   Position errors read "<file>: line N, column M: ..." counted in code points.
 *
 * The functions here never print: results go into caller-supplied buffers and
 * failures into a status code, which keeps the core testable and lets main.c
 * own all console I/O.
 */
#ifndef INICONF_H
#define INICONF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Recommended size for caller error buffers. */
#define IC_ERROR_LEN 512

/** Code points shown in a preview before the ellipsis. */
#define IC_PREVIEW_LIMIT 32

/** Status codes returned by this module. */
typedef enum {
    IC_OK = 0,
    IC_ERR_ARGUMENT,      /* NULL or otherwise unusable argument */
    IC_ERR_INVALID_UTF8,  /* the input is not valid UTF-8 */
    IC_ERR_NO_MEMORY,     /* an allocation failed */
    IC_ERR_INI,           /* a file breaks the INI grammar */
    IC_ERR_QUERY_SYNTAX,  /* --get does not follow the query grammar */
    IC_ERR_QUERY_LOOKUP   /* a well-formed query names no value */
} ic_status;

/* ------------------------------------------------------------------------- */
/* Text and buffers                                                          */
/* ------------------------------------------------------------------------- */

/** A counted UTF-8 string; it may contain NUL bytes. */
typedef struct {
    char *data;
    size_t length;
} ic_text;

/** A decoded document: its code points. */
typedef struct {
    uint32_t *code_points;
    size_t length;
} ic_chars;

/**
 * Decodes @p length bytes at @p data as UTF-8.
 *
 * On #IC_ERR_INVALID_UTF8 the byte offset of the first invalid sequence is
 * written to @p bad_offset when it is not NULL — the same offset the Python and
 * Java versions report for the same input.
 */
ic_status ic_chars_decode(const unsigned char *data, size_t length, ic_chars *out,
                          size_t *bad_offset);

/** Releases the code points of @p chars and zeroes the struct. */
void ic_chars_free(ic_chars *chars);

/** Encodes @p length code points as UTF-8 into @p out; the caller frees it. */
ic_status ic_chars_encode(const uint32_t *code_points, size_t length, ic_text *out);

/** Releases the bytes of @p text and zeroes the struct. */
void ic_text_free(ic_text *text);

/** Number of Unicode code points in @p length bytes of valid UTF-8. */
size_t ic_utf8_length(const char *text, size_t length);

/** Copies @p length bytes of @p text into a fresh allocation. */
ic_status ic_text_copy(const char *text, size_t length, ic_text *out);

/** A growable byte buffer, always NUL-terminated after its length. */
typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} ic_buffer;

/** Prepares an empty buffer; always call @c ic_buffer_free afterwards. */
void ic_buffer_init(ic_buffer *buffer);

/** Releases the buffer and zeroes the struct. */
void ic_buffer_free(ic_buffer *buffer);

/** Appends @p length bytes of @p text (which may contain NUL bytes). */
ic_status ic_buffer_append(ic_buffer *buffer, const char *text, size_t length);

/** Appends a NUL-terminated string. */
ic_status ic_buffer_append_string(ic_buffer *buffer, const char *text);

/** Appends one byte. */
ic_status ic_buffer_append_char(ic_buffer *buffer, char ch);

/** Appends one code point in UTF-8. */
ic_status ic_buffer_append_code_point(ic_buffer *buffer, uint32_t code_point);

/** Appends an unsigned decimal number. */
ic_status ic_buffer_append_size(ic_buffer *buffer, size_t value);

/** Appends @p text quoted as a JSON string, keeping non-ASCII text readable. */
ic_status ic_buffer_append_json_string(ic_buffer *buffer, const char *text, size_t length);

/* ------------------------------------------------------------------------- */
/* Values                                                                    */
/* ------------------------------------------------------------------------- */

/** The four value kinds, in the fixed order the reports print them. */
typedef enum {
    IC_INTEGER = 0,
    IC_DECIMAL,
    IC_BOOLEAN,
    IC_STRING
} ic_kind;

/** One configuration value: its kind and the text that was written. */
typedef struct {
    ic_kind kind;
    ic_text text;
} ic_value;

/** The name a report uses for @p kind. */
const char *ic_kind_name(ic_kind kind);

/** Whether @p length bytes at @p text are {@code -?} then {@code 0} or [1-9][0-9]*. */
bool ic_is_integer_literal(const char *text, size_t length);

/** Whether @p text is an integer part, a point, and at least one digit. */
bool ic_is_decimal_literal(const char *text, size_t length);

/** Types a bare value and stores it in @p out. */
ic_status ic_value_infer(const char *text, size_t length, ic_value *out);

/** Stores @p text as a string value, whatever it looks like. */
ic_status ic_value_string(const char *text, size_t length, ic_value *out);

/** Releases what @p value owns and zeroes the struct. */
void ic_value_free(ic_value *value);

/* ------------------------------------------------------------------------- */
/* The merged configuration                                                  */
/* ------------------------------------------------------------------------- */

/** One key of a section and the value it finally holds. */
typedef struct {
    char *name;
    size_t name_length;
    ic_value value;
} ic_key;

/** One section: its name and its keys in first-definition order. */
typedef struct {
    char *name;
    size_t name_length;
    ic_key *keys;
    size_t count;
    size_t capacity;
} ic_section;

/** The sections of every layer, merged; the global section has the empty name. */
typedef struct {
    char **sources;
    size_t source_count;
    size_t source_capacity;
    ic_section **sections;
    size_t count;
    size_t capacity;
    size_t overrides;
} ic_config;

/** Prepares an empty configuration; always call @c ic_config_free afterwards. */
void ic_config_init(ic_config *config);

/** Releases everything @p config owns and zeroes the struct. */
void ic_config_free(ic_config *config);

/**
 * Parses one decoded file and merges it into @p config.
 *
 * On #IC_ERR_INI @p message carries "<file>: line N, column M: ..." for the user.
 */
ic_status ic_config_read(ic_config *config, const char *source, const ic_chars *text,
                         char *message, size_t message_len);

/** The section named @p length bytes at @p name, or NULL. */
ic_section *ic_config_section(const ic_config *config, const char *name, size_t length);

/** How many keys the merged configuration holds. */
size_t ic_config_key_count(const ic_config *config);

/* ------------------------------------------------------------------------- */
/* Summary                                                                   */
/* ------------------------------------------------------------------------- */

/** One section line of the report. */
typedef struct {
    char *name;        /* NULL for the global section */
    size_t name_length;
    bool is_global;
    size_t keys;
} ic_section_count;

/** Everything the summary report prints. */
typedef struct {
    size_t section_count;
    size_t key_count;
    size_t global_key_count;
    size_t section_key_count;
    size_t type_counts[4];
    size_t overrides;
    bool has_key;
    ic_text longest_key;   /* owned when has_key */
    size_t longest_key_length;
    bool has_value;
    ic_text longest_value; /* owned when has_value */
    size_t longest_value_length;
    ic_section_count *sections;
    size_t section_entries;
} ic_summary;

/** Computes the deterministic summary of @p config. */
ic_status ic_summarize(const ic_config *config, ic_summary *out);

/** Releases what @p summary owns and zeroes the struct. */
void ic_summary_free(ic_summary *summary);

/* ------------------------------------------------------------------------- */
/* Queries                                                                   */
/* ------------------------------------------------------------------------- */

/**
 * Validates a --get query.
 *
 * On #IC_ERR_QUERY_SYNTAX @p message reads "invalid query '...': ...".
 */
ic_status ic_query_check(const char *text, char *message, size_t message_len);

/**
 * Finds the value @p text names.
 *
 * On #IC_ERR_QUERY_LOOKUP @p message reads "query '...': ...".
 */
ic_status ic_query_resolve(const ic_config *config, const char *text, const ic_value **out,
                           char *message, size_t message_len);

/* ------------------------------------------------------------------------- */
/* Rendering                                                                 */
/* ------------------------------------------------------------------------- */

/** Renders the human-readable summary, ending with a newline. */
ic_status ic_render_summary_text(const ic_config *config, const ic_summary *summary,
                                 ic_buffer *out);

/** Renders the same summary as JSON, ending with a newline. */
ic_status ic_render_summary_json(const ic_config *config, const ic_summary *summary,
                                 ic_buffer *out);

/**
 * Renders a selected value, ending with a newline.
 *
 * With @p as_json a string is quoted, a number printed as its literal and a
 * boolean as its word; without it every kind prints the text that was written.
 */
ic_status ic_render_value(const ic_value *value, bool as_json, ic_buffer *out);

#endif /* INICONF_H */
