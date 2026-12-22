/*
 * Day 10 — tests for key order, both tree variants, strict UTF-8 decoding,
 * line splitting, parsing, the engine and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "bstops.h"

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

static void check_size(const char *name, size_t expected, size_t actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%zu>\n  but was  <%zu>\n", name, expected,
                actual);
    }
}

static void check_int(const char *name, int expected, int actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%d>\n  but was  <%d>\n", name, expected,
                actual);
    }
}

static void check_string(const char *name, const char *expected, const char *actual)
{
    checks_run++;
    if (expected == NULL || actual == NULL || strcmp(expected, actual) != 0) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%s>\n  but was  <%s>\n", name,
                expected == NULL ? "(null)" : expected, actual == NULL ? "(null)" : actual);
    }
}

static void check_bytes(const char *name, const char *expected, size_t expected_len,
                        const char *actual, size_t actual_len)
{
    checks_run++;
    bool ok = expected_len == actual_len
              && (expected_len == 0 || memcmp(expected, actual, expected_len) == 0);
    if (!ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%.*s> (%zu bytes)\n  but was  <%.*s> (%zu "
                        "bytes)\n",
                name, (int)expected_len, expected ? expected : "", expected_len,
                (int)actual_len, actual ? actual : "", actual_len);
    }
}

static void check_contains(const char *name, const char *haystack, const char *needle)
{
    checks_run++;
    if (haystack == NULL || strstr(haystack, needle) == NULL) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected to find <%s> in <%s>\n", name, needle,
                haystack == NULL ? "(null)" : haystack);
    }
}

static void check_slice(const char *name, const char *expected, bo_slice actual)
{
    checks_run++;
    size_t expected_len = strlen(expected);
    bool ok = expected_len == actual.len
              && (expected_len == 0 || memcmp(expected, actual.ptr, expected_len) == 0);
    if (!ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%.*s> (%zu bytes)\n  but was  <%.*s> (%zu "
                        "bytes)\n",
                name, (int)expected_len, expected, expected_len, (int)actual.len,
                actual.ptr ? actual.ptr : "", actual.len);
    }
}

/* -- helpers -------------------------------------------------------------- */

static bo_slice slice_of(const char *text)
{
    bo_slice slice;
    slice.ptr = text;
    slice.len = strlen(text);
    return slice;
}

static bo_slice slice_n(const char *text, size_t length)
{
    bo_slice slice;
    slice.ptr = text;
    slice.len = length;
    return slice;
}

static bool insert_text(bo_tree *tree, const char *key, const char *value)
{
    bool overwritten = false;
    char message[256];
    return bo_tree_insert(tree, slice_of(key), slice_of(value), &overwritten, message,
                          sizeof message);
}

static bool run_script(const char *script, const char *variant, bo_source *source,
                       bo_result *result, char *message, size_t message_len)
{
    bo_program program;
    if (!bo_source_from_bytes((const unsigned char *)script, strlen(script), "test.bst",
                              source, message, message_len)) {
        return false;
    }
    if (!bo_parse_source(source, &program, message, message_len)) {
        bo_source_free(source);
        return false;
    }
    bool ok = bo_execute(source, &program, variant, result, message, message_len);
    bo_program_free(&program);
    if (!ok) {
        bo_source_free(source);
    }
    /* On success the source stays alive: result keys point into its text. */
    return ok;
}

/* Keys collected from a key list joined with ", " for easy comparison. */
static void join_keys(const bo_key_list *list, char *out, size_t out_len)
{
    size_t used = 0;
    if (out_len == 0) {
        return;
    }
    for (size_t index = 0; index < list->count; index++) {
        if (index > 0 && used + 2 < out_len) {
            out[used++] = ',';
            out[used++] = ' ';
        }
        for (size_t i = 0; i < list->items[index].len && used + 1 < out_len; i++) {
            out[used++] = list->items[index].ptr[i];
        }
    }
    out[used] = '\0';
}

static void collect_tree_keys(bo_tree *tree, bo_key_list *list)
{
    bo_key_list_init(list);
    bo_tree_traverse(tree, BO_TRAVERSAL_INORDER, list);
}

/* -- AVL invariants ------------------------------------------------------- */

static int avl_check_node(const bo_node *node, const bo_slice *low, const bo_slice *high,
                          bool *ok)
{
    if (node == NULL) {
        return 0;
    }
    if (low != NULL && bo_compare_keys(low, &node->key) >= 0) {
        *ok = false;
    }
    if (high != NULL && bo_compare_keys(&node->key, high) >= 0) {
        *ok = false;
    }
    int left_height = avl_check_node(node->left, low, &node->key, ok);
    int right_height = avl_check_node(node->right, &node->key, high, ok);
    int max_height = left_height > right_height ? left_height : right_height;
    if (node->height != 1 + max_height) {
        *ok = false;
    }
    if (left_height - right_height > 1 || right_height - left_height > 1) {
        *ok = false;
    }
    return node->height;
}

static void check_avl_invariants(const char *name, bo_tree *tree)
{
    bool ok = true;
    avl_check_node(tree->root, NULL, NULL, &ok);
    bo_key_list keys;
    collect_tree_keys(tree, &keys);
    if (keys.count != tree->size) {
        ok = false;
    }
    for (size_t index = 1; index < keys.count; index++) {
        if (bo_compare_keys(&keys.items[index - 1], &keys.items[index]) >= 0) {
            ok = false;
        }
    }
    bo_key_list_free(&keys);
    check(name, ok);
}

/* -- key order ------------------------------------------------------------ */

static void key_order_checks(void)
{
    bo_slice a = slice_of("a");
    bo_slice b = slice_of("b");
    bo_slice ab = slice_of("ab");
    bo_slice abc = slice_of("abc");
    bo_slice empty = slice_of("");
    bo_slice korean = slice_of("안녕");
    bo_slice emoji = slice_of("👋");
    bo_slice ue000 = slice_of("\xEE\x80\x80"); /* U+E000 */
    bo_slice mixed_a = slice_of("A");
    bo_slice ga = slice_of("가");

    check_int("compare ascii less", -1, bo_compare_keys(&a, &b));
    check_int("compare ascii equal", 0, bo_compare_keys(&a, &a));
    check_int("compare ascii greater", 1, bo_compare_keys(&b, &a));
    check_int("compare prefix first", -1, bo_compare_keys(&ab, &abc));
    check_int("compare longer prefix later", 1, bo_compare_keys(&abc, &ab));
    check_int("compare empty first", -1, bo_compare_keys(&empty, &a));
    check_int("compare empty equal", 0, bo_compare_keys(&empty, &empty));
    /* U+E000 (EE 80 80) < U+1F44B (F0 9F 91 8B) in code points. */
    check_int("compare bmp before emoji", -1, bo_compare_keys(&ue000, &emoji));
    check_int("compare emoji after bmp", 1, bo_compare_keys(&emoji, &ue000));
    check_int("compare korean before emoji", -1, bo_compare_keys(&korean, &emoji));
    check_int("compare latin before korean", -1, bo_compare_keys(&mixed_a, &ga));

    /* Embedded NUL is compared as a byte, not a terminator. */
    bo_slice nul_a = slice_n("a\0b", 3);
    bo_slice nul_c = slice_n("a\0c", 3);
    check_int("compare bytes after nul", -1, bo_compare_keys(&nul_a, &nul_c));
}

/* -- UTF-8 and line splitting --------------------------------------------- */

