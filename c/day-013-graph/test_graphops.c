/*
 * Day 13 — tests for strict UTF-8 decoding, line splitting, parsing, the
 * binary min-heap, the weighted graph, the engine and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "graphops.h"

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

static void check_int64(const char *name, int64_t expected, int64_t actual)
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

static void check_message(const char *name, const char *expected, const go_buffer *error)
{
    check_bytes(name, expected, strlen(expected), error->data == NULL ? "" : error->data,
                error->length);
}

static go_slice slice_of(const char *text)
{
    go_slice slice = {text, strlen(text)};
    return slice;
}

static go_slice slice_n(const char *text, size_t length)
{
    go_slice slice = {text, length};
    return slice;
}

static const char *buffer_text(const go_buffer *buffer)
{
    return buffer->data == NULL ? "" : buffer->data;
}

/* Runs a script through decode, parse and execute. */
static bool run_bytes(const char *data, size_t length, bool directed, go_result *result,
                      go_buffer *error)
{
    go_source source;
    if (!go_source_from_bytes((const unsigned char *)data, length, "<test>", &source, error)) {
        return false;
    }
    go_program program;
    if (!go_parse_source(&source, &program, error)) {
        go_source_free(&source);
        return false;
    }
    bool ok = go_execute(&source, &program, directed, result, error);
    go_program_free(&program);
    go_source_free(&source);
    return ok;
}

static bool run_text(const char *text, bool directed, go_result *result, go_buffer *error)
{
    return run_bytes(text, strlen(text), directed, result, error);
}

/* Runs a script and checks its stdout byte for byte. */
static void check_run_variant(const char *name, const char *script, bool directed,
                              const char *expected)
{
    go_result result;
    go_buffer error;
    go_buffer_init(&error);
    if (!run_text(script, directed, &result, &error)) {
        checks_run++;
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  run failed: %s\n", name, buffer_text(&error));
    } else {
        check_bytes(name, expected, strlen(expected), buffer_text(&result.output),
                    result.output.length);
        go_result_free(&result);
    }
    go_buffer_free(&error);
}

static void check_run(const char *name, const char *script, const char *expected)
{
    check_run_variant(name, script, false, expected);
}

/* Runs a script that must fail and checks the complete error text. */
static void check_error_variant(const char *name, const char *script, bool directed,
                                const char *expected)
{
    go_result result;
    go_buffer error;
    go_buffer_init(&error);
    bool ok = run_text(script, directed, &result, &error);
    checks_run++;
    if (ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but run succeeded\n", name);
        go_result_free(&result);
    }
    check_message(name, expected, &error);
    go_buffer_free(&error);
}

static void check_error(const char *name, const char *script, const char *expected)
{
    check_error_variant(name, script, false, expected);
}

static void check_error_bytes(const char *name, const char *script, size_t script_len,
                              bool directed, const char *expected, size_t expected_len)
{
    go_result result;
    go_buffer error;
    go_buffer_init(&error);
    bool ok = run_bytes(script, script_len, directed, &result, &error);
    checks_run++;
    if (ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but run succeeded\n", name);
        go_result_free(&result);
    }
    check_bytes(name, expected, expected_len, error.data == NULL ? "" : error.data,
                error.length);
    go_buffer_free(&error);
}

static bool add_edge_ok(go_graph *graph, const char *from, const char *to, int64_t weight)
{
    go_buffer message;
    go_buffer_init(&message);
    bool ok = go_graph_add_edge(graph, slice_of(from), slice_of(to), weight, &message);
    go_buffer_free(&message);
    return ok;
}

/* -- helpers and buffers ------------------------------------------------- */

static void helper_checks(void)
{
    go_buffer buffer;
    go_buffer_init(&buffer);
    check("buffer append", go_buffer_append(&buffer, "abc"));
    check_string("buffer text", "abc", buffer_text(&buffer));
    check("buffer append n keeps NUL", go_buffer_append_n(&buffer, "x\0y", 3));
    check_size("buffer length with NUL", 6, buffer.length);
    check_bytes("buffer bytes with NUL", "abcx\0y", 6, buffer.data, buffer.length);
    check("buffer append char", go_buffer_append_char(&buffer, '!'));
    check("buffer append size", go_buffer_append_size(&buffer, 1234));
    check_string("buffer tail", "1234", buffer.data + 7);
    check("buffer append i64", go_buffer_append_char(&buffer, ' ') && go_buffer_append_i64(&buffer, 9223372036854775807LL));
    check_string("buffer i64 tail", "9223372036854775807", buffer.data + 12);
    go_buffer_free(&buffer);
    check("buffer freed is empty", buffer.data == NULL && buffer.length == 0);

    check("slice compare ascii", go_slice_compare(slice_of("a"), slice_of("b")) < 0);
    check("slice compare prefix", go_slice_compare(slice_of("ab"), slice_of("abc")) < 0);
    check("slice compare equal", go_slice_compare(slice_of("abc"), slice_of("abc")) == 0);
    check("slice compare utf8 order", go_slice_compare(slice_of("안녕"), slice_of("👋")) < 0);
    check("slice compare e000 below emoji", go_slice_compare(slice_of("\xEE\x80\x80"), slice_of("👋")) < 0);
    check("slice equal with NUL", go_slice_equal(slice_n("a\0b", 3), slice_n("a\0b", 3)));
    check("slice not equal with NUL", !go_slice_equal(slice_n("a\0b", 3), slice_n("a\0c", 3)));

    uint32_t cp = 0;
    check_size("decode ascii", 1, go_decode_utf8("A", 1, 0, &cp));
    check_size("decode 2-byte", 2, go_decode_utf8("\xC3\xA9", 2, 0, &cp));
    check_int64("decode 2-byte cp", 0xE9, (int64_t)cp);
    check_size("decode 3-byte", 3, go_decode_utf8("\xEC\x95\x88", 3, 0, &cp));
    check_int64("decode 3-byte cp", 0xC548, (int64_t)cp);
    check_size("decode 4-byte", 4, go_decode_utf8("\xF0\x9F\x91\x8B", 4, 0, &cp));
    check_int64("decode 4-byte cp", 0x1F44B, (int64_t)cp);
}

/* -- binary min-heap ----------------------------------------------------- */

static void heap_checks(void)
{
    go_min_heap heap;
    go_min_heap_init(&heap);
    check("heap starts empty", heap.count == 0);
    go_heap_entry out;
    check("pop empty heap returns false", !go_min_heap_pop(&heap, &out));

    check("push first", go_min_heap_push(&heap, 5, 1));
    check("push second", go_min_heap_push(&heap, 2, 3));
    check("push third", go_min_heap_push(&heap, 2, 1));
    check("push fourth", go_min_heap_push(&heap, 7, 0));
    check("push fifth", go_min_heap_push(&heap, 1, 4));
    check_size("heap count after pushes", 5, heap.count);

    int64_t expected_dist[5] = {1, 2, 2, 5, 7};
    size_t expected_vertex[5] = {4, 1, 3, 1, 0};
    bool order_ok = true;
    for (int index = 0; index < 5; index++) {
        if (!go_min_heap_pop(&heap, &out) || out.distance != expected_dist[index]
            || out.vertex != expected_vertex[index]) {
            order_ok = false;
        }
    }
    check("heap pops by distance then index", order_ok);
    check("heap empty after popping all", heap.count == 0);

    for (int value = 30; value > 0; value--) {
        check("reverse push", go_min_heap_push(&heap, value, (size_t)value));
    }
    int64_t previous = -1;
    bool ascending = true;
    while (heap.count > 0) {
        go_min_heap_pop(&heap, &out);
        if (out.distance <= previous) {
            ascending = false;
        }
        previous = out.distance;
    }
    check("heap reverse insertion pops ascending", ascending);
    go_min_heap_free(&heap);
}

/* -- graph basics -------------------------------------------------------- */

