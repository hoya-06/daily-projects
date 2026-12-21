/*
 * Day 9 — tests for FNV-1a hashing, both hash table strategies, strict UTF-8
 * decoding, line splitting, parsing, the engine and the two reports.
 *
 * A dependency-free harness: every assertion is a "check", failures are
 * listed, and the process exits with status 1 if anything failed.
 * Run with `make test`.
 */
#include "hashops.h"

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

static void check_string(const char *name, const char *expected, const char *actual)
{
    checks_run++;
    if (strcmp(expected, actual) != 0) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <%s>\n  but was  <%s>\n", name, expected,
                actual);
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
                name, (int)expected_len, expected, expected_len, (int)actual_len,
                actual ? actual : "", actual_len);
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

static void check_u64(const char *name, uint64_t expected, uint64_t actual)
{
    checks_run++;
    if (expected != actual) {
        checks_failed++;
        fprintf(stderr, "FAIL: %s\n  expected <0x%016llx>\n  but was  <0x%016llx>\n", name,
                (unsigned long long)expected, (unsigned long long)actual);
    }
}

/* -- helpers -------------------------------------------------------------- */

static ho_slice slice_of(const char *text)
{
    ho_slice slice;
    slice.ptr = text;
    slice.len = strlen(text);
    return slice;
}

/* Up to ten short keys whose home bucket is the requested one. */
typedef struct {
    char keys[10][8];
    size_t count;
} key_set;

static void keys_in_bucket(key_set *set, int bucket, int capacity, int count)
{
    set->count = 0;
    for (int index = 0; set->count < (size_t)count && set->count < 10; index++) {
        char candidate[16];
        snprintf(candidate, sizeof candidate, "k%d", index);
        uint64_t hash = ho_fnv1a64(candidate, strlen(candidate));
        if ((int)(hash & (uint64_t)(capacity - 1)) == bucket) {
            strcpy(set->keys[set->count], candidate);
            set->count++;
        }
    }
}

typedef struct {
    ho_source source;
    ho_program program;
    ho_result result;
    bool has_result;
    char message[512];
} run_ctx;

static bool run_text(run_ctx *ctx, const char *text, const char *strategy, bool has_capacity,
                     size_t capacity)
{
    memset(ctx, 0, sizeof *ctx);
    if (!ho_source_from_bytes((const unsigned char *)text, strlen(text), "s.ht", &ctx->source,
                              ctx->message, sizeof ctx->message)) {
        return false;
    }
    if (!ho_parse_source(&ctx->source, &ctx->program, ctx->message, sizeof ctx->message)) {
        ho_source_free(&ctx->source);
        return false;
    }
    if (!ho_execute(&ctx->source, &ctx->program, strategy, has_capacity, capacity,
                    &ctx->result, ctx->message, sizeof ctx->message)) {
        ho_program_free(&ctx->program);
        ho_source_free(&ctx->source);
        memset(&ctx->program, 0, sizeof ctx->program);
        memset(&ctx->source, 0, sizeof ctx->source);
        return false;
    }
    ctx->has_result = true;
    return true;
}

static void run_free(run_ctx *ctx)
{
    if (ctx->has_result) {
        ho_result_free(&ctx->result);
    }
    ho_program_free(&ctx->program);
    ho_source_free(&ctx->source);
    memset(ctx, 0, sizeof *ctx);
}

static const char *run_output(run_ctx *ctx)
{
    return ctx->result.output.data == NULL ? "" : ctx->result.output.data;
}

static void check_output(const char *name, run_ctx *ctx, const char *expected)
{
    check_bytes(name, expected, strlen(expected), run_output(ctx),
                ctx->result.output.length);
}

/* -- hashing -------------------------------------------------------------- */

static void hashing_checks(void)
{
    check_u64("empty key hash is offset basis", UINT64_C(0xcbf29ce484222325),
              ho_fnv1a64("", 0));
    check_u64("hash of a", UINT64_C(0xaf63dc4c8601ec8c), ho_fnv1a64("a", 1));
    check_u64("hash of b", UINT64_C(0xaf63df4c8601f1a5), ho_fnv1a64("b", 1));
    check_u64("hash of foobar", UINT64_C(0x85944171f73967e8), ho_fnv1a64("foobar", 6));

    char hex[17];
    ho_format_hash(ho_fnv1a64("안녕", strlen("안녕")), hex);
    check_string("korean hash uses utf8 bytes", "c350dc13bddecc69", hex);
    ho_format_hash(0, hex);
    check_string("format zero", "0000000000000000", hex);
    ho_format_hash(UINT64_C(0xabcdef), hex);
    check_string("format lowercase padded", "0000000000abcdef", hex);
    ho_format_hash(UINT64_MAX, hex);
    check_string("format all ones", "ffffffffffffffff", hex);
}

/* -- chaining ------------------------------------------------------------- */

