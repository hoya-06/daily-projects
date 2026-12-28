/*
 * Day 16 — tests for strict UTF-8 decoding, line splitting, parsing, the
 * sorted item catalog, the full bottom-up 2-D DP table, the prefer-skip
 * reconstruction, overflow and limits, the engine and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "knapops.h"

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

static void check_message(const char *name, const char *expected, const kn_buffer *error)
{
    check_bytes(name, expected, strlen(expected), error->data == NULL ? "" : error->data,
                error->length);
}

static kn_slice slice_of(const char *text)
{
    kn_slice slice = {text, strlen(text)};
    return slice;
}

static kn_slice slice_n(const char *text, size_t length)
{
    kn_slice slice = {text, length};
    return slice;
}

static const char *buffer_text(const kn_buffer *buffer)
{
    return buffer->data == NULL ? "" : buffer->data;
}

static void buffer_reset(kn_buffer *buffer)
{
    buffer->length = 0;
    if (buffer->data != NULL) {
        buffer->data[0] = '\0';
    }
}

/* Runs a script through decode, parse and execute. */
static bool run_bytes(const char *data, size_t length, kn_result *result, kn_buffer *error)
{
    kn_source source;
    if (!kn_source_from_bytes((const unsigned char *)data, length, "<test>", &source, error)) {
        return false;
    }
    kn_program program;
    if (!kn_parse_source(&source, &program, error)) {
        kn_source_free(&source);
        return false;
    }
    bool ok = kn_execute(&source, &program, result, error);
    kn_program_free(&program);
    kn_source_free(&source);
    return ok;
}

static bool run_text(const char *text, kn_result *result, kn_buffer *error)
{
    return run_bytes(text, strlen(text), result, error);
}

/* Runs a script that must fail and checks the complete error text. */
static void check_error(const char *name, const char *script, const char *expected)
{
    kn_result result;
    kn_buffer error;
    kn_buffer_init(&error);
    bool ok = run_text(script, &result, &error);
    checks_run++;
    if (ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but run succeeded\n", name);
        kn_result_free(&result);
    }
    check_message(name, expected, &error);
    kn_buffer_free(&error);
}

static void check_error_bytes(const char *name, const char *script, size_t script_len,
                              const char *expected, size_t expected_len)
{
    kn_result result;
    kn_buffer error;
    kn_buffer_init(&error);
    bool ok = run_bytes(script, script_len, &result, &error);
    checks_run++;
    if (ok) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected failure but run succeeded\n", name);
        kn_result_free(&result);
    }
    check_bytes(name, expected, expected_len, error.data == NULL ? "" : error.data,
                error.length);
    kn_buffer_free(&error);
}

static void add_item(kn_knapsack *knap, const char *name, int64_t weight, int64_t value)
{
    kn_buffer message;
    kn_buffer_init(&message);
    if (!kn_knapsack_add(knap, slice_of(name), weight, value, &message)) {
        checks_run++;
        checks_failed++;
        fprintf(stderr, "FAIL: add_item(%s): %s\n", name, buffer_text(&message));
    }
    kn_buffer_free(&message);
}

/* -- helpers -------------------------------------------------------------- */

static void helper_checks(void)
{
    kn_buffer buffer;
    kn_buffer_init(&buffer);
    check("buffer starts empty", buffer.length == 0 && buffer.data == NULL);
    check("append text", kn_buffer_append(&buffer, "ab"));
    check("append char", kn_buffer_append_char(&buffer, 'c'));
    check("append size", kn_buffer_append_size(&buffer, 12345));
    check("append i64", kn_buffer_append_i64(&buffer, 42));
    check_string("buffer text", "abc1234542", buffer_text(&buffer));
    kn_buffer_free(&buffer);

    check("slice compare less", kn_slice_compare(slice_of("a"), slice_of("b")) < 0);
    check("slice compare greater", kn_slice_compare(slice_of("b"), slice_of("a")) > 0);
    check("slice compare equal", kn_slice_compare(slice_of("abc"), slice_of("abc")) == 0);
    check("slice compare prefix", kn_slice_compare(slice_of("ab"), slice_of("abc")) < 0);
    check("slice compare code point order",
          kn_slice_compare(slice_of("가"), slice_of("\xee\x80\x80")) < 0);
    check("slice compare emoji above U+E000",
          kn_slice_compare(slice_of("\xf0\x9f\x91\x8b"), slice_of("\xee\x80\x80")) > 0);
    check("slice equal", kn_slice_equal(slice_of("x"), slice_of("x")));
    check("slice not equal", !kn_slice_equal(slice_of("x"), slice_of("y")));
    check("slice equal with embedded nul",
          kn_slice_equal(slice_n("a\0b", 3), slice_n("a\0b", 3)));
    check("slice differs past embedded nul",
          !kn_slice_equal(slice_n("a\0b", 3), slice_n("a\0c", 3)));

    kn_buffer quoted;
    kn_buffer_init(&quoted);
    check("json quote plain", kn_json_quote(&quoted, "abc", 3));
    check_string("json quote plain text", "\"abc\"", buffer_text(&quoted));
    buffer_reset(&quoted);
    check("json quote escapes", kn_json_quote(&quoted, "a\"b\\c\n\t\b\f", 9));
    check_string("json quote escapes text", "\"a\\\"b\\\\c\\n\\t\\b\\f\"",
                 buffer_text(&quoted));
    buffer_reset(&quoted);
    const char control[] = {0x01, 0x1f};
    check("json quote control", kn_json_quote(&quoted, control, 2));
    check_string("json quote control text", "\"\\u0001\\u001f\"", buffer_text(&quoted));
    buffer_reset(&quoted);
    check("json quote non ascii", kn_json_quote(&quoted, "가", strlen("가")));
    check_string("json quote non ascii text", "\"가\"", buffer_text(&quoted));
    kn_buffer_free(&quoted);

    kn_name_list list;
    kn_name_list_init(&list);
    check("name list starts empty", list.count == 0);
    kn_slice names[3] = {slice_of("a"), slice_of("가"), slice_n("x\0y", 3)};
    check("name list set", kn_name_list_set(&list, names, 3));
    check_size("name list count", 3, list.count);
    kn_buffer list_out;
    kn_buffer_init(&list_out);
    check("name list append", kn_name_list_append(&list_out, &list));
    check_string("name list text", "[a, 가, x\0y]", buffer_text(&list_out));
    buffer_reset(&list_out);
    check("name list append json", kn_name_list_append_json(&list_out, &list));
    check_bytes("name list json bytes", "[\"a\", \"가\", \"x\\u0000y\"]",
                strlen("[\"a\", \"가\", \"x\\u0000y\"]"), buffer_text(&list_out),
                list_out.length);
    buffer_reset(&list_out);
    check("name list empty append", kn_name_list_set(&list, names, 0));
    check("name list empty brackets", kn_name_list_append(&list_out, &list));
    check_string("name list empty text", "[]", buffer_text(&list_out));
    kn_name_list_free(&list);
    kn_buffer_free(&list_out);
}

/* -- catalog -------------------------------------------------------------- */

