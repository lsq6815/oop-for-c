#include "bench_harness.h"

#include <oop/oop.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define COMPOSITE_FNV_SEED 1469598103934665603ULL
#define COMPOSITE_FNV_PRIME 1099511628211ULL

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}

/* ------------------------------------------------------------------------- */
/* 1. Sort 128 Numbers (selection sort on Array)                            */
/* ------------------------------------------------------------------------- */

#define SORT_COUNT 128
#define SORT_VERIFY_COUNT 8

static id g_sort_indices[SORT_COUNT];
static int g_sort_fixture_ready = 0;

static void ensure_sort_fixtures(void) {
    if (g_sort_fixture_ready) return;
    for (int i = 0; i < SORT_COUNT; i++) {
        g_sort_indices[i] = box_int(i);
    }
    g_sort_fixture_ready = 1;
}

static uint64_t sort_values_batch(const int *input, size_t n, int *out_sorted) {
    if (n > (size_t)SORT_COUNT) return 0;
    ensure_sort_fixtures();

    id source = send(Array, sel("new"));
    for (size_t i = 0; i < n; i++) {
        id boxed = box_int(input[i]);
        send(source, sel("addObject:"), boxed);
        send(boxed, sel("release"));
    }

    /*
     * Selection sort performed entirely with Array operations: scan the
     * remaining elements via objectAtIndex:, append the minimum to the
     * result Array, then remove it from the source Array.  Elements never
     * leave Array storage.
     */
    id result = send(Array, sel("new"));
    size_t remaining = n;
    while (remaining > 0) {
        id best = send(source, sel("objectAtIndex:"), g_sort_indices[0]);
        int best_value = unbox_int(best);
        size_t best_index = 0;
        for (size_t i = 1; i < remaining; i++) {
            id candidate = send(source, sel("objectAtIndex:"), g_sort_indices[i]);
            int value = unbox_int(candidate);
            if (value < best_value) {
                best = candidate;
                best_value = value;
                best_index = i;
            }
        }
        send(result, sel("addObject:"), best);
        send(source, sel("removeObjectAtIndex:"), g_sort_indices[best_index]);
        remaining--;
    }

    uint64_t checksum = COMPOSITE_FNV_SEED;
    for (size_t i = 0; i < n; i++) {
        id elem = send(result, sel("objectAtIndex:"), g_sort_indices[i]);
        int value = unbox_int(elem);
        if (out_sorted != NULL) out_sorted[i] = value;
        checksum ^= (uint64_t)(uint32_t)value;
        checksum *= COMPOSITE_FNV_PRIME;
    }
    send(result, sel("release"));
    send(source, sel("release"));
    return checksum;
}

static void bench_sort_numbers(uint64_t iterations, uint64_t *sink) {
    for (uint64_t it = 0; it < iterations; it++) {
        int input[SORT_COUNT];
        uint32_t state = 0x12345678u;
        for (size_t i = 0; i < (size_t)SORT_COUNT; i++) {
            state = state * 1664525u + 1013904223u;
            input[i] = (int)(state >> 8) - 8388608;
        }
        *sink += sort_values_batch(input, (size_t)SORT_COUNT, NULL);
    }
}

static int verify_sort_numbers(void) {
    static const int input[SORT_VERIFY_COUNT] = {5, -1, 9, 3, 3, 0, 17, -8};
    int sorted[SORT_VERIFY_COUNT];
    uint64_t checksum = sort_values_batch(input, (size_t)SORT_VERIFY_COUNT, sorted);
    int expected[SORT_VERIFY_COUNT];
    memcpy(expected, input, sizeof(expected));
    for (size_t i = 0; i + 1 < (size_t)SORT_VERIFY_COUNT; i++) {
        size_t min_index = i;
        for (size_t j = i + 1; j < (size_t)SORT_VERIFY_COUNT; j++) {
            if (expected[j] < expected[min_index]) min_index = j;
        }
        if (min_index != i) {
            int tmp = expected[i];
            expected[i] = expected[min_index];
            expected[min_index] = tmp;
        }
    }

    int ok = 1;
    for (size_t i = 0; i < (size_t)SORT_VERIFY_COUNT; i++) {
        if (sorted[i] != expected[i]) ok = 0;
        if (i > 0 && sorted[i - 1] > sorted[i]) ok = 0;
    }
    uint64_t expected_checksum = COMPOSITE_FNV_SEED;
    for (size_t i = 0; i < (size_t)SORT_VERIFY_COUNT; i++) {
        expected_checksum ^= (uint64_t)(uint32_t)expected[i];
        expected_checksum *= COMPOSITE_FNV_PRIME;
    }
    if (checksum != expected_checksum) ok = 0;
    return ok;
}

