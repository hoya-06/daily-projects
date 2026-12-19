/*
 * Day 7 — tests for the byte buffer, strict UTF-8 validation, line splitting,
 * the LCS edit script, hunk grouping and the three renderers.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "unidiff.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks_run;
static int checks_failed;

static void check(const char *name, bool ok)
{
    checks_run++;
    if (!ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n", name);
    }
}

static void check_string(const char *name, const char *expected, const char *actual)
{
    checks_run++;
    if (strcmp(expected, actual) != 0) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%s>\n  but was  <%s>\n", name, expected,
                actual);
    }
}

static void check_long(const char *name, long long expected, long long actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%lld>\n  but was  <%lld>\n", name, expected,
                actual);
    }
}

static void check_size(const char *name, size_t expected, size_t actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%zu>\n  but was  <%zu>\n", name, expected,
                actual);
    }
}

/* -- helpers -------------------------------------------------------------- */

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

static bool line_is(const ud_file *file, size_t index, const char *text, bool newline)
{
    if (index >= file->line_count) {
        return false;
    }
    const ud_line *line = &file->lines[index];
    return line->len == strlen(text) && line->newline == newline
           && (line->len == 0 || memcmp(line->ptr, text, line->len) == 0);
}

static bool build_file(const unsigned char *bytes, size_t length, const char *name,
                       ud_file *file, char *message, size_t message_len)
{
    return ud_file_from_bytes(bytes, length, name, file, message, message_len);
}

static bool text_file(const char *text, ud_file *file, char *message, size_t message_len)
{
    return build_file((const unsigned char *)text, strlen(text), "old.txt", file, message,
                      message_len);
}

/* Files and their edit script, alive together because ops point into lines. */
typedef struct {
    ud_file old_file;
    ud_file new_file;
    ud_script script;
} pair;

static bool pair_build_named(pair *p, const char *old_text, const char *new_text,
                             const char *old_name, const char *new_name)
{
    char message[512];
    memset(p, 0, sizeof *p);
    if (!build_file((const unsigned char *)old_text, strlen(old_text), old_name, &p->old_file,
                    message, sizeof message)) {
        return false;
    }
    if (!build_file((const unsigned char *)new_text, strlen(new_text), new_name, &p->new_file,
                    message, sizeof message)) {
        ud_file_free(&p->old_file);
        return false;
    }
    if (!ud_build_script(&p->old_file, &p->new_file, &p->script, message, sizeof message)) {
        ud_file_free(&p->old_file);
        ud_file_free(&p->new_file);
        return false;
    }
    return true;
}

static bool pair_build(pair *p, const char *old_text, const char *new_text)
{
    return pair_build_named(p, old_text, new_text, "old.txt", "new.txt");
}

static void pair_free(pair *p)
{
    ud_script_free(&p->script);
    ud_file_free(&p->old_file);
    ud_file_free(&p->new_file);
}

static void script_kinds(const ud_script *script, char *out, size_t out_len)
{
    size_t count = script->count < out_len - 1 ? script->count : out_len - 1;
    for (size_t i = 0; i < count; i++) {
        out[i] = script->ops[i].kind;
    }
    out[count] = '\0';
}

static bool check_kinds(const char *name, const char *old_text, const char *new_text,
                        const char *expected)
{
    pair p;
    if (!pair_build(&p, old_text, new_text)) {
        check(name, false);
        return false;
    }
    char kinds[256];
    script_kinds(&p.script, kinds, sizeof kinds);
    check_string(name, expected, kinds);
    pair_free(&p);
    return true;
}

static bool script_produces(const ud_script *script, const ud_file *old_file,
                            const ud_file *new_file)
{
    size_t old_position = 0;
    size_t new_position = 0;
    for (size_t i = 0; i < script->count; i++) {
        const ud_op *op = &script->ops[i];
        if (op->kind == UD_EQUAL) {
            if (old_position >= old_file->line_count
                || !lines_equal(&old_file->lines[old_position], op->line)) {
                return false;
            }
            if (new_position >= new_file->line_count
                || !lines_equal(&new_file->lines[new_position], op->line)) {
                return false;
            }
            old_position++;
            new_position++;
        } else if (op->kind == UD_DELETE) {
            if (old_position >= old_file->line_count
                || !lines_equal(&old_file->lines[old_position], op->line)) {
                return false;
            }
            old_position++;
        } else if (op->kind == UD_INSERT) {
            if (new_position >= new_file->line_count
                || !lines_equal(&new_file->lines[new_position], op->line)) {
                return false;
            }
            new_position++;
        } else {
            return false;
        }
    }
    return old_position == old_file->line_count && new_position == new_file->line_count;
}

static bool build_summary_pair(pair *p, ud_summary *summary, int context)
{
    char message[512];
    memset(summary, 0, sizeof *summary);
    return ud_build_summary(&p->old_file, &p->new_file, &p->script, context, summary, message,
                            sizeof message);
}

static void header_of(const ud_hunk *hunk, char *out, size_t out_len)
{
    ud_format_hunk_header(hunk, out, out_len);
}

static void write_tmp(const char *path, const void *data, size_t length)
{
    FILE *stream = fopen(path, "wb");
    if (stream != NULL) {
        fwrite(data, 1, length, stream);
        fclose(stream);
    }
}

static size_t count_byte(const char *text, char c)
{
    size_t count = 0;
    for (size_t i = 0; text[i] != '\0'; i++) {
        if (text[i] == c) {
            count++;
        }
    }
    return count;
}

/* -- 1. byte buffer ------------------------------------------------------- */

static void buffer_checks(void)
{
    ud_buffer buffer;
    ud_buffer_init(&buffer);
    check("buffer starts empty", buffer.length == 0 && buffer.capacity == 0);
    check("buffer append text", ud_buffer_append(&buffer, "hello"));
    check_string("buffer contents", "hello", buffer.data);
    check("buffer append more", ud_buffer_append(&buffer, " world"));
    check_string("buffer concatenated", "hello world", buffer.data);
    check_size("buffer length", 11, buffer.length);
    check("buffer append n with nul byte", ud_buffer_append_n(&buffer, "x\0y", 3));
    check_size("buffer length counts nul", 14, buffer.length);
    check("buffer append char", ud_buffer_append_char(&buffer, '!'));
    check("buffer append size", ud_buffer_append_size(&buffer, 12345));
    check("buffer grows past capacity", ud_buffer_append(&buffer, "012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789"));
    check_size("buffer grown length", 14 + 1 + 5 + 90, buffer.length);
    ud_buffer_free(&buffer);
    check("buffer freed", buffer.data == NULL && buffer.length == 0);

    ud_buffer small;
    ud_buffer_init(&small);
    check("buffer empty append", ud_buffer_append(&small, ""));
    check_string("buffer empty value", "", small.data);
    ud_buffer_free(&small);
}

/* -- 2. strict UTF-8 validation ------------------------------------------- */

static void expect_decode_error(const char *name, const unsigned char *bytes, size_t length,
                                const char *file_name, const char *expected_message)
{
    ud_file file;
    char message[512];
    message[0] = '\0';
    bool ok = build_file(bytes, length, file_name, &file, message, sizeof message);
    checks_run++;
    if (ok || strcmp(message, expected_message) != 0) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected error <%s>\n  but was ok=%d <%s>\n", name,
                expected_message, ok ? 1 : 0, message);
    }
    if (ok) {
        ud_file_free(&file);
    }
}

