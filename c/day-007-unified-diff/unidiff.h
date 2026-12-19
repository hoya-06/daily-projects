/*
 * Day 7 — LCS-based unified diff generator (C11).
 *
 * A growable byte buffer, strict UTF-8 validation with line splitting, an
 * LCS dynamic-programming edit script, hunk grouping and three renderers
 * (unified diff, stats, JSON), matched byte for byte with the Python and Java
 * versions of the same day.
 *
 * Everything works without external libraries.
 */
#ifndef UNIDIFF_H
#define UNIDIFF_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Upper bound on the LCS table size, in cells (16 million x 4 bytes = 64 MB). */
#define UD_MAX_DP_CELLS 16000000ULL

/* -- growable byte buffer ------------------------------------------------ */

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} ud_buffer;

void ud_buffer_init(ud_buffer *buffer);
void ud_buffer_free(ud_buffer *buffer);
bool ud_buffer_append_n(ud_buffer *buffer, const char *text, size_t length);
bool ud_buffer_append(ud_buffer *buffer, const char *text);
bool ud_buffer_append_char(ud_buffer *buffer, char c);
bool ud_buffer_append_size(ud_buffer *buffer, size_t value);

/* -- lines and files ----------------------------------------------------- */

/* One line of text as a byte slice, and whether it had a terminator. */
typedef struct {
    const char *ptr;
    size_t len;
    bool newline;
} ud_line;

typedef struct {
    char *name;
    unsigned char *data;
    size_t data_len;
    ud_line *lines;
    size_t line_count;
} ud_file;

/*
 * Validates bytes as strict UTF-8 (one leading BOM is dropped), copies them
 * and splits them at LF, CRLF and bare CR. On failure returns false and
 * writes the message into message (without the "Error: " prefix).
 */
bool ud_file_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                        ud_file *file, char *message, size_t message_len);

/*
 * Reads a path (or standard input when source is "-"), then decodes and
 * splits it with ud_file_from_bytes. The display name for standard input is
 * "<stdin>".
 */
bool ud_read_source(const char *source, FILE *stdin_stream, ud_file *file, char *message,
                    size_t message_len);

void ud_file_free(ud_file *file);

/* -- edit script --------------------------------------------------------- */

/* Script operation kinds. */
#define UD_EQUAL ' '
#define UD_DELETE '-'
#define UD_INSERT '+'

typedef struct {
    char kind;
    const ud_line *line;
} ud_op;

typedef struct {
    ud_op *ops;
    size_t count;
} ud_script;

/*
 * Returns the length of the longest common subsequence of two files' lines,
 * or false when the table would exceed UD_MAX_DP_CELLS (message is set).
 */
bool ud_lcs_length(const ud_file *old_file, const ud_file *new_file, size_t *out_length,
                   char *message, size_t message_len);

/*
 * Builds the minimal edit script turning old_file into new_file. Common
 * prefix and suffix lines are matched before the table is built. On failure
 * returns false and writes the message.
 */
bool ud_build_script(const ud_file *old_file, const ud_file *new_file, ud_script *script,
                     char *message, size_t message_len);

void ud_script_free(ud_script *script);

/* -- summary and hunks --------------------------------------------------- */

typedef struct {
    size_t old_start;
    size_t old_count;
    size_t new_start;
    size_t new_count;
    size_t added;
    size_t removed;
    size_t range_start;
    size_t range_end;
} ud_hunk;

typedef struct {
    const ud_file *old_file;
    const ud_file *new_file;
    int context;
    bool identical;
    size_t added;
    size_t removed;
    size_t unchanged;
    ud_hunk *hunks;
    size_t hunk_count;
} ud_summary;

bool ud_build_summary(const ud_file *old_file, const ud_file *new_file, const ud_script *script,
                      int context, ud_summary *summary, char *message, size_t message_len);
void ud_summary_free(ud_summary *summary);

/* Writes "@@ -a,b +c,d @@" into out. */
void ud_format_hunk_header(const ud_hunk *hunk, char *out, size_t out_len);

/* -- renderers ----------------------------------------------------------- */

/* Appends text quoted as a JSON string, keeping non-ASCII text readable. */
bool ud_json_quote(ud_buffer *out, const char *text);

/* Each renderer allocates the complete output into *out (NUL-terminated). */
bool ud_render_diff(const ud_summary *summary, const ud_script *script, char **out);
bool ud_render_stats(const ud_summary *summary, char **out);
bool ud_render_json(const ud_summary *summary, char **out);

/* Text printed after a line that has no terminator. */
#define UD_NO_NEWLINE_MARKER "\\ No newline at end of file"

#endif
