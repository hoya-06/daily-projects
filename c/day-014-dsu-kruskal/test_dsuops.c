/*
 * Day 14 — tests for strict UTF-8 decoding, line splitting, parsing, the
 * disjoint-set union, the hand-written merge sort, Kruskal, the engine and
 * the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "dsuops.h"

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

static void check_i64(const char *name, int64_t expected, int64_t actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%lld>\n  but was  <%lld>\n", name,
                (long long)expected, (long long)actual);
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
        fprintf(stderr,
                "FAIL: %s\n  expected <%.*s> (%zu bytes)\n  but was  <%.*s> (%zu bytes)\n", name,
                (int)expected_len, expected ? expected : "", expected_len, (int)actual_len,
                actual ? actual : "", actual_len);
    }
}

static void check_message(const char *name, const char *expected, const du_buffer *error)
{
    check_bytes(name, expected, strlen(expected), error->data == NULL ? "" : error->data,
                error->length);
}

static du_slice slice_of(const char *text)
{
    du_slice slice = {text, strlen(text)};
    return slice;
}

static du_slice slice_n(const char *text, size_t length)
{
    du_slice slice = {text, length};
    return slice;
}

static const char *buffer_text(const du_buffer *buffer)
{
    return buffer->data == NULL ? "" : buffer->data;
}

static void buffer_reset(du_buffer *buffer)
{
    buffer->length = 0;
    if (buffer->data != NULL) {
        buffer->data[0] = '\0';
    }
}

/* Runs a script through decode, parse and execute. */
static bool run_bytes(const char *data, size_t length, du_result *result, du_buffer *error)
{
    du_source source;
    if (!du_source_from_bytes((const unsigned char *)data, length, "<test>", &source, error)) {
        return false;
    }
    du_program program;
    if (!du_parse_source(&source, &program, error)) {
        du_source_free(&source);
        return false;
    }
    bool ok = du_execute(&source, &program, result, error);
    du_program_free(&program);
    du_source_free(&source);
    return ok;
}

static bool run_text(const char *text, du_result *result, du_buffer *error)
{
    return run_bytes(text, strlen(text), result, error);
}

/* Runs a script that must fail and checks the complete error text. */
static void check_error(const char *name, const char *script, const char *expected)
{
    du_result result;
    du_buffer error;
    du_buffer_init(&error);
    bool ok = run_text(script, &result, &error);
    checks_run++;
    if (ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but run succeeded\n", name);
        du_result_free(&result);
    }
    check_message(name, expected, &error);
    du_buffer_free(&error);
}

static void check_error_bytes(const char *name, const char *script, size_t script_len,
                              const char *expected, size_t expected_len)
{
    du_result result;
    du_buffer error;
    du_buffer_init(&error);
    bool ok = run_bytes(script, script_len, &result, &error);
    checks_run++;
    if (ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but run succeeded\n", name);
        du_result_free(&result);
    }
    check_bytes(name, expected, expected_len, error.data == NULL ? "" : error.data,
                error.length);
    du_buffer_free(&error);
}

/* -- helpers and reports -------------------------------------------------- */

static void helper_checks(void)
{
    du_buffer buffer;
    du_buffer_init(&buffer);
    check("buffer starts empty", buffer.length == 0 && buffer.data == NULL);
    check("append text", du_buffer_append(&buffer, "ab"));
    check("append char", du_buffer_append_char(&buffer, 'c'));
    check("append size", du_buffer_append_size(&buffer, 12345));
    check("append i64 negative", du_buffer_append_i64(&buffer, -42));
    check_string("buffer text", "abc12345-42", buffer_text(&buffer));
    check_size("buffer length", 11, buffer.length);
    check("append code point U+00E9", du_buffer_append_code_point(&buffer, 0xE9));
    check("append code point U+1F44B", du_buffer_append_code_point(&buffer, 0x1F44B));
    check_bytes("utf8 encoding of appended code points", "\xc3\xa9\xf0\x9f\x91\x8b", 6,
                buffer.data + 11, 6);
    du_buffer_free(&buffer);

    check("slice compare less", du_slice_compare(slice_of("a"), slice_of("b")) < 0);
    check("slice compare greater", du_slice_compare(slice_of("b"), slice_of("a")) > 0);
    check("slice compare equal", du_slice_compare(slice_of("abc"), slice_of("abc")) == 0);
    check("slice compare prefix", du_slice_compare(slice_of("ab"), slice_of("abc")) < 0);
    check("slice compare code point order", du_slice_compare(slice_of("가"), slice_of("\xee\x80\x80")) < 0);
    check("slice compare emoji above U+E000",
          du_slice_compare(slice_of("\xf0\x9f\x91\x8b"), slice_of("\xee\x80\x80")) > 0);
    check("slice equal", du_slice_equal(slice_of("x"), slice_of("x")));
    check("slice not equal", !du_slice_equal(slice_of("x"), slice_of("y")));
    check("slice equal with embedded nul",
          du_slice_equal(slice_n("a\0b", 3), slice_n("a\0b", 3)));
    check("slice differs past embedded nul",
          !du_slice_equal(slice_n("a\0b", 3), slice_n("a\0c", 3)));

    du_buffer quoted;
    du_buffer_init(&quoted);
    check("json quote plain", du_json_quote(&quoted, "abc", 3));
    check_string("json quote plain text", "\"abc\"", buffer_text(&quoted));
    buffer_reset(&quoted);
    check("json quote escapes", du_json_quote(&quoted, "a\"b\\c\n\t\b\f", 9));
    check_string("json quote escapes text", "\"a\\\"b\\\\c\\n\\t\\b\\f\"", buffer_text(&quoted));
    buffer_reset(&quoted);
    const char control[] = {0x01, 0x1f};
    check("json quote control", du_json_quote(&quoted, control, 2));
    check_string("json quote control text", "\"\\u0001\\u001f\"", buffer_text(&quoted));
    buffer_reset(&quoted);
    check("json quote non ascii", du_json_quote(&quoted, "가", strlen("가")));
    check_string("json quote non ascii text", "\"가\"", buffer_text(&quoted));
    du_buffer_free(&quoted);
}

/* -- disjoint-set union basics ------------------------------------------- */

static void state_checks(void)
{
    du_set set;
    du_set_init(&set);
    check_size("empty vertex count", 0, set.vertex_count);
    check_size("empty edge count", 0, set.edge_count);
    check_size("empty component count", 0, set.component_count);
    check("no mst weight initially", !set.has_mst_weight);
    check_size("empty adds", 0, set.adds);
    check_size("empty unions", 0, set.unions);
    check_size("empty noops", 0, set.noops);
    check_size("empty finds", 0, set.finds);
    check_size("empty find steps", 0, set.find_steps);
    check_size("empty compressions", 0, set.path_compressions);
    check_size("empty mst runs", 0, set.mst_runs);
    check_size("empty sorts", 0, set.sorts);
    check_size("empty comparisons", 0, set.comparisons);
    check_size("empty edges examined", 0, set.edges_examined);
    check_size("empty edges accepted", 0, set.edges_accepted);

    du_buffer message;
    du_buffer_init(&message);
    check("add a", du_set_add(&set, slice_of("a"), &message));
    check("add b", du_set_add(&set, slice_of("b"), &message));
    check_size("two vertices", 2, set.vertex_count);
    check_size("two components", 2, set.component_count);
    check_size("parent of a", 0, set.parent[0]);
    check_size("parent of b", 1, set.parent[1]);
    check_size("size of a", 1, set.sizes[0]);
    check_size("adds counter", 2, set.adds);
    check_size("name a", 1, set.names[0].len);
    check("add duplicate rejected", !du_set_add(&set, slice_of("a"), &message));
    check_message("duplicate message", "vertex 'a' already exists.", &message);
    check_size("vertex count unchanged", 2, set.vertex_count);

    du_buffer missing_out;
    du_buffer_init(&missing_out);
    check("missing find rejected", !du_set_find(&set, slice_of("z"), &missing_out, &message));
    check_message("missing find message", "vertex 'z' does not exist.", &message);
    check("missing union rejected", !du_set_union(&set, slice_of("a"), slice_of("z"), &message));
    check_message("missing union message", "vertex 'z' does not exist.", &message);
    bool missing_same = false;
    check("missing same rejected",
          !du_set_same(&set, slice_of("z"), slice_of("a"), &missing_same, &message));
    check_message("missing same message", "vertex 'z' does not exist.", &message);
    size_t missing_size = 0;
    check("missing size rejected", !du_set_size_of(&set, slice_of("z"), &missing_size, &message));
    check_size("missing size leaves result", 0, missing_size);
    du_buffer_free(&missing_out);
    check_message("missing size message", "vertex 'z' does not exist.", &message);
    check("missing edge rejected", !du_set_add_edge(&set, slice_of("z"), slice_of("a"), 1, &message));
    check_message("missing edge message", "vertex 'z' does not exist.", &message);
    check("missing edge end rejected", !du_set_add_edge(&set, slice_of("a"), slice_of("z"), 1, &message));
    check_message("missing edge end message", "vertex 'z' does not exist.", &message);
    check_size("no finds counted for missing vertex", 0, set.finds);
    du_buffer_free(&message);
    du_set_free(&set);

    du_set_init(&set);
    du_buffer_init(&message);
    check("add in insertion order c", du_set_add(&set, slice_of("c"), &message));
    check("add in insertion order a", du_set_add(&set, slice_of("a"), &message));
    check("add in insertion order b", du_set_add(&set, slice_of("b"), &message));
    check("first name is c", du_slice_equal(set.names[0], slice_of("c")));
    check("second name is a", du_slice_equal(set.names[1], slice_of("a")));
    check_size("third parent is itself", 2, set.parent[2]);
    du_buffer_free(&message);
    du_set_free(&set);

    /* Unicode names, including an embedded NUL, stay distinct. */
    du_set_init(&set);
    du_buffer_init(&message);
    check("add a", du_set_add(&set, slice_of("a"), &message));
    check("add A", du_set_add(&set, slice_of("A"), &message));
    check("add 가", du_set_add(&set, slice_of("가"), &message));
    check("add 👋", du_set_add(&set, slice_of("👋"), &message));
    check("add U+E000", du_set_add(&set, slice_of("\xee\x80\x80"), &message));
    check("add a NUL b", du_set_add(&set, slice_n("a\0b", 3), &message));
    check("add a NUL c", du_set_add(&set, slice_n("a\0c", 3), &message));
    check_size("unicode vertex count", 7, set.vertex_count);
    check("duplicate 가 rejected", !du_set_add(&set, slice_of("가"), &message));
    check_message("duplicate 가 message", "vertex '가' already exists.", &message);
    du_buffer_free(&message);
    du_set_free(&set);
}

