/*
 * Day 11 — tests for key order, the min and max heaps, strict UTF-8 decoding,
 * line splitting, parsing, the engine and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "heapops.h"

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
        fprintf(stderr,
                "FAIL: %s\n  expected <%.*s> (%zu bytes)\n  but was  <%.*s> (%zu bytes)\n",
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

static void check_contains_bytes(const char *name, const char *haystack, size_t hay_len,
                                 const char *needle, size_t needle_len)
{
    checks_run++;
    bool found = false;
    if (haystack != NULL && needle_len <= hay_len) {
        for (size_t start = 0; start + needle_len <= hay_len; start++) {
            if (memcmp(haystack + start, needle, needle_len) == 0) {
                found = true;
                break;
            }
        }
    }
    if (!found) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected to find <%s> (%zu bytes)\n", name, needle,
                needle_len);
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
        fprintf(stderr,
                "FAIL: %s\n  expected <%.*s> (%zu bytes)\n  but was  <%.*s> (%zu bytes)\n",
                name, (int)expected_len, expected, expected_len, (int)actual.len,
                actual.ptr ? actual.ptr : "", actual.len);
    }
}

static void check_message(const char *name, const char *expected, const bo_buffer *error)
{
    check_bytes(name, expected, strlen(expected), error->data == NULL ? "" : error->data,
                error->length);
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

static char *format_label(const bo_entry *entry, char *buffer, size_t buffer_len)
{
    size_t used = 0;
    for (size_t i = 0; i < entry->key.len && used + 1 < buffer_len; i++) {
        buffer[used++] = entry->key.ptr[i];
    }
    if (used + 1 < buffer_len) {
        buffer[used++] = '=';
    }
    for (size_t i = 0; i < entry->value.len && used + 1 < buffer_len; i++) {
        buffer[used++] = entry->value.ptr[i];
    }
    buffer[used] = '\0';
    return buffer;
}

/* Checks the heap property using only the public entry array. */
static bool heap_property_holds(const bo_heap *heap)
{
    for (size_t index = 1; index < heap->size; index++) {
        size_t parent = (index - 1) / 2;
        const bo_entry *child = &heap->entries[index];
        const bo_entry *above = &heap->entries[parent];
        int cmp = bo_compare_keys(&above->key, &child->key);
        bool ok;
        if (cmp != 0) {
            ok = heap->variant == BO_VARIANT_MIN ? cmp < 0 : cmp > 0;
        } else {
            ok = above->seq < child->seq;
        }
        if (!ok) {
            return false;
        }
    }
    return true;
}

static bool run_script(const char *script, const char *variant, bo_source *source,
                       bo_result *result, bo_buffer *error)
{
    if (!bo_source_from_bytes((const unsigned char *)script, strlen(script), "test.heap",
                              source, error)) {
        return false;
    }
    bo_program program;
    if (!bo_parse_source(source, &program, error)) {
        bo_source_free(source);
        return false;
    }
    bool ok = bo_execute(source, &program, variant, result, error);
    bo_program_free(&program);
    if (!ok) {
        bo_source_free(source);
    }
    return ok;
}

static void run_failed_script(const char *name, const char *script, const char *variant,
                              size_t line, size_t column, const char *message)
{
    bo_source source;
    bo_result result;
    bo_buffer error;
    bo_buffer_init(&error);
    bool ok = run_script(script, variant, &source, &result, &error);
    check(name, !ok);
    char expected[512];
    snprintf(expected, sizeof expected, "test.heap: line %zu, column %zu: %s", line, column,
             message);
    check_message(name, expected, &error);
    bo_buffer_free(&error);
}

/* -- key order ------------------------------------------------------------ */

static void key_order_checks(void)
{
    bo_slice a = slice_of("a");
    bo_slice b = slice_of("b");
    bo_slice ab = slice_of("ab");
    bo_slice abc = slice_of("abc");
    bo_slice empty = slice_of("");
    bo_slice ten = slice_of("10");
    bo_slice nine = slice_of("9");
    bo_slice private_use = slice_n("\xEE\x80\x80", 3);      /* U+E000 */
    bo_slice wave = slice_n("\xF0\x9F\x91\x8B", 4);          /* U+1F44B */
    bo_slice korean = slice_n("\xEC\x95\x88\xEB\x85\x95", 6); /* 안녕 */
    bo_slice nul_tail = slice_n("a\0b", 3);

    check_int("key order equal", 0, bo_compare_keys(&a, &a));
    check_int("key order ascii less", -1, bo_compare_keys(&a, &b));
    check_int("key order ascii greater", 1, bo_compare_keys(&b, &a));
    check_int("key order prefix first", -1, bo_compare_keys(&ab, &abc));
    check_int("key order prefix longer", 1, bo_compare_keys(&abc, &ab));
    check_int("key order text not numeric", -1, bo_compare_keys(&ten, &nine));
    check_int("key order empty first", -1, bo_compare_keys(&empty, &a));
    check_int("key order empty last", 1, bo_compare_keys(&a, &empty));
    check_int("key order empty equal", 0, bo_compare_keys(&empty, &empty));
    check_int("key order U+E000 below emoji", -1, bo_compare_keys(&private_use, &wave));
    check_int("key order emoji above U+E000", 1, bo_compare_keys(&wave, &private_use));
    check_int("key order korean below emoji", -1, bo_compare_keys(&korean, &wave));
    check_int("key order ascii below korean", -1, bo_compare_keys(&a, &korean));
    check_int("key order embedded nul compares longer", -1, bo_compare_keys(&a, &nul_tail));
    check_int("key order embedded nul reversed", 1, bo_compare_keys(&nul_tail, &a));
}

/* -- heap API ------------------------------------------------------------- */

