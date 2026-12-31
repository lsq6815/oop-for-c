/*
 * bench_runtime.c - runtime dispatch and MRC microbenchmarks.
 *
 * All objects are created through the public runtime API in <oop/oop.h>.
 * Fixtures are initialized lazily once and kept alive until process exit;
 * benchmark callbacks never leave pools or owned objects behind.
 */
#include "bench_harness.h"

#include <oop/oop.h>
#include <stdint.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Persistent fixtures                                                       */
/* ------------------------------------------------------------------------- */

static int g_runtime_ready;
static Class g_runtime_class;
static id g_runtime_obj;      /* +1, persistent */
static id g_runtime_val;      /* +1, persistent, initially in g_runtime_obj's value slot */
static id g_runtime_val_alt;  /* +1, persistent, used to force setter retain/release */

static SEL g_sel_peek;
static SEL g_sel_echo;
static SEL g_sel_value;
static SEL g_sel_set_value;
static SEL g_sel_alloc;
static SEL g_sel_init;
static SEL g_sel_release;
static SEL g_sel_retain;
static SEL g_sel_autorelease;
static SEL g_sel_drain;
static SEL g_sel_hit;

/* ------------------------------------------------------------------------- */
/* User-class methods                                                        */
/* ------------------------------------------------------------------------- */

static id bench_peek(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd;
    (void)args;
    (void)argc;
    return self; /* borrowed self */
}

static id bench_echo(id self, Method _cmd, const id *args, size_t argc) {
    (void)self;
    (void)_cmd;
    if (argc != 1) return nil;
    return args[0]; /* borrowed argument */
}

/* ------------------------------------------------------------------------- */
/* Fixture setup                                                             */
/* ------------------------------------------------------------------------- */

static void bench_runtime_ensure(void) {
    if (g_runtime_ready) return;

    oop_runtime_init();

    g_sel_peek = sel("peek");
    g_sel_echo = sel("echo:");
    g_sel_value = sel("value");
    g_sel_set_value = sel("setValue:");
    g_sel_alloc = sel("alloc");
    g_sel_init = sel("init");
    g_sel_release = sel("release");
    g_sel_retain = sel("retain");
    g_sel_autorelease = sel("autorelease");
    g_sel_drain = sel("drain");
    g_sel_hit = sel("BenchRuntimeSelectorHit");

    Class cls = class_create("BenchRuntimeObject", Object);
    (void)class_addProperty(cls, "value", OOP_PROP_STRONG);
    class_addMethod(cls, g_sel_peek, bench_peek, OOP_OWNERSHIP_AUTO);
    class_addMethod(cls, g_sel_echo, bench_echo, OOP_OWNERSHIP_AUTO);
    class_finalize(cls);
    g_runtime_class = cls;

    g_runtime_obj = send(cls, g_sel_alloc);
    g_runtime_obj = send(g_runtime_obj, g_sel_init);
    g_runtime_val = box_int(42);
    g_runtime_val_alt = box_int(43);
    send(g_runtime_obj, g_sel_set_value, g_runtime_val);

    g_runtime_ready = 1;
}

static id make_pool(void) {
    return send(send(AutoreleasePool, g_sel_alloc), g_sel_init);
}

/* ------------------------------------------------------------------------- */
/* 1. send: no-arg method                                                    */
/* ------------------------------------------------------------------------- */

static void bench_send_noarg(uint64_t iterations, uint64_t *sink) {
    bench_runtime_ensure();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id result = send(g_runtime_obj, g_sel_peek);
        acc += (result == g_runtime_obj) ? 1u : 0u;
    }
    *sink += acc;
}

static int verify_send_noarg(void) {
    bench_runtime_ensure();
    id result = send(g_runtime_obj, g_sel_peek);
    if (result != g_runtime_obj) return 0;
    if (send(nil, g_sel_peek) != nil) return 0;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* 2. send: one-arg method                                                   */
/* ------------------------------------------------------------------------- */

static void bench_send_onearg(uint64_t iterations, uint64_t *sink) {
    bench_runtime_ensure();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id result = send(g_runtime_obj, g_sel_echo, g_runtime_val);
        acc += (result == g_runtime_val) ? 1u : 0u;
    }
    *sink += acc;
}

