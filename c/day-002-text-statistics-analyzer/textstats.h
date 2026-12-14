/*
 * Day 2 — text statistics and word frequency analysis (core).
 *
 * The rules are the same specification the Python and Java versions implement:
 *
 *   Line      text ends a line at '\n'; a trailing newline does not open an
 *             extra empty line, and text without one still has a last line.
 *   Word      a maximal run of letters, digits and underscores. An apostrophe
 *             (' or U+2019) belongs to the word only between two of those.
 *   Sentence  ends at a run of '.', '!' or '?' followed by whitespace or the
 *             end of the text, and only when a word character has appeared
 *             since the previous sentence ended.
 *   Character one Unicode code point.
 *   Byte      one byte of the UTF-8 encoding.
 *   Space     exactly the six ASCII whitespace characters.
 *
 * No Unicode database is linked in: `ts_is_word_char` consults a curated table
 * of letter ranges (Latin, Greek, Cyrillic, Hebrew, Arabic, Devanagari, Thai,
 * kana, CJK, Hangul) plus the common non-ASCII digit ranges. Text outside those
 * ranges — emoji, symbols, punctuation — separates words, which is what the
 * Python and Java versions decide with their own Unicode tables.
 *
 * The functions here never print: results go into caller-supplied buffers and
 * failures into a status code, which keeps the core testable and lets main.c
 * own all console I/O.
 */
#ifndef TEXTSTATS_H
#define TEXTSTATS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Recommended size for caller error buffers. */
#define TS_ERROR_LEN 320

/** Status codes returned by this module. */
typedef enum {
    TS_OK = 0,
    TS_ERR_ARGUMENT,     /* NULL or otherwise unusable argument */
    TS_ERR_INVALID_UTF8, /* the input is not valid UTF-8 */
    TS_ERR_NO_MEMORY     /* an allocation failed */
} ts_status;

/* ------------------------------------------------------------------------- */
/* Text                                                                      */
/* ------------------------------------------------------------------------- */

/** A decoded document: its code points and the size of the source bytes. */
typedef struct {
    uint32_t *code_points;
    size_t length; /* code points */
    size_t bytes;  /* bytes of the UTF-8 source */
} ts_text;

/**
 * Decodes @p length bytes at @p data as UTF-8.
 *
 * On #TS_ERR_INVALID_UTF8 the offset of the first invalid sequence is written
 * to @p bad_offset when it is not NULL — the same offset the Python and Java
 * versions report for the same input.
 */
ts_status ts_text_decode(const unsigned char *data, size_t length, ts_text *out,
                         size_t *bad_offset);

/** Releases the code points of @p text and zeroes the struct. */
void ts_text_free(ts_text *text);

/** True for letters, decimal digits and '_' — the characters of a word. */
bool ts_is_word_char(uint32_t code_point);

/** True for the apostrophes that may sit inside a word (' and U+2019). */
bool ts_is_apostrophe(uint32_t code_point);

/** True for '.', '!' and '?'. */
bool ts_is_terminator(uint32_t code_point);

/** True for the six ASCII whitespace characters. */
bool ts_is_space(uint32_t code_point);

/* ------------------------------------------------------------------------- */
/* Counting                                                                  */
/* ------------------------------------------------------------------------- */

/** The five numbers reported for one input. */
typedef struct {
    size_t lines;
    size_t words;
    size_t characters;
    size_t bytes;
    size_t sentences;
} ts_metrics;

/** Number of lines in @p text. */
size_t ts_count_lines(const ts_text *text);

/** Number of sentences in @p text. */
size_t ts_count_sentences(const ts_text *text);

/** Number of Unicode code points in the UTF-8 string @p text. */
size_t ts_code_point_length(const char *text);

/** The words of a document, in order of appearance. */
typedef struct {
    char **items;
    size_t length;
    size_t capacity;
} ts_tokens;

/** Splits @p text into words. */
ts_status ts_tokenize(const ts_text *text, ts_tokens *out);

/** Releases the words and zeroes the struct. */
void ts_tokens_free(ts_tokens *tokens);

/* ------------------------------------------------------------------------- */
/* Frequencies                                                               */
/* ------------------------------------------------------------------------- */

/** One word and how often it occurs. */
typedef struct {
    char *word;
    size_t count;
} ts_word_count;

/** Every distinct word of a document, best ranked first. */
typedef struct {
    ts_word_count *items;
    size_t length;
    size_t capacity;
} ts_frequencies;

/**
 * Counts @p tokens and ranks them: higher count first, ties by the word itself
 * in code point order (which byte order of UTF-8 preserves).
 */
ts_status ts_count_frequencies(const ts_tokens *tokens, bool ignore_case,
                               ts_frequencies *out);

/** Releases the words and zeroes the struct. */
void ts_frequencies_free(ts_frequencies *frequencies);

/** Sorts @p frequencies into report order. */
void ts_frequencies_sort(ts_frequencies *frequencies);

/* ------------------------------------------------------------------------- */
/* Analysis                                                                  */
/* ------------------------------------------------------------------------- */

/** Everything a report needs, computed once. */
typedef struct {
    const char *source;
    ts_metrics metrics;
    ts_frequencies frequencies;
    size_t top;
    bool ignore_case;
} ts_analysis;

/**
 * Measures @p text and ranks its words in one pass over the tokens.
 *
 * @p top must be at least 1; @p source is borrowed, not copied.
 */
ts_status ts_analyze(const char *source, const ts_text *text, size_t top,
                     bool ignore_case, ts_analysis *out);

/** Releases what @p analysis owns. */
void ts_analysis_free(ts_analysis *analysis);

/** How many words the report lists: the smaller of @c top and the distinct count. */
size_t ts_shown_count(const ts_analysis *analysis);

/** True when words were counted case-insensitively. */
bool ts_analysis_ignore_case(const ts_analysis *analysis);

/* ------------------------------------------------------------------------- */
/* Rendering                                                                 */
/* ------------------------------------------------------------------------- */

/** A growable string buffer. */
typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} ts_buffer;

/** Prepares an empty buffer; always call @c ts_buffer_free afterwards. */
void ts_buffer_init(ts_buffer *buffer);

/** Releases the buffer and zeroes the struct. */
void ts_buffer_free(ts_buffer *buffer);

/** Appends @p text to @p buffer (a convenience for tests and callers). */
ts_status ts_buffer_append(ts_buffer *buffer, const char *text);

/** Renders the human-readable report, ending with a newline. */
ts_status ts_render_text(const ts_analysis *analysis, ts_buffer *out);

/** Renders the same report as JSON, ending with a newline. */
ts_status ts_render_json(const ts_analysis *analysis, ts_buffer *out);

/** Quotes @p text as a JSON string, leaving non-ASCII text readable. */
ts_status ts_json_string(ts_buffer *out, const char *text);

/** Right-pads @p text with spaces to @p width code points. */
ts_status ts_pad_right(ts_buffer *out, const char *text, size_t width);

#endif /* TEXTSTATS_H */
