#include "test_harness.h"
#include <limits.h>
#include <oop_sugar/oop_sugar.h>
#include <string.h>

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}

static id plain_object_instance(void) {
    static Class cls = nil;
    if (cls == nil) {
        cls = class_create("TSugarLowerPlain", Object);
        class_finalize(cls);
    }
    return send(cls, sel("new"));
}

static id bad_equal_imp(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return self;
}

static void test_lower_mrc_and_copy(void) {
    oop_runtime_init();
    id pool = make_pool();
    id obj = plain_object_instance(); /* +1 */
    TEST_ASSERT(retain_count(obj) == 1);
    TEST_ASSERT_PTR_EQ(retain(obj), obj);
    TEST_ASSERT(retain_count(obj) == 2);
    release(obj);
    TEST_ASSERT(retain_count(obj) == 1);
    release(obj); /* now refcount 0, deallocated */

    TEST_ASSERT(retain_count(Object) == ULLONG_MAX);

    id s = string_from_cstr("copy me"); /* +1 */
    id s_copy = copy(s);                /* +1 independent copy */
    TEST_ASSERT(s_copy != s);
    TEST_ASSERT(retain_count(s_copy) == 1);
    TEST_ASSERT(strcmp(string_cstr(s_copy), "copy me") == 0);
    release(s);
    release(s_copy);

    /* Autorelease path: autorelease returns self, pool owns release on drain. */
    id n = box_int(7); /* +1 */
    TEST_ASSERT_PTR_EQ(autorelease(n), n);
    TEST_ASSERT(retain_count(n) == 1);
    send(pool, sel("drain"));
}

static void test_lower_value_semantics_and_dispatch(void) {
    oop_runtime_init();
    id pool = make_pool();
    id n42 = box_int(42);     /* +1 */
    id n42d = box_double(42); /* +1 */
    id n43 = box_int(43);     /* +1 */
    TEST_ASSERT(equal(n42, n42d));
    TEST_ASSERT(!equal(n42, n43));
    TEST_ASSERT(!equal(n42, nil));
    TEST_ASSERT(!equal(nil, n42));
    TEST_ASSERT(hash(n42) == hash(n42d));

    TEST_ASSERT(is_kind_of(n42, Number));
    TEST_ASSERT(is_kind_of(n42, Object));
    TEST_ASSERT(!is_kind_of(n42, String));
    TEST_ASSERT(is_member_of(n42, Number));
    TEST_ASSERT(!is_member_of(n42, Object));
    TEST_ASSERT(responds_to(n42, sel("hash")));
    TEST_ASSERT(!responds_to(n42, sel("no_such_selector_xyz")));

    id desc = description(n42);
    TEST_ASSERT(desc != nil);
    TEST_ASSERT(is_kind_of(desc, String));

    TEST_ASSERT_PTR_EQ(null(), null_object());
    id arr = send(Array, sel("new")); /* +1 */
    send(arr, sel("addObject:"), null());
    TEST_ASSERT(unbox_bool(send(arr, sel("containsObject:"), null_object())));
    release(arr);

    release(n42);
    release(n42d);
    release(n43);
    send(pool, sel("drain"));
}

static void test_lower_pointer_value_semantics(void) {
    oop_runtime_init();
    id pool = make_pool();
    int local_x = 1;
    int local_y = 2;
    id p1 = box_ptr(&local_x); /* +1 Pointer */
    id p2 = box_ptr(&local_x); /* +1 Pointer same address */
    id p3 = box_ptr(&local_y); /* +1 Pointer different address */
    TEST_ASSERT(equal(p1, p2));
    TEST_ASSERT(!equal(p1, p3));
    TEST_ASSERT(hash(p1) == hash(p2));
    TEST_ASSERT(is_kind_of(p1, Pointer));
    TEST_ASSERT(!is_kind_of(p1, Number));
    TEST_ASSERT(is_member_of(p1, Pointer));
    TEST_ASSERT(description(p1) != nil);
    release(p1);
    release(p2);
    release(p3);
    send(pool, sel("drain"));
}