static void chaining_checks(void)
{
    char message[256];
    ho_table table;

    check("chaining init", ho_table_init(&table, HO_STRATEGY_CHAINING, 8, message,
                                         sizeof message));
    check_size("chaining init capacity", 8, table.capacity);
    check_size("chaining init size", 0, table.size);
    check_size("chaining init buckets used", 0, ho_table_buckets_used(&table));
    ho_entry *entries = NULL;
    size_t count = 0;
    check("chaining init entries", ho_table_entries_sorted(&table, &entries, &count, message,
                                                           sizeof message));
    check_size("chaining init entry count", 0, count);
    free(entries);
    ho_buffer dump;
    ho_buffer_init(&dump);
    check("chaining init dump", ho_table_dump(&table, &dump));
    check_size("chaining init dump empty", 0, dump.length);
    ho_buffer_free(&dump);

    bool replaced = true;
    check("chaining put a", ho_table_put(&table, slice_of("a"), slice_of("1"), &replaced,
                                         message, sizeof message));
    check("chaining put a not replaced", !replaced);
    check_size("chaining size after put", 1, table.size);
    check("chaining put a again", ho_table_put(&table, slice_of("a"), slice_of("2"),
                                               &replaced, message, sizeof message));
    check("chaining overwrite replaced", replaced);
    check_size("chaining size after overwrite", 1, table.size);
    ho_slice value = {NULL, 0};
    check("chaining get a", ho_table_get(&table, slice_of("a"), &value, message,
                                         sizeof message));
    check_bytes("chaining get a value", "2", 1, value.ptr, value.len);
    check("chaining has a", ho_table_has(&table, slice_of("a"), &replaced, message,
                                         sizeof message)
                             && replaced);
    check("chaining has b false", ho_table_has(&table, slice_of("b"), &replaced, message,
                                               sizeof message)
                                   && !replaced);
    check("chaining delete a", ho_table_delete(&table, slice_of("a"), message, sizeof message));
    check_size("chaining size after delete", 0, table.size);
    check("chaining delete ghost fails",
          !ho_table_delete(&table, slice_of("ghost"), message, sizeof message));
    check_string("chaining delete ghost message", "key 'ghost' not found.", message);
    check("chaining get ghost fails",
          !ho_table_get(&table, slice_of("ghost"), &value, message, sizeof message));
    check_string("chaining get ghost message", "key 'ghost' not found.", message);
    ho_table_free(&table);

    /* Prepend order, dump and chain statistics. */
    key_set set;
    keys_in_bucket(&set, 2, 4, 3);
    ho_table_init(&table, HO_STRATEGY_CHAINING, 4, message, sizeof message);
    char values[3][8];
    for (size_t index = 0; index < set.count; index++) {
        snprintf(values[index], sizeof values[index], "%zu", index);
        ho_table_put(&table, slice_of(set.keys[index]), slice_of(values[index]), &replaced,
                     message, sizeof message);
    }
    check_size("chaining chain max", 3, table.max_chain);
    check_size("chaining chain buckets used", 1, ho_table_buckets_used(&table));
    ho_buffer_init(&dump);
    check("chaining dump", ho_table_dump(&table, &dump));
    char expected[128];
    snprintf(expected, sizeof expected, "2: %s=2 -> %s=1 -> %s=0\n", set.keys[2], set.keys[1],
             set.keys[0]);
    check_string("chaining dump exact", expected, dump.data);
    ho_buffer_free(&dump);
    ho_table_free(&table);

    /* Probe counts. */
    keys_in_bucket(&set, 0, 4, 4);
    ho_table_init(&table, HO_STRATEGY_CHAINING, 4, message, sizeof message);
    ho_table_put(&table, slice_of(set.keys[0]), slice_of("a"), &replaced, message,
                 sizeof message);
    check_size("chaining probes 0", 0, table.probes);
    ho_table_put(&table, slice_of(set.keys[1]), slice_of("b"), &replaced, message,
                 sizeof message);
    check_size("chaining probes 1", 1, table.probes);
    ho_table_put(&table, slice_of(set.keys[2]), slice_of("c"), &replaced, message,
                 sizeof message);
    check_size("chaining probes 3", 3, table.probes);
    check("chaining get head", ho_table_get(&table, slice_of(set.keys[2]), &value, message,
                                            sizeof message));
    check_size("chaining probes 4", 4, table.probes);
    check("chaining get tail", ho_table_get(&table, slice_of(set.keys[0]), &value, message,
                                            sizeof message));
    check_size("chaining probes 7", 7, table.probes);
    check("chaining has middle", ho_table_has(&table, slice_of(set.keys[1]), &replaced, message,
                                              sizeof message)
                                     && replaced);
    check_size("chaining probes 9", 9, table.probes);
    check("chaining has absent", ho_table_has(&table, slice_of(set.keys[3]), &replaced,
                                              message, sizeof message)
                                     && !replaced);
    check_size("chaining probes 12", 12, table.probes);
    check_size("chaining collisions", 2, table.collisions);
    ho_table_put(&table, slice_of(set.keys[1]), slice_of("w1"), &replaced, message,
                 sizeof message);
    check_size("chaining overwrite not collision", 2, table.collisions);
    ho_table_free(&table);

    /* Delete from the middle of a chain. */
    keys_in_bucket(&set, 3, 4, 3);
    ho_table_init(&table, HO_STRATEGY_CHAINING, 4, message, sizeof message);
    for (size_t index = 0; index < set.count; index++) {
        snprintf(values[index], sizeof values[index], "%zu", index);
        ho_table_put(&table, slice_of(set.keys[index]), slice_of(values[index]), &replaced,
                     message, sizeof message);
    }
    check("chaining delete middle", ho_table_delete(&table, slice_of(set.keys[1]), message,
                                                    sizeof message));
    check_size("chaining size after middle delete", 2, table.size);
    ho_buffer_init(&dump);
    ho_table_dump(&table, &dump);
    snprintf(expected, sizeof expected, "3: %s=2 -> %s=0\n", set.keys[2], set.keys[0]);
    check_string("chaining dump after middle delete", expected, dump.data);
    ho_buffer_free(&dump);
    check("chaining get head after delete", ho_table_get(&table, slice_of(set.keys[2]), &value,
                                                         message, sizeof message));
    check("chaining get tail after delete", ho_table_get(&table, slice_of(set.keys[0]), &value,
                                                         message, sizeof message));
    ho_table_free(&table);

    /* Delete head and tail. */
    keys_in_bucket(&set, 2, 4, 2);
    ho_table_init(&table, HO_STRATEGY_CHAINING, 4, message, sizeof message);
    ho_table_put(&table, slice_of(set.keys[0]), slice_of("a"), &replaced, message,
                 sizeof message);
    ho_table_put(&table, slice_of(set.keys[1]), slice_of("b"), &replaced, message,
                 sizeof message);
    ho_table_delete(&table, slice_of(set.keys[1]), message, sizeof message);
    ho_buffer_init(&dump);
    ho_table_dump(&table, &dump);
    snprintf(expected, sizeof expected, "2: %s=a\n", set.keys[0]);
    check_string("chaining dump after head delete", expected, dump.data);
    ho_buffer_free(&dump);
    ho_table_delete(&table, slice_of(set.keys[0]), message, sizeof message);
    check_size("chaining buckets used after all deleted", 0, ho_table_buckets_used(&table));
    check_size("chaining max chain historical", 2, table.max_chain);
    ho_table_free(&table);

    /* Growth thresholds and overwrite. */
    ho_table_init(&table, HO_STRATEGY_CHAINING, 4, message, sizeof message);
    ho_table_put(&table, slice_of("a"), slice_of("1"), &replaced, message, sizeof message);
    ho_table_put(&table, slice_of("b"), slice_of("2"), &replaced, message, sizeof message);
    ho_table_put(&table, slice_of("c"), slice_of("3"), &replaced, message, sizeof message);
    check_size("chaining capacity stays 4", 4, table.capacity);
    check_size("chaining resizes 0", 0, table.resizes);
    ho_table_put(&table, slice_of("d"), slice_of("4"), &replaced, message, sizeof message);
    check_size("chaining capacity 8 after 4th", 8, table.capacity);
    check_size("chaining resizes 1", 1, table.resizes);
    const char *letters[] = {"a", "b", "c", "d"};
    for (size_t index = 0; index < 4; index++) {
        check("chaining key present after grow",
              ho_table_has(&table, slice_of(letters[index]), &replaced, message,
                           sizeof message)
                  && replaced);
    }
    ho_table_free(&table);

    ho_table_init(&table, HO_STRATEGY_CHAINING, 4, message, sizeof message);
    char growth_keys[8][8];
    for (int index = 0; index < 7; index++) {
        snprintf(growth_keys[index], sizeof growth_keys[index], "k%d", index);
    }
    for (int index = 0; index < 3; index++) {
        ho_table_put(&table, slice_of(growth_keys[index]), slice_of("v"), &replaced, message,
                     sizeof message);
    }
    ho_table_put(&table, slice_of("k0"), slice_of("w"), &replaced, message, sizeof message);
    check_size("chaining overwrite no grow", 4, table.capacity);
    check_size("chaining overwrite no resize count", 0, table.resizes);
    const char *more_keys[] = {"k3", "k4", "k5", "k6"};
    ho_table_put(&table, slice_of(more_keys[0]), slice_of("3"), &replaced, message,
                 sizeof message);
    check_size("chaining second grow capacity", 8, table.capacity);
    ho_table_put(&table, slice_of(more_keys[1]), slice_of("4"), &replaced, message,
                 sizeof message);
    ho_table_put(&table, slice_of(more_keys[2]), slice_of("5"), &replaced, message,
                 sizeof message);
    check_size("chaining size 6", 6, table.size);
    ho_table_put(&table, slice_of(more_keys[3]), slice_of("6"), &replaced, message,
                 sizeof message);
    check_size("chaining capacity 16 at 7th", 16, table.capacity);
    check_size("chaining resizes 2", 2, table.resizes);
    ho_table_free(&table);

    /* 100 entries, growth and deletes. */
    ho_table_init(&table, HO_STRATEGY_CHAINING, 4, message, sizeof message);
    char many_keys[100][16];
    char many_values[100][16];
    for (int index = 0; index < 100; index++) {
        snprintf(many_keys[index], sizeof many_keys[index], "key%d", index);
        snprintf(many_values[index], sizeof many_values[index], "value%d", index);
        check("chaining put 100",
              ho_table_put(&table, slice_of(many_keys[index]), slice_of(many_values[index]),
                           &replaced, message, sizeof message));
    }
    check_size("chaining size 100", 100, table.size);
    check_size("chaining resizes 6", 6, table.resizes);
    for (int index = 0; index < 100; index += 2) {
        ho_table_delete(&table, slice_of(many_keys[index]), message, sizeof message);
    }
    check_size("chaining size 50 after deletes", 50, table.size);
    for (int index = 1; index < 100; index += 2) {
        if (ho_table_get(&table, slice_of(many_keys[index]), &value, message,
                         sizeof message)) {
            check_bytes("chaining 100 get", many_values[index], strlen(many_values[index]),
                        value.ptr, value.len);
        } else {
            check("chaining 100 get missing", false);
        }
    }
    ho_table_free(&table);

    /* Clear keeps capacity. */
    ho_table_init(&table, HO_STRATEGY_CHAINING, 16, message, sizeof message);
    char clear_keys[5][8];
    for (int index = 0; index < 5; index++) {
        snprintf(clear_keys[index], sizeof clear_keys[index], "k%d", index);
        ho_table_put(&table, slice_of(clear_keys[index]), slice_of("v"), &replaced, message,
                     sizeof message);
    }
    check("chaining clear", ho_table_clear(&table, message, sizeof message));
    check_size("chaining clear size", 0, table.size);
    check_size("chaining clear keeps capacity", 16, table.capacity);
    check("chaining put after clear", ho_table_put(&table, slice_of("after"), slice_of("1"),
                                                   &replaced, message, sizeof message));
    check("chaining get after clear", ho_table_get(&table, slice_of("after"), &value, message,
                                                   sizeof message));
    ho_table_free(&table);

    /* Load thousandths. */
    ho_table_init(&table, HO_STRATEGY_CHAINING, 8, message, sizeof message);
    check_size("chaining load 0", 0, ho_load_thousandths(&table));
    ho_table_put(&table, slice_of("a"), slice_of("1"), &replaced, message, sizeof message);
    check_size("chaining load 125", 125, ho_load_thousandths(&table));
    ho_table_put(&table, slice_of("b"), slice_of("2"), &replaced, message, sizeof message);
    ho_table_put(&table, slice_of("c"), slice_of("3"), &replaced, message, sizeof message);
    check_size("chaining load 375", 375, ho_load_thousandths(&table));
    ho_table_free(&table);
    ho_table_init(&table, HO_STRATEGY_CHAINING, 16, message, sizeof message);
    ho_table_put(&table, slice_of("a"), slice_of("1"), &replaced, message, sizeof message);
    check_size("chaining load 63", 63, ho_load_thousandths(&table));
    ho_table_free(&table);

    /* Sorted entries in code-point order. */
    ho_table_init(&table, HO_STRATEGY_CHAINING, 16, message, sizeof message);
    const char *ordered_input[] = {"b", "a", "\xef\xbf\xbd", "👋", "안", "A", "z", "é"};
    const char *ordered_expected[] = {"A", "a", "b", "z", "é", "안", "\xef\xbf\xbd", "👋"};
    for (size_t index = 0; index < 8; index++) {
        ho_table_put(&table, slice_of(ordered_input[index]), slice_of(ordered_input[index]),
                     &replaced, message, sizeof message);
    }
    entries = NULL;
    count = 0;
    check("chaining sorted entries", ho_table_entries_sorted(&table, &entries, &count, message,
                                                             sizeof message));
    check_size("chaining sorted count", 8, count);
    for (size_t index = 0; index < count; index++) {
        char key[8];
        size_t copy = entries[index].key.len < sizeof key - 1 ? entries[index].key.len
                                                              : sizeof key - 1;
        memcpy(key, entries[index].key.ptr, copy);
        key[copy] = '\0';
        check_string("chaining sorted key", ordered_expected[index], key);
    }
    free(entries);
    ho_table_free(&table);
}

