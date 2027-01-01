#include "bench_harness.h"

#include <oop/oop.h>
#include <oop_sugar/oop_sugar.h>
#include <stdint.h>

/* Paired benchmarks comparing raw send idioms against sugar macros.
 * Pairs are registered raw then sugar so each two-line pair prints adjacent under the
 * "Sugar comparison" group. Pool scaffolding and drain cadence are identical within
 * each pair so only the target operation differs. Pair 4 deliberately contrasts a
 * pre-boxed Number index (zero per-op allocation) against the native size_t sugar index
 * (boxes + releases an index Number per op), measuring native-index convenience cost. */

#define SUGAR_BENCH_ARR_COUNT  64u
#define SUGAR_BENCH_POOL_EVERY 64u

static id g_bench_obj;
static id g_bench_arr;
static id g_bench_indices[SUGAR_BENCH_ARR_COUNT];
static id g_bench_probe;
static int g_bench_fixture_ready = 0;

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}

static void ensure_fixture(void) {
    if (g_bench_fixture_ready) return;

    id pool = make_pool();
    g_bench_obj = box_int(12345); /* +1 process-lifetime fixture */
    g_bench_arr = send(Array, sel("new"));
    g_bench_probe = box_ullong(8); /* +1, value-equal to element at index 7 (i + 1) */
    for (uint64_t i = 0; i < SUGAR_BENCH_ARR_COUNT; i++) {
        id elem = box_ullong(i + 1);
        id index_number = box_ullong(i);
        send(g_bench_arr, sel("addObject:"), elem);
        g_bench_indices[i] = index_number; /* +1 pre-boxed index fixture */
        send(elem, sel("release"));
    }
    send(pool, sel("drain"));
    g_bench_fixture_ready = 1;
}

/* ------------------------------------------------------------------------- */
/* Pair 1: retain/release (pure pass-through macros)                         */
/* ------------------------------------------------------------------------- */

static void bench_retain_release_raw(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id r = send(g_bench_obj, sel("retain"));
        acc += (r == g_bench_obj) ? 1u : 0u;
        send(g_bench_obj, sel("release"));
    }
    *sink += acc;
}

static void bench_retain_release_sugar(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id r = retain(g_bench_obj);
        acc += (r == g_bench_obj) ? 1u : 0u;
        release(g_bench_obj);
    }
    *sink += acc;
}

static int verify_retain_release_impl(int use_sugar) {
    id pool = make_pool();
    id obj = box_int(999); /* +1 */
    int ok = unbox_ullong(send(obj, sel("retainCount"))) == 1;
    for (int i = 0; i < 100; i++) {
        if (use_sugar) {
            retain(obj);
            release(obj);
        } else {
            (void)send(obj, sel("retain"));
            (void)send(obj, sel("release"));
        }
    }
    ok = ok && unbox_ullong(send(obj, sel("retainCount"))) == 1;
    release(obj);
    send(pool, sel("drain"));
    return ok;
}

static int verify_retain_release_raw(void) {
    return verify_retain_release_impl(0);
}

static int verify_retain_release_sugar(void) {
    return verify_retain_release_impl(1);
}

/* ------------------------------------------------------------------------- */
/* Pair 2: Array count (scalar unbox inside pool)                            */
/* ------------------------------------------------------------------------- */

