/*
 * Day 2 — tests for the analyser, the reports and the UTF-8 decoder.
 *
 * Dependency-free on purpose: a tiny assertion harness keeps the project
 * buildable with nothing but a C compiler. Build and run with `make test`; the
 * process exits with status 1 if any check fails.
 */
#include "textstats.h"

#include <stdio.h>
#include <string.h>

static int checks_run = 0;
static int checks_failed = 0;

#define CHECK(condition)                                                          \
    do {                                                                          \
        checks_run++;                                                             \
        if (!(condition)) {                                                       \
            checks_failed++;                                                      \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);  \
        }                                                                         \
    } while (0)

#define CHECK_SIZE(expected, actual)                                              \
    do {                                                                          \
        size_t want_ = (size_t)(expected);                                        \
        size_t got_ = (size_t)(actual);                                           \
        checks_run++;                                                             \
        if (want_ != got_) {                                                      \
            checks_failed++;                                                      \
            fprintf(stderr, "FAIL %s:%d: expected %zu, got %zu\n", __FILE__,      \
                    __LINE__, want_, got_);                                       \
        }                                                                         \
    } while (0)

#define CHECK_TEXT(expected, actual)                                              \
    do {                                                                          \
        const char *want_ = (expected);                                           \
        const char *got_ = (actual);                                              \
        checks_run++;                                                             \
        if (got_ == NULL || strcmp(want_, got_) != 0) {                           \
            checks_failed++;                                                      \
            fprintf(stderr, "FAIL %s:%d: expected \"%s\", got \"%s\"\n",          \
                    __FILE__, __LINE__, want_, got_ == NULL ? "(null)" : got_);   \
        }                                                                         \
    } while (0)

#define CHECK_STATUS(expected, call)                                              \
    do {                                                                          \
        ts_status want_ = (expected);                                             \
        ts_status got_ = (call);                                                  \
        checks_run++;                                                             \
        if (want_ != got_) {                                                      \
            checks_failed++;                                                      \
            fprintf(stderr, "FAIL %s:%d: expected status %d, got %d\n",           \
                    __FILE__, __LINE__, (int)want_, (int)got_);                   \
        }                                                                         \
    } while (0)

#define CHECK_CONTAINS(needle, haystack)                                          \
    do {                                                                          \
        const char *needle_ = (needle);                                           \
        const char *haystack_ = (haystack);                                       \
        checks_run++;                                                             \
        if (haystack_ == NULL || strstr(haystack_, needle_) == NULL) {            \
            checks_failed++;                                                      \
            fprintf(stderr, "FAIL %s:%d: \"%s\" does not contain \"%s\"\n",       \
                    __FILE__, __LINE__, haystack_ == NULL ? "(null)" : haystack_, \
                    needle_);                                                     \
        }                                                                         \
    } while (0)

/* ------------------------------------------------------------------------- */
/* Fixtures                                                                  */
/* ------------------------------------------------------------------------- */

#define BUFFER_SIZE 8192

static char workspace[BUFFER_SIZE];

/* Decodes @p bytes into @p out.  Returns TS_OK, or the decoder status. */
static ts_status decode_text(const char *bytes, size_t length, ts_text *out)
{
    size_t bad_offset = 0;
    return ts_text_decode((const unsigned char *)bytes, length, out, &bad_offset);
}

/* Joins the words of @p tokens with '|' into a static buffer. */
static const char *joined_tokens(const ts_tokens *tokens)
{
    size_t index;
    size_t used = 0;

    workspace[0] = '\0';
    for (index = 0; index < tokens->length; index++) {
        int written = snprintf(workspace + used, sizeof workspace - used, "%s%s",
                               index == 0 ? "" : "|", tokens->items[index]);
        if (written < 0) {
            break;
        }
        used += (size_t)written;
        if (used >= sizeof workspace) {
            break;
        }
    }
    return workspace;
}