/* -- probing -------------------------------------------------------------- */

static void probing_checks(void)
{
    char message[256];
    ho_table table;
    bool replaced = false;
    ho_slice value = {NULL, 0};
    ho_entry *entries = NULL;
    size_t count = 0;
    ho_buffer dump;
    char expected[256];
    key_set set;

    check("probing init", ho_table_init(&table, HO_STRATEGY_PROBING, 4, message,
                                        sizeof message));
    check_size("probing init capacity", 4, table.capacity);
    check_size("probing init size", 0, table.size);
    check_size("probing init tombstones", 0, table.tombstones);
    check_size("probing init max probe", 0, table.max_probe);
    check_size("probing init buckets used", 0, ho_table_buckets_used(&table));
    ho_buffer_init(&dump);
    ho_table_dump(&table, &dump);
    check_size("probing init dump empty", 0, dump.length);
    ho_buffer_free(&dump);
    ho_table_free(&table);

    /* Linear placement and probe counting. */
    keys_in_bucket(&set, 1, 4, 3);
    ho_table_init(&table, HO_STRATEGY_PROBING, 4, message, sizeof message);
    char probe_values[3][8];
    for (size_t index = 0; index < set.count; index++) {
        snprintf(probe_values[index], sizeof probe_values[index], "%zu", index);
        ho_table_put(&table, slice_of(set.keys[index]), slice_of(probe_values[index]),
                     &replaced, message, sizeof message);
    }
    ho_buffer_init(&dump);
    ho_table_dump(&table, &dump);
    snprintf(expected, sizeof expected, "1: %s=0\n2: %s=1\n3: %s=2\n", set.keys[0],
             set.keys[1], set.keys[2]);
    check_string("probing linear dump", expected, dump.data);
    ho_buffer_free(&dump);
    check_size("probing max probe 3", 3, table.max_probe);
    check_size("probing probes 6", 6, table.probes);
    check_size("probing collisions 2", 2, table.collisions);
    check_size("probing buckets used 3", 3, ho_table_buckets_used(&table));
    check_size("probing tombstones 0", 0, table.tombstones);
    ho_table_free(&table);

    keys_in_bucket(&set, 0, 4, 3);
    ho_table_init(&table, HO_STRATEGY_PROBING, 4, message, sizeof message);
    ho_table_put(&table, slice_of(set.keys[0]), slice_of("a"), &replaced, message,
                 sizeof message);
    check_size("probing probes 1", 1, table.probes);
    ho_table_put(&table, slice_of(set.keys[1]), slice_of("b"), &replaced, message,
                 sizeof message);
    check_size("probing probes 3", 3, table.probes);
    check_size("probing max probe 2", 2, table.max_probe);
    ho_table_get(&table, slice_of(set.keys[1]), &value, message, sizeof message);
    check_size("probing probes 5", 5, table.probes);
    check("probing has absent", ho_table_has(&table, slice_of(set.keys[2]), &replaced, message,
                                             sizeof message)
                                    && !replaced);
    check_size("probing probes 8", 8, table.probes);
    check_size("probing max probe 3", 3, table.max_probe);
    ho_table_free(&table);

    /* Tombstone keeps the search path. */
    keys_in_bucket(&set, 2, 4, 3);
    ho_table_init(&table, HO_STRATEGY_PROBING, 4, message, sizeof message);
    for (size_t index = 0; index < set.count; index++) {
        snprintf(probe_values[index], sizeof probe_values[index], "%zu", index);
        ho_table_put(&table, slice_of(set.keys[index]), slice_of(probe_values[index]),
                     &replaced, message, sizeof message);
    }
    check("probing delete middle", ho_table_delete(&table, slice_of(set.keys[1]), message,
                                                   sizeof message));
    check_size("probing size 2", 2, table.size);
    check_size("probing tombstones 1", 1, table.tombstones);
    check("probing get through tombstone",
          ho_table_get(&table, slice_of(set.keys[2]), &value, message, sizeof message));
    ho_buffer_init(&dump);
    ho_table_dump(&table, &dump);
    snprintf(expected, sizeof expected, "0: %s=2\n2: %s=0\n3: <tombstone>\n", set.keys[2],
             set.keys[0]);
    check_string("probing dump with tombstone", expected, dump.data);
    ho_buffer_free(&dump);
    ho_table_free(&table);

    /* Reusing the first tombstone. */
    keys_in_bucket(&set, 0, 4, 2);
    ho_table_init(&table, HO_STRATEGY_PROBING, 4, message, sizeof message);
    ho_table_put(&table, slice_of(set.keys[0]), slice_of("a"), &replaced, message,
                 sizeof message);
    ho_table_put(&table, slice_of(set.keys[1]), slice_of("b"), &replaced, message,
                 sizeof message);
    ho_table_delete(&table, slice_of(set.keys[0]), message, sizeof message);
    ho_table_put(&table, slice_of(set.keys[0]), slice_of("again"), &replaced, message,
                 sizeof message);
    check_size("probing tombstone reused", 0, table.tombstones);
    check_size("probing size after reuse", 2, table.size);
    ho_buffer_init(&dump);
    ho_table_dump(&table, &dump);
    snprintf(expected, sizeof expected, "0: %s=again\n1: %s=b\n", set.keys[0], set.keys[1]);
    check_string("probing dump after reuse", expected, dump.data);
    ho_buffer_free(&dump);
    ho_table_free(&table);

    /* A tombstone at home is not a collision. */
    ho_table_init(&table, HO_STRATEGY_PROBING, 4, message, sizeof message);
    ho_table_put(&table, slice_of(set.keys[0]), slice_of("a"), &replaced, message,
                 sizeof message);
    ho_table_delete(&table, slice_of(set.keys[0]), message, sizeof message);
    ho_table_put(&table, slice_of(set.keys[0]), slice_of("b"), &replaced, message,
                 sizeof message);
    check_size("probing tombstone home no collision", 0, table.collisions);
    ho_table_free(&table);

    /* Tombstones count toward the resize threshold. */
    keys_in_bucket(&set, 0, 4, 3);
    ho_table_init(&table, HO_STRATEGY_PROBING, 4, message, sizeof message);
    for (size_t index = 0; index < set.count; index++) {
        ho_table_put(&table, slice_of(set.keys[index]), slice_of("v"), &replaced, message,
                     sizeof message);
    }
    ho_table_delete(&table, slice_of(set.keys[0]), message, sizeof message);
    check_size("probing used 3 size 2", 2, table.size);
    check_size("probing tombstone 1 before grow", 1, table.tombstones);
    ho_table_put(&table, slice_of(set.keys[0]), slice_of("again"), &replaced, message,
                 sizeof message);
    check_size("probing grown to 8", 8, table.capacity);
    check_size("probing one resize", 1, table.resizes);
    check_size("probing tombstones cleared", 0, table.tombstones);
    check_size("probing size 3", 3, table.size);
    ho_table_free(&table);

    /* Clear removes tombstones. */
    ho_table_init(&table, HO_STRATEGY_PROBING, 8, message, sizeof message);
    ho_table_put(&table, slice_of("a"), slice_of("1"), &replaced, message, sizeof message);
    ho_table_delete(&table, slice_of("a"), message, sizeof message);
    check_size("probing tombstone before clear", 1, table.tombstones);
    ho_table_clear(&table, message, sizeof message);
    check_size("probing tombstone after clear", 0, table.tombstones);
    check_size("probing size after clear", 0, table.size);
    ho_table_free(&table);

    /* 50 entries rehash. */
    ho_table_init(&table, HO_STRATEGY_PROBING, 4, message, sizeof message);
    char fifty_keys[50][16];
    char fifty_values[50][16];
    for (int index = 0; index < 50; index++) {
        snprintf(fifty_keys[index], sizeof fifty_keys[index], "key%d", index);
        snprintf(fifty_values[index], sizeof fifty_values[index], "%d", index);
        check("probing put 50",
              ho_table_put(&table, slice_of(fifty_keys[index]), slice_of(fifty_values[index]),
                           &replaced, message, sizeof message));
    }
    check_size("probing size 50", 50, table.size);
    check_size("probing capacity 128", 128, table.capacity);
    check_size("probing resizes 5", 5, table.resizes);
    check_size("probing tombstones 0 after rehash", 0, table.tombstones);
    for (int index = 0; index < 50; index++) {
        if (ho_table_get(&table, slice_of(fifty_keys[index]), &value, message,
                         sizeof message)) {
            check_bytes("probing 50 get", fifty_values[index], strlen(fifty_values[index]),
                        value.ptr, value.len);
        } else {
            check("probing 50 get missing", false);
        }
    }
    ho_table_free(&table);

    /* A resizing put searches again after the grow. */
    ho_table_init(&table, HO_STRATEGY_PROBING, 4, message, sizeof message);
    char p_keys[4][8];
    for (int index = 0; index < 4; index++) {
        snprintf(p_keys[index], sizeof p_keys[index], "p%d", index);
    }
    for (int index = 0; index < 3; index++) {
        ho_table_put(&table, slice_of(p_keys[index]), slice_of("v"), &replaced, message,
                     sizeof message);
    }
    size_t before = table.probes;
    ho_table_put(&table, slice_of("p3"), slice_of("3"), &replaced, message, sizeof message);
    check_size("probing resize on p3", 1, table.resizes);
    check("probing resize probes at least 2", table.probes - before >= 2);

    /* Sorted entries in code-point order. */
    ho_table_free(&table);
    ho_table_init(&table, HO_STRATEGY_PROBING, 16, message, sizeof message);
    const char *ordered_input[] = {"b", "a", "\xef\xbf\xbd", "👋", "안", "A", "z", "é"};
    const char *ordered_expected[] = {"A", "a", "b", "z", "é", "안", "\xef\xbf\xbd", "👋"};
    for (size_t index = 0; index < 8; index++) {
        ho_table_put(&table, slice_of(ordered_input[index]), slice_of(ordered_input[index]),
                     &replaced, message, sizeof message);
    }
    entries = NULL;
    count = 0;
    check("probing sorted entries", ho_table_entries_sorted(&table, &entries, &count, message,
                                                            sizeof message));
    check_size("probing sorted count", 8, count);
    for (size_t index = 0; index < count; index++) {
        char key[8];
        size_t copy = entries[index].key.len < sizeof key - 1 ? entries[index].key.len
                                                              : sizeof key - 1;
        memcpy(key, entries[index].key.ptr, copy);
        key[copy] = '\0';
        check_string("probing sorted key", ordered_expected[index], key);
    }
    free(entries);
    ho_table_free(&table);
}

