/*
 * Day 7 — LCS-based unified diff generator (C11), implementation.
 *
 * Sections:
 *   1. growable byte buffer
 *   2. strict UTF-8 validation (byte offset of the first bad sequence)
 *   3. line splitting (LF, CRLF, bare CR; one leading BOM dropped)
 *   4. LCS dynamic programming and the edit script
 *   5. hunk grouping and summary counts
 *   6. text, stats and JSON renderers
 */
#include "unidiff.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

/* 1. Growable byte buffer ------------------------------------------------- */

void ud_buffer_init(ud_buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void ud_buffer_free(ud_buffer *buffer)
{
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool buffer_reserve(ud_buffer *buffer, size_t extra)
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

bool ud_buffer_append_n(ud_buffer *buffer, const char *text, size_t length)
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

bool ud_buffer_append(ud_buffer *buffer, const char *text)
{
    return ud_buffer_append_n(buffer, text, strlen(text));
}

bool ud_buffer_append_char(ud_buffer *buffer, char c)
{
    return ud_buffer_append_n(buffer, &c, 1);
}

bool ud_buffer_append_size(ud_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    if (written < 0) {
        return false;
    }
    return ud_buffer_append_n(buffer, digits, (size_t)written);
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

/* 3. Lines and files ------------------------------------------------------ */

static size_t count_lines(const unsigned char *data, size_t start, size_t length)
{
    size_t count = 0;
    size_t index = start;
    size_t line_start = start;
    while (index < length) {
        if (data[index] == '\n') {
            count++;
            index++;
            line_start = index;
        } else if (data[index] == '\r') {
            count++;
            index++;
            if (index < length && data[index] == '\n') {
                index++;
            }
            line_start = index;
        } else {
            index++;
        }
    }
    if (line_start < length) {
        count++;
    }
    return count;
}

bool ud_file_from_bytes(const unsigned char *bytes, size_t length, const char *name,
                        ud_file *file, char *message, size_t message_len)
{
    memset(file, 0, sizeof *file);
    if (!validate_utf8(bytes, length, name, message, message_len)) {
        return false;
    }
    file->name = duplicate_string(name);
    if (file->name == NULL) {
        snprintf(message, message_len, "%s", "out of memory while reading the input.");
        return false;
    }
    if (length > 0) {
        file->data = malloc(length);
        if (file->data == NULL) {
            snprintf(message, message_len, "%s", "out of memory while reading the input.");
            ud_file_free(file);
            return false;
        }
        memcpy(file->data, bytes, length);
    }
    file->data_len = length;

    size_t start = 0;
    if (length >= 3 && file->data[0] == 0xEF && file->data[1] == 0xBB
        && file->data[2] == 0xBF) {
        start = 3;
    }

    size_t line_count = count_lines(file->data, start, length);
    if (line_count > 0) {
        file->lines = malloc(line_count * sizeof(ud_line));
        if (file->lines == NULL) {
            snprintf(message, message_len, "%s", "out of memory while reading the input.");
            ud_file_free(file);
            return false;
        }
        size_t index = start;
        size_t line_start = start;
        size_t number = 0;
        while (index < length) {
            if (file->data[index] == '\n') {
                file->lines[number].ptr = (const char *)file->data + line_start;
                file->lines[number].len = index - line_start;
                file->lines[number].newline = true;
                number++;
                index++;
                line_start = index;
            } else if (file->data[index] == '\r') {
                file->lines[number].ptr = (const char *)file->data + line_start;
                file->lines[number].len = index - line_start;
                file->lines[number].newline = true;
                number++;
                index++;
                if (index < length && file->data[index] == '\n') {
                    index++;
                }
                line_start = index;
            } else {
                index++;
            }
        }
        if (line_start < length) {
            file->lines[number].ptr = (const char *)file->data + line_start;
            file->lines[number].len = length - line_start;
            file->lines[number].newline = false;
            number++;
        }
        file->line_count = number;
    }
    return true;
}

static bool read_stream(FILE *stream, ud_buffer *buffer, char *message, size_t message_len)
{
    unsigned char chunk[4096];
    for (;;) {
        size_t read = fread(chunk, 1, sizeof chunk, stream);
        if (read > 0 && !ud_buffer_append_n(buffer, (const char *)chunk, read)) {
            snprintf(message, message_len, "%s", "out of memory while reading the input.");
            return false;
        }
        if (read < sizeof chunk) {
            if (ferror(stream)) {
                snprintf(message, message_len, "%s", strerror(errno));
                return false;
            }
            break;
        }
    }
    return true;
}

bool ud_read_source(const char *source, FILE *stdin_stream, ud_file *file, char *message,
                    size_t message_len)
{
    ud_buffer bytes;
    ud_buffer_init(&bytes);
    const char *name = source;

    if (strcmp(source, "-") == 0) {
        name = "<stdin>";
        char reason[256];
        reason[0] = '\0';
        if (!read_stream(stdin_stream, &bytes, reason, sizeof reason)) {
            snprintf(message, message_len, "cannot read <stdin>: %s", reason);
            ud_buffer_free(&bytes);
            return false;
        }
    } else {
        FILE *stream = fopen(source, "rb");
        if (stream == NULL) {
            snprintf(message, message_len, "cannot read '%s': %s", source, strerror(errno));
            ud_buffer_free(&bytes);
            return false;
        }
        char reason[256];
        reason[0] = '\0';
        bool ok = read_stream(stream, &bytes, reason, sizeof reason);
        fclose(stream);
        if (!ok) {
            snprintf(message, message_len, "cannot read '%s': %s", source, reason);
            ud_buffer_free(&bytes);
            return false;
        }
    }

    bool ok = ud_file_from_bytes((const unsigned char *)(bytes.data == NULL ? "" : bytes.data),
                                 bytes.length, name, file, message, message_len);
    ud_buffer_free(&bytes);
    return ok;
}

void ud_file_free(ud_file *file)
{
    free(file->name);
    free(file->data);
    free(file->lines);
    memset(file, 0, sizeof *file);
}

/* 4. LCS dynamic programming and the edit script -------------------------- */

static bool lines_equal(const ud_line *left, const ud_line *right)
{
    if (left->newline != right->newline || left->len != right->len) {
        return false;
    }
    if (left->len > 0 && memcmp(left->ptr, right->ptr, left->len) != 0) {
        return false;
    }
    return true;
}

static uint64_t table_cells(size_t rows, size_t cols)
{
    if (cols != 0 && rows > UINT64_MAX / cols) {
        return UINT64_MAX;
    }
    return (uint64_t)rows * (uint64_t)cols;
}

static bool check_table_limit(size_t rows, size_t cols, char *message, size_t message_len)
{
    uint64_t cells = table_cells(rows, cols);
    if (cells > UD_MAX_DP_CELLS) {
        snprintf(message, message_len,
                 "comparison needs an LCS table of %llu cells (limit %llu).",
                 (unsigned long long)cells, (unsigned long long)UD_MAX_DP_CELLS);
        return false;
    }
    return true;
}

bool ud_lcs_length(const ud_file *old_file, const ud_file *new_file, size_t *out_length,
                   char *message, size_t message_len)
{
    size_t old_count = old_file->line_count;
    size_t new_count = new_file->line_count;
    if (old_count == 0 || new_count == 0) {
        *out_length = 0;
        return true;
    }
    size_t width = new_count + 1;
    if (!check_table_limit(old_count + 1, width, message, message_len)) {
        return false;
    }
    uint64_t cells = table_cells(old_count + 1, width);
    uint32_t *dp = calloc((size_t)cells, sizeof(uint32_t));
    if (dp == NULL) {
        snprintf(message, message_len, "%s", "out of memory while comparing.");
        return false;
    }
    for (size_t i = old_count; i-- > 0;) {
        size_t base = i * width;
        size_t next_base = base + width;
        const ud_line *old_line = &old_file->lines[i];
        for (size_t j = new_count; j-- > 0;) {
            if (lines_equal(old_line, &new_file->lines[j])) {
                dp[base + j] = dp[next_base + j + 1] + 1;
            } else {
                uint32_t down = dp[next_base + j];
                uint32_t right = dp[base + j + 1];
                dp[base + j] = down >= right ? down : right;
            }
        }
    }
    *out_length = dp[0];
    free(dp);
    return true;
}

static bool script_push(ud_script *script, size_t capacity, char kind, const ud_line *line)
{
    if (script->count >= capacity) {
        return false;
    }
    script->ops[script->count].kind = kind;
    script->ops[script->count].line = line;
    script->count++;
    return true;
}

bool ud_build_script(const ud_file *old_file, const ud_file *new_file, ud_script *script,
                     char *message, size_t message_len)
{
    memset(script, 0, sizeof *script);
    size_t old_count = old_file->line_count;
    size_t new_count = new_file->line_count;
    const ud_line *old = old_file->lines;
    const ud_line *fresh = new_file->lines;

    size_t prefix = 0;
    size_t limit = old_count < new_count ? old_count : new_count;
    while (prefix < limit && lines_equal(&old[prefix], &fresh[prefix])) {
        prefix++;
    }

    size_t suffix = 0;
    while (suffix < old_count - prefix && suffix < new_count - prefix
           && lines_equal(&old[old_count - 1 - suffix], &fresh[new_count - 1 - suffix])) {
        suffix++;
    }

    size_t mid_old = old_count - prefix - suffix;
    size_t mid_new = new_count - prefix - suffix;
    size_t width = mid_new + 1;
    if (!check_table_limit(mid_old + 1, width, message, message_len)) {
        return false;
    }
    uint64_t cells = table_cells(mid_old + 1, width);
    uint32_t *dp = calloc((size_t)cells, sizeof(uint32_t));
    if (dp == NULL) {
        snprintf(message, message_len, "%s", "out of memory while comparing.");
        return false;
    }

    for (size_t i = mid_old; i-- > 0;) {
        size_t base = i * width;
        size_t next_base = base + width;
        const ud_line *old_line = &old[prefix + i];
        for (size_t j = mid_new; j-- > 0;) {
            if (lines_equal(old_line, &fresh[prefix + j])) {
                dp[base + j] = dp[next_base + j + 1] + 1;
            } else {
                uint32_t down = dp[next_base + j];
                uint32_t right = dp[base + j + 1];
                dp[base + j] = down >= right ? down : right;
            }
        }
    }

    size_t capacity = old_count + new_count;
    if (capacity > 0) {
        script->ops = malloc(capacity * sizeof(ud_op));
        if (script->ops == NULL) {
            free(dp);
            snprintf(message, message_len, "%s", "out of memory while comparing.");
            return false;
        }
    }

    bool ok = true;
    for (size_t index = 0; ok && index < prefix; index++) {
        ok = script_push(script, capacity, UD_EQUAL, &old[index]);
    }
    size_t i = 0;
    size_t j = 0;
    while (ok && i < mid_old && j < mid_new) {
        if (lines_equal(&old[prefix + i], &fresh[prefix + j])) {
            ok = script_push(script, capacity, UD_EQUAL, &old[prefix + i]);
            i++;
            j++;
        } else if (dp[(i + 1) * width + j] >= dp[i * width + j + 1]) {
            ok = script_push(script, capacity, UD_DELETE, &old[prefix + i]);
            i++;
        } else {
            ok = script_push(script, capacity, UD_INSERT, &fresh[prefix + j]);
            j++;
        }
    }
    while (ok && i < mid_old) {
        ok = script_push(script, capacity, UD_DELETE, &old[prefix + i]);
        i++;
    }
    while (ok && j < mid_new) {
        ok = script_push(script, capacity, UD_INSERT, &fresh[prefix + j]);
        j++;
    }
    for (size_t offset = 0; ok && offset < suffix; offset++) {
        ok = script_push(script, capacity, UD_EQUAL, &old[old_count - suffix + offset]);
    }
    free(dp);
    if (!ok) {
        ud_script_free(script);
        snprintf(message, message_len, "%s", "out of memory while comparing.");
    }
    return ok;
}

void ud_script_free(ud_script *script)
{
    free(script->ops);
    script->ops = NULL;
    script->count = 0;
}

/* 5. Hunk grouping and summary counts ------------------------------------- */

static void fill_hunk(ud_summary *summary, const ud_script *script, size_t start, size_t end,
                      size_t *position, size_t *old_before, size_t *new_before)
{
    while (*position < start) {
        char kind = script->ops[*position].kind;
        if (kind != UD_INSERT) {
            (*old_before)++;
        }
        if (kind != UD_DELETE) {
            (*new_before)++;
        }
        (*position)++;
    }
    size_t old_count = 0;
    size_t new_count = 0;
    size_t added = 0;
    size_t removed = 0;
    for (size_t index = start; index < end; index++) {
        char kind = script->ops[index].kind;
        if (kind == UD_EQUAL) {
            old_count++;
            new_count++;
        } else if (kind == UD_DELETE) {
            old_count++;
            removed++;
        } else {
            new_count++;
            added++;
        }
    }
    ud_hunk *hunk = &summary->hunks[summary->hunk_count++];
    hunk->old_start = old_count > 0 ? *old_before + 1 : *old_before;
    hunk->new_start = new_count > 0 ? *new_before + 1 : *new_before;
    hunk->old_count = old_count;
    hunk->new_count = new_count;
    hunk->added = added;
    hunk->removed = removed;
    hunk->range_start = start;
    hunk->range_end = end;
    *old_before += old_count;
    *new_before += new_count;
    *position = end;
}

bool ud_build_summary(const ud_file *old_file, const ud_file *new_file,
                      const ud_script *script, int context, ud_summary *summary, char *message,
                      size_t message_len)
{
    memset(summary, 0, sizeof *summary);
    summary->old_file = old_file;
    summary->new_file = new_file;
    summary->context = context;

    size_t changes = 0;
    for (size_t index = 0; index < script->count; index++) {
        char kind = script->ops[index].kind;
        if (kind == UD_INSERT) {
            summary->added++;
            changes++;
        } else if (kind == UD_DELETE) {
            summary->removed++;
            changes++;
        } else {
            summary->unchanged++;
        }
    }
    summary->identical = summary->added == 0 && summary->removed == 0;
    if (changes == 0) {
        return true;
    }

    summary->hunks = malloc(changes * sizeof(ud_hunk));
    if (summary->hunks == NULL) {
        snprintf(message, message_len, "%s", "out of memory while comparing.");
        return false;
    }

    size_t first = 0;
    while (first < script->count && script->ops[first].kind == UD_EQUAL) {
        first++;
    }
    size_t span = (size_t)context;
    size_t length = script->count;
    size_t start = first > span ? first - span : 0;
    size_t end = first + span + 1;
    if (end > length) {
        end = length;
    }

    size_t position = 0;
    size_t old_before = 0;
    size_t new_before = 0;
    for (size_t index = first + 1; index < length; index++) {
        if (script->ops[index].kind == UD_EQUAL) {
            continue;
        }
        size_t next_start = index > span ? index - span : 0;
        size_t next_end = index + span + 1;
        if (next_end > length) {
            next_end = length;
        }
        if (next_start <= end) {
            if (next_end > end) {
                end = next_end;
            }
        } else {
            fill_hunk(summary, script, start, end, &position, &old_before, &new_before);
            start = next_start;
            end = next_end;
        }
    }
    fill_hunk(summary, script, start, end, &position, &old_before, &new_before);
    return true;
}

void ud_summary_free(ud_summary *summary)
{
    free(summary->hunks);
    summary->hunks = NULL;
    summary->hunk_count = 0;
}

void ud_format_hunk_header(const ud_hunk *hunk, char *out, size_t out_len)
{
    snprintf(out, out_len, "@@ -%zu,%zu +%zu,%zu @@", hunk->old_start, hunk->old_count,
             hunk->new_start, hunk->new_count);
}

/* 6. Renderers ------------------------------------------------------------ */

bool ud_json_quote(ud_buffer *out, const char *text)
{
    if (!ud_buffer_append_char(out, '"')) {
        return false;
    }
    for (const unsigned char *cursor = (const unsigned char *)text; *cursor != '\0'; cursor++) {
        unsigned char c = *cursor;
        bool ok = true;
        switch (c) {
        case '"':
            ok = ud_buffer_append(out, "\\\"");
            break;
        case '\\':
            ok = ud_buffer_append(out, "\\\\");
            break;
        case '\n':
            ok = ud_buffer_append(out, "\\n");
            break;
        case '\r':
            ok = ud_buffer_append(out, "\\r");
            break;
        case '\t':
            ok = ud_buffer_append(out, "\\t");
            break;
        case '\b':
            ok = ud_buffer_append(out, "\\b");
            break;
        case '\f':
            ok = ud_buffer_append(out, "\\f");
            break;
        default:
            if (c < 0x20) {
                char escape[7];
                snprintf(escape, sizeof escape, "\\u00%02x", (unsigned int)c);
                ok = ud_buffer_append_n(out, escape, 6);
            } else {
                ok = ud_buffer_append_char(out, (char)c);
            }
            break;
        }
        if (!ok) {
            return false;
        }
    }
    return ud_buffer_append_char(out, '"');
}

bool ud_render_diff(const ud_summary *summary, const ud_script *script, char **out)
{
    ud_buffer buffer;
    ud_buffer_init(&buffer);
    bool ok = true;
    if (summary->hunk_count == 0) {
        ok = ud_buffer_append(&buffer, "");
    } else {
        ok = ud_buffer_append(&buffer, "--- ")
             && ud_buffer_append(&buffer, summary->old_file->name)
             && ud_buffer_append(&buffer, "\n+++ ")
             && ud_buffer_append(&buffer, summary->new_file->name)
             && ud_buffer_append_char(&buffer, '\n');
        for (size_t number = 0; ok && number < summary->hunk_count; number++) {
            const ud_hunk *hunk = &summary->hunks[number];
            char header[128];
            ud_format_hunk_header(hunk, header, sizeof header);
            ok = ud_buffer_append(&buffer, header) && ud_buffer_append_char(&buffer, '\n');
            for (size_t index = hunk->range_start; ok && index < hunk->range_end; index++) {
                const ud_op *op = &script->ops[index];
                ok = ud_buffer_append_char(&buffer, op->kind)
                     && ud_buffer_append_n(&buffer, op->line->ptr, op->line->len)
                     && ud_buffer_append_char(&buffer, '\n');
                if (ok && !op->line->newline) {
                    ok = ud_buffer_append(&buffer, UD_NO_NEWLINE_MARKER)
                         && ud_buffer_append_char(&buffer, '\n');
                }
            }
        }
    }
    if (!ok) {
        ud_buffer_free(&buffer);
        return false;
    }
    *out = buffer.data;
    return true;
}

static bool append_row(ud_buffer *buffer, const char *key, const char *value)
{
    if (!ud_buffer_append(buffer, key)) {
        return false;
    }
    size_t length = strlen(key);
    for (size_t index = length; index < 12; index++) {
        if (!ud_buffer_append_char(buffer, ' ')) {
            return false;
        }
    }
    return ud_buffer_append(buffer, "  ") && ud_buffer_append(buffer, value)
           && ud_buffer_append_char(buffer, '\n');
}

static bool append_number_row(ud_buffer *buffer, const char *key, size_t value)
{
    char digits[32];
    snprintf(digits, sizeof digits, "%zu", value);
    return append_row(buffer, key, digits);
}

bool ud_render_stats(const ud_summary *summary, char **out)
{
    ud_buffer buffer;
    ud_buffer_init(&buffer);
    char context_digits[32];
    snprintf(context_digits, sizeof context_digits, "%d", summary->context);

    bool ok = append_row(&buffer, "old", summary->old_file->name)
              && append_row(&buffer, "new", summary->new_file->name)
              && append_row(&buffer, "identical", summary->identical ? "yes" : "no")
              && append_row(&buffer, "context", context_digits)
              && append_number_row(&buffer, "oldLines", summary->old_file->line_count)
              && append_number_row(&buffer, "newLines", summary->new_file->line_count)
              && append_number_row(&buffer, "added", summary->added)
              && append_number_row(&buffer, "removed", summary->removed)
              && append_number_row(&buffer, "unchanged", summary->unchanged)
              && append_number_row(&buffer, "hunks", summary->hunk_count);
    for (size_t number = 0; ok && number < summary->hunk_count; number++) {
        const ud_hunk *hunk = &summary->hunks[number];
        char header[128];
        ud_format_hunk_header(hunk, header, sizeof header);
        ok = ud_buffer_append(&buffer, "  hunk ") && ud_buffer_append_size(&buffer, number + 1)
             && ud_buffer_append(&buffer, "  ") && ud_buffer_append(&buffer, header)
             && ud_buffer_append(&buffer, "  added ") && ud_buffer_append_size(&buffer, hunk->added)
             && ud_buffer_append(&buffer, " removed ")
             && ud_buffer_append_size(&buffer, hunk->removed)
             && ud_buffer_append_char(&buffer, '\n');
    }
    if (!ok) {
        ud_buffer_free(&buffer);
        return false;
    }
    *out = buffer.data;
    return true;
}

static bool append_key_number(ud_buffer *buffer, const char *key, size_t value, bool comma)
{
    return ud_buffer_append(buffer, key) && ud_buffer_append_size(buffer, value)
           && ud_buffer_append(buffer, comma ? ",\n" : "\n");
}

bool ud_render_json(const ud_summary *summary, char **out)
{
    ud_buffer buffer;
    ud_buffer_init(&buffer);
    bool ok = ud_buffer_append(&buffer, "{\n")
              && ud_buffer_append(&buffer, "  \"old\": ")
              && ud_json_quote(&buffer, summary->old_file->name)
              && ud_buffer_append(&buffer, ",\n")
              && ud_buffer_append(&buffer, "  \"new\": ")
              && ud_json_quote(&buffer, summary->new_file->name)
              && ud_buffer_append(&buffer, ",\n")
              && ud_buffer_append(&buffer, "  \"identical\": ")
              && ud_buffer_append(&buffer, summary->identical ? "true" : "false")
              && ud_buffer_append(&buffer, ",\n");
    char context_digits[32];
    snprintf(context_digits, sizeof context_digits, "%d", summary->context);
    ok = ok
         && ud_buffer_append(&buffer, "  \"context\": ")
         && ud_buffer_append(&buffer, context_digits)
         && ud_buffer_append(&buffer, ",\n")
         && append_key_number(&buffer, "  \"oldLines\": ", summary->old_file->line_count, true)
         && append_key_number(&buffer, "  \"newLines\": ", summary->new_file->line_count, true)
         && append_key_number(&buffer, "  \"added\": ", summary->added, true)
         && append_key_number(&buffer, "  \"removed\": ", summary->removed, true)
         && append_key_number(&buffer, "  \"unchanged\": ", summary->unchanged, true)
         && append_key_number(&buffer, "  \"hunkCount\": ", summary->hunk_count, true);
    if (ok && summary->hunk_count == 0) {
        ok = ud_buffer_append(&buffer, "  \"hunks\": []\n");
    } else if (ok) {
        ok = ud_buffer_append(&buffer, "  \"hunks\": [\n");
        for (size_t number = 0; ok && number < summary->hunk_count; number++) {
            const ud_hunk *hunk = &summary->hunks[number];
            ok = ud_buffer_append(&buffer, "    {\n")
                 && append_key_number(&buffer, "      \"oldStart\": ", hunk->old_start, true)
                 && append_key_number(&buffer, "      \"oldCount\": ", hunk->old_count, true)
                 && append_key_number(&buffer, "      \"newStart\": ", hunk->new_start, true)
                 && append_key_number(&buffer, "      \"newCount\": ", hunk->new_count, true)
                 && append_key_number(&buffer, "      \"added\": ", hunk->added, true)
                 && append_key_number(&buffer, "      \"removed\": ", hunk->removed, false)
                 && ud_buffer_append(&buffer, "    }")
                 && ud_buffer_append(&buffer, number + 1 < summary->hunk_count ? ",\n" : "\n");
        }
        ok = ok && ud_buffer_append(&buffer, "  ]\n");
    }
    ok = ok && ud_buffer_append(&buffer, "}\n");
    if (!ok) {
        ud_buffer_free(&buffer);
        return false;
    }
    *out = buffer.data;
    return true;
}