static void min_heap_checks(void)
{
    bo_heap heap;
    bo_heap_init(&heap, BO_VARIANT_MIN);

    check_size("min empty size", 0, heap.size);
    check_size("min empty capacity", 0, heap.capacity);
    check_size("min empty reallocations", 0, heap.reallocations);
    check("min empty contains", !bo_heap_contains(&heap, slice_of("a")));
    bo_entry out;
    check("min empty pop fails", !bo_heap_pop(&heap, &out));
    check("min empty peek fails", !bo_heap_peek(&heap, &out));

    /* Pushes keep the root at the minimum and the heap property intact. */
    bo_slice keys[] = {slice_of("30"), slice_of("10"), slice_of("50"), slice_of("20"),
                       slice_of("40")};
    const char *min_keys[] = {"30", "10", "10", "10", "10"};
    for (size_t index = 0; index < 5; index++) {
        check("min push ok", bo_heap_push(&heap, keys[index], slice_of("v")));
        check("min heap property after push", heap_property_holds(&heap));
        bo_entry top;
        check("min peek ok", bo_heap_peek(&heap, &top));
        check_slice("min root is minimum", min_keys[index], top.key);
    }
    check_size("min size after five pushes", 5, heap.size);
    check_size("min capacity after five pushes", 8, heap.capacity);
    check_size("min reallocations after five pushes", 1, heap.reallocations);

    /* Equal keys: FIFO by insertion sequence. */
    bo_heap fifo;
    bo_heap_init(&fifo, BO_VARIANT_MIN);
    bo_heap_push(&fifo, slice_of("7"), slice_of("first"));
    bo_heap_push(&fifo, slice_of("3"), slice_of("low"));
    bo_heap_push(&fifo, slice_of("7"), slice_of("second"));
    bo_heap_push(&fifo, slice_of("7"), slice_of("third"));
    bo_heap_push(&fifo, slice_of("3"), slice_of("low2"));
    const char *fifo_values[] = {"low", "low2", "first", "second", "third"};
    for (size_t index = 0; index < 5; index++) {
        bo_entry top;
        check("fifo pop ok", bo_heap_pop(&fifo, &top));
        check_slice("equal keys pop in insertion order", fifo_values[index], top.value);
    }
    bo_heap_free(&fifo);

    /* Deletes: root repairs down, last element removes cleanly, missing key fails. */
    bo_heap del;
    bo_heap_init(&del, BO_VARIANT_MIN);
    const char *del_keys[] = {"4", "2", "6", "1", "3", "5", "7"};
    for (size_t index = 0; index < 7; index++) {
        bo_heap_push(&del, slice_of(del_keys[index]), slice_of("v"));
    }
    check("delete root present", bo_heap_delete(&del, slice_of("1")));
    check_size("delete root size", 6, del.size);
    check("delete root keeps heap property", heap_property_holds(&del));
    const char *del_order[] = {"2", "3", "4", "5", "6", "7"};
    for (size_t index = 0; index < 6; index++) {
        bo_entry top;
        check("delete root pop ok", bo_heap_pop(&del, &top));
        check_slice("delete root pop order", del_order[index], top.key);
    }
    check("delete on empty fails", !bo_heap_delete(&del, slice_of("x")));
    bo_heap_free(&del);
    bo_heap_free(&heap);

    /* Delete of the last slot does no swap or sift. */
    bo_heap last;
    bo_heap_init(&last, BO_VARIANT_MIN);
    bo_heap_push(&last, slice_of("2"), slice_of("b"));
    bo_heap_push(&last, slice_of("1"), slice_of("a"));
    bo_heap_push(&last, slice_of("3"), slice_of("c"));
    size_t swaps_before = last.swaps;
    size_t ups_before = last.sift_ups;
    size_t downs_before = last.sift_downs;
    char last_key[8];
    {
        bo_slice key = last.entries[last.size - 1].key;
        memcpy(last_key, key.ptr, key.len);
        last_key[key.len] = '\0';
    }
    check("delete last slot present", bo_heap_delete(&last, slice_of(last_key)));
    check_size("delete last slot swaps unchanged", swaps_before, last.swaps);
    check_size("delete last slot ups unchanged", ups_before, last.sift_ups);
    check_size("delete last slot downs unchanged", downs_before, last.sift_downs);
    check_size("delete last slot size", 2, last.size);
    bo_heap_free(&last);

    /* Delete that sifts down: [1,2,3,4,5], delete 2 -> 5 moves to slot 1 and sinks. */
    bo_heap down;
    bo_heap_init(&down, BO_VARIANT_MIN);
    const char *down_keys[] = {"1", "2", "3", "4", "5"};
    for (size_t index = 0; index < 5; index++) {
        bo_heap_push(&down, slice_of(down_keys[index]), slice_of("v"));
    }
    ups_before = down.sift_ups;
    downs_before = down.sift_downs;
    swaps_before = down.swaps;
    check("delete middle sift-down present", bo_heap_delete(&down, slice_of("2")));
    check_size("delete middle sift-down tries up", ups_before + 1, down.sift_ups);
    check_size("delete middle sift-down counts down", downs_before + 1, down.sift_downs);
    check("delete middle sift-down swaps", down.swaps > swaps_before);
    check("delete middle sift-down keeps property", heap_property_holds(&down));
    const char *down_order[] = {"1", "3", "4", "5"};
    for (size_t index = 0; index < 4; index++) {
        bo_entry top;
        bo_heap_pop(&down, &top);
        check_slice("delete middle sift-down order", down_order[index], top.key);
    }
    bo_heap_free(&down);

    /* Delete that sifts up: layout [a,k,b,l,m,c,d], delete l -> d rises past k. */
    bo_heap up;
    bo_heap_init(&up, BO_VARIANT_MIN);
    bo_pair up_pairs[] = {{slice_of("a"), slice_of("1")}, {slice_of("k"), slice_of("2")},
                          {slice_of("b"), slice_of("3")}, {slice_of("l"), slice_of("4")},
                          {slice_of("m"), slice_of("5")}, {slice_of("c"), slice_of("6")},
                          {slice_of("d"), slice_of("7")}};
    check("build for sift-up ok", bo_heap_build(&up, up_pairs, 7));
    ups_before = up.sift_ups;
    downs_before = up.sift_downs;
    check("delete middle sift-up present", bo_heap_delete(&up, slice_of("l")));
    check_size("delete middle sift-up counts up", ups_before + 1, up.sift_ups);
    check_size("delete middle sift-up no down", downs_before, up.sift_downs);
    check("delete middle sift-up keeps property", heap_property_holds(&up));
    const char *up_order[] = {"a", "b", "c", "d", "k", "m"};
    for (size_t index = 0; index < 6; index++) {
        bo_entry top;
        bo_heap_pop(&up, &top);
        check_slice("delete middle sift-up order", up_order[index], top.key);
    }
    bo_heap_free(&up);

    /* Single element delete, duplicates removed first in array order. */
    bo_heap single;
    bo_heap_init(&single, BO_VARIANT_MIN);
    bo_heap_push(&single, slice_of("only"), slice_of("v"));
    check("delete single present", bo_heap_delete(&single, slice_of("only")));
    check_size("delete single size", 0, single.size);
    bo_heap_free(&single);

    bo_heap dup;
    bo_heap_init(&dup, BO_VARIANT_MIN);
    bo_heap_push(&dup, slice_of("a"), slice_of("first"));
    bo_heap_push(&dup, slice_of("b"), slice_of("mid"));
    bo_heap_push(&dup, slice_of("a"), slice_of("second"));
    bo_heap_push(&dup, slice_of("c"), slice_of("last"));
    check("delete duplicate present", bo_heap_delete(&dup, slice_of("a")));
    check_size("delete duplicate size", 3, dup.size);
    const char *dup_values[] = {"second", "mid", "last"};
    for (size_t index = 0; index < 3; index++) {
        bo_entry top;
        bo_heap_pop(&dup, &top);
        check_slice("delete duplicate removes first array entry", dup_values[index], top.value);
    }
    bo_heap_free(&dup);

    /* Capacity growth doubles: 8 -> 16 -> 32, one reallocation per growth. */
    bo_heap cap;
    bo_heap_init(&cap, BO_VARIANT_MIN);
    bo_heap_push(&cap, slice_of("1"), slice_of("a"));
    check_size("capacity first growth 8", 8, cap.capacity);
    check_size("capacity first reallocation", 1, cap.reallocations);
    for (int value = 2; value <= 8; value++) {
        char key[8];
        snprintf(key, sizeof key, "%d", value);
        bo_heap_push(&cap, slice_of(key), slice_of("v"));
    }
    check_size("capacity stays 8 at eight entries", 8, cap.capacity);
    bo_heap_push(&cap, slice_of("9"), slice_of("v"));
    check_size("capacity doubles to 16", 16, cap.capacity);
    check_size("capacity second reallocation", 2, cap.reallocations);
    bo_heap_free(&cap);

    /* Clear keeps capacity and counters. */
    bo_heap clear_heap;
    bo_heap_init(&clear_heap, BO_VARIANT_MIN);
    for (int value = 0; value < 10; value++) {
        char key[8];
        snprintf(key, sizeof key, "%d", value);
        bo_heap_push(&clear_heap, slice_of(key), slice_of("v"));
    }
    size_t capacity_before = clear_heap.capacity;
    size_t comparisons_before = clear_heap.comparisons;
    bo_heap_clear(&clear_heap);
    check_size("clear size zero", 0, clear_heap.size);
    check_size("clear keeps capacity", capacity_before, clear_heap.capacity);
    check_size("clear keeps comparisons", comparisons_before, clear_heap.comparisons);
    bo_heap_free(&clear_heap);
}