/* -- decoding, line splitting and parsing --------------------------------- */

static void parse_checks(void)
{
    char message[512];
    ho_source source;
    ho_program program;

    /* Strict UTF-8 decoding and BOM. */
    check("decode ascii",
          ho_source_from_bytes((const unsigned char *)"put a 1\n", 8, "s.ht", &source,
                               message, sizeof message));
    check_size("decode ascii lines", 1, source.line_count);
    ho_source_free(&source);
    const unsigned char bom_text[] = {0xEF, 0xBB, 0xBF, 'p', 'u', 't', ' ', 'a', ' ', '1', '\n'};
    check("decode drops one BOM",
          ho_source_from_bytes(bom_text, sizeof bom_text, "s.ht", &source, message,
                               sizeof message));
    check_size("decoded line length after BOM", 7, source.lines[0].len);
    ho_source_free(&source);
    check("decode invalid byte",
          !ho_source_from_bytes((const unsigned char *)"put a 1\n\xff\n", 9, "s.ht",
                                &source, message, sizeof message));
    check_string("decode invalid byte message", "'s.ht' is not valid UTF-8 (byte offset 8).",
                 message);
    check("decode truncated sequence",
          !ho_source_from_bytes((const unsigned char *)"\xea\xb0", 2, "s.ht", &source,
                                message, sizeof message));
    check_string("decode truncated message", "'s.ht' is not valid UTF-8 (byte offset 0).",
                 message);
    check("decode overlong rejected",
          !ho_source_from_bytes((const unsigned char *)"\xc0\xaf\n", 3, "s.ht", &source,
                                message, sizeof message));
    check("decode surrogate rejected",
          !ho_source_from_bytes((const unsigned char *)"\xed\xa0\x80\n", 4, "s.ht", &source,
                                message, sizeof message));
    check("decode above max rejected",
          !ho_source_from_bytes((const unsigned char *)"\xf4\x90\x80\x80\n", 5, "s.ht",
                                &source, message, sizeof message));

    /* Line splitting: LF, CRLF, bare CR. */
    check("decode lf", ho_source_from_bytes((const unsigned char *)"a\nb\n", 4, "s.ht",
                                            &source, message, sizeof message));
    check_size("lf line count", 2, source.line_count);
    ho_source_free(&source);
    check("decode crlf", ho_source_from_bytes((const unsigned char *)"a\r\nb\r\n", 6, "s.ht",
                                              &source, message, sizeof message));
    check_size("crlf line count", 2, source.line_count);
    ho_source_free(&source);
    check("decode bare cr", ho_source_from_bytes((const unsigned char *)"a\rb\r", 4, "s.ht",
                                                 &source, message, sizeof message));
    check_size("bare cr line count", 2, source.line_count);
    ho_source_free(&source);
    check("decode mixed", ho_source_from_bytes((const unsigned char *)"a\r\nb\rc\nd", 8, "s.ht",
                                               &source, message, sizeof message));
    check_size("mixed line count", 4, source.line_count);
    ho_source_free(&source);
    check("decode empty", ho_source_from_bytes((const unsigned char *)"", 0, "s.ht", &source,
                                               message, sizeof message));
    check_size("empty line count", 0, source.line_count);
    ho_source_free(&source);
    check("decode only terminators",
          ho_source_from_bytes((const unsigned char *)"\n\r\n\r", 4, "s.ht", &source, message,
                               sizeof message));
    check_size("only terminators line count", 3, source.line_count);
    ho_source_free(&source);

    /* parse_line through ho_parse_source. */
    check("parse put", ho_source_from_bytes((const unsigned char *)"put name Ada\n", 13, "s.ht",
                                            &source, message, sizeof message));
    check("parse put program", ho_parse_source(&source, &program, message, sizeof message));
    check_size("parse put count", 1, program.count);
    check("parse put kind", program.ops[0].kind == HO_PUT);
    check_size("parse put line", 1, program.ops[0].line);
    check_size("parse put column", 1, program.ops[0].column);
    check_bytes("parse put key", "name", 4, program.ops[0].key.ptr, program.ops[0].key.len);
    check_bytes("parse put value", "Ada", 3, program.ops[0].value.ptr,
                program.ops[0].value.len);
    ho_program_free(&program);
    ho_source_free(&source);

    /* Tabs, spaces and columns. */
    const char *spaced = "\t put\tname \t Ada  ";
    check("parse spaced", ho_source_from_bytes((const unsigned char *)spaced, strlen(spaced),
                                               "s.ht", &source, message, sizeof message));
    check("parse spaced program", ho_parse_source(&source, &program, message, sizeof message));
    check_size("parse spaced column", 3, program.ops[0].column);
    check_bytes("parse spaced key", "name", 4, program.ops[0].key.ptr, program.ops[0].key.len);
    ho_program_free(&program);
    ho_source_free(&source);

    /* Every command maps to its kind. */
    const char *lines = "put k v\n"
                        "get k\n"
                        "delete k\n"
                        "has k\n"
                        "hash k\n"
                        "size\n"
                        "empty\n"
                        "clear\n"
                        "keys\n"
                        "load\n"
                        "dump\n";
    check("parse all commands",
          ho_source_from_bytes((const unsigned char *)lines, strlen(lines), "s.ht", &source,
                               message, sizeof message));
    check("parse all commands program",
          ho_parse_source(&source, &program, message, sizeof message));
    check_size("parse all commands count", 11, program.count);
    check("parse all commands kinds",
          program.ops[0].kind == HO_PUT && program.ops[1].kind == HO_GET
              && program.ops[2].kind == HO_DELETE && program.ops[3].kind == HO_HAS
              && program.ops[4].kind == HO_HASH && program.ops[5].kind == HO_SIZE
              && program.ops[6].kind == HO_EMPTY && program.ops[7].kind == HO_CLEAR
              && program.ops[8].kind == HO_KEYS && program.ops[9].kind == HO_LOAD
              && program.ops[10].kind == HO_DUMP);
    ho_program_free(&program);
    ho_source_free(&source);

    /* Comments, blank lines and token contents. */
    const char *with_comments = "# header\n\n   # indented\nput #tag a#b\n  get #tag\n";
    check("parse comments",
          ho_source_from_bytes((const unsigned char *)with_comments, strlen(with_comments),
                               "s.ht", &source, message, sizeof message));
    check("parse comments program",
          ho_parse_source(&source, &program, message, sizeof message));
    check_size("parse comments count", 2, program.count);
    check_size("parse comments first line", 4, program.ops[0].line);
    check_bytes("parse hash key", "#tag", 4, program.ops[0].key.ptr, program.ops[0].key.len);
    check_bytes("parse hash value", "a#b", 3, program.ops[0].value.ptr,
                program.ops[0].value.len);
    check_size("parse comments second column", 3, program.ops[1].column);
    ho_program_free(&program);
    ho_source_free(&source);

    /* Grammar errors with positions. */
    check("parse error unknown",
          ho_source_from_bytes((const unsigned char *)"  push a 1\n", 11, "s.ht", &source,
                               message, sizeof message));
    check("parse error unknown fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error unknown message",
                 "s.ht: line 1, column 3: unknown command 'push'.", message);
    ho_source_free(&source);

    const char *korean_command = "  한글명령\n";
    check("parse error korean command",
          ho_source_from_bytes((const unsigned char *)korean_command,
                               strlen(korean_command), "s.ht", &source, message,
                               sizeof message));
    check("parse error korean command fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error korean command message",
                 "s.ht: line 1, column 3: unknown command '한글명령'.", message);
    ho_source_free(&source);

    check("parse error put empty",
          ho_source_from_bytes((const unsigned char *)"put\n", 4, "s.ht", &source, message,
                               sizeof message));
    check("parse error put empty fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error put empty message",
                 "s.ht: line 1, column 4: put requires two arguments.", message);
    ho_source_free(&source);

    check("parse error put one argument",
          ho_source_from_bytes((const unsigned char *)"  put key\n", 10, "s.ht", &source,
                               message, sizeof message));
    check("parse error put one argument fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error put one argument message",
                 "s.ht: line 1, column 6: put requires two arguments.", message);
    ho_source_free(&source);

    check("parse error put extra",
          ho_source_from_bytes((const unsigned char *)"put a b c\n", 10, "s.ht", &source,
                               message, sizeof message));
    check("parse error put extra fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error put extra message",
                 "s.ht: line 1, column 9: unexpected argument 'c'.", message);
    ho_source_free(&source);

    check("parse error get missing",
          ho_source_from_bytes((const unsigned char *)"get\n", 4, "s.ht", &source, message,
                               sizeof message));
    check("parse error get missing fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error get missing message",
                 "s.ht: line 1, column 4: get requires an argument.", message);
    ho_source_free(&source);

    check("parse error get extra",
          ho_source_from_bytes((const unsigned char *)"get a b\n", 8, "s.ht", &source, message,
                               sizeof message));
    check("parse error get extra fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error get extra message",
                 "s.ht: line 1, column 7: unexpected argument 'b'.", message);
    ho_source_free(&source);

    check("parse error delete missing",
          ho_source_from_bytes((const unsigned char *)"  delete  \n", 11, "s.ht", &source,
                               message, sizeof message));
    check("parse error delete missing fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error delete missing message",
                 "s.ht: line 1, column 9: delete requires an argument.", message);
    ho_source_free(&source);

    check("parse error size extra",
          ho_source_from_bytes((const unsigned char *)"size foo\n", 9, "s.ht", &source,
                               message, sizeof message));
    check("parse error size extra fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error size extra message",
                 "s.ht: line 1, column 6: unexpected argument 'foo'.", message);
    ho_source_free(&source);

    const char *emoji_extra = "put 👋 값 extra\n";
    check("parse error emoji extra",
          ho_source_from_bytes((const unsigned char *)emoji_extra, strlen(emoji_extra), "s.ht",
                               &source, message, sizeof message));
    check("parse error emoji extra fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error emoji extra message",
                 "s.ht: line 1, column 9: unexpected argument 'extra'.", message);
    ho_source_free(&source);

    const char *emoji_missing = "  put 👋\n";
    check("parse error emoji missing",
          ho_source_from_bytes((const unsigned char *)emoji_missing, strlen(emoji_missing),
                               "s.ht", &source, message, sizeof message));
    check("parse error emoji missing fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse error emoji missing message",
                 "s.ht: line 1, column 6: put requires two arguments.", message);
    ho_source_free(&source);

    /* First error wins; line numbers count blank and comment lines. */
    const char *late_error = "# header\nput a 1\nbogus\nget\n";
    check("parse late error",
          ho_source_from_bytes((const unsigned char *)late_error, strlen(late_error), "s.ht",
                               &source, message, sizeof message));
    check("parse late error fails",
          !ho_parse_source(&source, &program, message, sizeof message));
    check_string("parse late error message",
                 "s.ht: line 3, column 1: unknown command 'bogus'.", message);
    ho_source_free(&source);

    check("parse empty source",
          ho_source_from_bytes((const unsigned char *)"", 0, "s.ht", &source, message,
                               sizeof message));
    check("parse empty source program",
          ho_parse_source(&source, &program, message, sizeof message));
    check_size("parse empty source count", 0, program.count);
    ho_program_free(&program);
    ho_source_free(&source);

}