static const char *tokenize_text(const char *text)
{
    ts_text decoded;
    ts_tokens tokens;
    const char *joined;

    if (decode_text(text, strlen(text), &decoded) != TS_OK) {
        return "(decode failed)";
    }
    if (ts_tokenize(&decoded, &tokens) != TS_OK) {
        ts_text_free(&decoded);
        return "(tokenize failed)";
    }
    joined = joined_tokens(&tokens);
    {
        /* Copy out of the shared buffer before freeing, so the caller can use it. */
        static char copy[BUFFER_SIZE];
        memcpy(copy, joined, strlen(joined) + 1);
        ts_tokens_free(&tokens);
        ts_text_free(&decoded);
        return copy;
    }
}

static const char *frequency_text(const char *text, bool ignore_case)
{
    ts_text decoded;
    ts_tokens tokens;
    ts_frequencies frequencies;
    size_t index;
    size_t used = 0;

    if (decode_text(text, strlen(text), &decoded) != TS_OK) {
        return "(decode failed)";
    }
    if (ts_tokenize(&decoded, &tokens) != TS_OK) {
        ts_text_free(&decoded);
        return "(tokenize failed)";
    }
    if (ts_count_frequencies(&tokens, ignore_case, &frequencies) != TS_OK) {
        ts_tokens_free(&tokens);
        ts_text_free(&decoded);
        return "(count failed)";
    }

    workspace[0] = '\0';
    for (index = 0; index < frequencies.length; index++) {
        int written = snprintf(workspace + used, sizeof workspace - used, "%s%s:%zu",
                               index == 0 ? "" : "|", frequencies.items[index].word,
                               frequencies.items[index].count);
        if (written < 0) {
            break;
        }
        used += (size_t)written;
        if (used >= sizeof workspace) {
            break;
        }
    }

    {
        static char copy[BUFFER_SIZE];
        memcpy(copy, workspace, strlen(workspace) + 1);
        ts_frequencies_free(&frequencies);
        ts_tokens_free(&tokens);
        ts_text_free(&decoded);
        return copy;
    }
}

/* Renders @p source as a report into a static buffer. */
static const char *render_report(const char *source, const char *text, size_t top,
                                 bool ignore_case, bool as_json)
{
    ts_text decoded;
    ts_analysis analysis;
    ts_buffer report;
    static char copy[BUFFER_SIZE];

    if (decode_text(text, strlen(text), &decoded) != TS_OK) {
        return "(decode failed)";
    }
    if (ts_analyze(source, &decoded, top, ignore_case, &analysis) != TS_OK) {
        ts_text_free(&decoded);
        return "(analysis failed)";
    }

    ts_buffer_init(&report);
    if ((as_json ? ts_render_json(&analysis, &report)
                 : ts_render_text(&analysis, &report)) != TS_OK) {
        ts_buffer_free(&report);
        ts_analysis_free(&analysis);
        ts_text_free(&decoded);
        return "(render failed)";
    }
    memcpy(copy, report.data == NULL ? "" : report.data, report.length + 1);

    ts_buffer_free(&report);
    ts_analysis_free(&analysis);
    ts_text_free(&decoded);
    return copy;
}

/* ------------------------------------------------------------------------- */
/* Decoding                                                                  */
/* ------------------------------------------------------------------------- */