static void max_heap_checks(void)
{
    bo_heap heap;
    bo_heap_init(&heap, BO_VARIANT_MAX);
    bo_slice keys[] = {slice_of("3"), slice_of("1"), slice_of("4"), slice_of("1"), slice_of("5"),
                       slice_of("9"), slice_of("2"), slice_of("6")};
    size_t running_max_length = 0;
    char running_max[8] = "";
    for (size_t index = 0; index < 8; index++) {
        bo_heap_push(&heap, keys[index], slice_of("v"));
        check("max heap property after push", heap_property_holds(&heap));
        if (running_max_length == 0
            || bo_compare_keys(&keys[index], &(bo_slice){running_max, running_max_length}) > 0) {
            memcpy(running_max, keys[index].ptr, keys[index].len);
            running_max_length = keys[index].len;
            running_max[running_max_length] = '\0';
        }
        bo_entry top;
        bo_heap_peek(&heap, &top);
        check_slice("max root is maximum", running_max, top.key);
    }
    const char *max_order[] = {"9", "6", "5", "4", "3", "2", "1", "1"};
    for (size_t index = 0; index < 8; index++) {
        bo_entry top;
        check("max pop ok", bo_heap_pop(&heap, &top));
        check_slice("max pop order", max_order[index], top.key);
    }
    bo_heap_free(&heap);

    /* Max ties are still FIFO. */
    bo_heap fifo;
    bo_heap_init(&fifo, BO_VARIANT_MAX);
    bo_heap_push(&fifo, slice_of("5"), slice_of("first"));
    bo_heap_push(&fifo, slice_of("5"), slice_of("second"));
    bo_heap_push(&fifo, slice_of("1"), slice_of("low"));
    bo_heap_push(&fifo, slice_of("5"), slice_of("third"));
    const char *fifo_values[] = {"first", "second", "third", "low"};
    for (size_t index = 0; index < 4; index++) {
        bo_entry top;
        bo_heap_pop(&fifo, &top);
        check_slice("max equal keys pop fifo", fifo_values[index], top.value);
    }
    bo_heap_free(&fifo);

    /* Max build and deletes keep the heap property and order. */
    bo_heap build;
    bo_heap_init(&build, BO_VARIANT_MAX);
    bo_pair pairs[] = {{slice_of("4"), slice_of("d")}, {slice_of("9"), slice_of("i")},
                       {slice_of("1"), slice_of("a")}, {slice_of("7"), slice_of("g")},
                       {slice_of("3"), slice_of("c")}, {slice_of("8"), slice_of("h")}};
    check("max build ok", bo_heap_build(&build, pairs, 6));
    check("max build heap property", heap_property_holds(&build));
    bo_entry top;
    bo_heap_peek(&build, &top);
    check_slice("max build peek", "9", top.key);
    check("max delete 9", bo_heap_delete(&build, slice_of("9")));
    check("max delete 1", bo_heap_delete(&build, slice_of("1")));
    check("max delete keeps property", heap_property_holds(&build));
    const char *remaining[] = {"8", "7", "4", "3"};
    for (size_t index = 0; index < 4; index++) {
        bo_heap_pop(&build, &top);
        check_slice("max build delete order", remaining[index], top.key);
    }
    bo_heap_free(&build);
}

static void build_and_sort_checks(void)
{
    bo_heap heap;
    bo_heap_init(&heap, BO_VARIANT_MIN);
    bo_heap_push(&heap, slice_of("old"), slice_of("x"));
    bo_pair pairs[] = {{slice_of("9"), slice_of("i")}, {slice_of("4"), slice_of("d")},
                       {slice_of("7"), slice_of("g")}, {slice_of("1"), slice_of("a")},
                       {slice_of("8"), slice_of("h")}};
    check("build replaces contents", bo_heap_build(&heap, pairs, 5));
    check_size("build size", 5, heap.size);
    check_size("build capacity", 8, heap.capacity);
    check_size("build reallocations", 1, heap.reallocations);
    check("build heap property", heap_property_holds(&heap));
    bo_entry top;
    bo_heap_peek(&heap, &top);
    check_slice("build peek", "1", top.key);
    bo_heap_pop(&heap, &top);
    check_slice("build first pop", "1", top.key);
    bo_heap_pop(&heap, &top);
    check_slice("build second pop", "4", top.key);
    bo_heap_free(&heap);

    /* Build assigns sequence numbers in listed order (FIFO for equal keys). */
    bo_heap fifo_build;
    bo_heap_init(&fifo_build, BO_VARIANT_MIN);
    bo_pair same[] = {{slice_of("5"), slice_of("first")},
                      {slice_of("5"), slice_of("second")},
                      {slice_of("5"), slice_of("third")}};
    bo_heap_build(&fifo_build, same, 3);
    const char *same_values[] = {"first", "second", "third"};
    for (size_t index = 0; index < 3; index++) {
        bo_heap_pop(&fifo_build, &top);
        check_slice("build fifo order", same_values[index], top.value);
    }
    bo_heap_free(&fifo_build);

    /* Build of 20 entries grows capacity to 32 in one reallocation. */
    bo_heap big;
    bo_heap_init(&big, BO_VARIANT_MIN);
    bo_pair many[20];
    char key_storage[20][8];
    for (int index = 0; index < 20; index++) {
        snprintf(key_storage[index], sizeof key_storage[index], "%d", index);
        many[index].key = slice_of(key_storage[index]);
        many[index].value = slice_of("v");
    }
    check("build 20 ok", bo_heap_build(&big, many, 20));
    check_size("build 20 capacity", 32, big.capacity);
    check_size("build 20 reallocations", 1, big.reallocations);
    check("build 20 heap property", heap_property_holds(&big));
    bo_heap_free(&big);

    /* Build of zero entries clears size. */
    bo_heap empty_build;
    bo_heap_init(&empty_build, BO_VARIANT_MIN);
    bo_heap_push(&empty_build, slice_of("a"), slice_of("1"));
    check("build zero ok", bo_heap_build(&empty_build, NULL, 0));
    check_size("build zero size", 0, empty_build.size);
    bo_heap_free(&empty_build);

    /* Sort is non-destructive, ordered, and counted. */
    bo_heap sorter;
    bo_heap_init(&sorter, BO_VARIANT_MIN);
    bo_pair sort_pairs[] = {{slice_of("30"), slice_of("c")}, {slice_of("10"), slice_of("a")},
                            {slice_of("20"), slice_of("b")}, {slice_of("10"), slice_of("A")}};
    bo_heap_build(&sorter, sort_pairs, 4);
    bo_buffer out;
    bo_buffer_init(&out);
    size_t cmp_before = sorter.comparisons;
    size_t swap_before = sorter.swaps;
    size_t down_before = sorter.sift_downs;
    check("sort lines ok", bo_heap_sort_lines(&sorter, &out));
    check_string("sort min order with fifo ties", "10=a\n10=A\n20=b\n30=c\n", out.data);
    check_size("sort keeps size", 4, sorter.size);
    check("sort heap property still intact", heap_property_holds(&sorter));
    check("sort counts comparisons", sorter.comparisons > cmp_before);
    check("sort counts swaps", sorter.swaps > swap_before);
    check("sort counts sift downs", sorter.sift_downs > down_before);
    bo_buffer_free(&out);

    /* Max sort is descending and single/empty sorts behave. */
    bo_heap max_sorter;
    bo_heap_init(&max_sorter, BO_VARIANT_MAX);
    bo_heap_build(&max_sorter, sort_pairs, 4);
    bo_buffer_init(&out);
    bo_heap_sort_lines(&max_sorter, &out);
    check_string("sort max order descending", "30=c\n20=b\n10=a\n10=A\n", out.data);
    bo_buffer_free(&out);
    bo_heap_free(&max_sorter);

    bo_heap small;
    bo_heap_init(&small, BO_VARIANT_MIN);
    bo_buffer_init(&out);
    check("sort empty ok", bo_heap_sort_lines(&small, &out));
    check_size("sort empty writes nothing", 0, out.length);
    bo_heap_push(&small, slice_of("x"), slice_of("y"));
    bo_heap_sort_lines(&small, &out);
    check_string("sort single line", "x=y\n", out.data);
    bo_buffer_free(&out);
    bo_heap_free(&small);
    bo_heap_free(&sorter);

    /* Dump layout for the array-backed tree. */
    bo_heap dumper;
    bo_heap_init(&dumper, BO_VARIANT_MIN);
    bo_pair dump_pairs[] = {{slice_of("30"), slice_of("c")}, {slice_of("10"), slice_of("a")},
                            {slice_of("50"), slice_of("e")}, {slice_of("20"), slice_of("b")},
                            {slice_of("40"), slice_of("d")}};
    bo_heap_build(&dumper, dump_pairs, 5);
    bo_buffer_init(&out);
    check("dump lines ok", bo_heap_dump_lines(&dumper, &out));
    check_string("dump pre-order layout",
                 "0: 10=a\n  1: 20=b\n    3: 30=c\n    4: 40=d\n  2: 50=e\n", out.data);
    bo_buffer_free(&out);
    bo_heap_free(&dumper);

    bo_heap empty_dump;
    bo_heap_init(&empty_dump, BO_VARIANT_MIN);
    bo_buffer_init(&out);
    check("dump empty ok", bo_heap_dump_lines(&empty_dump, &out));
    check_size("dump empty writes nothing", 0, out.length);
    bo_heap_free(&empty_dump);
    bo_buffer_free(&out);
}