/* -- engine --------------------------------------------------------------- */

static void engine_checks(void)
{
    run_ctx ctx;

    check("engine put prints nothing",
          run_text(&ctx, "put a 1\nput b 2\n", "chaining", false, 0));
    check_output("engine put output", &ctx, "");
    check_size("engine put size", 2, ctx.result.size);
    run_free(&ctx);

    run_text(&ctx, "put a 1\nget a\n", "chaining", false, 0);
    check_output("engine get output", &ctx, "1\n");
    run_free(&ctx);

    run_text(&ctx, "put a 1\nput a 2\nget a\n", "chaining", false, 0);
    check_output("engine overwrite output", &ctx, "2\n");
    run_free(&ctx);

    run_text(&ctx, "put a 1\nhas a\nhas b\n", "chaining", false, 0);
    check_output("engine has output", &ctx, "true\nfalse\n");
    run_free(&ctx);

    run_text(&ctx, "put a 1\ndelete a\n", "chaining", false, 0);
    check_output("engine delete output", &ctx, "");
    check_size("engine delete count", 1, ctx.result.deletes);
    run_free(&ctx);

    run_text(&ctx, "size\nempty\nput a 1\nsize\nempty\n", "chaining", false, 0);
    check_output("engine size empty output", &ctx, "0\ntrue\n1\nfalse\n");
    run_free(&ctx);

    run_text(&ctx, "put a 1\nclear\nsize\nempty\nhas a\n", "chaining", false, 0);
    check_output("engine clear output", &ctx, "0\ntrue\nfalse\n");
    run_free(&ctx);

    run_text(&ctx, "put b 2\nput a 1\nput 안녕 세상\nkeys\n", "chaining", false, 0);
    check_output("engine keys sorted", &ctx, "[a, b, 안녕]\n");
    run_free(&ctx);

    run_text(&ctx, "keys\n", "chaining", false, 0);
    check_output("engine keys empty", &ctx, "[]\n");
    run_free(&ctx);

    run_text(&ctx, "load\nput a 1\nload\n", "chaining", false, 0);
    check_output("engine load output", &ctx, "0.000\n0.125\n");
    run_free(&ctx);

    run_text(&ctx, "hash a\nhash 안녕\n", "chaining", false, 0);
    check_output("engine hash output", &ctx, "af63dc4c8601ec8c\nc350dc13bddecc69\n");
    run_free(&ctx);

    run_text(&ctx, "put a 1\nput 👋 2\ndump\n", "chaining", true, 4);
    check_output("engine dump chaining", &ctx, "0: 👋=2 -> a=1\n");
    run_free(&ctx);

    run_text(&ctx, "put a 1\nput 👋 2\ndelete a\ndump\n", "probing", true, 4);
    check_output("engine dump probing tombstone", &ctx, "0: <tombstone>\n1: 👋=2\n");
    run_free(&ctx);

    run_text(&ctx, "dump\n", "probing", false, 0);
    check_output("engine dump empty", &ctx, "");
    run_free(&ctx);

    /* Both strategies produce the same operation output without dump. */
    const char *shared = "put name Ada\nput lang Python\nput name Grace\nhas lang\nget name\n"
                         "keys\nsize\ndelete lang\nhas lang\nload\nput 안녕 세상\nget 안녕\n"
                         "hash 안녕\nkeys\n";
    run_ctx chaining_ctx;
    run_ctx probing_ctx;
    check("engine both chaining", run_text(&chaining_ctx, shared, "chaining", false, 0));
    check("engine both probing", run_text(&probing_ctx, shared, "probing", false, 0));
    check_bytes("engine both same output", chaining_ctx.result.output.data,
                chaining_ctx.result.output.length, probing_ctx.result.output.data,
                probing_ctx.result.output.length);
    check_size("engine both same size", chaining_ctx.result.size, probing_ctx.result.size);
    check_size("engine both same entry count", chaining_ctx.result.entry_count,
               probing_ctx.result.entry_count);
    for (size_t index = 0; index < chaining_ctx.result.entry_count; index++) {
        check_size("engine both same entry key length", chaining_ctx.result.entries[index].key.len,
                   probing_ctx.result.entries[index].key.len);
        if (chaining_ctx.result.entries[index].key.len == probing_ctx.result.entries[index].key.len
            && chaining_ctx.result.entries[index].value.len
                   == probing_ctx.result.entries[index].value.len) {
            check("engine both same entry bytes",
                  memcmp(chaining_ctx.result.entries[index].key.ptr,
                         probing_ctx.result.entries[index].key.ptr,
                         chaining_ctx.result.entries[index].key.len)
                      == 0
                      && memcmp(chaining_ctx.result.entries[index].value.ptr,
                                probing_ctx.result.entries[index].value.ptr,
                                chaining_ctx.result.entries[index].value.len)
                             == 0);
        } else {
            check("engine both same entry bytes", false);
        }
    }
    run_free(&chaining_ctx);
    run_free(&probing_ctx);

    /* Counters. */
    run_text(&ctx,
             "put a 1\nput b 2\nput a 3\nhas a\nhas z\nget b\ndelete b\nkeys\nload\ndump\n",
             "chaining", true, 8);
    check_size("engine operations", 10, ctx.result.operations);
    check_size("engine puts", 3, ctx.result.puts);
    check_size("engine overwrites", 1, ctx.result.overwrites);
    check_size("engine deletes", 1, ctx.result.deletes);
    check_size("engine lookups", 3, ctx.result.lookups);
    check_size("engine final size", 1, ctx.result.size);
    check_size("engine peak size", 2, ctx.result.peak_size);
    check_size("engine capacity", 8, ctx.result.capacity);
    check_size("engine load thousandths", 125, ctx.result.load_thousandths);
    check_size("engine entry count", 1, ctx.result.entry_count);
    check_bytes("engine entry key", "a", 1, ctx.result.entries[0].key.ptr,
                ctx.result.entries[0].key.len);
    check_bytes("engine entry value", "3", 1, ctx.result.entries[0].value.ptr,
                ctx.result.entries[0].value.len);
    run_free(&ctx);

    /* Peak size is historical. */
    run_text(&ctx, "put a 1\nput b 2\ndelete a\ndelete b\nsize\n", "chaining", false, 0);
    check_size("engine peak historical size", 0, ctx.result.size);
    check_size("engine peak historical", 2, ctx.result.peak_size);
    run_free(&ctx);

    /* Resizes. */
    run_text(&ctx,
             "put k0 0\nput k1 1\nput k2 2\nput k3 3\nput k4 4\nput k5 5\nput k6 6\n",
             "chaining", true, 4);
    check_size("engine resizes capacity", 16, ctx.result.capacity);
    check_size("engine resizes count", 2, ctx.result.resizes);
    check_size("engine resizes size", 7, ctx.result.size);
    run_free(&ctx);

    /* Strategy-specific statistics. */
    run_text(&ctx, "put a 1\nput 👋 2\n", "chaining", true, 4);
    check("engine chaining max chain", ctx.result.has_max_chain
                                           && ctx.result.max_chain == 2);
    check("engine chaining no max probe", !ctx.result.has_max_probe);
    check("engine chaining no tombstones", !ctx.result.has_tombstones);
    check_size("engine chaining collisions", 1, ctx.result.collisions);
    check_size("engine chaining probes", 1, ctx.result.probes);
    check_size("engine chaining buckets used", 1, ctx.result.buckets_used);
    check_size("engine chaining resizes 0", 0, ctx.result.resizes);
    run_free(&ctx);

    run_text(&ctx, "put a 1\nput 👋 2\n", "probing", true, 4);
    check("engine probing no max chain", !ctx.result.has_max_chain);
    check("engine probing max probe 2", ctx.result.has_max_probe
                                            && ctx.result.max_probe == 2);
    check("engine probing tombstones 0", ctx.result.has_tombstones
                                             && ctx.result.tombstones == 0);
    check_size("engine probing collisions", 1, ctx.result.collisions);
    check_size("engine probing probes", 3, ctx.result.probes);
    check_size("engine probing buckets used", 2, ctx.result.buckets_used);
    run_free(&ctx);

    run_text(&ctx, "put a 1\nput 👋 2\ndelete a\nput c 3\n", "probing", true, 4);
    check_size("engine probing tombstone count", 1, ctx.result.tombstones);
    check_size("engine probing tombstone size", 2, ctx.result.size);
    check_size("engine probing tombstone buckets", 2, ctx.result.buckets_used);
    run_free(&ctx);

    run_text(&ctx, "put a 1\nput b 2\nput c 3\n", "chaining", true, 8);
    check_size("engine load 375", 375, ctx.result.load_thousandths);
    run_free(&ctx);

    run_text(&ctx, "size\n", "probing", true, 32);
    check_size("engine initial capacity", 32, ctx.result.capacity);
    run_free(&ctx);

    /* Runtime errors. */
    check("engine get missing fails",
          !run_text(&ctx, "put a 1\n  get missing\n", "chaining", false, 0));
    check_string("engine get missing message",
                 "s.ht: line 2, column 3: key 'missing' not found.", ctx.message);
    run_free(&ctx);

    check("engine delete missing fails",
          !run_text(&ctx, "delete ghost\n", "chaining", false, 0));
    check_string("engine delete missing message",
                 "s.ht: line 1, column 1: key 'ghost' not found.", ctx.message);
    run_free(&ctx);

    check("engine get after delete fails",
          !run_text(&ctx, "put a 1\ndelete a\nget a\n", "probing", false, 0));
    check_string("engine get after delete message",
                 "s.ht: line 3, column 1: key 'a' not found.", ctx.message);
    run_free(&ctx);

    check("engine syntax error wins over runtime",
          !run_text(&ctx, "get missing\nbogus\n", "chaining", false, 0));
    check_string("engine syntax error wins message",
                 "s.ht: line 2, column 1: unknown command 'bogus'.", ctx.message);
    run_free(&ctx);

    check("engine korean runtime error",
          !run_text(&ctx, "  put 안녕 세상\n\t get 없는키\n", "chaining", false, 0));
    check_string("engine korean runtime error message",
                 "s.ht: line 2, column 3: key '없는키' not found.", ctx.message);
    run_free(&ctx);

    check("engine probing missing message",
          !run_text(&ctx, "has a\nget a\n", "probing", false, 0));
    check_string("engine probing missing message text",
                 "s.ht: line 2, column 1: key 'a' not found.", ctx.message);
    run_free(&ctx);

    check("engine unknown strategy fails",
          !run_text(&ctx, "size\n", "tree", false, 0));
    check_string("engine unknown strategy message", "unknown strategy 'tree'", ctx.message);
    run_free(&ctx);
}