static void find_checks(void)
{
    du_set set;
    du_buffer message;
    du_buffer out;
    du_buffer_init(&message);
    du_buffer_init(&out);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    check("find singleton", du_set_find(&set, slice_of("a"), &out, &message));
    check_string("find singleton name", "a", buffer_text(&out));
    check_size("singleton finds", 1, set.finds);
    check_size("singleton steps", 0, set.find_steps);
    check_size("singleton compressions", 0, set.path_compressions);
    buffer_reset(&out);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    check("union a b", du_set_union(&set, slice_of("a"), slice_of("b"), &message));
    check_size("union counts two finds", 2, set.finds);
    buffer_reset(&out);
    check("find b after union", du_set_find(&set, slice_of("b"), &out, &message));
    check_string("find b root", "a", buffer_text(&out));
    check_size("find counted", 3, set.finds);
    bool same = false;
    check("same a b", du_set_same(&set, slice_of("a"), slice_of("b"), &same, &message));
    check("same result", same);
    check_size("same counts two finds", 5, set.finds);
    check("same a a true", du_set_same(&set, slice_of("a"), slice_of("a"), &same, &message) && same);
    check_size("same self counts two finds", 7, set.finds);
    size_t size = 0;
    check("size of b", du_set_size_of(&set, slice_of("b"), &size, &message));
    check_size("size result", 2, size);
    check_size("size counts one find", 8, set.finds);
    du_set_free(&set);

    /* Path compression flattens a depth-3 chain. */
    du_set_init(&set);
    const char *names[] = {"a", "b", "c", "d", "e", "f", "g", "h"};
    for (size_t index = 0; index < 8; index++) {
        du_set_add(&set, slice_of(names[index]), &message);
    }
    du_set_union(&set, slice_of("a"), slice_of("b"), &message);
    du_set_union(&set, slice_of("c"), slice_of("d"), &message);
    du_set_union(&set, slice_of("a"), slice_of("c"), &message);
    du_set_union(&set, slice_of("e"), slice_of("f"), &message);
    du_set_union(&set, slice_of("g"), slice_of("h"), &message);
    du_set_union(&set, slice_of("e"), slice_of("g"), &message);
    du_set_union(&set, slice_of("a"), slice_of("e"), &message);
    check_size("d parent is c before find", 2, set.parent[3]);
    check_size("h parent is g before find", 6, set.parent[7]);
    size_t steps = set.find_steps;
    size_t compressions = set.path_compressions;
    buffer_reset(&out);
    check("find h", du_set_find(&set, slice_of("h"), &out, &message));
    check_string("find h root", "a", buffer_text(&out));
    check_size("find h walked three steps", 3, set.find_steps - steps);
    check_size("find h compressed two links", 2, set.path_compressions - compressions);
    check_size("h parent is root", 0, set.parent[7]);
    check_size("g parent is root", 0, set.parent[6]);
    check_size("e parent is root", 0, set.parent[4]);
    buffer_reset(&out);
    check("find h again", du_set_find(&set, slice_of("h"), &out, &message));
    check_size("second find walked one step", 4, set.find_steps - steps);
    check_size("second find compressed nothing", 2, set.path_compressions - compressions);
    du_set_free(&set);

    /* Depth two compresses one link. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add(&set, slice_of("d"), &message);
    du_set_union(&set, slice_of("a"), slice_of("b"), &message);
    du_set_union(&set, slice_of("c"), slice_of("d"), &message);
    du_set_union(&set, slice_of("a"), slice_of("c"), &message);
    check_size("d parent is c", 2, set.parent[3]);
    buffer_reset(&out);
    du_set_find(&set, slice_of("d"), &out, &message);
    check_size("d parent compressed", 0, set.parent[3]);
    check_size("c parent compressed", 0, set.parent[2]);
    du_set_free(&set);

    /* A single hop compresses nothing. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_union(&set, slice_of("a"), slice_of("b"), &message);
    steps = set.find_steps;
    compressions = set.path_compressions;
    buffer_reset(&out);
    du_set_find(&set, slice_of("b"), &out, &message);
    check_size("single hop steps", 1, set.find_steps - steps);
    check_size("single hop compressions", 0, set.path_compressions - compressions);

    du_buffer_free(&out);
    du_buffer_free(&message);
    du_set_free(&set);
}

static void union_checks(void)
{
    du_set set;
    du_buffer message;
    du_buffer out;
    du_buffer_init(&message);
    du_buffer_init(&out);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_union(&set, slice_of("a"), slice_of("b"), &message);
    du_set_union(&set, slice_of("c"), slice_of("a"), &message);
    buffer_reset(&out);
    du_set_find(&set, slice_of("c"), &out, &message);
    check_string("smaller set under larger", "a", buffer_text(&out));
    size_t size = 0;
    du_set_size_of(&set, slice_of("a"), &size, &message);
    check_size("merged size", 3, size);
    check_size("unions", 2, set.unions);
    check_size("component count", 1, set.component_count);
    du_set_free(&set);

    /* Tie break: the smaller vertex index stays root, whatever the order. */
    du_set_init(&set);
    du_set_add(&set, slice_of("z"), &message);
    du_set_add(&set, slice_of("y"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("a"), &message);
    du_set_union(&set, slice_of("z"), slice_of("y"), &message);
    du_set_union(&set, slice_of("b"), slice_of("a"), &message);
    du_set_union(&set, slice_of("a"), slice_of("b"), &message);
    buffer_reset(&out);
    du_set_find(&set, slice_of("y"), &out, &message);
    check_string("z is root of y", "z", buffer_text(&out));
    buffer_reset(&out);
    du_set_find(&set, slice_of("a"), &out, &message);
    check_string("b is root of a", "b", buffer_text(&out));
    check_size("one noop so far", 1, set.noops);
    du_set_union(&set, slice_of("a"), slice_of("z"), &message);
    buffer_reset(&out);
    du_set_find(&set, slice_of("a"), &out, &message);
    check_string("z wins the tie", "z", buffer_text(&out));
    buffer_reset(&out);
    du_set_find(&set, slice_of("b"), &out, &message);
    check_string("b under z", "z", buffer_text(&out));
    du_set_size_of(&set, slice_of("a"), &size, &message);
    check_size("tie merged size", 4, size);

    du_set_union(&set, slice_of("y"), slice_of("a"), &message);
    du_set_union(&set, slice_of("z"), slice_of("z"), &message);
    check_size("noop count", 3, set.noops);
    check("noop keeps component count", set.component_count == 1 && set.unions == 3);
    du_set_free(&set);

    /* Argument order does not change the root. */
    du_set_init(&set);
    du_set_add(&set, slice_of("m"), &message);
    du_set_add(&set, slice_of("n"), &message);
    du_set_union(&set, slice_of("n"), slice_of("m"), &message);
    buffer_reset(&out);
    du_set_find(&set, slice_of("n"), &out, &message);
    check_string("reverse argument order tie", "m", buffer_text(&out));
    du_set_free(&set);

    /* Union by size keeps depth logarithmic on a 64-vertex balanced merge. */
    du_set_init(&set);
    char labels[64][8];
    for (int index = 0; index < 64; index++) {
        snprintf(labels[index], sizeof labels[index], "v%03d", index);
        du_set_add(&set, slice_of(labels[index]), &message);
    }
    for (int step = 1; step < 64; step *= 2) {
        for (int start = 0; start < 64; start += 2 * step) {
            du_set_union(&set, slice_of(labels[start]), slice_of(labels[start + step]), &message);
        }
    }
    check_size("balanced merge component count", 1, set.component_count);
    check_size("balanced merge unions", 63, set.unions);
    check_size("balanced merge noops", 0, set.noops);
    size_t deepest = 0;
    for (size_t vertex = 0; vertex < 64; vertex++) {
        size_t depth = 0;
        size_t node = vertex;
        while (set.parent[node] != node) {
            node = set.parent[node];
            depth++;
        }
        if (depth > deepest) {
            deepest = depth;
        }
    }
    check("balanced merge depth at most six", deepest <= 6);
    du_set_free(&set);

    du_set_clear(&set);
    du_set_free(&set);
    du_buffer_free(&out);
    du_buffer_free(&message);
}

static void components_checks(void)
{
    du_set set;
    du_buffer message;
    du_buffer out;
    du_buffer_init(&message);
    du_buffer_init(&out);

    du_set_init(&set);
    check("empty components", du_set_components(&set, &out, &message));
    check_string("empty components text", "[]", buffer_text(&out));
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("e"), &message);
    du_set_add(&set, slice_of("d"), &message);
    du_set_union(&set, slice_of("c"), slice_of("b"), &message);
    du_set_union(&set, slice_of("a"), slice_of("c"), &message);
    du_set_union(&set, slice_of("e"), slice_of("d"), &message);
    buffer_reset(&out);
    check("components sorted", du_set_components(&set, &out, &message));
    check_string("components text", "[[a, b, c], [d, e]]", buffer_text(&out));
    /* Three unions before components: 6 finds, then one per vertex: 11. */
    check_size("components found calls", 11, set.finds);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("d"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add(&set, slice_of("a"), &message);
    du_set_union(&set, slice_of("d"), slice_of("c"), &message);
    du_set_union(&set, slice_of("b"), slice_of("a"), &message);
    buffer_reset(&out);
    du_set_components(&set, &out, &message);
    check_string("components by smallest member", "[[a, b], [c, d]]", buffer_text(&out));
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("👋"), &message);
    du_set_add(&set, slice_of("\xee\x80\x80"), &message);
    du_set_add(&set, slice_of("가"), &message);
    du_set_add(&set, slice_of("A"), &message);
    du_set_union(&set, slice_of("👋"), slice_of("가"), &message);
    du_set_union(&set, slice_of("\xee\x80\x80"), slice_of("A"), &message);
    buffer_reset(&out);
    du_set_components(&set, &out, &message);
    check_string("components code point order", "[[A, \xee\x80\x80], [가, 👋]]",
                 buffer_text(&out));
    du_set_free(&set);

    /* components compresses paths (find is counted for every vertex). */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add(&set, slice_of("d"), &message);
    du_set_union(&set, slice_of("a"), slice_of("b"), &message);
    du_set_union(&set, slice_of("c"), slice_of("d"), &message);
    du_set_union(&set, slice_of("a"), slice_of("c"), &message);
    check_size("d parent before components", 2, set.parent[3]);
    buffer_reset(&out);
    du_set_components(&set, &out, &message);
    check_size("d parent after components", 0, set.parent[3]);
    check_size("c parent after components", 0, set.parent[2]);
    du_set_free(&set);

    du_buffer_free(&out);
    du_buffer_free(&message);
}

