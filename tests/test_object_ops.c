#include "oop/oop.h"
#include "test_harness.h"
#include <limits.h>

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}

static void test_object_default_methods(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class k = class_create("T4Obj", Object);
    id o = send(k, sel("new"));
    id o2 = send(k, sel("new"));
    TEST_ASSERT(unbox_bool(send(o, sel("isEqual:"), o)));
    TEST_ASSERT(!unbox_bool(send(o, sel("isEqual:"), o2)));
    TEST_ASSERT(!unbox_bool(send(o, sel("isEqual:"), nil)));
    TEST_ASSERT(unbox_bool(send(o, sel("isKindOf:"), k)));
    TEST_ASSERT(unbox_bool(send(o, sel("isKindOf:"), Object)));
    TEST_ASSERT(!unbox_bool(send(o, sel("isKindOf:"), String)));
    TEST_ASSERT(!unbox_bool(send(o, sel("isKindOf:"), nil)));
    TEST_ASSERT(unbox_bool(send(o, sel("isMemberOf:"), k)));
    TEST_ASSERT(!unbox_bool(send(o, sel("isMemberOf:"), Object)));
    TEST_ASSERT(unbox_bool(send(o, sel("respondsToSelector:"), sel("isEqual:"))));
    TEST_ASSERT(!unbox_bool(send(o, sel("respondsToSelector:"), sel("byteAt:"))));
    TEST_ASSERT(unbox_ullong(send(o, sel("retainCount"))) == 1);
    send(o, sel("retain"));
    TEST_ASSERT(unbox_ullong(send(o, sel("retainCount"))) == 2);
    send(o, sel("release"));
    TEST_ASSERT(unbox_ullong(send(o, sel("hash"))) == unbox_ullong(send(o, sel("hash"))));
    TEST_ASSERT(unbox_ullong(send(Object, sel("retainCount"))) == ULLONG_MAX);
    send(o2, sel("release"));
    send(o, sel("release"));
    send(pool, sel("drain"));
}
static void test_abort_object_copy_default(void) {
    oop_runtime_init();
    Class k = class_create("T4CopyBad", Object);
    id o = send(k, sel("new"));
    (void)send(o, sel("copy"));
}

void oop_register_object_ops_tests(void) {
    oop_test_add("object_default_methods", test_object_default_methods, 0);
    oop_test_add("abort_object_copy_default", test_abort_object_copy_default, 1);
}