static void source_checks(void)
{
    bo_source source;
    char message[256];

    check("source plain ascii",
          bo_source_from_bytes((const unsigned char *)"insert a 1\n", 11, "x", &source,
                               message, sizeof message));
    check_size("source line count", 1, source.line_count);
    bo_source_free(&source);

    const char *korean_text = "insert 안녕 세상\ninsert 👋 반가워\n";
    check("source korean emoji",
          bo_source_from_bytes((const unsigned char *)korean_text, strlen(korean_text), "x",
                               &source, message, sizeof message));
    check_size("source korean line count", 2, source.line_count);
    bo_source_free(&source);

    check("source drops one BOM",
          bo_source_from_bytes((const unsigned char *)"\xEF\xBB\xBF" "dump\n", 8, "x", &source,
                               message, sizeof message));
    check_slice("source BOM text", "dump", source.lines[0]);
    bo_source_free(&source);

    check("source keeps second BOM",
          bo_source_from_bytes((const unsigned char *)"\xEF\xBB\xBF" "\xEF\xBB\xBF" "dump\n", 11,
                               "x", &source, message, sizeof message));
    check_slice("source double BOM", "\xEF\xBB\xBF" "dump", source.lines[0]);
    bo_source_free(&source);

    check("source BOM only",
          bo_source_from_bytes((const unsigned char *)"\xEF\xBB\xBF", 3, "x", &source,
                               message, sizeof message));
    check_size("source BOM only no lines", 0, source.line_count);
    bo_source_free(&source);

    const unsigned char bad_ff[] = {0xFF, '\n'};
    check("source rejects ff",
          !bo_source_from_bytes(bad_ff, sizeof bad_ff, "script.bst", &source, message,
                                sizeof message));
    check_string("source ff message", "'script.bst' is not valid UTF-8 (byte offset 0).",
                 message);

    const char *prefix = "insert 안녕 세상\n";
    size_t prefix_len = strlen(prefix);
    unsigned char bad_after[64];
    memcpy(bad_after, prefix, prefix_len);
    bad_after[prefix_len] = 0x80;
    bad_after[prefix_len + 1] = '\n';
    check("source rejects byte after korean",
          !bo_source_from_bytes(bad_after, prefix_len + 2, "<stdin>", &source, message,
                                sizeof message));
    check("source offset after korean", strstr(message, "(byte offset 21).") != NULL);

    const unsigned char truncated[] = {'a', 0xEA, 0xB0};
    check("source rejects truncated",
          !bo_source_from_bytes(truncated, sizeof truncated, "x", &source, message,
                                sizeof message));
    check_contains("source truncated offset", message, "byte offset 1");

    const unsigned char overlong[] = {0xC0, 0xAF, '\n'};
    const unsigned char surrogate[] = {0xED, 0xA0, 0x80};
    const unsigned char above_max[] = {0xF4, 0x90, 0x80, 0x80};
    const unsigned char bad_two_byte[] = {0xC3, 0x28};
    check("source rejects overlong",
          !bo_source_from_bytes(overlong, sizeof overlong, "x", &source, message,
                                sizeof message));
    check("source rejects surrogate",
          !bo_source_from_bytes(surrogate, sizeof surrogate, "x", &source, message,
                                sizeof message));
    check("source rejects above max",
          !bo_source_from_bytes(above_max, sizeof above_max, "x", &source, message,
                                sizeof message));
    check("source rejects bad two-byte",
          !bo_source_from_bytes(bad_two_byte, sizeof bad_two_byte, "x", &source, message,
                                sizeof message));

    const unsigned char with_nul[] = {'i', 'n', 's', 'e', 'r', 't', ' ', 'a', 0, 'b', ' ',
                                      'v', '\n'};
    check("source keeps nul",
          bo_source_from_bytes(with_nul, sizeof with_nul, "x", &source, message,
                               sizeof message));
    check_size("source nul line bytes", 12, source.lines[0].len);
    bo_source_free(&source);

    struct {
        const char *text;
        size_t count;
    } splits[] = {
        {"a\nb\n", 2}, {"a\r\nb\r\n", 2}, {"a\rb\r", 2}, {"a\r\nb\rc\nd", 4},
        {"a\nb", 2},   {"", 0},          {"\n\r\n\r", 3},
    };
    for (size_t index = 0; index < sizeof splits / sizeof splits[0]; index++) {
        char label[64];
        snprintf(label, sizeof label, "split case %zu count", index);
        check(label, bo_source_from_bytes((const unsigned char *)splits[index].text,
                                          strlen(splits[index].text), "x", &source, message,
                                          sizeof message));
        check_size(label, splits[index].count, source.line_count);
        bo_source_free(&source);
    }
    check("split trailing newline no extra line",
          bo_source_from_bytes((const unsigned char *)"a\nb\n", 4, "x", &source, message,
                               sizeof message));
    check_slice("split first line", "a", source.lines[0]);
    check_slice("split second line", "b", source.lines[1]);
    bo_source_free(&source);

    check("split crlf lines",
          bo_source_from_bytes((const unsigned char *)"a\r\nb\r\n", 6, "x", &source,
                               message, sizeof message));
    check_slice("crlf first", "a", source.lines[0]);
    check_slice("crlf second", "b", source.lines[1]);
    bo_source_free(&source);
}

/* -- parsing -------------------------------------------------------------- */

static bool parse_one(const char *line, bo_op *op, bool *has_op, char *message,
                      size_t message_len)
{
    bo_source source;
    char buffer[256];
    bo_source_from_bytes((const unsigned char *)line, strlen(line), "test.bst", &source,
                         buffer, sizeof buffer);
    /* Build a one-line source directly to test parse_line through the public
     * parser; a newline is appended so the line is complete. */
    bo_source_free(&source);
    char *with_newline = malloc(strlen(line) + 2);
    memcpy(with_newline, line, strlen(line));
    with_newline[strlen(line)] = '\n';
    with_newline[strlen(line) + 1] = '\0';
    bo_program program;
    bool ok = bo_source_from_bytes((const unsigned char *)with_newline, strlen(with_newline),
                                   "test.bst", &source, buffer, sizeof buffer)
              && bo_parse_source(&source, &program, message, message_len);
    free(with_newline);
    if (ok) {
        *has_op = program.count == 1;
        if (*has_op) {
            *op = program.ops[0];
        }
        bo_program_free(&program);
    }
    bo_source_free(&source);
    return ok;
}

static bool parse_line_only(const char *line, bo_op *op, bool *has_op, char *message,
                            size_t message_len)
{
    char *text = malloc(strlen(line) + 2);
    memcpy(text, line, strlen(line));
    text[strlen(line)] = '\n';
    text[strlen(line) + 1] = '\0';
    bo_source source;
    char inner[256];
    bool ok = bo_source_from_bytes((const unsigned char *)text, strlen(text), "test.bst",
                                   &source, inner, sizeof inner);
    free(text);
    if (!ok) {
        snprintf(message, message_len, "%s", inner);
        return false;
    }
    bo_program program;
    ok = bo_parse_source(&source, &program, message, message_len);
    if (ok) {
        *has_op = program.count == 1;
        if (*has_op) {
            *op = program.ops[0];
        }
        bo_program_free(&program);
        /* The source text stays allocated so op's slices remain readable. */
        return true;
    }
    bo_source_free(&source);
    return false;
}