static void test_decoding(void)
{
    ts_text text;
    size_t bad_offset = 0;

    CHECK_STATUS(TS_OK, decode_text("hello", 5, &text));
    CHECK_SIZE(5, text.length);
    CHECK_SIZE(5, text.bytes);
    CHECK_SIZE('h', text.code_points[0]);
    ts_text_free(&text);

    CHECK_STATUS(TS_OK, decode_text("", 0, &text));
    CHECK_SIZE(0, text.length);
    CHECK_SIZE(0, text.bytes);
    ts_text_free(&text);

    /* 한 = EC 9E 84, U+D55C */
    CHECK_STATUS(TS_OK, decode_text("\xED\x95\x9C", 3, &text));
    CHECK_SIZE(1, text.length);
    CHECK_SIZE(0xD55C, text.code_points[0]);
    ts_text_free(&text);

    /* U+1D11E MUSICAL SYMBOL G CLEF: F0 9D 84 9E */
    CHECK_STATUS(TS_OK, decode_text("\xF0\x9D\x84\x9E", 4, &text));
    CHECK_SIZE(1, text.length);
    CHECK_SIZE(0x1D11E, text.code_points[0]);
    ts_text_free(&text);

    CHECK_STATUS(TS_ERR_INVALID_UTF8,
                 ts_text_decode((const unsigned char *)"ok \xFF\n", 5, &text, &bad_offset));
    CHECK_SIZE(3, bad_offset);

    CHECK_STATUS(TS_ERR_INVALID_UTF8,
                 ts_text_decode((const unsigned char *)"\xED\xA0\x80", 3, &text, &bad_offset));
    CHECK_SIZE(0, bad_offset); /* a UTF-16 surrogate is not a character */

    CHECK_STATUS(TS_ERR_INVALID_UTF8,
                 ts_text_decode((const unsigned char *)"\xC0\xAF", 2, &text, &bad_offset));
    CHECK_SIZE(0, bad_offset); /* overlong encoding */

    CHECK_STATUS(TS_ERR_INVALID_UTF8,
                 ts_text_decode((const unsigned char *)"\xF5\x80\x80\x80", 4, &text, &bad_offset));
    CHECK_SIZE(0, bad_offset); /* above U+10FFFF */

    CHECK_STATUS(TS_ERR_INVALID_UTF8,
                 ts_text_decode((const unsigned char *)"ab\xE2\x82", 4, &text, &bad_offset));
    CHECK_SIZE(2, bad_offset); /* truncated sequence */

    CHECK_STATUS(TS_ERR_INVALID_UTF8,
                 ts_text_decode((const unsigned char *)"\xE2\x28\xA1", 3, &text, &bad_offset));
    CHECK_SIZE(0, bad_offset); /* bad continuation byte */
}

/* ------------------------------------------------------------------------- */
/* Characters                                                                */
/* ------------------------------------------------------------------------- */

static void test_character_classes(void)
{
    CHECK(ts_is_word_char('a'));
    CHECK(ts_is_word_char('Z'));
    CHECK(ts_is_word_char('0'));
    CHECK(ts_is_word_char('_'));
    CHECK(ts_is_word_char(0xD55C)); /* 한 */
    CHECK(ts_is_word_char(0x00E9)); /* é */
    CHECK(!ts_is_word_char(' '));
    CHECK(!ts_is_word_char(','));
    CHECK(!ts_is_word_char('\''));
    CHECK(!ts_is_word_char(0x1F642)); /* 🙂 is not a letter */

    CHECK(ts_is_apostrophe('\''));
    CHECK(ts_is_apostrophe(0x2019));
    CHECK(!ts_is_apostrophe('"'));

    CHECK(ts_is_terminator('.'));
    CHECK(ts_is_terminator('!'));
    CHECK(ts_is_terminator('?'));
    CHECK(!ts_is_terminator(','));

    CHECK(ts_is_space(' '));
    CHECK(ts_is_space('\n'));
    CHECK(ts_is_space('\t'));
    CHECK(!ts_is_space(0x00A0)); /* no-break space */
}

/* ------------------------------------------------------------------------- */
/* Tokenizing                                                                */
/* ------------------------------------------------------------------------- */