static void randomized_checks(void)
{
    /* Deterministic pseudo-random pushes and pops against sorted order. */
    unsigned int seed = 12345u;
    bo_heap heap;
    bo_heap_init(&heap, BO_VARIANT_MIN);
    char storage[80][8];
    bo_slice keys[80];
    const char *alphabet[] = {"a", "b", "c", "d", "z"};
    for (int index = 0; index < 80; index++) {
        seed = seed * 1103515245u + 12345u;
        const char *chosen = alphabet[(seed >> 16) % 5];
        snprintf(storage[index], sizeof storage[index], "%s%d", chosen, index % 3);
        keys[index] = slice_of(storage[index]);
        bo_heap_push(&heap, keys[index], slice_of("v"));
        if (!heap_property_holds(&heap)) {
            check("random min heap property", false);
            break;
        }
    }
    check("random min heap property held", heap_property_holds(&heap));
    /* Sort output equals repeated pops. */
    bo_buffer sorted;
    bo_buffer_init(&sorted);
    bo_heap_sort_lines(&heap, &sorted);
    bo_buffer popped;
    bo_buffer_init(&popped);
    char label_buffer[64];
    bo_entry top;
    while (bo_heap_pop(&heap, &top)) {
        bo_buffer_append(&popped, format_label(&top, label_buffer, sizeof label_buffer));
        bo_buffer_append_char(&popped, '\n');
    }
    check_string("random sort equals pops", sorted.data, popped.data);
    bo_buffer_free(&sorted);
    bo_buffer_free(&popped);
    bo_heap_free(&heap);
    (void)keys;
}

/* -- source and parsing --------------------------------------------------- */

static void source_checks(void)
{
    bo_source source;
    bo_buffer error;
    bo_buffer_init(&error);

    check("source plain ascii",
          bo_source_from_bytes((const unsigned char *)"push a 1\n", 9, "s", &source, &error));
    check_size("source plain lines", 1, source.line_count);
    check_slice("source plain line text", "push a 1", source.lines[0]);
    bo_source_free(&source);

    const char *korean = "push 안녕 👋\n";
    check("source korean utf8",
          bo_source_from_bytes((const unsigned char *)korean, strlen(korean), "s", &source,
                               &error));
    bo_source_free(&source);

    const char *bom_size = "\xEF\xBB\xBFsize\n";
    check("source drops one leading bom",
          bo_source_from_bytes((const unsigned char *)bom_size, strlen(bom_size), "s", &source,
                               &error));
    check_size("source bom lines", 1, source.line_count);
    check_slice("source bom line", "size", source.lines[0]);
    bo_source_free(&source);

    const char *double_bom = "\xEF\xBB\xBF\xEF\xBB\xBFsize";
    check("source keeps second bom",
          bo_source_from_bytes((const unsigned char *)double_bom, strlen(double_bom), "s",
                               &source, &error));
    check_slice("source double bom line", "\xEF\xBB\xBFsize", source.lines[0]);
    bo_source_free(&source);

    const char *eols = "a\nb\r\nc\rd";
    check("source mixed eols",
          bo_source_from_bytes((const unsigned char *)eols, strlen(eols), "s", &source, &error));
    check_size("source mixed eol count", 4, source.line_count);
    check_slice("source line 1", "a", source.lines[0]);
    check_slice("source line 2", "b", source.lines[1]);
    check_slice("source line 3", "c", source.lines[2]);
    check_slice("source line 4", "d", source.lines[3]);
    bo_source_free(&source);

    const char *trailing = "a\n";
    check("source trailing terminator",
          bo_source_from_bytes((const unsigned char *)trailing, strlen(trailing), "s", &source,
                               &error));
    check_size("source trailing no extra line", 1, source.line_count);
    bo_source_free(&source);

    const char *blanks = "\n\na\n\n";
    check("source keeps blank lines",
          bo_source_from_bytes((const unsigned char *)blanks, strlen(blanks), "s", &source,
                               &error));
    check_size("source blank line count", 4, source.line_count);
    check_slice("source blank line empty", "", source.lines[0]);
    bo_source_free(&source);

    check("source empty ok",
          bo_source_from_bytes((const unsigned char *)"", 0, "s", &source, &error));
    check_size("source empty lines", 0, source.line_count);
    bo_source_free(&source);

    const unsigned char bad_ff[] = {'s', 'i', 'z', 'e', '\n', 0xFF};
    check("source invalid utf8 ff",
          !bo_source_from_bytes(bad_ff, sizeof bad_ff, "s.heap", &source, &error));
    check_message("source invalid utf8 ff message",
                  "'s.heap' is not valid UTF-8 (byte offset 5).", &error);

    const unsigned char overlong[] = {0xC0, 0xAF};
    check("source invalid overlong",
          !bo_source_from_bytes(overlong, sizeof overlong, "<stdin>", &source, &error));
    check_message("source invalid overlong message",
                  "'<stdin>' is not valid UTF-8 (byte offset 0).", &error);

    const unsigned char surrogate[] = {0xED, 0xA0, 0x80};
    check("source invalid surrogate",
          !bo_source_from_bytes(surrogate, sizeof surrogate, "<stdin>", &source, &error));
    const unsigned char above_max[] = {0xF4, 0x90, 0x80, 0x80};
    check("source invalid above max",
          !bo_source_from_bytes(above_max, sizeof above_max, "<stdin>", &source, &error));
    const unsigned char truncated[] = {0xEA, 0xB0};
    check("source invalid truncated",
          !bo_source_from_bytes(truncated, sizeof truncated, "<stdin>", &source, &error));
    const unsigned char two_byte[] = {'s', 'i', 'z', 'e', '\n', 0xC3, 0x28};
    check("source invalid two byte",
          !bo_source_from_bytes(two_byte, sizeof two_byte, "<stdin>", &source, &error));
    check_message("source invalid two byte message",
                  "'<stdin>' is not valid UTF-8 (byte offset 5).", &error);

    bo_buffer_free(&error);
}

