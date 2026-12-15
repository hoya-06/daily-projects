/*
 * Day 3 — CSV parsing, column profiling and the two reports (core).
 *
 * The rules are the same specification the Python and Java versions implement:
 *
 *   Record   ends at "\r\n", at a bare "\r", or at "\n"; the last one may end
 *            at the end of the document.
 *   Field    either unquoted (no quote, no delimiter, no terminator) or quoted,
 *            where "" inside the quotes is one literal quote and a delimiter, a
 *            terminator or a quote inside them are ordinary characters.
 *   Header   the first record; every name must be non-empty and unique.
 *   Width    every other record must have as many fields as the header.
 *   Number   an integer, or a decimal with at most six fraction digits, with a
 *            magnitude of at most 10^12. Anything else makes its column text.
 *   Mean     printed with two decimals, rounded half away from zero.
 *
 * Numbers are held as scaled 64-bit integers rather than as doubles, so the sum
 * of a column is exact and the three implementations print the same digits:
 * 0.1 + 0.2 is 0.3 here, and 0.30000000000000004 as a double.
 *
 * The functions here never print: results go into caller-supplied buffers and
 * failures into a status code, which keeps the core testable and lets main.c
 * own all console I/O.
 */
#ifndef CSVAGG_H
#define CSVAGG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Recommended size for caller error buffers. */
#define CA_ERROR_LEN 320

/** Fraction digits kept for a decimal value: one unit is 1e-6. */
#define CA_SCALE 1000000

/** Fraction digits a written decimal may have. */
#define CA_FRACTION_DIGITS 6

/** Largest magnitude a numeric value may have. */
#define CA_MAX_MAGNITUDE 1000000000000LL

/** Largest magnitude a scaled value may have, in units of 1e-6. */
#define CA_MAX_UNITS (CA_MAX_MAGNITUDE * CA_SCALE)

/** Status codes returned by this module. */
typedef enum {
    CA_OK = 0,
    CA_ERR_ARGUMENT,     /* NULL or otherwise unusable argument */
    CA_ERR_INVALID_UTF8, /* the input is not valid UTF-8 */
    CA_ERR_NO_MEMORY,    /* an allocation failed */
    CA_ERR_CSV,          /* the document breaks the grammar or the header rules */
    CA_ERR_RANGE         /* a sum that does not fit in 64 bits */
} ca_status;

/* ------------------------------------------------------------------------- */
/* Text                                                                      */
/* ------------------------------------------------------------------------- */

/** A decoded document: its code points. */
typedef struct {
    uint32_t *code_points;
    size_t length;
} ca_text;

/**
 * Decodes @p length bytes at @p data as UTF-8.
 *
 * On #CA_ERR_INVALID_UTF8 the offset of the first invalid sequence is written
 * to @p bad_offset when it is not NULL — the same offset the Python and Java
 * versions report for the same input.
 */
ca_status ca_text_decode(const unsigned char *data, size_t length, ca_text *out,
                         size_t *bad_offset);

/** Releases the code points of @p text and zeroes the struct. */
void ca_text_free(ca_text *text);

/** Number of Unicode code points in the UTF-8 string @p text. */
size_t ca_code_point_length(const char *text);

/* ------------------------------------------------------------------------- */
/* Buffers                                                                   */
/* ------------------------------------------------------------------------- */

/** A growable string buffer. */
typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} ca_buffer;

/** Prepares an empty buffer; always call @c ca_buffer_free afterwards. */
void ca_buffer_init(ca_buffer *buffer);

/** Releases the buffer and zeroes the struct. */
void ca_buffer_free(ca_buffer *buffer);

/** Appends a NUL-terminated string. */
ca_status ca_buffer_append(ca_buffer *buffer, const char *text);

/** Appends @p length bytes of @p text. */
ca_status ca_buffer_append_n(ca_buffer *buffer, const char *text, size_t length);

/** Appends one byte. */
ca_status ca_buffer_append_char(ca_buffer *buffer, char ch);

/** Appends one code point in UTF-8. */
ca_status ca_buffer_append_code_point(ca_buffer *buffer, uint32_t code_point);

/**
 * Turns the value of {@code --delimiter} into one code point.
 *
 * Accepts one printable ASCII character other than a double quote, or one of
 * the names tab, comma, semicolon and pipe (case-insensitive).
 */