static void parse_checks(void)
{
    bo_op op;
    bool has_op = false;
    char message[512];

    check("parse & skip blank", parse_line_only("   \t  ", &op, &has_op, message,
                                                  sizeof message));
    check("parse blank no op", !has_op);
    check("parse comment", parse_line_only("# comment", &op, &has_op, message,
                                           sizeof message));
    check("parse comment no op", !has_op);
    check("parse indented comment", parse_line_only("   # indented", &op, &has_op, message,
                                                    sizeof message));
    check("parse indented comment no op", !has_op);

    check("parse insert tabs", parse_line_only("\t insert\tkey\tvalue ", &op, &has_op, message,
                                               sizeof message));
    check("parse insert has op", has_op);
    check_int("parse insert kind", BO_INSERT, op.kind);
    check_size("parse insert line", 1, op.line);
    check_size("parse insert column", 3, op.column);
    check_slice("parse insert key", "key", op.key);
    check_slice("parse insert value", "value", op.value);

    const struct {
        const char *text;
        bo_op_kind kind;
    } zero_arg[] = {
        {"min", BO_MIN},       {"max", BO_MAX},     {"height", BO_HEIGHT},
        {"size", BO_SIZE},     {"empty", BO_EMPTY}, {"clear", BO_CLEAR},
        {"dump", BO_DUMP},
    };
    for (size_t index = 0; index < sizeof zero_arg / sizeof zero_arg[0]; index++) {
        char label[64];
        snprintf(label, sizeof label, "parse zero-arg %s", zero_arg[index].text);
        check(label, parse_line_only(zero_arg[index].text, &op, &has_op, message,
                                     sizeof message));
        check_int(label, zero_arg[index].kind, op.kind);
        check_size(label, 0, op.key.len);
    }

    const struct {
        const char *text;
        bo_op_kind kind;
    } one_arg[] = {
        {"search k1", BO_SEARCH},           {"contains k1", BO_CONTAINS},
        {"delete k1", BO_DELETE},           {"predecessor k1", BO_PREDECESSOR},
        {"successor k1", BO_SUCCESSOR},
    };
    for (size_t index = 0; index < sizeof one_arg / sizeof one_arg[0]; index++) {
        char label[64];
        snprintf(label, sizeof label, "parse one-arg %s", one_arg[index].text);
        check(label, parse_line_only(one_arg[index].text, &op, &has_op, message,
                                     sizeof message));
        check_int(label, one_arg[index].kind, op.kind);
        check_slice(label, "k1", op.key);
        check_size(label, 0, op.value.len);
    }

    const char *orders[] = {"inorder", "preorder", "postorder", "level"};
    for (size_t index = 0; index < 4; index++) {
        char line[64];
        snprintf(line, sizeof line, "traversal %s", orders[index]);
        check("parse traversal order", parse_line_only(line, &op, &has_op, message,
                                                        sizeof message));
        check_int("parse traversal kind", BO_TRAVERSAL, op.kind);
        check_slice("parse traversal order value", orders[index], op.key);
    }

    check("parse invalid traversal order rejected",
          !parse_line_only("  traversal sideways", &op, &has_op, message, sizeof message));
    check_string("parse invalid traversal message",
                 "test.bst: line 1, column 13: invalid traversal order 'sideways': expected "
                 "inorder, preorder, postorder or level.",
                 message);

    check("parse traversal extra beats order check",
          !parse_line_only("traversal sideways extra", &op, &has_op, message, sizeof message));
    check_string("parse traversal extra message",
                 "test.bst: line 1, column 20: unexpected argument 'extra'.", message);

    check("parse between", parse_line_only("between a z", &op, &has_op, message,
                                           sizeof message));
    check_int("parse between kind", BO_BETWEEN, op.kind);
    check_slice("parse between low", "a", op.key);
    check_slice("parse between high", "z", op.value);

    check("parse hash inside token", parse_line_only("insert #tag a#b", &op, &has_op,
                                                      message, sizeof message));
    check_slice("parse hash key", "#tag", op.key);
    check_slice("parse hash value", "a#b", op.value);

    check("parse unknown command rejected",
          !parse_line_only("  bogus a", &op, &has_op, message, sizeof message));
    check_string("parse unknown command message",
                 "test.bst: line 1, column 3: unknown command 'bogus'.", message);

    check("parse korean unknown rejected",
          !parse_line_only("   한글명령 a", &op, &has_op, message, sizeof message));
    check_string("parse korean unknown message",
                 "test.bst: line 1, column 4: unknown command '한글명령'.", message);

    check("parse insert missing rejected",
          !parse_line_only("  insert", &op, &has_op, message, sizeof message));
    check_string("parse insert missing message",
                 "test.bst: line 1, column 9: insert requires two arguments.", message);

    check("parse between one arg rejected",
          !parse_line_only("between a", &op, &has_op, message, sizeof message));
    check_string("parse between one arg message",
                 "test.bst: line 1, column 8: between requires two arguments.", message);

    check("parse search missing rejected",
          !parse_line_only("search   ", &op, &has_op, message, sizeof message));
    check_string("parse search missing message",
                 "test.bst: line 1, column 7: search requires an argument.", message);

    check("parse traversal missing rejected",
          !parse_line_only("traversal", &op, &has_op, message, sizeof message));
    check_string("parse traversal missing message",
                 "test.bst: line 1, column 10: traversal requires an argument.", message);

    check("parse insert extra rejected",
          !parse_line_only("insert a b c", &op, &has_op, message, sizeof message));
    check_string("parse insert extra message",
                 "test.bst: line 1, column 12: unexpected argument 'c'.", message);

    check("parse korean extra rejected",
          !parse_line_only("insert 가나 다라 마바", &op, &has_op, message, sizeof message));
    check_string("parse korean extra message",
                 "test.bst: line 1, column 14: unexpected argument '마바'.", message);

    check("parse zero-arg extra rejected",
          !parse_line_only("size  x", &op, &has_op, message, sizeof message));
    check_string("parse zero-arg extra message",
                 "test.bst: line 1, column 7: unexpected argument 'x'.", message);

    /* Whole-script parsing: blanks and comments skipped, order kept. */
    bo_source source;
    bo_program program;
    const char *script = "# hi\ninsert b 2\n\n  \ninsert a 1\nsize\n";
    check("parse script loads",
          bo_source_from_bytes((const unsigned char *)script, strlen(script), "test.bst",
                               &source, message, sizeof message));
    check("parse script parses", bo_parse_source(&source, &program, message, sizeof message));
    check_size("parse script op count", 3, program.count);
    check_size("parse script first line", 2, program.ops[0].line);
    check_size("parse script second line", 5, program.ops[1].line);
    check_size("parse script third line", 6, program.ops[2].line);
    bo_program_free(&program);
    bo_source_free(&source);

    const char *bad_script = "size\nbogus\nalso bogus\n";
    check("parse script loads bad",
          bo_source_from_bytes((const unsigned char *)bad_script, strlen(bad_script),
                               "test.bst", &source, message, sizeof message));
    check("parse script rejects bad", !bo_parse_source(&source, &program, message,
                                                       sizeof message));
    check_string("parse script first error message",
                 "test.bst: line 2, column 1: unknown command 'bogus'.", message);
    bo_source_free(&source);

    const char *comment_lines = "# 1\n\nsize\n  badcmd\n";
    check("parse script loads comment lines",
          bo_source_from_bytes((const unsigned char *)comment_lines, strlen(comment_lines),
                               "test.bst", &source, message, sizeof message));
    check("parse script comment lines reject",
          !bo_parse_source(&source, &program, message, sizeof message));
    check_string("parse script comment line number",
                 "test.bst: line 4, column 3: unknown command 'badcmd'.", message);
    bo_source_free(&source);

    check("parse empty script",
          bo_source_from_bytes((const unsigned char *)"", 0, "test.bst", &source, message,
                               sizeof message));
    check("parse empty script ok", bo_parse_source(&source, &program, message, sizeof message));
    check_size("parse empty script count", 0, program.count);
    bo_program_free(&program);
    bo_source_free(&source);

    /* parse_one exists only to keep the helper symmetric for future use. */
    check("parse_one blank", parse_one("size", &op, &has_op, message, sizeof message));
}

/* -- shared tree behaviour ------------------------------------------------ */