static void test_tokenizing(void)
{
    CHECK_TEXT("Hello|world", tokenize_text("Hello world"));
    CHECK_TEXT("Hi|there|yes|ok|done", tokenize_text("Hi, there! (yes) [ok]; done."));
    CHECK_TEXT("don't|stop", tokenize_text("don't stop"));
    CHECK_TEXT("it’s|fine", tokenize_text("it’s fine"));
    CHECK_TEXT("quoted|and|double", tokenize_text("'quoted' and \"double\""));
    CHECK_TEXT("rock|n", tokenize_text("rock''n"));
    CHECK_TEXT("v2|_private|snake_case|3|14", tokenize_text("v2 _private snake_case 3.14"));
    CHECK_TEXT("안녕하세요|세계", tokenize_text("안녕하세요 세계"));
    CHECK_TEXT("café|naïve", tokenize_text("café naïve"));
    CHECK_TEXT("good|day", tokenize_text("good🙂day"));
    CHECK_TEXT("", tokenize_text(""));
    CHECK_TEXT("", tokenize_text(" ... --- "));
    CHECK_TEXT("words", tokenize_text("words'"));
}

/* ------------------------------------------------------------------------- */
/* Counting                                                                  */
/* ------------------------------------------------------------------------- */

static size_t lines_of(const char *text)
{
    ts_text decoded;
    size_t lines;

    if (decode_text(text, strlen(text), &decoded) != TS_OK) {
        return (size_t)-1;
    }
    lines = ts_count_lines(&decoded);
    ts_text_free(&decoded);
    return lines;
}

static size_t sentences_of(const char *text)
{
    ts_text decoded;
    size_t sentences;

    if (decode_text(text, strlen(text), &decoded) != TS_OK) {
        return (size_t)-1;
    }
    sentences = ts_count_sentences(&decoded);
    ts_text_free(&decoded);
    return sentences;
}

static void test_counting(void)
{
    CHECK_SIZE(0, lines_of(""));
    CHECK_SIZE(2, lines_of("a\nb"));
    CHECK_SIZE(2, lines_of("a\nb\n"));
    CHECK_SIZE(1, lines_of("\n"));
    CHECK_SIZE(3, lines_of("a\n\nb\n"));
    CHECK_SIZE(1, lines_of("a\rb"));

    CHECK_SIZE(0, sentences_of(""));
    CHECK_SIZE(1, sentences_of("just words"));
    CHECK_SIZE(2, sentences_of("Hello. Bye!"));
    CHECK_SIZE(1, sentences_of("... and then"));
    CHECK_SIZE(2, sentences_of("Really?! Yes."));
    CHECK_SIZE(1, sentences_of("Pi is 3.14159 and that is it."));
    CHECK_SIZE(1, sentences_of("A.B"));
    CHECK_SIZE(1, sentences_of("Wait..."));
    CHECK_SIZE(1, sentences_of("One\nTwo\n"));
    CHECK_SIZE(2, sentences_of("안녕하세요. 반갑습니다!"));
    CHECK_SIZE(0, sentences_of("?!."));

    CHECK_SIZE(0, ts_code_point_length(""));
    CHECK_SIZE(3, ts_code_point_length("abc"));
    CHECK_SIZE(2, ts_code_point_length("한글"));
    CHECK_SIZE(1, ts_code_point_length("\xF0\x9D\x84\x9E"));
}

/* ------------------------------------------------------------------------- */
/* Frequencies                                                               */
/* ------------------------------------------------------------------------- */

static void test_frequencies(void)
{
    CHECK_TEXT("a:3|b:2|c:1", frequency_text("b a a c a b", false));
    CHECK_TEXT("apple:2|fig:2|pear:2", frequency_text("pear apple fig apple fig pear", false));
    CHECK_TEXT("B:1|a:1", frequency_text("a B", false));
    CHECK_TEXT("the:2|The:1", frequency_text("The the the", false));
    CHECK_TEXT("the:3|cat:1", frequency_text("The the THE cat", true));
    CHECK_TEXT("안녕:2", frequency_text("안녕 안녕", true));
    CHECK_TEXT("", frequency_text("", false));
}

