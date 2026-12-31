#include "oop/oop.h"
#include "test_harness.h"
#include <float.h>
#include <limits.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static int num_eq(id a, id b) { return unbox_bool(send(a, sel("isEqual:"), b)); }
static unsigned long long num_hash(id a) { return unbox_ullong(send(a, sel("hash"))); }

static void test_integer_boxes_roundtrip(void) {
    oop_runtime_init();
    TEST_ASSERT_INT_EQ(unbox_int(box_int(-42)), -42);
    TEST_ASSERT_INT_EQ(unbox_short(box_short(-7)), -7);
    TEST_ASSERT_INT_EQ(unbox_ushort(box_ushort(65535)), 65535);
    TEST_ASSERT_INT_EQ(unbox_uint(box_uint(4000000000u)), 4000000000u);
    TEST_ASSERT_INT_EQ(unbox_long(box_long(-123456L)), -123456L);
    TEST_ASSERT(unbox_ulong(box_ulong(ULONG_MAX)) == ULONG_MAX);
    TEST_ASSERT(unbox_llong(box_llong(LLONG_MIN)) == LLONG_MIN);
    TEST_ASSERT(unbox_ullong(box_ullong(ULLONG_MAX)) == ULLONG_MAX);
    TEST_ASSERT(unbox_bool(box_bool(true)) == true);
    TEST_ASSERT(unbox_bool(box_bool(false)) == false);
}
static void test_float_and_conversions(void) {
    oop_runtime_init();
    TEST_ASSERT(unbox_double(box_double(3.25)) == 3.25);
    TEST_ASSERT(unbox_float(box_float(1.5f)) == 1.5f);
    TEST_ASSERT(unbox_bool(box_double(0.0)) == false);
    TEST_ASSERT(unbox_bool(box_double(2.5)) == true);
    TEST_ASSERT(unbox_double(box_bool(true)) == 1.0);
    TEST_ASSERT_INT_EQ(unbox_int(box_uint(0xFFFFFFFFu)), -1);
    TEST_ASSERT_INT_EQ(unbox_int(box_double(1e30)), INT_MAX);
    TEST_ASSERT_INT_EQ(unbox_int(box_double(-1e30)), INT_MIN);
    TEST_ASSERT(unbox_uint(box_double(-5.0)) == 0u);
    TEST_ASSERT(unbox_ullong(box_double(-5.0)) == 0ULL);
    TEST_ASSERT(unbox_ullong(box_double(1e30)) == ULLONG_MAX);
    TEST_ASSERT_INT_EQ(unbox_int(box_double(3.9)), 3);
    TEST_ASSERT_INT_EQ(unbox_int(box_double(-3.9)), -3);
    volatile double z = 0.0; double nan = z / z;
    TEST_ASSERT_INT_EQ(unbox_int(box_double(nan)), 0);
    TEST_ASSERT(unbox_float(box_double(1e300)) == FLT_MAX);
    TEST_ASSERT(unbox_float(box_double(-1e300)) == -FLT_MAX);
    float nf = unbox_float(box_double(nan));
    TEST_ASSERT(nf != nf);
    double inf = 1.0 / z;
    float pf = unbox_float(box_double(inf));
    float mf = unbox_float(box_double(-inf));
    TEST_ASSERT(pf > FLT_MAX);
    TEST_ASSERT(mf < -FLT_MAX);
    TEST_ASSERT(unbox_ullong(box_llong(-1)) == ULLONG_MAX);
    TEST_ASSERT(unbox_llong(box_ullong(ULLONG_MAX)) == -1);
}
static void test_number_equality_and_hash(void) {
    oop_runtime_init();
    id pool = make_pool();
    TEST_ASSERT(num_eq(box_int(1), box_double(1.0)));
    TEST_ASSERT_INT_EQ(num_hash(box_int(1)), num_hash(box_double(1.0)));
    TEST_ASSERT(!num_eq(box_int(1), box_double(1.5)));
    TEST_ASSERT(!num_eq(box_llong(9007199254740993LL), box_double(9007199254740992.0)));
    TEST_ASSERT(!num_eq(box_ullong(ULLONG_MAX), box_llong(-1)));
    TEST_ASSERT(num_eq(box_double(-0.0), box_int(0)));
    TEST_ASSERT_INT_EQ(num_hash(box_double(-0.0)), num_hash(box_int(0)));
    TEST_ASSERT(num_eq(box_ullong(9223372036854775808ULL), box_double(9223372036854775808.0)));
    TEST_ASSERT_INT_EQ(num_hash(box_ullong(9223372036854775808ULL)), num_hash(box_double(9223372036854775808.0)));
    volatile double z = 0.0; double nan = z / z; id n = box_double(nan);
    TEST_ASSERT(!num_eq(n, n));
    TEST_ASSERT(!num_eq(box_int(1), nil));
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
static void test_abort_unbox_wrong_type(void) { oop_runtime_init(); (void)unbox_int((id)Object); }

void oop_register_number_tests(void) {
    oop_test_add("integer_boxes_roundtrip", test_integer_boxes_roundtrip, 0);
    oop_test_add("float_and_conversions", test_float_and_conversions, 0);
    oop_test_add("number_equality_and_hash", test_number_equality_and_hash, 0);
    oop_test_add("number_copy_returns_same_retained", test_number_copy_returns_same_retained, 0);
    oop_test_add("abort_unbox_wrong_type", test_abort_unbox_wrong_type, 1);
}