static void shared_tree_checks(bo_variant variant, const char *label)
{
    char name[128];
    char message[256];

    bo_tree tree;
    bo_tree_init(&tree, variant);

#define NAME(text) (snprintf(name, sizeof name, "%s %s", label, text), name)

    check(NAME("new tree empty"), tree.root == NULL && tree.size == 0);
    check_int(NAME("new tree height"), 0, bo_tree_height(&tree));
    size_t leaves = 99;
    check(NAME("new tree leaves ok"), bo_tree_leaves(&tree, &leaves));
    check_size(NAME("new tree leaves"), 0, leaves);
    bo_key_list keys;
    collect_tree_keys(&tree, &keys);
    check_size(NAME("new tree keys empty"), 0, keys.count);
    bo_key_list_free(&keys);

    bool overwritten = true;
    check(NAME("insert new returns ok"),
          bo_tree_insert(&tree, slice_of("b"), slice_of("1"), &overwritten, message,
                         sizeof message));
    check(NAME("insert new not overwrite"), !overwritten);
    check_size(NAME("after first insert size"), 1, tree.size);

    overwritten = false;
    check(NAME("insert existing ok"),
          bo_tree_insert(&tree, slice_of("b"), slice_of("2"), &overwritten, message,
                         sizeof message));
    check(NAME("insert existing overwrites"), overwritten);
    check_size(NAME("overwrite keeps size"), 1, tree.size);
    check_slice(NAME("overwrite value"), "2", bo_tree_find(&tree, slice_of("b"))->value);
    bo_tree_free(&tree);

    bo_tree_init(&tree, variant);
    insert_text(&tree, "b", "2");
    insert_text(&tree, "a", "1");
    insert_text(&tree, "c", "3");
    check_slice(NAME("search a"), "1", bo_tree_find(&tree, slice_of("a"))->value);
    check_slice(NAME("search c"), "3", bo_tree_find(&tree, slice_of("c"))->value);
    check(NAME("find missing"), bo_tree_find(&tree, slice_of("z")) == NULL);
    check(NAME("contains a"), bo_tree_contains(&tree, slice_of("a")));
    check(NAME("not contains z"), !bo_tree_contains(&tree, slice_of("z")));

    collect_tree_keys(&tree, &keys);
    char joined[128];
    join_keys(&keys, joined, sizeof joined);
    check_string(NAME("inorder sorted"), "a, b, c", joined);
    bo_key_list_free(&keys);

    bo_key_list pre;
    bo_key_list_init(&pre);
    bo_tree_traverse(&tree, BO_TRAVERSAL_PREORDER, &pre);
    join_keys(&pre, joined, sizeof joined);
    check_string(NAME("preorder"), "b, a, c", joined);
    bo_key_list_free(&pre);

    bo_key_list post;
    bo_key_list_init(&post);
    bo_tree_traverse(&tree, BO_TRAVERSAL_POSTORDER, &post);
    join_keys(&post, joined, sizeof joined);
    check_string(NAME("postorder"), "a, c, b", joined);
    bo_key_list_free(&post);

    insert_text(&tree, "d", "4");
    bo_key_list level;
    bo_key_list_init(&level);
    bo_tree_traverse(&tree, BO_TRAVERSAL_LEVEL, &level);
    join_keys(&level, joined, sizeof joined);
    check_string(NAME("level order"), "b, a, c, d", joined);
    bo_key_list_free(&level);

    bo_key_list empty_list;
    bo_key_list_init(&empty_list);
    bo_tree_traverse(&tree, BO_TRAVERSAL_INORDER, &empty_list);
    check_size(NAME("traversal non-empty"), 4, empty_list.count);
    bo_key_list_free(&empty_list);

    bo_slice out_key = {NULL, 0};
    check(NAME("min ok"), bo_tree_min(&tree, &out_key, message, sizeof message));
    check_slice(NAME("min key"), "a", out_key);
    check(NAME("max ok"), bo_tree_max(&tree, &out_key, message, sizeof message));
    check_slice(NAME("max key"), "d", out_key);

    check(NAME("predecessor of d"), bo_tree_predecessor(&tree, slice_of("d"), &out_key,
                                                         message, sizeof message));
    check_slice(NAME("predecessor d value"), "c", out_key);
    check(NAME("predecessor of missing e"),
          bo_tree_predecessor(&tree, slice_of("e"), &out_key, message, sizeof message));
    check_slice(NAME("predecessor e value"), "d", out_key);
    check(NAME("successor of b"), bo_tree_successor(&tree, slice_of("b"), &out_key, message,
                                                     sizeof message));
    check_slice(NAME("successor b value"), "c", out_key);
    check(NAME("predecessor of missing bb"),
          bo_tree_predecessor(&tree, slice_of("bb"), &out_key, message, sizeof message));
    check_slice(NAME("predecessor bb value"), "b", out_key);
    check(NAME("successor of missing bb"),
          bo_tree_successor(&tree, slice_of("bb"), &out_key, message, sizeof message));
    check_slice(NAME("successor bb value"), "c", out_key);
    check(NAME("successor of missing e fails"),
          !bo_tree_successor(&tree, slice_of("e"), &out_key, message, sizeof message));
    check_string(NAME("successor e message"), "key 'e' has no successor.", message);

    check(NAME("predecessor of minimum fails"),
          !bo_tree_predecessor(&tree, slice_of("a"), &out_key, message, sizeof message));
    check_string(NAME("predecessor minimum message"), "key 'a' has no predecessor.", message);
    check(NAME("successor of maximum fails"),
          !bo_tree_successor(&tree, slice_of("d"), &out_key, message, sizeof message));
    check_string(NAME("successor maximum message"), "key 'd' has no successor.", message);

    check_size(NAME("height of 4-node tree"), 3, (size_t)bo_tree_height(&tree));
    leaves = 0;
    bo_tree_leaves(&tree, &leaves);
    check_size(NAME("leaves of 4-node tree"), 2, leaves);
    bo_tree_free(&tree);

    /* empty tree errors */
    bo_tree_init(&tree, variant);
    check(NAME("min empty fails"), !bo_tree_min(&tree, &out_key, message, sizeof message));
    check_string(NAME("min empty message"), "tree is empty.", message);
    check(NAME("max empty fails"), !bo_tree_max(&tree, &out_key, message, sizeof message));
    check_string(NAME("max empty message"), "tree is empty.", message);
    check(NAME("predecessor empty fails"),
          !bo_tree_predecessor(&tree, slice_of("x"), &out_key, message, sizeof message));
    check_string(NAME("predecessor empty message"), "key 'x' has no predecessor.", message);
    check(NAME("successor empty fails"),
          !bo_tree_successor(&tree, slice_of("x"), &out_key, message, sizeof message));
    check_string(NAME("successor empty message"), "key 'x' has no successor.", message);
    check(NAME("delete missing on empty fails"),
          !bo_tree_delete(&tree, slice_of("z"), message, sizeof message));
    check_string(NAME("delete missing empty message"), "key 'z' not found.", message);
    check_size(NAME("delete missing keeps size"), 0, tree.size);

    /* clear keeps statistics */
    insert_text(&tree, "b", "2");
    insert_text(&tree, "a", "1");
    size_t before = tree.comparisons;
    bo_tree_clear(&tree);
    check_size(NAME("clear size"), 0, tree.size);
    check_int(NAME("clear height"), 0, bo_tree_height(&tree));
    check_size(NAME("clear keeps comparisons"), before, tree.comparisons);
    check(NAME("insert after clear ok"), insert_text(&tree, "z", "9"));
    check_size(NAME("insert after clear size"), 1, tree.size);
    bo_tree_free(&tree);

    /* delete cases */
    bo_tree_init(&tree, variant);
    const char *keys7[] = {"50", "30", "70", "20", "40", "60"};
    for (size_t index = 0; index < 6; index++) {
        insert_text(&tree, keys7[index], keys7[index]);
    }
    /* 50(30(20,40), 70(60, -)) */
    check_size(NAME("delete leaf 20 ok"), 1,
               bo_tree_delete(&tree, slice_of("20"), message, sizeof message));
    check_size(NAME("leaf counter"), 1, tree.deletes_leaf);
    check_size(NAME("delete leaf 60 ok"), 1,
               bo_tree_delete(&tree, slice_of("60"), message, sizeof message));
    check_size(NAME("leaf counter 2"), 2, tree.deletes_leaf);
    check_size(NAME("delete one child 30 ok"), 1,
               bo_tree_delete(&tree, slice_of("30"), message, sizeof message));
    check_size(NAME("one child counter"), 1, tree.deletes_one_child);
    insert_text(&tree, "35", "35");
    check_size(NAME("delete two children 50 ok"), 1,
               bo_tree_delete(&tree, slice_of("50"), message, sizeof message));
    check_size(NAME("two children counter"), 1, tree.deletes_two_children);
    check_size(NAME("delete total"), 4, tree.deletes);
    check_size(NAME("after deletes size"), 3, tree.size);
    collect_tree_keys(&tree, &keys);
    join_keys(&keys, joined, sizeof joined);
    check_string(NAME("after deletes keys"), "35, 40, 70", joined);
    bo_key_list_free(&keys);
    bo_tree_free(&tree);

    /* delete root with two children and only node */
    bo_tree_init(&tree, variant);
    insert_text(&tree, "b", "2");
    insert_text(&tree, "a", "1");
    insert_text(&tree, "c", "3");
    check(NAME("delete root two children"),
          bo_tree_delete(&tree, slice_of("b"), message, sizeof message));
    collect_tree_keys(&tree, &keys);
    join_keys(&keys, joined, sizeof joined);
    check_string(NAME("root delete keys"), "a, c", joined);
    bo_key_list_free(&keys);
    bo_tree_free(&tree);

    bo_tree_init(&tree, variant);
    insert_text(&tree, "a", "1");
    check(NAME("delete only node"),
          bo_tree_delete(&tree, slice_of("a"), message, sizeof message));
    check_size(NAME("only node size"), 0, tree.size);
    check_int(NAME("only node height"), 0, bo_tree_height(&tree));
    bo_tree_free(&tree);

    /* between */
    bo_tree_init(&tree, variant);
    const char *numbers[] = {"5", "2", "8", "1", "3", "7", "9"};
    for (size_t index = 0; index < 7; index++) {
        insert_text(&tree, numbers[index], numbers[index]);
    }
    bo_key_list range;
    bo_key_list_init(&range);
    check(NAME("between ok"),
          bo_tree_between(&tree, slice_of("2"), slice_of("7"), &range, message,
                          sizeof message));
    join_keys(&range, joined, sizeof joined);
    check_string(NAME("between 2..7"), "2, 3, 5, 7", joined);
    bo_key_list_free(&range);

    bo_key_list_init(&range);
    bo_tree_between(&tree, slice_of("5"), slice_of("5"), &range, message, sizeof message);
    join_keys(&range, joined, sizeof joined);
    check_string(NAME("between single"), "5", joined);
    bo_key_list_free(&range);

    bo_key_list_init(&range);
    bo_tree_between(&tree, slice_of("1"), slice_of("9"), &range, message, sizeof message);
    check_size(NAME("between full"), 7, range.count);
    bo_key_list_free(&range);

    bo_key_list_init(&range);
    bo_tree_between(&tree, slice_of("d"), slice_of("z"), &range, message, sizeof message);
    check_size(NAME("between empty"), 0, range.count);
    bo_key_list_free(&range);

    bo_key_list_init(&range);
    bo_tree_between(&tree, slice_of("z"), slice_of("a"), &range, message, sizeof message);
    check_size(NAME("between inverted"), 0, range.count);
    bo_key_list_free(&range);
    bo_tree_free(&tree);

    /* unicode keys */
    bo_tree_init(&tree, variant);
    insert_text(&tree, "👋", "bye");
    insert_text(&tree, "안녕", "hi");
    insert_text(&tree, "a", "x");
    collect_tree_keys(&tree, &keys);
    join_keys(&keys, joined, sizeof joined);
    check_string(NAME("unicode key order"), "a, 안녕, 👋", joined);
    bo_key_list_free(&keys);
    check_slice(NAME("unicode search"), "bye", bo_tree_find(&tree, slice_of("👋"))->value);
    bo_key_list_init(&range);
    bo_tree_between(&tree, slice_of("a"), slice_of("안녕"), &range, message, sizeof message);
    join_keys(&range, joined, sizeof joined);
    check_string(NAME("unicode between"), "a, 안녕", joined);
    bo_key_list_free(&range);
    bo_tree_free(&tree);

    /* empty string key and NUL bytes */
    bo_tree_init(&tree, variant);
    insert_text(&tree, "", "");
    insert_text(&tree, "a", "");
    collect_tree_keys(&tree, &keys);
    check_size(NAME("empty key count"), 2, keys.count);
    check_size(NAME("empty key length"), 0, keys.items[0].len);
    bo_key_list_free(&keys);
    check_slice(NAME("empty key search"), "", bo_tree_find(&tree, slice_of(""))->value);
    bo_tree_free(&tree);

    bo_tree_init(&tree, variant);
    bool nul_ok = false;
    check(NAME("nul insert"),
          bo_tree_insert(&tree, slice_n("a\0b", 3), slice_n("x\0y", 3), &nul_ok, message,
                         sizeof message));
    bo_node *nul_node = bo_tree_find(&tree, slice_n("a\0b", 3));
    check(NAME("nul find"), nul_node != NULL);
    if (nul_node != NULL) {
        check_bytes(NAME("nul value"), "x\0y", 3, nul_node->value.ptr, nul_node->value.len);
    }
    bo_tree_free(&tree);

    /* exact comparisons: insert b (0), a (1), c (1) -> 2; contains a -> 4;
     * delete b -> 5 */
    bo_tree_init(&tree, variant);
    insert_text(&tree, "b", "0");
    insert_text(&tree, "a", "0");
    insert_text(&tree, "c", "0");
    check_size(NAME("comparisons after 3 inserts"), 2, tree.comparisons);
    bo_tree_contains(&tree, slice_of("a"));
    check_size(NAME("comparisons after contains"), 4, tree.comparisons);
    bo_tree_delete(&tree, slice_of("b"), message, sizeof message);
    check_size(NAME("comparisons after delete"), 5, tree.comparisons);

    /* dump */
    bo_tree_free(&tree);
    bo_tree_init(&tree, variant);
    insert_text(&tree, "b", "2");
    insert_text(&tree, "a", "1");
    insert_text(&tree, "c", "3");
    bo_buffer dump;
    bo_buffer_init(&dump);
    check(NAME("dump ok"), bo_tree_dump(&tree, &dump));
    check_string(NAME("dump text"),
                 "b=2 (h=2, bf=0)\n  a=1 (h=1, bf=0)\n  c=3 (h=1, bf=0)\n", dump.data);
    bo_buffer_free(&dump);
    bo_tree_free(&tree);

#undef NAME
}