/* ------------------------------------------------------------------------- */
/* Analysis and reports                                                      */
/* ------------------------------------------------------------------------- */

static void test_text_report(void)
{
    const char *report = render_report("sample.txt", "one two two three three three", 3, false, false);

    CHECK_TEXT("lines       1\n"
               "words       6\n"
               "characters  29\n"
               "bytes       29\n"
               "sentences   1\n"
               "top 3 words of 3 distinct (case-sensitive):\n"
               "  1. three                   3\n"
               "  2. two                     2\n"
               "  3. one                     1\n",
               report);

    CHECK_CONTAINS("(case-insensitive)",
                   render_report("x", "one two two", 3, true, false));
    CHECK_CONTAINS("top 1 words of 2 distinct",
                   render_report("x", "one one two", 1, false, false));
    CHECK_CONTAINS("top 0 words of 0 distinct",
                   render_report("x", "", 10, false, false));
}

static void test_long_word_padding(void)
{
    const char *report = render_report("x", "antidisestablishmentarianism antidisestablishmentarianism x",
                                       3, false, false);
    const char *first = strstr(report, "  1. antidisestablishmentarianism");
    const char *second = strstr(report, "  2. x");

    CHECK(first != NULL);
    CHECK(second != NULL);
    if (first != NULL && second != NULL) {
        const char *first_end = strchr(first, '\n');
        const char *second_end = strchr(second, '\n');
        CHECK(first_end != NULL && second_end != NULL);
        if (first_end != NULL && second_end != NULL) {
            CHECK_SIZE((size_t)(first_end - first), (size_t)(second_end - second));
            CHECK(*(first_end - 1) == '2');
            CHECK(*(second_end - 1) == '1');
        }
    }
}

static void test_json_report(void)
{
    const char *json = render_report("sample.txt", "one two two three three three", 1, false, true);

    CHECK_TEXT("{\n"
               "  \"input\": \"sample.txt\",\n"
               "  \"lines\": 1,\n"
               "  \"words\": 6,\n"
               "  \"characters\": 29,\n"
               "  \"bytes\": 29,\n"
               "  \"sentences\": 1,\n"
               "  \"distinctWords\": 3,\n"
               "  \"top\": 1,\n"
               "  \"ignoreCase\": false,\n"
               "  \"wordFrequencies\": [\n"
               "    {\"word\": \"three\", \"count\": 3}\n"
               "  ]\n"
               "}\n",
               json);

    CHECK_CONTAINS("\"wordFrequencies\": []", render_report("x", "", 10, false, true));
    CHECK_CONTAINS("\"ignoreCase\": true", render_report("x", "a a", 10, true, true));
    CHECK_CONTAINS("\"input\": \"<stdin>\"", render_report("<stdin>", "a a", 10, false, true));
}

static void test_json_escaping(void)
{
    ts_buffer buffer;

    ts_buffer_init(&buffer);
    CHECK_STATUS(TS_OK, ts_json_string(&buffer, "a\"b\\c"));
    CHECK_TEXT("\"a\\\"b\\\\c\"", buffer.data);
    ts_buffer_free(&buffer);

    ts_buffer_init(&buffer);
    CHECK_STATUS(TS_OK, ts_json_string(&buffer, "a\nb\tc"));
    CHECK_TEXT("\"a\\nb\\tc\"", buffer.data);
    ts_buffer_free(&buffer);

    ts_buffer_init(&buffer);
    CHECK_STATUS(TS_OK, ts_json_string(&buffer, "\x01"));
    CHECK_TEXT("\"\\u0001\"", buffer.data);
    ts_buffer_free(&buffer);

    ts_buffer_init(&buffer);
    CHECK_STATUS(TS_OK, ts_json_string(&buffer, "한글"));
    CHECK_TEXT("\"한글\"", buffer.data);
    ts_buffer_free(&buffer);
}