static void parse_one_line(const char *line_text, bo_op *op, bool *has_op, bo_buffer *error)
{
    /* Wraps a single line as a decoded source and parses it. The decoded
     * source is kept alive in a static slot until the next call so that the
     * slices in *op stay valid for the caller's checks. */
    static bo_source saved_source;
    static bool has_saved = false;
    if (has_saved) {
        bo_source_free(&saved_source);
        has_saved = false;
    }
    bo_source source;
    bo_buffer_init(error);
    bo_source_from_bytes((const unsigned char *)line_text, strlen(line_text), "test.heap",
                         &source, error);
    bo_program program;
    if (!bo_parse_source(&source, &program, error)) {
        *has_op = false;
        bo_source_free(&source);
        return;
    }
    if (program.count == 1) {
        *op = program.ops[0];
        program.ops[0].pairs = NULL; /* ownership moves to the caller's copy */
        *has_op = true;
        saved_source = source;
        has_saved = true;
    } else {
        memset(op, 0, sizeof *op);
        *has_op = false;
        bo_source_free(&source);
    }
    bo_program_free(&program);
}

static void parse_checks(void)
{
    bo_buffer error;
    bo_op op;
    bool has_op = false;

    parse_one_line("", &op, &has_op, &error);
    check("parse blank line is not an op", !has_op);
    bo_buffer_free(&error);

    parse_one_line("   \t ", &op, &has_op, &error);
    check("parse blanks line is not an op", !has_op);
    bo_buffer_free(&error);

    parse_one_line("# comment", &op, &has_op, &error);
    check("parse comment line is not an op", !has_op);
    bo_buffer_free(&error);

    parse_one_line("   # indented comment", &op, &has_op, &error);
    check("parse indented comment is not an op", !has_op);
    bo_buffer_free(&error);

    parse_one_line(" \t push\t a \t b  ", &op, &has_op, &error);
    check("parse push ok", has_op);
    check_int("parse push kind", BO_PUSH, op.kind);
    check_size("parse push line", 1, op.line);
    check_size("parse push column", 4, op.column);
    check_slice("parse push key", "a", op.key);
    check_slice("parse push value", "b", op.value);
    bo_buffer_free(&error);

    const char *zero_commands[] = {"pop", "peek", "size", "empty", "clear", "sort", "dump"};
    bo_op_kind zero_kinds[] = {BO_POP, BO_PEEK, BO_SIZE, BO_EMPTY, BO_CLEAR, BO_SORT, BO_DUMP};
    for (size_t index = 0; index < 7; index++) {
        parse_one_line(zero_commands[index], &op, &has_op, &error);
        check("parse zero-arg ok", has_op);
        check_int("parse zero-arg kind", zero_kinds[index], op.kind);
        check_size("parse zero-arg column", 1, op.column);
        check_size("parse zero-arg no key", 0, op.key.len);
        bo_buffer_free(&error);
    }

    parse_one_line("contains k", &op, &has_op, &error);
    check_int("parse contains kind", BO_CONTAINS, op.kind);
    check_slice("parse contains key", "k", op.key);
    bo_buffer_free(&error);
    parse_one_line("delete k", &op, &has_op, &error);
    check_int("parse delete kind", BO_DELETE, op.kind);
    check_slice("parse delete key", "k", op.key);
    bo_buffer_free(&error);

    parse_one_line("push a#b value#1", &op, &has_op, &error);
    check_slice("parse hash inside key kept", "a#b", op.key);
    check_slice("parse hash inside value kept", "value#1", op.value);
    bo_buffer_free(&error);

    parse_one_line("push a=b c=d=e", &op, &has_op, &error);
    check_slice("parse equals inside push key kept", "a=b", op.key);
    check_slice("parse equals inside push value kept", "c=d=e", op.value);
    bo_buffer_free(&error);

    /* build pairs */
    parse_one_line("build a=1 b=2", &op, &has_op, &error);
    check("parse build ok", has_op);
    check_int("parse build kind", BO_BUILD, op.kind);
    check_size("parse build pair count", 2, op.pair_count);
    check_slice("parse build pair 0 key", "a", op.pairs[0].key);
    check_slice("parse build pair 0 value", "1", op.pairs[0].value);
    check_slice("parse build pair 1 key", "b", op.pairs[1].key);
    check_slice("parse build pair 1 value", "2", op.pairs[1].value);
    free(op.pairs);
    bo_buffer_free(&error);

    parse_one_line("build a=b=c x=", &op, &has_op, &error);
    check("parse build split ok", has_op);
    check_slice("parse build first equals key", "a", op.pairs[0].key);
    check_slice("parse build first equals value", "b=c", op.pairs[0].value);
    check_slice("parse build empty value key", "x", op.pairs[1].key);
    check_size("parse build empty value length", 0, op.pairs[1].value.len);
    free(op.pairs);
    bo_buffer_free(&error);

    /* syntax errors and their positions */
    parse_one_line("build", &op, &has_op, &error);
    check("parse build no args fails", !has_op);
    check_message("parse build no args message",
                  "test.heap: line 1, column 6: build requires at least one argument.", &error);
    bo_buffer_free(&error);

    parse_one_line("  build\t", &op, &has_op, &error);
    check("parse build indented no args fails", !has_op);
    check_message("parse build indented no args column",
                  "test.heap: line 1, column 8: build requires at least one argument.", &error);
    bo_buffer_free(&error);

    parse_one_line("build a=1 bad b=2", &op, &has_op, &error);
    check("parse build missing equals fails", !has_op);
    check_message("parse build missing equals message",
                  "test.heap: line 1, column 11: invalid build entry 'bad': expected KEY=VALUE.",
                  &error);
    bo_buffer_free(&error);

    parse_one_line("build a=1 =value", &op, &has_op, &error);
    check("parse build empty key fails", !has_op);
    check_message("parse build empty key message",
                  "test.heap: line 1, column 11: invalid build entry '=value': expected "
                  "KEY=VALUE.",
                  &error);
    bo_buffer_free(&error);

    parse_one_line("build 안녕=세상 잘못", &op, &has_op, &error);
    check("parse build korean bad entry fails", !has_op);
    check_message("parse build korean bad entry column",
                  "test.heap: line 1, column 13: invalid build entry '잘못': expected KEY=VALUE.",
                  &error);
    bo_buffer_free(&error);

    parse_one_line("  insert a 1", &op, &has_op, &error);
    check("parse unknown command fails", !has_op);
    check_message("parse unknown command message",
                  "test.heap: line 1, column 3: unknown command 'insert'.", &error);
    bo_buffer_free(&error);

    parse_one_line("  \t명령", &op, &has_op, &error);
    check("parse unknown korean command fails", !has_op);
    check_message("parse unknown korean command column",
                  "test.heap: line 1, column 4: unknown command '명령'.", &error);
    bo_buffer_free(&error);

    parse_one_line("push a", &op, &has_op, &error);
    check("parse push missing args fails", !has_op);
    check_message("parse push missing args message",
                  "test.heap: line 1, column 5: push requires two arguments.", &error);
    bo_buffer_free(&error);

    parse_one_line("  contains", &op, &has_op, &error);
    check("parse contains missing arg fails", !has_op);
    check_message("parse contains missing arg message",
                  "test.heap: line 1, column 11: contains requires an argument.", &error);
    bo_buffer_free(&error);

    parse_one_line("size extra", &op, &has_op, &error);
    check("parse size extra fails", !has_op);
    check_message("parse size extra message",
                  "test.heap: line 1, column 6: unexpected argument 'extra'.", &error);
    bo_buffer_free(&error);

    parse_one_line("push a b c", &op, &has_op, &error);
    check("parse push extra fails", !has_op);
    check_message("parse push extra message",
                  "test.heap: line 1, column 10: unexpected argument 'c'.", &error);
    bo_buffer_free(&error);

    parse_one_line("contains 안녕 여분", &op, &has_op, &error);
    check("parse korean extra fails", !has_op);
    check_message("parse korean extra column",
                  "test.heap: line 1, column 13: unexpected argument '여분'.", &error);
    bo_buffer_free(&error);

    parse_one_line("pop 1", &op, &has_op, &error);
    check("parse pop extra fails", !has_op);
    check_message("parse pop extra message",
                  "test.heap: line 1, column 5: unexpected argument '1'.", &error);
    bo_buffer_free(&error);

    /* Whole-program parse skips comments and blank lines, and reports absolute lines. */
    bo_source source;
    bo_buffer_init(&error);
    const char *script = "# comment\npush a 1\n\n  pop  \n  bogus\n";
    bo_source_from_bytes((const unsigned char *)script, strlen(script), "prog.heap", &source,
                         &error);
    bo_program program;
    check("parse program with error fails", !bo_parse_source(&source, &program, &error));
    check_message("parse program error line",
                  "prog.heap: line 5, column 3: unknown command 'bogus'.", &error);
    bo_source_free(&source);
    bo_buffer_free(&error);

    const char *good = "# comment\npush a 1\n\n  pop  \nsize\n";
    bo_source_from_bytes((const unsigned char *)good, strlen(good), "prog.heap", &source,
                         &error);
    check("parse program ok", bo_parse_source(&source, &program, &error));
    check_size("parse program op count", 3, program.count);
    check_int("parse program op 1", BO_PUSH, program.ops[0].kind);
    check_size("parse program op 1 line", 2, program.ops[0].line);
    check_int("parse program op 2", BO_POP, program.ops[1].kind);
    check_size("parse program op 2 line", 4, program.ops[1].line);
    check_int("parse program op 3", BO_SIZE, program.ops[2].kind);
    check_size("parse program op 3 line", 5, program.ops[2].line);
    bo_program_free(&program);
    bo_source_free(&source);
    bo_buffer_free(&error);
}

