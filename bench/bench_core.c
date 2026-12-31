#include "bench_harness.h"

#include <oop/oop.h>
#include <stdint.h>
#include <string.h>

static void bench_box_int(uint64_t iterations, uint64_t *sink) {
    uint64_t i;
    for (i = 0; i < iterations; i++) {
        id obj = box_int(42);
        int value = unbox_int(obj);
        *sink += (uint64_t)(uint32_t)value;
        send(obj, sel("release"));
    }
}

static void bench_box_double(uint64_t iterations, uint64_t *sink) {
    uint64_t i;
    for (i = 0; i < iterations; i++) {
        id obj = box_double(3.5);
        double value = unbox_double(obj);
        uint64_t bits = 0;
        memcpy(&bits, &value, sizeof(bits));
        *sink += bits;
        send(obj, sel("release"));
    }
}

static void bench_box_ptr(uint64_t iterations, uint64_t *sink) {
    static const int marker = 1;
    const int *address = &marker;
    uint64_t i;
    for (i = 0; i < iterations; i++) {
        id obj = box_ptr((void *)address);
        void *value = unbox_ptr(obj);
        *sink += (uint64_t)(uintptr_t)value;
        send(obj, sel("release"));
    }
}

static void bench_string_from_cstr(uint64_t iterations, uint64_t *sink) {
    static const char text[] = "benchmark";
    uint64_t i;
    for (i = 0; i < iterations; i++) {
        id obj = string_from_cstr(text);
        const char *cstr = string_cstr(obj);
        *sink += (uint64_t)(unsigned char)cstr[0];
        send(obj, sel("release"));
    }
}

static void bench_null_object(uint64_t iterations, uint64_t *sink) {
    uint64_t i;
    for (i = 0; i < iterations; i++) {
        id obj = null_object();
        *sink += (uint64_t)(uintptr_t)obj;
    }
}

static int verify_box_int(void) {
    id obj = box_int(42);
    int ok = obj != nil && unbox_int(obj) == 42;
    if (obj != nil) {
        send(obj, sel("release"));
    }
    return ok;
}

static int verify_box_double(void) {
    id obj = box_double(3.5);
    int ok = obj != nil && unbox_double(obj) == 3.5;
    if (obj != nil) {
        send(obj, sel("release"));
    }
    return ok;
}

static int verify_box_ptr(void) {
    int target = 7;
    void *address = &target;
    id obj = box_ptr(address);
    int ok = obj != nil && unbox_ptr(obj) == address;
    if (obj != nil) {
        send(obj, sel("release"));
    }
    return ok;
}

static int verify_string_from_cstr(void) {
    static const char text[] = "benchmark";
    id obj = string_from_cstr(text);
    int ok = obj != nil && strcmp(string_cstr(obj), text) == 0;
    if (obj != nil) {
        send(obj, sel("release"));
    }
    return ok;
}

static int verify_null_object(void) {
    id obj = null_object();
    return obj != nil && obj == null_object() && object_getClass(obj) == Null;
}

void oop_bench_register_core(void) {
    oop_bench_add(OOP_BENCH_GROUP_CORE, "box_int + unbox_int + release", 1,
                  bench_box_int, verify_box_int);
    oop_bench_add(OOP_BENCH_GROUP_CORE, "box_double + unbox_double + release", 1,
                  bench_box_double, verify_box_double);
    oop_bench_add(OOP_BENCH_GROUP_CORE, "box_ptr + unbox_ptr + release", 1,
                  bench_box_ptr, verify_box_ptr);
    oop_bench_add(OOP_BENCH_GROUP_CORE,
                  "string_from_cstr + string_cstr + release", 1,
                  bench_string_from_cstr, verify_string_from_cstr);
    oop_bench_add(OOP_BENCH_GROUP_CORE, "null_object", 1, bench_null_object,
                  verify_null_object);
}
