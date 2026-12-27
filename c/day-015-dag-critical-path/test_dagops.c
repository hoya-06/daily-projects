/*
 * Day 15 — tests for strict UTF-8 decoding, line splitting, parsing, the
 * binary min-heap, the DAG, Kahn's algorithm, the forward/backward DP
 * passes, the critical path, the engine and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "dagops.h"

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

static size_t lines_in(const du_buffer *buffer)
{
    size_t count = 0;
    if (buffer->data != NULL) {
        for (size_t index = 0; index < buffer->length; index++) {
            if (buffer->data[index] == '\n') {
                count++;
            }
        }
    }
    return count;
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

/* -- helpers, heap and name lists ----------------------------------------- */

static void helper_checks(void)
{
    du_buffer buffer;
    du_buffer_init(&buffer);
    check("buffer starts empty", buffer.length == 0 && buffer.data == NULL);
    check("append text", du_buffer_append(&buffer, "ab"));
    check("append char", du_buffer_append_char(&buffer, 'c'));
    check("append size", du_buffer_append_size(&buffer, 12345));
    check("append i64", du_buffer_append_i64(&buffer, 42));
    check_string("buffer text", "abc1234542", buffer_text(&buffer));
    du_buffer_free(&buffer);

    check("slice compare less", du_slice_compare(slice_of("a"), slice_of("b")) < 0);
    check("slice compare greater", du_slice_compare(slice_of("b"), slice_of("a")) > 0);
    check("slice compare equal", du_slice_compare(slice_of("abc"), slice_of("abc")) == 0);
    check("slice compare prefix", du_slice_compare(slice_of("ab"), slice_of("abc")) < 0);
    check("slice compare code point order",
          du_slice_compare(slice_of("가"), slice_of("\xee\x80\x80")) < 0);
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
    check_string("json quote escapes text", "\"a\\\"b\\\\c\\n\\t\\b\\f\"",
                 buffer_text(&quoted));
    buffer_reset(&quoted);
    const char control[] = {0x01, 0x1f};
    check("json quote control", du_json_quote(&quoted, control, 2));
    check_string("json quote control text", "\"\\u0001\\u001f\"", buffer_text(&quoted));
    buffer_reset(&quoted);
    check("json quote non ascii", du_json_quote(&quoted, "가", strlen("가")));
    check_string("json quote non ascii text", "\"가\"", buffer_text(&quoted));
    du_buffer_free(&quoted);

    /* Name list basics. */
    du_name_list list;
    du_name_list_init(&list);
    check("name list starts empty", list.count == 0);
    du_slice names[3] = {slice_of("a"), slice_of("가"), slice_n("x\0y", 3)};
    check("name list set", du_name_list_set(&list, names, 3));
    check_size("name list count", 3, list.count);
    du_buffer list_out;
    du_buffer_init(&list_out);
    check("name list append", du_name_list_append(&list_out, &list));
    {
        static const char expected_list[] = "[a, 가, x\0y]";
        check_bytes("name list append bytes", expected_list, sizeof expected_list - 1,
                    list_out.data, list_out.length);
    }
    buffer_reset(&list_out);
    check("name list json", du_name_list_append_json(&list_out, &list));
    check_string("name list json text", "[\"a\", \"가\", \"x\\u0000y\"]",
                 buffer_text(&list_out));
    du_buffer_free(&list_out);
    du_name_list_free(&list);
}

static void heap_checks(void)
{
    du_index_heap heap;
    du_index_heap_init(&heap);
    check("heap starts empty", heap.count == 0);
    check_size("heap pushes zero", 0, heap.pushes);
    check("heap pop on empty fails", !du_index_heap_pop(&heap, NULL));

    check("heap push 3", du_index_heap_push(&heap, 3));
    check_size("heap comparisons after first push", 0, heap.comparisons);
    check("heap push 1", du_index_heap_push(&heap, 1));
    check_size("heap comparisons after sift up", 1, heap.comparisons);
    check("heap push 2", du_index_heap_push(&heap, 2));
    check_size("heap comparisons after no move", 2, heap.comparisons);
    check_size("heap root is 1", 1, heap.items[0]);
    check_size("heap left is 3", 3, heap.items[1]);
    check_size("heap right is 2", 2, heap.items[2]);

    size_t popped = 99;
    check("heap pop", du_index_heap_pop(&heap, &popped));
    check_size("heap pop returns 1", 1, popped);
    check_size("heap comparisons after sift down", 3, heap.comparisons);
    check("heap pop 2", du_index_heap_pop(&heap, &popped));
    check_size("heap pop returns 2", 2, popped);
    check("heap pop 3", du_index_heap_pop(&heap, &popped));
    check_size("heap pop returns 3", 3, popped);
    check("heap empty after pops", heap.count == 0);
    check_size("heap pushes counted", 3, heap.pushes);
    check_size("heap pops counted", 3, heap.pops);
    du_index_heap_free(&heap);

    /* Order under mixed pushes. */
    du_index_heap_init(&heap);
    size_t values[] = {5, 1, 3, 0, 9, 2};
    for (size_t index = 0; index < 6; index++) {
        check("heap push mixed", du_index_heap_push(&heap, values[index]));
    }
    size_t expected[] = {0, 1, 2, 3, 5, 9};
    bool sorted = true;
    for (size_t index = 0; index < 6; index++) {
        size_t out = 99;
        du_index_heap_pop(&heap, &out);
        if (out != expected[index]) {
            sorted = false;
        }
    }
    check("heap pops in ascending order", sorted);
    du_index_heap_free(&heap);

    /* Sift-down picks the smaller child. */
    du_index_heap_init(&heap);
    du_index_heap_push(&heap, 0);
    du_index_heap_push(&heap, 7);
    du_index_heap_push(&heap, 3);
    du_index_heap_push(&heap, 9);
    du_index_heap_push(&heap, 8);
    size_t out = 99;
    du_index_heap_pop(&heap, &out);
    check_size("heap sift-down pops 0", 0, out);
    check_size("heap sift-down root is 3", 3, heap.items[0]);
    du_index_heap_free(&heap);
}

/* -- graph state ------------------------------------------------------------- */