static void decode_checks(void)
{
    ud_file file;
    char message[512];

    check("decode ascii", text_file("hello\n", &file, message, sizeof message));
    check("decode ascii line", line_is(&file, 0, "hello", true));
    ud_file_free(&file);

    const char *korean = "안녕하세요 🌟";
    check("decode korean and emoji",
          build_file((const unsigned char *)korean, strlen(korean), "a", &file, message,
                     sizeof message));
    check("decode korean kept",
          file.line_count == 1 && file.lines[0].len == strlen(korean)
              && memcmp(file.lines[0].ptr, korean, strlen(korean)) == 0);
    ud_file_free(&file);

    check("decode empty",
          build_file((const unsigned char *)"", 0, "a", &file, message, sizeof message));
    check_size("empty file has no lines", 0, file.line_count);
    ud_file_free(&file);

    const unsigned char bom_day[] = {0xEF, 0xBB, 0xBF, 'D', 'a', 'y', '\n'};
    check("one leading bom is dropped",
          build_file(bom_day, sizeof bom_day, "a", &file, message, sizeof message));
    check("bom dropped line", line_is(&file, 0, "Day", true));
    ud_file_free(&file);

    const unsigned char two_boms[] = {0xEF, 0xBB, 0xBF, 0xEF, 0xBB, 0xBF, 'D', 'a', 'y'};
    check("second bom is kept",
          build_file(two_boms, sizeof two_boms, "a", &file, message, sizeof message));
    check("second bom remains in line", file.lines[0].len == 6
                                             && memcmp(file.lines[0].ptr, "\xEF\xBB\xBF" "Day", 6) == 0);
    ud_file_free(&file);

    const unsigned char middle_bom[] = {'a', 0xEF, 0xBB, 0xBF, 'b'};
    check("bom in the middle is kept",
          build_file(middle_bom, sizeof middle_bom, "a", &file, message, sizeof message));
    check_size("middle bom line length", 5, file.lines[0].len);
    ud_file_free(&file);

    const unsigned char bad_start[] = {0xFF, '\n'};
    expect_decode_error("invalid byte at start", bad_start, sizeof bad_start, "in.txt",
                        "'in.txt' is not valid UTF-8 (byte offset 0).");

    const unsigned char bad_after_korean[] = {0xED, 0x95, 0x9C, ' ', 0xFF};
    expect_decode_error("invalid byte offset counts bytes", bad_after_korean,
                        sizeof bad_after_korean, "한글.txt",
                        "'한글.txt' is not valid UTF-8 (byte offset 4).");

    const unsigned char truncated[] = {'a', 'b', 0xE2, 0x82};
    expect_decode_error("truncated sequence", truncated, sizeof truncated, "x",
                        "'x' is not valid UTF-8 (byte offset 2).");

    const unsigned char overlong[] = {0xC0, 0xAF};
    expect_decode_error("overlong encoding", overlong, sizeof overlong, "x",
                        "'x' is not valid UTF-8 (byte offset 0).");

    const unsigned char surrogate[] = {0xED, 0xA0, 0x80};
    expect_decode_error("surrogate encoding", surrogate, sizeof surrogate, "x",
                        "'x' is not valid UTF-8 (byte offset 0).");

    const unsigned char lone_continuation[] = {0x80};
    expect_decode_error("continuation without lead", lone_continuation,
                        sizeof lone_continuation, "x",
                        "'x' is not valid UTF-8 (byte offset 0).");
}

/* -- 3. line splitting ---------------------------------------------------- */

static void split_checks(void)
{
    ud_file file;
    char message[512];

    check("split empty text",
          text_file("", &file, message, sizeof message));
    check_size("split empty text lines", 0, file.line_count);
    ud_file_free(&file);

    text_file("abc", &file, message, sizeof message);
    check("split single line without newline", file.line_count == 1 && line_is(&file, 0, "abc", false));
    ud_file_free(&file);

    text_file("abc\n", &file, message, sizeof message);
    check("split single line with lf", file.line_count == 1 && line_is(&file, 0, "abc", true));
    ud_file_free(&file);

    text_file("a\nb\n", &file, message, sizeof message);
    check("split two lines count", file.line_count == 2);
    check("split two lines first", line_is(&file, 0, "a", true));
    check("split two lines second", line_is(&file, 1, "b", true));
    ud_file_free(&file);

    text_file("a\nb", &file, message, sizeof message);
    check("split last without newline count", file.line_count == 2);
    check("split last without newline flag", line_is(&file, 1, "b", false));
    ud_file_free(&file);

    text_file("a\r\nb\r\n", &file, message, sizeof message);
    check("split crlf count", file.line_count == 2);
    check("split crlf first", line_is(&file, 0, "a", true));
    check("split crlf second", line_is(&file, 1, "b", true));
    ud_file_free(&file);

    text_file("a\rb\r", &file, message, sizeof message);
    check("split bare cr count", file.line_count == 2);
    check("split bare cr first", line_is(&file, 0, "a", true));
    check("split bare cr second", line_is(&file, 1, "b", true));
    ud_file_free(&file);

    text_file("a\r\nb\rc\nd", &file, message, sizeof message);
    check("split mixed count", file.line_count == 4);
    check("split mixed line 0", line_is(&file, 0, "a", true));
    check("split mixed line 1", line_is(&file, 1, "b", true));
    check("split mixed line 2", line_is(&file, 2, "c", true));
    check("split mixed line 3", line_is(&file, 3, "d", false));
    ud_file_free(&file);

    text_file("\n", &file, message, sizeof message);
    check("only newline is one empty line", file.line_count == 1 && line_is(&file, 0, "", true));
    ud_file_free(&file);

    text_file("\r\n", &file, message, sizeof message);
    check("only crlf is one empty line", file.line_count == 1 && line_is(&file, 0, "", true));
    ud_file_free(&file);

    text_file("\n\n", &file, message, sizeof message);
    check("two newlines are two empty lines", file.line_count == 2 && line_is(&file, 0, "", true)
                                                  && line_is(&file, 1, "", true));
    ud_file_free(&file);

    text_file("a\n\nb\n", &file, message, sizeof message);
    check("blank line between text count", file.line_count == 3);
    check("blank line between text middle", line_is(&file, 1, "", true));
    ud_file_free(&file);

    text_file("a\r\n\rb", &file, message, sizeof message);
    check("crlf then bare cr count", file.line_count == 3);
    check("crlf then bare cr middle", line_is(&file, 1, "", true));
    check("crlf then bare cr last", line_is(&file, 2, "b", false));
    ud_file_free(&file);

    text_file("한글\n🌟\n", &file, message, sizeof message);
    check("unicode lines count", file.line_count == 2);
    check("unicode first line", line_is(&file, 0, "한글", true));
    check("unicode second line", line_is(&file, 1, "🌟", true));
    ud_file_free(&file);

    text_file("\na", &file, message, sizeof message);
    check("empty first line", file.line_count == 2 && line_is(&file, 0, "", true)
                                   && line_is(&file, 1, "a", false));
    ud_file_free(&file);

    text_file("a\r", &file, message, sizeof message);
    check("cr at end without lf", file.line_count == 1 && line_is(&file, 0, "a", true));
    ud_file_free(&file);
}