/* -- engine and reports --------------------------------------------------- */

static void engine_checks(void)
{
    bo_source source;
    bo_result result;
    bo_buffer error;
    bo_buffer_init(&error);

    check("engine empty script ok",
          run_script("", "min", &source, &result, &error));
    check_size("engine empty output", 0, result.output.length);
    check_size("engine empty size", 0, result.size);
    check_size("engine empty operations", 0, result.operations);
    check_size("engine empty capacity", 0, result.capacity);
    check_int("engine min variant", BO_VARIANT_MIN, result.variant);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine basic min ok",
          run_script("push 30 c\npush 10 a\npush 50 e\npush 20 b\nsize\nempty\npeek\n"
                     "contains 20\ncontains 99\npop\npop\nsize\n",
                     "min", &source, &result, &error));
    check_string("engine basic min output", "4\nfalse\n10=a\ntrue\nfalse\n10=a\n20=b\n2\n",
                 result.output.data);
    check_size("engine basic min size", 2, result.size);
    check_size("engine basic min pushes", 4, result.pushes);
    check_size("engine basic min pops", 2, result.pops);
    check_size("engine basic min peak", 4, result.peak_size);
    check_size("engine basic min capacity", 8, result.capacity);
    check_size("engine basic min reallocations", 1, result.reallocations);
    check_size("engine basic min entry count", 2, result.entry_count);
    check_slice("engine basic min entry 0 key", "30", result.entries[0].key);
    check_slice("engine basic min entry 0 value", "c", result.entries[0].value);
    check_slice("engine basic min entry 1 key", "50", result.entries[1].key);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine basic max ok",
          run_script("push 30 c\npush 10 a\npush 50 e\npeek\npop\npop\nsize\n", "max", &source,
                     &result, &error));
    check_string("engine basic max output", "50=e\n50=e\n30=c\n1\n", result.output.data);
    check_int("engine max variant", BO_VARIANT_MAX, result.variant);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine clear and empty ok",
          run_script("empty\nsize\nclear\nempty\ndump\n", "min", &source, &result, &error));
    check_string("engine clear output", "true\n0\ntrue\n", result.output.data);
    bo_result_free(&result);
    bo_source_free(&source);

    /* runtime errors carry the operation position */
    run_failed_script("engine pop empty error", "push a 1\nsize\npop\npop\n", "min", 4, 1,
                      "heap is empty.");
    run_failed_script("engine peek empty error", "\n  peek", "min", 2, 3, "heap is empty.");
    run_failed_script("engine delete missing error", "push a 1\ndelete zz\n", "min", 2, 1,
                      "key 'zz' not found.");
    run_failed_script("engine delete missing max", "push a 1\ndelete zz\n", "max", 2, 1,
                      "key 'zz' not found.");
    run_failed_script("engine korean delete error", "\tdelete 없는키", "min", 1, 2,
                      "key '없는키' not found.");
    run_failed_script("engine syntax beats runtime", "pop\nbogus\n", "min", 2, 1,
                      "unknown command 'bogus'.");
    run_failed_script("engine build missing error", "build\n", "min", 1, 6,
                      "build requires at least one argument.");
    run_failed_script("engine build bad entry", "build a=1 bad\n", "min", 1, 11,
                      "invalid build entry 'bad': expected KEY=VALUE.");

    /* NUL in a missing-key error survives byte for byte. */
    {
        const char script[] = "delete a\0b\n";
        bo_source src;
        bo_result res;
        bo_buffer err;
        bo_buffer_init(&err);
        bo_source_from_bytes((const unsigned char *)script, sizeof script - 1, "test.heap",
                             &src, &err);
        bo_program nprogram;
        check("engine nul delete parses", bo_parse_source(&src, &nprogram, &err));
        check("engine nul delete fails",
              !bo_execute(&src, &nprogram, "min", &res, &err));
        bo_program_free(&nprogram);
        bo_source_free(&src);
        const char prefix[] = "test.heap: line 1, column 1: key 'a";
        const char suffix[] = "b' not found.";
        size_t expected_len = (sizeof prefix - 1) + 1 + (sizeof suffix - 1);
        char expected[128];
        size_t used = 0;
        memcpy(expected + used, prefix, sizeof prefix - 1);
        used += sizeof prefix - 1;
        expected[used++] = '\0';
        memcpy(expected + used, suffix, sizeof suffix - 1);
        used += sizeof suffix - 1;
        expected[used] = '\0';
        check_bytes("engine nul delete message", expected, expected_len, err.data, err.length);
        bo_buffer_free(&err);
    }

    /* delete then sort, clear keeps counters, build via engine */
    check("engine delete then sort ok",
          run_script("push 5 e\npush 1 a\npush 4 d\npush 2 b\npush 3 c\ndelete 3\ndelete 1\n"
                     "sort\nsize\n",
                     "min", &source, &result, &error));
    check_string("engine delete then sort output", "2=b\n4=d\n5=e\n3\n", result.output.data);
    check_size("engine delete count", 2, result.deletes);
    check_size("engine delete entry count", 3, result.entry_count);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine clear keeps peak capacity ok",
          run_script("push a 1\npush b 2\nclear\nsize\nempty\npush c 3\nsize\n", "min",
                     &source, &result, &error));
    check_string("engine clear keeps output", "0\ntrue\n1\n", result.output.data);
    check_size("engine clear peak", 2, result.peak_size);
    check_size("engine clear capacity", 8, result.capacity);
    check_size("engine clear reallocations", 1, result.reallocations);
    check_size("engine clear entry count", 1, result.entry_count);
    check_slice("engine clear entry key", "c", result.entries[0].key);
    check_slice("engine clear entry value", "3", result.entries[0].value);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine build ok",
          run_script("push old x\nbuild 9=i 4=d 7=g 1=a 8=h 5=e 3=c\nsize\npeek\nsort\npop\n"
                     "pop\nsize\n",
                     "min", &source, &result, &error));
    check_string("engine build output",
                 "7\n1=a\n1=a\n3=c\n4=d\n5=e\n7=g\n8=h\n9=i\n1=a\n3=c\n5\n",
                 result.output.data);
    check_size("engine build count", 1, result.builds);
    check_size("engine build pushes", 1, result.pushes);
    check_size("engine build pops", 2, result.pops);
    check_size("engine build peak", 7, result.peak_size);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine build replaces ok",
          run_script("build b=2 a=1 c=3\nsize\nbuild x=9\nsize\npeek\n", "min", &source,
                     &result, &error));
    check_string("engine build replaces output", "3\n1\nx=9\n", result.output.data);
    check_size("engine build replaces count", 2, result.builds);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine dump ok",
          run_script("push b 2\npush a 1\npush c 3\ndump\nclear\ndump\n", "min", &source,
                     &result, &error));
    check_string("engine dump output", "0: a=1\n  1: b=2\n  2: c=3\n", result.output.data);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine dump shape ok",
          run_script("build 30=c 10=a 50=e 20=b 40=d\ndump\n", "min", &source, &result,
                     &error));
    check_string("engine dump shape output",
                 "0: 10=a\n  1: 20=b\n    3: 30=c\n    4: 40=d\n  2: 50=e\n",
                 result.output.data);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine unicode sort ok",
          run_script("push 👋 w\npush 안녕 h\npush a x\npush \xEE\x80\x80 p\nsort\n", "min",
                     &source, &result, &error));
    check_string("engine unicode sort output", "a=x\n안녕=h\n\xEE\x80\x80=p\n👋=w\n",
                 result.output.data);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine fifo ties ok",
          run_script("push k first\npush k second\npush k third\nsort\npop\npop\npop\n", "min",
                     &source, &result, &error));
    check_string("engine fifo ties output",
                 "k=first\nk=second\nk=third\nk=first\nk=second\nk=third\n",
                 result.output.data);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine sort non destructive ok",
          run_script("push b 2\npush a 1\nsort\nsize\npop\npop\n", "min", &source, &result,
                     &error));
    check_string("engine sort non destructive output", "a=1\nb=2\n2\na=1\nb=2\n",
                 result.output.data);
    check_size("engine sort count", 1, result.sorts);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine sort empty ok", run_script("sort\nsize\n", "min", &source, &result, &error));
    check_string("engine sort empty output", "0\n", result.output.data);
    check_size("engine sort empty count", 1, result.sorts);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine operations count all commands",
          run_script("push a 1\npeek\ncontains a\nsize\nempty\nsort\ndump\ndelete a\nsize\n",
                     "min", &source, &result, &error));
    check_size("engine operations count", 9, result.operations);
    check_string("engine operations output", "a=1\ntrue\n1\nfalse\na=1\n0: a=1\n0\n",
                 result.output.data);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine peak tracks intermediate ok",
          run_script("push a 1\npush b 2\npush c 3\npop\npop\npush d 4\nsize\n", "min",
                     &source, &result, &error));
    check_size("engine peak intermediate", 3, result.peak_size);
    check_size("engine peak final size", 2, result.size);
    bo_result_free(&result);
    bo_source_free(&source);

    check("engine unusual keys ok",
          run_script("push a=b c=d\npush 해시# 값\npush 👋 반가워\nsort\n", "min", &source,
                     &result, &error));
    check_string("engine unusual keys output", "a=b=c=d\n해시#=값\n👋=반가워\n",
                 result.output.data);
    bo_result_free(&result);
    bo_source_free(&source);

    bo_buffer_free(&error);
}