static void check_vertex_names(const char *name, go_graph *graph, const char *expected)
{
    go_name_list list;
    go_name_list_init(&list);
    bool ok = go_graph_collect_names(graph, &list);
    go_buffer out;
    go_buffer_init(&out);
    if (ok) {
        ok = go_append_name_list(&out, &list);
    }
    check_string(name, expected, ok ? buffer_text(&out) : "(failed)");
    go_buffer_free(&out);
    go_name_list_free(&list);
}

static void graph_basics_checks(void)
{
    go_graph graph;
    go_graph_init(&graph, false);
    go_buffer message;
    go_buffer_init(&message);

    check_size("empty vertex count", 0, graph.vertex_count);
    check_size("empty edge count", 0, graph.edge_count);
    check("empty query true", go_graph_query_empty(&graph));
    check_size("empty lookups after query", 1, graph.lookups);
    go_buffer out;
    go_buffer_init(&out);
    check("empty components", go_graph_components(&graph, &out, &message)
          && strcmp(buffer_text(&out), "[]") == 0);
    check_size("components counts traversal", 1, graph.traversals);
    go_buffer_free(&out);

    check("addVertex b", go_graph_add_vertex(&graph, slice_of("b"), &message));
    check("addVertex a", go_graph_add_vertex(&graph, slice_of("a"), &message));
    check_size("vertex count after adds", 2, graph.vertex_count);
    check_size("adds counter", 2, graph.adds);
    check_vertex_names("vertex names sorted", &graph, "[a, b]");
    check("duplicate addVertex fails", !go_graph_add_vertex(&graph, slice_of("a"), &message));
    check_string("duplicate message", "vertex 'a' already exists.", buffer_text(&message));
    check_size("duplicate does not bump adds", 2, graph.adds);

    check("addEdge auto-creates vertices",
          add_edge_ok(&graph, "c", "d", 3));
    check_size("auto vertices", 4, graph.vertex_count);
    check_size("auto edge count", 1, graph.edge_count);
    check_size("auto adds counter", 3, graph.adds);
    size_t degree = 0;
    check("degree c", go_graph_degree(&graph, slice_of("c"), &degree, &message) && degree == 1);
    check("degree d", go_graph_degree(&graph, slice_of("d"), &degree, &message) && degree == 1);
    check("hasEdge c d", go_graph_has_edge(&graph, slice_of("c"), slice_of("d")));
    check("hasEdge d c (undirected)", go_graph_has_edge(&graph, slice_of("d"), slice_of("c")));
    check("hasEdge missing vertex false", !go_graph_has_edge(&graph, slice_of("c"), slice_of("z")));

    go_buffer_init(&out);
    check("neighbors c", go_graph_neighbors(&graph, slice_of("c"), &out, &message)
          && strcmp(buffer_text(&out), "[d(3)]") == 0);
    go_buffer_free(&out);
    go_buffer_init(&out);
    check("neighbors missing vertex fails",
          !go_graph_neighbors(&graph, slice_of("ghost"), &out, &message));
    check_string("neighbors missing message", "vertex 'ghost' not found.", buffer_text(&message));
    go_buffer_free(&out);
    check("degree missing vertex fails",
          !go_graph_degree(&graph, slice_of("ghost"), &degree, &message));
    check_string("degree missing message", "vertex 'ghost' not found.", buffer_text(&message));

    /* replace weight */
    check("replace weight", add_edge_ok(&graph, "c", "d", 9));
    check_size("replace keeps edge count", 1, graph.edge_count);
    check_size("replace bumps adds", 4, graph.adds);
    go_buffer_init(&out);
    if (go_graph_neighbors(&graph, slice_of("c"), &out, &message)) {
        check_string("neighbors weight replaced", "[d(9)]", buffer_text(&out));
    } else {
        check("neighbors weight replaced (failed)", false);
    }
    go_buffer_free(&out);

    /* self loop */
    check("self loop rejected", !go_graph_add_edge(&graph, slice_of("a"), slice_of("a"), 1, &message));
    check_string("self loop message", "self-loop on 'a' is not allowed.", buffer_text(&message));

    /* remove edge */
    check("remove edge", go_graph_remove_edge(&graph, slice_of("c"), slice_of("d"), &message));
    check("after remove hasEdge false", !go_graph_has_edge(&graph, slice_of("c"), slice_of("d")));
    check("after remove reverse false", !go_graph_has_edge(&graph, slice_of("d"), slice_of("c")));
    check_size("edge count after remove", 0, graph.edge_count);
    check_size("removes counter", 1, graph.removes);
    check("remove missing fails", !go_graph_remove_edge(&graph, slice_of("c"), slice_of("d"), &message));
    check_string("remove missing message", "edge 'c' -> 'd' not found.", buffer_text(&message));
    check("remove missing vertex fails", !go_graph_remove_edge(&graph, slice_of("z"), slice_of("c"), &message));
    check_string("remove missing vertex message", "edge 'z' -> 'c' not found.", buffer_text(&message));

    /* sorted neighbors across unicode */
    go_graph_free(&graph);
    go_graph_init(&graph, false);
    check("edge m emoji", add_edge_ok(&graph, "m", "👋", 1));
    check("edge m b", add_edge_ok(&graph, "m", "b", 2));
    check("edge m korean", add_edge_ok(&graph, "m", "안녕", 3));
    check("edge m e000", add_edge_ok(&graph, "m", "\xEE\x80\x80", 4));
    check("edge m a", add_edge_ok(&graph, "m", "a", 5));
    go_buffer_init(&out);
    check("neighbors unicode order", go_graph_neighbors(&graph, slice_of("m"), &out, &message));
    check_string("neighbors unicode sorted", "[a(5), b(2), 안녕(3), \xEE\x80\x80(4), 👋(1)]",
                 buffer_text(&out));
    go_buffer_free(&out);

    /* NUL in names */
    go_graph_free(&graph);
    go_graph_init(&graph, false);
    check("NUL addEdge", go_graph_add_edge(&graph, slice_of("안녕"), slice_n("a\0b", 3), 2, &message));
    check("NUL addEdge emoji", go_graph_add_edge(&graph, slice_of("👋"), slice_n("a\0b", 3), 3, &message));
    {
        go_name_list list;
        go_name_list_init(&list);
        go_buffer names_out;
        go_buffer_init(&names_out);
        check("NUL names collected", go_graph_collect_names(&graph, &list)
              && go_append_name_list(&names_out, &list));
        const char nul_names_expected[] = "[a\0b, 안녕, 👋]";
        check_bytes("NUL vertex names sorted", nul_names_expected,
                    sizeof nul_names_expected - 1, buffer_text(&names_out), names_out.length);
        go_buffer_free(&names_out);
        go_name_list_free(&list);
    }
    check("NUL hasEdge", go_graph_has_edge(&graph, slice_of("안녕"), slice_n("a\0b", 3)));
    go_buffer_init(&out);
    check("NUL neighbors", go_graph_neighbors(&graph, slice_n("a\0b", 3), &out, &message));
    check_string("NUL neighbors order", "[안녕(2), 👋(3)]", buffer_text(&out));
    go_buffer_free(&out);

    /* dump */
    go_graph_free(&graph);
    go_graph_init(&graph, false);
    check("dump addVertex z", go_graph_add_vertex(&graph, slice_of("z"), &message));
    check("dump edge b a", add_edge_ok(&graph, "b", "a", 2));
    check("dump edge b c", add_edge_ok(&graph, "b", "c", 1));
    go_buffer_init(&out);
    check("dump lines", go_graph_dump_lines(&graph, &out));
    check_string("dump text", "a: [b(2)]\nb: [a(2), c(1)]\nc: [b(1)]\nz: []\n", buffer_text(&out));
    go_buffer_free(&out);

    /* peaks-independent counters and clear */
    size_t lookups_before = graph.lookups;
    check_size("query vertices", 4, go_graph_query_vertices(&graph));
    check_size("query edges", 2, go_graph_query_edges(&graph));
    check("query empty false", !go_graph_query_empty(&graph));
    check_size("query lookups +3", lookups_before + 3, graph.lookups);

    go_graph_free(&graph);
    go_buffer_free(&message);
}