static void test_padding(void)
{
    ts_buffer buffer;

    ts_buffer_init(&buffer);
    CHECK_STATUS(TS_OK, ts_pad_right(&buffer, "ab", 5));
    CHECK_TEXT("ab   ", buffer.data);
    ts_buffer_free(&buffer);

    ts_buffer_init(&buffer);
    CHECK_STATUS(TS_OK, ts_pad_right(&buffer, "한글", 5));
    CHECK_TEXT("한글   ", buffer.data); /* padded by code point, not by byte */
    ts_buffer_free(&buffer);

    ts_buffer_init(&buffer);
    CHECK_STATUS(TS_OK, ts_pad_right(&buffer, "abcdef", 3));
    CHECK_TEXT("abcdef", buffer.data);
    ts_buffer_free(&buffer);
}

static void test_metrics(void)
{
    ts_text decoded;
    ts_analysis analysis;

    CHECK_STATUS(TS_OK, decode_text("One two.\nThree\n", 15, &decoded));
    CHECK_STATUS(TS_OK, ts_analyze("x", &decoded, 10, false, &analysis));
    CHECK_SIZE(2, analysis.metrics.lines);
    CHECK_SIZE(3, analysis.metrics.words);
    CHECK_SIZE(15, analysis.metrics.characters);
    CHECK_SIZE(15, analysis.metrics.bytes);
    CHECK_SIZE(2, analysis.metrics.sentences);
    CHECK_SIZE(3, analysis.frequencies.length);
    CHECK_SIZE(3, ts_shown_count(&analysis));
    CHECK(!ts_analysis_ignore_case(&analysis));
    ts_analysis_free(&analysis);
    ts_text_free(&decoded);

    /* Korean: six syllables of three bytes each, plus a newline. */
    CHECK_STATUS(TS_OK, decode_text("안녕하세요\n", 16, &decoded));
    CHECK_STATUS(TS_OK, ts_analyze("x", &decoded, 2, true, &analysis));
    CHECK_SIZE(6, analysis.metrics.characters);
    CHECK_SIZE(16, analysis.metrics.bytes);
    CHECK_SIZE(1, analysis.metrics.words);
    CHECK_SIZE(1, ts_shown_count(&analysis));
    CHECK(ts_analysis_ignore_case(&analysis));
    ts_analysis_free(&analysis);
    ts_text_free(&decoded);
}

/* ------------------------------------------------------------------------- */
/* Edge cases                                                                */
/* ------------------------------------------------------------------------- */

static void test_argument_handling(void)
{
    ts_text text;
    ts_analysis analysis;

    CHECK_STATUS(TS_ERR_ARGUMENT, ts_text_decode(NULL, 4, &text, NULL));
    CHECK_STATUS(TS_ERR_ARGUMENT, ts_text_decode((const unsigned char *)"a", 1, NULL, NULL));
    CHECK_STATUS(TS_ERR_ARGUMENT, ts_tokenize(NULL, NULL));

    CHECK_STATUS(TS_OK, decode_text("a b", 3, &text));
    CHECK_STATUS(TS_ERR_ARGUMENT, ts_analyze("x", &text, 0, false, &analysis));
    CHECK_STATUS(TS_OK, ts_analyze("x", &text, 1, false, &analysis));
    CHECK_SIZE(1, ts_shown_count(&analysis));
    ts_analysis_free(&analysis);
    ts_text_free(&text);
}

int main(void)
{
    test_decoding();
    test_character_classes();
    test_tokenizing();
    test_counting();
    test_frequencies();
    test_text_report();
    test_long_word_padding();
    test_json_report();
    test_json_escaping();
    test_padding();
    test_metrics();
    test_argument_handling();

    printf("%d/%d checks passed\n", checks_run - checks_failed, checks_run);
    if (checks_failed != 0) {
        printf("%d checks failed\n", checks_failed);
        return 1;
    }
    return 0;
}