static void edge_checks(void)
{
    du_set set;
    du_buffer message;
    du_buffer out;
    du_buffer_init(&message);
    du_buffer_init(&out);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    check("edge b a", du_set_add_edge(&set, slice_of("b"), slice_of("a"), 5, &message));
    check_size("one edge", 1, set.edge_count);
    check_size("normalised first endpoint is a", 0, set.edges[0].u);
    check_size("normalised second endpoint is b", 1, set.edges[0].v);
    check_i64("edge weight", 5, set.edges[0].weight);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("👋"), &message);
    du_set_add(&set, slice_of("\xee\x80\x80"), &message);
    du_set_add(&set, slice_of("가"), &message);
    du_set_add_edge(&set, slice_of("👋"), slice_of("가"), 1, &message);
    check("edge 👋 가 normalised u to 가", du_slice_equal(set.names[set.edges[0].u], slice_of("가")));
    check("edge 👋 가 normalised v to 👋", du_slice_equal(set.names[set.edges[0].v], slice_of("👋")));
    du_set_add_edge(&set, slice_of("\xee\x80\x80"), slice_of("👋"), 2, &message);
    check("edge U+E000 👋 normalised u",
          du_slice_equal(set.names[set.edges[1].u], slice_of("\xee\x80\x80")));
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    check("self loop rejected", !du_set_add_edge(&set, slice_of("a"), slice_of("a"), 3, &message));
    check_message("self loop message", "self-loop on 'a' is not allowed.", &message);
    check_size("self loop not recorded", 0, set.edge_count);
    check("self loop on missing vertex reports missing",
          !du_set_add_edge(&set, slice_of("z"), slice_of("z"), 3, &message));
    check_message("self loop missing message", "vertex 'z' does not exist.", &message);
    du_set_free(&set);

    /* Parallel edges are kept; the lighter one is accepted. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 4, &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("a"), 2, &message);
    check_size("parallel edges kept", 2, set.edge_count);
    buffer_reset(&out);
    check("parallel mst", du_set_mst(&set, &out, &message));
    check_string("parallel mst text", "[a-b(2)] = 2\n", buffer_text(&out));
    check_size("parallel examined", 2, set.edges_examined);
    check_size("parallel accepted", 1, set.edges_accepted);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 0, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("zero weight mst", "[a-b(0)] = 0\n", buffer_text(&out));
    check("zero weight stored", set.has_mst_weight && set.last_mst_weight == 0);
    du_set_free(&set);

    du_buffer_free(&out);
    du_buffer_free(&message);
}

/* -- Kruskal -------------------------------------------------------------- */