bool ca_parse_delimiter(const char *raw, uint32_t *delimiter, char *message,
                        size_t message_len);

/* ------------------------------------------------------------------------- */
/* Parsing                                                                   */
/* ------------------------------------------------------------------------- */

/** A parsed document: the header record and the records under it. */
typedef struct {
    char **header; /* width names, owned */
    size_t width;
    char **cells; /* rows * width fields, row-major, owned */
    size_t rows;
} ca_table;

/**
 * Parses @p text into @p out.
 *
 * On #CA_ERR_CSV or #CA_ERR_NO_MEMORY @p message carries a sentence for the
 * user; a positional one reads "line 2, column 6: ...", counted from 1 with the
 * column in code points. @p message may be NULL when only the status matters.
 */
ca_status ca_csv_parse(const ca_text *text, uint32_t delimiter, ca_table *out,
                       char *message, size_t message_len);

/** Releases everything a parsed table owns and zeroes the struct. */
void ca_table_free(ca_table *table);

/* ------------------------------------------------------------------------- */
/* Numbers                                                                   */
/* ------------------------------------------------------------------------- */

/** Reads @p text as an integer; returns false when it is not one. */
bool ca_parse_integer(const char *text, int64_t *value);

/** Reads @p text as a scaled decimal in units of 1e-6; false when it is not one. */
bool ca_parse_decimal(const char *text, int64_t *units);

/** Renders a stored value into @p buffer; returns the length written. */
size_t ca_format_value(int64_t units, bool decimal, char *buffer, size_t buffer_len);

/** Renders a mean as a fixed two-place decimal; returns the length written. */
size_t ca_format_hundredths(int64_t hundredths, char *buffer, size_t buffer_len);

/** @p numerator / @p denominator rounded to the nearest integer, halves away
 * from zero. @p denominator must be positive. */
int64_t ca_round_half_away(int64_t numerator, int64_t denominator);

/** The mean of @p count values, in hundredths, rounded half away from zero. */
int64_t ca_mean_hundredths(int64_t total, int64_t count, bool decimal);

/* ------------------------------------------------------------------------- */
/* Profiling                                                                 */
/* ------------------------------------------------------------------------- */

/** What kind of value a column holds. */
typedef enum {
    CA_KIND_INTEGER = 0,
    CA_KIND_DECIMAL,
    CA_KIND_TEXT,
    CA_KIND_EMPTY
} ca_kind;

/** The name a report uses for @p kind. */
const char *ca_kind_name(ca_kind kind);

/** What one column of the document contains. */
typedef struct {
    const char *name; /* borrowed from the table */
    ca_kind kind;
    size_t count; /* non-empty values */
    size_t empty;
    size_t distinct;
    bool has_numbers;
    int64_t minimum;
    int64_t maximum;
    int64_t total;
    int64_t mean_hundredths;
} ca_column;

/** Every column of one document, with the source it came from. */
typedef struct {
    const char *source; /* borrowed */
    uint32_t delimiter;
    size_t rows;
    bool include_stats;
    ca_column *columns;
    size_t width;
} ca_profile;

/**
 * Profiles every column of @p table, in header order.
 *
 * A sum that cannot be represented in 64 bits is reported as #CA_ERR_RANGE with
 * a message naming the column, rather than wrapping around to a wrong number.
 */
ca_status ca_profile_table(const ca_table *table, const char *source,
                           uint32_t delimiter, bool include_stats, ca_profile *out,
                           char *message, size_t message_len);

/** Releases what @p profile owns and zeroes the struct. */
void ca_profile_free(ca_profile *profile);

/* ------------------------------------------------------------------------- */
/* Rendering                                                                 */
/* ------------------------------------------------------------------------- */

/** Renders the human-readable report, ending with a newline. */
ca_status ca_render_text(const ca_profile *profile, ca_buffer *out);

/** Renders the same profile as JSON, ending with a newline. */
ca_status ca_render_json(const ca_profile *profile, ca_buffer *out);

/** Quotes @p text as a JSON string, leaving non-ASCII text readable. */
ca_status ca_json_string(ca_buffer *out, const char *text);

#endif /* CSVAGG_H */