static int verify_send_onearg(void) {
    bench_runtime_ensure();
    if (send(g_runtime_obj, g_sel_echo, g_runtime_val) != g_runtime_val) return 0;
    if (send(g_runtime_obj, g_sel_echo, nil) != nil) return 0;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* 3. property getter via send                                               */
/* ------------------------------------------------------------------------- */

static void bench_property_getter(uint64_t iterations, uint64_t *sink) {
    bench_runtime_ensure();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id result = send(g_runtime_obj, g_sel_value);
        acc += (result == g_runtime_val) ? 1u : 0u;
    }
    *sink += acc;
}

static int verify_property_getter(void) {
    bench_runtime_ensure();
    id result = send(g_runtime_obj, g_sel_value);
    if (result != g_runtime_val) return 0;
    if (unbox_int(result) != 42) return 0;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* 4. property setter via send                                               */
/* ------------------------------------------------------------------------- */

static void bench_property_setter(uint64_t iterations, uint64_t *sink) {
    bench_runtime_ensure();
    uint64_t acc = 0;
    /* Alternate between two values so every call actually retains the new
     * value and releases the old one (same-value assignment short-circuits). */
    for (uint64_t i = 0; i < iterations; i++) {
        id target = ((i & 1u) == 0u) ? g_runtime_val_alt : g_runtime_val;
        id result = send(g_runtime_obj, g_sel_set_value, target);
        acc += (result == nil) ? 1u : 0u;
    }
    if ((iterations & 1u) != 0u) {
        (void)send(g_runtime_obj, g_sel_set_value, g_runtime_val);
    }
    *sink += acc;
}

static int verify_property_setter(void) {
    bench_runtime_ensure();
    id obj = send(send(g_runtime_class, g_sel_alloc), g_sel_init);
    if (obj == nil) return 0;

    id first = box_int(7);
    id second = box_int(9);
    int ok = 1;

    if (send(obj, g_sel_set_value, first) != nil) ok = 0;
    if (send(obj, g_sel_value) != first) ok = 0;
    if (unbox_int(send(obj, g_sel_value)) != 7) ok = 0;

    /* Replacement must release the old property value. */
    if (send(obj, g_sel_set_value, second) != nil) ok = 0;
    if (send(obj, g_sel_value) != second) ok = 0;
    if (unbox_int(send(obj, g_sel_value)) != 9) ok = 0;

    /* Caller still owns its +1 on first/second; the property owns its own. */
    send(first, g_sel_release);
    send(second, g_sel_release);
    send(obj, g_sel_release);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* 5. alloc + init + release                                                 */
/* ------------------------------------------------------------------------- */

static void bench_alloc_init_release(uint64_t iterations, uint64_t *sink) {
    bench_runtime_ensure();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id obj = send(send(g_runtime_class, g_sel_alloc), g_sel_init);
        acc += (obj != nil) ? 1u : 0u;
        send(obj, g_sel_release);
    }
    *sink += acc;
}

static int verify_alloc_init_release(void) {
    bench_runtime_ensure();
    id pool = make_pool();

    id obj = send(send(g_runtime_class, g_sel_alloc), g_sel_init);
    int ok = 1;
    if (obj == nil || obj == g_runtime_obj) ok = 0;
    if (object_getClass(obj) != g_runtime_class) ok = 0;

    if (ok && unbox_ullong(send(obj, sel("retainCount"))) != 1) ok = 0;

    id num = box_int(5);
    send(obj, g_sel_set_value, num);
    if (send(obj, g_sel_value) != num) ok = 0;
    if (unbox_int(send(obj, g_sel_value)) != 5) ok = 0;

    /* Releasing the owned object must run dealloc and drop the property value. */
    send(obj, g_sel_release);
    if (ok && unbox_ullong(send(num, sel("retainCount"))) != 1) ok = 0;
    send(num, g_sel_release);

    send(pool, g_sel_drain);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* 6. retain + release                                                       */
/* ------------------------------------------------------------------------- */

static void bench_retain_release(uint64_t iterations, uint64_t *sink) {
    bench_runtime_ensure();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id retained = send(g_runtime_obj, g_sel_retain);
        send(g_runtime_obj, g_sel_release);
        acc += (retained == g_runtime_obj) ? 1u : 0u;
    }
    *sink += acc;
}

static int verify_retain_release(void) {
    bench_runtime_ensure();
    id pool = make_pool();

    unsigned long long before = unbox_ullong(send(g_runtime_obj, sel("retainCount")));
    id retained = send(g_runtime_obj, g_sel_retain);
    unsigned long long during = unbox_ullong(send(g_runtime_obj, sel("retainCount")));
    send(g_runtime_obj, g_sel_release);
    unsigned long long after = unbox_ullong(send(g_runtime_obj, sel("retainCount")));

    int ok = (retained == g_runtime_obj) && (during == before + 1) &&
             (after == before);

    send(pool, g_sel_drain);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* 7. AutoreleasePool + autorelease + drain                                  */
/* ------------------------------------------------------------------------- */

static void bench_autorelease_pool(uint64_t iterations, uint64_t *sink) {
    bench_runtime_ensure();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        id pool = make_pool();
        id boxed = box_int((int)(i & 127u));
        acc += (uint64_t)unbox_int(boxed);
        send(boxed, g_sel_autorelease);
        send(pool, g_sel_drain);
    }
    *sink += acc;
}

static int verify_autorelease_pool(void) {
    bench_runtime_ensure();

    int ok = 1;
    id outer = make_pool();
    id inner = make_pool();
    id first = box_int(77);
    if (unbox_int(first) != 77) ok = 0;
    send(first, g_sel_autorelease); /* owned by inner */
    send(inner, g_sel_drain);

    /* outer must still be the active pool after inner drained */
    id second = box_int(88);
    if (unbox_int(second) != 88) ok = 0;
    send(second, g_sel_autorelease); /* owned by outer */
    send(outer, g_sel_drain);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* 8. sel_registerName hit                                                   */
/* ------------------------------------------------------------------------- */

static void bench_sel_register_hit(uint64_t iterations, uint64_t *sink) {
    bench_runtime_ensure();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        SEL s = sel("BenchRuntimeSelectorHit");
        acc += (s == g_sel_hit) ? 1u : 0u;
    }
    *sink += acc;
}

static int verify_sel_register_hit(void) {
    bench_runtime_ensure();
    SEL s = sel_registerName("BenchRuntimeSelectorHit");
    if (s == nil || s != g_sel_hit) return 0;
    if (strcmp(sel_getName(s), "BenchRuntimeSelectorHit") != 0) return 0;
    if (sel_getArity(s) != 0) return 0;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* 9. class_getMethodImplementation lookup                                   */
/* ------------------------------------------------------------------------- */

static void bench_method_lookup(uint64_t iterations, uint64_t *sink) {
    bench_runtime_ensure();
    uint64_t acc = 0;
    for (uint64_t i = 0; i < iterations; i++) {
        IMP imp = class_getMethodImplementation(g_runtime_class, g_sel_peek);
        acc += (imp != NULL) ? 1u : 0u;
    }
    *sink += acc;
}

static int verify_method_lookup(void) {
    bench_runtime_ensure();
    Method m = class_getMethod(g_runtime_class, g_sel_peek);
    IMP imp = class_getMethodImplementation(g_runtime_class, g_sel_peek);
    if (m == nil || imp == NULL) return 0;
    if (method_getOwner(m) != g_runtime_class) return 0;
    if (imp != method_getImplementation(m)) return 0;
    if (class_getMethodImplementation(g_runtime_class, g_sel_echo) == NULL) return 0;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* Registration                                                              */
/* ------------------------------------------------------------------------- */

void oop_bench_register_runtime(void) {
    bench_runtime_ensure();

    oop_bench_add(OOP_BENCH_GROUP_RUNTIME, "send: no-arg method", 1,
                  bench_send_noarg, verify_send_noarg);
    oop_bench_add(OOP_BENCH_GROUP_RUNTIME, "send: one-arg method", 1,
                  bench_send_onearg, verify_send_onearg);
    oop_bench_add(OOP_BENCH_GROUP_RUNTIME, "property getter via send", 1,
                  bench_property_getter, verify_property_getter);
    oop_bench_add(OOP_BENCH_GROUP_RUNTIME, "property setter via send", 1,
                  bench_property_setter, verify_property_setter);
    oop_bench_add(OOP_BENCH_GROUP_RUNTIME, "alloc + init + release", 1,
                  bench_alloc_init_release, verify_alloc_init_release);
    oop_bench_add(OOP_BENCH_GROUP_RUNTIME, "retain + release", 1,
                  bench_retain_release, verify_retain_release);
    oop_bench_add(OOP_BENCH_GROUP_RUNTIME, "AutoreleasePool + autorelease + drain", 1,
                  bench_autorelease_pool, verify_autorelease_pool);
    oop_bench_add(OOP_BENCH_GROUP_RUNTIME, "sel_registerName hit", 1,
                  bench_sel_register_hit, verify_sel_register_hit);
    oop_bench_add(OOP_BENCH_GROUP_RUNTIME, "class_getMethodImplementation lookup", 1,
                  bench_method_lookup, verify_method_lookup);
}