/* -- reports -------------------------------------------------------------- */

static void render_checks(void)
{
    run_ctx ctx;
    ho_buffer out;
    ho_buffer_init(&out);

    ho_json_quote(&out, "abc", 3);
    check_string("json quote plain", "\"abc\"", out.data);
    out.length = 0;
    ho_json_quote(&out, "안녕", strlen("안녕"));
    check_string("json quote korean", "\"안녕\"", out.data);
    out.length = 0;
    ho_json_quote(&out, "👋", strlen("👋"));
    check_string("json quote emoji", "\"👋\"", out.data);
    out.length = 0;
    ho_json_quote(&out, "a\"b\\c", 5);
    check_string("json quote quote and backslash", "\"a\\\"b\\\\c\"", out.data);
    out.length = 0;
    const char controls[3] = {0, 1, 0x1f};
    ho_json_quote(&out, controls, 3);
    check_string("json quote controls", "\"\\u0000\\u0001\\u001f\"", out.data);
    out.length = 0;
    ho_json_quote(&out, "\n\r\t\b\f", 5);
    check_string("json quote named escapes", "\"\\n\\r\\t\\b\\f\"", out.data);
    out.length = 0;

    /* Stats: empty chaining and probing. */
    run_text(&ctx, "", "chaining", false, 0);
    ho_render_stats(&ctx.result, &out);
    const char *chaining_empty = "strategy        chaining\n"
                                 "capacity        8\n"
                                 "size            0\n"
                                 "peakSize        0\n"
                                 "loadFactor      0.000\n"
                                 "operations      0\n"
                                 "puts            0\n"
                                 "overwrites      0\n"
                                 "deletes         0\n"
                                 "lookups         0\n"
                                 "resizes         0\n"
                                 "collisions      0\n"
                                 "probes          0\n"
                                 "maxChain        0\n"
                                 "maxProbe        -\n"
                                 "tombstones      -\n"
                                 "bucketsUsed     0\n"
                                 "entries         []\n";
    check_string("stats empty chaining exact", chaining_empty, out.data);
    out.length = 0;
    run_free(&ctx);

    run_text(&ctx, "", "probing", false, 0);
    ho_render_stats(&ctx.result, &out);
    const char *probing_empty = "strategy        probing\n"
                                "capacity        8\n"
                                "size            0\n"
                                "peakSize        0\n"
                                "loadFactor      0.000\n"
                                "operations      0\n"
                                "puts            0\n"
                                "overwrites      0\n"
                                "deletes         0\n"
                                "lookups         0\n"
                                "resizes         0\n"
                                "collisions      0\n"
                                "probes          0\n"
                                "maxChain        -\n"
                                "maxProbe        0\n"
                                "tombstones      0\n"
                                "bucketsUsed     0\n"
                                "entries         []\n";
    check_string("stats empty probing exact", probing_empty, out.data);
    out.length = 0;
    run_free(&ctx);

    run_text(&ctx, "put a 1\nput 👋 2\nput a 3\nget 👋\ndelete 👋\nkeys\n", "chaining", true, 4);
    ho_render_stats(&ctx.result, &out);
    const char *chaining_rows = "strategy        chaining\n"
                                "capacity        4\n"
                                "size            1\n"
                                "peakSize        2\n"
                                "loadFactor      0.250\n"
                                "operations      6\n"
                                "puts            3\n"
                                "overwrites      1\n"
                                "deletes         1\n"
                                "lookups         1\n"
                                "resizes         0\n"
                                "collisions      1\n"
                                "probes          5\n"
                                "maxChain        2\n"
                                "maxProbe        -\n"
                                "tombstones      -\n"
                                "bucketsUsed     1\n"
                                "entries         [a=3]\n";
    check_string("stats chaining rows exact", chaining_rows, out.data);
    out.length = 0;
    run_free(&ctx);

    run_text(&ctx, "put a 1\nput 👋 2\ndelete a\nput c 3\n", "probing", true, 4);
    ho_render_stats(&ctx.result, &out);
    const char *probing_rows = "strategy        probing\n"
                               "capacity        4\n"
                               "size            2\n"
                               "peakSize        2\n"
                               "loadFactor      0.500\n"
                               "operations      4\n"
                               "puts            3\n"
                               "overwrites      0\n"
                               "deletes         1\n"
                               "lookups         0\n"
                               "resizes         0\n"
                               "collisions      1\n"
                               "probes          5\n"
                               "maxChain        -\n"
                               "maxProbe        2\n"
                               "tombstones      1\n"
                               "bucketsUsed     2\n"
                               "entries         [c=3, 👋=2]\n";
    check_string("stats probing rows exact", probing_rows, out.data);
    out.length = 0;
    run_free(&ctx);

    /* JSON: empty probing table. */
    run_text(&ctx, "", "probing", false, 0);
    ho_render_json(&ctx.result, &out);
    const char *json_empty = "{\n"
                             "  \"strategy\": \"probing\",\n"
                             "  \"capacity\": 8,\n"
                             "  \"size\": 0,\n"
                             "  \"peakSize\": 0,\n"
                             "  \"loadFactor\": 0.000,\n"
                             "  \"operations\": 0,\n"
                             "  \"puts\": 0,\n"
                             "  \"overwrites\": 0,\n"
                             "  \"deletes\": 0,\n"
                             "  \"lookups\": 0,\n"
                             "  \"resizes\": 0,\n"
                             "  \"collisions\": 0,\n"
                             "  \"probes\": 0,\n"
                             "  \"maxChain\": null,\n"
                             "  \"maxProbe\": 0,\n"
                             "  \"tombstones\": 0,\n"
                             "  \"bucketsUsed\": 0,\n"
                             "  \"entries\": []\n"
                             "}\n";
    check_string("json empty probing exact", json_empty, out.data);
    out.length = 0;
    run_free(&ctx);

    /* JSON: entries. */
    run_text(&ctx, "put a 1\nput 👋 2\n", "chaining", false, 0);
    ho_render_json(&ctx.result, &out);
    const char *json_entries = "{\n"
                               "  \"strategy\": \"chaining\",\n"
                               "  \"capacity\": 8,\n"
                               "  \"size\": 2,\n"
                               "  \"peakSize\": 2,\n"
                               "  \"loadFactor\": 0.250,\n"
                               "  \"operations\": 2,\n"
                               "  \"puts\": 2,\n"
                               "  \"overwrites\": 0,\n"
                               "  \"deletes\": 0,\n"
                               "  \"lookups\": 0,\n"
                               "  \"resizes\": 0,\n"
                               "  \"collisions\": 0,\n"
                               "  \"probes\": 0,\n"
                               "  \"maxChain\": 1,\n"
                               "  \"maxProbe\": null,\n"
                               "  \"tombstones\": null,\n"
                               "  \"bucketsUsed\": 2,\n"
                               "  \"entries\": [\n"
                               "    {\"key\": \"a\", \"value\": \"1\"},\n"
                               "    {\"key\": \"👋\", \"value\": \"2\"}\n"
                               "  ]\n"
                               "}\n";
    check_string("json entries exact", json_entries, out.data);
    out.length = 0;
    run_free(&ctx);

    /* JSON escaping of quotes and control characters. */
    const char *quote_script = "put k a\"b\\c\n";
    run_text(&ctx, quote_script, "chaining", false, 0);
    ho_render_json(&ctx.result, &out);
    check_contains("json escapes value", out.data, "\"value\": \"a\\\"b\\\\c\"");
    out.length = 0;
    run_free(&ctx);

    const char control_script[] = {'p', 'u', 't', ' ', 'k', ' ', 0x01, '\n'};
    ho_source source;
    ho_program program;
    char message[256];
    check("render control script source",
          ho_source_from_bytes((const unsigned char *)control_script, sizeof control_script,
                               "s.ht", &source, message, sizeof message));
    check("render control script parse",
          ho_parse_source(&source, &program, message, sizeof message));
    check("render control script execute",
          ho_execute(&source, &program, "chaining", false, 0, &ctx.result, message,
                     sizeof message));
    ho_render_json(&ctx.result, &out);
    check_contains("json escapes control", out.data, "\"value\": \"\\u0001\"");
    ho_result_free(&ctx.result);
    ho_program_free(&program);
    ho_source_free(&source);

    ho_buffer_free(&out);
}