static void directed_checks(void)
{
    go_graph graph;
    go_graph_init(&graph, true);
    go_buffer message;
    go_buffer_init(&message);
    go_buffer out;
    go_buffer_init(&out);

    check("directed edge a->b", add_edge_ok(&graph, "a", "b", 4));
    check("directed hasEdge a b", go_graph_has_edge(&graph, slice_of("a"), slice_of("b")));
    check("directed hasEdge b a false", !go_graph_has_edge(&graph, slice_of("b"), slice_of("a")));
    check("directed neighbors a", go_graph_neighbors(&graph, slice_of("a"), &out, &message));
    check_string("directed neighbors a text", "[b(4)]", buffer_text(&out));
    out.length = 0;
    if (out.data != NULL) {
        out.data[0] = '\0';
    }
    check("directed neighbors b", go_graph_neighbors(&graph, slice_of("b"), &out, &message));
    check_string("directed neighbors b text", "[]", buffer_text(&out));
    size_t degree = 99;
    check("directed degree a", go_graph_degree(&graph, slice_of("a"), &degree, &message) && degree == 1);
    check("directed degree b", go_graph_degree(&graph, slice_of("b"), &degree, &message) && degree == 0);
    check_size("directed edge count", 1, graph.edge_count);

    check("reverse arc separate", add_edge_ok(&graph, "b", "a", 7));
    check_size("two directed arcs", 2, graph.edge_count);
    check("remove directed edge", go_graph_remove_edge(&graph, slice_of("a"), slice_of("b"), &message));
    check("forward gone", !go_graph_has_edge(&graph, slice_of("a"), slice_of("b")));
    check("reverse stays", go_graph_has_edge(&graph, slice_of("b"), slice_of("a")));
    check_size("directed edge count after remove", 1, graph.edge_count);

    check("replace directed weight", add_edge_ok(&graph, "b", "a", 9));
    check_size("replace keeps directed edge count", 1, graph.edge_count);
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    go_graph_init(&graph, true);
    go_buffer_init(&message);
    check("dump directed a b", add_edge_ok(&graph, "a", "b", 1));
    check("dump directed a c", add_edge_ok(&graph, "a", "c", 2));
    go_buffer_init(&out);
    check("dump directed lines", go_graph_dump_lines(&graph, &out));
    check_string("dump directed text", "a: [b(1), c(2)]\nb: []\nc: []\n", buffer_text(&out));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);
}

/* -- traversals ---------------------------------------------------------- */

static void traversal_graph(go_graph *graph)
{
    go_graph_init(graph, false);
    go_buffer message;
    go_buffer_init(&message);
    add_edge_ok(graph, "a", "b", 1);
    add_edge_ok(graph, "a", "c", 1);
    add_edge_ok(graph, "b", "d", 1);
    add_edge_ok(graph, "c", "d", 1);
    add_edge_ok(graph, "c", "e", 1);
    add_edge_ok(graph, "d", "f", 1);
    add_edge_ok(graph, "e", "f", 1);
    go_graph_add_vertex(graph, slice_of("x"), &message);
    go_buffer_free(&message);
}

