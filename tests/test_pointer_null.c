#include "oop/oop.h"
#include "test_harness.h"
#include <limits.h>

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}

static void test_pointer_box_equality_hash_copy(void) {
    oop_runtime_init();
    id pool = make_pool();
    int x = 0, y = 0;
    id p1 = box_ptr(&x);
    id p2 = box_ptr(&x);
    id p3 = box_ptr(&y);
    id pn = box_ptr(NULL);
    TEST_ASSERT(pn != nil);
    TEST_ASSERT_PTR_EQ(unbox_ptr(p1), &x);
    TEST_ASSERT_PTR_EQ(unbox_ptr(pn), NULL);
    TEST_ASSERT(unbox_bool(send(p1, sel("isEqual:"), p2)));
    TEST_ASSERT(!unbox_bool(send(p1, sel("isEqual:"), p3)));
    TEST_ASSERT(!unbox_bool(send(p1, sel("isEqual:"), nil)));
    id one = box_int(1);
    TEST_ASSERT(!unbox_bool(send(p1, sel("isEqual:"), one)));
    send(one, sel("release"));
    TEST_ASSERT(unbox_bool(send(p1, sel("isKindOf:"), Value)));
    TEST_ASSERT(unbox_ullong(send(p1, sel("hash"))) == unbox_ullong(send(p2, sel("hash"))));
    id c = send(p1, sel("copy"));
    TEST_ASSERT_PTR_EQ(c, p1);
    send(p1, sel("release"));
    send(c, sel("release"));
    send(p2, sel("release"));
    send(p3, sel("release"));
    send(pn, sel("release"));
    send(pool, sel("drain"));
}
static void test_null_singleton(void) {
    oop_runtime_init();
    id pool = make_pool();
    id n1 = null_object();
    id n2 = send(Null, sel("null"));
    TEST_ASSERT(n1 != nil);
    TEST_ASSERT_PTR_EQ(n1, n2);
    TEST_ASSERT_PTR_EQ(send(n1, sel("class")), Null);
    TEST_ASSERT(unbox_bool(send(n1, sel("isEqual:"), n2)));
    TEST_ASSERT(!unbox_bool(send(n1, sel("isEqual:"), nil)));
    TEST_ASSERT(!unbox_bool(send(n1, sel("isEqual:"), Object)));
    TEST_ASSERT(unbox_ullong(send(n1, sel("hash"))) == unbox_ullong(send(n2, sel("hash"))));
    TEST_ASSERT_PTR_EQ(send(n1, sel("copy")), n1);
    TEST_ASSERT_PTR_EQ(send(n1, sel("retain")), n1);
    TEST_ASSERT_PTR_EQ(send(n1, sel("release")), nil);
    TEST_ASSERT(unbox_ullong(send(n1, sel("retainCount"))) == ULLONG_MAX);
    send(pool, sel("drain"));
}
static void test_abort_unbox_ptr_wrong_type(void) {
    oop_runtime_init();
    (void)unbox_ptr((id)Object);
}

void oop_register_pointer_null_tests(void) {
    oop_test_add("pointer_box_equality_hash_copy", test_pointer_box_equality_hash_copy, 0);
    oop_test_add("null_singleton", test_null_singleton, 0);
    oop_test_add("abort_unbox_ptr_wrong_type", test_abort_unbox_ptr_wrong_type, 1);
}