/* -- reading from disk ---------------------------------------------------- */

static void file_checks(void)
{
    char message[512];
    ho_source source;

    check("missing file fails",
          !ho_read_source("/definitely/not/here.ht", stdin, &source, message,
                          sizeof message));
    check_string("missing file message",
                 "cannot read '/definitely/not/here.ht': No such file or directory", message);

    const char *path = "/tmp/hashops-test-source.ht";
    FILE *handle = fopen(path, "wb");
    if (handle != NULL) {
        fputs("put a 1\r\nput b 2\rdump", handle);
        fclose(handle);
        check("read sample file succeeds",
              ho_read_source(path, stdin, &source, message, sizeof message));
        check_size("read sample file lines", 3, source.line_count);
        check_string("read sample file name", path, source.name);
        ho_source_free(&source);
        remove(path);
    }

    const char *bad_path = "/tmp/hashops-test-bad.ht";
    handle = fopen(bad_path, "wb");
    if (handle != NULL) {
        fputs("size\n", handle);
        fputc(0xFF, handle);
        fclose(handle);
        check("read bad file fails",
              !ho_read_source(bad_path, stdin, &source, message, sizeof message));
        check_string("read bad file message",
                     "'/tmp/hashops-test-bad.ht' is not valid UTF-8 (byte offset 5).",
                     message);
        remove(bad_path);
    }
}

int main(void)
{
    hashing_checks();
    chaining_checks();
    probing_checks();
    parse_checks();
    engine_checks();
    render_checks();
    file_checks();

    if (checks_failed == 0) {
        printf("%d checks passed.\n", checks_run);
        return 0;
    }
    fprintf(stderr, "%d passed, %d failed.\n", checks_run - checks_failed, checks_failed);
    return 1;
}