static void bench_array_count_raw(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        acc += unbox_ullong(send(g_bench_arr, sel("count")));
        if ((i & (SUGAR_BENCH_POOL_EVERY - 1u)) == (SUGAR_BENCH_POOL_EVERY - 1u)) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_array_count_sugar(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        acc += (uint64_t)ARRAY_COUNT(g_bench_arr);
        if ((i & (SUGAR_BENCH_POOL_EVERY - 1u)) == (SUGAR_BENCH_POOL_EVERY - 1u)) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static int verify_count_impl(int use_sugar) {
    id pool = make_pool();
    id arr = send(Array, sel("new")); /* +1 */
    id e0 = box_ullong(10);
    id e1 = box_ullong(20);
    id e2 = box_ullong(30);
    send(arr, sel("addObject:"), e0);
    send(arr, sel("addObject:"), e1);
    send(arr, sel("addObject:"), e2);
    release(e0);
    release(e1);
    release(e2);
    uint64_t got = use_sugar ? (uint64_t)ARRAY_COUNT(arr) : unbox_ullong(send(arr, sel("count")));
    int ok = got == 3;
    release(arr);
    send(pool, sel("drain"));
    return ok;
}

static int verify_count_raw(void) {
    return verify_count_impl(0);
}

static int verify_count_sugar(void) {
    return verify_count_impl(1);
}

/* ------------------------------------------------------------------------- */
/* Pair 3: Array containsObject: (predicate unbox inside pool)               */
/* ------------------------------------------------------------------------- */

static void bench_array_contains_raw(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        acc += unbox_bool(send(g_bench_arr, sel("containsObject:"), g_bench_probe)) ? 1u : 0u;
        if ((i & (SUGAR_BENCH_POOL_EVERY - 1u)) == (SUGAR_BENCH_POOL_EVERY - 1u)) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_array_contains_sugar(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        acc += ARRAY_CONTAINS_OBJECT(g_bench_arr, g_bench_probe) ? 1u : 0u;
        if ((i & (SUGAR_BENCH_POOL_EVERY - 1u)) == (SUGAR_BENCH_POOL_EVERY - 1u)) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static int verify_contains_impl(int use_sugar) {
    id pool = make_pool();
    id arr = send(Array, sel("new"));
    id present = box_ullong(42);
    id absent = box_ullong(999);
    send(arr, sel("addObject:"), present);
    int hit = use_sugar ? (int)ARRAY_CONTAINS_OBJECT(arr, present)
                        : (int)unbox_bool(send(arr, sel("containsObject:"), present));
    int miss = use_sugar ? (int)ARRAY_CONTAINS_OBJECT(arr, absent)
                         : (int)unbox_bool(send(arr, sel("containsObject:"), absent));
    release(present);
    release(absent);
    release(arr);
    send(pool, sel("drain"));
    return hit == 1 && miss == 0;
}

static int verify_contains_raw(void) {
    return verify_contains_impl(0);
}

static int verify_contains_sugar(void) {
    return verify_contains_impl(1);
}

/* ------------------------------------------------------------------------- */
/* Pair 4: Array objectAtIndex: (pre-boxed index vs native size_t index)     */
/* ------------------------------------------------------------------------- */

static void bench_array_index_preboxed(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    uint64_t acc = 0;
    uint64_t idx = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id elem = send(g_bench_arr, sel("objectAtIndex:"), g_bench_indices[idx]);
        acc += unbox_ullong(elem);
        idx++;
        if (idx == SUGAR_BENCH_ARR_COUNT) idx = 0;
    }
    *sink += acc;
}

static void bench_array_index_sugar(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    uint64_t acc = 0;
    uint64_t idx = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id elem = ARRAY_OBJECT_AT_INDEX(g_bench_arr, (size_t)idx);
        acc += unbox_ullong(elem);
        idx++;
        if (idx == SUGAR_BENCH_ARR_COUNT) idx = 0;
    }
    *sink += acc;
}

static int verify_index_impl(int use_sugar) {
    id pool = make_pool();
    id arr = send(Array, sel("new"));
    for (uint64_t i = 0; i < 4; i++) {
        id elem = box_ullong(i + 1);
        send(arr, sel("addObject:"), elem);
        send(elem, sel("release"));
    }
    int ok = 1;
    for (uint64_t i = 0; i < 4; i++) {
        id got = nil;
        if (use_sugar) {
            got = ARRAY_OBJECT_AT_INDEX(arr, (size_t)i);
        } else {
            id idx_obj = box_ullong(i);
            got = send(arr, sel("objectAtIndex:"), idx_obj);
            send(idx_obj, sel("release"));
        }
        ok = ok && unbox_ullong(got) == i + 1;
    }
    release(arr);
    send(pool, sel("drain"));
    return ok;
}

static int verify_index_raw(void) {
    return verify_index_impl(0);
}

static int verify_index_sugar(void) {
    return verify_index_impl(1);
}

/* ------------------------------------------------------------------------- */
/* Registration                                                              */
/* ------------------------------------------------------------------------- */

void oop_bench_register_sugar(void) {
    oop_bench_add(OOP_BENCH_GROUP_SUGAR, "retain+release (raw send)", 1, bench_retain_release_raw,
                  verify_retain_release_raw);
    oop_bench_add(OOP_BENCH_GROUP_SUGAR, "retain+release (sugar macros)", 1,
                  bench_retain_release_sugar, verify_retain_release_sugar);
    oop_bench_add(OOP_BENCH_GROUP_SUGAR, "array count (raw unbox)", 1, bench_array_count_raw,
                  verify_count_raw);
    oop_bench_add(OOP_BENCH_GROUP_SUGAR, "array count (sugar ARRAY_COUNT)", 1,
                  bench_array_count_sugar, verify_count_sugar);
    oop_bench_add(OOP_BENCH_GROUP_SUGAR, "array contains (raw unbox)", 1, bench_array_contains_raw,
                  verify_contains_raw);
    oop_bench_add(OOP_BENCH_GROUP_SUGAR, "array contains (sugar macro)", 1,
                  bench_array_contains_sugar, verify_contains_sugar);
    oop_bench_add(OOP_BENCH_GROUP_SUGAR, "objectAtIndex preboxed (raw send)", 1,
                  bench_array_index_preboxed, verify_index_raw);
    oop_bench_add(OOP_BENCH_GROUP_SUGAR, "objectAtIndex native size_t (sugar)", 1,
                  bench_array_index_sugar, verify_index_sugar);
}