static void traversal_checks(void)
{
    go_graph graph;
    traversal_graph(&graph);
    go_buffer message;
    go_buffer_init(&message);
    go_buffer out;
    go_buffer_init(&out);

    check("bfs a", go_graph_bfs(&graph, slice_of("a"), &out, &message));
    check_string("bfs a text", "[a, b, c, d, e, f]", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("bfs d", go_graph_bfs(&graph, slice_of("d"), &out, &message));
    check_string("bfs d text", "[d, b, c, f, a, e]", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("bfs x", go_graph_bfs(&graph, slice_of("x"), &out, &message));
    check_string("bfs x text", "[x]", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("dfs a", go_graph_dfs(&graph, slice_of("a"), &out, &message));
    check_string("dfs a text", "[a, b, d, f, e, c]", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("dfs x", go_graph_dfs(&graph, slice_of("x"), &out, &message));
    check_string("dfs x text", "[x]", buffer_text(&out));
    check("missing bfs start fails", !go_graph_bfs(&graph, slice_of("ghost"), &out, &message));
    check_string("missing bfs start message", "vertex 'ghost' not found.", buffer_text(&message));
    check("missing dfs start fails", !go_graph_dfs(&graph, slice_of("ghost"), &out, &message));
    check_string("missing dfs start message2", "vertex 'ghost' not found.", buffer_text(&message));

    bool result = false;
    check("connected a f", go_graph_connected(&graph, slice_of("a"), slice_of("f"), &result, &message) && result);
    check("connected f a", go_graph_connected(&graph, slice_of("f"), slice_of("a"), &result, &message) && result);
    check("connected a a", go_graph_connected(&graph, slice_of("a"), slice_of("a"), &result, &message) && result);
    check("connected a x false", go_graph_connected(&graph, slice_of("a"), slice_of("x"), &result, &message) && !result);
    check("connected x x", go_graph_connected(&graph, slice_of("x"), slice_of("x"), &result, &message) && result);
    check("connected missing first", !go_graph_connected(&graph, slice_of("ghost"), slice_of("a"), &result, &message));
    check_string("connected missing first message", "vertex 'ghost' not found.", buffer_text(&message));
    check("connected missing second", !go_graph_connected(&graph, slice_of("a"), slice_of("ghost"), &result, &message));
    check_string("connected missing second message", "vertex 'ghost' not found.", buffer_text(&message));
    check("connected missing both reports first", !go_graph_connected(&graph, slice_of("u"), slice_of("v"), &result, &message));
    check_string("connected missing both message", "vertex 'u' not found.", buffer_text(&message));

    out.length = 0;
    out.data[0] = '\0';
    check("components", go_graph_components(&graph, &out, &message));
    check_string("components text", "[[a, b, c, d, e, f], [x]]", buffer_text(&out));

    check_size("traversals counter", 16, graph.traversals);
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* dfs marks when pushed on a cycle */
    go_graph_init(&graph, false);
    go_buffer_init(&message);
    add_edge_ok(&graph, "a", "b", 1);
    add_edge_ok(&graph, "b", "c", 1);
    add_edge_ok(&graph, "c", "a", 1);
    add_edge_ok(&graph, "c", "d", 1);
    go_buffer_init(&out);
    check("dfs cycle", go_graph_dfs(&graph, slice_of("a"), &out, &message));
    check_string("dfs cycle text", "[a, b, c, d]", buffer_text(&out));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* directed bfs/dfs follow arcs */
    go_graph_init(&graph, true);
    go_buffer_init(&message);
    add_edge_ok(&graph, "a", "b", 1);
    add_edge_ok(&graph, "a", "c", 1);
    add_edge_ok(&graph, "c", "d", 1);
    add_edge_ok(&graph, "b", "e", 1);
    go_buffer_init(&out);
    check("directed bfs", go_graph_bfs(&graph, slice_of("a"), &out, &message));
    check_string("directed bfs text", "[a, b, c, e, d]", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("directed dfs", go_graph_dfs(&graph, slice_of("a"), &out, &message));
    check_string("directed dfs text", "[a, b, e, c, d]", buffer_text(&out));
    check("directed connected c a false", go_graph_connected(&graph, slice_of("c"), slice_of("a"), &result, &message) && !result);
    check("directed connected a c true", go_graph_connected(&graph, slice_of("a"), slice_of("c"), &result, &message) && result);
    out.length = 0;
    out.data[0] = '\0';
    check("directed weak components", go_graph_components(&graph, &out, &message));
    check_string("directed weak components text", "[[a, b, c, d, e]]", buffer_text(&out));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* components: directed weak, multiple groups, isolated */
    go_graph_init(&graph, true);
    go_buffer_init(&message);
    add_edge_ok(&graph, "a", "b", 1);
    add_edge_ok(&graph, "b", "c", 1);
    add_edge_ok(&graph, "d", "c", 1);
    add_edge_ok(&graph, "e", "f", 1);
    go_graph_add_vertex(&graph, slice_of("g"), &message);
    go_buffer_init(&out);
    check("weak components multiple", go_graph_components(&graph, &out, &message));
    check_string("weak components text", "[[a, b, c, d], [e, f], [g]]", buffer_text(&out));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    go_graph_init(&graph, false);
    go_buffer_init(&message);
    go_graph_add_vertex(&graph, slice_of("c"), &message);
    go_graph_add_vertex(&graph, slice_of("a"), &message);
    go_graph_add_vertex(&graph, slice_of("b"), &message);
    go_buffer_init(&out);
    check("isolated components", go_graph_components(&graph, &out, &message));
    check_string("isolated components text", "[[a], [b], [c]]", buffer_text(&out));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);
}

/* -- Dijkstra ------------------------------------------------------------ */

static void clrs_graph(go_graph *graph, bool directed)
{
    go_graph_init(graph, directed);
    add_edge_ok(graph, "a", "b", 4);
    add_edge_ok(graph, "a", "c", 1);
    add_edge_ok(graph, "b", "c", 2);
    add_edge_ok(graph, "b", "d", 5);
    add_edge_ok(graph, "c", "d", 8);
    add_edge_ok(graph, "c", "e", 10);
    add_edge_ok(graph, "d", "e", 2);
    add_edge_ok(graph, "d", "f", 6);
    add_edge_ok(graph, "e", "f", 3);
}

static void dijkstra_checks(void)
{
    go_graph graph;
    go_buffer message;
    go_buffer_init(&message);
    go_buffer out;
    go_buffer_init(&out);

    clrs_graph(&graph, false);
    check("distances undirected", go_graph_distances(&graph, slice_of("a"), &out, &message));
    check_string("distances undirected text", "[a=0, b=3, c=1, d=8, e=10, f=13]", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("shortest path a f", go_graph_shortest_path(&graph, slice_of("a"), slice_of("f"), &out, &message));
    check_string("shortest path a f text", "[a, c, b, d, e, f] = 13", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("shortest path f a", go_graph_shortest_path(&graph, slice_of("f"), slice_of("a"), &out, &message));
    check_string("shortest path f a text", "[f, e, d, b, c, a] = 13", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("shortest path a a", go_graph_shortest_path(&graph, slice_of("a"), slice_of("a"), &out, &message));
    check_string("shortest path a a text", "[a] = 0", buffer_text(&out));
    check("missing distances start", !go_graph_distances(&graph, slice_of("ghost"), &out, &message));
    check_string("missing distances message", "vertex 'ghost' not found.", buffer_text(&message));
    check("missing shortest start", !go_graph_shortest_path(&graph, slice_of("ghost"), slice_of("a"), &out, &message));
    check_string("missing shortest start message", "vertex 'ghost' not found.", buffer_text(&message));
    check("missing shortest end", !go_graph_shortest_path(&graph, slice_of("a"), slice_of("ghost"), &out, &message));
    check_string("missing shortest end message", "vertex 'ghost' not found.", buffer_text(&message));
    go_graph_add_vertex(&graph, slice_of("z"), &message);
    check("unreachable shortest", !go_graph_shortest_path(&graph, slice_of("a"), slice_of("z"), &out, &message));
    check_string("unreachable message", "no path from 'a' to 'z'.", buffer_text(&message));
    out.length = 0;
    out.data[0] = '\0';
    check("distances with isolated", go_graph_distances(&graph, slice_of("a"), &out, &message));
    check_string("distances with inf", "[a=0, b=3, c=1, d=8, e=10, f=13, z=inf]", buffer_text(&out));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* directed distances and path */
    clrs_graph(&graph, true);
    go_buffer_init(&message);
    go_buffer_init(&out);
    check("distances directed c", go_graph_distances(&graph, slice_of("c"), &out, &message));
    check_string("distances directed c text", "[a=inf, b=inf, c=0, d=8, e=10, f=13]", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("shortest directed a f", go_graph_shortest_path(&graph, slice_of("a"), slice_of("f"), &out, &message));
    check_string("shortest directed a f text", "[a, c, e, f] = 14", buffer_text(&out));
    check("directed unreachable f a", !go_graph_shortest_path(&graph, slice_of("f"), slice_of("a"), &out, &message));
    check_string("directed unreachable message", "no path from 'f' to 'a'.", buffer_text(&message));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* zero weights */
    go_graph_init(&graph, true);
    go_buffer_init(&message);
    add_edge_ok(&graph, "a", "b", 0);
    add_edge_ok(&graph, "b", "c", 0);
    add_edge_ok(&graph, "a", "c", 5);
    go_buffer_init(&out);
    check("zero weight distances", go_graph_distances(&graph, slice_of("a"), &out, &message));
    check_string("zero weight distances text", "[a=0, b=0, c=0]", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("zero weight path", go_graph_shortest_path(&graph, slice_of("a"), slice_of("c"), &out, &message));
    check_string("zero weight path text", "[a, b, c] = 0", buffer_text(&out));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* tie break by vertex name */
    go_graph_init(&graph, true);
    go_buffer_init(&message);
    add_edge_ok(&graph, "a", "b", 1);
    add_edge_ok(&graph, "a", "c", 1);
    add_edge_ok(&graph, "b", "d", 1);
    add_edge_ok(&graph, "c", "d", 1);
    go_buffer_init(&out);
    check("tie break a-d", go_graph_shortest_path(&graph, slice_of("a"), slice_of("d"), &out, &message));
    check_string("tie break text", "[a, b, d] = 2", buffer_text(&out));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* counters */
    go_graph_init(&graph, true);
    go_buffer_init(&message);
    add_edge_ok(&graph, "a", "b", 2);
    add_edge_ok(&graph, "a", "c", 5);
    add_edge_ok(&graph, "b", "c", 1);
    go_buffer_init(&out);
    check("counter distances", go_graph_distances(&graph, slice_of("a"), &out, &message));
    check_size("dijkstra runs", 1, graph.dijkstra_runs);
    check_size("relaxations", 3, graph.relaxations);
    check_size("heap pushes", 4, graph.heap_pushes);
    check_size("heap pops", 4, graph.heap_pops);
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* stale heap entry counts in pops */
    go_graph_init(&graph, true);
    go_buffer_init(&message);
    add_edge_ok(&graph, "a", "b", 10);
    add_edge_ok(&graph, "a", "c", 1);
    add_edge_ok(&graph, "c", "b", 1);
    go_buffer_init(&out);
    check("stale path", go_graph_shortest_path(&graph, slice_of("a"), slice_of("b"), &out, &message));
    check_string("stale path text", "[a, c, b] = 2", buffer_text(&out));
    check_size("stale pushes", 4, graph.heap_pushes);
    check_size("stale pops", 4, graph.heap_pops);
    check_size("stale relaxations", 3, graph.relaxations);
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* overflow */
    go_graph_init(&graph, true);
    go_buffer_init(&message);
    add_edge_ok(&graph, "a", "b", GO_MAX_WEIGHT);
    add_edge_ok(&graph, "b", "c", 1);
    go_buffer_init(&out);
    check("overflow fails", !go_graph_distances(&graph, slice_of("a"), &out, &message));
    check_string("overflow message", "distance overflow on edge 'b' -> 'c'.", buffer_text(&message));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* exactly max allowed */
    go_graph_init(&graph, true);
    go_buffer_init(&message);
    add_edge_ok(&graph, "a", "b", GO_MAX_WEIGHT - 1);
    add_edge_ok(&graph, "b", "c", 1);
    go_buffer_init(&out);
    check("max allowed distances", go_graph_distances(&graph, slice_of("a"), &out, &message));
    check_string("max allowed text", "[a=0, b=9223372036854775806, c=9223372036854775807]",
                 buffer_text(&out));
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* 300-vertex chain stress */
    go_graph_init(&graph, false);
    go_buffer_init(&message);
    char from[16];
    char to[16];
    bool chain_ok = true;
    for (int index = 0; index < 299; index++) {
        snprintf(from, sizeof from, "v%03d", index);
        snprintf(to, sizeof to, "v%03d", index + 1);
        if (!add_edge_ok(&graph, from, to, 2)) {
            chain_ok = false;
        }
    }
    check("chain built", chain_ok);
    go_buffer_init(&out);
    check("chain distances", go_graph_distances(&graph, slice_of("v000"), &out, &message));
    check("chain last distance ends 598", strstr(buffer_text(&out), "v299=598]") != NULL);
    out.length = 0;
    out.data[0] = '\0';
    check("chain path", go_graph_shortest_path(&graph, slice_of("v000"), slice_of("v299"), &out, &message));
    check("chain path total", strstr(buffer_text(&out), " = 598") != NULL);
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);

    /* 1000-vertex directed chain, iterative dfs/bfs */
    go_graph_init(&graph, true);
    go_buffer_init(&message);
    for (int index = 0; index < 1000; index++) {
        snprintf(from, sizeof from, "n%04d", index);
        snprintf(to, sizeof to, "n%04d", index + 1);
        add_edge_ok(&graph, from, to, 1);
    }
    go_buffer_init(&out);
    check("deep bfs", go_graph_bfs(&graph, slice_of("n0000"), &out, &message));
    size_t commas = 0;
    for (size_t index = 0; index < out.length; index++) {
        if (out.data[index] == ',') {
            commas++;
        }
    }
    check_size("deep bfs comma count", 1000, commas);
    out.length = 0;
    out.data[0] = '\0';
    check("deep dfs", go_graph_dfs(&graph, slice_of("n0000"), &out, &message));
    commas = 0;
    for (size_t index = 0; index < out.length; index++) {
        if (out.data[index] == ',') {
            commas++;
        }
    }
    check_size("deep dfs comma count", 1000, commas);
    go_buffer_free(&out);
    go_buffer_free(&message);
    go_graph_free(&graph);
}

/* -- source decoding ----------------------------------------------------- */

static void source_checks(void)
{
    go_source source;
    go_buffer error;
    go_buffer_init(&error);

    check("source ascii", go_source_from_bytes((const unsigned char *)"addEdge a b 1\n", 14, "a",
                                               &source, &error));
    check_size("source line count", 1, source.line_count);
    check_bytes("source line", "addEdge a b 1", 13, source.lines[0].ptr, source.lines[0].len);
    go_source_free(&source);

    const unsigned char bom[] = {0xEF, 0xBB, 0xBF, 'v', 'e', 'r', 't', 'i', 'c', 'e', 's'};
    check("source BOM dropped", go_source_from_bytes(bom, sizeof bom, "a", &source, &error));
    check_bytes("source BOM line", "vertices", 8, source.lines[0].ptr, source.lines[0].len);
    go_source_free(&source);

    const unsigned char double_bom[] = {0xEF, 0xBB, 0xBF, 0xEF, 0xBB, 0xBF, 'v'};
    check("source drops only one BOM", go_source_from_bytes(double_bom, sizeof double_bom, "a",
                                                            &source, &error));
    check_size("double BOM line length", 4, source.lines[0].len);
    check_bytes("double BOM starts with BOM", "\xEF\xBB\xBFv", 4, source.lines[0].ptr,
                source.lines[0].len);
    go_source_free(&source);

    const unsigned char bad[] = {'a', 'b', 'c', 0xFF, 'd'};
    check("invalid UTF-8 rejected", !go_source_from_bytes(bad, sizeof bad, "script.graph",
                                                          &source, &error));
    check_message("invalid UTF-8 message", "'script.graph' is not valid UTF-8 (byte offset 3).",
                  &error);

    const unsigned char korean_bad[] = {0xEC, 0x95, 0x88, 0x80};
    check("invalid UTF-8 after Korean", !go_source_from_bytes(korean_bad, sizeof korean_bad, "s",
                                                              &source, &error));
    check_message("invalid UTF-8 Korean offset", "'s' is not valid UTF-8 (byte offset 3).", &error);

    const unsigned char overlong[] = {0xC0, 0xAF};
    check("overlong rejected", !go_source_from_bytes(overlong, sizeof overlong, "s", &source, &error));
    const unsigned char surrogate[] = {0xED, 0xA0, 0x80};
    check("surrogate rejected", !go_source_from_bytes(surrogate, sizeof surrogate, "s", &source, &error));
    const unsigned char too_large[] = {0xF5, 0x80, 0x80, 0x80};
    check("too large rejected", !go_source_from_bytes(too_large, sizeof too_large, "s", &source, &error));
    const unsigned char truncated[] = {'a', 'b', 0xE2, 0x82};
    check("truncated rejected", !go_source_from_bytes(truncated, sizeof truncated, "s", &source, &error));
    check_message("truncated offset", "'s' is not valid UTF-8 (byte offset 2).", &error);

    const unsigned char lf[] = "a\nb\n";
    check("split LF", go_source_from_bytes(lf, 4, "s", &source, &error));
    check_size("split LF count", 2, source.line_count);
    check_bytes("split LF first", "a", 1, source.lines[0].ptr, source.lines[0].len);
    check_bytes("split LF second", "b", 1, source.lines[1].ptr, source.lines[1].len);
    go_source_free(&source);

    const unsigned char crlf[] = "a\r\nb";
    check("split CRLF", go_source_from_bytes(crlf, 4, "s", &source, &error));
    check_size("split CRLF count", 2, source.line_count);
    check_bytes("split CRLF first", "a", 1, source.lines[0].ptr, source.lines[0].len);
    check_bytes("split CRLF second", "b", 1, source.lines[1].ptr, source.lines[1].len);
    go_source_free(&source);

    const unsigned char bare_cr[] = "a\rb\r";
    check("split bare CR", go_source_from_bytes(bare_cr, 4, "s", &source, &error));
    check_size("split bare CR count", 2, source.line_count);
    check_bytes("split bare CR first", "a", 1, source.lines[0].ptr, source.lines[0].len);
    check_bytes("split bare CR second", "b", 1, source.lines[1].ptr, source.lines[1].len);
    go_source_free(&source);

    const unsigned char mixed[] = "a\nb\r\nc\rd";
    check("split mixed", go_source_from_bytes(mixed, 8, "s", &source, &error));
    check_size("split mixed count", 4, source.line_count);
    check_bytes("split mixed last", "d", 1, source.lines[3].ptr, source.lines[3].len);
    go_source_free(&source);

    check("split empty", go_source_from_bytes((const unsigned char *)"", 0, "s", &source, &error));
    check_size("split empty count", 0, source.line_count);
    go_source_free(&source);

    check("split newline only", go_source_from_bytes((const unsigned char *)"\n", 1, "s", &source, &error));
    check_size("split newline only count", 1, source.line_count);
    check_size("split newline only length", 0, source.lines[0].len);
    go_source_free(&source);

    go_buffer_free(&error);
}

/* -- parser -------------------------------------------------------------- */

static void parser_checks(void)
{
    go_source source;
    go_program program;
    go_buffer error;
    go_buffer_init(&error);

    /* parseLine is exercised through go_parse_source on one-line scripts. */
    const char *script = "# comment\n\n  addEdge a b 4\naddVertex c\nconnected a c\ndump\n";
    check("parse source", go_source_from_bytes((const unsigned char *)script, strlen(script),
                                               "s.graph", &source, &error));
    check("parse program", go_parse_source(&source, &program, &error));
    check_size("program op count", 4, program.count);
    check("op 0 kind addEdge", program.ops[0].kind == GO_ADD_EDGE);
    check_size("op 0 line", 3, program.ops[0].line);
    check_size("op 0 column", 3, program.ops[0].column);
    check_size("op 0 args", 2, program.ops[0].arg_count);
    check_bytes("op 0 arg 0", "a", 1, program.ops[0].args[0].ptr, program.ops[0].args[0].len);
    check_bytes("op 0 arg 1", "b", 1, program.ops[0].args[1].ptr, program.ops[0].args[1].len);
    check_int64("op 0 weight", 4, program.ops[0].weight);
    check("op 1 kind addVertex", program.ops[1].kind == GO_ADD_VERTEX);
    check("op 2 kind connected", program.ops[2].kind == GO_CONNECTED);
    check_size("op 2 args", 2, program.ops[2].arg_count);
    check("op 3 kind dump", program.ops[3].kind == GO_DUMP);
    go_program_free(&program);
    go_source_free(&source);

    /* every command kind parses with the right arity */
    struct {
        const char *line;
        go_op_kind kind;
        size_t args;
    } commands[] = {
        {"addVertex v", GO_ADD_VERTEX, 1},
        {"addEdge u v 1", GO_ADD_EDGE, 2},
        {"removeEdge u v", GO_REMOVE_EDGE, 2},
        {"hasEdge u v", GO_HAS_EDGE, 2},
        {"neighbors v", GO_NEIGHBORS, 1},
        {"degree v", GO_DEGREE, 1},
        {"vertices", GO_VERTICES, 0},
        {"edges", GO_EDGES, 0},
        {"empty", GO_EMPTY, 0},
        {"clear", GO_CLEAR, 0},
        {"bfs v", GO_BFS, 1},
        {"dfs v", GO_DFS, 1},
        {"connected u v", GO_CONNECTED, 2},
        {"components", GO_COMPONENTS, 0},
        {"distances v", GO_DISTANCES, 1},
        {"shortestPath u v", GO_SHORTEST_PATH, 2},
        {"dump", GO_DUMP, 0},
    };
    bool all_commands = true;
    for (size_t index = 0; index < sizeof commands / sizeof commands[0]; index++) {
        char line[64];
        snprintf(line, sizeof line, "%s\n", commands[index].line);
        go_source one;
        if (!go_source_from_bytes((const unsigned char *)line, strlen(line), "s", &one, &error)
            || !go_parse_source(&one, &program, &error)) {
            all_commands = false;
            go_source_free(&one);
            continue;
        }
        if (program.count != 1 || program.ops[0].kind != commands[index].kind
            || program.ops[0].arg_count != commands[index].args) {
            all_commands = false;
        }
        go_program_free(&program);
        go_source_free(&one);
    }
    check("all commands parse", all_commands);

    /* weight parsing */
    struct {
        const char *line;
        int64_t weight;
    } weights[] = {
        {"addEdge a b 0", 0},
        {"addEdge a b 0007", 7},
        {"addEdge a b 9007199254740993", 9007199254740993LL},
        {"addEdge a b 9223372036854775807", 9223372036854775807LL},
    };
    bool weights_ok = true;
    for (size_t index = 0; index < sizeof weights / sizeof weights[0]; index++) {
        char line[128];
        snprintf(line, sizeof line, "%s\n", weights[index].line);
        go_source one;
        if (!go_source_from_bytes((const unsigned char *)line, strlen(line), "s", &one, &error)
            || !go_parse_source(&one, &program, &error)
            || program.count != 1 || program.ops[0].weight != weights[index].weight) {
            weights_ok = false;
        }
        go_program_free(&program);
        go_source_free(&one);
    }
    check("weight parsing values", weights_ok);

    /* invalid weights */
    struct {
        const char *line;
        const char *message;
    } bad_weights[] = {
        {"addEdge a b -1\n", "s: line 1, column 13: invalid weight '-1': expected a non-negative integer."},
        {"addEdge a b +5\n", "s: line 1, column 13: invalid weight '+5': expected a non-negative integer."},
        {"addEdge a b abc\n", "s: line 1, column 13: invalid weight 'abc': expected a non-negative integer."},
        {"addEdge a b 1.5\n", "s: line 1, column 13: invalid weight '1.5': expected a non-negative integer."},
        {"addEdge a b 1e3\n", "s: line 1, column 13: invalid weight '1e3': expected a non-negative integer."},
        {"addEdge a b 9223372036854775808\n",
         "s: line 1, column 13: invalid weight '9223372036854775808': exceeds 9223372036854775807."},
        {"addEdge a b 99999999999999999999\n",
         "s: line 1, column 13: invalid weight '99999999999999999999': exceeds 9223372036854775807."},
        {"addEdge 안녕 b abc\n",
         "s: line 1, column 14: invalid weight 'abc': expected a non-negative integer."},
        {"  addEdge a b 9223372036854775808\n",
         "s: line 1, column 15: invalid weight '9223372036854775808': exceeds 9223372036854775807."},
    };
    bool bad_ok = true;
    for (size_t index = 0; index < sizeof bad_weights / sizeof bad_weights[0]; index++) {
        go_source one;
        if (go_source_from_bytes((const unsigned char *)bad_weights[index].line,
                                 strlen(bad_weights[index].line), "s", &one, &error)) {
            if (go_parse_source(&one, &program, &error)) {
                bad_ok = false;
                go_program_free(&program);
            } else if (strcmp(buffer_text(&error), bad_weights[index].message) != 0) {
                fprintf(stderr, "  bad weight mismatch: got <%s>\n", buffer_text(&error));
                bad_ok = false;
            }
            go_source_free(&one);
        }
    }
    check("invalid weights rejected with positions", bad_ok);

    /* syntax errors */
    struct {
        const char *line;
        const char *message;
    } bad_lines[] = {
        {"frobnicate a\n", "s: line 1, column 1: unknown command 'frobnicate'."},
        {" \t안녕 x\n", "s: line 1, column 3: unknown command '안녕'."},
        {"  addVertex\n", "s: line 1, column 12: addVertex requires an argument."},
        {"addEdge\n", "s: line 1, column 8: addEdge requires 3 arguments."},
        {"addEdge a\n", "s: line 1, column 8: addEdge requires 3 arguments."},
        {"addEdge a b\n", "s: line 1, column 8: addEdge requires 3 arguments."},
        {"hasEdge a\n", "s: line 1, column 8: hasEdge requires 2 arguments."},
        {"shortestPath a\n", "s: line 1, column 13: shortestPath requires 2 arguments."},
        {"connected cat dog bird\n", "s: line 1, column 19: unexpected argument 'bird'."},
        {"addEdge a b nope c\n", "s: line 1, column 18: unexpected argument 'c'."},
        {"vertices 안녕\n", "s: line 1, column 10: unexpected argument '안녕'."},
        {"empty true\n", "s: line 1, column 7: unexpected argument 'true'."},
    };
    bool bad_lines_ok = true;
    for (size_t index = 0; index < sizeof bad_lines / sizeof bad_lines[0]; index++) {
        go_source one;
        if (go_source_from_bytes((const unsigned char *)bad_lines[index].line,
                                 strlen(bad_lines[index].line), "s", &one, &error)) {
            if (go_parse_source(&one, &program, &error)) {
                bad_lines_ok = false;
                go_program_free(&program);
            } else if (strcmp(buffer_text(&error), bad_lines[index].message) != 0) {
                fprintf(stderr, "  bad line mismatch: got <%s>\n", buffer_text(&error));
                bad_lines_ok = false;
            }
            go_source_free(&one);
        }
    }
    check("syntax errors rejected with positions", bad_lines_ok);

    /* comments, blank lines, inline hash, tabs */
    const char *comments = "\n   \n\t\t\n  # comment\n#\n\t# x\naddVertex a#b\naddVertex -1\n";
    check("comments source", go_source_from_bytes((const unsigned char *)comments, strlen(comments),
                                                  "s", &source, &error));
    check("comments parse", go_parse_source(&source, &program, &error));
    check_size("comments op count", 2, program.count);
    check_bytes("inline hash token", "a#b", 3, program.ops[0].args[0].ptr, program.ops[0].args[0].len);
    check_bytes("negative-looking vertex token", "-1", 2, program.ops[1].args[0].ptr,
                program.ops[1].args[0].len);
    go_program_free(&program);
    go_source_free(&source);

    /* first error stops parse */
    const char *two_errors = "addVertex a\nbogus\naddVertex b\noops\n";
    check("two errors source", go_source_from_bytes((const unsigned char *)two_errors,
                                                    strlen(two_errors), "s", &source, &error));
    check("two errors fail", !go_parse_source(&source, &program, &error));
    check_string("first error wins", "s: line 2, column 1: unknown command 'bogus'.",
                 buffer_text(&error));
    go_source_free(&source);

    /* empty script */
    check("empty source", go_source_from_bytes((const unsigned char *)"", 0, "s", &source, &error));
    check("empty parse", go_parse_source(&source, &program, &error));
    check_size("empty program", 0, program.count);
    go_program_free(&program);
    go_source_free(&source);

    go_buffer_free(&error);
}

/* -- engine -------------------------------------------------------------- */

static void engine_checks(void)
{
    const char *basic_script =
        "addVertex a\naddEdge a b 4\naddEdge a c 1\naddEdge b c 2\n"
        "neighbors a\ndegree c\nvertices\nedges\nhasEdge a c\nhasEdge c a\n"
        "bfs a\ndfs a\nconnected b c\ncomponents\ndistances a\nshortestPath a c\ndump\n";
    const char *basic_expected =
        "[b(4), c(1)]\n2\n3\n3\ntrue\ntrue\n[a, b, c]\n[a, b, c]\ntrue\n[[a, b, c]]\n"
        "[a=0, b=3, c=1]\n[a, c] = 1\na: [b(4), c(1)]\nb: [a(4), c(2)]\nc: [a(1), b(2)]\n";
    check_run("basic script output", basic_script, basic_expected);

    go_result result;
    go_buffer error;
    go_buffer_init(&error);
    check("basic run for counters", run_text(basic_script, false, &result, &error));
    check("variant undirected", !result.directed);
    check_size("result vertices", 3, result.vertices);
    check_size("result peak vertices", 3, result.peak_vertices);
    check_size("result edges", 3, result.edges);
    check_size("result peak edges", 3, result.peak_edges);
    check_size("result operations", 17, result.operations);
    check_size("result adds", 4, result.adds);
    check_size("result removes", 0, result.removes);
    check_size("result lookups", 6, result.lookups);
    check_size("result traversals", 4, result.traversals);
    check_size("result dijkstra runs", 2, result.dijkstra_runs);
    check_size("result relaxations", 12, result.relaxations);
    check_size("result heap pushes", 8, result.heap_pushes);
    check_size("result heap pops", 8, result.heap_pops);
    go_result_free(&result);

    check_run("empty graph queries", "empty\nvertices\nedges\ncomponents\ndump\n", "true\n0\n0\n[]\n");

    check_run("clear and reuse",
              "addEdge a b 1\nvertices\nclear\nvertices\nedges\nempty\naddEdge x y 2\nvertices\n",
              "2\n0\n0\ntrue\n2\n");

    check_run("unicode names output",
              "addEdge 안녕 👋 5\naddEdge 안녕 가 2\nneighbors 안녕\nbfs 안녕\n"
              "shortestPath 가 👋\ndump\n",
              "[가(2), 👋(5)]\n[안녕, 가, 👋]\n[가, 안녕, 👋] = 7\n"
              "가: [안녕(2)]\n안녕: [가(2), 👋(5)]\n👋: [안녕(5)]\n");

    /* NUL in vertex name survives output */
    const char nul_script[] = "addEdge a\0b c 1\nneighbors a\0b\ndump\n";
    const char nul_expected[] = "[c(1)]\na\0b: [c(1)]\nc: [a\0b(1)]\n";
    check("NUL script run", run_bytes(nul_script, sizeof nul_script - 1, false, &result, &error));
    check_bytes("NUL output", nul_expected, sizeof nul_expected - 1,
                buffer_text(&result.output), result.output.length);
    go_result_free(&result);

    /* directed output differs */
    check_run_variant("directed output",
                      "addEdge a b 4\naddEdge c a 1\nhasEdge a b\nhasEdge b a\nneighbors a\n"
                      "degree a\nbfs a\ncomponents\ndistances a\n",
                      true,
                      "true\nfalse\n[b(4)]\n1\n[a, b]\n[[a, b, c]]\n[a=0, b=4, c=inf]\n");
    check_run("undirected same script hasEdge b a",
              "addEdge a b 4\nhasEdge b a\n", "true\n");

    /* peaks keep maximum */
    check("peak run", run_text("addEdge a b 1\naddEdge b c 1\naddEdge c d 1\nremoveEdge b c\n"
                               "clear\naddEdge x y 2\n",
                               false, &result, &error));
    check_size("peak vertices", 4, result.peak_vertices);
    check_size("final vertices", 2, result.vertices);
    check_size("peak edges", 3, result.peak_edges);
    check_size("final edges", 1, result.edges);
    check_size("peak adds", 4, result.adds);
    check_size("peak removes", 1, result.removes);
    check_size("peak operations", 6, result.operations);
    go_result_free(&result);

    check_run("removeEdge lowers edges", "addEdge a b 1\nremoveEdge b a\nedges\nvertices\n",
              "0\n2\n");
    check_run_variant("directed peak",
                      "addEdge a b 1\naddEdge b a 2\naddEdge a c 3\nremoveEdge a b\nedges\n",
                      true, "2\n");
    check_run("zero weight distances", "addEdge a b 0\naddEdge b c 0\ndistances a\nshortestPath a c\n",
              "[a=0, b=0, c=0]\n[a, b, c] = 0\n");
    check_run("disconnected distances", "addEdge a b 2\naddVertex z\ndistances a\n",
              "[a=0, b=2, z=inf]\n");

    /* runtime errors */
    check_error("duplicate vertex", "addVertex a\n  addVertex a\n",
                "<test>: line 2, column 3: vertex 'a' already exists.");
    check_error("self loop", "addEdge a a 1\n",
                "<test>: line 1, column 1: self-loop on 'a' is not allowed.");
    check_error("remove missing edge", "addEdge a b 1\nremoveEdge b c\n",
                "<test>: line 2, column 1: edge 'b' -> 'c' not found.");
    check_error("remove missing edge empty graph", "removeEdge x y\n",
                "<test>: line 1, column 1: edge 'x' -> 'y' not found.");
    check_error("neighbors missing", "neighbors ghost\n",
                "<test>: line 1, column 1: vertex 'ghost' not found.");
    check_error("degree missing", "degree ghost\n",
                "<test>: line 1, column 1: vertex 'ghost' not found.");
    check_error("bfs missing", "bfs ghost\n",
                "<test>: line 1, column 1: vertex 'ghost' not found.");
    check_error("dfs missing", "dfs ghost\n",
                "<test>: line 1, column 1: vertex 'ghost' not found.");
    check_error("distances missing", "distances ghost\n",
                "<test>: line 1, column 1: vertex 'ghost' not found.");
    check_error("connected missing second", "addVertex a\nconnected a b\n",
                "<test>: line 2, column 1: vertex 'b' not found.");
    check_error("connected missing first", "addVertex a\nconnected b a\n",
                "<test>: line 2, column 1: vertex 'b' not found.");
    check_error("shortest missing end", "addVertex a\nshortestPath a b\n",
                "<test>: line 2, column 1: vertex 'b' not found.");
    check_error("unreachable shortest", "addEdge a b 1\naddVertex z\nshortestPath a z\n",
                "<test>: line 3, column 1: no path from 'a' to 'z'.");
    check_error_variant("directed unreachable", "addEdge a b 1\nshortestPath b a\n", true,
                        "<test>: line 2, column 1: no path from 'b' to 'a'.");
    check_error_variant("overflow with position",
                        "addEdge a b 9223372036854775807\naddEdge b c 1\n  distances a\n", true,
                        "<test>: line 3, column 3: distance overflow on edge 'b' -> 'c'.");
    check_error("runtime error with leading blanks", "\t  removeEdge a b\n",
                "<test>: line 1, column 4: edge 'a' -> 'b' not found.");
    check_error("unicode name in error", "neighbors 안녕\n",
                "<test>: line 1, column 1: vertex '안녕' not found.");

    /* syntax error wins over earlier runtime failure */
    check_error("syntax beats runtime", "neighbors ghost\naddEdge a b -1\n",
                "<test>: line 2, column 13: invalid weight '-1': expected a non-negative integer.");

    /* NUL in error message */
    const char nul_error_script[] = "neighbors a\0b\n";
    const char nul_error_expected[] = "<test>: line 1, column 1: vertex 'a\0b' not found.";
    check_error_bytes("NUL in error message", nul_error_script, sizeof nul_error_script - 1,
                      false, nul_error_expected, sizeof nul_error_expected - 1);

    go_buffer_free(&error);
}

/* -- reports ------------------------------------------------------------- */

static void report_checks(void)
{
    go_buffer out;
    go_buffer_init(&out);
    check("jsonQuote quotes", go_json_quote(&out, "a\"b\\c", 5));
    check_string("jsonQuote escaped", "\"a\\\"b\\\\c\"", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("jsonQuote controls", go_json_quote(&out, "\n\r\t\b\f\x01\x1f", 7));
    check_string("jsonQuote controls text", "\"\\n\\r\\t\\b\\f\\u0001\\u001f\"", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("jsonQuote NUL", go_json_quote(&out, "a\0b", 3));
    check_string("jsonQuote NUL text", "\"a\\u0000b\"", buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("jsonQuote unicode", go_json_quote(&out, "안녕 👋", strlen("안녕 👋")));
    check_string("jsonQuote unicode text", "\"안녕 👋\"", buffer_text(&out));
    go_buffer_free(&out);

    go_result result;
    go_buffer error;
    go_buffer_init(&error);
    check("report run", run_text("addEdge b a 2\naddVertex c\nvertices\nbfs a\n", false,
                                 &result, &error));
    go_buffer_init(&out);
    check("render stats", go_render_stats(&result, &out));
    const char *expected_stats =
        "variant               undirected\n"
        "vertices              3\n"
        "peakVertices          3\n"
        "edges                 1\n"
        "peakEdges             1\n"
        "operations            4\n"
        "adds                  2\n"
        "removes               0\n"
        "lookups               1\n"
        "traversals            1\n"
        "dijkstraRuns          0\n"
        "relaxations           0\n"
        "heapPushes            0\n"
        "heapPops              0\n"
        "vertexNames           [a, b, c]\n";
    check_string("stats text", expected_stats, buffer_text(&out));
    out.length = 0;
    out.data[0] = '\0';
    check("render json", go_render_json(&result, &out));
    const char *expected_json =
        "{\n"
        "  \"variant\": \"undirected\",\n"
        "  \"vertices\": 3,\n"
        "  \"peakVertices\": 3,\n"
        "  \"edges\": 1,\n"
        "  \"peakEdges\": 1,\n"
        "  \"operations\": 4,\n"
        "  \"adds\": 2,\n"
        "  \"removes\": 0,\n"
        "  \"lookups\": 1,\n"
        "  \"traversals\": 1,\n"
        "  \"dijkstraRuns\": 0,\n"
        "  \"relaxations\": 0,\n"
        "  \"heapPushes\": 0,\n"
        "  \"heapPops\": 0,\n"
        "  \"vertexNames\": [\"a\", \"b\", \"c\"]\n"
        "}\n";
    check_string("json text", expected_json, buffer_text(&out));
    go_buffer_free(&out);
    go_result_free(&result);

    /* JSON key order and values */
    check("report run 2", run_text("addEdge a b 3\nshortestPath a b\n", false, &result, &error));
    go_buffer_init(&out);
    check("render json 2", go_render_json(&result, &out));
    const char *expected_json2 =
        "{\n"
        "  \"variant\": \"undirected\",\n"
        "  \"vertices\": 2,\n"
        "  \"peakVertices\": 2,\n"
        "  \"edges\": 1,\n"
        "  \"peakEdges\": 1,\n"
        "  \"operations\": 2,\n"
        "  \"adds\": 1,\n"
        "  \"removes\": 0,\n"
        "  \"lookups\": 0,\n"
        "  \"traversals\": 0,\n"
        "  \"dijkstraRuns\": 1,\n"
        "  \"relaxations\": 2,\n"
        "  \"heapPushes\": 2,\n"
        "  \"heapPops\": 2,\n"
        "  \"vertexNames\": [\"a\", \"b\"]\n"
        "}\n";
    check_string("json text 2", expected_json2, buffer_text(&out));
    go_buffer_free(&out);
    go_result_free(&result);

    /* directed variant and empty names */
    check("report run 3", run_text("", true, &result, &error));
    go_buffer_init(&out);
    check("render stats 3", go_render_stats(&result, &out));
    check("directed stats row", strstr(buffer_text(&out), "variant               directed\n") != NULL);
    check("empty vertexNames row", strstr(buffer_text(&out), "vertexNames           []\n") != NULL);
    out.length = 0;
    out.data[0] = '\0';
    check("render json 3", go_render_json(&result, &out));
    check("directed json row", strstr(buffer_text(&out), "  \"variant\": \"directed\",\n") != NULL);
    check("empty json names", strstr(buffer_text(&out), "  \"vertexNames\": []\n") != NULL);
    go_buffer_free(&out);
    go_result_free(&result);

    /* non-ASCII names stay readable, control characters escaped */
    check("report run 4", run_text("addVertex 안녕\naddVertex 👋\n", false, &result, &error));
    go_buffer_init(&out);
    check("render json 4", go_render_json(&result, &out));
    check("readable unicode json", strstr(buffer_text(&out), "\"vertexNames\": [\"안녕\", \"👋\"]") != NULL);
    go_buffer_free(&out);
    go_result_free(&result);

    check("report run 5", run_text("addVertex a\001b\n", false, &result, &error));
    go_buffer_init(&out);
    check("render json 5", go_render_json(&result, &out));
    check("escaped control in json", strstr(buffer_text(&out), "a\\u0001b") != NULL);
    go_buffer_free(&out);
    go_result_free(&result);

    check("report run 6", run_text("addEdge a b 1\naddEdge 안녕 \"q\" 2\nvertices\n", false,
                                   &result, &error));
    go_buffer_init(&out);
    check("render json 6", go_render_json(&result, &out));
    check("quoted unicode names json",
          strstr(buffer_text(&out), "\"vertexNames\": [\"\\\"q\\\"\", \"a\", \"b\", \"안녕\"]") != NULL);
    go_buffer_free(&out);
    go_result_free(&result);

    go_buffer_free(&error);
}

int main(void)
{
    helper_checks();
    heap_checks();
    graph_basics_checks();
    directed_checks();
    traversal_checks();
    dijkstra_checks();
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