/* ------------------------------------------------------------------------- */
/* 2. Cache mixed (Dictionary, capacity 64)                                  */
/* ------------------------------------------------------------------------- */

#define CACHE_KEY_COUNT 128
#define CACHE_CAPACITY 64
#define CACHE_BATCH_OPS 1024u
#define CACHE_MISS_TAG 0x9E3779B97F4A7C15ULL

static int g_cache_ready = 0;
static id g_cache_keys[CACHE_KEY_COUNT];
static id g_cache_values[CACHE_KEY_COUNT];
static id g_cache_zero = nil;

static void ensure_cache_fixtures(void) {
    if (g_cache_ready) return;
    g_cache_zero = box_int(0);
    for (int i = 0; i < CACHE_KEY_COUNT; i++) {
        char buf[32];
        (void)snprintf(buf, sizeof(buf), "cache-key-%03d", i);
        g_cache_keys[i] = string_from_cstr(buf);
        g_cache_values[i] = box_int(i * 17 + 3);
    }
    g_cache_ready = 1;
}

static uint64_t cache_mix(uint64_t hash, uint64_t value) {
    hash ^= value;
    hash *= COMPOSITE_FNV_PRIME;
    return hash;
}

static void cache_put(id dict, id queue, size_t *len, id key, id value) {
    id existing = send(dict, sel("objectForKey:"), key);
    if (existing != nil) {
        send(dict, sel("setObject:forKey:"), value, key);
        return;
    }
    if (*len >= (size_t)CACHE_CAPACITY) {
        id oldest = send(queue, sel("objectAtIndex:"), g_cache_zero);
        send(dict, sel("removeObjectForKey:"), oldest);
        send(queue, sel("removeObjectAtIndex:"), g_cache_zero);
        (*len)--;
    }
    send(dict, sel("setObject:forKey:"), value, key);
    send(queue, sel("addObject:"), key);
    (*len)++;
}

static id cache_get_fold(id dict, id key, uint64_t *hash,
                         uint64_t *hits, uint64_t *misses) {
    id value = send(dict, sel("objectForKey:"), key);
    if (value != nil) {
        (*hits)++;
        *hash = cache_mix(*hash, (uint64_t)(uint32_t)unbox_int(value));
    } else {
        (*misses)++;
        *hash = cache_mix(*hash, CACHE_MISS_TAG);
    }
    return value;
}

static void bench_cache_mixed(uint64_t iterations, uint64_t *sink) {
    ensure_cache_fixtures();
    for (uint64_t it = 0; it < iterations; it++) {
        id pool = make_pool();
        id dict = send(Dictionary, sel("new"));
        id queue = send(Array, sel("new"));
        size_t len = 0;
        uint64_t hash = COMPOSITE_FNV_SEED;
        uint64_t hits = 0;
        uint64_t misses = 0;
        uint32_t state = 0x12345678u;
        for (uint32_t op = 0; op < CACHE_BATCH_OPS; op++) {
            state = state * 1664525u + 1013904223u;
            unsigned idx = (unsigned)((state >> 9) % (uint32_t)CACHE_KEY_COUNT);
            if (((state >> 16) & 3u) == 0u) {
                cache_put(dict, queue, &len, g_cache_keys[idx], g_cache_values[idx]);
            } else {
                (void)cache_get_fold(dict, g_cache_keys[idx], &hash, &hits, &misses);
            }
        }
        *sink += hash ^ (hits << 1) ^ (misses << 2) ^ (uint64_t)len;
        send(dict, sel("release"));
        send(queue, sel("release"));
        send(pool, sel("drain"));
    }
}