/* -- plain and AVL specific checks ---------------------------------------- */

static void plain_tree_checks(void)
{
    char message[256];

    char keys[16][8];
    bo_tree tree;
    bo_tree_init(&tree, BO_VARIANT_PLAIN);
    for (int index = 0; index < 10; index++) {
        snprintf(keys[index], sizeof keys[index], "k%02d", index + 1);
        insert_text(&tree, keys[index], "v");
    }
    check_int("plain sorted chain height", 10, bo_tree_height(&tree));
    size_t leaves = 0;
    bo_tree_leaves(&tree, &leaves);
    check_size("plain sorted chain leaves", 1, leaves);
    check_size("plain no rotations", 0, tree.rotations);
    bo_key_list pre;
    bo_key_list_init(&pre);
    bo_tree_traverse(&tree, BO_TRAVERSAL_PREORDER, &pre);
    check_slice("plain sorted preorder first", "k01", pre.items[0]);
    check_slice("plain sorted preorder last", "k10", pre.items[9]);
    bo_key_list_free(&pre);
    bo_tree_free(&tree);

    bo_tree_init(&tree, BO_VARIANT_PLAIN);
    insert_text(&tree, "c", "0");
    insert_text(&tree, "b", "0");
    insert_text(&tree, "a", "0");
    check_size("plain never rotates", 0, tree.rotations);
    check_size("plain ll zero", 0, tree.ll);
    check_size("plain rr zero", 0, tree.rr);
    check_size("plain lr zero", 0, tree.lr);
    check_size("plain rl zero", 0, tree.rl);
    check_int("plain height 3", 3, bo_tree_height(&tree));
    bo_tree_free(&tree);

    /* order after deletes */
    bo_tree_init(&tree, BO_VARIANT_PLAIN);
    const char *seven[] = {"50", "30", "70", "20", "40", "60", "80"};
    for (size_t index = 0; index < 7; index++) {
        insert_text(&tree, seven[index], seven[index]);
    }
    const char *removals[] = {"20", "30", "50", "70", "80"};
    for (size_t index = 0; index < 5; index++) {
        check("plain delete sequence ok",
              bo_tree_delete(&tree, slice_of(removals[index]), message, sizeof message));
    }
    bo_key_list keys_list;
    collect_tree_keys(&tree, &keys_list);
    char joined[64];
    join_keys(&keys_list, joined, sizeof joined);
    check_string("plain order after deletes", "40, 60", joined);
    bo_key_list_free(&keys_list);
    bo_tree_free(&tree);

    /* deep sorted tree: all operations iterative */
    bo_tree_init(&tree, BO_VARIANT_PLAIN);
    static char deep_keys[1500][8];
    for (int index = 0; index < 1500; index++) {
        snprintf(deep_keys[index], sizeof deep_keys[index], "k%04d", index);
        insert_text(&tree, deep_keys[index], "v");
    }
    check_int("plain deep height", 1500, bo_tree_height(&tree));
    bo_key_list deep;
    bo_key_list_init(&deep);
    check("plain deep inorder", bo_tree_traverse(&tree, BO_TRAVERSAL_INORDER, &deep));
    check_size("plain deep inorder count", 1500, deep.count);
    bo_key_list_free(&deep);
    check("plain deep leaves", bo_tree_leaves(&tree, &leaves));
    check_size("plain deep leaves count", 1, leaves);
    bo_buffer dump;
    bo_buffer_init(&dump);
    check("plain deep dump", bo_tree_dump(&tree, &dump));
    size_t newlines = 0;
    for (size_t index = 0; index < dump.length; index++) {
        if (dump.data[index] == '\n') {
            newlines++;
        }
    }
    check_size("plain deep dump lines", 1500, newlines);
    bo_buffer_free(&dump);
    check("plain deep delete minimum",
          bo_tree_delete(&tree, slice_of("k0000"), message, sizeof message));
    check_size("plain deep size after delete", 1499, tree.size);
    bo_tree_clear(&tree);
    check_size("plain clear after deep", 0, tree.size);
    bo_tree_free(&tree);

}

