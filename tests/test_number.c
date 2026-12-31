#include "oop/oop.h"
#include "test_harness.h"
#include <float.h>
#include <limits.h>

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}
static int num_eq(id a, id b) {
    return unbox_bool(send(a, sel("isEqual:"), b));
}
static unsigned long long num_hash(id a) {
    return unbox_ullong(send(a, sel("hash")));
}
static int num_eq_release(id a, id b) {
    int result = num_eq(a, b);
    send(a, sel("release"));
    send(b, sel("release"));
    return result;
}
static unsigned long long num_hash_release(id a) {
    unsigned long long hash = num_hash(a);
    send(a, sel("release"));
    return hash;
}

static void test_integer_boxes_roundtrip(void) {
    oop_runtime_init();
    id n;
    n = box_int(-42);
    TEST_ASSERT_INT_EQ(unbox_int(n), -42);
    send(n, sel("release"));
    n = box_short(-7);
    TEST_ASSERT_INT_EQ(unbox_short(n), -7);
    send(n, sel("release"));
    n = box_ushort(65535);
    TEST_ASSERT_INT_EQ(unbox_ushort(n), 65535);
    send(n, sel("release"));
    n = box_uint(4000000000u);
    TEST_ASSERT_INT_EQ(unbox_uint(n), 4000000000u);
    send(n, sel("release"));
    n = box_long(-123456L);
    TEST_ASSERT_INT_EQ(unbox_long(n), -123456L);
    send(n, sel("release"));
    n = box_ulong(ULONG_MAX);
    TEST_ASSERT(unbox_ulong(n) == ULONG_MAX);
    send(n, sel("release"));
    n = box_llong(LLONG_MIN);
    TEST_ASSERT(unbox_llong(n) == LLONG_MIN);
    send(n, sel("release"));
    n = box_ullong(ULLONG_MAX);
    TEST_ASSERT(unbox_ullong(n) == ULLONG_MAX);
    send(n, sel("release"));
    n = box_bool(true);
    TEST_ASSERT(unbox_bool(n) == true);
    send(n, sel("release"));
    n = box_bool(false);
    TEST_ASSERT(unbox_bool(n) == false);
    send(n, sel("release"));
}
static void test_float_and_conversions(void) {
    oop_runtime_init();
    id n;
    n = box_double(3.25);
    TEST_ASSERT(unbox_double(n) == 3.25);
    send(n, sel("release"));
    n = box_float(1.5f);
    TEST_ASSERT(unbox_float(n) == 1.5f);
    send(n, sel("release"));
    n = box_double(0.0);
    TEST_ASSERT(unbox_bool(n) == false);
    send(n, sel("release"));
    n = box_double(2.5);
    TEST_ASSERT(unbox_bool(n) == true);
    send(n, sel("release"));
    n = box_bool(true);
    TEST_ASSERT(unbox_double(n) == 1.0);
    send(n, sel("release"));
    n = box_uint(0xFFFFFFFFu);
    TEST_ASSERT_INT_EQ(unbox_int(n), -1);
    send(n, sel("release"));
    n = box_double(1e30);
    TEST_ASSERT_INT_EQ(unbox_int(n), INT_MAX);
    TEST_ASSERT(unbox_ullong(n) == ULLONG_MAX);
    send(n, sel("release"));
    n = box_double(-1e30);
    TEST_ASSERT_INT_EQ(unbox_int(n), INT_MIN);
    send(n, sel("release"));
    n = box_double(-5.0);
    TEST_ASSERT(unbox_uint(n) == 0u);
    TEST_ASSERT(unbox_ullong(n) == 0ULL);
    send(n, sel("release"));
    n = box_double(3.9);
    TEST_ASSERT_INT_EQ(unbox_int(n), 3);
    send(n, sel("release"));
    n = box_double(-3.9);
    TEST_ASSERT_INT_EQ(unbox_int(n), -3);
    send(n, sel("release"));
    volatile double z = 0.0;
    double nan = z / z;
    n = box_double(nan);
    TEST_ASSERT_INT_EQ(unbox_int(n), 0);
    float nf = unbox_float(n);
    TEST_ASSERT(nf != nf);
    send(n, sel("release"));
    n = box_double(1e300);
    TEST_ASSERT(unbox_float(n) == FLT_MAX);
    send(n, sel("release"));
    n = box_double(-1e300);
    TEST_ASSERT(unbox_float(n) == -FLT_MAX);
    send(n, sel("release"));
    double inf = 1.0 / z;
    n = box_double(inf);
    float pf = unbox_float(n);
    TEST_ASSERT(pf > FLT_MAX);
    send(n, sel("release"));
    n = box_double(-inf);
    float mf = unbox_float(n);
    TEST_ASSERT(mf < -FLT_MAX);
    send(n, sel("release"));
    n = box_llong(-1);
    TEST_ASSERT(unbox_ullong(n) == ULLONG_MAX);
    send(n, sel("release"));
    n = box_ullong(ULLONG_MAX);
    TEST_ASSERT(unbox_llong(n) == -1);
    send(n, sel("release"));
}
static void test_number_equality_and_hash(void) {
    oop_runtime_init();
    id pool = make_pool();
    TEST_ASSERT(num_eq_release(box_int(1), box_double(1.0)));
    TEST_ASSERT_INT_EQ(num_hash_release(box_int(1)), num_hash_release(box_double(1.0)));
    TEST_ASSERT(!num_eq_release(box_int(1), box_double(1.5)));
    TEST_ASSERT(!num_eq_release(box_llong(9007199254740993LL), box_double(9007199254740992.0)));
    TEST_ASSERT(!num_eq_release(box_ullong(ULLONG_MAX), box_llong(-1)));
    TEST_ASSERT(num_eq_release(box_double(-0.0), box_int(0)));
    TEST_ASSERT_INT_EQ(num_hash_release(box_double(-0.0)), num_hash_release(box_int(0)));
    TEST_ASSERT(
        num_eq_release(box_ullong(9223372036854775808ULL), box_double(9223372036854775808.0)));
    TEST_ASSERT_INT_EQ(num_hash_release(box_ullong(9223372036854775808ULL)),
                       num_hash_release(box_double(9223372036854775808.0)));
    volatile double z = 0.0;
    double nan = z / z;
    id n = box_double(nan);
    TEST_ASSERT(!num_eq(n, n));
    send(n, sel("release"));
    TEST_ASSERT(!num_eq_release(box_int(1), nil));
    send(pool, sel("drain"));
}
static void test_number_copy_returns_same_retained(void) {
    oop_runtime_init();
    id pool = make_pool();
    id n = box_int(7);
    id c = send(n, sel("copy"));
    TEST_ASSERT_PTR_EQ(c, n);
    TEST_ASSERT(unbox_ullong(send(n, sel("retainCount"))) == 2);
    send(n, sel("release"));
    send(c, sel("release"));
    send(pool, sel("drain"));
}
static void test_abort_unbox_wrong_type(void) {
    oop_runtime_init();
    (void)unbox_int((id)Object);
}

void oop_register_number_tests(void) {
    oop_test_add("integer_boxes_roundtrip", test_integer_boxes_roundtrip, 0);
    oop_test_add("float_and_conversions", test_float_and_conversions, 0);
    oop_test_add("number_equality_and_hash", test_number_equality_and_hash, 0);
    oop_test_add("number_copy_returns_same_retained", test_number_copy_returns_same_retained, 0);
    oop_test_add("abort_unbox_wrong_type", test_abort_unbox_wrong_type, 1);
}