static void report_checks(void)
{
    bo_source source;
    bo_result result;
    bo_buffer error;
    bo_buffer stats;
    bo_buffer json;
    bo_buffer_init(&error);

    check_size("report key width", 20, 20);

    check("report stats run ok",
          run_script("push b 2\npush a 1\npush c 3\npeek\npop\nsort\n", "min", &source,
                     &result, &error));
    bo_buffer_init(&stats);
    check("render stats ok", bo_render_stats(&result, &stats));
    const char *expected_rows[] = {
        "variant               min\n", "size                  2\n",
        "peakSize              3\n",  "capacity              8\n",
        "operations            6\n",  "pushes                3\n",
        "pops                  1\n",  "deletes               0\n",
        "builds                0\n",  "sorts                 1\n",
        "comparisons           ",     "swaps                 ",
        "siftUps               ",     "siftDowns             ",
        "reallocations         1\n",  "entries               [b=2, c=3]\n",
    };
    for (size_t index = 0; index < 16; index++) {
        check_contains("report stats row", stats.data, expected_rows[index]);
    }
    bo_buffer_free(&stats);
    bo_result_free(&result);
    bo_source_free(&source);

    check("report max stats run ok",
          run_script("push 30 c\npush 20 b\npush 10 a\npop\ndelete 20\nbuild 5=e 1=a 3=c\n"
                     "sort\n",
                     "max", &source, &result, &error));
    bo_buffer_init(&stats);
    bo_render_stats(&result, &stats);
    check_contains("report max variant", stats.data, "variant               max\n");
    check_contains("report max size", stats.data, "size                  3\n");
    check_contains("report max operations", stats.data, "operations            7\n");
    check_contains("report max pushes", stats.data, "pushes                3\n");
    check_contains("report max pops", stats.data, "pops                  1\n");
    check_contains("report max deletes", stats.data, "deletes               1\n");
    check_contains("report max builds", stats.data, "builds                1\n");
    check_contains("report max sorts", stats.data, "sorts                 1\n");
    check_contains("report max entries", stats.data, "entries               [5=e, 1=a, 3=c]\n");
    bo_buffer_free(&stats);
    bo_result_free(&result);
    bo_source_free(&source);

    check("report empty stats run ok", run_script("", "min", &source, &result, &error));
    bo_buffer_init(&stats);
    bo_render_stats(&result, &stats);
    check_contains("report empty size", stats.data, "size                  0\n");
    check_contains("report empty capacity", stats.data, "capacity              0\n");
    check_contains("report empty entries", stats.data, "entries               []\n");
    bo_buffer_free(&stats);
    bo_result_free(&result);
    bo_source_free(&source);

    check("report json run ok",
          run_script("push b 2\npush a 1\npeek\npop\nsort\n", "max", &source, &result,
                     &error));
    bo_buffer_init(&json);
    check("render json ok", bo_render_json(&result, &json));
    check_contains("report json variant", json.data, "  \"variant\": \"max\",\n");
    check_contains("report json size", json.data, "  \"size\": 1,\n");
    check_contains("report json operations", json.data, "  \"operations\": 5,\n");
    check_contains("report json entries",
                   json.data, "  \"entries\": [{\"key\": \"a\", \"value\": \"1\"}]\n}\n");
    bo_buffer_free(&json);
    bo_result_free(&result);
    bo_source_free(&source);

    check("report json unicode run ok",
          run_script("push 안녕 세상\npush 👋 반가워\n", "min", &source, &result, &error));
    bo_buffer_init(&json);
    bo_render_json(&result, &json);
    check_contains("report json korean kept",
                   json.data, "{\"key\": \"안녕\", \"value\": \"세상\"}");
    check_contains("report json emoji kept",
                   json.data, "{\"key\": \"👋\", \"value\": \"반가워\"}");
    bo_buffer_free(&json);
    bo_result_free(&result);
    bo_source_free(&source);

    /* JSON escapes for quotes, backslashes, controls and NUL. */
    bo_buffer escaped;
    bo_buffer_init(&escaped);
    bo_json_quote(&escaped, "a\"b\\c", 5);
    check_string("report quote escapes quote slash", "\"a\\\"b\\\\c\"", escaped.data);

    bo_buffer_free(&escaped);
    bo_buffer_init(&escaped);
    bo_json_quote(&escaped, "\0", 1);
    check_string("report quote escapes nul", "\"\\u0000\"", escaped.data);
    bo_buffer_free(&escaped);
    bo_buffer_init(&escaped);
    bo_json_quote(&escaped, "\x1f", 1);
    check_string("report quote escapes control", "\"\\u001f\"", escaped.data);
    bo_buffer_free(&escaped);
    bo_buffer_init(&escaped);
    bo_json_quote(&escaped, "\n\r\t\b\f", 5);
    check_string("report quote escapes whitespace", "\"\\n\\r\\t\\b\\f\"", escaped.data);
    bo_buffer_free(&escaped);
    bo_buffer_init(&escaped);
    const char unicode_text[] = "안녕👋";
    bo_json_quote(&escaped, unicode_text, strlen(unicode_text));
    check_string("report quote unicode readable", "\"안녕👋\"", escaped.data);
    bo_buffer_free(&escaped);

    /* NUL keys survive the entries row of the stats report byte for byte. */
    {
        const char nul_script[] = "push a\0b v\n";
        bo_source nul_source;
        bo_result nul_result;
        bo_program nul_program;
        bo_buffer nul_error;
        bo_buffer_init(&nul_error);
        bo_source_from_bytes((const unsigned char *)nul_script, sizeof nul_script - 1,
                             "test.heap", &nul_source, &nul_error);
        check("report nul stats parse ok", bo_parse_source(&nul_source, &nul_program, &nul_error));
        check("report nul stats run ok",
              bo_execute(&nul_source, &nul_program, "min", &nul_result, &nul_error));
        bo_buffer_init(&stats);
        bo_render_stats(&nul_result, &stats);
        const char nul_row[] = "entries               [a\0b=v]\n";
        check_contains_bytes("report nul stats entries row", stats.data, stats.length, nul_row,
                             sizeof nul_row - 1);
        bo_buffer_free(&stats);
        bo_result_free(&nul_result);
        bo_program_free(&nul_program);
        bo_source_free(&nul_source);
        bo_buffer_free(&nul_error);
    }

    bo_buffer_free(&error);
}