static void mst_checks(void)
{
    du_set set;
    du_buffer message;
    du_buffer out;
    du_buffer_init(&message);
    du_buffer_init(&out);

    du_set_init(&set);
    buffer_reset(&out);
    check("empty mst", du_set_mst(&set, &out, &message));
    check_string("empty mst text", "[] = 0\n", buffer_text(&out));
    check("empty mst weight", set.has_mst_weight && set.last_mst_weight == 0);
    check_size("empty mst runs", 1, set.mst_runs);
    check_size("empty sorts", 1, set.sorts);
    check_size("empty comparisons", 0, set.comparisons);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("single vertex mst", "[] = 0\n", buffer_text(&out));
    check("single vertex examined", set.edges_examined == 0 && set.edges_accepted == 0);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("two vertices without edges", "[] = 0 (disconnected: 2 components)\n",
                 buffer_text(&out));
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 2, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("c"), 3, &message);
    buffer_reset(&out);
    check("triangle mst", du_set_mst(&set, &out, &message));
    check_string("triangle mst text", "[a-b(1), b-c(2)] = 3\n", buffer_text(&out));
    check_i64("triangle last weight", 3, set.last_mst_weight);
    check_size("triangle examined", 3, set.edges_examined);
    check_size("triangle accepted", 2, set.edges_accepted);
    check_size("triangle mst runs", 1, set.mst_runs);
    check_size("triangle sorts", 1, set.sorts);
    du_set_free(&set);

    /* Equal weights order by endpoints: a-b, a-c, b-c. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("c"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("equal weight tie text", "[a-b(1), a-c(1)] = 2\n", buffer_text(&out));
    du_set_free(&set);

    /* mst does not touch the interactive DSU or its find counters. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_union(&set, slice_of("a"), slice_of("b"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("c"), 4, &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 1, &message);
    size_t parent_before[3] = {set.parent[0], set.parent[1], set.parent[2]};
    size_t size_before[3] = {set.sizes[0], set.sizes[1], set.sizes[2]};
    size_t finds_before = set.finds;
    size_t steps_before = set.find_steps;
    size_t compressions_before = set.path_compressions;
    size_t unions_before = set.unions;
    size_t noops_before = set.noops;
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("mst ignores interactive unions", "[b-c(1), a-c(4)] = 5\n", buffer_text(&out));
    check("mst keeps parents", set.parent[0] == parent_before[0] && set.parent[1] == parent_before[1]
                               && set.parent[2] == parent_before[2]);
    check("mst keeps sizes", set.sizes[0] == size_before[0] && set.sizes[1] == size_before[1]
                             && set.sizes[2] == size_before[2]);
    check_size("mst keeps finds", finds_before, set.finds);
    check_size("mst keeps find steps", steps_before, set.find_steps);
    check_size("mst keeps compressions", compressions_before, set.path_compressions);
    check_size("mst keeps unions", unions_before, set.unions);
    check_size("mst keeps noops", noops_before, set.noops);
    bool same = false;
    du_set_same(&set, slice_of("a"), slice_of("b"), &same, &message);
    check("a and b still joined", same);
    du_set_same(&set, slice_of("a"), slice_of("c"), &same, &message);
    check("a and c still apart", !same);
    check_size("component count untouched", 2, set.component_count);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add(&set, slice_of("d"), &message);
    du_set_add(&set, slice_of("e"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("c"), slice_of("d"), 2, &message);
    du_set_add_edge(&set, slice_of("d"), slice_of("e"), 3, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("disconnected forest", "[a-b(1), c-d(2), d-e(3)] = 6 (disconnected: 2 components)\n",
                 buffer_text(&out));
    check_i64("disconnected weight", 6, set.last_mst_weight);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add(&set, slice_of("d"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 2, &message);
    du_set_add_edge(&set, slice_of("c"), slice_of("d"), 3, &message);
    du_set_add_edge(&set, slice_of("d"), slice_of("a"), 4, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("c"), 5, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("cycle edges skipped", "[a-b(1), b-c(2), c-d(3)] = 6\n", buffer_text(&out));
    check("cycle counters", set.edges_examined == 5 && set.edges_accepted == 3);
    du_set_free(&set);

    /* Multiple mst runs accumulate counters. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 3, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    size_t comparisons = set.comparisons;
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 1, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("second mst text", "[b-c(1), a-b(3)] = 4\n", buffer_text(&out));
    check_size("two mst runs", 2, set.mst_runs);
    check_size("two sorts", 2, set.sorts);
    check_size("examined across runs", 3, set.edges_examined);
    check_size("accepted across runs", 3, set.edges_accepted);
    check("comparisons grew", set.comparisons > comparisons);
    check_i64("last weight after second run", 4, set.last_mst_weight);
    du_set_free(&set);

    /* A disconnected run still records its forest weight. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 7, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("disconnected single edge", "[a-b(7)] = 7 (disconnected: 2 components)\n",
                 buffer_text(&out));
    check_i64("disconnected single edge weight", 7, set.last_mst_weight);
    du_set_free(&set);

    /* Maximum weight and the exact boundary do not overflow. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), DU_MAX_WEIGHT, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("max weight single edge", "[a-b(9223372036854775807)] = 9223372036854775807\n",
                 buffer_text(&out));
    check_i64("max weight stored", DU_MAX_WEIGHT, set.last_mst_weight);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), DU_MAX_WEIGHT - 1, &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 1, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("exact boundary",
                 "[b-c(1), a-b(9223372036854775806)] = 9223372036854775807\n",
                 buffer_text(&out));
    check_i64("boundary weight", DU_MAX_WEIGHT, set.last_mst_weight);
    du_set_free(&set);

    /* Overflow is a runtime error naming the accepted-candidate edge. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), DU_MAX_WEIGHT, &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 1, &message);
    buffer_reset(&out);
    check("overflow fails", !du_set_mst(&set, &out, &message));
    check_message("overflow message", "total weight overflow on edge 'a-b'.", &message);
    du_set_free(&set);

    /* A cycle-closing edge that would overflow is never accepted. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("c"), DU_MAX_WEIGHT, &message);
    buffer_reset(&out);
    check("overflow cycle skipped", du_set_mst(&set, &out, &message));
    check_string("overflow cycle text", "[a-b(1), b-c(1)] = 2\n", buffer_text(&out));
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("가"), &message);
    du_set_add(&set, slice_of("나"), &message);
    du_set_add(&set, slice_of("다"), &message);
    du_set_add_edge(&set, slice_of("가"), slice_of("나"), DU_MAX_WEIGHT, &message);
    du_set_add_edge(&set, slice_of("나"), slice_of("다"), 1, &message);
    buffer_reset(&out);
    check("overflow unicode fails", !du_set_mst(&set, &out, &message));
    check_message("overflow unicode message", "total weight overflow on edge '가-나'.", &message);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add(&set, slice_of("d"), &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 5, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("isolated vertices count", "[b-c(5)] = 5 (disconnected: 3 components)\n",
                 buffer_text(&out));
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("가"), &message);
    du_set_add(&set, slice_of("👋"), &message);
    du_set_add(&set, slice_of("\xee\x80\x80"), &message);
    du_set_add_edge(&set, slice_of("👋"), slice_of("가"), 2, &message);
    du_set_add_edge(&set, slice_of("\xee\x80\x80"), slice_of("👋"), 1, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("unicode edge names", "[\xee\x80\x80-👋(1), 가-👋(2)] = 3\n", buffer_text(&out));
    du_set_free(&set);

    /* Zero-weight spanning tree over thirty vertices. */
    du_set_init(&set);
    char labels[30][8];
    for (int index = 0; index < 30; index++) {
        snprintf(labels[index], sizeof labels[index], "n%02d", index);
        du_set_add(&set, slice_of(labels[index]), &message);
    }
    for (int index = 1; index < 30; index++) {
        du_set_add_edge(&set, slice_of(labels[index - 1]), slice_of(labels[index]), 0, &message);
    }
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check("zero weight graph total 0", set.last_mst_weight == 0 && set.edges_accepted == 29);
    check("zero weight graph is a tree", strstr(buffer_text(&out), "] = 0\n") != NULL);
    du_set_free(&set);

    du_buffer_free(&out);
    du_buffer_free(&message);
}