static void catalog_checks(void)
{
    kn_knapsack knap;
    kn_knapsack_init(&knap);
    kn_buffer out;
    kn_buffer message;
    kn_buffer_init(&out);
    kn_buffer_init(&message);

    check_size("empty catalog size", 0, knap.item_count);
    check("empty catalog items", kn_knapsack_items(&knap, &out));
    check_string("empty catalog items text", "[]\n", buffer_text(&out));
    buffer_reset(&out);
    check("empty catalog dump", kn_knapsack_dump(&knap, &out));
    check_string("empty catalog dump text", "", buffer_text(&out));

    check("add banana", kn_knapsack_add(&knap, slice_of("banana"), 1, 2, &message));
    check("add apple", kn_knapsack_add(&knap, slice_of("apple"), 3, 4, &message));
    check("add cherry", kn_knapsack_add(&knap, slice_of("cherry"), 5, 6, &message));
    check_size("catalog size 3", 3, knap.item_count);
    check_string("sorted first", "apple", knap.items[0].name);
    check_string("sorted second", "banana", knap.items[1].name);
    check_string("sorted third", "cherry", knap.items[2].name);
    check("items text", kn_knapsack_items(&knap, &out));
    check_string("items text value",
                 "[apple(w=3, v=4), banana(w=1, v=2), cherry(w=5, v=6)]\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("dump text", kn_knapsack_dump(&knap, &out));
    check_string("dump text value",
                 "1: apple (w=3, v=4)\n2: banana (w=1, v=2)\n3: cherry (w=5, v=6)\n",
                 buffer_text(&out));
    check_size("adds count", 3, knap.adds);

    check("duplicate add fails", !kn_knapsack_add(&knap, slice_of("apple"), 1, 1, &message));
    check_string("duplicate add message", "item 'apple' already exists.", buffer_text(&message));
    check_size("adds after duplicate", 3, knap.adds);
    check_size("size after duplicate", 3, knap.item_count);

    check("remove banana", kn_knapsack_remove(&knap, slice_of("banana"), &message));
    check_size("size after remove", 2, knap.item_count);
    check_string("remove leaves first", "apple", knap.items[0].name);
    check_string("remove leaves second", "cherry", knap.items[1].name);
    check_size("removes count", 1, knap.removes);
    check("remove missing fails", !kn_knapsack_remove(&knap, slice_of("ghost"), &message));
    check_string("remove missing message", "item 'ghost' does not exist.", buffer_text(&message));

    /* Code-point ordering: emoji above U+E000 above Korean. */
    kn_knapsack order;
    kn_knapsack_init(&order);
    add_item(&order, "\xf0\x9f\x91\x8b", 1, 1);
    add_item(&order, "\xee\x80\x80", 2, 2);
    add_item(&order, "a", 3, 3);
    check_string("order first", "a", order.items[0].name);
    check_string("order second", "\xee\x80\x80", order.items[1].name);
    check_string("order third", "\xf0\x9f\x91\x8b", order.items[2].name);

    /* Embedded NUL names stay distinct. */
    kn_knapsack nul;
    kn_knapsack_init(&nul);
    check("add nul name", kn_knapsack_add(&nul, slice_n("a\0b", 3), 1, 2, &message));
    check("add a", kn_knapsack_add(&nul, slice_n("a", 1), 1, 1, &message));
    check_size("nul catalog size", 2, nul.item_count);
    check("nul order first",
          nul.items[0].name_len == 1 && memcmp(nul.items[0].name, "a", 1) == 0);
    check("nul order second",
          nul.items[1].name_len == 3 && memcmp(nul.items[1].name, "a\0b", 3) == 0);
    check("remove nul name", kn_knapsack_remove(&nul, slice_n("a\0b", 3), &message));
    check_size("nul catalog size after remove", 1, nul.item_count);

    /* clear keeps counters and resets last results */
    kn_knapsack_clear(&nul);
    check_size("clear size", 0, nul.item_count);
    check("clear reset last", !nul.has_last);
    check_size("clear keeps adds", 2, nul.adds);
    check_size("clear keeps removes", 1, nul.removes);

    kn_knapsack_free(&order);
    kn_knapsack_free(&nul);
    kn_knapsack_free(&knap);
    kn_buffer_free(&out);
    kn_buffer_free(&message);
}

/* -- solve ---------------------------------------------------------------- */

static void solve_checks(void)
{
    kn_knapsack knap;
    kn_knapsack_init(&knap);
    kn_buffer out;
    kn_buffer message;
    kn_buffer_init(&out);
    kn_buffer_init(&message);

    add_item(&knap, "a", 2, 3);
    add_item(&knap, "b", 3, 4);
    add_item(&knap, "c", 4, 5);
    add_item(&knap, "d", 5, 8);

    check("solve 5 runs", kn_knapsack_solve(&knap, 5, &out, &message));
    check_string("solve 5 line", "[d] = 8 (weight=5/5)\n", buffer_text(&out));
    check_i64("last capacity 5", 5, knap.last_capacity);
    check_i64("last value 8", 8, knap.last_value);
    check_i64("last weight 5", 5, knap.last_weight);
    check_size("last chosen count", 1, knap.last_chosen.count);
    check("last chosen name", kn_slice_equal(
          (kn_slice){knap.last_chosen.data.data + knap.last_chosen.offsets[0],
                     knap.last_chosen.lengths[0]}, slice_of("d")));
    buffer_reset(&out);

    check("solve 6 runs", kn_knapsack_solve(&knap, 6, &out, &message));
    check_string("solve 6 tie keeps a+c", "[a, c] = 8 (weight=6/6)\n", buffer_text(&out));
    buffer_reset(&out);

    check("solve 7 runs", kn_knapsack_solve(&knap, 7, &out, &message));
    check_string("solve 7 line", "[a, d] = 11 (weight=7/7)\n", buffer_text(&out));
    buffer_reset(&out);

    check_size("solves count", 3, knap.solves);
    check_size("dp cells", 5 * 6 + 5 * 7 + 5 * 8, knap.dp_cells);
    check_size("transitions", 4 * 6 + 4 * 7 + 4 * 8, knap.transitions);

    /* Empty catalog. */
    kn_knapsack empty;
    kn_knapsack_init(&empty);
    check("empty solve 0", kn_knapsack_solve(&empty, 0, &out, &message));
    check_string("empty solve 0 line", "[] = 0 (weight=0/0)\n", buffer_text(&out));
    buffer_reset(&out);
    check("empty solve 10", kn_knapsack_solve(&empty, 10, &out, &message));
    check_string("empty solve 10 line", "[] = 0 (weight=0/10)\n", buffer_text(&out));
    buffer_reset(&out);
    check_size("empty last chosen count", 0, empty.last_chosen.count);
    check_i64("empty last capacity", 10, empty.last_capacity);
    check_size("empty dp cells", 1 + 11, empty.dp_cells);
    check_size("empty transitions", 0, empty.transitions);
    check_size("empty comparisons", 0, empty.comparisons);

    /* Zero capacity and zero weight items. */
    kn_knapsack zero;
    kn_knapsack_init(&zero);
    add_item(&zero, "heavy", 1, 100);
    check("zero capacity solve", kn_knapsack_solve(&zero, 0, &out, &message));
    check_string("zero capacity empty", "[] = 0 (weight=0/0)\n", buffer_text(&out));
    buffer_reset(&out);
    add_item(&zero, "feather", 0, 7);
    check("zero capacity feather", kn_knapsack_solve(&zero, 0, &out, &message));
    check_string("zero capacity feather line", "[feather] = 7 (weight=0/0)\n", buffer_text(&out));
    buffer_reset(&out);

    kn_knapsack zeros;
    kn_knapsack_init(&zeros);
    add_item(&zeros, "a", 0, 3);
    add_item(&zeros, "b", 0, 4);
    add_item(&zeros, "c", 0, 0);
    add_item(&zeros, "d", 1, 100);
    check("zero weights solve", kn_knapsack_solve(&zeros, 1, &out, &message));
    check_string("zero weights line", "[a, b, d] = 107 (weight=1/1)\n", buffer_text(&out));
    buffer_reset(&out);

    /* Zero-value items and prefer-skip tie-breaks. */
    kn_knapsack tie;
    kn_knapsack_init(&tie);
    add_item(&tie, "empty", 1, 0);
    add_item(&tie, "a", 1, 2);
    check("zero value solve 1", kn_knapsack_solve(&tie, 1, &out, &message));
    check_string("zero value 1 line", "[a] = 2 (weight=1/1)\n", buffer_text(&out));
    buffer_reset(&out);
    check("zero value solve 2", kn_knapsack_solve(&tie, 2, &out, &message));
    check_string("zero value 2 line", "[a] = 2 (weight=1/2)\n", buffer_text(&out));
    buffer_reset(&out);

    kn_knapsack dup;
    kn_knapsack_init(&dup);
    add_item(&dup, "a", 2, 3);
    add_item(&dup, "b", 2, 3);
    check("tie identical items", kn_knapsack_solve(&dup, 2, &out, &message));
    check_string("tie identical line", "[a] = 3 (weight=2/2)\n", buffer_text(&out));
    buffer_reset(&out);

    /* Capacity 3: b+c = 5 beats b = 4 and a+c = 4 */
    kn_knapsack multi;
    kn_knapsack_init(&multi);
    add_item(&multi, "a", 2, 3);
    add_item(&multi, "b", 2, 4);
    add_item(&multi, "c", 1, 1);
    check("multi solve 3", kn_knapsack_solve(&multi, 3, &out, &message));
    check_string("multi solve 3 line", "[b, c] = 5 (weight=3/3)\n", buffer_text(&out));
    buffer_reset(&out);
    check_size("multi comparisons", 7, multi.comparisons);

    /* Unicode names. */
    kn_knapsack uni;
    kn_knapsack_init(&uni);
    add_item(&uni, "사과", 2, 5);
    add_item(&uni, "배", 3, 7);
    check("unicode solve 3", kn_knapsack_solve(&uni, 3, &out, &message));
    check_string("unicode solve 3 line", "[배] = 7 (weight=3/3)\n", buffer_text(&out));
    buffer_reset(&out);
    add_item(&uni, "\xf0\x9f\x91\x8b", 1, 1);
    check("unicode solve 4", kn_knapsack_solve(&uni, 4, &out, &message));
    check_string("unicode solve 4 line", "[배, \xf0\x9f\x91\x8b] = 8 (weight=4/4)\n",
                 buffer_text(&out));
    buffer_reset(&out);

    kn_knapsack_free(&multi);
    kn_knapsack_free(&dup);
    kn_knapsack_free(&tie);
    kn_knapsack_free(&zeros);
    kn_knapsack_free(&zero);
    kn_knapsack_free(&empty);
    kn_knapsack_free(&uni);
    kn_knapsack_free(&knap);
    kn_buffer_free(&out);
    kn_buffer_free(&message);
}

/* -- table ---------------------------------------------------------------- */

static void table_checks(void)
{
    kn_knapsack knap;
    kn_knapsack_init(&knap);
    kn_buffer out;
    kn_buffer message;
    kn_buffer_init(&out);
    kn_buffer_init(&message);

    add_item(&knap, "apple", 2, 3);
    add_item(&knap, "banana", 3, 4);
    add_item(&knap, "cherry", 4, 5);
    check("table 4 runs", kn_knapsack_table(&knap, 4, &out, &message));
    check_string("table 4 text",
                 "0: 0 0 0 0 0\n"
                 "1(apple): 0 0 3 3 3\n"
                 "2(banana): 0 0 3 4 4\n"
                 "3(cherry): 0 0 3 4 5\n",
                 buffer_text(&out));
    check_size("table counts as solve", 1, knap.solves);
    check_i64("table last capacity", 4, knap.last_capacity);
    check_i64("table last value", 5, knap.last_value);
    check_i64("table last weight", 4, knap.last_weight);
    check_size("table last chosen count", 1, knap.last_chosen.count);
    buffer_reset(&out);

    kn_knapsack empty;
    kn_knapsack_init(&empty);
    check("empty table 3", kn_knapsack_table(&empty, 3, &out, &message));
    check_string("empty table 3 text", "0: 0 0 0 0\n", buffer_text(&out));
    buffer_reset(&out);
    check("empty table 0", kn_knapsack_table(&empty, 0, &out, &message));
    check_string("empty table 0 text", "0: 0\n", buffer_text(&out));
    buffer_reset(&out);

    kn_knapsack zero;
    kn_knapsack_init(&zero);
    add_item(&zero, "feather", 0, 7);
    add_item(&zero, "rock", 2, 5);
    check("zero-weight table", kn_knapsack_table(&zero, 3, &out, &message));
    check_string("zero-weight table text",
                 "0: 0 0 0 0\n"
                 "1(feather): 7 7 7 7\n"
                 "2(rock): 7 7 12 12\n",
                 buffer_text(&out));
    buffer_reset(&out);

    /* Exact 2000-cell table is allowed. */
    kn_knapsack limit;
    kn_knapsack_init(&limit);
    for (int index = 0; index < 9; index++) {
        char name[8];
        snprintf(name, sizeof name, "i%d", index);
        add_item(&limit, name, 1, 1);
    }
    check("table 2000 cells allowed", kn_knapsack_table(&limit, 199, &out, &message));
    check_size("table 2000 item count", 9, limit.item_count);
    check_size("table 2000 solves", 1, limit.solves);
    check_i64("table 2000 value", 9, limit.last_value);
    buffer_reset(&out);

    /* 2013 cells is over the printed-table limit. */
    for (int index = 9; index < 10; index++) {
        add_item(&limit, "i9", 1, 1);
    }
    check("table 2013 cells fails", !kn_knapsack_table(&limit, 182, &out, &message));
    check_string("table 2013 message",
                 "table output is limited to 2000 cells (this table needs 2013).",
                 buffer_text(&message));
    check_size("table failed solves", 1, limit.solves);

    check("table output limit before build", !kn_knapsack_table(&empty, 1000000, &out, &message));
    check_string("table output limit message",
                 "table output is limited to 2000 cells (this table needs 1000001).",
                 buffer_text(&message));

    kn_knapsack_free(&limit);
    kn_knapsack_free(&zero);
    kn_knapsack_free(&empty);
    kn_knapsack_free(&knap);
    kn_buffer_free(&out);
    kn_buffer_free(&message);
}

/* -- overflow and limits -------------------------------------------------- */

static void overflow_and_limit_checks(void)
{
    kn_knapsack knap;
    kn_knapsack_init(&knap);
    kn_buffer out;
    kn_buffer message;
    kn_buffer_init(&out);
    kn_buffer_init(&message);

    add_item(&knap, "a", 1, KN_MAX_VALUE);
    add_item(&knap, "b", 1, 1);
    check("overflow solve fails", !kn_knapsack_solve(&knap, 2, &out, &message));
    check_string("overflow solve message", "value overflow on item 'b' at capacity 2.",
                 buffer_text(&message));
    check_size("overflow no solves", 0, knap.solves);
    check_size("overflow no dp cells", 0, knap.dp_cells);
    check_size("overflow no transitions", 0, knap.transitions);
    check_size("overflow no comparisons", 0, knap.comparisons);
    check_string("overflow no output", "", buffer_text(&out));

    kn_knapsack boundary;
    kn_knapsack_init(&boundary);
    add_item(&boundary, "a", 1, KN_MAX_VALUE - 1);
    add_item(&boundary, "b", 1, 1);
    check("boundary solve", kn_knapsack_solve(&boundary, 2, &out, &message));
    check_string("boundary line", "[a, b] = 9223372036854775807 (weight=2/2)\n",
                 buffer_text(&out));
    buffer_reset(&out);

    kn_knapsack cap5;
    kn_knapsack_init(&cap5);
    for (int index = 0; index < 4; index++) {
        char name[8];
        snprintf(name, sizeof name, "i%d", index);
        add_item(&cap5, name, 10, 1);
    }
    check("cell cap fails", !kn_knapsack_solve(&cap5, 1000000, &out, &message));
    check_string("cell cap message",
                 "DP table needs 5 x 1000001 = 5000005 cells, exceeding the 4000000-cell limit.",
                 buffer_text(&message));
    check_size("cell cap no solves", 0, cap5.solves);

    kn_knapsack cap4;
    kn_knapsack_init(&cap4);
    for (int index = 0; index < 3; index++) {
        char name[8];
        snprintf(name, sizeof name, "i%d", index);
        add_item(&cap4, name, 10, 1);
    }
    check("cell cap boundary solve", kn_knapsack_solve(&cap4, 999999, &out, &message));
    check_string("cell cap boundary line", "[i0, i1, i2] = 3 (weight=30/999999)\n",
                 buffer_text(&out));
    check_size("cell cap boundary cells", (size_t)KN_MAX_CELLS, cap4.dp_cells);
    buffer_reset(&out);

    check("constants", KN_MAX_VALUE == 9223372036854775807LL && KN_MAX_CAPACITY == 1000000LL
                       && KN_MAX_CELLS == 4000000ULL && KN_MAX_TABLE_CELLS == 2000ULL);

    kn_knapsack_free(&cap4);
    kn_knapsack_free(&cap5);
    kn_knapsack_free(&boundary);
    kn_knapsack_free(&knap);
    kn_buffer_free(&out);
    kn_buffer_free(&message);
}

/* -- independent brute-force reference ------------------------------------ */

static int64_t brute_best(const kn_knapsack *knap, size_t count, int64_t capacity)
{
    int64_t best = 0;
    uint64_t total = 1ULL << count;
    for (uint64_t mask = 0; mask < total; mask++) {
        int64_t weight = 0;
        int64_t value = 0;
        for (size_t index = 0; index < count; index++) {
            if (mask & (1ULL << index)) {
                weight += knap->items[index].weight;
                value += knap->items[index].value;
            }
        }
        if (weight <= capacity && value > best) {
            best = value;
        }
    }
    return best;
}

/* Deterministic LCG for reproducible random instances. */
static uint64_t next_random(uint64_t *state)
{
    *state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (*state >> 33);
}

static void randomized_checks(void)
{
    uint64_t state = 20261228ULL;
    for (int case_index = 0; case_index < 60; case_index++) {
        size_t count = (size_t)(next_random(&state) % 7);
        int64_t capacity = (int64_t)(next_random(&state) % 13);
        kn_knapsack knap;
        kn_knapsack_init(&knap);
        kn_buffer message;
        kn_buffer out;
        kn_buffer expected;
        kn_buffer_init(&message);
        kn_buffer_init(&out);
        kn_buffer_init(&expected);
        for (size_t index = 0; index < count; index++) {
            char name[16];
            snprintf(name, sizeof name, "i%zu", index);
            int64_t weight = (int64_t)(next_random(&state) % 6);
            int64_t value = (int64_t)(next_random(&state) % 9);
            add_item(&knap, name, weight, value);
        }
        int64_t expected_value = brute_best(&knap, count, capacity);

        /* Prefer-skip reconstruction by brute force. */
        size_t chosen_stack[8];
        size_t chosen_count = 0;
        int64_t remaining = capacity;
        int64_t value = expected_value;
        size_t i = count;
        while (i > 0) {
            if (brute_best(&knap, i - 1, remaining) == value) {
                i--;
            } else {
                const kn_item *item = &knap.items[i - 1];
                chosen_stack[chosen_count++] = i - 1;
                remaining -= item->weight;
                value -= item->value;
                i--;
            }
        }
        (void)kn_buffer_append_char(&expected, '[');
        for (size_t k = 0; k < chosen_count; k++) {
            const kn_item *item = &knap.items[chosen_stack[chosen_count - 1 - k]];
            if (k > 0) {
                (void)kn_buffer_append(&expected, ", ");
            }
            (void)kn_buffer_append_n(&expected, item->name, item->name_len);
        }
        (void)kn_buffer_append(&expected, "] = ");
        (void)kn_buffer_append_i64(&expected, expected_value);
        (void)kn_buffer_append(&expected, " (weight=");
        (void)kn_buffer_append_i64(&expected, capacity - remaining);
        (void)kn_buffer_append_char(&expected, '/');
        (void)kn_buffer_append_i64(&expected, capacity);
        (void)kn_buffer_append(&expected, ")\n");

        bool ok = kn_knapsack_solve(&knap, capacity, &out, &message);
        checks_run++;
        if (!ok || strcmp(buffer_text(&out), buffer_text(&expected)) != 0
            || knap.last_value != expected_value || knap.last_weight != capacity - remaining
            || knap.last_chosen.count != chosen_count) {
            checks_failed++;
            fprintf(stderr, "FAIL: random case %d\n  expected <%s>\n  but was  <%s>\n",
                    case_index, buffer_text(&expected), buffer_text(&out));
        }
        kn_buffer_free(&expected);
        kn_buffer_free(&out);
        kn_buffer_free(&message);
        kn_knapsack_free(&knap);
    }

    /* Random fill counters. */
    state = 16016ULL;
    for (int case_index = 0; case_index < 30; case_index++) {
        size_t count = (size_t)(next_random(&state) % 6);
        int64_t capacity = (int64_t)(next_random(&state) % 10);
        kn_knapsack knap;
        kn_knapsack_init(&knap);
        kn_buffer out;
        kn_buffer message;
        kn_buffer_init(&out);
        kn_buffer_init(&message);
        int64_t weights[8];
        int64_t expected_comparisons = 0;
        for (size_t index = 0; index < count; index++) {
            char name[16];
            snprintf(name, sizeof name, "x%zu", index);
            weights[index] = (int64_t)(next_random(&state) % 5);
            add_item(&knap, name, weights[index], (int64_t)(next_random(&state) % 5));
            int64_t span = capacity - weights[index] + 1;
            if (span > 0) {
                expected_comparisons += span;
            }
        }
        bool ok = kn_knapsack_solve(&knap, capacity, &out, &message);
        checks_run++;
        if (!ok || knap.dp_cells != (count + 1) * (size_t)(capacity + 1)
            || knap.transitions != count * (size_t)(capacity + 1)
            || knap.comparisons != (size_t)expected_comparisons) {
            checks_failed++;
            fprintf(stderr, "FAIL: random counters %d\n", case_index);
        }
        kn_buffer_free(&out);
        kn_buffer_free(&message);
        kn_knapsack_free(&knap);
    }

    /* Random tables against an independent 2-D reference. */
    state = 4242ULL;
    for (int case_index = 0; case_index < 25; case_index++) {
        size_t count = (size_t)(next_random(&state) % 5);
        int64_t capacity = (int64_t)(next_random(&state) % 8);
        kn_knapsack knap;
        kn_knapsack_init(&knap);
        kn_buffer out;
        kn_buffer message;
        kn_buffer expected;
        kn_buffer_init(&out);
        kn_buffer_init(&message);
        kn_buffer_init(&expected);
        int64_t weight[8];
        int64_t value[8];
        for (size_t index = 0; index < count; index++) {
            char name[16];
            snprintf(name, sizeof name, "i%zu", index);
            weight[index] = (int64_t)(next_random(&state) % 5);
            value[index] = (int64_t)(next_random(&state) % 9);
            add_item(&knap, name, weight[index], value[index]);
        }
        int64_t table[9][10];
        memset(table, 0, sizeof table);
        size_t cols = (size_t)capacity + 1;
        for (size_t i = 1; i <= count; i++) {
            for (size_t c = 0; c < cols; c++) {
                int64_t skip = table[i - 1][c];
                int64_t take = -1;
                if (weight[i - 1] <= (int64_t)c) {
                    take = table[i - 1][c - (size_t)weight[i - 1]] + value[i - 1];
                }
                table[i][c] = take > skip ? take : skip;
            }
        }
        for (size_t i = 0; i <= count; i++) {
            if (i == 0) {
                (void)kn_buffer_append(&expected, "0: ");
            } else {
                char label[24];
                snprintf(label, sizeof label, "%zu(i%zu): ", i, i - 1);
                (void)kn_buffer_append(&expected, label);
            }
            for (size_t c = 0; c < cols; c++) {
                if (c > 0) {
                    (void)kn_buffer_append_char(&expected, ' ');
                }
                (void)kn_buffer_append_i64(&expected, table[i][c]);
            }
            (void)kn_buffer_append_char(&expected, '\n');
        }
        bool ok = kn_knapsack_table(&knap, capacity, &out, &message);
        checks_run++;
        if (!ok || strcmp(buffer_text(&out), buffer_text(&expected)) != 0
            || knap.last_value != table[count][capacity]) {
            checks_failed++;
            fprintf(stderr, "FAIL: random table %d\n  expected <%s>\n  but was  <%s>\n",
                    case_index, buffer_text(&expected), buffer_text(&out));
        }
        kn_buffer_free(&expected);
        kn_buffer_free(&out);
        kn_buffer_free(&message);
        kn_knapsack_free(&knap);
    }
}

/* -- stress --------------------------------------------------------------- */

static void stress_checks(void)
{
    /* 40 items, capacity 200 against a reference DP. */
    kn_knapsack knap;
    kn_knapsack_init(&knap);
    for (int index = 0; index < 40; index++) {
        char name[16];
        snprintf(name, sizeof name, "item%02d", index);
        add_item(&knap, name, (index % 7) + 1, (index % 5) + 2);
    }
    static int64_t reference[41][201];
    memset(reference, 0, sizeof reference);
    for (size_t i = 1; i <= 40; i++) {
        for (size_t c = 0; c <= 200; c++) {
            int64_t skip = reference[i - 1][c];
            int64_t take = -1;
            if ((size_t)knap.items[i - 1].weight <= c) {
                take = reference[i - 1][c - (size_t)knap.items[i - 1].weight]
                       + knap.items[i - 1].value;
            }
            reference[i][c] = take > skip ? take : skip;
        }
    }
    kn_buffer out;
    kn_buffer message;
    kn_buffer_init(&out);
    kn_buffer_init(&message);
    check("stress 40 items solve", kn_knapsack_solve(&knap, 200, &out, &message));
    check_i64("stress 40 items value", reference[40][200], knap.last_value);
    check_size("stress 40 items dp cells", 41 * 201, knap.dp_cells);
    check("stress 40 items line has value", strstr(buffer_text(&out), "= 160 (weight=") != NULL);
    buffer_reset(&out);
    kn_knapsack_free(&knap);

    /* 20 solves with removals. */
    kn_knapsack churn;
    kn_knapsack_init(&churn);
    for (int index = 0; index < 30; index++) {
        char name[16];
        snprintf(name, sizeof name, "k%02d", index);
        add_item(&churn, name, index % 9, index % 11);
    }
    size_t expected_cells = 0;
    for (int round = 0; round < 20; round++) {
        int64_t capacity = 5 + round;
        check("churn solve", kn_knapsack_solve(&churn, capacity, &out, &message));
        buffer_reset(&out);
        expected_cells += (churn.item_count + 1) * (size_t)(capacity + 1);
        if (round % 2 == 0) {
            char name[16];
            snprintf(name, sizeof name, "k%02d", round);
            check("churn remove", kn_knapsack_remove(&churn, slice_of(name), &message));
        }
    }
    check_size("churn solves", 20, churn.solves);
    check_size("churn cells", expected_cells, churn.dp_cells);
    kn_knapsack_free(&churn);

    /* Capacity 5000 with 10 items (proportional values, tie through skip). */
    kn_knapsack wide;
    kn_knapsack_init(&wide);
    for (int index = 0; index < 10; index++) {
        char name[8];
        snprintf(name, sizeof name, "w%d", index);
        add_item(&wide, name, (index + 1) * 100, (index + 1) * 7);
    }
    check("stress capacity 5000 solve", kn_knapsack_solve(&wide, 5000, &out, &message));
    check_string("stress capacity 5000 line",
                 "[w0, w1, w2, w3, w5, w6, w7, w8, w9] = 350 (weight=5000/5000)\n",
                 buffer_text(&out));
    check_size("stress capacity 5000 cells", 11 * 5001, wide.dp_cells);
    buffer_reset(&out);
    kn_knapsack_free(&wide);

    kn_buffer_free(&out);
    kn_buffer_free(&message);
}

/* -- source --------------------------------------------------------------- */

static void source_checks(void)
{
    kn_buffer error;
    kn_buffer_init(&error);
    kn_source source;

    check("decode plain ascii",
          kn_source_from_bytes((const unsigned char *)"add a 1 2\n", 10, "x", &source, &error));
    check_size("ascii line count", 1, source.line_count);
    check("ascii line text", source.lines[0].len == 9 && memcmp(source.lines[0].ptr, "add a 1 2", 9) == 0);
    kn_source_free(&source);

    const char *korean = "add 안녕 1 2\nadd \xf0\x9f\x91\x8b 3 4\n";
    check("decode korean and emoji",
          kn_source_from_bytes((const unsigned char *)korean, strlen(korean), "x", &source, &error));
    check_size("korean line count", 2, source.line_count);
    kn_source_free(&source);

    const unsigned char bom[] = {0xEF, 0xBB, 0xBF, 'a', '\n'};
    check("decode drops one leading bom",
          kn_source_from_bytes(bom, sizeof bom, "x", &source, &error));
    check("bom line length", source.lines[0].len == 1 && source.lines[0].ptr[0] == 'a');
    kn_source_free(&source);

    const unsigned char double_bom[] = {0xEF, 0xBB, 0xBF, 0xEF, 0xBB, 0xBF, 'a'};
    check("decode keeps second bom",
          kn_source_from_bytes(double_bom, sizeof double_bom, "x", &source, &error));
    check("second bom kept length", source.text_len == 4
          && memcmp(source.text, "\xef\xbb\xbf" "a", 4) == 0);
    kn_source_free(&source);

    const unsigned char bom_only[] = {0xEF, 0xBB, 0xBF};
    check("decode bom only",
          kn_source_from_bytes(bom_only, sizeof bom_only, "x", &source, &error));
    check_size("bom only length", 0, source.text_len);
    kn_source_free(&source);

    const unsigned char bad[] = {'o', 'k', '\n', 0xFF};
    check("decode invalid bytes fails",
          !kn_source_from_bytes(bad, sizeof bad, "s.knap", &source, &error));
    check_message("decode invalid message", "'s.knap' is not valid UTF-8 (byte offset 3).",
                  &error);

    const unsigned char bad_korean[] = {0xEA, 0xB0, 0x80, 0xEA, 0xB0};
    check("decode invalid after korean fails",
          !kn_source_from_bytes(bad_korean, sizeof bad_korean, "<stdin>", &source, &error));
    check_message("decode invalid korean message",
                  "'<stdin>' is not valid UTF-8 (byte offset 3).", &error);

    const unsigned char overlong[] = {0xC0, 0x80};
    const unsigned char surrogate[] = {0xED, 0xA0, 0x80};
    const unsigned char too_large[] = {0xF4, 0x90, 0x80, 0x80};
    check("decode overlong rejected",
          !kn_source_from_bytes(overlong, sizeof overlong, "x", &source, &error));
    check("decode surrogate rejected",
          !kn_source_from_bytes(surrogate, sizeof surrogate, "x", &source, &error));
    check("decode too large rejected",
          !kn_source_from_bytes(too_large, sizeof too_large, "x", &source, &error));

    const unsigned char nul[] = {'a', 0, 'b'};
    check("decode nul byte valid",
          kn_source_from_bytes(nul, sizeof nul, "x", &source, &error));
    check_size("nul text length", 3, source.text_len);
    kn_source_free(&source);

    /* Line splitting: LF, CRLF and bare CR. */
    const char *lines_text = "a\r\nb\rc\nd";
    check("split mixed terminators",
          kn_source_from_bytes((const unsigned char *)lines_text, strlen(lines_text), "x",
                               &source, &error));
    check_size("mixed terminator line count", 4, source.line_count);
    check("mixed terminator first", source.lines[0].len == 1 && source.lines[0].ptr[0] == 'a');
    check("mixed terminator last", source.lines[3].len == 1 && source.lines[3].ptr[0] == 'd');
    kn_source_free(&source);

    const char *blank_lines = "a\n\n\r\nb\n";
    check("split keeps blank lines",
          kn_source_from_bytes((const unsigned char *)blank_lines, strlen(blank_lines), "x",
                               &source, &error));
    check_size("blank line count", 4, source.line_count);
    check("blank line empty", source.lines[1].len == 0 && source.lines[2].len == 0);
    kn_source_free(&source);

    check("split empty text",
          kn_source_from_bytes((const unsigned char *)"", 0, "x", &source, &error));
    check_size("empty text line count", 0, source.line_count);
    kn_source_free(&source);

    kn_buffer_free(&error);
}

/* -- parser --------------------------------------------------------------- */

static void parser_checks(void)
{
    kn_buffer error;
    kn_buffer_init(&error);
    kn_source source;
    kn_program program;

    /* Code-point column of a number error with non-ASCII names. */
    const char *script = "add 한글 -3 5\n";
    check("parse weight error script decodes",
          kn_source_from_bytes((const unsigned char *)script, strlen(script), "<test>",
                               &source, &error));
    check("parse weight error fails", !kn_parse_source(&source, &program, &error));
    check_message("parse weight error message",
                  "<test>: line 1, column 8: invalid weight '-3': expected a non-negative integer.",
                  &error);
    kn_source_free(&source);

    const char *script2 = "add 한글 2 -5\n";
    check("parse value error script decodes",
          kn_source_from_bytes((const unsigned char *)script2, strlen(script2), "<test>",
                               &source, &error));
    check("parse value error fails", !kn_parse_source(&source, &program, &error));
    check_message("parse value error message",
                  "<test>: line 1, column 10: invalid value '-5': expected a non-negative integer.",
                  &error);
    kn_source_free(&source);

    const char *script3 = "solve 한글\n";
    check("parse capacity error script decodes",
          kn_source_from_bytes((const unsigned char *)script3, strlen(script3), "<test>",
                               &source, &error));
    check("parse capacity error fails", !kn_parse_source(&source, &program, &error));
    check_message("parse capacity error message",
                  "<test>: line 1, column 7: invalid capacity '한글': expected a non-negative integer.",
                  &error);
    kn_source_free(&source);

    const char *script4 = "solve 1000001\n";
    check("parse capacity exceeds script decodes",
          kn_source_from_bytes((const unsigned char *)script4, strlen(script4), "<test>",
                               &source, &error));
    check("parse capacity exceeds fails", !kn_parse_source(&source, &program, &error));
    check_message("parse capacity exceeds message",
                  "<test>: line 1, column 7: invalid capacity '1000001': exceeds 1000000.",
                  &error);
    kn_source_free(&source);

    const char *script5 = "add a 9223372036854775808 1\n";
    check("parse weight exceeds script decodes",
          kn_source_from_bytes((const unsigned char *)script5, strlen(script5), "<test>",
                               &source, &error));
    check("parse weight exceeds fails", !kn_parse_source(&source, &program, &error));
    check_message("parse weight exceeds message",
                  "<test>: line 1, column 7: invalid weight '9223372036854775808': exceeds 9223372036854775807.",
                  &error);
    kn_source_free(&source);

    const char *script6 = "add a 1 9223372036854775808\n";
    check("parse value exceeds script decodes",
          kn_source_from_bytes((const unsigned char *)script6, strlen(script6), "<test>",
                               &source, &error));
    check("parse value exceeds fails", !kn_parse_source(&source, &program, &error));
    check_message("parse value exceeds message",
                  "<test>: line 1, column 9: invalid value '9223372036854775808': exceeds 9223372036854775807.",
                  &error);
    kn_source_free(&source);

    /* Every syntax error message. */
    check_error("unknown command", "  solve2 3\n", "<test>: line 1, column 3: unknown command 'solve2'.");
    check_error("remove missing arg", "remove\n", "<test>: line 1, column 7: remove requires an argument.");
    check_error("add missing args", "  add a 1\n", "<test>: line 1, column 6: add requires 3 arguments.");
    check_error("solve missing arg", "solve\n", "<test>: line 1, column 6: solve requires an argument.");
    check_error("size extra arg", "size now\n", "<test>: line 1, column 6: unexpected argument 'now'.");
    check_error("add extra arg", "add a 1 2 3\n", "<test>: line 1, column 11: unexpected argument '3'.");
    check_error("solve extra arg", "solve 5 6\n", "<test>: line 1, column 9: unexpected argument '6'.");
    check_error("sign rejected", "add a +1 2\n", "<test>: line 1, column 7: invalid weight '+1': expected a non-negative integer.");
    check_error("decimal rejected", "add a 1.5 2\n", "<test>: line 1, column 7: invalid weight '1.5': expected a non-negative integer.");
    check_error("first error stops parse", "add a 1 2\nnope\nx\n", "<test>: line 2, column 1: unknown command 'nope'.");
    check_error("error position after comment lines", "# c\n\nadd a 1 2\n  bogus\n", "<test>: line 4, column 3: unknown command 'bogus'.");

    /* Valid parse: comments, blanks, tabs and arguments. */
    const char *valid = "# c\n\nadd\tapple\t007\t0009\n  remove apple \ntable 7\nsize\n";
    check("valid script decodes",
          kn_source_from_bytes((const unsigned char *)valid, strlen(valid), "<test>",
                               &source, &error));
    check("valid script parses", kn_parse_source(&source, &program, &error));
    check_size("valid script op count", 4, program.count);
    check("op0 add", program.ops[0].kind == KN_ADD && program.ops[0].arg_count == 1
                     && program.ops[0].weight == 7 && program.ops[0].value == 9
                     && program.ops[0].line == 3 && program.ops[0].column == 1);
    check("op1 remove", program.ops[1].kind == KN_REMOVE && program.ops[1].arg_count == 1
                        && program.ops[1].line == 4 && program.ops[1].column == 3);
    check("op2 table", program.ops[2].kind == KN_TABLE && program.ops[2].capacity == 7
                       && program.ops[2].line == 5);
    check("op3 size", program.ops[3].kind == KN_SIZE && program.ops[3].line == 6);
    kn_program_free(&program);
    kn_source_free(&source);

    const char *hash_name = "add #tag 1 2\n";
    check("inline hash script decodes",
          kn_source_from_bytes((const unsigned char *)hash_name, strlen(hash_name), "<test>",
                               &source, &error));
    check("inline hash parses", kn_parse_source(&source, &program, &error));
    check("inline hash is name", program.count == 1 && program.ops[0].args[0].len == 4
          && memcmp(program.ops[0].args[0].ptr, "#tag", 4) == 0);
    kn_program_free(&program);
    kn_source_free(&source);

    const char *solve_zeros = "solve 0025\n";
    check("solve leading zeros script decodes",
          kn_source_from_bytes((const unsigned char *)solve_zeros, strlen(solve_zeros), "<test>",
                               &source, &error));
    check("solve leading zeros parses", kn_parse_source(&source, &program, &error));
    check_size("solve leading zeros capacity", 25, (size_t)program.ops[0].capacity);
    kn_program_free(&program);
    kn_source_free(&source);

    kn_buffer_free(&error);
}

/* -- engine --------------------------------------------------------------- */

static void engine_checks(void)
{
    kn_result result;
    kn_buffer error;
    kn_buffer_init(&error);

    check("empty script runs", run_text("", &result, &error));
    check_size("empty items", 0, result.items);
    check_size("empty operations", 0, result.operations);
    check("empty last absent", !result.has_last);
    check_size("empty chosen count", 0, result.last_chosen.count);
    check_string("empty output", "", buffer_text(&result.output));
    kn_result_free(&result);

    check("queries run", run_text(
              "add banana 3 4\nadd apple 2 3\nitems\nsize\nempty\ndump\n"
              "solve 4\ntable 2\nremove apple\nitems\nsize\nclear\nempty\nsize\nitems\n",
              &result, &error));
    check_string("queries output",
                 "[apple(w=2, v=3), banana(w=3, v=4)]\n"
                 "2\nfalse\n"
                 "1: apple (w=2, v=3)\n2: banana (w=3, v=4)\n"
                 "[banana] = 4 (weight=3/4)\n"
                 "0: 0 0 0\n1(apple): 0 0 3\n2(banana): 0 0 3\n"
                 "[banana(w=3, v=4)]\n1\ntrue\n0\n[]\n",
                 buffer_text(&result.output));
    check_size("queries items", 0, result.items);
    check_size("queries peak", 2, result.peak_items);
    check_size("queries operations", 15, result.operations);
    check_size("queries adds", 2, result.adds);
    check_size("queries removes", 1, result.removes);
    check_size("queries solves", 2, result.solves);
    check("queries cleared last", !result.has_last);
    kn_result_free(&result);

    check("counters and peak run", run_text(
              "add a 2 3\nadd b 2 4\nadd c 1 1\nsolve 3\nremove b\nsolve 2\nclear\nadd d 1 1\n",
              &result, &error));
    check_size("counters items", 1, result.items);
    check_size("counters peak", 3, result.peak_items);
    check_size("counters operations", 8, result.operations);
    check_size("counters adds", 4, result.adds);
    check_size("counters removes", 1, result.removes);
    check_size("counters solves", 2, result.solves);
    check_size("counters dp cells", 16 + 9, result.dp_cells);
    check_size("counters transitions", 12 + 6, result.transitions);
    check_size("counters comparisons", 7 + 3, result.comparisons);
    check_string("counters output", "[b, c] = 5 (weight=3/3)\n[a] = 3 (weight=2/2)\n",
                 buffer_text(&result.output));
    check("counters cleared last", !result.has_last);
    kn_result_free(&result);

    check("last results survive queries", run_text("add a 2 3\nsolve 2\nitems\nsize\nempty\ndump\n",
                                                   &result, &error));
    check("last present", result.has_last);
    check_i64("last capacity", 2, result.last_capacity);
    check_i64("last value", 3, result.last_value);
    check_i64("last weight", 2, result.last_weight);
    check_size("last chosen count", 1, result.last_chosen.count);
    check_string("last output", "[a] = 3 (weight=2/2)\n[a(w=2, v=3)]\n1\nfalse\n1: a (w=2, v=3)\n",
                 buffer_text(&result.output));
    kn_result_free(&result);

    check("table updates last", run_text("add a 1 2\nadd b 2 3\ntable 2\n", &result, &error));
    check("table last present", result.has_last);
    check_i64("table last capacity", 2, result.last_capacity);
    check_i64("table last value", 3, result.last_value);
    check_i64("table last weight", 2, result.last_weight);
    check_size("table last chosen", 1, result.last_chosen.count);
    check_string("table last chosen name",
                 "b", result.last_chosen.data.data + result.last_chosen.offsets[0]);
    kn_result_free(&result);

    check_error("duplicate item error", "  add a 1 2\nadd a 2 3\n",
                "<test>: line 2, column 1: item 'a' already exists.");
    check_error("missing remove error", "add a 1 2\n  remove b\n",
                "<test>: line 2, column 3: item 'b' does not exist.");
    check_error("overflow error position",
                "add a 1 9223372036854775807\nadd b 1 1\n  solve 2\n",
                "<test>: line 3, column 3: value overflow on item 'b' at capacity 2.");
    check_error("overflow table position",
                "add a 1 9223372036854775807\nadd b 1 1\ntable 2\n",
                "<test>: line 3, column 1: value overflow on item 'b' at capacity 2.");
    check_error("syntax error beats runtime", "add a 1 2\nadd a 1 2\nbogus\n",
                "<test>: line 3, column 1: unknown command 'bogus'.");
    check_error("failure stops remaining", "solve 3\nadd a 1 2\nadd a 1 2\nsolve 3\n",
                "<test>: line 3, column 1: item 'a' already exists.");
    check_error("failure no partial output", "add a 1 2\nsize\nadd a 1 2\nsize\n",
                "<test>: line 3, column 1: item 'a' already exists.");

    /* Cell cap and table output limit errors through the engine. */
    {
        kn_buffer script;
        kn_buffer_init(&script);
        for (int index = 0; index < 101; index++) {
            char line[32];
            snprintf(line, sizeof line, "add i%d 1 1\n", index);
            (void)kn_buffer_append(&script, line);
        }
        (void)kn_buffer_append(&script, "  solve 1000000\n");
        check("cell cap engine fails", !run_text(buffer_text(&script), &result, &error));
        check_message("cell cap engine message",
                      "<test>: line 102, column 3: DP table needs 102 x 1000001 = 102000102 cells, exceeding the 4000000-cell limit.",
                      &error);
        buffer_reset(&script);
        for (int index = 0; index < 10; index++) {
            char line[32];
            snprintf(line, sizeof line, "add i%d 1 1\n", index);
            (void)kn_buffer_append(&script, line);
        }
        (void)kn_buffer_append(&script, "  table 200\n");
        check("table limit engine fails", !run_text(buffer_text(&script), &result, &error));
        check_message("table limit engine message",
                      "<test>: line 11, column 3: table output is limited to 2000 cells (this table needs 2211).",
                      &error);
        kn_buffer_free(&script);
    }

    /* Korean error message with code-point columns. */
    check_error("korean duplicate",
                "  add 가 1 2\nadd 가 1 2\n",
                "<test>: line 2, column 1: item '가' already exists.");
    check_error("korean value column",
                "add 가 1 -2\n",
                "<test>: line 1, column 9: invalid value '-2': expected a non-negative integer.");
    check_error("utf8 invalid bytes error",
                "add a 1 2\n\xff\n",
                "'<test>' is not valid UTF-8 (byte offset 10).");

    /* NUL in error message bytes. */
    {
        const char script_nul[] = "add a\0b 1 2\nadd a\0b 1 2\n";
        const char expected[] = "<test>: line 2, column 1: item 'a\0b' already exists.";
        check_error_bytes("nul item error bytes", script_nul, sizeof script_nul - 1,
                          expected, sizeof expected - 1);
    }

    /* BOM and CRLF through the whole pipeline. */
    {
        const unsigned char bom_crlf[] = "\xef\xbb\xbf" "add a 1 2\r\nadd b 1 3\r\nsolve 1\r\n";
        check("bom crlf runs", run_bytes((const char *)bom_crlf, sizeof bom_crlf - 1,
                                         &result, &error));
        check_string("bom crlf output", "[b] = 3 (weight=1/1)\n", buffer_text(&result.output));
        kn_result_free(&result);
    }
    {
        const char *bare_cr = "add a 1 2\radd b 1 3\rsolve 1\r";
        check("bare cr runs", run_text(bare_cr, &result, &error));
        check_string("bare cr output", "[b] = 3 (weight=1/1)\n", buffer_text(&result.output));
        kn_result_free(&result);
    }

    kn_buffer_free(&error);
}

/* -- reports -------------------------------------------------------------- */

static void report_checks(void)
{
    kn_result result;
    kn_buffer error;
    kn_buffer out;
    kn_buffer_init(&error);
    kn_buffer_init(&out);

    check("render stats sample runs",
          run_text("add a 2 3\nadd b 3 4\nadd c 4 5\nsolve 7\n", &result, &error));
    check("render stats sample", kn_render_stats(&result, &out));
    check_string("stats sample text",
                 "items                 3\n"
                 "peakItems             3\n"
                 "operations            4\n"
                 "adds                  3\n"
                 "removes               0\n"
                 "solves                1\n"
                 "dpCells               32\n"
                 "transitions           24\n"
                 "comparisons           15\n"
                 "lastCapacity          7\n"
                 "lastValue             9\n"
                 "lastWeight            7\n"
                 "lastChosen            [b, c]\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("render json sample", kn_render_json(&result, &out));
    check_string("json sample text",
                 "{\n"
                 "  \"items\": 3,\n"
                 "  \"peakItems\": 3,\n"
                 "  \"operations\": 4,\n"
                 "  \"adds\": 3,\n"
                 "  \"removes\": 0,\n"
                 "  \"solves\": 1,\n"
                 "  \"dpCells\": 32,\n"
                 "  \"transitions\": 24,\n"
                 "  \"comparisons\": 15,\n"
                 "  \"lastCapacity\": 7,\n"
                 "  \"lastValue\": 9,\n"
                 "  \"lastWeight\": 7,\n"
                 "  \"lastChosen\": [\"b\", \"c\"]\n"
                 "}\n",
                 buffer_text(&out));
    buffer_reset(&out);
    kn_result_free(&result);

    /* Absent last values render as dashes and nulls. */
    check("render empty runs", run_text("", &result, &error));
    check("render stats empty", kn_render_stats(&result, &out));
    check_string("stats empty text",
                 "items                 0\n"
                 "peakItems             0\n"
                 "operations            0\n"
                 "adds                  0\n"
                 "removes               0\n"
                 "solves                0\n"
                 "dpCells               0\n"
                 "transitions           0\n"
                 "comparisons           0\n"
                 "lastCapacity          -\n"
                 "lastValue             -\n"
                 "lastWeight            -\n"
                 "lastChosen            -\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("render json empty", kn_render_json(&result, &out));
    check_string("json empty text",
                 "{\n"
                 "  \"items\": 0,\n"
                 "  \"peakItems\": 0,\n"
                 "  \"operations\": 0,\n"
                 "  \"adds\": 0,\n"
                 "  \"removes\": 0,\n"
                 "  \"solves\": 0,\n"
                 "  \"dpCells\": 0,\n"
                 "  \"transitions\": 0,\n"
                 "  \"comparisons\": 0,\n"
                 "  \"lastCapacity\": null,\n"
                 "  \"lastValue\": null,\n"
                 "  \"lastWeight\": null,\n"
                 "  \"lastChosen\": null\n"
                 "}\n",
                 buffer_text(&out));
    buffer_reset(&out);
    kn_result_free(&result);

    /* Empty chosen list renders as brackets and an empty array. */
    check("render empty-catalog solve runs", run_text("solve 0\n", &result, &error));
    check("render stats empty chosen", kn_render_stats(&result, &out));
    check_string("stats empty chosen text",
                 "items                 0\n"
                 "peakItems             0\n"
                 "operations            1\n"
                 "adds                  0\n"
                 "removes               0\n"
                 "solves                1\n"
                 "dpCells               1\n"
                 "transitions           0\n"
                 "comparisons           0\n"
                 "lastCapacity          0\n"
                 "lastValue             0\n"
                 "lastWeight            0\n"
                 "lastChosen            []\n",
                 buffer_text(&out));
    buffer_reset(&out);
    check("render json empty chosen", kn_render_json(&result, &out));
    check("json empty chosen array", strstr(buffer_text(&out), "  \"lastChosen\": []\n") != NULL);
    buffer_reset(&out);
    kn_result_free(&result);

    /* Large values. */
    check("render large values runs",
          run_text("add a 1 9223372036854775807\nsolve 1\n", &result, &error));
    check("render stats large", kn_render_stats(&result, &out));
    check("stats large value",
          strstr(buffer_text(&out), "lastValue             9223372036854775807\n") != NULL);
    buffer_reset(&out);
    check("render json large", kn_render_json(&result, &out));
    check("json large value",
          strstr(buffer_text(&out), "  \"lastValue\": 9223372036854775807,\n") != NULL);
    buffer_reset(&out);
    kn_result_free(&result);

    /* Escapes and non-ASCII stay readable in JSON. */
    check("render escaped names runs",
          run_text("add a\"b 2 3\nadd c 3 4\nsolve 5\n", &result, &error));
    check("render json escaped", kn_render_json(&result, &out));
    check("json escaped names",
          strstr(buffer_text(&out), "  \"lastChosen\": [\"a\\\"b\", \"c\"]\n") != NULL);
    buffer_reset(&out);
    kn_result_free(&result);

    check("render unicode runs",
          run_text("add 안녕 1 2\nadd \xee\x80\x80 1 3\nsolve 2\n", &result, &error));
    check("render json unicode", kn_render_json(&result, &out));
    check("json unicode readable",
          strstr(buffer_text(&out), "  \"lastChosen\": [\"안녕\", \"\xee\x80\x80\"]\n") != NULL);
    buffer_reset(&out);
    kn_result_free(&result);

    kn_buffer_free(&out);
    kn_buffer_free(&error);
}

int main(void)
{
    helper_checks();
    catalog_checks();
    solve_checks();
    table_checks();
    overflow_and_limit_checks();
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