/* -- 4. reading files and stdin ------------------------------------------- */

static void read_checks(void)
{
    char message[512];
    ud_file file;

    const char *path = "test_unidiff_tmp_input.txt";
    const unsigned char data[] = {0xEF, 0xBB, 0xBF, 'a', '\r', '\n', 'b'};
    write_tmp(path, data, sizeof data);
    check("read file with bom and crlf",
          ud_read_source(path, NULL, &file, message, sizeof message));
    check_string("read file name kept", path, file.name);
    check("read file crlf line", file.line_count == 2 && line_is(&file, 0, "a", true));
    check("read file no newline flag", line_is(&file, 1, "b", false));
    ud_file_free(&file);
    remove(path);

    FILE *stream = tmpfile();
    fputs("one\ntwo\n", stream);
    rewind(stream);
    check("read stdin named", ud_read_source("-", stream, &file, message, sizeof message));
    check_string("stdin display name", "<stdin>", file.name);
    check("stdin lines", file.line_count == 2 && line_is(&file, 0, "one", true)
                              && line_is(&file, 1, "two", true));
    ud_file_free(&file);
    fclose(stream);

    stream = tmpfile();
    fputc('a', stream);
    fputc('\n', stream);
    fputc(0xFF, stream);
    rewind(stream);
    bool ok = ud_read_source("-", stream, &file, message, sizeof message);
    check("stdin invalid utf8 rejected", !ok);
    check_string("stdin invalid utf8 message",
                 "'<stdin>' is not valid UTF-8 (byte offset 2).", message);
    fclose(stream);

    ok = ud_read_source("/nonexistent/definitely/missing.txt", NULL, &file, message,
                        sizeof message);
    check("missing file rejected", !ok);
    check("missing file message prefix", strncmp(message, "cannot read '/nonexistent/definitely/missing.txt'", 49) == 0);
    check("missing file reason", strstr(message, "No such file or directory") != NULL);

    path = "test_unidiff_tmp_empty.txt";
    write_tmp(path, "", 0);
    check("read empty file", ud_read_source(path, NULL, &file, message, sizeof message));
    check_size("read empty file lines", 0, file.line_count);
    ud_file_free(&file);
    remove(path);

    path = "test_unidiff_tmp_이전.txt";
    const char *korean_line = "가\n";
    write_tmp(path, korean_line, strlen(korean_line));
    check("read korean file name", ud_read_source(path, NULL, &file, message, sizeof message));
    check_string("korean file name kept as given", path, file.name);
    check("korean file line", file.line_count == 1 && line_is(&file, 0, "가", true));
    ud_file_free(&file);
    remove(path);
}

/* -- 5. LCS length -------------------------------------------------------- */

static bool lcs_of(const char *old_text, const char *new_text, size_t *length)
{
    ud_file old;
    ud_file fresh;
    char message[512];
    if (!text_file(old_text, &old, message, sizeof message)) {
        return false;
    }
    if (!build_file((const unsigned char *)new_text, strlen(new_text), "new.txt", &fresh, message,
                    sizeof message)) {
        ud_file_free(&old);
        return false;
    }
    bool ok = ud_lcs_length(&old, &fresh, length, message, sizeof message);
    ud_file_free(&old);
    ud_file_free(&fresh);
    return ok;
}

static void lcs_length_checks(void)
{
    size_t length = 99;

    check("lcs empty old", lcs_of("", "a\n", &length));
    check_size("lcs empty old value", 0, length);
    check("lcs empty new", lcs_of("a\n", "", &length));
    check_size("lcs empty new value", 0, length);
    check("lcs both empty", lcs_of("", "", &length));
    check_size("lcs both empty value", 0, length);
    check("lcs identical", lcs_of("a\nb\nc\n", "a\nb\nc\n", &length));
    check_size("lcs identical value", 3, length);
    check("lcs one common line", lcs_of("a\nb\nc\n", "x\nb\ny\n", &length));
    check_size("lcs one common line value", 1, length);
    check("lcs disjoint", lcs_of("a\nb\n", "x\ny\n", &length));
    check_size("lcs disjoint value", 0, length);
    check("lcs repeated lines", lcs_of("a\nb\na\nb\n", "b\na\nb\na\n", &length));
    check_size("lcs repeated lines value", 3, length);
    check("lcs newline flag matters", lcs_of("a\nb", "a\nb\n", &length));
    check_size("lcs newline flag value", 1, length);

    /* 4001 x 4000 lines exceeds the 16,000,000-cell limit. */
    ud_buffer old_bytes;
    ud_buffer new_bytes;
    ud_buffer_init(&old_bytes);
    ud_buffer_init(&new_bytes);
    char line[32];
    for (int i = 0; i < 4001; i++) {
        snprintf(line, sizeof line, "o%d\n", i);
        ud_buffer_append(&old_bytes, line);
    }
    for (int i = 0; i < 4000; i++) {
        snprintf(line, sizeof line, "n%d\n", i);
        ud_buffer_append(&new_bytes, line);
    }
    ud_file old;
    ud_file fresh;
    char message[512];
    bool built_old = build_file((const unsigned char *)old_bytes.data, old_bytes.length, "old.txt",
                                &old, message, sizeof message);
    bool built_new = build_file((const unsigned char *)new_bytes.data, new_bytes.length, "new.txt",
                                &fresh, message, sizeof message);
    check("large inputs build", built_old && built_new);
    bool ok = ud_lcs_length(&old, &fresh, &length, message, sizeof message);
    check("lcs length table limit enforced", !ok);
    check("lcs length limit message mentions table", strstr(message, "LCS table") != NULL);
    check("lcs length limit message mentions limit",
          strstr(message, "16000000") != NULL);
    ud_file_free(&old);
    ud_file_free(&fresh);
    ud_buffer_free(&old_bytes);
    ud_buffer_free(&new_bytes);
}

/* -- 6. edit script ------------------------------------------------------- */

