#include "bench_harness.h"

#include <oop/oop.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define UTIL_BIG_COUNT 1024u
#define UTIL_COPY_COUNT 256u
#define UTIL_DICT_COUNT 512u
#define UTIL_APPEND_REPEAT 32u

typedef struct {
    /* String fixtures. */
    id text;
    id text_equal;
    id chunk;
    id byte_index;

    /* Array fixtures. */
    id big_elements[UTIL_BIG_COUNT];
    id big_indices[UTIL_BIG_COUNT];
    id idx_zero;
    id missing_number;
    id arr_lookup;
    id arr_contents;
    id arr_remove;
    id arr_copy;

    /* Dictionary fixtures. */
    id dict_keys[UTIL_DICT_COUNT];
    id dict_values[UTIL_DICT_COUNT];
    id dict_alt_values[UTIL_DICT_COUNT];
    id dict_missing_key;
    id dict_overwrite;
    id dict_hit;
    id dict_miss;
    id dict_remove;
} UtilityFixture;

static UtilityFixture g_fx;
static int g_fx_ready = 0;

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}

static void ensure_fixture(void) {
    if (g_fx_ready) return;

    id pool = make_pool();

    g_fx.text = string_from_cstr(
        "The quick brown fox jumps over the lazy dog 0123456789");
    g_fx.text_equal = string_from_cstr(
        "The quick brown fox jumps over the lazy dog 0123456789");
    g_fx.chunk = string_from_cstr("chunk-");
    g_fx.byte_index = box_ullong(17);

    for (uint64_t i = 0; i < UTIL_BIG_COUNT; i++) {
        g_fx.big_elements[i] = box_ullong(i + 1);
        g_fx.big_indices[i] = box_ullong(i);
    }
    g_fx.idx_zero = box_ullong(0);
    g_fx.missing_number = box_llong(-987654321LL);

    g_fx.arr_lookup = send(Array, sel("new"));
    g_fx.arr_contents = send(Array, sel("new"));
    g_fx.arr_remove = send(Array, sel("new"));
    g_fx.arr_copy = send(Array, sel("new"));
    for (uint64_t i = 0; i < UTIL_BIG_COUNT; i++) {
        send(g_fx.arr_lookup, sel("addObject:"), g_fx.big_elements[i]);
        send(g_fx.arr_contents, sel("addObject:"), g_fx.big_elements[i]);
        send(g_fx.arr_remove, sel("addObject:"), g_fx.big_elements[i]);
        if (i < UTIL_COPY_COUNT) {
            send(g_fx.arr_copy, sel("addObject:"), g_fx.big_elements[i]);
        }
    }

    for (uint64_t i = 0; i < UTIL_DICT_COUNT; i++) {
        char buf[32];
        int written = snprintf(buf, sizeof buf, "key-%u", (unsigned)i);
        if (written < 0 || (size_t)written >= sizeof buf) {
            g_fx.dict_keys[i] = nil;
        } else {
            g_fx.dict_keys[i] = string_from_cstr(buf);
        }
        g_fx.dict_values[i] = box_ullong(i + 1);
        g_fx.dict_alt_values[i] = box_llong((long long)i + 1000000LL);
    }
    g_fx.dict_missing_key = string_from_cstr("missing-key-xyz");

    g_fx.dict_overwrite = send(Dictionary, sel("new"));
    g_fx.dict_hit = send(Dictionary, sel("new"));
    g_fx.dict_miss = send(Dictionary, sel("new"));
    g_fx.dict_remove = send(Dictionary, sel("new"));
    for (uint64_t i = 0; i < UTIL_DICT_COUNT; i++) {
        send(g_fx.dict_overwrite, sel("setObject:forKey:"),
             g_fx.dict_values[i], g_fx.dict_keys[i]);
        send(g_fx.dict_hit, sel("setObject:forKey:"),
             g_fx.dict_values[i], g_fx.dict_keys[i]);
        send(g_fx.dict_miss, sel("setObject:forKey:"),
             g_fx.dict_values[i], g_fx.dict_keys[i]);
        send(g_fx.dict_remove, sel("setObject:forKey:"),
             g_fx.dict_values[i], g_fx.dict_keys[i]);
    }

    send(pool, sel("drain"));
    g_fx_ready = 1;
}

/* ------------------------------------------------------------------------- */
/* String benchmarks                                                         */
/* ------------------------------------------------------------------------- */