static void sort_checks(void)
{
    du_set set;
    du_buffer message;
    du_buffer out;
    du_buffer_init(&message);
    du_buffer_init(&out);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add(&set, slice_of("c"), &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 3, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("c"), 2, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("sort orders weights", "[a-b(1), a-c(2)] = 3\n", buffer_text(&out));
    du_set_free(&set);

    du_set_init(&set);
    const char *names[] = {"a", "b", "c", "d"};
    for (int index = 0; index < 4; index++) {
        du_set_add(&set, slice_of(names[index]), &message);
    }
    du_set_add_edge(&set, slice_of("c"), slice_of("d"), 1, &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("c"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("d"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("c"), 1, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("sort orders endpoints", "[a-b(1), a-c(1), a-d(1)] = 3\n", buffer_text(&out));
    check("endpoint tie counters", set.edges_examined == 5 && set.edges_accepted == 3);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("b"), slice_of("a"), 1, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_size("two-edge comparison count", 1, set.comparisons);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 4, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 3, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 2, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("reverse input text", "[a-b(1)] = 1\n", buffer_text(&out));
    check_size("reverse input comparisons", 4, set.comparisons);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 2, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 3, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 4, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_size("sorted input comparisons", 4, set.comparisons);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 3, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 2, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check_string("odd count text", "[a-b(1)] = 1\n", buffer_text(&out));
    check_size("odd count comparisons", 3, set.comparisons);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 1, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    check("stable equal keys examined", set.edges_examined == 3 && set.edges_accepted == 1);
    check_size("stable equal keys comparisons", 3, set.comparisons);
    du_set_free(&set);

    du_buffer_free(&out);
    du_buffer_free(&message);
}

static void dump_and_clear_checks(void)
{
    du_set set;
    du_buffer message;
    du_buffer out;
    du_buffer_init(&message);
    du_buffer_init(&out);

    du_set_init(&set);
    check("empty dump", du_set_dump_lines(&set, &out));
    check_string("empty dump text", "", buffer_text(&out));
    du_set_free(&set);

    du_set_init(&set);
    const char *names[] = {"a", "b", "c", "d", "e", "f", "g", "h"};
    for (int index = 0; index < 8; index++) {
        du_set_add(&set, slice_of(names[index]), &message);
    }
    du_set_union(&set, slice_of("a"), slice_of("b"), &message);
    du_set_union(&set, slice_of("c"), slice_of("d"), &message);
    du_set_union(&set, slice_of("a"), slice_of("c"), &message);
    du_set_union(&set, slice_of("e"), slice_of("f"), &message);
    du_set_union(&set, slice_of("g"), slice_of("h"), &message);
    du_set_union(&set, slice_of("e"), slice_of("g"), &message);
    du_set_union(&set, slice_of("a"), slice_of("e"), &message);
    buffer_reset(&out);
    check("dump lines", du_set_dump_lines(&set, &out));
    check_string("dump text",
                 "a: parent=a, size=8, root=a\n"
                 "b: parent=a, size=8, root=a\n"
                 "c: parent=a, size=8, root=a\n"
                 "d: parent=c, size=8, root=a\n"
                 "e: parent=a, size=8, root=a\n"
                 "f: parent=e, size=8, root=a\n"
                 "g: parent=e, size=8, root=a\n"
                 "h: parent=g, size=8, root=a\n",
                 buffer_text(&out));
    du_set_free(&set);

    /* dump is read only: no compression, no counting. */
    du_set_init(&set);
    const char *four[] = {"a", "b", "c", "d"};
    for (int index = 0; index < 4; index++) {
        du_set_add(&set, slice_of(four[index]), &message);
    }
    du_set_union(&set, slice_of("a"), slice_of("b"), &message);
    du_set_union(&set, slice_of("c"), slice_of("d"), &message);
    du_set_union(&set, slice_of("a"), slice_of("c"), &message);
    size_t parents[4] = {set.parent[0], set.parent[1], set.parent[2], set.parent[3]};
    size_t finds = set.finds;
    size_t steps = set.find_steps;
    size_t compressions = set.path_compressions;
    buffer_reset(&out);
    du_set_dump_lines(&set, &out);
    check("dump keeps parents", set.parent[0] == parents[0] && set.parent[1] == parents[1]
                               && set.parent[2] == parents[2] && set.parent[3] == parents[3]);
    check("dump keeps counters",
          set.finds == finds && set.find_steps == steps && set.path_compressions == compressions);
    du_set_free(&set);

    du_set_init(&set);
    du_set_add(&set, slice_of("z"), &message);
    du_set_add(&set, slice_of("a"), &message);
    buffer_reset(&out);
    du_set_dump_lines(&set, &out);
    check_string("dump insertion order", "z: parent=z, size=1, root=z\na: parent=a, size=1, root=a\n",
                 buffer_text(&out));
    du_set_free(&set);

    /* clear resets state, keeps cumulative counters, allows reuse. */
    du_set_init(&set);
    du_set_add(&set, slice_of("a"), &message);
    du_set_add(&set, slice_of("b"), &message);
    du_set_union(&set, slice_of("a"), slice_of("b"), &message);
    du_set_add_edge(&set, slice_of("a"), slice_of("b"), 2, &message);
    buffer_reset(&out);
    du_set_mst(&set, &out, &message);
    size_t adds = set.adds;
    size_t unions = set.unions;
    size_t finds_before = set.finds;
    size_t mst_runs = set.mst_runs;
    size_t comparisons = set.comparisons;
    du_set_clear(&set);
    check_size("clear vertices", 0, set.vertex_count);
    check_size("clear edges", 0, set.edge_count);
    check_size("clear components", 0, set.component_count);
    check("clear mst weight", !set.has_mst_weight);
    check("clear keeps counters",
          set.adds == adds && set.unions == unions && set.finds == finds_before
              && set.mst_runs == mst_runs && set.comparisons == comparisons);
    check("add after clear", du_set_add(&set, slice_of("a"), &message));
    check("add b after clear", du_set_add(&set, slice_of("b"), &message));
    bool same = false;
    du_set_same(&set, slice_of("a"), slice_of("b"), &same, &message);
    check("fresh sets after clear", !same && set.component_count == 2);
    du_set_free(&set);

    du_buffer_free(&out);
    du_buffer_free(&message);
}

/* -- randomized ----------------------------------------------------------- */

static int reference_find(int *parent, int node)
{
    while (parent[node] != node) {
        parent[node] = parent[parent[node]];
        node = parent[node];
    }
    return node;
}

static void randomized_checks(void)
{
    srand(20261226u);
    const int weights_pool[] = {0, 1, 2, 3, 5, 8, 13, 1000};
    bool all_ok = true;
    for (int trial = 0; trial < 40 && all_ok; trial++) {
        int count = 1 + rand() % 14;
        char names[14][8];
        du_set set;
        du_set_init(&set);
        du_buffer message;
        du_buffer out;
        du_buffer_init(&message);
        du_buffer_init(&out);
        for (int index = 0; index < count; index++) {
            snprintf(names[index], sizeof names[index], "v%02d", index);
            if (!du_set_add(&set, slice_of(names[index]), &message)) {
                all_ok = false;
            }
        }
        int left_raw[64];
        int right_raw[64];
        int weight_raw[64];
        int edge_count = rand() % (count * 3 + 1);
        int recorded = 0;
        for (int index = 0; index < edge_count; index++) {
            int left = rand() % count;
            int right = rand() % count;
            if (left == right) {
                continue;
            }
            int weight = weights_pool[rand() % 8];
            if (!du_set_add_edge(&set, slice_of(names[left]), slice_of(names[right]), weight,
                                 &message)) {
                all_ok = false;
            }
            left_raw[recorded] = left;
            right_raw[recorded] = right;
            weight_raw[recorded] = weight;
            recorded++;
        }
        /* Reference: insertion sort by (weight, low index, high index). */
        int order[64];
        for (int index = 0; index < recorded; index++) {
            order[index] = index;
        }
        for (int index = 1; index < recorded; index++) {
            int value = order[index];
            int position = index - 1;
            while (position >= 0) {
                int other = order[position];
                int value_low = left_raw[value] < right_raw[value] ? left_raw[value] : right_raw[value];
                int value_high = left_raw[value] < right_raw[value] ? right_raw[value] : left_raw[value];
                int other_low = left_raw[other] < right_raw[other] ? left_raw[other] : right_raw[other];
                int other_high = left_raw[other] < right_raw[other] ? right_raw[other] : left_raw[other];
                bool before = weight_raw[value] < weight_raw[other]
                              || (weight_raw[value] == weight_raw[other]
                                  && (value_low < other_low
                                      || (value_low == other_low && value_high < other_high)));
                if (!before) {
                    break;
                }
                order[position + 1] = order[position];
                position--;
            }
            order[position + 1] = value;
        }
        int parent[14];
        for (int index = 0; index < count; index++) {
            parent[index] = index;
        }
        int64_t expected_total = 0;
        size_t expected_accepted = 0;
        for (int step = 0; step < recorded; step++) {
            int edge = order[step];
            int left_root = reference_find(parent, left_raw[edge]);
            int right_root = reference_find(parent, right_raw[edge]);
            if (left_root == right_root) {
                continue;
            }
            parent[left_root] = right_root;
            expected_total += weight_raw[edge];
            expected_accepted++;
        }
        if (!du_set_mst(&set, &out, &message)) {
            all_ok = false;
        } else {
            bool disconnected = count >= 2 && expected_accepted < (size_t)(count - 1);
            bool mentions = strstr(buffer_text(&out), "disconnected") != NULL;
            if (set.last_mst_weight != expected_total || set.edges_accepted != expected_accepted
                || set.edges_examined != (size_t)recorded || mentions != disconnected) {
                all_ok = false;
                fprintf(stderr, "random trial %d mismatch: total %lld vs %lld\n", trial,
                        (long long)set.last_mst_weight, (long long)expected_total);
            }
        }
        du_buffer_free(&out);
        du_buffer_free(&message);
        du_set_free(&set);
    }
    check("random graphs match reference kruskal", all_ok);

    /* Random unions keep the invariants. */
    du_set set;
    du_set_init(&set);
    du_buffer message;
    du_buffer_init(&message);
    char names[24][8];
    for (int index = 0; index < 24; index++) {
        snprintf(names[index], sizeof names[index], "k%d", index);
        du_set_add(&set, slice_of(names[index]), &message);
    }
    bool unions_ok = true;
    for (int step = 0; step < 200 && unions_ok; step++) {
        const char *left = names[rand() % 24];
        const char *right = names[rand() % 24];
        if (!du_set_union(&set, slice_of(left), slice_of(right), &message)) {
            unions_ok = false;
            break;
        }
        du_buffer left_root;
        du_buffer right_root;
        du_buffer_init(&left_root);
        du_buffer_init(&right_root);
        du_set_find(&set, slice_of(left), &left_root, &message);
        du_set_find(&set, slice_of(right), &right_root, &message);
        if (!du_slice_equal(slice_of(buffer_text(&left_root)), slice_of(buffer_text(&right_root)))) {
            unions_ok = false;
        }
        size_t left_size = 0;
        size_t right_size = 0;
        du_set_size_of(&set, slice_of(left), &left_size, &message);
        du_set_size_of(&set, slice_of(right), &right_size, &message);
        if (left_size != right_size) {
            unions_ok = false;
        }
        du_buffer_free(&left_root);
        du_buffer_free(&right_root);
    }
    check("random unions succeed", unions_ok);
    check_size("random unions counter total", 200, set.unions + set.noops);
    check_size("random remains 24 vertices", 24, set.vertex_count);
    du_buffer out;
    du_buffer_init(&out);
    du_set_components(&set, &out, &message);
    size_t component_opens = 0;
    for (size_t index = 0; index < out.length; index++) {
        if (out.data[index] == '[') {
            component_opens++;
        }
    }
    /* "[[" + one '[' per component */
    check_size("components output matches count", set.component_count + 1, component_opens);
    du_buffer_free(&out);
    du_buffer_free(&message);
    du_set_free(&set);
}

/* -- stress --------------------------------------------------------------- */

static void stress_checks(void)
{
    /* A 600-vertex weighted chain edges + mst. */
    du_buffer script;
    du_buffer_init(&script);
    char line[64];
    for (int index = 0; index < 600; index++) {
        snprintf(line, sizeof line, "add n%03d\n", index);
        du_buffer_append(&script, line);
    }
    for (int index = 1; index < 600; index++) {
        snprintf(line, sizeof line, "edge n%03d n%03d 1\n", index - 1, index);
        du_buffer_append(&script, line);
    }
    du_buffer_append(&script, "mst\n");
    du_result result;
    du_buffer error;
    du_buffer_init(&error);
    check("600-vertex chain runs", run_text(buffer_text(&script), &result, &error));
    check_size("600-vertex chain accepted", 599, result.edges_accepted);
    check_i64("600-vertex chain weight", 599, result.last_mst_weight);
    check_size("600-vertex chain components", 600, result.component_count);
    check_size("600-vertex chain peak", 600, result.peak_vertices);
    check("600-vertex chain output suffix",
          result.output.length >= 20
              && memcmp(result.output.data + result.output.length - 20, "n598-n599(1)] = 599\n", 20)
                     == 0);
    du_result_free(&result);
    du_buffer_free(&error);
    du_buffer_free(&script);

    /* A 600-vertex union chain collapses into one component. */
    du_buffer_init(&script);
    for (int index = 0; index < 600; index++) {
        snprintf(line, sizeof line, "add n%03d\n", index);
        du_buffer_append(&script, line);
    }
    for (int index = 1; index < 600; index++) {
        snprintf(line, sizeof line, "union n%03d n%03d\n", index - 1, index);
        du_buffer_append(&script, line);
    }
    du_buffer_append(&script, "components\nsize n599\nfind n599\n");
    du_buffer_init(&error);
    check("600-vertex union chain runs", run_text(buffer_text(&script), &result, &error));
    check_size("union chain component count", 1, result.component_count);
    check_size("union chain unions", 599, result.unions);
    check("union chain output prefix", result.output.length > 7
                                           && memcmp(result.output.data, "[[n000, ", 8) == 0);
    check("union chain output suffix",
          result.output.length > 12
              && memcmp(result.output.data + result.output.length - 12, "]]\n600\nn000\n", 12) == 0);
    check("union chain steps stay low", result.find_steps <= 599 * 10);
    du_result_free(&result);
    du_buffer_free(&error);
    du_buffer_free(&script);

    /* 60 vertices with many weighted edges. */
    du_buffer_init(&script);
    for (int index = 0; index < 60; index++) {
        snprintf(line, sizeof line, "add v%d\n", index);
        du_buffer_append(&script, line);
    }
    int edges = 0;
    for (int left = 0; left < 60; left++) {
        for (int step = 1; step <= 4 && left + step < 60; step++) {
            snprintf(line, sizeof line, "edge v%d v%d %d\n", left, left + step,
                     (left * 7 + step * 13) % 23);
            du_buffer_append(&script, line);
            edges++;
        }
    }
    du_buffer_append(&script, "mst\ncomponents\n");
    du_buffer_init(&error);
    check("many sorted edges runs", run_text(buffer_text(&script), &result, &error));
    check_size("many sorted edges examined", (size_t)edges, result.edges_examined);
    check_size("many sorted edges accepted", 59, result.edges_accepted);
    check("many sorted edges connected", strstr(buffer_text(&result.output), "disconnected") == NULL);
    check("many sorted edges one component", result.component_count == 60);
    du_result_free(&result);
    du_buffer_free(&error);
    du_buffer_free(&script);
}

/* -- sources -------------------------------------------------------------- */

static void source_checks(void)
{
    du_source source;
    du_buffer error;
    du_buffer_init(&error);

    const char *text = "add a\nadd b\r\nunion a b\rcomponents\n";
    check("source from bytes", du_source_from_bytes((const unsigned char *)text, strlen(text),
                                                    "x.dsu", &source, &error));
    check_size("source line count", 4, source.line_count);
    check_string("source name", "x.dsu", source.name);
    check("line 1", du_slice_equal(source.lines[0], slice_of("add a")));
    check("line 3 bare cr", du_slice_equal(source.lines[2], slice_of("union a b")));
    du_source_free(&source);

    const unsigned char with_bom[] = {0xEF, 0xBB, 0xBF, 'a', 'd', 'd', ' ', 'a'};
    check("bom dropped", du_source_from_bytes(with_bom, sizeof with_bom, "x", &source, &error));
    check("bom line", du_slice_equal(source.lines[0], slice_of("add a")));
    du_source_free(&source);

    const unsigned char double_bom[] = {0xEF, 0xBB, 0xBF, 0xEF, 0xBB, 0xBF, 'a'};
    check("second bom kept", du_source_from_bytes(double_bom, sizeof double_bom, "x", &source, &error));
    check("second bom line text", du_slice_equal(source.lines[0], slice_of("\xef\xbb\xbf" "a")));
    du_source_free(&source);

    const unsigned char bad_utf8[] = {'o', 'k', '\n', 0xFF};
    check("invalid utf8 rejected", !du_source_from_bytes(bad_utf8, sizeof bad_utf8, "s.dsu",
                                                         &source, &error));
    check_message("invalid utf8 message", "'s.dsu' is not valid UTF-8 (byte offset 3).", &error);

    const unsigned char surrogate[] = {0xED, 0xA0, 0x80};
    check("surrogate rejected", !du_source_from_bytes(surrogate, sizeof surrogate, "x", &source,
                                                      &error));
    check_message("surrogate message", "'x' is not valid UTF-8 (byte offset 0).", &error);

    const unsigned char korean_then_bad[] = {0xEA, 0xB0, 0x80, 0xEA, 0xB0};
    check("truncated after korean rejected", !du_source_from_bytes(korean_then_bad,
                                                                   sizeof korean_then_bad, "<stdin>",
                                                                   &source, &error));
    check_message("truncated message", "'<stdin>' is not valid UTF-8 (byte offset 3).", &error);

    check("empty source", du_source_from_bytes((const unsigned char *)"", 0, "e", &source, &error));
    check_size("empty source lines", 0, source.line_count);
    du_source_free(&source);

    check("only newline", du_source_from_bytes((const unsigned char *)"\n", 1, "n", &source, &error));
    check_size("only newline lines", 1, source.line_count);
    check_size("only newline line length", 0, source.lines[0].len);
    du_source_free(&source);

    du_buffer_free(&error);
}

/* -- parsing -------------------------------------------------------------- */

static void parser_checks(void)
{
    du_source source;
    du_program program;
    du_buffer error;
    du_buffer_init(&error);

    const char *script =
        "# header\n"
        "\n"
        "  add a  \n"
        "add b\n"
        "\tadd\tc\n"
        "union a b\n"
        "same a b\n"
        "find a\n"
        "size b\n"
        "components\n"
        "edge a b 42\n"
        "mst\n"
        "dump\n"
        "clear\n";
    check("parse sample", du_source_from_bytes((const unsigned char *)script, strlen(script), "s",
                                               &source, &error));
    check("parse program", du_parse_source(&source, &program, &error));
    check_size("op count", 12, program.count);
    check("op 0 is add", program.ops[0].kind == DU_ADD && program.ops[0].line == 3
                         && program.ops[0].column == 3);
    check("op 1 add args", du_slice_equal(program.ops[1].args[0], slice_of("b")) && program.ops[1].arg_count == 1);
    check("op 2 tab column", program.ops[2].column == 2 && program.ops[2].line == 5);
    check("op 3 union", program.ops[3].kind == DU_UNION && program.ops[3].arg_count == 2);
    check("op 4 same", program.ops[4].kind == DU_SAME);
    check("op 5 find", program.ops[5].kind == DU_FIND);
    check("op 6 size", program.ops[6].kind == DU_SIZE);
    check("op 7 components", program.ops[7].kind == DU_COMPONENTS && program.ops[7].arg_count == 0);
    check("op 8 edge", program.ops[8].kind == DU_EDGE && program.ops[8].weight == 42
                       && program.ops[8].arg_count == 2);
    check("op 9 mst", program.ops[9].kind == DU_MST);
    check("op 10 dump", program.ops[10].kind == DU_DUMP);
    check("op 11 clear", program.ops[11].kind == DU_CLEAR);
    du_program_free(&program);
    du_source_free(&source);

    /* Comments with leading blanks and hash inside tokens. */
    const char *hash_script = "   # comment\nadd a#b\nadd #a\n";
    du_source_from_bytes((const unsigned char *)hash_script, strlen(hash_script), "s", &source, &error);
    check("parse hash script", du_parse_source(&source, &program, &error));
    check_size("hash op count", 2, program.count);
    check("hash token kept", du_slice_equal(program.ops[0].args[0], slice_of("a#b")));
    check("leading hash token kept", du_slice_equal(program.ops[1].args[0], slice_of("#a")));
    du_program_free(&program);
    du_source_free(&source);

    /* Weights at bounds and with leading zeros. */
    const char *weights_script = "edge a b 0\nedge a b 007\nedge a b 9223372036854775807\n";
    du_source_from_bytes((const unsigned char *)weights_script, strlen(weights_script), "s",
                         &source, &error);
    check("parse weight script", du_parse_source(&source, &program, &error));
    check("weight zero", program.ops[0].weight == 0);
    check("weight leading zeros", program.ops[1].weight == 7);
    check_i64("weight maximum", DU_MAX_WEIGHT, program.ops[2].weight);
    du_program_free(&program);
    du_source_free(&source);

    /* Error cases: complete message with position. */
    struct {
        const char *script;
        const char *expected;
    } cases[] = {
        {"edge a b -1\n", "<t>: line 1, column 10: invalid weight '-1': expected a non-negative integer."},
        {"edge a b +1\n", "<t>: line 1, column 10: invalid weight '+1': expected a non-negative integer."},
        {"edge a b 1.5\n", "<t>: line 1, column 10: invalid weight '1.5': expected a non-negative integer."},
        {"edge a b 1e3\n", "<t>: line 1, column 10: invalid weight '1e3': expected a non-negative integer."},
        {"edge a b 1_000\n", "<t>: line 1, column 10: invalid weight '1_000': expected a non-negative integer."},
        {"edge a b abc\n", "<t>: line 1, column 10: invalid weight 'abc': expected a non-negative integer."},
        {"edge a b 9223372036854775808\n",
         "<t>: line 1, column 10: invalid weight '9223372036854775808': exceeds 9223372036854775807."},
        {"connect a b\n", "<t>: line 1, column 1: unknown command 'connect'."},
        {"   bogus\n", "<t>: line 1, column 4: unknown command 'bogus'."},
        {"  합치기 a b\n", "<t>: line 1, column 3: unknown command '합치기'."},
        {"  add\n", "<t>: line 1, column 6: add requires an argument."},
        {"  find\n", "<t>: line 1, column 7: find requires an argument."},
        {"  size\n", "<t>: line 1, column 7: size requires an argument."},
        {"  union a\n", "<t>: line 1, column 8: union requires 2 arguments."},
        {"  same\n", "<t>: line 1, column 7: same requires 2 arguments."},
        {"  edge a b\n", "<t>: line 1, column 7: edge requires 3 arguments."},
        {"add a b\n", "<t>: line 1, column 7: unexpected argument 'b'."},
        {"mst extra\n", "<t>: line 1, column 5: unexpected argument 'extra'."},
        {"add 👋 가 나\n", "<t>: line 1, column 7: unexpected argument '가'."},
        {"  edge 👋 가 -3\n", "<t>: line 1, column 12: invalid weight '-3': expected a non-negative integer."},
        {"ADD a\n", "<t>: line 1, column 1: unknown command 'ADD'."},
        {"add a\nbogus\nadd b\nedge a b x\n", "<t>: line 2, column 1: unknown command 'bogus'."},
        {"add a\n\n# c\nfind\n", "<t>: line 4, column 5: find requires an argument."},
    };
    for (size_t index = 0; index < sizeof cases / sizeof cases[0]; index++) {
        du_result ignored;
        du_buffer case_error;
        du_buffer_init(&case_error);
        du_source case_source;
        bool decoded = du_source_from_bytes((const unsigned char *)cases[index].script,
                                            strlen(cases[index].script), "<t>", &case_source,
                                            &case_error);
        check("error script decodes", decoded);
        du_program case_program;
        bool parsed = decoded && du_parse_source(&case_source, &case_program, &case_error);
        checks_run++;
        if (parsed) {
            checks_failed++;
            fprintf(stderr, "FAIL: expected parse error for <%s>\n", cases[index].script);
            du_program_free(&case_program);
        }
        check_message(cases[index].expected, cases[index].expected, &case_error);
        (void)ignored;
        du_source_free(&case_source);
        du_buffer_free(&case_error);
    }

    /* Empty script. */
    du_source_from_bytes((const unsigned char *)"", 0, "e", &source, &error);
    check("parse empty", du_parse_source(&source, &program, &error));
    check_size("empty program", 0, program.count);
    du_program_free(&program);
    du_source_free(&source);

    /* NUL inside a token is kept, and columns count code points. */
    const char nul_script[] = "union a\0b 가👋\n";
    du_source_from_bytes((const unsigned char *)nul_script, sizeof nul_script - 1, "n", &source,
                         &error);
    check("parse nul script", du_parse_source(&source, &program, &error));
    check("nul token kept", du_slice_equal(program.ops[0].args[0], slice_n("a\0b", 3)));
    check("unicode token kept", du_slice_equal(program.ops[0].args[1], slice_of("가👋")));
    du_program_free(&program);
    du_source_free(&source);

    du_buffer_free(&error);
}

/* -- engine --------------------------------------------------------------- */

static void engine_checks(void)
{
    du_result result;
    du_buffer error;
    du_buffer_init(&error);

    check("empty script runs", run_text("", &result, &error));
    check_size("empty script output", 0, result.output.length);
    check_size("empty script vertices", 0, result.vertices);
    check_size("empty script operations", 0, result.operations);
    check("empty script no mst weight", !result.has_mst_weight);
    du_result_free(&result);

    check("add script runs", run_text("add a\nadd b\nadd c\n", &result, &error));
    check_size("add script output", 0, result.output.length);
    check_size("add script vertices", 3, result.vertices);
    check_size("add script peak", 3, result.peak_vertices);
    check_size("add script components", 3, result.component_count);
    check_size("add script operations", 3, result.operations);
    check_size("add script adds", 3, result.adds);
    du_result_free(&result);

    check("output script runs", run_text("add a\nadd b\nadd c\nfind a\nunion a b\nsame a b\n"
                                         "same a c\nsize b\ncomponents\n", &result, &error));
    check_string("output script text", "a\ntrue\nfalse\n2\n[[a, b], [c]]\n",
                 buffer_text(&result.output));
    check_size("output script unions", 1, result.unions);
    check_size("output script noops", 0, result.noops);
    check_size("output script components", 2, result.component_count);
    du_result_free(&result);

    check("peak across clear runs", run_text("add a\nadd b\nclear\nadd c\nadd d\nadd e\nclear\n",
                                             &result, &error));
    check_size("peak across clear vertices", 0, result.vertices);
    check_size("peak across clear peak", 3, result.peak_vertices);
    check_size("peak across clear operations", 7, result.operations);
    check_size("peak across clear adds", 5, result.adds);
    check_size("peak across clear components", 0, result.component_count);
    du_result_free(&result);

    check("mst script runs", run_text("add a\nadd b\nadd c\nedge a b 1\nedge b c 2\nedge a c 3\nmst\n",
                                      &result, &error));
    check_string("mst script text", "[a-b(1), b-c(2)] = 3\n", buffer_text(&result.output));
    check_size("mst script edges", 3, result.edges);
    check_size("mst script mst runs", 1, result.mst_runs);
    check_size("mst script sorts", 1, result.sorts);
    check_size("mst script examined", 3, result.edges_examined);
    check_size("mst script accepted", 2, result.edges_accepted);
    check_i64("mst script weight", 3, result.last_mst_weight);
    check("mst script has weight", result.has_mst_weight);
    du_result_free(&result);

    check("disconnected script runs", run_text("add a\nadd b\nadd c\nedge a b 4\nmst\n", &result,
                                               &error));
    check_string("disconnected script text", "[a-b(4)] = 4 (disconnected: 2 components)\n",
                 buffer_text(&result.output));
    du_result_free(&result);

    check("dump script runs", run_text("add z\nadd a\nunion z a\ndump\n", &result, &error));
    check_string("dump script text",
                 "z: parent=z, size=2, root=z\na: parent=z, size=2, root=z\n",
                 buffer_text(&result.output));
    du_result_free(&result);

    check("clear keeps counters runs",
          run_text("add a\nadd b\nunion a b\nedge a b 2\nmst\nclear\nmst\n", &result, &error));
    check_size("clear keeps mst runs", 2, result.mst_runs);
    check_size("clear keeps unions", 1, result.unions);
    check_size("clear keeps edges", 0, result.edges);
    check_string("clear keeps text", "[a-b(2)] = 2\n[] = 0\n", buffer_text(&result.output));
    check_i64("clear keeps last weight", 0, result.last_mst_weight);
    du_result_free(&result);

    check("unicode round trip runs", run_text("add 가\nadd \xee\x80\x80\nadd 👋\nunion 👋 가\n"
                                              "components\nsize 가\nfind 👋\n", &result, &error));
    check_string("unicode round trip text", "[[가, 👋], [\xee\x80\x80]]\n2\n가\n",
                 buffer_text(&result.output));
    du_result_free(&result);

    check("comments do not count runs", run_text("# comment\n\n   \nadd a\n# done\n", &result, &error));
    check_size("comments operations", 1, result.operations);
    check_size("comments adds", 1, result.adds);
    du_result_free(&result);

    du_buffer_free(&error);

    check_error("duplicate position", "add a\nadd a\n",
                "<test>: line 2, column 1: vertex 'a' already exists.");
    check_error("missing find position", "  find z\n",
                "<test>: line 1, column 3: vertex 'z' does not exist.");
    check_error("missing union position", "add a\nadd b\n  union a q\n",
                "<test>: line 3, column 3: vertex 'q' does not exist.");
    check_error("self loop position", "add a\n   edge a a 1\n",
                "<test>: line 2, column 4: self-loop on 'a' is not allowed.");
    check_error("overflow position", "add a\nadd b\nedge a b 9223372036854775807\nadd c\n"
                                     "edge b c 1\n  mst\n",
                "<test>: line 6, column 3: total weight overflow on edge 'a-b'.");
    check_error("syntax beats runtime", "find nobody\nadd a b\n",
                "<test>: line 2, column 7: unexpected argument 'b'.");
    check_error("partial output withheld", "add a\nadd b\ncomponents\nfind missing\n",
                "<test>: line 4, column 1: vertex 'missing' does not exist.");
    check_error("unicode error text", "add 가\nadd 가\n",
                "<test>: line 2, column 1: vertex '가' already exists.");

    /* Error bytes with an embedded NUL survive byte for byte. */
    const char nul_error_script[] = "add a\0b\nadd a\0b\n";
    const char nul_error_expected[] = "<test>: line 2, column 1: vertex 'a\0b' already exists.";
    check_error_bytes("nul error bytes", nul_error_script, sizeof nul_error_script - 1,
                      nul_error_expected, sizeof nul_error_expected - 1);
}

/* -- reports -------------------------------------------------------------- */

static void report_checks(void)
{
    du_result result;
    du_buffer error;
    du_buffer out;
    du_buffer_init(&error);
    du_buffer_init(&out);

    check("stats run", run_text("add a\nadd b\nedge a b 3\nmst\n", &result, &error));
    check("stats render", du_render_stats(&result, &out));
    check_string("stats text",
                 "vertices              2\n"
                 "peakVertices          2\n"
                 "edges                 1\n"
                 "componentCount        2\n"
                 "operations            4\n"
                 "adds                  2\n"
                 "unions                0\n"
                 "noops                 0\n"
                 "finds                 0\n"
                 "findSteps             0\n"
                 "pathCompressions      0\n"
                 "mstRuns               1\n"
                 "sorts                 1\n"
                 "comparisons           0\n"
                 "edgesExamined         1\n"
                 "edgesAccepted         1\n"
                 "lastMstWeight         3\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("json render", du_render_json(&result, &out));
    check_string("json text",
                 "{\n"
                 "  \"vertices\": 2,\n"
                 "  \"peakVertices\": 2,\n"
                 "  \"edges\": 1,\n"
                 "  \"componentCount\": 2,\n"
                 "  \"operations\": 4,\n"
                 "  \"adds\": 2,\n"
                 "  \"unions\": 0,\n"
                 "  \"noops\": 0,\n"
                 "  \"finds\": 0,\n"
                 "  \"findSteps\": 0,\n"
                 "  \"pathCompressions\": 0,\n"
                 "  \"mstRuns\": 1,\n"
                 "  \"sorts\": 1,\n"
                 "  \"comparisons\": 0,\n"
                 "  \"edgesExamined\": 1,\n"
                 "  \"edgesAccepted\": 1,\n"
                 "  \"lastMstWeight\": 3\n"
                 "}\n",
                 buffer_text(&out));
    du_result_free(&result);

    check("stats without mst runs", run_text("add a\n", &result, &error));
    buffer_reset(&out);
    du_render_stats(&result, &out);
    check("stats dash line",
          strstr(buffer_text(&out), "lastMstWeight         -\n") != NULL
              && out.length == strlen(buffer_text(&out)));
    buffer_reset(&out);
    du_render_json(&result, &out);
    check("json null line", strstr(buffer_text(&out), "  \"lastMstWeight\": null\n") != NULL);
    du_result_free(&result);

    /* lastMstWeight becomes a dash again after clear. */
    check("stats after clear runs", run_text("add a\nadd b\nedge a b 1\nmst\nclear\n", &result,
                                             &error));
    buffer_reset(&out);
    du_render_stats(&result, &out);
    check("stats dash after clear", strstr(buffer_text(&out), "lastMstWeight         -\n") != NULL);
    du_result_free(&result);

    /* Large weight renders through the stats row as well. */
    check("stats large weight runs", run_text("add a\nadd b\nedge a b 9223372036854775807\nmst\n",
                                              &result, &error));
    buffer_reset(&out);
    du_render_stats(&result, &out);
    check("stats large weight line",
          strstr(buffer_text(&out), "lastMstWeight         9223372036854775807\n") != NULL);
    buffer_reset(&out);
    du_render_json(&result, &out);
    check("json large weight line",
          strstr(buffer_text(&out), "  \"lastMstWeight\": 9223372036854775807\n") != NULL);
    du_result_free(&result);

    du_buffer_free(&out);
    du_buffer_free(&error);
}

int main(void)
{
    helper_checks();
    state_checks();
    find_checks();
    union_checks();
    components_checks();
    edge_checks();
    mst_checks();
    sort_checks();
    dump_and_clear_checks();
    randomized_checks();
    stress_checks();
    source_checks();
    parser_checks();
    engine_checks();
    report_checks();

    if (checks_failed == 0) {
        printf("%d checks passed\n", checks_run);
        return 0;
    }
    printf("%d checks run, %d failed\n", checks_run, checks_failed);
    return 1;
}