static void graph_state_checks(void)
{
    du_dag_graph graph;
    du_dag_init(&graph);
    check_size("empty vertex count", 0, graph.vertex_count);
    check_size("empty edge count", 0, graph.edge_count);
    check("no duration initially", !graph.has_duration);
    check("no order initially", !graph.has_order);
    check("no critical path initially", !graph.has_critical_path);
    check_size("empty adds", 0, graph.adds);
    check_size("empty topo runs", 0, graph.topo_runs);
    check_size("empty schedule runs", 0, graph.schedule_runs);
    check_size("empty critical runs", 0, graph.critical_runs);
    check_size("empty heap pushes", 0, graph.heap_pushes);
    check_size("empty heap pops", 0, graph.heap_pops);
    check_size("empty comparisons", 0, graph.comparisons);
    check_size("empty edges examined", 0, graph.edges_examined);

    du_buffer message;
    du_buffer_init(&message);
    check("add z", du_dag_add_vertex(&graph, slice_of("z"), &message));
    check("add m", du_dag_add_vertex(&graph, slice_of("m"), &message));
    check("add a", du_dag_add_vertex(&graph, slice_of("a"), &message));
    check_size("three vertices", 3, graph.vertex_count);
    check_size("adds counter", 3, graph.adds);
    check_string("vertices sorted: a", "a", graph.vertices[0].name);
    check_string("vertices sorted: m", "m", graph.vertices[1].name);
    check_string("vertices sorted: z", "z", graph.vertices[2].name);

    check("duplicate vertex rejected", !du_dag_add_vertex(&graph, slice_of("m"), &message));
    check_message("duplicate message", "vertex 'm' already exists.", &message);
    check_size("vertex count unchanged", 3, graph.vertex_count);

    check("addEdge first endpoint missing", !du_dag_add_edge(&graph, slice_of("x"), slice_of("y"),
                                                             1, &message));
    check_message("first endpoint message", "vertex 'x' does not exist.", &message);
    check("addEdge second endpoint missing", !du_dag_add_edge(&graph, slice_of("a"), slice_of("y"),
                                                              1, &message));
    check_message("second endpoint message", "vertex 'y' does not exist.", &message);
    check("addEdge first endpoint wins", !du_dag_add_edge(&graph, slice_of("b"), slice_of("a"),
                                                          1, &message));
    check_message("first endpoint wins message", "vertex 'b' does not exist.", &message);
    check("self-loop rejected", !du_dag_add_edge(&graph, slice_of("a"), slice_of("a"), 1,
                                                 &message));
    check_message("self-loop message", "self-loop on 'a' is not allowed.", &message);
    check("self-loop missing vertex first",
          !du_dag_add_edge(&graph, slice_of("q"), slice_of("q"), 1, &message));
    check_message("self-loop missing message", "vertex 'q' does not exist.", &message);
    check_size("no edges after failures", 0, graph.edge_count);

    check("addEdge a z 5", du_dag_add_edge(&graph, slice_of("a"), slice_of("z"), 5, &message));
    check("addEdge a m 2", du_dag_add_edge(&graph, slice_of("a"), slice_of("m"), 2, &message));
    check("parallel edge a z 0", du_dag_add_edge(&graph, slice_of("a"), slice_of("z"), 0,
                                                 &message));
    check_size("three edges", 3, graph.edge_count);
    check_size("adds count includes edges", 6, graph.adds);

    du_buffer out;
    du_buffer_init(&out);
    check("dump returns true", du_dag_dump_lines(&graph, &out));
    check_string("dump text", "a: [z(5), m(2), z(0)]\nm: []\nz: []\n", buffer_text(&out));
    buffer_reset(&out);

    /* Unicode and NUL vertex names. */
    du_dag_graph unicode;
    du_dag_init(&unicode);
    check("unicode add emoji", du_dag_add_vertex(&unicode, slice_of("\xf0\x9f\x91\x8b"),
                                                 &message));
    check("unicode add U+E000", du_dag_add_vertex(&unicode, slice_of("\xee\x80\x80"), &message));
    check("unicode add korean", du_dag_add_vertex(&unicode, slice_of("가"), &message));
    check("unicode order a-emoji-e000",
          du_slice_compare(slice_of("\xee\x80\x80"),
                           slice_of("\xf0\x9f\x91\x8b")) < 0
              && du_slice_compare(slice_of("가"), slice_of("\xee\x80\x80")) < 0);
    check("unicode dump order", du_dag_dump_lines(&unicode, &out));
    check_string("unicode dump text", "가: []\n\xee\x80\x80: []\n\xf0\x9f\x91\x8b: []\n",
                 buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&unicode);

    du_dag_graph nul_graph;
    du_dag_init(&nul_graph);
    check("nul add a\\0b", du_dag_add_vertex(&nul_graph, slice_n("a\0b", 3), &message));
    check("nul add c", du_dag_add_vertex(&nul_graph, slice_of("c"), &message));
    check("nul addEdge", du_dag_add_edge(&nul_graph, slice_n("a\0b", 3), slice_of("c"), 2,
                                         &message));
    check("nul dump", du_dag_dump_lines(&nul_graph, &out));
    {
        static const char expected_nul_dump[] = "a\0b: [c(2)]\nc: []\n";
        check_bytes("nul dump bytes", expected_nul_dump, sizeof expected_nul_dump - 1,
                    out.data, out.length);
    }
    buffer_reset(&out);
    check("nul duplicate message", !du_dag_add_vertex(&nul_graph, slice_n("a\0b", 3), &message));
    {
        static const char expected_nul_dup[] = "vertex 'a\0b' already exists.";
        check_bytes("nul duplicate bytes", expected_nul_dup, sizeof expected_nul_dup - 1,
                    message.data, message.length);
    }
    du_dag_free(&nul_graph);

    du_buffer_free(&out);
    du_buffer_free(&message);
    du_dag_free(&graph);
}

/* -- toposort ----------------------------------------------------------------- */

