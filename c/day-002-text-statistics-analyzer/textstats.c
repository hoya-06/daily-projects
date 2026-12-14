#include "textstats.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static char *ts_strdup(const char *text)
{
    size_t length = strlen(text) + 1;
    char *copy = malloc(length);
    if (copy != NULL) {
        memcpy(copy, text, length);
    }
    return copy;
}

/* Lower-cases ASCII letters. Non-ASCII text has no case folding here; the
 * header explains why, and the report never claims otherwise. */
static void ascii_lower(char *text)
{
    for (; *text != '\0'; text++) {
        if (*text >= 'A' && *text <= 'Z') {
            *text = (char)(*text - 'A' + 'a');
        }
    }
}

static size_t encode_utf8(uint32_t code_point, char out[4])
{
    if (code_point < 0x80) {
        out[0] = (char)code_point;
        return 1;
    }
    if (code_point < 0x800) {
        out[0] = (char)(0xC0 | (code_point >> 6));
        out[1] = (char)(0x80 | (code_point & 0x3F));
        return 2;
    }
    if (code_point < 0x10000) {
        out[0] = (char)(0xE0 | (code_point >> 12));
        out[1] = (char)(0x80 | ((code_point >> 6) & 0x3F));
        out[2] = (char)(0x80 | (code_point & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (code_point >> 18));
    out[1] = (char)(0x80 | ((code_point >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((code_point >> 6) & 0x3F));
    out[3] = (char)(0x80 | (code_point & 0x3F));
    return 4;
}

/* ------------------------------------------------------------------------- */
/* Character classes                                                         */
/* ------------------------------------------------------------------------- */

typedef struct {
    uint32_t first;
    uint32_t last;
} ts_range;

/* Letter ranges, so that the C version agrees with the Python and Java
 * versions on the scripts this project is likely to see. Anything outside the
 * table separates words — which is also what those versions do with emoji and
 * symbols, because a symbol is not a letter. */
static const ts_range LETTER_RANGES[] = {
    {0x00AA, 0x00AA}, {0x00B5, 0x00B5}, {0x00BA, 0x00BA}, /* ª µ º */
    {0x00C0, 0x00D6}, {0x00D8, 0x00F6}, {0x00F8, 0x02C1}, /* Latin-1, IPA */
    {0x0370, 0x0373}, {0x0376, 0x0377}, {0x037B, 0x037D}, /* Greek */
    {0x037F, 0x03FF},
    {0x0400, 0x052F},                                     /* Cyrillic */
    {0x0531, 0x0556}, {0x0561, 0x0587},                   /* Armenian */
    {0x05D0, 0x05EA}, {0x05EF, 0x05F2},                   /* Hebrew */
    {0x0620, 0x064A}, {0x066E, 0x066F}, {0x0671, 0x06D3}, /* Arabic */
    {0x0904, 0x0939}, {0x093D, 0x093D}, {0x0950, 0x0950}, /* Devanagari */
    {0x0958, 0x0961},
    {0x0E01, 0x0E30}, {0x0E32, 0x0E33}, {0x0E40, 0x0E46}, /* Thai */
    {0x1100, 0x11FF}, {0x3041, 0x3096},                   /* Hangul Jamo, kana */
    {0x30A1, 0x30FA}, {0x30FC, 0x30FF},
    {0x3400, 0x4DBF}, {0x4E00, 0x9FFF},                   /* CJK */
    {0xA000, 0xA48C}, {0xAC00, 0xD7A3},                   /* Yi, Hangul */
    {0xF900, 0xFAFF}, {0x20000, 0x2FA1F},
};

#define LETTER_RANGE_COUNT (sizeof(LETTER_RANGES) / sizeof(LETTER_RANGES[0]))

/* Non-ASCII decimal digits, which count as word characters like '0'..'9'. */
static const ts_range DIGIT_RANGES[] = {
    {0x0660, 0x0669}, /* Arabic-Indic */
    {0x06F0, 0x06F9}, /* Extended Arabic-Indic */
    {0x0966, 0x096F}, /* Devanagari */
    {0xFF10, 0xFF19}, /* Fullwidth */
};

#define DIGIT_RANGE_COUNT (sizeof(DIGIT_RANGES) / sizeof(DIGIT_RANGES[0]))

static bool in_ranges(uint32_t code_point, const ts_range *ranges, size_t count)
{
    size_t index;
    for (index = 0; index < count; index++) {
        if (code_point >= ranges[index].first && code_point <= ranges[index].last) {
            return true;
        }
    }
    return false;
}

bool ts_is_word_char(uint32_t code_point)
{
    if (code_point < 0x80) {
        return (code_point >= '0' && code_point <= '9') ||
               (code_point >= 'A' && code_point <= 'Z') ||
               (code_point >= 'a' && code_point <= 'z') || code_point == '_';
    }
    return in_ranges(code_point, LETTER_RANGES, LETTER_RANGE_COUNT) ||
           in_ranges(code_point, DIGIT_RANGES, DIGIT_RANGE_COUNT);
}

bool ts_is_apostrophe(uint32_t code_point)
{
    return code_point == 0x27 || code_point == 0x2019;
}

bool ts_is_terminator(uint32_t code_point)
{
    return code_point == '.' || code_point == '!' || code_point == '?';
}

bool ts_is_space(uint32_t code_point)
{
    return code_point == ' ' || code_point == '\t' || code_point == '\n' ||
           code_point == '\r' || code_point == '\v' || code_point == '\f';
}

/* ------------------------------------------------------------------------- */
/* Decoding                                                                  */
/* ------------------------------------------------------------------------- */

ts_status ts_text_decode(const unsigned char *data, size_t length, ts_text *out,
                         size_t *bad_offset)
{
    uint32_t *code_points;
    size_t index = 0;
    size_t count = 0;

    if (out == NULL || (data == NULL && length > 0)) {
        return TS_ERR_ARGUMENT;
    }
    out->code_points = NULL;
    out->length = 0;
    out->bytes = 0;
    if (length == 0) {
        return TS_OK;
    }

    code_points = malloc(length * sizeof *code_points);
    if (code_points == NULL) {
        return TS_ERR_NO_MEMORY;
    }

    while (index < length) {
        unsigned char first = data[index];
        unsigned char low = 0x80;
        unsigned char high = 0xBF;
        size_t needed;
        size_t offset;
        uint32_t value;

        if (first < 0x80) {
            code_points[count++] = first;
            index++;
            continue;
        } else if (first >= 0xC2 && first <= 0xDF) {
            needed = 2;
            value = (uint32_t)(first & 0x1F);
        } else if (first == 0xE0) {
            needed = 3;
            value = (uint32_t)(first & 0x0F);
            low = 0xA0; /* no overlong three-byte forms */
        } else if (first >= 0xE1 && first <= 0xEC) {
            needed = 3;
            value = (uint32_t)(first & 0x0F);
        } else if (first == 0xED) {
            needed = 3;
            value = (uint32_t)(first & 0x0F);
            high = 0x9F; /* no UTF-16 surrogates */
        } else if (first >= 0xEE && first <= 0xEF) {
            needed = 3;
            value = (uint32_t)(first & 0x0F);
        } else if (first == 0xF0) {
            needed = 4;
            value = (uint32_t)(first & 0x07);
            low = 0x90; /* no overlong four-byte forms */
        } else if (first >= 0xF1 && first <= 0xF3) {
            needed = 4;
            value = (uint32_t)(first & 0x07);
        } else if (first == 0xF4) {
            needed = 4;
            value = (uint32_t)(first & 0x07);
            high = 0x8F; /* nothing above U+10FFFF */
        } else {
            goto invalid;
        }

        if (index + needed > length) {
            goto invalid;
        }
        for (offset = 1; offset < needed; offset++) {
            unsigned char next = data[index + offset];
            unsigned char limit_low = (offset == 1) ? low : 0x80;
            unsigned char limit_high = (offset == 1) ? high : 0xBF;
            if (next < limit_low || next > limit_high) {
                goto invalid;
            }
            value = (value << 6) | (uint32_t)(next & 0x3F);
        }

        code_points[count++] = value;
        index += needed;
    }

    out->code_points = code_points;
    out->length = count;
    out->bytes = length;
    return TS_OK;

invalid:
    free(code_points);
    if (bad_offset != NULL) {
        *bad_offset = index;
    }
    return TS_ERR_INVALID_UTF8;
}

void ts_text_free(ts_text *text)
{
    if (text == NULL) {
        return;
    }
    free(text->code_points);
    text->code_points = NULL;
    text->length = 0;
    text->bytes = 0;
}

/* ------------------------------------------------------------------------- */
/* Counting                                                                  */
/* ------------------------------------------------------------------------- */

size_t ts_count_lines(const ts_text *text)
{
    size_t index;
    size_t newlines = 0;

    if (text == NULL || text->length == 0) {
        return 0;
    }
    for (index = 0; index < text->length; index++) {
        if (text->code_points[index] == '\n') {
            newlines++;
        }
    }
    if (text->code_points[text->length - 1] == '\n') {
        return newlines;
    }
    return newlines + 1;
}

size_t ts_count_sentences(const ts_text *text)
{
    size_t sentences = 0;
    size_t index = 0;
    bool has_content = false;

    if (text == NULL) {
        return 0;
    }

    while (index < text->length) {
        uint32_t code_point = text->code_points[index];

        if (ts_is_word_char(code_point)) {
            has_content = true;
            index++;
            continue;
        }
        if (!ts_is_terminator(code_point)) {
            index++;
            continue;
        }

        {
            size_t end = index;
            while (end < text->length && ts_is_terminator(text->code_points[end])) {
                end++;
            }
            if (has_content && (end == text->length || ts_is_space(text->code_points[end]))) {
                sentences++;
                has_content = false;
            }
            index = end;
        }
    }

    if (has_content) {
        sentences++;
    }
    return sentences;
}

size_t ts_code_point_length(const char *text)
{
    size_t length = 0;

    if (text == NULL) {
        return 0;
    }
    for (; *text != '\0'; text++) {
        if (((unsigned char)*text & 0xC0) != 0x80) {
            length++;
        }
    }
    return length;
}

/* ------------------------------------------------------------------------- */
/* Tokens                                                                    */
/* ------------------------------------------------------------------------- */

void ts_tokens_free(ts_tokens *tokens)
{
    size_t index;

    if (tokens == NULL) {
        return;
    }
    for (index = 0; index < tokens->length; index++) {
        free(tokens->items[index]);
    }
    free(tokens->items);
    tokens->items = NULL;
    tokens->length = 0;
    tokens->capacity = 0;
}

/* Appends the code points in [start, start + count) encoded as UTF-8. */
static ts_status tokens_push(const uint32_t *code_points, size_t count, ts_tokens *tokens)
{
    size_t needed = count * 4 + 1;
    char *word;
    size_t index;
    size_t written = 0;

    if (tokens->length == tokens->capacity) {
        size_t capacity = tokens->capacity == 0 ? 16 : tokens->capacity * 2;
        char **grown = realloc(tokens->items, capacity * sizeof *grown);
        if (grown == NULL) {
            return TS_ERR_NO_MEMORY;
        }
        tokens->items = grown;
        tokens->capacity = capacity;
    }

    word = malloc(needed);
    if (word == NULL) {
        return TS_ERR_NO_MEMORY;
    }
    for (index = 0; index < count; index++) {
        char bytes[4];
        size_t length = encode_utf8(code_points[index], bytes);
        memcpy(word + written, bytes, length);
        written += length;
    }
    word[written] = '\0';

    tokens->items[tokens->length++] = word;
    return TS_OK;
}

ts_status ts_tokenize(const ts_text *text, ts_tokens *out)
{
    size_t index = 0;

    if (text == NULL || out == NULL) {
        return TS_ERR_ARGUMENT;
    }
    out->items = NULL;
    out->length = 0;
    out->capacity = 0;

    while (index < text->length) {
        size_t start;
        ts_status status;

        if (!ts_is_word_char(text->code_points[index])) {
            index++;
            continue;
        }

        start = index;
        index++;
        while (index < text->length) {
            uint32_t code_point = text->code_points[index];
            if (ts_is_word_char(code_point)) {
                index++;
            } else if (ts_is_apostrophe(code_point) && index + 1 < text->length &&
                       ts_is_word_char(text->code_points[index + 1])) {
                /* "don't": the apostrophe sits inside the word, so keep it. */
                index++;
            } else {
                break;
            }
        }

        status = tokens_push(text->code_points + start, index - start, out);
        if (status != TS_OK) {
            ts_tokens_free(out);
            return status;
        }
    }
    return TS_OK;
}

/* ------------------------------------------------------------------------- */
/* Frequencies                                                               */
/* ------------------------------------------------------------------------- */

void ts_frequencies_free(ts_frequencies *frequencies)
{
    size_t index;

    if (frequencies == NULL) {
        return;
    }
    for (index = 0; index < frequencies->length; index++) {
        free(frequencies->items[index].word);
    }
    free(frequencies->items);
    frequencies->items = NULL;
    frequencies->length = 0;
    frequencies->capacity = 0;
}

/* Higher count first; ties by the word in byte order, which for UTF-8 is code
 * point order — the same rule the Python and Java versions use. */
static int compare_word_counts(const void *left_pointer, const void *right_pointer)
{
    const ts_word_count *left = left_pointer;
    const ts_word_count *right = right_pointer;

    if (left->count != right->count) {
        return left->count > right->count ? -1 : 1;
    }
    return strcmp(left->word, right->word);
}

static int compare_strings(const void *left_pointer, const void *right_pointer)
{
    const char *const *left = left_pointer;
    const char *const *right = right_pointer;

    return strcmp(*left, *right);
}

void ts_frequencies_sort(ts_frequencies *frequencies)
{
    if (frequencies == NULL || frequencies->length < 2) {
        return;
    }
    qsort(frequencies->items, frequencies->length, sizeof *frequencies->items,
          compare_word_counts);
}

ts_status ts_count_frequencies(const ts_tokens *tokens, bool ignore_case,
                               ts_frequencies *out)
{
    char **work;
    ts_word_count *items;
    size_t index;
    size_t created = 0;
    size_t distinct = 0;
    size_t total;

    if (tokens == NULL || out == NULL) {
        return TS_ERR_ARGUMENT;
    }
    out->items = NULL;
    out->length = 0;
    out->capacity = 0;

    total = tokens->length;
    if (total == 0) {
        return TS_OK;
    }

    /* Sort the words, then count runs of equal words. Two sorts are cheaper to
     * get right than a hash table and need no extra structure. */
    work = malloc(total * sizeof *work);
    if (work == NULL) {
        return TS_ERR_NO_MEMORY;
    }
    for (created = 0; created < total; created++) {
        work[created] = ts_strdup(tokens->items[created]);
        if (work[created] == NULL) {
            for (index = 0; index < created; index++) {
                free(work[index]);
            }
            free(work);
            return TS_ERR_NO_MEMORY;
        }
        if (ignore_case) {
            ascii_lower(work[created]);
        }
    }
    qsort(work, total, sizeof *work, compare_strings);

    items = malloc(total * sizeof *items);
    if (items == NULL) {
        for (index = 0; index < total; index++) {
            free(work[index]);
        }
        free(work);
        return TS_ERR_NO_MEMORY;
    }

    index = 0;
    while (index < total) {
        size_t end = index + 1;
        while (end < total && strcmp(work[index], work[end]) == 0) {
            end++;
        }
        items[distinct].word = ts_strdup(work[index]);
        if (items[distinct].word == NULL) {
            size_t cleanup;
            for (cleanup = 0; cleanup < distinct; cleanup++) {
                free(items[cleanup].word);
            }
            free(items);
            for (cleanup = 0; cleanup < total; cleanup++) {
                free(work[cleanup]);
            }
            free(work);
            return TS_ERR_NO_MEMORY;
        }
        items[distinct].count = end - index;
        distinct++;
        index = end;
    }

    for (index = 0; index < total; index++) {
        free(work[index]);
    }
    free(work);

    out->items = items;
    out->length = distinct;
    out->capacity = total;
    ts_frequencies_sort(out);
    return TS_OK;
}

/* ------------------------------------------------------------------------- */
/* Analysis                                                                  */
/* ------------------------------------------------------------------------- */

ts_status ts_analyze(const char *source, const ts_text *text, size_t top,
                     bool ignore_case, ts_analysis *out)
{
    ts_tokens tokens;
    ts_status status;

    if (source == NULL || text == NULL || out == NULL || top < 1) {
        return TS_ERR_ARGUMENT;
    }
    memset(out, 0, sizeof *out);

    status = ts_tokenize(text, &tokens);
    if (status != TS_OK) {
        return status;
    }
    status = ts_count_frequencies(&tokens, ignore_case, &out->frequencies);
    if (status != TS_OK) {
        ts_tokens_free(&tokens);
        return status;
    }

    out->source = source;
    out->metrics.lines = ts_count_lines(text);
    out->metrics.words = tokens.length;
    out->metrics.characters = text->length;
    out->metrics.bytes = text->bytes;
    out->metrics.sentences = ts_count_sentences(text);
    out->top = top;
    out->ignore_case = ignore_case;

    ts_tokens_free(&tokens);
    return TS_OK;
}

void ts_analysis_free(ts_analysis *analysis)
{
    if (analysis == NULL) {
        return;
    }
    ts_frequencies_free(&analysis->frequencies);
    analysis->source = NULL;
    analysis->top = 0;
}

size_t ts_shown_count(const ts_analysis *analysis)
{
    if (analysis == NULL) {
        return 0;
    }
    return analysis->top < analysis->frequencies.length ? analysis->top
                                                        : analysis->frequencies.length;
}

bool ts_analysis_ignore_case(const ts_analysis *analysis)
{
    return analysis != NULL && analysis->ignore_case;
}

/* ------------------------------------------------------------------------- */
/* Buffer                                                                    */
/* ------------------------------------------------------------------------- */

void ts_buffer_init(ts_buffer *buffer)
{
    if (buffer != NULL) {
        buffer->data = NULL;
        buffer->length = 0;
        buffer->capacity = 0;
    }
}

void ts_buffer_free(ts_buffer *buffer)
{
    if (buffer == NULL) {
        return;
    }
    free(buffer->data);
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static ts_status buffer_reserve(ts_buffer *buffer, size_t extra)
{
    size_t needed;
    size_t capacity;
    char *grown;

    if (extra > SIZE_MAX - buffer->length - 1) {
        return TS_ERR_NO_MEMORY;
    }
    needed = buffer->length + extra + 1;
    if (needed <= buffer->capacity) {
        return TS_OK;
    }

    capacity = buffer->capacity == 0 ? 128 : buffer->capacity;
    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2) {
            capacity = needed;
            break;
        }
        capacity *= 2;
    }

    grown = realloc(buffer->data, capacity);
    if (grown == NULL) {
        return TS_ERR_NO_MEMORY;
    }
    buffer->data = grown;
    buffer->capacity = capacity;
    return TS_OK;
}

static ts_status buffer_append_bytes(ts_buffer *buffer, const char *data, size_t length)
{
    ts_status status = buffer_reserve(buffer, length);
    if (status != TS_OK) {
        return status;
    }
    memcpy(buffer->data + buffer->length, data, length);
    buffer->length += length;
    buffer->data[buffer->length] = '\0';
    return TS_OK;
}

static ts_status buffer_append_char(ts_buffer *buffer, char value)
{
    return buffer_append_bytes(buffer, &value, 1);
}

ts_status ts_buffer_append(ts_buffer *buffer, const char *text)
{
    if (buffer == NULL || text == NULL) {
        return TS_ERR_ARGUMENT;
    }
    return buffer_append_bytes(buffer, text, strlen(text));
}

static ts_status buffer_append_number(ts_buffer *buffer, size_t value)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);

    if (written < 0) {
        return TS_ERR_NO_MEMORY;
    }
    return buffer_append_bytes(buffer, digits, (size_t)written);
}

static ts_status buffer_append_spaces(ts_buffer *buffer, size_t count)
{
    ts_status status = buffer_reserve(buffer, count);
    if (status != TS_OK) {
        return status;
    }
    memset(buffer->data + buffer->length, ' ', count);
    buffer->length += count;
    buffer->data[buffer->length] = '\0';
    return TS_OK;
}

ts_status ts_pad_right(ts_buffer *out, const char *text, size_t width)
{
    size_t length;
    ts_status status;

    if (out == NULL || text == NULL) {
        return TS_ERR_ARGUMENT;
    }
    length = ts_code_point_length(text);
    status = ts_buffer_append(out, text);
    if (status != TS_OK) {
        return status;
    }
    return length >= width ? TS_OK : buffer_append_spaces(out, width - length);
}

/* ------------------------------------------------------------------------- */
/* Reports                                                                   */
/* ------------------------------------------------------------------------- */

#define TS_LABEL_WIDTH 12

#define TS_MIN_WORD_WIDTH 20

#define TS_COUNT_WIDTH 5

static ts_status append_label_row(ts_buffer *out, const char *label, size_t value)
{
    ts_status status = ts_pad_right(out, label, TS_LABEL_WIDTH);
    if (status != TS_OK) {
        return status;
    }
    return buffer_append_number(out, value);
}

/* Writes @p value right-aligned in a field of @p width digits. */
static ts_status append_right_aligned(ts_buffer *out, size_t value, size_t width)
{
    char digits[32];
    int written = snprintf(digits, sizeof digits, "%zu", value);
    size_t length;
    ts_status status;

    if (written < 0) {
        return TS_ERR_NO_MEMORY;
    }
    length = (size_t)written;
    if (length < width) {
        status = buffer_append_spaces(out, width - length);
        if (status != TS_OK) {
            return status;
        }
    }
    return buffer_append_bytes(out, digits, length);
}

ts_status ts_json_string(ts_buffer *out, const char *text)
{
    ts_status status;

    if (out == NULL || text == NULL) {
        return TS_ERR_ARGUMENT;
    }

    status = buffer_append_char(out, '"');
    if (status != TS_OK) {
        return status;
    }

    for (; *text != '\0'; text++) {
        unsigned char value = (unsigned char)*text;
        switch (value) {
        case '"':
            status = buffer_append_bytes(out, "\\\"", 2);
            break;
        case '\\':
            status = buffer_append_bytes(out, "\\\\", 2);
            break;
        case '\b':
            status = buffer_append_bytes(out, "\\b", 2);
            break;
        case '\f':
            status = buffer_append_bytes(out, "\\f", 2);
            break;
        case '\n':
            status = buffer_append_bytes(out, "\\n", 2);
            break;
        case '\r':
            status = buffer_append_bytes(out, "\\r", 2);
            break;
        case '\t':
            status = buffer_append_bytes(out, "\\t", 2);
            break;
        default:
            if (value < 0x20 || value == 0x7F) {
                char escape[7];
                snprintf(escape, sizeof escape, "\\u%04x", value);
                status = buffer_append_bytes(out, escape, 6);
            } else {
                status = buffer_append_char(out, (char)value);
            }
            break;
        }
        if (status != TS_OK) {
            return status;
        }
    }

    return buffer_append_char(out, '"');
}

ts_status ts_render_text(const ts_analysis *analysis, ts_buffer *out)
{
    const ts_metrics *metrics;
    size_t shown;
    size_t width = TS_MIN_WORD_WIDTH;
    size_t index;
    ts_status status;

    if (analysis == NULL || out == NULL) {
        return TS_ERR_ARGUMENT;
    }
    metrics = &analysis->metrics;
    shown = ts_shown_count(analysis);

    status = append_label_row(out, "lines", metrics->lines);
    if (status == TS_OK) {
        status = buffer_append_char(out, '\n');
    }
    if (status == TS_OK) {
        status = append_label_row(out, "words", metrics->words);
    }
    if (status == TS_OK) {
        status = buffer_append_char(out, '\n');
    }
    if (status == TS_OK) {
        status = append_label_row(out, "characters", metrics->characters);
    }
    if (status == TS_OK) {
        status = buffer_append_char(out, '\n');
    }
    if (status == TS_OK) {
        status = append_label_row(out, "bytes", metrics->bytes);
    }
    if (status == TS_OK) {
        status = buffer_append_char(out, '\n');
    }
    if (status == TS_OK) {
        status = append_label_row(out, "sentences", metrics->sentences);
    }
    if (status == TS_OK) {
        status = buffer_append_char(out, '\n');
    }
    if (status != TS_OK) {
        return status;
    }

    status = buffer_append_bytes(out, "top ", 4);
    if (status == TS_OK) {
        status = buffer_append_number(out, shown);
    }
    if (status == TS_OK) {
        status = buffer_append_bytes(out, " words of ", 10);
    }
    if (status == TS_OK) {
        status = buffer_append_number(out, analysis->frequencies.length);
    }
    if (status == TS_OK) {
        status = buffer_append_bytes(out, " distinct (", 11);
    }
    if (status == TS_OK) {
        status = ts_buffer_append(
            out, ts_analysis_ignore_case(analysis) ? "case-insensitive" : "case-sensitive");
    }
    if (status == TS_OK) {
        status = buffer_append_bytes(out, "):\n", 3);
    }
    if (status != TS_OK) {
        return status;
    }

    for (index = 0; index < shown; index++) {
        size_t length = ts_code_point_length(analysis->frequencies.items[index].word);
        if (length > width) {
            width = length;
        }
    }

    for (index = 0; index < shown; index++) {
        const ts_word_count *item = &analysis->frequencies.items[index];

        status = buffer_append_bytes(out, "  ", 2);
        if (status == TS_OK) {
            status = buffer_append_number(out, index + 1);
        }
        if (status == TS_OK) {
            status = buffer_append_bytes(out, ". ", 2);
        }
        if (status == TS_OK) {
            status = ts_pad_right(out, item->word, width);
        }
        if (status == TS_OK) {
            status = append_right_aligned(out, item->count, TS_COUNT_WIDTH);
        }
        if (status == TS_OK) {
            status = buffer_append_char(out, '\n');
        }
        if (status != TS_OK) {
            return status;
        }
    }

    return TS_OK;
}

ts_status ts_render_json(const ts_analysis *analysis, ts_buffer *out)
{
    const ts_metrics *metrics;
    size_t shown;
    size_t index;
    ts_status status;

    if (analysis == NULL || out == NULL) {
        return TS_ERR_ARGUMENT;
    }
    metrics = &analysis->metrics;
    shown = ts_shown_count(analysis);

    status = ts_buffer_append(out, "{\n  \"input\": ");
    if (status == TS_OK) {
        status = ts_json_string(out, analysis->source);
    }
    if (status == TS_OK) {
        status = ts_buffer_append(out, ",\n  \"lines\": ");
    }
    if (status == TS_OK) {
        status = buffer_append_number(out, metrics->lines);
    }
    if (status == TS_OK) {
        status = ts_buffer_append(out, ",\n  \"words\": ");
    }
    if (status == TS_OK) {
        status = buffer_append_number(out, metrics->words);
    }
    if (status == TS_OK) {
        status = ts_buffer_append(out, ",\n  \"characters\": ");
    }
    if (status == TS_OK) {
        status = buffer_append_number(out, metrics->characters);
    }
    if (status == TS_OK) {
        status = ts_buffer_append(out, ",\n  \"bytes\": ");
    }
    if (status == TS_OK) {
        status = buffer_append_number(out, metrics->bytes);
    }
    if (status == TS_OK) {
        status = ts_buffer_append(out, ",\n  \"sentences\": ");
    }
    if (status == TS_OK) {
        status = buffer_append_number(out, metrics->sentences);
    }
    if (status == TS_OK) {
        status = ts_buffer_append(out, ",\n  \"distinctWords\": ");
    }
    if (status == TS_OK) {
        status = buffer_append_number(out, analysis->frequencies.length);
    }
    if (status == TS_OK) {
        status = ts_buffer_append(out, ",\n  \"top\": ");
    }
    if (status == TS_OK) {
        status = buffer_append_number(out, analysis->top);
    }
    if (status == TS_OK) {
        status = ts_buffer_append(out, ",\n  \"ignoreCase\": ");
    }
    if (status == TS_OK) {
        status = ts_buffer_append(out, ts_analysis_ignore_case(analysis) ? "true" : "false");
    }
    if (status != TS_OK) {
        return status;
    }

    if (shown == 0) {
        return ts_buffer_append(out, ",\n  \"wordFrequencies\": []\n}\n");
    }

    status = ts_buffer_append(out, ",\n  \"wordFrequencies\": [\n");
    for (index = 0; index < shown; index++) {
        const ts_word_count *item = &analysis->frequencies.items[index];

        if (status == TS_OK) {
            status = ts_buffer_append(out, "    {\"word\": ");
        }
        if (status == TS_OK) {
            status = ts_json_string(out, item->word);
        }
        if (status == TS_OK) {
            status = ts_buffer_append(out, ", \"count\": ");
        }
        if (status == TS_OK) {
            status = buffer_append_number(out, item->count);
        }
        if (status == TS_OK) {
            status = ts_buffer_append(out, index + 1 < shown ? "},\n" : "}\n");
        }
        if (status != TS_OK) {
            return status;
        }
    }

    return ts_buffer_append(out, "  ]\n}\n");
}