static void bench_string_length(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id result = send(g_fx.text, sel("length"));
        acc += unbox_ullong(result);
        if ((i & 255u) == 255u) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_string_byte_at(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id result = send(g_fx.text, sel("byteAt:"), g_fx.byte_index);
        acc += (uint64_t)(uint32_t)unbox_int(result);
        if ((i & 255u) == 255u) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_string_append(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id str = string_from_cstr("");
        for (unsigned j = 0; j < UTIL_APPEND_REPEAT; j++) {
            send(str, sel("appendString:"), g_fx.chunk);
        }
        acc += (uint64_t)(unsigned char)string_cstr(str)[0];
        send(str, sel("release"));
    }
    *sink += acc;
}

static void bench_string_is_equal(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id result = send(g_fx.text, sel("isEqual:"), g_fx.text_equal);
        acc += unbox_bool(result) ? 1u : 0u;
        if ((i & 255u) == 255u) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_string_hash(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id result = send(g_fx.text, sel("hash"));
        acc += unbox_ullong(result);
        if ((i & 255u) == 255u) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_string_copy_release(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id copy = send(g_fx.text, sel("copy"));
        acc += (uint64_t)(unsigned char)string_cstr(copy)[0];
        send(copy, sel("release"));
    }
    *sink += acc;
}

/* ------------------------------------------------------------------------- */
/* Array benchmarks                                                          */
/* ------------------------------------------------------------------------- */

static void bench_array_add(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id arr = send(Array, sel("new"));
        for (uint64_t j = 0; j < UTIL_BIG_COUNT; j++) {
            send(arr, sel("addObject:"), g_fx.big_elements[j]);
        }
        id last = send(arr, sel("objectAtIndex:"),
                      g_fx.big_indices[UTIL_BIG_COUNT - 1u]);
        acc += unbox_ullong(last);
        send(arr, sel("release"));
    }
    *sink += acc;
}

static void bench_array_object_at_index(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    uint64_t acc = 0;
    uint64_t idx = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id elem = send(g_fx.arr_lookup, sel("objectAtIndex:"),
                       g_fx.big_indices[idx]);
        acc += unbox_ullong(elem);
        idx++;
        if (idx == UTIL_BIG_COUNT) idx = 0;
    }
    *sink += acc;
}

static void bench_array_remove_steady(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id elem = send(g_fx.arr_remove, sel("objectAtIndex:"), g_fx.idx_zero);
        send(g_fx.arr_remove, sel("removeObjectAtIndex:"), g_fx.idx_zero);
        send(g_fx.arr_remove, sel("addObject:"), elem);
        acc += unbox_ullong(elem);
    }
    *sink += acc;
}

static void bench_array_contains(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id result = send(g_fx.arr_contents, sel("containsObject:"),
                         g_fx.missing_number);
        acc += unbox_bool(result) ? 1u : 2u;
        if ((i & 7u) == 7u) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_array_copy_release(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id copy = send(g_fx.arr_copy, sel("copy"));
        acc += (uint64_t)(uintptr_t)copy;
        send(copy, sel("release"));
    }
    *sink += acc;
}

/* ------------------------------------------------------------------------- */
/* Dictionary benchmarks                                                     */
/* ------------------------------------------------------------------------- */