static void script_checks(void)
{
    pair p;
    char message[512];

    check("script both empty", pair_build(&p, "", ""));
    check_size("script both empty count", 0, p.script.count);
    pair_free(&p);

    check("script identical files build", pair_build(&p, "a\nb\nc\n", "a\nb\nc\n"));
    {
        char kinds[64];
        script_kinds(&p.script, kinds, sizeof kinds);
        check_string("script identical files kinds", "   ", kinds);
        check("script identical replays", script_produces(&p.script, &p.old_file, &p.new_file));
    }
    pair_free(&p);

    check("script old empty build", pair_build(&p, "", "a\nb\n"));
    {
        char kinds[64];
        script_kinds(&p.script, kinds, sizeof kinds);
        check_string("script old empty all inserts", "++", kinds);
        check("script old empty first line", p.script.ops[0].line->len == 1
                                                 && p.script.ops[0].line->ptr[0] == 'a');
        check("script old empty second line", p.script.ops[1].line->len == 1
                                                  && p.script.ops[1].line->ptr[0] == 'b');
    }
    pair_free(&p);

    check("script new empty build", pair_build(&p, "a\nb\n", ""));
    {
        char kinds[64];
        script_kinds(&p.script, kinds, sizeof kinds);
        check_string("script new empty all deletes", "--", kinds);
    }
    pair_free(&p);

    check("script replaced line build", pair_build(&p, "a\nb\nc\n", "a\nX\nc\n"));
    {
        char kinds[64];
        script_kinds(&p.script, kinds, sizeof kinds);
        check_string("script replaced line kinds", " -+ ", kinds);
    }
    pair_free(&p);
    check_kinds("script replaced line is delete then insert", "a\nb\nc\n", "a\nX\nc\n", " -+ ");
    check_kinds("script insertion in the middle", "a\nb\n", "a\nx\nb\n", " + ");
    check_kinds("script deletion in the middle", "a\nx\nb\n", "a\nb\n", " - ");
    check_kinds("script insertion at the start", "a\n", "x\na\n", "+ ");
    check_kinds("script insertion at the end", "a\n", "a\nx\n", " +");
    check_kinds("script tie prefers deletion", "a\nb\n", "b\na\n", "- +");
    check_kinds("script repeated lines stay short", "a\na\na\nb\n", "a\na\nb\n", "  - ");
    check_kinds("script newline flag difference", "a\nb\n", "a\nb", " -+");
    check_kinds("script crlf and lf are equal", "a\r\nb\r\n", "a\nb\n", "  ");
    check_kinds("script crlf changed line", "a\r\nb\r\n", "a\r\nc\r\n", " -+");
    check_kinds("script prefix and suffix matched", "p\np\na\ns\ns\n", "p\np\nx\ns\ns\n", "  -+  ");
    check_kinds("script prefix and suffix do not overlap", "a\na\na\n", "a\na\n", "  -");
    check_kinds("script suffix without prefix", "x\na\nb\n", "y\na\nb\n", "-+  ");
    check_kinds("script prefix without suffix", "a\nb\nx\n", "a\nb\ny\n", "  -+");
    check_kinds("script completely different files", "a\nb\nc\n", "x\ny\nz\n", "---+++");
    check_kinds("script interleaved changes minimal", "1\n2\n3\n4\n5\n6\n7\n8\n",
                "1\nX\n3\n4\n5\n6\n7\nY\n", " -+     -+");

    check("script newline flag ops build", pair_build(&p, "a\nb\n", "a\nb"));
    check("script removed line has newline flag", p.script.ops[1].line->newline);
    check("script added line lacks newline flag", !p.script.ops[2].line->newline);
    pair_free(&p);

    check("script tie ops build", pair_build(&p, "a\nb\n", "b\na\n"));
    check("script tie ops length", p.script.count == 3);
    check("script tie first op is a", p.script.ops[0].kind == UD_DELETE
                                           && p.script.ops[0].line->ptr[0] == 'a');
    check("script tie second op is b", p.script.ops[1].kind == UD_EQUAL
                                           && p.script.ops[1].line->ptr[0] == 'b');
    check("script tie third op is a", p.script.ops[2].kind == UD_INSERT
                                          && p.script.ops[2].line->ptr[0] == 'a');
    pair_free(&p);

    check("script interleaved replays", pair_build(&p, "1\n2\n3\n4\n5\n6\n7\n8\n",
                                                   "1\nX\n3\n4\n5\n6\n7\nY\n"));
    check("script interleaved applies", script_produces(&p.script, &p.old_file, &p.new_file));
    {
        char kinds[64];
        script_kinds(&p.script, kinds, sizeof kinds);
        check_size("script interleaved deletes", 2, count_byte(kinds, '-'));
        check_size("script interleaved inserts", 2, count_byte(kinds, '+'));
    }
    pair_free(&p);

    check("script replays to new file", pair_build(&p,
                                                   "alpha\nbeta\ngamma\ndelta\nepsilon\n",
                                                   "alpha\nbeta changed\ngamma\ndelta inserted\nepsilon\nzeta\n"));
    check("script replay result", script_produces(&p.script, &p.old_file, &p.new_file));
    pair_free(&p);

    /* 300 lines with three edits: the prefix/suffix trimming keeps it small. */
    ud_buffer old_big;
    ud_buffer new_big;
    ud_buffer_init(&old_big);
    ud_buffer_init(&new_big);
    char line[64];
    for (int i = 0; i < 300; i++) {
        snprintf(line, sizeof line, "line %d\n", i);
        ud_buffer_append(&old_big, line);
        if (i == 10) {
            ud_buffer_append(&new_big, "changed 10\n");
        } else if (i == 150) {
            ud_buffer_append(&new_big, "inserted\nline 150\n");
        } else if (i == 200) {
            ud_buffer_append(&new_big, "changed 200\n");
        } else {
            ud_buffer_append(&new_big, line);
        }
    }
    ud_file old_file;
    ud_file new_file;
    check("many lines files build",
          build_file((const unsigned char *)old_big.data, old_big.length, "old.txt", &old_file,
                     message, sizeof message)
              && build_file((const unsigned char *)new_big.data, new_big.length, "new.txt",
                            &new_file, message, sizeof message));
    ud_script big_script;
    memset(&big_script, 0, sizeof big_script);
    check("many lines script builds",
          ud_build_script(&old_file, &new_file, &big_script, message, sizeof message));
    check("many lines script replays", script_produces(&big_script, &old_file, &new_file));
    {
        size_t deletes = 0;
        size_t inserts = 0;
        for (size_t i = 0; i < big_script.count; i++) {
            if (big_script.ops[i].kind == UD_DELETE) {
                deletes++;
            } else if (big_script.ops[i].kind == UD_INSERT) {
                inserts++;
            }
        }
        check_size("many lines deletes", 2, deletes);
        check_size("many lines inserts", 3, inserts);
    }
    ud_script_free(&big_script);
    ud_file_free(&old_file);
    ud_file_free(&new_file);
    ud_buffer_free(&old_big);
    ud_buffer_free(&new_big);

    /* 4001 x 4000 distinct lines: the middle table exceeds the limit. */
    ud_buffer too_old;
    ud_buffer too_new;
    ud_buffer_init(&too_old);
    ud_buffer_init(&too_new);
    for (int i = 0; i < 4001; i++) {
        snprintf(line, sizeof line, "old-%d\n", i);
        ud_buffer_append(&too_old, line);
    }
    for (int i = 0; i < 4000; i++) {
        snprintf(line, sizeof line, "new-%d\n", i);
        ud_buffer_append(&too_new, line);
    }
    check("too large files build",
          build_file((const unsigned char *)too_old.data, too_old.length, "old.txt", &old_file,
                     message, sizeof message)
              && build_file((const unsigned char *)too_new.data, too_new.length, "new.txt",
                            &new_file, message, sizeof message));
    bool too_large_ok = ud_build_script(&old_file, &new_file, &big_script, message,
                                        sizeof message);
    check("too large middle rejected", !too_large_ok);
    check_string("too large middle message",
                 "comparison needs an LCS table of 16012002 cells (limit 16000000).",
                 message);
    ud_file_free(&old_file);
    ud_file_free(&new_file);
    ud_buffer_free(&too_old);
    ud_buffer_free(&too_new);

    /* 5000 common lines on each side of a single change still fit. */
    ud_buffer common_old;
    ud_buffer common_new;
    ud_buffer_init(&common_old);
    ud_buffer_init(&common_new);
    for (int i = 0; i < 5000; i++) {
        snprintf(line, sizeof line, "same-%d\n", i);
        ud_buffer_append(&common_old, line);
        ud_buffer_append(&common_new, line);
    }
    ud_buffer_append(&common_old, "old\n");
    ud_buffer_append(&common_new, "new\n");
    for (int i = 0; i < 5000; i++) {
        snprintf(line, sizeof line, "same-%d\n", i);
        ud_buffer_append(&common_old, line);
        ud_buffer_append(&common_new, line);
    }
    check("trimmed big files build",
          build_file((const unsigned char *)common_old.data, common_old.length, "old.txt",
                     &old_file, message, sizeof message)
              && build_file((const unsigned char *)common_new.data, common_new.length, "new.txt",
                            &new_file, message, sizeof message));
    check("trimmed big files compare",
          ud_build_script(&old_file, &new_file, &big_script, message, sizeof message));
    {
        size_t deletes = 0;
        size_t inserts = 0;
        for (size_t i = 0; i < big_script.count; i++) {
            if (big_script.ops[i].kind == UD_DELETE) {
                deletes++;
            } else if (big_script.ops[i].kind == UD_INSERT) {
                inserts++;
            }
        }
        check_size("trimmed big files deletes", 1, deletes);
        check_size("trimmed big files inserts", 1, inserts);
    }
    ud_script_free(&big_script);
    ud_file_free(&old_file);
    ud_file_free(&new_file);
    ud_buffer_free(&common_old);
    ud_buffer_free(&common_new);
}

