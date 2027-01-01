#include "test_harness.h"
#include <oop_sugar/oop_sugar.h>
#include <string.h>

static int g_pool_dealloc_a;
static int g_pool_dealloc_b;

static id tracked_a_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    g_pool_dealloc_a++;
    return sendSuper(self, cmd, sel("dealloc"));
}

static id tracked_b_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    g_pool_dealloc_b++;
    return sendSuper(self, cmd, sel("dealloc"));
}

static Class tracked_a_class(void) {
    static Class cls = nil;
    if (cls == nil) {
        cls = class_create("TSugarPoolTrackedA", Object);
        class_addMethod(cls, sel("dealloc"), tracked_a_dealloc, OOP_OWNERSHIP_AUTO);
        class_finalize(cls);
    }
    return cls;
}

static Class tracked_b_class(void) {
    static Class cls = nil;
    if (cls == nil) {
        cls = class_create("TSugarPoolTrackedB", Object);
        class_addMethod(cls, sel("dealloc"), tracked_b_dealloc, OOP_OWNERSHIP_AUTO);
        class_finalize(cls);
    }
    return cls;
}

static void test_pool_nested_scopes_dealloc_timing(void) {
    oop_runtime_init();
    g_pool_dealloc_a = 0;
    g_pool_dealloc_b = 0;

    {
        POOL_NEW;
        id a = send(tracked_a_class(), sel("new")); /* +1 */
        autorelease(a);                             /* outer pool now owns the +1 */

        {
            POOL_NEW;
            id b = send(tracked_b_class(), sel("new")); /* +1 */
            autorelease(b);
            POOL_DRAIN;
            POOL_DRAIN; /* local handle was nilled: harmless no-op on inner scope */
        }

        TEST_ASSERT(g_pool_dealloc_b == 1);
        TEST_ASSERT(g_pool_dealloc_a == 0);
        /* Object a is still alive with refcount 1 and retain_count finds an active pool;
         * the outer pool's survival until its own drain is verified by g_pool_dealloc_a below. */
        TEST_ASSERT(retain_count(a) == 1);

        POOL_DRAIN;
        POOL_DRAIN; /* nil handle again: no crash, no touch on pool stack */
        TEST_ASSERT(g_pool_dealloc_a == 1);
        TEST_ASSERT(g_pool_dealloc_b == 1);
    }
}

static void test_pool_sequential_scopes_and_manual_drain(void) {
    oop_runtime_init();
    {
        POOL_NEW;
        autorelease(string_from_cstr("first")); /* +1 handed to pool */
        POOL_DRAIN;
    }
    {
        POOL_NEW;
        autorelease(string_from_cstr("second"));
        POOL_DRAIN;
    }

    /* Manual OBJECT_NEW(AutoreleasePool) + explicit send drain path also works. */
    id manual_pool = OBJECT_NEW(AutoreleasePool); /* +1 */
    id obj = OBJECT_NEW(Array);                   /* +1 */
    autorelease(obj);
    TEST_ASSERT(retain_count(obj) == 1);
    send(manual_pool, sel("drain")); /* releases pooled refs and pool's own +1 */
}

static void test_pool_result_escapes_via_retain(void) {
    oop_runtime_init();
    id result = nil;
    {
        POOL_NEW;
        id tmp = string_from_cstr("escape"); /* +1 */
        autorelease(tmp);
        result = retain(tmp); /* extra +1 for caller */
        POOL_DRAIN;           /* drops pool's ref; result keeps +1 */
    }
    {
        POOL_NEW; /* active pool just for retain_count's autoreleased Number */
        TEST_ASSERT(retain_count(result) == 1);
        TEST_ASSERT(strcmp(string_cstr(result), "escape") == 0);
        POOL_DRAIN;
    }
    release(result);
}

static void leak_pool_via_early_return(int should_return) {
    {
        POOL_NEW;
        if (should_return) {
            return; /* deliberately skips POOL_DRAIN to prove deterministic outer abort */
        }
        POOL_DRAIN;
    }
}

static void test_abort_skip_drain_via_return(void) {
    oop_runtime_init();
    id outer = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    leak_pool_via_early_return(1); /* leaves orphan inner pool on top of stack */
    send(outer, sel("drain"));     /* top pool is orphan, not outer -> oop_fatal */
}

static void test_abort_retain_pool_via_sugar(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    (void)retain(pool); /* pool overrides -retain to abort via oop_fatal */
}

static void test_abort_release_pool_via_sugar(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    release(pool); /* pool overrides -release to abort via oop_fatal */
}

void oop_register_sugar_pool_tests(void) {
    oop_test_add("sugar_pool_nested_scopes_dealloc_timing", test_pool_nested_scopes_dealloc_timing,
                 0);
    oop_test_add("sugar_pool_abort_retain_pool_via_sugar", test_abort_retain_pool_via_sugar, 1);
    oop_test_add("sugar_pool_abort_release_pool_via_sugar", test_abort_release_pool_via_sugar, 1);
    oop_test_add("sugar_pool_sequential_scopes_and_manual_drain",
                 test_pool_sequential_scopes_and_manual_drain, 0);
    oop_test_add("sugar_pool_result_escapes_via_retain", test_pool_result_escapes_via_retain, 0);
    oop_test_add("sugar_pool_abort_skip_drain_via_return", test_abort_skip_drain_via_return, 1);
}