static void avl_tree_checks(void)
{
    char message[256];
    bo_tree tree;

    /* LL */
    bo_tree_init(&tree, BO_VARIANT_AVL);
    insert_text(&tree, "30", "c");
    insert_text(&tree, "20", "b");
    insert_text(&tree, "10", "a");
    check_size("avl LL count", 1, tree.ll);
    check_size("avl LL rr zero", 0, tree.rr);
    check_size("avl LL rotations", 1, tree.rotations);
    check_int("avl LL height", 2, bo_tree_height(&tree));
    bo_key_list pre;
    bo_key_list_init(&pre);
    bo_tree_traverse(&tree, BO_TRAVERSAL_PREORDER, &pre);
    char joined[128];
    join_keys(&pre, joined, sizeof joined);
    check_string("avl LL preorder", "20, 10, 30", joined);
    bo_key_list_free(&pre);
    bo_tree_free(&tree);

    /* RR */
    bo_tree_init(&tree, BO_VARIANT_AVL);
    insert_text(&tree, "10", "a");
    insert_text(&tree, "20", "b");
    insert_text(&tree, "30", "c");
    check_size("avl RR count", 1, tree.rr);
    check_size("avl RR rotations", 1, tree.rotations);
    bo_key_list_init(&pre);
    bo_tree_traverse(&tree, BO_TRAVERSAL_PREORDER, &pre);
    join_keys(&pre, joined, sizeof joined);
    check_string("avl RR preorder", "20, 10, 30", joined);
    bo_key_list_free(&pre);
    bo_tree_free(&tree);

    /* LR */
    bo_tree_init(&tree, BO_VARIANT_AVL);
    insert_text(&tree, "30", "c");
    insert_text(&tree, "10", "a");
    insert_text(&tree, "20", "b");
    check_size("avl LR count", 1, tree.lr);
    check_size("avl LR rotations", 2, tree.rotations);
    bo_key_list_init(&pre);
    bo_tree_traverse(&tree, BO_TRAVERSAL_PREORDER, &pre);
    join_keys(&pre, joined, sizeof joined);
    check_string("avl LR preorder", "20, 10, 30", joined);
    bo_key_list_free(&pre);
    bo_tree_free(&tree);

    /* RL */
    bo_tree_init(&tree, BO_VARIANT_AVL);
    insert_text(&tree, "10", "a");
    insert_text(&tree, "30", "c");
    insert_text(&tree, "20", "b");
    check_size("avl RL count", 1, tree.rl);
    check_size("avl RL rotations", 2, tree.rotations);
    bo_key_list_init(&pre);
    bo_tree_traverse(&tree, BO_TRAVERSAL_PREORDER, &pre);
    join_keys(&pre, joined, sizeof joined);
    check_string("avl RL preorder", "20, 10, 30", joined);
    bo_key_list_free(&pre);
    bo_tree_free(&tree);

    /* rotation total formula */
    bo_tree_init(&tree, BO_VARIANT_AVL);
    insert_text(&tree, "30", "c");
    insert_text(&tree, "10", "a");
    insert_text(&tree, "20", "b");
    insert_text(&tree, "40", "d");
    insert_text(&tree, "50", "e");
    check_size("avl total formula", tree.ll + tree.rr + 2 * (tree.lr + tree.rl),
               tree.rotations);
    bo_tree_free(&tree);

    /* sorted insert height logarithmic */
    bo_tree_init(&tree, BO_VARIANT_AVL);
    static char sorted_keys[64][8];
    for (int index = 0; index < 64; index++) {
        snprintf(sorted_keys[index], sizeof sorted_keys[index], "k%02d", index + 1);
        insert_text(&tree, sorted_keys[index], "v");
    }
    check_size("avl sorted size", 64, tree.size);
    check_int("avl sorted height", 7, bo_tree_height(&tree));
    check_size("avl sorted formula", tree.ll + tree.rr + 2 * (tree.lr + tree.rl),
               tree.rotations);
    check_avl_invariants("avl sorted invariants", &tree);
    bo_tree_free(&tree);

    /* reverse sorted */
    bo_tree_init(&tree, BO_VARIANT_AVL);
    for (int index = 63; index >= 0; index--) {
        insert_text(&tree, sorted_keys[index], "v");
    }
    check_int("avl reverse height", 7, bo_tree_height(&tree));
    check_avl_invariants("avl reverse invariants", &tree);
    bo_tree_free(&tree);

    /* delete leaf triggers LL */
    bo_tree_init(&tree, BO_VARIANT_AVL);
    insert_text(&tree, "30", "c");
    insert_text(&tree, "20", "b");
    insert_text(&tree, "10", "a");
    insert_text(&tree, "40", "d");
    check("avl delete 40 ok",
          bo_tree_delete(&tree, slice_of("40"), message, sizeof message));
    check_size("avl delete rotates LL", 1, tree.ll);
    check_int("avl delete height", 2, bo_tree_height(&tree));
    bo_key_list_init(&pre);
    bo_tree_traverse(&tree, BO_TRAVERSAL_PREORDER, &pre);
    join_keys(&pre, joined, sizeof joined);
    check_string("avl delete preorder", "20, 10, 30", joined);
    bo_key_list_free(&pre);
    check_avl_invariants("avl delete leaf invariants", &tree);
    bo_tree_free(&tree);

    /* delete one child */
    bo_tree_init(&tree, BO_VARIANT_AVL);
    const char *six[] = {"40", "20", "60", "10", "30", "70"};
    for (size_t index = 0; index < 6; index++) {
        insert_text(&tree, six[index], six[index]);
    }
    check("avl delete 60 ok",
          bo_tree_delete(&tree, slice_of("60"), message, sizeof message));
    check_size("avl delete one-child counter", 1, tree.deletes_one_child);
    check_int("avl delete one-child height", 3, bo_tree_height(&tree));
    check_avl_invariants("avl delete one-child invariants", &tree);
    bo_tree_free(&tree);

    /* delete two children */
    bo_tree_init(&tree, BO_VARIANT_AVL);
    const char *eleven[] = {"50", "25", "75", "10", "37", "62", "87", "5", "15", "30", "45"};
    for (size_t index = 0; index < 11; index++) {
        insert_text(&tree, eleven[index], eleven[index]);
    }
    check("avl delete 50 ok",
          bo_tree_delete(&tree, slice_of("50"), message, sizeof message));
    check_size("avl delete two-children counter", 1, tree.deletes_two_children);
    bo_key_list keys_list;
    collect_tree_keys(&tree, &keys_list);
    join_keys(&keys_list, joined, sizeof joined);
    check_string("avl delete two-children keys", "10, 15, 25, 30, 37, 45, 5, 62, 75, 87",
                 joined);
    bo_key_list_free(&keys_list);
    check_avl_invariants("avl delete two-children invariants", &tree);
    bo_tree_free(&tree);

    /* random operations against a sorted reference array */
    static const char *pool[61];
    char pool_storage[61][8];
    for (int index = 0; index < 61; index++) {
        snprintf(pool_storage[index], sizeof pool_storage[index], "k%02d", index);
        pool[index] = pool_storage[index];
    }
    bo_tree_init(&tree, BO_VARIANT_AVL);
    const char *reference[61];
    size_t reference_count = 0;
    unsigned int seed = 1010;
    bool random_ok = true;
    static char values[61][16];
    for (int index = 0; index < 61; index++) {
        snprintf(values[index], sizeof values[index], "v%04d", index);
    }
    for (int step = 0; step < 400 && random_ok; step++) {
        seed = seed * 1103515245u + 12345u;
        int key_index = (int)((seed >> 16) % 61);
        seed = seed * 1103515245u + 12345u;
        int action = (int)((seed >> 16) % 3);
        if (action == 0) {
            bool over = false;
            char inner[128];
            if (!bo_tree_insert(&tree, slice_of(pool[key_index]), slice_of(values[step % 61]),
                                &over, inner, sizeof inner)) {
                random_ok = false;
                break;
            }
            bo_slice key_slice = slice_of(pool[key_index]);
            size_t position = 0;
            while (position < reference_count) {
                bo_slice candidate = slice_of(reference[position]);
                if (bo_compare_keys(&candidate, &key_slice) >= 0) {
                    break;
                }
                position++;
            }
            bo_slice candidate = position < reference_count
                                     ? slice_of(reference[position])
                                     : slice_of("");
            bool exists = position < reference_count
                          && bo_compare_keys(&candidate, &key_slice) == 0;
            if (exists != over) {
                random_ok = false;
                break;
            }
            if (!exists) {
                for (size_t move = reference_count; move > position; move--) {
                    reference[move] = reference[move - 1];
                }
                reference[position] = pool[key_index];
                reference_count++;
            }
        } else if (action == 1 && reference_count > 0) {
            seed = seed * 1103515245u + 12345u;
            size_t choice = (size_t)((seed >> 16) % reference_count);
            char inner[128];
            if (!bo_tree_delete(&tree, slice_of(reference[choice]), inner, sizeof inner)) {
                random_ok = false;
                break;
            }
            for (size_t move = choice; move + 1 < reference_count; move++) {
                reference[move] = reference[move + 1];
            }
            reference_count--;
        } else {
            bool present = bo_tree_contains(&tree, slice_of(pool[key_index]));
            bool expected = false;
            for (size_t check_index = 0; check_index < reference_count; check_index++) {
                if (strcmp(reference[check_index], pool[key_index]) == 0) {
                    expected = true;
                }
            }
            if (present != expected) {
                random_ok = false;
                break;
            }
        }
        if (tree.size != reference_count) {
            random_ok = false;
            break;
        }
        collect_tree_keys(&tree, &keys_list);
        if (keys_list.count != reference_count) {
            random_ok = false;
        }
        for (size_t check_index = 0; random_ok && check_index < reference_count;
             check_index++) {
            bo_slice expected_slice = slice_of(reference[check_index]);
            if (bo_compare_keys(&keys_list.items[check_index], &expected_slice) != 0) {
                random_ok = false;
            }
        }
        bo_key_list_free(&keys_list);
        if (!random_ok) {
            break;
        }
        check_avl_invariants("avl random invariant step", &tree);
    }
    check("avl random sequence completes", random_ok);
    check_size("avl delete breakdown total", tree.deletes,
               tree.deletes_leaf + tree.deletes_one_child + tree.deletes_two_children);
    bo_tree_free(&tree);
}

/* -- engine --------------------------------------------------------------- */