/* -- 7. summary counts ---------------------------------------------------- */

static void summary_checks(void)
{
    pair p;
    ud_summary summary;
    char header[128];

    pair_build(&p, "a\nb\n", "a\nb\n");
    check("summary identical builds", build_summary_pair(&p, &summary, 3));
    check("summary identical flag", summary.identical);
    check_size("summary identical added", 0, summary.added);
    check_size("summary identical removed", 0, summary.removed);
    check_size("summary identical unchanged", 2, summary.unchanged);
    check_size("summary identical old lines", 2, p.old_file.line_count);
    check_size("summary identical new lines", 2, p.new_file.line_count);
    check_size("summary identical hunk count", 0, summary.hunk_count);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "", "");
    check("summary both empty builds", build_summary_pair(&p, &summary, 3));
    check("summary both empty identical", summary.identical);
    check_size("summary both empty unchanged", 0, summary.unchanged);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\n", "a\nX\nc\n");
    check("summary replacement builds", build_summary_pair(&p, &summary, 3));
    check("summary replacement not identical", !summary.identical);
    check_size("summary replacement added", 1, summary.added);
    check_size("summary replacement removed", 1, summary.removed);
    check_size("summary replacement unchanged", 2, summary.unchanged);
    check_size("summary replacement old lines", 3, summary.old_file->line_count);
    check_size("summary replacement new lines", 3, summary.new_file->line_count);
    check_string("summary old name", "old.txt", summary.old_file->name);
    check_string("summary new name", "new.txt", summary.new_file->name);
    check_long("summary context copied", 3, summary.context);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\n", "b\n");
    check("summary context five builds", build_summary_pair(&p, &summary, 5));
    check_long("summary context five value", 5, summary.context);
    check_size("summary context five old count", 1, summary.hunks[0].old_count);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("summary context five header", "@@ -1,1 +1,1 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\n", "a\nb\nc\nd\ne\n");
    check("summary unequal lengths builds", build_summary_pair(&p, &summary, 3));
    check_size("summary unequal old lines", 3, summary.old_file->line_count);
    check_size("summary unequal new lines", 5, summary.new_file->line_count);
    check_size("summary unequal added", 2, summary.added);
    check_size("summary unequal removed", 0, summary.removed);
    check_size("summary unequal unchanged", 3, summary.unchanged);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10\n", "1\nX\n3\n4\n5\n6\n7\n8\nY\n10\n");
    check("summary interleaved builds", build_summary_pair(&p, &summary, 1));
    check_size("summary interleaved added", 2, summary.added);
    check_size("summary interleaved removed", 2, summary.removed);
    check_size("summary interleaved unchanged", 8, summary.unchanged);
    check_size("summary interleaved hunk count", 2, summary.hunk_count);
    check("summary interleaved hunks have changes",
          summary.hunks[0].added + summary.hunks[0].removed > 0
              && summary.hunks[1].added + summary.hunks[1].removed > 0);
    ud_summary_free(&summary);
    pair_free(&p);
}

/* -- 8. hunk headers ------------------------------------------------------ */

static void header_checks(void)
{
    pair p;
    ud_summary summary;
    char header[128];

    pair_build(&p, "a\nb\nc\n", "a\nX\nc\n");
    build_summary_pair(&p, &summary, 3);
    check_size("header replacement hunk count", 1, summary.hunk_count);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header single replacement", "@@ -1,3 +1,3 @@", header);
    check_size("header replacement added", 1, summary.hunks[0].added);
    check_size("header replacement removed", 1, summary.hunks[0].removed);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\n", "b\n");
    build_summary_pair(&p, &summary, 3);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header count printed when one", "@@ -1,1 +1,1 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "", "a\nb\nc\n");
    build_summary_pair(&p, &summary, 3);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header insert into empty old", "@@ -0,0 +1,3 @@", header);
    check_size("header insert old start", 0, summary.hunks[0].old_start);
    check_size("header insert old count", 0, summary.hunks[0].old_count);
    check_size("header insert new start", 1, summary.hunks[0].new_start);
    check_size("header insert new count", 3, summary.hunks[0].new_count);
    check_size("header insert added", 3, summary.hunks[0].added);
    check_size("header insert removed", 0, summary.hunks[0].removed);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\n", "");
    build_summary_pair(&p, &summary, 3);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header delete everything", "@@ -1,2 +0,0 @@", header);
    check_size("header delete old start", 1, summary.hunks[0].old_start);
    check_size("header delete old count", 2, summary.hunks[0].old_count);
    check_size("header delete new start", 0, summary.hunks[0].new_start);
    check_size("header delete new count", 0, summary.hunks[0].new_count);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\n", "a\nb\nc\n");
    build_summary_pair(&p, &summary, 3);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header append at end", "@@ -1,2 +1,3 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\n", "x\na\n");
    build_summary_pair(&p, &summary, 0);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header insert at start context zero", "@@ -0,0 +1,1 @@", header);
    check_size("header insert start context zero added", 1, summary.hunks[0].added);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\n", "a\nb\nx\n");
    build_summary_pair(&p, &summary, 0);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header insert at end context zero", "@@ -2,0 +3,1 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "X\nb\n", "Y\nb\n");
    build_summary_pair(&p, &summary, 5);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header clamped at file start", "@@ -1,2 +1,2 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\nd\ne\nX\n", "a\nb\nc\nd\ne\nY\n");
    build_summary_pair(&p, &summary, 10);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header clamped at file end", "@@ -1,6 +1,6 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\nd\ne\n", "a\nb\nX\nd\ne\n");
    build_summary_pair(&p, &summary, 0);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header context zero middle change", "@@ -3,1 +3,1 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\nd\ne\nf\n", "a\nb\nX\nd\ne\nf\n");
    build_summary_pair(&p, &summary, 1);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header context one middle change", "@@ -2,3 +2,3 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\nd\n", "X\nb\nc\nd\n");
    build_summary_pair(&p, &summary, 1);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header context one clamps at start", "@@ -1,2 +1,2 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\nd\ne\n", "a\nb\nd\ne\n");
    build_summary_pair(&p, &summary, 1);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("header deletion output numbers", "@@ -2,3 +2,2 @@", header);
    check_size("header deletion old count", 3, summary.hunks[0].old_count);
    check_size("header deletion new count", 2, summary.hunks[0].new_count);
    ud_summary_free(&summary);
    pair_free(&p);
}