static int verify_cache_mixed(void) {
    ensure_cache_fixtures();
    id pool = make_pool();
    id dict = send(Dictionary, sel("new"));
    id queue = send(Array, sel("new"));
    size_t len = 0;
    uint64_t hash = COMPOSITE_FNV_SEED;
    uint64_t hits = 0;
    uint64_t misses = 0;
    uint64_t exp_hash = COMPOSITE_FNV_SEED;
    uint64_t exp_hits = 0;
    uint64_t exp_misses = 0;
    int ok = 1;
    id value = nil;

    /* Miss on an empty cache. */
    value = cache_get_fold(dict, g_cache_keys[5], &hash, &hits, &misses);
    if (value != nil) ok = 0;
    exp_misses++;
    exp_hash = cache_mix(exp_hash, CACHE_MISS_TAG);

    /* Insert, then hit. */
    cache_put(dict, queue, &len, g_cache_keys[5], g_cache_values[5]);
    if (len != 1) ok = 0;
    value = cache_get_fold(dict, g_cache_keys[5], &hash, &hits, &misses);
    if (value == nil || unbox_int(value) != unbox_int(g_cache_values[5])) ok = 0;
    exp_hits++;
    exp_hash = cache_mix(exp_hash, (uint64_t)(uint32_t)unbox_int(g_cache_values[5]));

    /* Overwrite an existing key: no new queue entry. */
    id temp = box_int(777);
    cache_put(dict, queue, &len, g_cache_keys[5], temp);
    send(temp, sel("release"));
    if (len != 1) ok = 0;
    id count_obj = send(queue, sel("count"));
    if (count_obj == nil || unbox_ullong(count_obj) != 1) ok = 0;
    id zero = box_int(0);
    if (send(queue, sel("objectAtIndex:"), zero) != g_cache_keys[5]) ok = 0;
    send(zero, sel("release"));
    value = cache_get_fold(dict, g_cache_keys[5], &hash, &hits, &misses);
    if (value == nil || unbox_int(value) != 777) ok = 0;
    exp_hits++;
    exp_hash = cache_mix(exp_hash, 777u);

    /* Fill to capacity with distinct keys (keys 0..63, key 5 is already in). */
    for (int k = 0; k < CACHE_CAPACITY; k++) {
        if (k == 5) continue;
        cache_put(dict, queue, &len, g_cache_keys[k], g_cache_values[k]);
    }
    if (len != (size_t)CACHE_CAPACITY) ok = 0;
    count_obj = send(dict, sel("count"));
    if (count_obj == nil || unbox_ullong(count_obj) != (unsigned long long)CACHE_CAPACITY) ok = 0;
    count_obj = send(queue, sel("count"));
    if (count_obj == nil || unbox_ullong(count_obj) != (unsigned long long)CACHE_CAPACITY) ok = 0;

    /* Insert key 64: evicts FIFO oldest, key 5. */
    cache_put(dict, queue, &len, g_cache_keys[64], g_cache_values[64]);
    if (len != (size_t)CACHE_CAPACITY) ok = 0;
    value = cache_get_fold(dict, g_cache_keys[5], &hash, &hits, &misses);
    if (value != nil) ok = 0;
    exp_misses++;
    exp_hash = cache_mix(exp_hash, CACHE_MISS_TAG);

    value = cache_get_fold(dict, g_cache_keys[0], &hash, &hits, &misses);
    if (value == nil || unbox_int(value) != unbox_int(g_cache_values[0])) ok = 0;
    exp_hits++;
    exp_hash = cache_mix(exp_hash, (uint64_t)(uint32_t)unbox_int(g_cache_values[0]));

    value = cache_get_fold(dict, g_cache_keys[64], &hash, &hits, &misses);
    if (value == nil || unbox_int(value) != unbox_int(g_cache_values[64])) ok = 0;
    exp_hits++;
    exp_hash = cache_mix(exp_hash, (uint64_t)(uint32_t)unbox_int(g_cache_values[64]));

    /* Overwrite key 10 after eviction: len, FIFO order unchanged. */
    temp = box_int(888);
    cache_put(dict, queue, &len, g_cache_keys[10], temp);
    send(temp, sel("release"));
    if (len != (size_t)CACHE_CAPACITY) ok = 0;
    zero = box_int(0);
    if (send(queue, sel("objectAtIndex:"), zero) != g_cache_keys[0]) ok = 0;
    send(zero, sel("release"));
    value = cache_get_fold(dict, g_cache_keys[10], &hash, &hits, &misses);
    if (value == nil || unbox_int(value) != 888) ok = 0;
    exp_hits++;
    exp_hash = cache_mix(exp_hash, 888u);

    count_obj = send(dict, sel("count"));
    if (count_obj == nil || unbox_ullong(count_obj) != (unsigned long long)CACHE_CAPACITY) ok = 0;
    count_obj = send(queue, sel("count"));
    if (count_obj == nil || unbox_ullong(count_obj) != (unsigned long long)CACHE_CAPACITY) ok = 0;

    if (hits != exp_hits || misses != exp_misses || hash != exp_hash) ok = 0;
    if (exp_hits != 5 || exp_misses != 2) ok = 0;

    send(dict, sel("release"));
    send(queue, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

/* ------------------------------------------------------------------------- */
/* 3. Object graph alloc/release (64 nodes)                                  */
/* ------------------------------------------------------------------------- */

#define GRAPH_NODE_COUNT 64
#define GRAPH_VERIFY_NODE_COUNT 3
#define GRAPH_LABEL_TEXT "bench-node-label"

static int g_graph_ready = 0;
static Class g_graph_node_class = nil;
static id g_graph_holder = nil;
static id g_graph_label = nil;

static void ensure_graph_fixtures(void) {
    if (g_graph_ready) return;
    Class node_class = class_create("BenchGraphNode", Object);
    (void)class_addProperty(node_class, "next", OOP_PROP_STRONG);
    (void)class_addProperty(node_class, "label", OOP_PROP_COPY);
    (void)class_addProperty(node_class, "prev", OOP_PROP_WEAK);
    class_finalize(node_class);

    Class holder_class = class_create("BenchGraphHolder", Object);
    (void)class_addProperty(holder_class, "node", OOP_PROP_WEAK);
    class_finalize(holder_class);

    g_graph_node_class = node_class;
    g_graph_holder = send(holder_class, sel("new"));
    g_graph_label = string_from_cstr(GRAPH_LABEL_TEXT);
    g_graph_ready = 1;
}

/* Builds a strong `next` chain with weak `prev` links and returns the +1 head. */
static id graph_build_chain(size_t node_count) {
    ensure_graph_fixtures();
    id head = send(g_graph_node_class, sel("new"));
    send(head, sel("setLabel:"), g_graph_label);
    id current = head;
    for (size_t i = 1; i < node_count; i++) {
        id node = send(g_graph_node_class, sel("new"));
        send(node, sel("setLabel:"), g_graph_label);
        send(node, sel("setPrev:"), current);
        send(current, sel("setNext:"), node);
        send(node, sel("release"));
        current = node;
    }
    return head;
}

static uint64_t graph_run_once(void) {
    id head = graph_build_chain((size_t)GRAPH_NODE_COUNT);
    send(g_graph_holder, sel("setNode:"), head);

    uint64_t count = 0;
    uint64_t label_sum = 0;
    id last = nil;
    id current = send(g_graph_holder, sel("node"));
    while (current != nil && count <= (uint64_t)GRAPH_NODE_COUNT) {
        id label = send(current, sel("label"));
        const char *text = label != nil ? string_cstr(label) : "";
        label_sum = label_sum * 131u + (uint64_t)(unsigned char)text[0];
        last = current;
        count++;
        current = send(current, sel("next"));
    }

    int prev_ok = (last != nil && send(last, sel("prev")) != nil);
    int tracked_before = (send(g_graph_holder, sel("node")) == head);
    send(head, sel("release"));
    int tracked_after = (send(g_graph_holder, sel("node")) == nil);

    return (count << 32) ^ (label_sum << 8) ^
           ((uint64_t)(prev_ok != 0) << 2) ^
           ((uint64_t)(tracked_before != 0) << 1) ^
           (uint64_t)(tracked_after != 0);
}

static void bench_object_graph(uint64_t iterations, uint64_t *sink) {
    ensure_graph_fixtures();
    for (uint64_t it = 0; it < iterations; it++) {
        *sink += graph_run_once();
    }
}

static int verify_object_graph(void) {
    ensure_graph_fixtures();
    send(g_graph_holder, sel("setNode:"), nil);
    int ok = 1;
    id head = graph_build_chain((size_t)GRAPH_VERIFY_NODE_COUNT);
    id n1 = send(head, sel("next"));
    id n2 = n1 != nil ? send(n1, sel("next")) : nil;
    if (head == nil || n1 == nil || n2 == nil) ok = 0;
    if (n2 != nil && send(n2, sel("next")) != nil) ok = 0;
    if (send(head, sel("prev")) != nil) ok = 0;
    if (n1 != nil && send(n1, sel("prev")) != head) ok = 0;
    if (n2 != nil && send(n2, sel("prev")) != n1) ok = 0;

    id nodes[GRAPH_VERIFY_NODE_COUNT] = {head, n1, n2};
    for (size_t i = 0; i < (size_t)GRAPH_VERIFY_NODE_COUNT; i++) {
        id label = nodes[i] != nil ? send(nodes[i], sel("label")) : nil;
        if (label == nil || label == g_graph_label) ok = 0;
        if (label == nil || strcmp(string_cstr(label), GRAPH_LABEL_TEXT) != 0) ok = 0;
    }

    send(g_graph_holder, sel("setNode:"), head);
    if (send(g_graph_holder, sel("node")) != head) ok = 0;
    send(head, sel("release"));
    if (send(g_graph_holder, sel("node")) != nil) ok = 0;
    return ok;
}

/* ------------------------------------------------------------------------- */
/* 4. String concat (64 x 16B)                                               */
/* ------------------------------------------------------------------------- */

#define CONCAT_FRAGMENT_TEXT "0123456789abcdef"
#define CONCAT_FRAGMENT_LEN 16
#define CONCAT_REPEAT 64
#define CONCAT_TOTAL_LEN (CONCAT_FRAGMENT_LEN * CONCAT_REPEAT)

static int g_concat_ready = 0;
static id g_concat_fragment = nil;

static void ensure_concat_fixtures(void) {
    if (g_concat_ready) return;
    g_concat_fragment = string_from_cstr(CONCAT_FRAGMENT_TEXT);
    g_concat_ready = 1;
}

static id concat_build(void) {
    ensure_concat_fixtures();
    id out = string_from_cstr("");
    for (int i = 0; i < CONCAT_REPEAT; i++) {
        send(out, sel("appendString:"), g_concat_fragment);
    }
    return out;
}

static void bench_string_concat(uint64_t iterations, uint64_t *sink) {
    ensure_concat_fixtures();
    for (uint64_t it = 0; it < iterations; it++) {
        id out = concat_build();
        const char *text = string_cstr(out);
        uint64_t checksum = 0;
        for (size_t i = 0; i < (size_t)CONCAT_TOTAL_LEN; i += (size_t)CONCAT_FRAGMENT_LEN) {
            checksum = checksum * 131u + (uint64_t)(unsigned char)text[i];
        }
        checksum = checksum * 131u + (uint64_t)(unsigned char)text[CONCAT_TOTAL_LEN - 1];
        *sink += checksum;
        send(out, sel("release"));
    }
}

static int verify_string_concat(void) {
    id pool = make_pool();
    int ok = 1;
    ensure_concat_fixtures();
    id out = concat_build();
    id length_obj = send(out, sel("length"));
    if (length_obj == nil ||
        unbox_ullong(length_obj) != (unsigned long long)CONCAT_TOTAL_LEN) {
        ok = 0;
    }
    const char *text = string_cstr(out);
    char expected[CONCAT_TOTAL_LEN];
    for (int i = 0; i < CONCAT_REPEAT; i++) {
        memcpy(expected + (size_t)i * (size_t)CONCAT_FRAGMENT_LEN,
               CONCAT_FRAGMENT_TEXT, (size_t)CONCAT_FRAGMENT_LEN);
    }
    if (memcmp(text, expected, (size_t)CONCAT_TOTAL_LEN) != 0) ok = 0;
    if (text[CONCAT_TOTAL_LEN] != '\0') ok = 0;
    send(out, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Registration                                                              */
/* ------------------------------------------------------------------------- */

void oop_bench_register_composite(void) {
    oop_bench_add(OOP_BENCH_GROUP_COMPOSITE,
                  "sort 128 Numbers (selection on Array)", 1,
                  bench_sort_numbers, verify_sort_numbers);
    oop_bench_add(OOP_BENCH_GROUP_COMPOSITE, "cache mixed (Dictionary, capacity 64)",
                  CACHE_BATCH_OPS, bench_cache_mixed, verify_cache_mixed);
    oop_bench_add(OOP_BENCH_GROUP_COMPOSITE, "object graph alloc/release (64 nodes)", 1,
                  bench_object_graph, verify_object_graph);
    oop_bench_add(OOP_BENCH_GROUP_COMPOSITE, "string concat (64 x 16B)", CONCAT_REPEAT,
                  bench_string_concat, verify_string_concat);
}