static void bench_dict_insert(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id dict = send(Dictionary, sel("new"));
        for (uint64_t j = 0; j < UTIL_DICT_COUNT; j++) {
            send(dict, sel("setObject:forKey:"),
                 g_fx.dict_values[j], g_fx.dict_keys[j]);
        }
        id count = send(dict, sel("count"));
        acc += unbox_ullong(count);
        send(dict, sel("release"));
        if ((i & 7u) == 7u) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_dict_overwrite(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    uint64_t idx = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id value = g_fx.dict_alt_values[idx];
        send(g_fx.dict_overwrite, sel("setObject:forKey:"),
             value, g_fx.dict_keys[idx]);
        acc += unbox_ullong(value);
        idx++;
        if (idx == UTIL_DICT_COUNT) idx = 0;
        if ((i & 63u) == 63u) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_dict_hit(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    uint64_t idx = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id value = send(g_fx.dict_hit, sel("objectForKey:"),
                        g_fx.dict_keys[idx]);
        if (value != nil) {
            acc += unbox_ullong(value);
        } else {
            acc += 1u;
        }
        idx++;
        if (idx == UTIL_DICT_COUNT) idx = 0;
        if ((i & 127u) == 127u) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_dict_miss(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id result = send(g_fx.dict_miss, sel("objectForKey:"),
                         g_fx.dict_missing_key);
        acc += result == nil ? 1u : 0u;
        if ((i & 255u) == 255u) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

static void bench_dict_remove_steady(uint64_t iterations, uint64_t *sink) {
    ensure_fixture();
    id pool = make_pool();
    uint64_t acc = 0;
    uint64_t idx = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id key = g_fx.dict_keys[idx];
        id value = g_fx.dict_values[idx];
        send(g_fx.dict_remove, sel("removeObjectForKey:"), key);
        send(g_fx.dict_remove, sel("setObject:forKey:"), value, key);
        acc += unbox_ullong(value);
        idx++;
        if (idx == UTIL_DICT_COUNT) idx = 0;
        if ((i & 63u) == 63u) {
            send(pool, sel("drain"));
            pool = make_pool();
        }
    }
    send(pool, sel("drain"));
    *sink += acc;
}

/* ------------------------------------------------------------------------- */
/* Verification                                                              */
/* ------------------------------------------------------------------------- */

static int verify_string_length(void) {
    id pool = make_pool();
    id s = string_from_cstr("hello");
    id empty = string_from_cstr("");
    size_t len = (size_t)unbox_ullong(send(s, sel("length")));
    size_t elen = (size_t)unbox_ullong(send(empty, sel("length")));
    int ok = len == 5 && elen == 0 && strlen(string_cstr(s)) == 5;
    send(s, sel("release"));
    send(empty, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_string_byte_at(void) {
    id pool = make_pool();
    id s = string_from_cstr("ABC");
    id i0 = box_ullong(0);
    id i1 = box_ullong(1);
    id r0 = send(s, sel("byteAt:"), i0);
    id r1 = send(s, sel("byteAt:"), i1);
    int ok = unbox_int(r0) == 'A' && unbox_int(r1) == 'B';
    send(s, sel("release"));
    send(i0, sel("release"));
    send(i1, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_string_append(void) {
    id pool = make_pool();
    id chunk = string_from_cstr("ab");
    id built = string_from_cstr("");
    for (unsigned j = 0; j < UTIL_APPEND_REPEAT; j++) {
        send(built, sel("appendString:"), chunk);
    }
    const size_t expected = (size_t)UTIL_APPEND_REPEAT * 2u;
    int ok = unbox_ullong(send(built, sel("length"))) ==
             (unsigned long long)expected;
    const char *text = string_cstr(built);
    ok = ok && strlen(text) == expected;
    for (size_t k = 0; ok && k < expected; k++) {
        char want = (k % 2 == 0) ? 'a' : 'b';
        if (text[k] != want) ok = 0;
    }
    send(built, sel("release"));
    send(chunk, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_string_is_equal(void) {
    id pool = make_pool();
    id a = string_from_cstr("same");
    id b = string_from_cstr("same");
    id c = string_from_cstr("different");
    id e1 = string_from_cstr("");
    id e2 = string_from_cstr("");
    id num = box_ullong(1);
    int ok = unbox_bool(send(a, sel("isEqual:"), b)) != 0;
    ok = ok && !unbox_bool(send(a, sel("isEqual:"), c));
    ok = ok && unbox_bool(send(a, sel("isEqual:"), a));
    ok = ok && unbox_bool(send(e1, sel("isEqual:"), e2));
    ok = ok && !unbox_bool(send(e1, sel("isEqual:"), a));
    ok = ok && !unbox_bool(send(a, sel("isEqual:"), num));
    send(a, sel("release"));
    send(b, sel("release"));
    send(c, sel("release"));
    send(e1, sel("release"));
    send(e2, sel("release"));
    send(num, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_string_hash(void) {
    id pool = make_pool();
    id a = string_from_cstr("hash-me");
    id b = string_from_cstr("hash-me");
    id c = string_from_cstr("hash-me!");
    id d = string_from_cstr("");
    uint64_t ha = unbox_ullong(send(a, sel("hash")));
    uint64_t hb = unbox_ullong(send(b, sel("hash")));
    uint64_t hc = unbox_ullong(send(c, sel("hash")));
    uint64_t hd = unbox_ullong(send(d, sel("hash")));
    int ok = ha == hb && ha != hc && hd != ha;
    send(a, sel("release"));
    send(b, sel("release"));
    send(c, sel("release"));
    send(d, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_string_copy(void) {
    id pool = make_pool();
    id orig = string_from_cstr("original");
    id bang = string_from_cstr("!");
    id copy = send(orig, sel("copy"));
    int ok = copy != nil && copy != orig &&
             strcmp(string_cstr(copy), "original") == 0;
    send(orig, sel("appendString:"), bang);
    ok = ok && strcmp(string_cstr(orig), "original!") == 0 &&
         strcmp(string_cstr(copy), "original") == 0;
    send(copy, sel("release"));
    send(orig, sel("release"));
    send(bang, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_array_add(void) {
    id pool = make_pool();
    id arr = send(Array, sel("new"));
    int ok = arr != nil;
    for (uint64_t i = 0; ok && i < UTIL_BIG_COUNT; i++) {
        id n = box_ullong(i + 1);
        send(arr, sel("addObject:"), n);
        send(n, sel("release"));
    }
    ok = ok && unbox_ullong(send(arr, sel("count"))) ==
               (unsigned long long)UTIL_BIG_COUNT;
    if (ok) {
        id idx0 = box_ullong(0);
        id idxmid = box_ullong(UTIL_BIG_COUNT / 2u);
        id idxlast = box_ullong(UTIL_BIG_COUNT - 1u);
        id v0 = send(arr, sel("objectAtIndex:"), idx0);
        id vm = send(arr, sel("objectAtIndex:"), idxmid);
        id vl = send(arr, sel("objectAtIndex:"), idxlast);
        ok = v0 != nil && unbox_ullong(v0) == 1 &&
             vm != nil &&
             unbox_ullong(vm) == (unsigned long long)(UTIL_BIG_COUNT / 2u + 1u) &&
             vl != nil &&
             unbox_ullong(vl) == (unsigned long long)UTIL_BIG_COUNT;
        send(idx0, sel("release"));
        send(idxmid, sel("release"));
        send(idxlast, sel("release"));
    }
    send(arr, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_array_object_at_index(void) {
    id arr = send(Array, sel("new"));
    id e0 = string_from_cstr("zero");
    id e1 = string_from_cstr("one");
    id e2 = string_from_cstr("two");
    send(arr, sel("addObject:"), e0);
    send(arr, sel("addObject:"), e1);
    send(arr, sel("addObject:"), e2);
    id i0 = box_ullong(0);
    id i1 = box_ullong(1);
    id i2 = box_ullong(2);
    id got0 = send(arr, sel("objectAtIndex:"), i0);
    id got1 = send(arr, sel("objectAtIndex:"), i1);
    id got2 = send(arr, sel("objectAtIndex:"), i2);
    int ok = got0 == e0 && got1 == e1 && got2 == e2;
    send(i0, sel("release"));
    send(i1, sel("release"));
    send(i2, sel("release"));
    send(e0, sel("release"));
    send(e1, sel("release"));
    send(e2, sel("release"));
    send(arr, sel("release"));
    return ok;
}

static int verify_array_remove(void) {
    id pool = make_pool();
    id arr = send(Array, sel("new"));
    id e0 = string_from_cstr("e0");
    id e1 = string_from_cstr("e1");
    id e2 = string_from_cstr("e2");
    send(arr, sel("addObject:"), e0);
    send(arr, sel("addObject:"), e1);
    send(arr, sel("addObject:"), e2);
    id i0 = box_ullong(0);
    id i1 = box_ullong(1);
    id i2 = box_ullong(2);
    int ok = unbox_ullong(send(e0, sel("retainCount"))) == 2;
    send(arr, sel("removeObjectAtIndex:"), i0);
    ok = ok && unbox_ullong(send(arr, sel("count"))) == 2;
    ok = ok && send(arr, sel("objectAtIndex:"), i0) == e1;
    ok = ok && send(arr, sel("objectAtIndex:"), i1) == e2;
    ok = ok && unbox_ullong(send(e0, sel("retainCount"))) == 1;
    send(arr, sel("addObject:"), e0);
    ok = ok && unbox_ullong(send(arr, sel("count"))) == 3;
    ok = ok && send(arr, sel("objectAtIndex:"), i0) == e1;
    ok = ok && send(arr, sel("objectAtIndex:"), i1) == e2;
    ok = ok && send(arr, sel("objectAtIndex:"), i2) == e0;
    ok = ok && unbox_ullong(send(e0, sel("retainCount"))) == 2;
    send(i0, sel("release"));
    send(i1, sel("release"));
    send(i2, sel("release"));
    send(e0, sel("release"));
    send(e1, sel("release"));
    send(e2, sel("release"));
    send(arr, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_array_contains(void) {
    id pool = make_pool();
    id arr = send(Array, sel("new"));
    id a = box_ullong(10);
    id b = box_ullong(20);
    id c = box_ullong(30);
    send(arr, sel("addObject:"), a);
    send(arr, sel("addObject:"), b);
    send(arr, sel("addObject:"), c);
    id hit = box_ullong(20);
    id miss = box_ullong(99);
    int ok = unbox_bool(send(arr, sel("containsObject:"), hit)) != 0;
    ok = ok && !unbox_bool(send(arr, sel("containsObject:"), miss));
    id empty = send(Array, sel("new"));
    ok = ok && !unbox_bool(send(empty, sel("containsObject:"), hit));
    send(empty, sel("release"));
    send(a, sel("release"));
    send(b, sel("release"));
    send(c, sel("release"));
    send(hit, sel("release"));
    send(miss, sel("release"));
    send(arr, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_array_copy(void) {
    id pool = make_pool();
    id arr = send(Array, sel("new"));
    for (uint64_t i = 1; i <= 3; i++) {
        id n = box_ullong(i);
        send(arr, sel("addObject:"), n);
        send(n, sel("release"));
    }
    id copy = send(arr, sel("copy"));
    int ok = copy != nil && copy != arr;
    ok = ok && unbox_ullong(send(copy, sel("count"))) == 3 &&
         unbox_ullong(send(arr, sel("count"))) == 3;
    id i0 = box_ullong(0);
    id i1 = box_ullong(1);
    id i2 = box_ullong(2);
    ok = ok && send(copy, sel("objectAtIndex:"), i0) ==
                   send(arr, sel("objectAtIndex:"), i0);
    ok = ok && send(copy, sel("objectAtIndex:"), i1) ==
                   send(arr, sel("objectAtIndex:"), i1);
    ok = ok && send(copy, sel("objectAtIndex:"), i2) ==
                   send(arr, sel("objectAtIndex:"), i2);
    id four = box_ullong(4);
    send(copy, sel("addObject:"), four);
    send(four, sel("release"));
    send(copy, sel("removeObjectAtIndex:"), i0);
    ok = ok && unbox_ullong(send(copy, sel("count"))) == 3 &&
         unbox_ullong(send(arr, sel("count"))) == 3;
    ok = ok && unbox_ullong(send(copy, sel("objectAtIndex:"), i0)) == 2 &&
         unbox_ullong(send(copy, sel("objectAtIndex:"), i1)) == 3 &&
         unbox_ullong(send(copy, sel("objectAtIndex:"), i2)) == 4;
    ok = ok && unbox_ullong(send(arr, sel("objectAtIndex:"), i0)) == 1 &&
         unbox_ullong(send(arr, sel("objectAtIndex:"), i1)) == 2 &&
         unbox_ullong(send(arr, sel("objectAtIndex:"), i2)) == 3;
    send(i0, sel("release"));
    send(i1, sel("release"));
    send(i2, sel("release"));
    send(copy, sel("release"));
    send(arr, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_dict_insert(void) {
    id pool = make_pool();
    id dict = send(Dictionary, sel("new"));
    id k1 = string_from_cstr("alpha");
    id k2 = string_from_cstr("beta");
    id k3 = string_from_cstr("gamma");
    id v1 = box_ullong(1);
    id v2 = box_ullong(2);
    id v3 = box_ullong(3);
    send(dict, sel("setObject:forKey:"), v1, k1);
    send(dict, sel("setObject:forKey:"), v2, k2);
    send(dict, sel("setObject:forKey:"), v3, k3);
    int ok = unbox_ullong(send(dict, sel("count"))) == 3;
    id lk1 = string_from_cstr("alpha");
    id lk2 = string_from_cstr("beta");
    id lk3 = string_from_cstr("gamma");
    ok = ok && send(dict, sel("objectForKey:"), lk1) == v1 &&
         unbox_ullong(send(dict, sel("objectForKey:"), lk1)) == 1;
    ok = ok && send(dict, sel("objectForKey:"), lk2) == v2 &&
         unbox_ullong(send(dict, sel("objectForKey:"), lk2)) == 2;
    ok = ok && send(dict, sel("objectForKey:"), lk3) == v3 &&
         unbox_ullong(send(dict, sel("objectForKey:"), lk3)) == 3;
    id suffix = string_from_cstr("-mutated");
    send(k1, sel("appendString:"), suffix);
    ok = ok && strcmp(string_cstr(k1), "alpha-mutated") == 0;
    ok = ok && send(dict, sel("objectForKey:"), lk1) == v1;
    ok = ok && send(dict, sel("objectForKey:"), k1) == nil;
    send(suffix, sel("release"));
    send(lk1, sel("release"));
    send(lk2, sel("release"));
    send(lk3, sel("release"));
    send(k1, sel("release"));
    send(k2, sel("release"));
    send(k3, sel("release"));
    send(v1, sel("release"));
    send(v2, sel("release"));
    send(v3, sel("release"));
    send(dict, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_dict_overwrite(void) {
    id pool = make_pool();
    id dict = send(Dictionary, sel("new"));
    id k1 = string_from_cstr("k1");
    id k2 = string_from_cstr("k2");
    id v1a = box_ullong(10);
    id v1b = box_ullong(99);
    id v2 = box_ullong(20);
    send(dict, sel("setObject:forKey:"), v1a, k1);
    send(dict, sel("setObject:forKey:"), v2, k2);
    int ok = unbox_ullong(send(dict, sel("count"))) == 2;
    ok = ok && send(dict, sel("objectForKey:"), k1) == v1a;
    send(dict, sel("setObject:forKey:"), v1b, k1);
    ok = ok && unbox_ullong(send(dict, sel("count"))) == 2;
    id got = send(dict, sel("objectForKey:"), k1);
    ok = ok && got == v1b && unbox_ullong(got) == 99;
    ok = ok && send(dict, sel("objectForKey:"), k2) == v2;
    ok = ok && unbox_ullong(send(v1a, sel("retainCount"))) == 1;
    send(k1, sel("release"));
    send(k2, sel("release"));
    send(v1a, sel("release"));
    send(v1b, sel("release"));
    send(v2, sel("release"));
    send(dict, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_dict_hit(void) {
    id pool = make_pool();
    id dict = send(Dictionary, sel("new"));
    id k1 = string_from_cstr("one");
    id k2 = string_from_cstr("two");
    id v1 = box_ullong(11);
    id v2 = box_ullong(22);
    send(dict, sel("setObject:forKey:"), v1, k1);
    send(dict, sel("setObject:forKey:"), v2, k2);
    id lk1 = string_from_cstr("one");
    id lk2 = string_from_cstr("two");
    id got1 = send(dict, sel("objectForKey:"), lk1);
    id got2 = send(dict, sel("objectForKey:"), lk2);
    int ok = got1 == v1 && got2 == v2 &&
             unbox_ullong(got1) == 11 && unbox_ullong(got2) == 22;
    ok = ok && send(dict, sel("objectForKey:"), k1) == v1;
    ok = ok && unbox_ullong(send(dict, sel("count"))) == 2;
    send(lk1, sel("release"));
    send(lk2, sel("release"));
    send(k1, sel("release"));
    send(k2, sel("release"));
    send(v1, sel("release"));
    send(v2, sel("release"));
    send(dict, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_dict_miss(void) {
    id pool = make_pool();
    id dict = send(Dictionary, sel("new"));
    id k1 = string_from_cstr("present");
    id v1 = box_ullong(7);
    send(dict, sel("setObject:forKey:"), v1, k1);
    id missing = string_from_cstr("absent");
    id missing2 = string_from_cstr("absent2");
    int ok = send(dict, sel("objectForKey:"), missing) == nil;
    ok = ok && send(dict, sel("objectForKey:"), missing2) == nil;
    ok = ok && send(dict, sel("objectForKey:"), k1) == v1;
    ok = ok && unbox_ullong(send(dict, sel("count"))) == 1;
    id empty = send(Dictionary, sel("new"));
    ok = ok && send(empty, sel("objectForKey:"), missing) == nil;
    ok = ok && unbox_ullong(send(empty, sel("count"))) == 0;
    send(empty, sel("release"));
    send(missing, sel("release"));
    send(missing2, sel("release"));
    send(k1, sel("release"));
    send(v1, sel("release"));
    send(dict, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

static int verify_dict_remove(void) {
    id pool = make_pool();
    id dict = send(Dictionary, sel("new"));
    id k1 = string_from_cstr("a");
    id k2 = string_from_cstr("b");
    id k3 = string_from_cstr("c");
    id v1 = box_ullong(1);
    id v2 = box_ullong(2);
    id v3 = box_ullong(3);
    send(dict, sel("setObject:forKey:"), v1, k1);
    send(dict, sel("setObject:forKey:"), v2, k2);
    send(dict, sel("setObject:forKey:"), v3, k3);
    int ok = unbox_ullong(send(dict, sel("count"))) == 3;
    send(dict, sel("removeObjectForKey:"), k2);
    ok = ok && unbox_ullong(send(dict, sel("count"))) == 2;
    ok = ok && send(dict, sel("objectForKey:"), k2) == nil;
    id k2_copy = string_from_cstr("b");
    ok = ok && send(dict, sel("objectForKey:"), k2_copy) == nil;
    ok = ok && send(dict, sel("objectForKey:"), k1) == v1;
    ok = ok && send(dict, sel("objectForKey:"), k3) == v3;
    ok = ok && unbox_ullong(send(v2, sel("retainCount"))) == 1;
    send(dict, sel("setObject:forKey:"), v2, k2);
    ok = ok && unbox_ullong(send(dict, sel("count"))) == 3;
    ok = ok && send(dict, sel("objectForKey:"), k2) == v2;
    ok = ok && unbox_ullong(send(v2, sel("retainCount"))) == 2;
    id absent = string_from_cstr("zzz");
    id removed = send(dict, sel("removeObjectForKey:"), absent);
    ok = ok && removed == nil &&
         unbox_ullong(send(dict, sel("count"))) == 3;
    send(absent, sel("release"));
    send(k2_copy, sel("release"));
    send(k1, sel("release"));
    send(k2, sel("release"));
    send(k3, sel("release"));
    send(v1, sel("release"));
    send(v2, sel("release"));
    send(v3, sel("release"));
    send(dict, sel("release"));
    send(pool, sel("drain"));
    return ok;
}

void oop_bench_register_utility(void) {
    oop_bench_add(OOP_BENCH_GROUP_UTILITY, "String: length", 1,
                  bench_string_length, verify_string_length);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY, "String: byteAt:", 1,
                  bench_string_byte_at, verify_string_byte_at);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY, "String: appendString:",
                  UTIL_APPEND_REPEAT, bench_string_append,
                  verify_string_append);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY, "String: isEqual:", 1,
                  bench_string_is_equal, verify_string_is_equal);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY, "String: hash", 1,
                  bench_string_hash, verify_string_hash);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY, "String: copy + release", 1,
                  bench_string_copy_release, verify_string_copy);

    oop_bench_add(OOP_BENCH_GROUP_UTILITY, "Array: addObject:",
                  UTIL_BIG_COUNT, bench_array_add, verify_array_add);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY, "Array: objectAtIndex:", 1,
                  bench_array_object_at_index,
                  verify_array_object_at_index);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY,
                  "Array: removeObjectAtIndex: 0 (steady state)", 1,
                  bench_array_remove_steady, verify_array_remove);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY, "Array: containsObject:", 1,
                  bench_array_contains, verify_array_contains);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY, "Array: copy + release", 1,
                  bench_array_copy_release, verify_array_copy);

    oop_bench_add(OOP_BENCH_GROUP_UTILITY,
                  "Dictionary: setObject:forKey: insert",
                  UTIL_DICT_COUNT, bench_dict_insert, verify_dict_insert);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY,
                  "Dictionary: setObject:forKey: overwrite", 1,
                  bench_dict_overwrite, verify_dict_overwrite);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY,
                  "Dictionary: objectForKey: hit", 1,
                  bench_dict_hit, verify_dict_hit);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY,
                  "Dictionary: objectForKey: miss", 1,
                  bench_dict_miss, verify_dict_miss);
    oop_bench_add(OOP_BENCH_GROUP_UTILITY,
                  "Dictionary: removeObjectForKey: (steady state)", 1,
                  bench_dict_remove_steady, verify_dict_remove);
}