/* -- 9. hunk grouping ----------------------------------------------------- */

static void grouping_checks(void)
{
    pair p;
    ud_summary summary;
    char header[128];

    pair_build(&p, "a\nb\nc\nd\ne\nf\n", "a\nB\nc\nD\ne\nf\n");
    build_summary_pair(&p, &summary, 3);
    check_size("grouping overlap hunk count", 1, summary.hunk_count);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("grouping overlap merge", "@@ -1,6 +1,6 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    {
        ud_buffer old_bytes;
        ud_buffer new_bytes;
        ud_buffer_init(&old_bytes);
        ud_buffer_init(&new_bytes);
        char line[32];
        for (int i = 1; i < 10; i++) {
            snprintf(line, sizeof line, "l%d\n", i);
            ud_buffer_append(&old_bytes, line);
            if (i == 1) {
                ud_buffer_append(&new_bytes, "X\n");
            } else if (i == 8) {
                ud_buffer_append(&new_bytes, "Y\n");
            } else {
                ud_buffer_append(&new_bytes, line);
            }
        }
        ud_file old_file;
        ud_file new_file;
        char message[512];
        build_file((const unsigned char *)old_bytes.data, old_bytes.length, "old.txt", &old_file,
                   message, sizeof message);
        build_file((const unsigned char *)new_bytes.data, new_bytes.length, "new.txt", &new_file,
                   message, sizeof message);
        ud_script script;
        memset(&script, 0, sizeof script);
        ud_build_script(&old_file, &new_file, &script, message, sizeof message);
        memset(&summary, 0, sizeof summary);
        ud_build_summary(&old_file, &new_file, &script, 3, &summary, message, sizeof message);
        check_size("grouping merge boundary hunk count", 1, summary.hunk_count);
        header_of(&summary.hunks[0], header, sizeof header);
        check_string("grouping merge at two context lines", "@@ -1,9 +1,9 @@", header);
        ud_summary_free(&summary);
        ud_script_free(&script);
        ud_file_free(&old_file);
        ud_file_free(&new_file);
        ud_buffer_free(&old_bytes);
        ud_buffer_free(&new_bytes);
    }

    {
        ud_buffer old_bytes;
        ud_buffer new_bytes;
        ud_buffer_init(&old_bytes);
        ud_buffer_init(&new_bytes);
        char line[32];
        for (int i = 1; i < 11; i++) {
            snprintf(line, sizeof line, "l%d\n", i);
            ud_buffer_append(&old_bytes, line);
            if (i == 1) {
                ud_buffer_append(&new_bytes, "X\n");
            } else if (i == 9) {
                ud_buffer_append(&new_bytes, "Y\n");
            } else {
                ud_buffer_append(&new_bytes, line);
            }
        }
        ud_file old_file;
        ud_file new_file;
        char message[512];
        build_file((const unsigned char *)old_bytes.data, old_bytes.length, "old.txt", &old_file,
                   message, sizeof message);
        build_file((const unsigned char *)new_bytes.data, new_bytes.length, "new.txt", &new_file,
                   message, sizeof message);
        ud_script script;
        memset(&script, 0, sizeof script);
        ud_build_script(&old_file, &new_file, &script, message, sizeof message);
        memset(&summary, 0, sizeof summary);
        ud_build_summary(&old_file, &new_file, &script, 3, &summary, message, sizeof message);
        check_size("grouping split boundary hunk count", 2, summary.hunk_count);
        header_of(&summary.hunks[0], header, sizeof header);
        check_string("grouping split first header", "@@ -1,4 +1,4 @@", header);
        header_of(&summary.hunks[1], header, sizeof header);
        check_string("grouping split second header", "@@ -6,5 +6,5 @@", header);
        check_size("grouping split first range start", 0, summary.hunks[0].range_start);
        check_size("grouping split first range end", 5, summary.hunks[0].range_end);
        check_size("grouping split second range start", 6, summary.hunks[1].range_start);
        check_size("grouping split second range end", 12, summary.hunks[1].range_end);
        ud_summary_free(&summary);
        ud_script_free(&script);
        ud_file_free(&old_file);
        ud_file_free(&new_file);
        ud_buffer_free(&old_bytes);
        ud_buffer_free(&new_bytes);
    }

    pair_build(&p, "1\n2\n3\n4\n", "X\n2\n3\nY\n");
    build_summary_pair(&p, &summary, 1);
    check_size("grouping context one merge count", 1, summary.hunk_count);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("grouping context one merge boundary", "@@ -1,4 +1,4 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "1\n2\n3\n4\n5\n", "X\n2\n3\n4\nY\n");
    build_summary_pair(&p, &summary, 1);
    check_size("grouping context one split count", 2, summary.hunk_count);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("grouping context one split first", "@@ -1,2 +1,2 @@", header);
    header_of(&summary.hunks[1], header, sizeof header);
    check_string("grouping context one split second", "@@ -4,2 +4,2 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\nd\ne\n", "X\nb\nc\nd\nY\n");
    build_summary_pair(&p, &summary, 0);
    check_size("grouping context zero count", 2, summary.hunk_count);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("grouping context zero first", "@@ -1,1 +1,1 @@", header);
    header_of(&summary.hunks[1], header, sizeof header);
    check_string("grouping context zero second", "@@ -5,1 +5,1 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\nd\n", "a\nX\nY\nd\n");
    build_summary_pair(&p, &summary, 0);
    check_size("grouping adjacent context zero count", 1, summary.hunk_count);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("grouping adjacent changes merge at context zero", "@@ -2,2 +2,2 @@",
                 header);
    ud_summary_free(&summary);
    pair_free(&p);

    {
        ud_buffer old_bytes;
        ud_buffer new_bytes;
        ud_buffer_init(&old_bytes);
        ud_buffer_init(&new_bytes);
        char line[32];
        for (int i = 1; i <= 20; i++) {
            snprintf(line, sizeof line, "line %d\n", i);
            ud_buffer_append(&old_bytes, line);
            if (i == 2) {
                ud_buffer_append(&new_bytes, "changed 2\n");
            } else if (i == 16) {
                ud_buffer_append(&new_bytes, "changed 16\n");
            } else {
                ud_buffer_append(&new_bytes, line);
            }
        }
        ud_file old_file;
        ud_file new_file;
        char message[512];
        build_file((const unsigned char *)old_bytes.data, old_bytes.length, "old.txt", &old_file,
                   message, sizeof message);
        build_file((const unsigned char *)new_bytes.data, new_bytes.length, "new.txt", &new_file,
                   message, sizeof message);
        ud_script script;
        memset(&script, 0, sizeof script);
        ud_build_script(&old_file, &new_file, &script, message, sizeof message);
        memset(&summary, 0, sizeof summary);
        ud_build_summary(&old_file, &new_file, &script, 3, &summary, message, sizeof message);
        check_size("grouping distant count", 2, summary.hunk_count);
        header_of(&summary.hunks[0], header, sizeof header);
        check_string("grouping distant first header", "@@ -1,5 +1,5 @@", header);
        header_of(&summary.hunks[1], header, sizeof header);
        check_string("grouping distant second header", "@@ -13,7 +13,7 @@", header);
        check_size("grouping distant first start", 0, summary.hunks[0].range_start);
        check_size("grouping distant first end", 6, summary.hunks[0].range_end);
        check_size("grouping distant second start", 13, summary.hunks[1].range_start);
        check_size("grouping distant second end", 21, summary.hunks[1].range_end);
        ud_summary_free(&summary);
        ud_script_free(&script);
        ud_file_free(&old_file);
        ud_file_free(&new_file);
        ud_buffer_free(&old_bytes);
        ud_buffer_free(&new_bytes);
    }

    {
        ud_buffer old_bytes;
        ud_buffer new_bytes;
        ud_buffer_init(&old_bytes);
        ud_buffer_init(&new_bytes);
        char line[32];
        for (int i = 1; i <= 30; i++) {
            snprintf(line, sizeof line, "line %d\n", i);
            ud_buffer_append(&old_bytes, line);
            if (i == 1) {
                ud_buffer_append(&new_bytes, "changed 1\n");
            } else if (i == 13) {
                ud_buffer_append(&new_bytes, "changed 13\n");
            } else if (i == 25) {
                ud_buffer_append(&new_bytes, "changed 25\n");
            } else {
                ud_buffer_append(&new_bytes, line);
            }
        }
        ud_file old_file;
        ud_file new_file;
        char message[512];
        build_file((const unsigned char *)old_bytes.data, old_bytes.length, "old.txt", &old_file,
                   message, sizeof message);
        build_file((const unsigned char *)new_bytes.data, new_bytes.length, "new.txt", &new_file,
                   message, sizeof message);
        ud_script script;
        memset(&script, 0, sizeof script);
        ud_build_script(&old_file, &new_file, &script, message, sizeof message);
        memset(&summary, 0, sizeof summary);
        ud_build_summary(&old_file, &new_file, &script, 2, &summary, message, sizeof message);
        check_size("grouping three hunks count", 3, summary.hunk_count);
        check_size("grouping three total added", 3, summary.added);
        check_size("grouping three total removed", 3, summary.removed);
        check_size("grouping three hunk added sum", 3,
                   summary.hunks[0].added + summary.hunks[1].added + summary.hunks[2].added);
        check_size("grouping three hunk removed sum", 3,
                   summary.hunks[0].removed + summary.hunks[1].removed
                       + summary.hunks[2].removed);
        ud_summary_free(&summary);
        ud_script_free(&script);
        ud_file_free(&old_file);
        ud_file_free(&new_file);
        ud_buffer_free(&old_bytes);
        ud_buffer_free(&new_bytes);
    }

    pair_build(&p, "a\nb\nc\nd\ne\n", "a\nb\nX\nd\ne\n");
    build_summary_pair(&p, &summary, 1000000);
    header_of(&summary.hunks[0], header, sizeof header);
    check_string("grouping maximum context covers whole file", "@@ -1,5 +1,5 @@", header);
    ud_summary_free(&summary);
    pair_free(&p);
}

/* -- 10. renderers -------------------------------------------------------- */

static void quote_check(const char *name, const char *text, const char *expected)
{
    ud_buffer buffer;
    ud_buffer_init(&buffer);
    bool ok = ud_json_quote(&buffer, text);
    check(name, ok && strcmp(buffer.data, expected) == 0);
    ud_buffer_free(&buffer);
}

static void render_checks(void)
{
    quote_check("json quote plain ascii", "hello", "\"hello\"");
    quote_check("json quote quotes and backslash", "a\"b\\c", "\"a\\\"b\\\\c\"");
    quote_check("json quote control escapes", "\n\r\t\b\f\x01", "\"\\n\\r\\t\\b\\f\\u0001\"");
    quote_check("json quote korean stays readable", "안녕🌟", "\"안녕🌟\"");
    quote_check("json quote empty string", "", "\"\"");

    pair p;
    ud_summary summary;
    char *out = NULL;

    pair_build(&p, "a\nb\n", "a\nb\n");
    build_summary_pair(&p, &summary, 3);
    check("render diff identical succeeds", ud_render_diff(&summary, &p.script, &out));
    check_string("render diff identical is empty", "", out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "", "");
    build_summary_pair(&p, &summary, 3);
    check("render diff both empty succeeds", ud_render_diff(&summary, &p.script, &out));
    check_string("render diff both empty is empty", "", out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\n", "a\nX\nc\n");
    build_summary_pair(&p, &summary, 3);
    check("render diff replacement succeeds", ud_render_diff(&summary, &p.script, &out));
    check_string("render diff single replacement",
                 "--- old.txt\n+++ new.txt\n@@ -1,3 +1,3 @@\n a\n-b\n+X\n c\n", out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "", "a\nb\n");
    build_summary_pair(&p, &summary, 3);
    check("render diff insert empty succeeds", ud_render_diff(&summary, &p.script, &out));
    check_string("render diff insert into empty file",
                 "--- old.txt\n+++ new.txt\n@@ -0,0 +1,2 @@\n+a\n+b\n", out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build_named(&p, "a\n", "b\n", "samples/이전.txt", "<stdin>");
    build_summary_pair(&p, &summary, 3);
    check("render diff custom names succeeds", ud_render_diff(&summary, &p.script, &out));
    check("render diff custom names header",
          strncmp(out, "--- samples/이전.txt\n+++ <stdin>\n", strlen("--- samples/이전.txt\n+++ <stdin>\n")) == 0);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb", "a\nc");
    build_summary_pair(&p, &summary, 3);
    check("render diff no newline both succeeds", ud_render_diff(&summary, &p.script, &out));
    check_string("render diff no newline marker on both lines",
                 "--- old.txt\n+++ new.txt\n@@ -1,2 +1,2 @@\n a\n-b\n"
                 "\\ No newline at end of file\n+c\n\\ No newline at end of file\n",
                 out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\n", "a\nb");
    build_summary_pair(&p, &summary, 3);
    check("render diff added no newline succeeds", ud_render_diff(&summary, &p.script, &out));
    check_string("render diff no newline marker on added line only",
                 "--- old.txt\n+++ new.txt\n@@ -1,1 +1,2 @@\n a\n+b\n"
                 "\\ No newline at end of file\n",
                 out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb", "a\nb\n");
    build_summary_pair(&p, &summary, 3);
    check("render diff newline added succeeds", ud_render_diff(&summary, &p.script, &out));
    check_string("render diff newline added to last line",
                 "--- old.txt\n+++ new.txt\n@@ -1,2 +1,2 @@\n a\n-b\n"
                 "\\ No newline at end of file\n+b\n",
                 out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "x\na", "y\na");
    build_summary_pair(&p, &summary, 3);
    check("render diff context no newline succeeds", ud_render_diff(&summary, &p.script, &out));
    check_string("render diff no newline marker on equal context line",
                 "--- old.txt\n+++ new.txt\n@@ -1,2 +1,2 @@\n-x\n+y\n a\n"
                 "\\ No newline at end of file\n",
                 out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "l1\nl2\nl3\nl4\nl5\nl6\nl7\nl8\nl9\nl10\nl11\nl12\n",
               "X\nl2\nl3\nl4\nl5\nl6\nl7\nl8\nl9\nl10\nl11\nY\n");
    build_summary_pair(&p, &summary, 1);
    check("render diff two hunks succeeds", ud_render_diff(&summary, &p.script, &out));
    check("render diff two hunks first", strstr(out, "@@ -1,2 +1,2 @@\n-l1\n+X\n l2\n") != NULL);
    check("render diff two hunks second", strstr(out, "@@ -11,2 +11,2 @@\n l11\n-l12\n+Y\n") != NULL);
    check_size("render diff two hunks header count", 8, count_byte(out, '@'));
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "안녕\n", "반가워\n");
    build_summary_pair(&p, &summary, 3);
    check("render diff korean succeeds", ud_render_diff(&summary, &p.script, &out));
    check("render diff keeps korean content", strstr(out, "+반가워\n") != NULL);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\r\nb\r\n", "a\r\nc\r\n");
    build_summary_pair(&p, &summary, 3);
    check("render diff lf only succeeds", ud_render_diff(&summary, &p.script, &out));
    check("render diff always uses lf", strchr(out, '\r') == NULL);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\n", "a\nX\nc\n");
    build_summary_pair(&p, &summary, 3);
    check("render stats layout succeeds", ud_render_stats(&summary, &out));
    check_string("render stats layout",
                 "old           old.txt\n"
                 "new           new.txt\n"
                 "identical     no\n"
                 "context       3\n"
                 "oldLines      3\n"
                 "newLines      3\n"
                 "added         1\n"
                 "removed       1\n"
                 "unchanged     2\n"
                 "hunks         1\n"
                 "  hunk 1  @@ -1,3 +1,3 @@  added 1 removed 1\n",
                 out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\n", "a\nb\n");
    build_summary_pair(&p, &summary, 3);
    check("render stats identical succeeds", ud_render_stats(&summary, &out));
    check_string("render stats identical files",
                 "old           old.txt\n"
                 "new           new.txt\n"
                 "identical     yes\n"
                 "context       3\n"
                 "oldLines      2\n"
                 "newLines      2\n"
                 "added         0\n"
                 "removed       0\n"
                 "unchanged     2\n"
                 "hunks         0\n",
                 out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "l1\nl2\nl3\nl4\nl5\nl6\nl7\nl8\nl9\nl10\nl11\nl12\nl13\n",
               "X\nl2\nl3\nl4\nl5\nl6\nl7\nl8\nl9\nl10\nl11\nl12\nY\n");
    build_summary_pair(&p, &summary, 1);
    check("render stats multiple hunks succeeds", ud_render_stats(&summary, &out));
    check("render stats hunk 1 line",
          strstr(out, "  hunk 1  @@ -1,2 +1,2 @@  added 1 removed 1\n") != NULL);
    check("render stats hunk 2 line",
          strstr(out, "  hunk 2  @@ -12,2 +12,2 @@  added 1 removed 1\n") != NULL);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\nb\nc\nd\ne\n", "a\nX\nc\nd\nY\n");
    build_summary_pair(&p, &summary, 0);
    check("render stats context zero succeeds", ud_render_stats(&summary, &out));
    check("render stats context zero shown", strstr(out, "context       0\n") != NULL);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    build_summary_pair(&p, &summary, 2);
    check("render stats context two succeeds", ud_render_stats(&summary, &out));
    check("render stats context two shown", strstr(out, "context       2\n") != NULL);
    check("render stats totals context independent",
          strstr(out, "added         2\nremoved       2\nunchanged     3\n") != NULL);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\n", "b\n");
    build_summary_pair(&p, &summary, 3);
    check("render json exact succeeds", ud_render_json(&summary, &out));
    check_string("render json exact layout",
                 "{\n"
                 "  \"old\": \"old.txt\",\n"
                 "  \"new\": \"new.txt\",\n"
                 "  \"identical\": false,\n"
                 "  \"context\": 3,\n"
                 "  \"oldLines\": 1,\n"
                 "  \"newLines\": 1,\n"
                 "  \"added\": 1,\n"
                 "  \"removed\": 1,\n"
                 "  \"unchanged\": 0,\n"
                 "  \"hunkCount\": 1,\n"
                 "  \"hunks\": [\n"
                 "    {\n"
                 "      \"oldStart\": 1,\n"
                 "      \"oldCount\": 1,\n"
                 "      \"newStart\": 1,\n"
                 "      \"newCount\": 1,\n"
                 "      \"added\": 1,\n"
                 "      \"removed\": 1\n"
                 "    }\n"
                 "  ]\n"
                 "}\n",
                 out);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "a\n", "a\n");
    build_summary_pair(&p, &summary, 3);
    check("render json identical succeeds", ud_render_json(&summary, &out));
    check("render json identical flag", strstr(out, "  \"identical\": true,\n") != NULL);
    check("render json identical hunk count", strstr(out, "  \"hunkCount\": 0,\n") != NULL);
    check("render json identical empty hunks", strstr(out, "  \"hunks\": []\n") != NULL);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build_named(&p, "a\n", "b\n", "옛 \"이름\".txt", "새\\파일.txt");
    build_summary_pair(&p, &summary, 3);
    check("render json escapes succeeds", ud_render_json(&summary, &out));
    check("render json escapes old name",
          strstr(out, "\"old\": \"옛 \\\"이름\\\".txt\",") != NULL);
    check("render json escapes backslash",
          strstr(out, "\"new\": \"새\\\\파일.txt\",") != NULL);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);

    pair_build(&p, "l1\nl2\nl3\nl4\nl5\nl6\nl7\nl8\nl9\nl10\nl11\nl12\nl13\n",
               "X\nl2\nl3\nl4\nl5\nl6\nl7\nl8\nl9\nl10\nl11\nl12\nY\n");
    build_summary_pair(&p, &summary, 1);
    check("render json multiple hunks succeeds", ud_render_json(&summary, &out));
    check("render json multiple hunks count", strstr(out, "  \"hunkCount\": 2,\n") != NULL);
    check("render json multiple hunks first", strstr(out, "      \"oldStart\": 1,\n") != NULL);
    check("render json multiple hunks second", strstr(out, "      \"oldStart\": 12,\n") != NULL);
    free(out);
    out = NULL;
    ud_summary_free(&summary);
    pair_free(&p);
}

int main(void)
{
    buffer_checks();
    decode_checks();
    split_checks();
    read_checks();
    lcs_length_checks();
    script_checks();
    summary_checks();
    header_checks();
    grouping_checks();
    render_checks();

    if (checks_failed == 0) {
        printf("%d checks passed.\n", checks_run);
        return 0;
    }
    printf("%d passed, %d failed.\n", checks_run - checks_failed, checks_failed);
    return 1;
}