static void engine_checks(void)
{
    bo_source source;
    bo_result result;
    char message[512];

    check("engine empty script", run_script("", "plain", &source, &result, message,
                                            sizeof message));
    check_size("engine empty output length", 0, result.output.length);
    check_size("engine empty operations", 0, result.operations);
    check_size("engine empty keys", 0, result.key_count);
    bo_result_free(&result);

    const char *basic =
        "insert 50 fifty\ninsert 30 thirty\ninsert 70 seventy\nsize\nheight\nempty\n"
        "contains 30\ncontains 40\nsearch 70\nmin\nmax\npredecessor 50\nsuccessor 50\n"
        "traversal inorder\ntraversal preorder\ntraversal postorder\ntraversal level\n"
        "between 30 70\n";
    check("engine basic runs", run_script(basic, "plain", &source, &result, message,
                                          sizeof message));
    check_string("engine basic output",
                 "3\n2\nfalse\ntrue\nfalse\nseventy\n30\n70\n30\n70\n"
                 "[30, 50, 70]\n[50, 30, 70]\n[30, 70, 50]\n[50, 30, 70]\n[30, 50, 70]\n",
                 result.output.data);
    check_size("engine basic peak", 3, result.peak_nodes);
    bo_result_free(&result);

    check("engine empty tree and clear",
          run_script("empty\nsize\nheight\ntraversal inorder\nclear\nempty\n", "plain",
                     &source, &result, message, sizeof message));
    check_string("engine empty tree output", "true\n0\n0\n[]\ntrue\n",
                 result.output.data);
    bo_result_free(&result);

    check("engine overwrite runs",
          run_script("insert a 1\ninsert b 2\ninsert a 9\nsearch a\nsize\n", "plain",
                     &source, &result, message, sizeof message));
    check_string("engine overwrite output", "9\n2\n", result.output.data);
    check_size("engine inserts", 3, result.inserts);
    check_size("engine overwrites", 1, result.overwrites);
    check_size("engine lookups", 1, result.lookups);
    bo_result_free(&result);

    const char *deletes =
        "insert 50 fifty\ninsert 30 thirty\ninsert 70 seventy\ninsert 20 twenty\n"
        "insert 40 forty\ninsert 60 sixty\ndelete 20\ndelete 60\ndelete 30\n"
        "insert 35 thirtyfive\ndelete 50\nsize\ntraversal inorder\n";
    check("engine delete cases run",
          run_script(deletes, "plain", &source, &result, message, sizeof message));
    check_size("engine deletes", 4, result.deletes);
    check_size("engine delete leaf", 2, result.deletes_leaf);
    check_size("engine delete one child", 1, result.deletes_one_child);
    check_size("engine delete two children", 1, result.deletes_two_children);
    check_size("engine nodes", 3, result.nodes);
    check_string("engine delete output", "3\n[35, 40, 70]\n", result.output.data);
    bo_result_free(&result);

    check("engine clear keeps peak",
          run_script("insert a 1\ninsert b 2\nclear\nsize\nheight\ninsert c 3\nsize\n",
                     "plain", &source, &result, message, sizeof message));
    check_string("engine clear output", "0\n0\n1\n", result.output.data);
    check_size("engine clear nodes", 1, result.nodes);
    check_size("engine clear peak", 2, result.peak_nodes);
    check_size("engine clear keys", 1, result.key_count);
    bo_result_free(&result);

    check("engine dump lines",
          run_script("insert b 2\ninsert a 1\ninsert c 3\ndump\nclear\ndump\n", "plain",
                     &source, &result, message, sizeof message));
    check_string("engine dump output",
                 "b=2 (h=2, bf=0)\n  a=1 (h=1, bf=0)\n  c=3 (h=1, bf=0)\n",
                 result.output.data);
    bo_result_free(&result);

    const char *unicode_script =
        "insert 👋 w\ninsert 안녕 h\ninsert a x\ninsert \xEE\x80\x80 p\n"
        "traversal inorder\nbetween 안녕 👋\n";
    check("engine unicode order",
          run_script(unicode_script, "plain", &source, &result, message, sizeof message));
    check_string("engine unicode output", "[a, 안녕, \xEE\x80\x80, 👋]\n[안녕, \xEE\x80\x80, 👋]\n",
                 result.output.data);
    bo_result_free(&result);

    check("engine between inverted",
          run_script("insert b 2\ninsert a 1\nbetween z a\n", "plain", &source, &result,
                     message, sizeof message));
    check_string("engine between inverted output", "[]\n", result.output.data);
    bo_result_free(&result);

    check("engine operations and peaks",
          run_script("insert a 1\ninsert b 2\ninsert c 3\ndelete b\ncontains c\n", "plain",
                     &source, &result, message, sizeof message));
    check_size("engine operations", 5, result.operations);
    check_size("engine peak", 3, result.peak_nodes);
    check_size("engine lookup count", 1, result.lookups);
    bo_result_free(&result);

    /* plain has no rotation numbers */
    check("engine plain runs",
          run_script("insert c 3\ninsert b 2\ninsert a 1\n", "plain", &source, &result,
                     message, sizeof message));
    check("engine plain variant", result.variant == BO_VARIANT_PLAIN);
    check("engine plain no rotations flag", !result.has_rotations);
    bo_result_free(&result);

    /* avl rotations */
    check("engine avl runs",
          run_script("insert c 3\ninsert b 2\ninsert a 1\ntraversal preorder\n", "avl",
                     &source, &result, message, sizeof message));
    check("engine avl variant", result.variant == BO_VARIANT_AVL);
    check("engine avl rotations flag", result.has_rotations);
    check_size("engine avl ll", 1, result.ll);
    check_size("engine avl rr", 0, result.rr);
    check_size("engine avl lr", 0, result.lr);
    check_size("engine avl rl", 0, result.rl);
    check_size("engine avl rotations", 1, result.rotations);
    check_string("engine avl preorder output", "[b, a, c]\n", result.output.data);
    bo_result_free(&result);

    check("engine avl rotation formula",
          run_script("insert 30 c\ninsert 20 b\ninsert 10 a\ninsert 40 d\ninsert 50 e\n"
                     "insert 25 f\ninsert 22 g\n",
                     "avl", &source, &result, message, sizeof message));
    check("engine avl formula ll positive", result.ll >= 1);
    check("engine avl formula rr positive", result.rr >= 1);
    check_size("engine avl formula", result.ll + result.rr + 2 * (result.lr + result.rl),
               result.rotations);
    bo_result_free(&result);

    check("engine exact comparisons",
          run_script("insert b 2\ninsert a 1\ninsert c 3\ncontains a\ncontains z\n", "plain",
                     &source, &result, message, sizeof message));
    check_size("engine exact comparisons count", 6, result.comparisons);
    bo_result_free(&result);

    check("engine keys list",
          run_script("insert b 1\ninsert a 2\ninsert 👋 3\n", "plain", &source, &result,
                     message, sizeof message));
    check_size("engine keys count", 3, result.key_count);
    check_slice("engine key 0", "a", result.keys[0]);
    check_slice("engine key 2", "👋", result.keys[2]);
    bo_result_free(&result);

    /* runtime errors */
    check("engine search missing error",
          !run_script("insert a 1\n  search ghost\n", "plain", &source, &result, message,
                      sizeof message));
    check_string("engine search missing message",
                 "test.bst: line 2, column 3: key 'ghost' not found.", message);
    check("engine search missing avl",
          !run_script("insert a 1\n  search ghost\n", "avl", &source, &result, message,
                      sizeof message));

    check("engine delete missing error",
          !run_script("delete ghost\n", "plain", &source, &result, message, sizeof message));
    check_string("engine delete missing message",
                 "test.bst: line 1, column 1: key 'ghost' not found.", message);

    check("engine min empty error",
          !run_script("min\n", "plain", &source, &result, message, sizeof message));
    check_string("engine min empty message", "test.bst: line 1, column 1: tree is empty.",
                 message);
    check("engine max empty error",
          !run_script("max\n", "avl", &source, &result, message, sizeof message));
    check_string("engine max empty message", "test.bst: line 1, column 1: tree is empty.",
                 message);

    check("engine min after clear error",
          !run_script("insert a 1\nclear\nmax\n", "avl", &source, &result, message,
                      sizeof message));
    check_string("engine min after clear message",
                 "test.bst: line 3, column 1: tree is empty.", message);

    check("engine predecessor minimum error",
          !run_script("insert b 1\ninsert a 2\npredecessor a\n", "plain", &source, &result,
                      message, sizeof message));
    check_string("engine predecessor minimum message",
                 "test.bst: line 3, column 1: key 'a' has no predecessor.", message);

    check("engine successor maximum error",
          !run_script("insert b 1\ninsert c 2\nsuccessor c\n", "avl", &source, &result,
                      message, sizeof message));
    check_string("engine successor maximum message",
                 "test.bst: line 3, column 1: key 'c' has no successor.", message);

    check("engine predecessor empty error",
          !run_script("predecessor x\n", "plain", &source, &result, message, sizeof message));
    check_string("engine predecessor empty message",
                 "test.bst: line 1, column 1: key 'x' has no predecessor.", message);

    check("engine korean key error",
          !run_script("insert 안녕 세상\n\t search 없는키\n", "avl", &source, &result, message,
                      sizeof message));
    check_string("engine korean key message",
                 "test.bst: line 2, column 3: key '없는키' not found.", message);

    check("engine syntax beats runtime",
          !run_script("search z\nbogus\n", "plain", &source, &result, message,
                      sizeof message));
    check_string("engine syntax beats runtime message",
                 "test.bst: line 2, column 1: unknown command 'bogus'.", message);

    check("engine traversal order parse error",
          !run_script("traversal sideways\n", "plain", &source, &result, message,
                      sizeof message));
    check_string("engine traversal order parse message",
                 "test.bst: line 1, column 11: invalid traversal order 'sideways': expected "
                 "inorder, preorder, postorder or level.",
                 message);
}

/* -- reports -------------------------------------------------------------- */