static void toposort_checks(void)
{
    du_dag_graph graph;
    du_buffer out;
    du_buffer message;
    du_buffer_init(&out);
    du_buffer_init(&message);

    du_dag_init(&graph);
    check("toposort empty", du_dag_toposort(&graph, &out, &message));
    check_string("toposort empty text", "[]\n", buffer_text(&out));
    check_size("topo runs counted", 1, graph.topo_runs);
    check_size("empty topo heap pushes", 0, graph.heap_pushes);
    buffer_reset(&out);
    du_dag_free(&graph);

    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    check("toposort single", du_dag_toposort(&graph, &out, &message));
    check_string("toposort single text", "[a]\n", buffer_text(&out));
    check_size("single heap pushes", 1, graph.heap_pushes);
    check_size("single heap pops", 1, graph.heap_pops);
    check_size("single comparisons", 0, graph.comparisons);
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Diamond with hand-checked counters. */
    du_dag_init(&graph);
    const char *vertices[] = {"a", "b", "c", "d"};
    for (size_t i = 0; i < 4; i++) {
        du_dag_add_vertex(&graph, slice_of(vertices[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 1, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("c"), 1, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("d"), 1, &message);
    du_dag_add_edge(&graph, slice_of("c"), slice_of("d"), 1, &message);
    check("toposort diamond", du_dag_toposort(&graph, &out, &message));
    check_string("toposort diamond text", "[a, b, c, d]\n", buffer_text(&out));
    check_size("diamond pushes", 4, graph.heap_pushes);
    check_size("diamond pops", 4, graph.heap_pops);
    check_size("diamond comparisons", 1, graph.comparisons);
    check_size("diamond edges examined", 8, graph.edges_examined);
    check("topo does not set duration", !graph.has_duration);
    check("topo does not set critical path", !graph.has_critical_path);
    check("topo sets order", graph.has_order && graph.last_order.count == 4);
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Chain added backwards. */
    du_dag_init(&graph);
    const char *backwards[] = {"d", "c", "b", "a"};
    for (size_t i = 0; i < 4; i++) {
        du_dag_add_vertex(&graph, slice_of(backwards[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("c"), slice_of("d"), 1, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("c"), 1, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 1, &message);
    check("toposort chain", du_dag_toposort(&graph, &out, &message));
    check_string("toposort chain text", "[a, b, c, d]\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Ready tie-break with a growing ready set. */
    du_dag_init(&graph);
    const char *tie_names[] = {"a", "b", "c", "d", "e", "f"};
    for (size_t i = 0; i < 6; i++) {
        du_dag_add_vertex(&graph, slice_of(tie_names[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("a"), slice_of("f"), 1, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("d"), 1, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("e"), 1, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("c"), 1, &message);
    check("toposort heap grows", du_dag_toposort(&graph, &out, &message));
    check_string("toposort heap grows text", "[a, b, c, d, e, f]\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Parallel edges counting in in-degree. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_vertex(&graph, slice_of("c"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 1, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 2, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("c"), 3, &message);
    check("toposort parallel", du_dag_toposort(&graph, &out, &message));
    check_string("toposort parallel text", "[a, b, c]\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Cycles. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 1, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("a"), 1, &message);
    check("toposort cycle rejected", !du_dag_toposort(&graph, &out, &message));
    check_message("two vertex cycle message", "cycle detected: [a, b].", &message);
    check_size("topo runs counted on failure", 1, graph.topo_runs);
    check("failed toposort writes nothing", out.length == 0);
    du_dag_free(&graph);

    du_dag_init(&graph);
    const char *cycle_names[] = {"a", "b", "c", "d"};
    for (size_t i = 0; i < 4; i++) {
        du_dag_add_vertex(&graph, slice_of(cycle_names[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 1, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("c"), 1, &message);
    du_dag_add_edge(&graph, slice_of("c"), slice_of("b"), 1, &message);
    du_dag_add_edge(&graph, slice_of("c"), slice_of("d"), 1, &message);
    check("toposort cycle with tail rejected", !du_dag_toposort(&graph, &out, &message));
    check_message("cycle with tail message", "cycle detected: [b, c, d].", &message);
    du_dag_free(&graph);

    /* Cycle keeps the previous lastOrder. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 1, &message);
    check("ok toposort before cycle", du_dag_toposort(&graph, &out, &message));
    buffer_reset(&out);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("a"), 1, &message);
    check("cycle after ok rejected", !du_dag_toposort(&graph, &out, &message));
    check("cycle keeps last order", graph.has_order && graph.last_order.count == 2);
    du_dag_free(&graph);

    du_buffer_free(&out);
    du_buffer_free(&message);
}

/* -- schedule ----------------------------------------------------------------- */

static void schedule_checks(void)
{
    du_dag_graph graph;
    du_buffer out;
    du_buffer message;
    du_buffer_init(&out);
    du_buffer_init(&message);

    du_dag_init(&graph);
    check("schedule empty", du_dag_schedule(&graph, &out, &message));
    check("schedule empty prints nothing", out.length == 0);
    check("schedule empty sets duration zero", graph.has_duration && graph.last_duration == 0);
    check("schedule empty sets order", graph.has_order && graph.last_order.count == 0);
    check_size("schedule runs counted", 1, graph.schedule_runs);
    du_dag_free(&graph);

    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    check("schedule single", du_dag_schedule(&graph, &out, &message));
    check_string("schedule single text", "a: earliest=0, latest=0, slack=0\n",
                 buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Project diamond. */
    du_dag_init(&graph);
    const char *names[] = {"plan", "design", "backend", "frontend", "test"};
    for (size_t i = 0; i < 5; i++) {
        du_dag_add_vertex(&graph, slice_of(names[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("plan"), slice_of("design"), 3, &message);
    du_dag_add_edge(&graph, slice_of("design"), slice_of("backend"), 5, &message);
    du_dag_add_edge(&graph, slice_of("design"), slice_of("frontend"), 4, &message);
    du_dag_add_edge(&graph, slice_of("backend"), slice_of("test"), 4, &message);
    du_dag_add_edge(&graph, slice_of("frontend"), slice_of("test"), 3, &message);
    check("schedule project", du_dag_schedule(&graph, &out, &message));
    check_string("schedule project text",
                 "plan: earliest=0, latest=0, slack=0\n"
                 "design: earliest=3, latest=3, slack=0\n"
                 "backend: earliest=8, latest=8, slack=0\n"
                 "frontend: earliest=7, latest=9, slack=2\n"
                 "test: earliest=12, latest=12, slack=0\n",
                 buffer_text(&out));
    check_i64("project duration", 12, graph.last_duration);
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Disconnected components share the project duration. */
    du_dag_init(&graph);
    const char *dc_names[] = {"a", "b", "c", "d"};
    for (size_t i = 0; i < 4; i++) {
        du_dag_add_vertex(&graph, slice_of(dc_names[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 5, &message);
    du_dag_add_edge(&graph, slice_of("c"), slice_of("d"), 2, &message);
    check("schedule disconnected", du_dag_schedule(&graph, &out, &message));
    check_string("schedule disconnected text",
                 "a: earliest=0, latest=0, slack=0\n"
                 "b: earliest=5, latest=5, slack=0\n"
                 "c: earliest=0, latest=3, slack=3\n"
                 "d: earliest=2, latest=5, slack=3\n",
                 buffer_text(&out));
    check_i64("disconnected duration", 5, graph.last_duration);
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Zero weights. */
    du_dag_init(&graph);
    for (size_t i = 0; i < 4; i++) {
        du_dag_add_vertex(&graph, slice_of(dc_names[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 0, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("c"), 0, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("d"), 0, &message);
    du_dag_add_edge(&graph, slice_of("c"), slice_of("d"), 0, &message);
    check("schedule zero weights", du_dag_schedule(&graph, &out, &message));
    check_string("schedule zero weights text",
                 "a: earliest=0, latest=0, slack=0\n"
                 "b: earliest=0, latest=0, slack=0\n"
                 "c: earliest=0, latest=0, slack=0\n"
                 "d: earliest=0, latest=0, slack=0\n",
                 buffer_text(&out));
    check_i64("zero duration", 0, graph.last_duration);
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Parallel edges: the maximum drives earliest. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 3, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 7, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 5, &message);
    check("schedule parallel", du_dag_schedule(&graph, &out, &message));
    check_string("schedule parallel text",
                 "a: earliest=0, latest=0, slack=0\n"
                 "b: earliest=7, latest=7, slack=0\n",
                 buffer_text(&out));
    check_i64("parallel duration", 7, graph.last_duration);
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Maximum weight boundary and overflow. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), DU_MAX_WEIGHT, &message);
    check("schedule maximum", du_dag_schedule(&graph, &out, &message));
    check_string("schedule maximum text",
                 "a: earliest=0, latest=0, slack=0\n"
                 "b: earliest=9223372036854775807, latest=9223372036854775807, slack=0\n",
                 buffer_text(&out));
    check_i64("maximum duration", DU_MAX_WEIGHT, graph.last_duration);
    buffer_reset(&out);
    du_dag_free(&graph);

    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_vertex(&graph, slice_of("c"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), DU_MAX_WEIGHT, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("c"), 1, &message);
    check("toposort before overflow", du_dag_toposort(&graph, &out, &message));
    buffer_reset(&out);
    check("schedule overflow rejected", !du_dag_schedule(&graph, &out, &message));
    check_message("overflow message", "earliest time overflow on edge 'b' -> 'c'.", &message);
    check("overflow writes nothing", out.length == 0);
    check("overflow leaves duration unset", !graph.has_duration);
    du_dag_free(&graph);

    /* Zero plus maximum is fine. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_vertex(&graph, slice_of("c"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 0, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("c"), DU_MAX_WEIGHT, &message);
    check("schedule zero plus maximum", du_dag_schedule(&graph, &out, &message));
    check_i64("zero plus maximum duration", DU_MAX_WEIGHT, graph.last_duration);
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Schedule does not count topoRuns or criticalRuns; edges examined. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 1, &message);
    check("schedule small", du_dag_schedule(&graph, &out, &message));
    check_size("schedule does not count topo runs", 0, graph.topo_runs);
    check_size("schedule counts itself", 1, graph.schedule_runs);
    check_size("schedule does not count critical runs", 0, graph.critical_runs);
    check_size("schedule heap pushes", 2, graph.heap_pushes);
    check_size("schedule heap pops", 2, graph.heap_pops);
    check_size("schedule edges examined four passes", 4, graph.edges_examined);
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Cycle in schedule. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 1, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("a"), 1, &message);
    check("schedule cycle rejected", !du_dag_schedule(&graph, &out, &message));
    check_message("schedule cycle message", "cycle detected: [a, b].", &message);
    check_size("schedule runs counted on failure", 1, graph.schedule_runs);
    du_dag_free(&graph);

    du_buffer_free(&out);
    du_buffer_free(&message);
}

/* -- critical path -------------------------------------------------------------- */

static void critical_path_checks(void)
{
    du_dag_graph graph;
    du_buffer out;
    du_buffer message;
    du_buffer_init(&out);
    du_buffer_init(&message);

    du_dag_init(&graph);
    check("critical empty", du_dag_critical_path(&graph, &out, &message));
    check_string("critical empty text", "[] = 0\n", buffer_text(&out));
    check("critical empty sets path", graph.has_critical_path
                                         && graph.last_critical_path.count == 0);
    check_i64("critical empty duration", 0, graph.last_duration);
    check_size("critical runs counted", 1, graph.critical_runs);
    buffer_reset(&out);
    du_dag_free(&graph);

    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    check("critical single", du_dag_critical_path(&graph, &out, &message));
    check_string("critical single text", "[a] = 0\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Chain. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_vertex(&graph, slice_of("c"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 2, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("c"), 3, &message);
    check("critical chain", du_dag_critical_path(&graph, &out, &message));
    check_string("critical chain text", "[a, b, c] = 5\n", buffer_text(&out));
    check_size("critical path count", 3, graph.last_critical_path.count);
    check_i64("critical chain duration", 5, graph.last_duration);
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Lexicographic tie. */
    du_dag_init(&graph);
    const char *names[] = {"a", "b", "c", "d"};
    for (size_t i = 0; i < 4; i++) {
        du_dag_add_vertex(&graph, slice_of(names[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 2, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("c"), 2, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("d"), 2, &message);
    du_dag_add_edge(&graph, slice_of("c"), slice_of("d"), 2, &message);
    check("critical tie", du_dag_critical_path(&graph, &out, &message));
    check_string("critical tie text", "[a, b, d] = 4\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Tie by name, not insertion order. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("z"), &message);
    du_dag_add_vertex(&graph, slice_of("y"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("y"), 5, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("z"), 5, &message);
    check("critical source tie", du_dag_critical_path(&graph, &out, &message));
    check_string("critical source tie text", "[a, z] = 5\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Disconnected component is not on the critical path. */
    du_dag_init(&graph);
    for (size_t i = 0; i < 4; i++) {
        du_dag_add_vertex(&graph, slice_of(names[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 5, &message);
    du_dag_add_edge(&graph, slice_of("c"), slice_of("d"), 2, &message);
    check("critical disconnected", du_dag_critical_path(&graph, &out, &message));
    check_string("critical disconnected text", "[a, b] = 5\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* All zero weights: prefers the longer path [a, b, c] over [a, c]. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_vertex(&graph, slice_of("c"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 0, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("c"), 0, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("c"), 0, &message);
    check("critical zero longer", du_dag_critical_path(&graph, &out, &message));
    check_string("critical zero longer text", "[a, b, c] = 0\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Zero-weight detour tie. */
    du_dag_init(&graph);
    for (size_t i = 0; i < 4; i++) {
        du_dag_add_vertex(&graph, slice_of(names[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 0, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("c"), 0, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("d"), 5, &message);
    du_dag_add_edge(&graph, slice_of("c"), slice_of("d"), 5, &message);
    check("critical zero detour", du_dag_critical_path(&graph, &out, &message));
    check_string("critical zero detour text", "[a, b, d] = 5\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Smaller successor on a non-critical branch is skipped. */
    du_dag_init(&graph);
    for (size_t i = 0; i < 4; i++) {
        du_dag_add_vertex(&graph, slice_of(names[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 1, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("d"), 1, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("c"), 3, &message);
    du_dag_add_edge(&graph, slice_of("c"), slice_of("d"), 3, &message);
    check("critical skip non-critical", du_dag_critical_path(&graph, &out, &message));
    check_string("critical skip non-critical text", "[a, c, d] = 6\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Non-critical shortcut is skipped. */
    du_dag_init(&graph);
    for (size_t i = 0; i < 4; i++) {
        du_dag_add_vertex(&graph, slice_of(names[i]), &message);
    }
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 3, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("d"), 4, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("c"), 1, &message);
    du_dag_add_edge(&graph, slice_of("c"), slice_of("d"), 1, &message);
    check("critical skip shortcut", du_dag_critical_path(&graph, &out, &message));
    check_string("critical skip shortcut text", "[a, b, d] = 7\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Unicode names. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("가"), &message);
    du_dag_add_vertex(&graph, slice_of("나"), &message);
    du_dag_add_vertex(&graph, slice_of("다"), &message);
    du_dag_add_edge(&graph, slice_of("가"), slice_of("나"), 2, &message);
    du_dag_add_edge(&graph, slice_of("나"), slice_of("다"), 2, &message);
    du_dag_add_edge(&graph, slice_of("가"), slice_of("다"), 4, &message);
    check("critical unicode", du_dag_critical_path(&graph, &out, &message));
    check_string("critical unicode text", "[가, 나, 다] = 4\n", buffer_text(&out));
    buffer_reset(&out);
    du_dag_free(&graph);

    /* Overflow in critical path. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_vertex(&graph, slice_of("c"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), DU_MAX_WEIGHT, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("c"), 1, &message);
    check("critical overflow rejected", !du_dag_critical_path(&graph, &out, &message));
    check_message("critical overflow message", "earliest time overflow on edge 'b' -> 'c'.",
                  &message);
    check_size("critical runs counted on failure", 1, graph.critical_runs);
    check("overflow leaves path unset", !graph.has_critical_path);
    du_dag_free(&graph);

    /* Cycle in critical path. */
    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 1, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("a"), 0, &message);
    check("critical cycle rejected", !du_dag_critical_path(&graph, &out, &message));
    check_message("critical cycle message", "cycle detected: [a, b].", &message);
    du_dag_free(&graph);

    du_buffer_free(&out);
    du_buffer_free(&message);
}

/* -- dump, clear and reuse ---------------------------------------------------- */

static void dump_and_clear_checks(void)
{
    du_dag_graph graph;
    du_buffer message;
    du_buffer out;
    du_buffer_init(&message);
    du_buffer_init(&out);

    du_dag_init(&graph);
    du_dag_add_vertex(&graph, slice_of("b"), &message);
    du_dag_add_vertex(&graph, slice_of("a"), &message);
    du_dag_add_vertex(&graph, slice_of("c"), &message);
    du_dag_add_vertex(&graph, slice_of("d"), &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("c"), 0, &message);
    du_dag_add_edge(&graph, slice_of("a"), slice_of("b"), 7, &message);
    du_dag_add_edge(&graph, slice_of("b"), slice_of("c"), 5, &message);
    check("dump mixed", du_dag_dump_lines(&graph, &out));
    check_string("dump mixed text",
                 "a: [c(0), b(7)]\nb: [c(5)]\nc: []\nd: []\n",
                 buffer_text(&out));
    buffer_reset(&out);

    check("toposort before clear", du_dag_toposort(&graph, &out, &message));
    buffer_reset(&out);
    check("schedule before clear", du_dag_schedule(&graph, &out, &message));
    buffer_reset(&out);
    check("critical before clear", du_dag_critical_path(&graph, &out, &message));
    buffer_reset(&out);

    du_dag_clear(&graph);
    check_size("clear vertex count", 0, graph.vertex_count);
    check_size("clear edge count", 0, graph.edge_count);
    check("clear unsets duration", !graph.has_duration);
    check("clear unsets order", !graph.has_order);
    check("clear unsets critical path", !graph.has_critical_path);
    check_size("clear keeps adds", 7, graph.adds);
    check_size("clear keeps topo runs", 1, graph.topo_runs);
    check_size("clear keeps schedule runs", 1, graph.schedule_runs);
    check_size("clear keeps critical runs", 1, graph.critical_runs);
    check("clear keeps comparisons", graph.comparisons > 0);
    check("clear keeps edges examined", graph.edges_examined > 0);

    /* Graph works again after clear. */
    check("reuse add x", du_dag_add_vertex(&graph, slice_of("x"), &message));
    check("reuse add y", du_dag_add_vertex(&graph, slice_of("y"), &message));
    check("reuse addEdge", du_dag_add_edge(&graph, slice_of("x"), slice_of("y"), 4, &message));
    check("reuse toposort", du_dag_toposort(&graph, &out, &message));
    check_string("reuse toposort text", "[x, y]\n", buffer_text(&out));
    buffer_reset(&out);
    check("reuse critical", du_dag_critical_path(&graph, &out, &message));
    check_string("reuse critical text", "[x, y] = 4\n", buffer_text(&out));
    buffer_reset(&out);

    du_buffer_free(&out);
    du_buffer_free(&message);
    du_dag_free(&graph);
}

/* -- randomized invariants ----------------------------------------------------- */

static unsigned long long next_random(unsigned long long *state)
{
    *state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (*state >> 33);
}

static void randomized_checks(void)
{
    unsigned long long state = 15;
    du_buffer message;
    du_buffer_init(&message);

    for (int trial = 0; trial < 12; trial++) {
        int count = 2 + (int)(next_random(&state) % 24);
        char names[26][8];
        du_dag_graph graph;
        du_dag_init(&graph);
        for (int i = 0; i < count; i++) {
            snprintf(names[i], sizeof names[i], "v%02d", i);
        }
        /* Add in a shuffled-like order: even indices first, then the odd ones reversed. */
        bool present[26] = {false};
        for (int i = 0; i < count; i++) {
            int order_index = (i % 2 == 0) ? i : count - 1 - i;
            if (order_index >= 0 && order_index < count && !present[order_index]) {
                present[order_index] = true;
                du_dag_add_vertex(&graph, slice_of(names[order_index]), &message);
            }
        }
        for (int i = 0; i < count; i++) {
            if (!present[i]) {
                present[i] = true;
                du_dag_add_vertex(&graph, slice_of(names[i]), &message);
            }
        }

        int edge_total = (int)(next_random(&state) % (unsigned long long)(count * 2 + 1));
        int edge_u[64];
        int edge_v[64];
        long long edge_w[64];
        int stored = 0;
        for (int e = 0; e < edge_total && stored < 64; e++) {
            int u = (int)(next_random(&state) % (unsigned long long)(count - 1));
            int span = count - 1 - u;
            int v = u + 1 + (int)(next_random(&state) % (unsigned long long)span);
            long long weight = (long long)(next_random(&state) % 20);
            du_dag_add_edge(&graph, slice_of(names[u]), slice_of(names[v]), weight, &message);
            edge_u[stored] = u;
            edge_v[stored] = v;
            edge_w[stored] = weight;
            stored++;
        }

        du_buffer out;
        du_buffer_init(&out);
        bool ok = du_dag_toposort(&graph, &out, &message);
        check("random toposort succeeds", ok);
        /* Recompute order and check the topological constraint with a simple reference. */
        int indegree[26];
        for (int i = 0; i < count; i++) {
            indegree[i] = 0;
        }
        for (int e = 0; e < stored; e++) {
            indegree[edge_v[e]]++;
        }
        int ref_order[26];
        int ref_size = 0;
        bool used[26];
        for (int i = 0; i < count; i++) {
            used[i] = false;
        }
        while (ref_size < count) {
            int pick = -1;
            for (int i = 0; i < count; i++) {
                if (!used[i] && indegree[i] == 0) {
                    pick = i;
                    break;
                }
            }
            if (pick < 0) {
                break;
            }
            used[pick] = true;
            ref_order[ref_size++] = pick;
            for (int e = 0; e < stored; e++) {
                if (edge_u[e] == pick) {
                    indegree[edge_v[e]]--;
                }
            }
        }
        check("random reference is acyclic", ref_size == count);
        if (ref_size == count) {
            du_buffer expected;
            du_buffer_init(&expected);
            du_buffer_append_char(&expected, '[');
            for (int i = 0; i < count; i++) {
                if (i > 0) {
                    du_buffer_append(&expected, ", ");
                }
                du_buffer_append(&expected, names[ref_order[i]]);
            }
            du_buffer_append(&expected, "]\n");
            check_string("random topological order matches reference",
                         buffer_text(&expected), buffer_text(&out));
            du_buffer_free(&expected);
        }
        buffer_reset(&out);

        /* Schedule invariants: earliest via independent relaxation. */
        check("random schedule runs", du_dag_schedule(&graph, &out, &message));
        long long earliest[26];
        for (int i = 0; i < count; i++) {
            earliest[i] = 0;
        }
        for (int pass = 0; pass < count; pass++) {
            for (int e = 0; e < stored; e++) {
                long long candidate = earliest[edge_u[e]] + edge_w[e];
                if (candidate > earliest[edge_v[e]]) {
                    earliest[edge_v[e]] = candidate;
                }
            }
        }
        long long duration = 0;
        for (int i = 0; i < count; i++) {
            if (earliest[i] > duration) {
                duration = earliest[i];
            }
        }
        check_i64("random duration matches relaxation", duration, graph.last_duration);
        long long latest[26];
        for (int i = 0; i < count; i++) {
            latest[i] = duration;
        }
        for (int pass = 0; pass < count; pass++) {
            for (int e = 0; e < stored; e++) {
                long long candidate = latest[edge_v[e]] - edge_w[e];
                if (candidate < latest[edge_u[e]]) {
                    latest[edge_u[e]] = candidate;
                }
            }
        }
        bool schedule_lines_ok = true;
        if (ref_size == count) {
            /* Rebuild the expected schedule text in reference topological order. */
            du_buffer expected;
            du_buffer_init(&expected);
            for (int i = 0; i < count; i++) {
                int vertex = ref_order[i];
                du_buffer_append(&expected, names[vertex]);
                du_buffer_append(&expected, ": earliest=");
                du_buffer_append_i64(&expected, earliest[vertex]);
                du_buffer_append(&expected, ", latest=");
                du_buffer_append_i64(&expected, latest[vertex]);
                du_buffer_append(&expected, ", slack=");
                du_buffer_append_i64(&expected, latest[vertex] - earliest[vertex]);
                du_buffer_append_char(&expected, '\n');
            }
            schedule_lines_ok = (expected.length == out.length)
                                && (out.length == 0
                                    || memcmp(expected.data, out.data, out.length) == 0);
            du_buffer_free(&expected);
        }
        check("random schedule lines match reference", schedule_lines_ok);
        buffer_reset(&out);

        /* Critical path invariants: starts at a source, follows edges, weighs the duration. */
        check("random critical path runs", du_dag_critical_path(&graph, &out, &message));
        check("random critical path recorded", graph.has_critical_path
                                                  && graph.last_critical_path.count >= 1);
        check_i64("random critical duration", duration, graph.last_duration);
        /* Check the reported path is a chain of edges whose weights sum to the duration. */
        long long total = 0;
        bool chain_ok = graph.last_critical_path.count >= 1;
        for (size_t i = 0; chain_ok && i + 1 < graph.last_critical_path.count; i++) {
            du_slice from = {graph.last_critical_path.data.data == NULL
                                 ? ""
                                 : graph.last_critical_path.data.data
                                       + graph.last_critical_path.offsets[i],
                             graph.last_critical_path.lengths[i]};
            du_slice to = {graph.last_critical_path.data.data == NULL
                               ? ""
                               : graph.last_critical_path.data.data
                                     + graph.last_critical_path.offsets[i + 1],
                           graph.last_critical_path.lengths[i + 1]};
            long long best = -1;
            for (int e = 0; e < stored; e++) {
                if (du_slice_equal(slice_of(names[edge_u[e]]), from)
                    && du_slice_equal(slice_of(names[edge_v[e]]), to)
                    && edge_w[e] > best) {
                    best = edge_w[e];
                }
            }
            if (best < 0) {
                chain_ok = false;
            } else {
                total += best;
            }
        }
        check("random critical path follows edges", chain_ok);
        if (chain_ok) {
            check_i64("random critical path weight equals duration", duration, total);
        }
        buffer_reset(&out);
        du_buffer_free(&out);
        du_dag_free(&graph);
        (void)ok;
    }
    du_buffer_free(&message);
}

/* -- stress -------------------------------------------------------------------- */

static void stress_chain_checks(void)
{
    du_buffer script;
    du_buffer_init(&script);
    for (int i = 299; i >= 0; i--) {
        char line[64];
        snprintf(line, sizeof line, "addVertex c%d\n", i);
        du_buffer_append(&script, line);
    }
    for (int i = 0; i < 299; i++) {
        char line[64];
        snprintf(line, sizeof line, "addEdge c%d c%d %d\n", i, i + 1, (i * 7) % 11);
        du_buffer_append(&script, line);
    }
    du_buffer_append(&script, "toposort\nschedule\ncriticalPath\n");

    du_result result;
    du_buffer error;
    du_buffer_init(&error);
    check("stress chain runs", run_text(buffer_text(&script), &result, &error));
    check_size("stress chain vertices", 300, result.vertices);
    check_size("stress chain edges", 299, result.edges);
    check_size("stress chain operations", 602, result.operations);
    check_size("stress chain topo runs", 1, result.topo_runs);
    check_size("stress chain schedule runs", 1, result.schedule_runs);
    check_size("stress chain critical runs", 1, result.critical_runs);
    check("stress chain heap pushes match pops", result.heap_pushes == result.heap_pops
                                                    && result.heap_pushes == 900);
    check("stress chain output starts with chain",
          strncmp(buffer_text(&result.output), "[c0, c1, c2, ", 13) == 0);
    check("stress chain critical path ends with duration",
          strstr(buffer_text(&result.output), "[c0, c1, c2,") != NULL);
    du_result_free(&result);
    du_buffer_free(&script);
    du_buffer_free(&error);
}

static void stress_wide_checks(void)
{
    du_buffer script;
    du_buffer_init(&script);
    for (int i = 0; i < 150; i++) {
        char line[64];
        snprintf(line, sizeof line, "addVertex s%03d\n", i);
        du_buffer_append(&script, line);
    }
    du_buffer_append(&script, "toposort\n");
    du_result result;
    du_buffer error;
    du_buffer_init(&error);
    check("stress wide runs", run_text(buffer_text(&script), &result, &error));
    check_size("stress wide heap pushes", 150, result.heap_pushes);
    check_size("stress wide heap pops", 150, result.heap_pops);
    check("stress wide order starts at s000",
          strncmp(buffer_text(&result.output), "[s000, s001, s002, ", 19) == 0);
    check("stress wide order ends at s149]",
          strstr(buffer_text(&result.output), "s148, s149]\n") != NULL);
    du_result_free(&result);
    du_buffer_free(&script);
    du_buffer_free(&error);
}

static void stress_random_checks(void)
{
    unsigned long long state = 150;
    du_buffer script;
    du_buffer_init(&script);
    for (int i = 0; i < 150; i++) {
        char line[64];
        snprintf(line, sizeof line, "addVertex v%03d\n", i);
        du_buffer_append(&script, line);
    }
    for (int e = 0; e < 450; e++) {
        int u = (int)(next_random(&state) % 149);
        int v = u + 1 + (int)(next_random(&state) % (unsigned long long)(149 - u));
        long long weight = (long long)(next_random(&state) % 100);
        char line[64];
        snprintf(line, sizeof line, "addEdge v%03d v%03d %lld\n", u, v, weight);
        du_buffer_append(&script, line);
    }
    du_buffer_append(&script, "toposort\nschedule\ncriticalPath\n");

    du_result result;
    du_buffer error;
    du_buffer_init(&error);
    check("stress random runs", run_text(buffer_text(&script), &result, &error));
    check_size("stress random vertices", 150, result.vertices);
    check_size("stress random edges", 450, result.edges);
    check("stress random heap balanced", result.heap_pushes == result.heap_pops);
    check("stress random examined at least four passes", result.edges_examined >= 1800);
    check("stress random output is non-empty", result.output.length > 0);
    du_result_free(&result);
    du_buffer_free(&script);
    du_buffer_free(&error);
}

/* -- source decoding -------------------------------------------------------------- */

static void source_checks(void)
{
    du_source source;
    du_buffer error;
    du_buffer_init(&error);

    const char *plain = "addVertex a\n";
    check("source plain", du_source_from_bytes((const unsigned char *)plain, strlen(plain),
                                               "x", &source, &error));
    check_size("source line count", 1, source.line_count);
    check_string("source name", "x", source.name);
    du_source_free(&source);

    const char bom[] = "\xef\xbb\xbf""addVertex a\n";
    check("source bom", du_source_from_bytes((const unsigned char *)bom, sizeof bom - 1, "x",
                                             &source, &error));
    check_bytes("bom line", "addVertex a", 11, source.lines[0].ptr, source.lines[0].len);
    check_size("bom line length", 11, source.lines[0].len);
    du_source_free(&source);

    const char double_bom[] = "\xef\xbb\xbf\xef\xbb\xbf""a\n";
    check("source double bom", du_source_from_bytes((const unsigned char *)double_bom,
                                                    sizeof double_bom - 1, "x", &source, &error));
    check_size("double bom keeps second", 4, source.lines[0].len);
    check_bytes("double bom bytes", "\xef\xbb\xbf" "a", 4, source.lines[0].ptr,
                source.lines[0].len);
    du_source_free(&source);

    const char crlf[] = "a\r\nb\rc\nd";
    check("source mixed terminators", du_source_from_bytes((const unsigned char *)crlf,
                                                           strlen(crlf), "x", &source, &error));
    check_size("mixed line count", 4, source.line_count);
    check_bytes("mixed line 2", "b", 1, source.lines[1].ptr, source.lines[1].len);
    check_size("mixed line 2 length", 1, source.lines[1].len);
    check_bytes("mixed line 4", "d", 1, source.lines[3].ptr, source.lines[3].len);
    du_source_free(&source);

    const char trailing[] = "a\nb\n";
    check("source trailing newline", du_source_from_bytes((const unsigned char *)trailing,
                                                          strlen(trailing), "x", &source, &error));
    check_size("trailing newline two lines", 2, source.line_count);
    du_source_free(&source);

    const char bad[] = {'o', 'k', '\n', (char)0xFF};
    check("source invalid utf8", !du_source_from_bytes((const unsigned char *)bad, 4, "s.dag",
                                                       &source, &error));
    check_message("invalid utf8 message", "'s.dag' is not valid UTF-8 (byte offset 3).", &error);

    const char korean_bad[] = "\xea\xb0\x80\xea\xb0";
    check("source invalid after korean", !du_source_from_bytes((const unsigned char *)korean_bad,
                                                               sizeof korean_bad - 1, "<stdin>",
                                                               &source, &error));
    check_message("invalid after korean message",
                  "'<stdin>' is not valid UTF-8 (byte offset 3).", &error);

    const char surrogate[] = "\xed\xa0\x80";
    check("source surrogate rejected", !du_source_from_bytes((const unsigned char *)surrogate,
                                                             sizeof surrogate - 1, "x", &source,
                                                             &error));
    const char overlong[] = "\xc0\x80";
    check("source overlong rejected", !du_source_from_bytes((const unsigned char *)overlong,
                                                            sizeof overlong - 1, "x", &source,
                                                            &error));
    const char too_high[] = "\xf4\x90\x80\x80";
    check("source too high rejected", !du_source_from_bytes((const unsigned char *)too_high,
                                                            sizeof too_high - 1, "x", &source,
                                                            &error));

    const char with_nul[] = "addVertex a\0b\n";
    check("source accepts nul", du_source_from_bytes((const unsigned char *)with_nul,
                                                     sizeof with_nul - 1, "x", &source, &error));
    check_size("nul line length", 13, source.lines[0].len);
    du_source_free(&source);

    const char empty[] = "";
    check("source empty", du_source_from_bytes((const unsigned char *)empty, 0, "x", &source,
                                               &error));
    check_size("source empty line count", 0, source.line_count);
    du_source_free(&source);

    du_buffer_free(&error);
}

/* -- parsing ----------------------------------------------------------------------- */

static void parser_checks(void)
{
    du_buffer error;
    du_buffer_init(&error);

    struct {
        const char *name;
        const char *script;
        const char *expected;
    } syntax_cases[] = {
        {"weight negative", "addEdge a b -1\n",
         "<test>: line 1, column 13: invalid weight '-1': expected a non-negative integer."},
        {"weight plus", "addEdge a b +1\n",
         "<test>: line 1, column 13: invalid weight '+1': expected a non-negative integer."},
        {"weight decimal", "addEdge a b 1.5\n",
         "<test>: line 1, column 13: invalid weight '1.5': expected a non-negative integer."},
        {"weight exponent", "addEdge a b 1e3\n",
         "<test>: line 1, column 13: invalid weight '1e3': expected a non-negative integer."},
        {"weight hex", "addEdge a b 0x10\n",
         "<test>: line 1, column 13: invalid weight '0x10': expected a non-negative integer."},
        {"weight overflow", "addEdge a b 9223372036854775808\n",
         "<test>: line 1, column 13: invalid weight '9223372036854775808': exceeds 9223372036854775807."},
        {"weight huge", "addEdge a b 99999999999999999999999999\n",
         "<test>: line 1, column 13: invalid weight '99999999999999999999999999': exceeds 9223372036854775807."},
        {"unknown command", "connect a b\n", "<test>: line 1, column 1: unknown command 'connect'."},
        {"unknown indented", "   bogus\n", "<test>: line 1, column 4: unknown command 'bogus'."},
        {"unknown unicode", "  합치기 a b\n", "<test>: line 1, column 3: unknown command '합치기'."},
        {"wrong case", "AddVertex a\n", "<test>: line 1, column 1: unknown command 'AddVertex'."},
        {"addVertex missing", "  addVertex\n",
         "<test>: line 1, column 12: addVertex requires an argument."},
        {"addEdge missing none", "  addEdge\n", "<test>: line 1, column 10: addEdge requires 3 arguments."},
        {"addEdge missing two", "  addEdge a b\n",
         "<test>: line 1, column 10: addEdge requires 3 arguments."},
        {"addVertex extra", "addVertex a b\n",
         "<test>: line 1, column 13: unexpected argument 'b'."},
        {"addEdge extra", "addEdge a b 1 2\n",
         "<test>: line 1, column 15: unexpected argument '2'."},
        {"toposort extra", "toposort now\n",
         "<test>: line 1, column 10: unexpected argument 'now'."},
        {"schedule extra", "schedule x\n",
         "<test>: line 1, column 10: unexpected argument 'x'."},
        {"criticalPath extra", "criticalPath x\n",
         "<test>: line 1, column 14: unexpected argument 'x'."},
        {"vertices extra", "vertices x\n",
         "<test>: line 1, column 10: unexpected argument 'x'."},
        {"edges extra", "edges x\n", "<test>: line 1, column 7: unexpected argument 'x'."},
        {"empty extra", "empty x\n", "<test>: line 1, column 7: unexpected argument 'x'."},
        {"clear extra", "clear x\n", "<test>: line 1, column 7: unexpected argument 'x'."},
        {"dump extra", "dump x\n", "<test>: line 1, column 6: unexpected argument 'x'."},
        {"emoji weight column", "  addEdge 👋 가 -3\n",
         "<test>: line 1, column 15: invalid weight '-3': expected a non-negative integer."},
        {"emoji overflow column", "  addEdge 👋 가 9223372036854775808\n",
         "<test>: line 1, column 15: invalid weight '9223372036854775808': exceeds 9223372036854775807."},
        {"first error wins", "addVertex a b\naddEdge c d x\n",
         "<test>: line 1, column 13: unexpected argument 'b'."},
        {"late line", "addVertex a\n\n# comment\n# another\n\nschedule x\n",
         "<test>: line 6, column 10: unexpected argument 'x'."},
        {"tab column", "\n\n\n\taddEdge\t\tx\t\ty\t\t♠\n",
         "<test>: line 4, column 17: invalid weight '♠': expected a non-negative integer."},
    };
    for (size_t index = 0; index < sizeof syntax_cases / sizeof syntax_cases[0]; index++) {
        du_result result;
        du_buffer case_error;
        du_buffer_init(&case_error);
        bool ok = run_text(syntax_cases[index].script, &result, &case_error);
        checks_run++;
        if (ok) {
            checks_failed++;
            fprintf(stderr, "FAIL: syntax %s\n  expected failure\n", syntax_cases[index].name);
            du_result_free(&result);
        }
        check_bytes(syntax_cases[index].name, syntax_cases[index].expected,
                    strlen(syntax_cases[index].expected), case_error.data == NULL ? "" : case_error.data,
                    case_error.length);
        du_buffer_free(&case_error);
    }

    /* NUL bytes inside command names and weight tokens, compared byte for byte. */
    {
        static const char nul_command_script[] = "bogus\0cmd a\n";
        static const char nul_command_error[] =
            "<test>: line 1, column 1: unknown command 'bogus\0cmd'.";
        du_result nul_result;
        du_buffer nul_error;
        du_buffer_init(&nul_error);
        check("nul in unknown command fails",
              !run_bytes(nul_command_script, sizeof nul_command_script - 1, &nul_result,
                         &nul_error));
        check_bytes("nul in unknown command", nul_command_error,
                    sizeof nul_command_error - 1, nul_error.data, nul_error.length);
        du_buffer_free(&nul_error);
    }
    {
        static const char nul_weight_script[] = "addVertex a\0b\naddEdge a\0b c -1\n";
        static const char nul_weight_error[] =
            "<test>: line 2, column 15: invalid weight '-1': expected a non-negative integer.";
        du_result nul_result;
        du_buffer nul_error;
        du_buffer_init(&nul_error);
        check("nul in weight fails",
              !run_bytes(nul_weight_script, sizeof nul_weight_script - 1, &nul_result,
                         &nul_error));
        check_bytes("nul in weight", nul_weight_error, sizeof nul_weight_error - 1,
                    nul_error.data, nul_error.length);
        du_buffer_free(&nul_error);
    }

    /* Weight with leading zeros parses fine and runs. */
    du_result result;
    check("leading zero weight parses", run_text("addVertex a\naddVertex b\n"
                                                 "addEdge a b 0000000000000000000001\ncriticalPath\n",
                                                 &result, &error));
    check_string("leading zero weight output", "[a, b] = 1\n", buffer_text(&result.output));
    du_result_free(&result);

    /* Blank and comment lines are skipped; inline hash is part of a name. */
    check("comments and inline hash", run_text("# header\n\n   # c\naddVertex #tag\ntoposort\n",
                                               &result, &error));
    check_string("comments and inline hash output", "[#tag]\n", buffer_text(&result.output));
    du_result_free(&result);

    /* Tabs separate tokens. */
    check("tabs separate tokens", run_text("addVertex\tu\naddVertex\tv\naddEdge\tu\tv\t7\n"
                                           "criticalPath\n", &result, &error));
    check_string("tabs output", "[u, v] = 7\n", buffer_text(&result.output));
    du_result_free(&result);

    /* The whole script is parsed before running: line 1 runtime error, line 2 syntax error. */
    du_result bad_result;
    du_buffer bad_error;
    du_buffer_init(&bad_error);
    check("parse beats runtime",
          !run_text("addVertex a\naddVertex a\naddVertex b c\n", &bad_result, &bad_error));
    check_message("parse beats runtime message",
                  "<test>: line 3, column 13: unexpected argument 'c'.", &bad_error);
    du_buffer_free(&bad_error);

    du_buffer_free(&error);
}

/* -- engine ------------------------------------------------------------------------- */

static void engine_checks(void)
{
    du_result result;
    du_buffer error;
    du_buffer_init(&error);

    check("empty script runs", run_text("", &result, &error));
    check_size("empty script vertices", 0, result.vertices);
    check_size("empty script operations", 0, result.operations);
    check("empty script output empty", result.output.length == 0);
    check("empty script no duration", !result.has_duration);
    check("empty script no order", !result.has_order);
    check("empty script no critical path", !result.has_critical_path);
    du_result_free(&result);

    check("engine full script runs",
          run_text("addVertex b\naddVertex a\nvertices\nedges\nempty\naddEdge a b 4\n"
                   "vertices\nedges\nempty\ntoposort\nschedule\ncriticalPath\ndump\n",
                   &result, &error));
    check_string("engine full output",
                 "2\n0\nfalse\n2\n1\nfalse\n"
                 "[a, b]\n"
                 "a: earliest=0, latest=0, slack=0\n"
                 "b: earliest=4, latest=4, slack=0\n"
                 "[a, b] = 4\n"
                 "a: [b(4)]\n"
                 "b: []\n",
                 buffer_text(&result.output));
    check_size("engine vertices", 2, result.vertices);
    check_size("engine peak vertices", 2, result.peak_vertices);
    check_size("engine edges", 1, result.edges);
    check_size("engine peak edges", 1, result.peak_edges);
    check_size("engine operations", 13, result.operations);
    check_size("engine adds", 3, result.adds);
    check_size("engine topo runs", 1, result.topo_runs);
    check_size("engine schedule runs", 1, result.schedule_runs);
    check_size("engine critical runs", 1, result.critical_runs);
    check("engine has duration", result.has_duration);
    check_i64("engine duration", 4, result.last_duration);
    check("engine order recorded", result.has_order && result.last_order.count == 2);
    check("engine path recorded", result.has_critical_path && result.last_critical_path.count == 2);
    du_result_free(&result);

    check("schedule empty graph output", run_text("schedule\n", &result, &error));
    check("schedule empty graph prints nothing", result.output.length == 0);
    check("schedule empty graph duration", result.has_duration && result.last_duration == 0);
    check("schedule empty graph order", result.has_order && result.last_order.count == 0);
    check("schedule does not set path", !result.has_critical_path);
    du_result_free(&result);

    check("toposort empty graph output", run_text("toposort\n", &result, &error));
    check_string("toposort empty graph text", "[]\n", buffer_text(&result.output));
    check("toposort empty graph order", result.has_order && result.last_order.count == 0);
    check("toposort empty graph no duration", !result.has_duration);
    du_result_free(&result);

    check("critical empty graph output", run_text("criticalPath\n", &result, &error));
    check_string("critical empty graph text", "[] = 0\n", buffer_text(&result.output));
    check("critical empty graph path", result.has_critical_path
                                           && result.last_critical_path.count == 0);
    du_result_free(&result);

    check("peaks survive clear",
          run_text("addVertex a\naddVertex b\naddEdge a b 1\nclear\naddVertex c\nvertices\nedges\n",
                   &result, &error));
    check_string("peaks survive clear output", "1\n0\n", buffer_text(&result.output));
    check_size("peaks survive clear vertices", 1, result.vertices);
    check_size("peaks survive clear peak vertices", 2, result.peak_vertices);
    check_size("peaks survive clear edges", 0, result.edges);
    check_size("peaks survive clear peak edges", 1, result.peak_edges);
    check("peaks survive clear no duration", !result.has_duration);
    check("peaks survive clear no order", !result.has_order);
    check("peaks survive clear no path", !result.has_critical_path);
    du_result_free(&result);

    check("last results survive later queries",
          run_text("addVertex a\naddVertex b\naddEdge a b 2\ncriticalPath\nvertices\ntoposort\n",
                   &result, &error));
    check_string("last results output", "[a, b] = 2\n2\n[a, b]\n", buffer_text(&result.output));
    check("last results duration", result.has_duration && result.last_duration == 2);
    check("last results path count", result.last_critical_path.count == 2);
    check("last results order count", result.last_order.count == 2);
    du_result_free(&result);

    /* Runtime error positions. */
    check_error("duplicate vertex position", "  addVertex a\naddVertex a",
                "<test>: line 2, column 1: vertex 'a' already exists.");
    check_error("missing vertex position", "addVertex a\n  addEdge a b 3",
                "<test>: line 2, column 3: vertex 'b' does not exist.");
    check_error("self-loop position", "addVertex a\naddEdge a a 1",
                "<test>: line 2, column 1: self-loop on 'a' is not allowed.");
    check_error("cycle position", "addVertex a\naddVertex b\naddEdge a b 1\naddEdge b a 1\n"
                                  "  toposort",
                "<test>: line 5, column 3: cycle detected: [a, b].");
    check_error("overflow position",
                "addVertex a\naddVertex b\naddVertex c\n"
                "addEdge a b 9223372036854775807\naddEdge b c 1\nschedule",
                "<test>: line 6, column 1: earliest time overflow on edge 'b' -> 'c'.");
    check_error("syntax beats runtime position", "addVertex a\naddVertex a\nbogus",
                "<test>: line 3, column 1: unknown command 'bogus'.");
    check_error("clear then error position",
                "addVertex a\nschedule\nclear\ncriticalPath\naddVertex a\naddVertex a",
                "<test>: line 6, column 1: vertex 'a' already exists.");

    /* Failure leaves no partial output in the result: du_execute returns false. */
    du_result failed;
    du_buffer failed_error;
    du_buffer_init(&failed_error);
    check("partial output discarded",
          !run_text("addVertex a\nvertices\ntoposort\naddVertex a\nvertices\n", &failed,
                    &failed_error));
    check_message("partial output error", "<test>: line 4, column 1: vertex 'a' already exists.",
                  &failed_error);
    du_buffer_free(&failed_error);

    /* Unicode error message bytes. */
    check_error("unicode duplicate", "addVertex 가\naddVertex 가\n",
                "<test>: line 2, column 1: vertex '가' already exists.");
    {
        static const char nul_duplicate[] = "addVertex a\0b\naddVertex a\0b\n";
        static const char nul_duplicate_error[] =
            "<test>: line 2, column 1: vertex 'a\0b' already exists.";
        check_error_bytes("nul duplicate error", nul_duplicate, sizeof nul_duplicate - 1,
                          nul_duplicate_error, sizeof nul_duplicate_error - 1);
    }

    du_buffer_free(&error);
}

/* -- reports ------------------------------------------------------------------------- */

static void report_checks(void)
{
    du_result result;
    du_buffer error;
    du_buffer out;
    du_buffer_init(&error);
    du_buffer_init(&out);

    check("stats before runs",
          run_text("addVertex a\naddVertex b\naddEdge a b 3\n", &result, &error));
    check("render stats before runs", du_render_stats(&result, &out));
    check("stats before runs vertices", strstr(buffer_text(&out), "vertices              2\n") != NULL);
    check("stats before runs peakVertices",
          strstr(buffer_text(&out), "peakVertices          2\n") != NULL);
    check("stats before runs edges", strstr(buffer_text(&out), "edges                 1\n") != NULL);
    check("stats before runs peakEdges", strstr(buffer_text(&out), "peakEdges             1\n") != NULL);
    check("stats before runs operations",
          strstr(buffer_text(&out), "operations            3\n") != NULL);
    check("stats before runs adds", strstr(buffer_text(&out), "adds                  3\n") != NULL);
    check("stats before runs topoRuns", strstr(buffer_text(&out), "topoRuns              0\n") != NULL);
    check("stats before runs scheduleRuns",
          strstr(buffer_text(&out), "scheduleRuns          0\n") != NULL);
    check("stats before runs criticalRuns",
          strstr(buffer_text(&out), "criticalRuns          0\n") != NULL);
    check("stats before runs heapPushes",
          strstr(buffer_text(&out), "heapPushes            0\n") != NULL);
    check("stats before runs heapPops", strstr(buffer_text(&out), "heapPops              0\n") != NULL);
    check("stats before runs comparisons",
          strstr(buffer_text(&out), "comparisons           0\n") != NULL);
    check("stats before runs edgesExamined",
          strstr(buffer_text(&out), "edgesExamined         0\n") != NULL);
    check("stats before runs lastDuration",
          strstr(buffer_text(&out), "lastDuration          -\n") != NULL);
    check("stats before runs lastOrder", strstr(buffer_text(&out), "lastOrder             -\n") != NULL);
    check("stats before runs lastCriticalPath",
          strstr(buffer_text(&out), "lastCriticalPath      -\n") != NULL);
    check_size("stats line count", 16, lines_in(&out));
    buffer_reset(&out);
    check("render json before runs", du_render_json(&result, &out));
    check("json before runs duration null",
          strstr(buffer_text(&out), "  \"lastDuration\": null,\n") != NULL);
    check("json before runs order null",
          strstr(buffer_text(&out), "  \"lastOrder\": null,\n") != NULL);
    check("json before runs critical null",
          strstr(buffer_text(&out), "  \"lastCriticalPath\": null\n") != NULL);
    buffer_reset(&out);
    du_result_free(&result);

    check("stats after criticalPath runs",
          run_text("addVertex a\naddVertex b\naddVertex c\naddEdge a b 2\naddEdge b c 3\n"
                   "toposort\nschedule\ncriticalPath\n", &result, &error));
    check("render stats after runs", du_render_stats(&result, &out));
    check("stats after runs duration",
          strstr(buffer_text(&out), "lastDuration          5\n") != NULL);
    check("stats after runs order",
          strstr(buffer_text(&out), "lastOrder             [a, b, c]\n") != NULL);
    check("stats after runs critical",
          strstr(buffer_text(&out), "lastCriticalPath      [a, b, c]\n") != NULL);
    check("stats after runs topoRuns", strstr(buffer_text(&out), "topoRuns              1\n") != NULL);
    check("stats after runs scheduleRuns",
          strstr(buffer_text(&out), "scheduleRuns          1\n") != NULL);
    check("stats after runs criticalRuns",
          strstr(buffer_text(&out), "criticalRuns          1\n") != NULL);
    buffer_reset(&out);
    check("render json after runs", du_render_json(&result, &out));
    check("json after runs duration",
          strstr(buffer_text(&out), "  \"lastDuration\": 5,\n") != NULL);
    check("json after runs order",
          strstr(buffer_text(&out), "  \"lastOrder\": [\"a\", \"b\", \"c\"],\n") != NULL);
    check("json after runs critical",
          strstr(buffer_text(&out), "  \"lastCriticalPath\": [\"a\", \"b\", \"c\"]\n") != NULL);
    buffer_reset(&out);
    du_result_free(&result);

    /* Empty graph critical path stays an array, not null. */
    check("stats after empty critical", run_text("criticalPath\n", &result, &error));
    check("render stats empty critical", du_render_stats(&result, &out));
    check("stats empty critical path",
          strstr(buffer_text(&out), "lastCriticalPath      []\n") != NULL);
    check("stats empty order", strstr(buffer_text(&out), "lastOrder             []\n") != NULL);
    check("stats empty duration", strstr(buffer_text(&out), "lastDuration          0\n") != NULL);
    buffer_reset(&out);
    check("render json empty critical", du_render_json(&result, &out));
    check("json empty critical path",
          strstr(buffer_text(&out), "  \"lastCriticalPath\": []\n") != NULL);
    check("json empty order", strstr(buffer_text(&out), "  \"lastOrder\": [],\n") != NULL);
    buffer_reset(&out);
    du_result_free(&result);

    /* Unicode names and JSON escaping. */
    check("stats unicode runs",
          run_text("addVertex 가\naddVertex 나\naddEdge 가 나 3\nschedule\ncriticalPath\n",
                   &result, &error));
    check("render stats unicode", du_render_stats(&result, &out));
    check("stats unicode order",
          strstr(buffer_text(&out), "lastOrder             [가, 나]\n") != NULL);
    check("stats unicode critical",
          strstr(buffer_text(&out), "lastCriticalPath      [가, 나]\n") != NULL);
    buffer_reset(&out);
    check("render json unicode", du_render_json(&result, &out));
    check("json unicode order",
          strstr(buffer_text(&out), "  \"lastOrder\": [\"가\", \"나\"],\n") != NULL);
    buffer_reset(&out);
    du_result_free(&result);

    /* Large duration renders through the stats row as well. */
    check("stats large duration runs",
          run_text("addVertex a\naddVertex b\naddEdge a b 9223372036854775807\ncriticalPath\n",
                   &result, &error));
    check("render stats large duration", du_render_stats(&result, &out));
    check("stats large duration",
          strstr(buffer_text(&out), "lastDuration          9223372036854775807\n") != NULL);
    buffer_reset(&out);
    check("render json large duration", du_render_json(&result, &out));
    check("json large duration",
          strstr(buffer_text(&out), "  \"lastDuration\": 9223372036854775807,\n") != NULL);
    du_result_free(&result);

    /* Quotes and control characters stay readable in JSON. */
    check("stats escaped names runs",
          run_text("addVertex a\"b\naddVertex c\naddEdge a\"b c 1\ncriticalPath\n", &result,
                   &error));
    buffer_reset(&out);
    check("render json escaped names", du_render_json(&result, &out));
    check("json escaped names",
          strstr(buffer_text(&out), "  \"lastCriticalPath\": [\"a\\\"b\", \"c\"]\n") != NULL);
    du_result_free(&result);

    du_buffer_free(&out);
    du_buffer_free(&error);
}

int main(void)
{
    helper_checks();
    heap_checks();
    graph_state_checks();
    toposort_checks();
    schedule_checks();
    critical_path_checks();
    dump_and_clear_checks();
    randomized_checks();
    stress_chain_checks();
    stress_wide_checks();
    stress_random_checks();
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