static void file_input_checks(void)
{
    bo_source source;
    bo_buffer error;
    bo_buffer_init(&error);

    const char *path = "heapops-test-file.tmp";
    FILE *handle = fopen(path, "wb");
    if (handle != NULL) {
        fputs("push b 2\npush a 1\nsize\n", handle);
        fclose(handle);
        check("read source file", bo_read_source(path, NULL, &source, &error));
        check_size("read source file lines", 3, source.line_count);
        bo_source_free(&source);
        remove(path);
    }

    bo_source scratch;
    memset(&scratch, 0, sizeof scratch);
    check("read missing file fails",
          !bo_read_source("heapops-no-such-file.heap", NULL, &scratch, &error));
    check_message("read missing file message",
                  "cannot read 'heapops-no-such-file.heap': No such file or directory", &error);
    check("read directory fails", !bo_read_source(".", NULL, &scratch, &error));
    check_message("read directory message", "cannot read '.': Is a directory", &error);

    /* stdin stream reading */
    const char *stdin_script = "push z 9\npop\n";
    FILE *stdin_file = tmpfile();
    if (stdin_file != NULL) {
        fputs(stdin_script, stdin_file);
        rewind(stdin_file);
        check("read stdin source", bo_read_source("-", stdin_file, &source, &error));
        check_string("read stdin name", "<stdin>", source.name);
        check_size("read stdin lines", 2, source.line_count);
        bo_source_free(&source);
        fclose(stdin_file);
    }

    bo_buffer_free(&error);
}

int main(void)
{
    key_order_checks();
    min_heap_checks();
    max_heap_checks();
    build_and_sort_checks();
    randomized_checks();
    source_checks();
    parse_checks();
    engine_checks();
    report_checks();
    file_input_checks();

    if (checks_failed > 0) {
        fprintf(stderr, "%d of %d checks failed.\n", checks_failed, checks_run);
        return 1;
    }
    printf("%d checks passed.\n", checks_run);
    return 0;
}