static void report_checks(void)
{
    bo_source source;
    bo_result result;
    char message[512];

    check("report plain runs",
          run_script("insert b 2\ninsert a 1\ninsert c 3\nsearch a\ndelete b\n", "plain",
                     &source, &result, message, sizeof message));
    bo_buffer stats;
    bo_buffer_init(&stats);
    check("report plain stats ok", bo_render_stats(&result, &stats));
    const char *expected_names[] = {
        "variant",   "nodes",         "peakNodes",         "height",
        "leaves",    "operations",    "inserts",           "overwrites",
        "deletes",   "deletesLeaf",   "deletesOneChild",   "deletesTwoChildren",
        "lookups",   "comparisons",   "rotations",         "ll",
        "rr",        "lr",            "rl",                "keys",
    };
    size_t offset = 0;
    bool rows_ok = true;
    for (size_t index = 0; index < 20; index++) {
        size_t end = offset;
        while (end < stats.length && stats.data[end] != '\n') {
            end++;
        }
        size_t name_len = strlen(expected_names[index]);
        if (end - offset < 22 || memcmp(stats.data + offset, expected_names[index],
                                        name_len)
                != 0) {
            rows_ok = false;
        }
        if (end - offset < 22 || stats.data[offset + 20] != ' '
            || stats.data[offset + 21] != ' ') {
            rows_ok = false;
        }
        offset = end + 1;
    }
    check("report stats row order and padding", rows_ok);
    check_contains("report plain variant row", stats.data, "variant               plain\n");
    check_contains("report plain nodes row", stats.data, "nodes                 2\n");
    check_contains("report plain peakNodes row", stats.data, "peakNodes             3\n");
    check_contains("report plain height row", stats.data, "height                2\n");
    check_contains("report plain leaves row", stats.data, "leaves                1\n");
    check_contains("report plain rotations dash", stats.data, "rotations             -\n");
    check_contains("report plain ll dash", stats.data, "ll                    -\n");
    check_contains("report plain rr dash", stats.data, "rr                    -\n");
    check_contains("report plain lr dash", stats.data, "lr                    -\n");
    check_contains("report plain rl dash", stats.data, "rl                    -\n");
    check_contains("report plain keys row", stats.data, "keys                  [a, c]\n");
    check_contains("report plain deletesTwoChildren", stats.data,
                   "deletesTwoChildren    1\n");
    bo_buffer_free(&stats);

    bo_buffer json;
    bo_buffer_init(&json);
    check("report plain json ok", bo_render_json(&result, &json));
    check_contains("report json variant", json.data, "  \"variant\": \"plain\",\n");
    check_contains("report json nodes", json.data, "  \"nodes\": 2,\n");
    check_contains("report json peakNodes", json.data, "  \"peakNodes\": 3,\n");
    check_contains("report json height", json.data, "  \"height\": 2,\n");
    check_contains("report json leaves", json.data, "  \"leaves\": 1,\n");
    check_contains("report json deletesTwoChildren", json.data,
                   "  \"deletesTwoChildren\": 1,\n");
    check_contains("report json rotations null", json.data, "  \"rotations\": null,\n");
    check_contains("report json ll null", json.data, "  \"ll\": null,\n");
    check_contains("report json rr null", json.data, "  \"rr\": null,\n");
    check_contains("report json lr null", json.data, "  \"lr\": null,\n");
    check_contains("report json rl null", json.data, "  \"rl\": null,\n");
    check_contains("report json keys", json.data, "  \"keys\": [\"a\", \"c\"]\n}\n");
    check_contains("report json opens", json.data, "{\n");
    bo_buffer_free(&json);
    bo_result_free(&result);

    check("report avl runs",
          run_script("insert c 3\ninsert b 2\ninsert a 1\n", "avl", &source, &result,
                     message, sizeof message));
    bo_buffer_init(&stats);
    bo_render_stats(&result, &stats);
    check_contains("report avl variant row", stats.data, "variant               avl\n");
    check_contains("report avl rotations row", stats.data, "rotations             1\n");
    check_contains("report avl ll row", stats.data, "ll                    1\n");
    check_contains("report avl rr row", stats.data, "rr                    0\n");
    check_contains("report avl lr row", stats.data, "lr                    0\n");
    check_contains("report avl rl row", stats.data, "rl                    0\n");
    check_contains("report avl keys row", stats.data, "keys                  [a, b, c]\n");
    bo_buffer_free(&stats);

    bo_buffer_init(&json);
    bo_render_json(&result, &json);
    check_contains("report avl json variant", json.data, "  \"variant\": \"avl\",\n");
    check_contains("report avl json rotations", json.data, "  \"rotations\": 1,\n");
    check_contains("report avl json ll", json.data, "  \"ll\": 1,\n");
    check_contains("report avl json rr", json.data, "  \"rr\": 0,\n");
    check_contains("report avl json lr", json.data, "  \"lr\": 0,\n");
    check_contains("report avl json rl", json.data, "  \"rl\": 0,\n");
    bo_buffer_free(&json);
    bo_result_free(&result);

    /* over full stats values match result fields */
    check("report value run",
          run_script("insert 30 c\ninsert 20 b\ninsert 10 a\ninsert 40 d\ninsert 50 e\n"
                     "insert 20 B\nsearch 30\ndelete 10\nbetween 20 50\n",
                     "avl", &source, &result, message, sizeof message));
    bo_buffer_init(&stats);
    bo_render_stats(&result, &stats);
    check_contains("report values nodes", stats.data, "nodes                 4\n");
    check_contains("report values peakNodes", stats.data, "peakNodes             5\n");
    check_contains("report values height", stats.data, "height                3\n");
    check_contains("report values leaves", stats.data, "leaves                2\n");
    check_contains("report values operations", stats.data, "operations            9\n");
    check_contains("report values inserts", stats.data, "inserts               6\n");
    check_contains("report values overwrites", stats.data, "overwrites            1\n");
    check_contains("report values deletes", stats.data, "deletes               1\n");
    check_contains("report values deletesLeaf", stats.data, "deletesLeaf           1\n");
    check_contains("report values lookups", stats.data, "lookups               1\n");
    check_contains("report values keys", stats.data, "keys                  [20, 30, 40, 50]\n");
    bo_buffer_free(&stats);
    bo_result_free(&result);

    /* json escapes */
    bo_buffer escaped;
    bo_buffer_init(&escaped);
    check("report json_quote plain", bo_json_quote(&escaped, "plain", 5));
    check_string("report quote plain result", "\"plain\"", escaped.data);
    bo_buffer_free(&escaped);
    bo_buffer_init(&escaped);
    bo_json_quote(&escaped, "a\"b", 3);
    check_string("report quote double quote", "\"a\\\"b\"", escaped.data);
    bo_buffer_free(&escaped);
    bo_buffer_init(&escaped);
    bo_json_quote(&escaped, "a\\b", 3);
    check_string("report quote backslash", "\"a\\\\b\"", escaped.data);
    bo_buffer_free(&escaped);
    bo_buffer_init(&escaped);
    bo_json_quote(&escaped, "a\nb\tc\r", 6);
    check_string("report quote newline tab cr", "\"a\\nb\\tc\\r\"", escaped.data);
    bo_buffer_free(&escaped);
    bo_buffer_init(&escaped);
    bo_json_quote(&escaped, "\b\f", 2);
    check_string("report quote backspace formfeed", "\"\\b\\f\"", escaped.data);
    bo_buffer_free(&escaped);
    bo_buffer_init(&escaped);
    bo_json_quote(&escaped, "\x00\x01\x1f", 3);
    check_string("report quote control chars", "\"\\u0000\\u0001\\u001f\"", escaped.data);
    bo_buffer_free(&escaped);
    bo_buffer_init(&escaped);
    bo_json_quote(&escaped, "안녕👋", strlen("안녕👋"));
    check_string("report quote unicode readable", "\"안녕👋\"", escaped.data);
    bo_buffer_free(&escaped);

    /* special keys round-trip through JSON escaping */
    check("report special keys run",
          run_script("insert a\"b v1\ninsert c\\d v2\ninsert e\x01" "f v3\ninsert 한글 값\n",
                     "plain", &source, &result, message, sizeof message));
    bo_buffer_init(&json);
    bo_render_json(&result, &json);
    check_contains("report quote key escaped", json.data, "\"a\\\"b\"");
    check_contains("report backslash key escaped", json.data, "\"c\\\\d\"");
    check_contains("report control key escaped", json.data, "\"e\\u0001f\"");
    check_contains("report korean key readable", json.data, "\"한글\"");
    bo_buffer_free(&json);
    bo_result_free(&result);

    check("report empty runs", run_script("", "avl", &source, &result, message,
                                          sizeof message));
    bo_buffer_init(&stats);
    bo_render_stats(&result, &stats);
    check_contains("report empty nodes", stats.data, "nodes                 0\n");
    check_contains("report empty keys", stats.data, "keys                  []\n");
    bo_buffer_free(&stats);
    bo_buffer_init(&json);
    bo_render_json(&result, &json);
    check_contains("report empty json keys", json.data, "  \"keys\": []\n}\n");
    bo_buffer_free(&json);
    bo_result_free(&result);
}

static void program_with_source_checks(void)
{
    /* Source reading from a real file and from stdin. */
    char message[512];
    const char *path = "bstops-test-file.tmp";
    FILE *handle = fopen(path, "wb");
    if (handle != NULL) {
        fputs("insert b 2\ninsert a 1\nsize\n", handle);
        fclose(handle);
        bo_source source;
        check("read source file", bo_read_source(path, NULL, &source, message,
                                                 sizeof message));
        check_size("read source file lines", 3, source.line_count);
        bo_source_free(&source);
        remove(path);
    }
    bo_source scratch;
    memset(&scratch, 0, sizeof scratch);
    check("read missing file fails",
          !bo_read_source("bstops-no-such-file.bst", NULL, &scratch, message,
                          sizeof message));
    check_string("read missing file message",
                 "cannot read 'bstops-no-such-file.bst': No such file or directory",
                 message);
    check("read directory fails",
          !bo_read_source(".", NULL, &scratch, message, sizeof message));
    check_string("read directory message", "cannot read '.': Is a directory", message);
}

int main(void)
{
    key_order_checks();
    source_checks();
    parse_checks();
    shared_tree_checks(BO_VARIANT_PLAIN, "plain");
    shared_tree_checks(BO_VARIANT_AVL, "avl");
    plain_tree_checks();
    avl_tree_checks();
    engine_checks();
    report_checks();
    program_with_source_checks();

    if (checks_failed > 0) {
        fprintf(stderr, "%d of %d checks failed.\n", checks_failed, checks_run);
        return 1;
    }
    printf("%d checks passed.\n", checks_run);
    return 0;
}