static void test_lower_nil_leniency_with_pool(void) {
    oop_runtime_init();
    id pool = make_pool();
    TEST_ASSERT(retain(nil) == nil);
    TEST_ASSERT(autorelease(nil) == nil);
    TEST_ASSERT(copy(nil) == nil);
    TEST_ASSERT(description(nil) == nil);
    release(nil); /* no-op */
    TEST_ASSERT(retain_count(nil) == 0);
    TEST_ASSERT(hash(nil) == 0);
    TEST_ASSERT(!equal(nil, nil));
    TEST_ASSERT(!is_kind_of(nil, Object));
    TEST_ASSERT(!is_member_of(nil, Object));
    TEST_ASSERT(!responds_to(nil, sel("hash")));
    send(pool, sel("drain"));
}

static void test_lower_nil_leniency_without_pool(void) {
    oop_runtime_init();
    /* No pool here: nil receiver yields nil result and must not unbox or autorelease. */
    TEST_ASSERT(retain(nil) == nil);
    TEST_ASSERT(autorelease(nil) == nil);
    TEST_ASSERT(copy(nil) == nil);
    TEST_ASSERT(description(nil) == nil);
    release(nil);
    TEST_ASSERT(retain_count(nil) == 0);
    TEST_ASSERT(hash(nil) == 0);
    TEST_ASSERT(!equal(nil, nil));
    TEST_ASSERT(!is_kind_of(nil, Object));
    TEST_ASSERT(!is_member_of(nil, Object));
    TEST_ASSERT(!responds_to(nil, sel("hash")));
}

static void test_abort_hash_without_pool(void) {
    oop_runtime_init();
    id n = box_int(1);
    (void)hash(n);
}

static void test_abort_equal_without_pool(void) {
    oop_runtime_init();
    (void)equal(box_int(1), box_int(1));
}

static void test_abort_copy_unsupported(void) {
    oop_runtime_init();
    id pool = make_pool();
    id obj = plain_object_instance();
    (void)copy(obj);
    (void)pool;
}

static void test_abort_responds_to_non_selector(void) {
    oop_runtime_init();
    id pool = make_pool();
    id obj = plain_object_instance();
    (void)responds_to(obj, obj);
    (void)pool;
}

static void test_abort_equal_non_number_result(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class cls = class_create("TSugarLowerBadEq", Object);
    class_addMethod(cls, sel("isEqual:"), bad_equal_imp, OOP_OWNERSHIP_AUTO);
    class_finalize(cls);
    id a = send(cls, sel("new"));
    id b = send(cls, sel("new"));
    (void)equal(a, b);
    (void)pool;
}

void oop_register_sugar_lowercase_tests(void) {
    oop_test_add("sugar_lower_mrc_and_copy", test_lower_mrc_and_copy, 0);
    oop_test_add("sugar_lower_value_semantics_and_dispatch",
                 test_lower_value_semantics_and_dispatch, 0);
    oop_test_add("sugar_lower_pointer_value_semantics", test_lower_pointer_value_semantics, 0);
    oop_test_add("sugar_lower_nil_leniency_with_pool", test_lower_nil_leniency_with_pool, 0);
    oop_test_add("sugar_lower_nil_leniency_without_pool", test_lower_nil_leniency_without_pool, 0);
    oop_test_add("sugar_lower_abort_hash_without_pool", test_abort_hash_without_pool, 1);
    oop_test_add("sugar_lower_abort_equal_without_pool", test_abort_equal_without_pool, 1);
    oop_test_add("sugar_lower_abort_copy_unsupported", test_abort_copy_unsupported, 1);
    oop_test_add("sugar_lower_abort_responds_to_non_selector", test_abort_responds_to_non_selector,
                 1);
    oop_test_add("sugar_lower_abort_equal_non_number_result", test_abort_equal_non_number_result,
                 1);
}
