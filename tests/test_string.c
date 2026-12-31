#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}
static unsigned long long str_len(id s) {
    return unbox_ullong(send(s, sel("length")));
}
static long long byte_at(id s, int i) {
    id idx = box_int(i);
    id r = send(s, sel("byteAt:"), idx);
    long long v = unbox_int(r);
    send(idx, sel("release"));
    return v;
}
static int str_eq(id a, id b) {
    return unbox_bool(send(a, sel("isEqual:"), b));
}
static unsigned long long str_hash(id s) {
    return unbox_ullong(send(s, sel("hash")));
}

static void test_string_create_length_bytes(void) {
    oop_runtime_init();
    id pool = make_pool();
    id s = string_from_cstr("hello");
    TEST_ASSERT_INT_EQ(str_len(s), 5);
    TEST_ASSERT(strcmp(string_cstr(s), "hello") == 0);
    id empty = send(String, sel("new"));
    TEST_ASSERT_INT_EQ(str_len(empty), 0);
    TEST_ASSERT(strcmp(string_cstr(empty), "") == 0);
    id raw = string_from_bytes("a\0b", 3);
    TEST_ASSERT_INT_EQ(str_len(raw), 3);
    TEST_ASSERT_INT_EQ(byte_at(raw, 0), 'a');
    TEST_ASSERT_INT_EQ(byte_at(raw, 1), 0);
    TEST_ASSERT_INT_EQ(byte_at(raw, 2), 'b');
    TEST_ASSERT(strcmp(string_cstr(raw), "a") == 0);
    id cn = string_from_cstr("\xE4\xBD\xA0\xE5\xA5\xBD"); /* 你好 UTF-8 */
    TEST_ASSERT_INT_EQ(str_len(cn), 6);
    TEST_ASSERT_INT_EQ(byte_at(cn, 0), 0xE4);
    TEST_ASSERT_INT_EQ(byte_at(cn, 5), 0xBD);
    send(s, sel("release"));
    send(empty, sel("release"));
    send(raw, sel("release"));
    send(cn, sel("release"));
    send(pool, sel("drain"));
}
static void test_string_append_growth_and_self_append(void) {
    oop_runtime_init();
    id pool = make_pool();
    id s = string_from_cstr("ab");
    id t = string_from_cstr("cd");
    send(s, sel("appendString:"), t);
    TEST_ASSERT(strcmp(string_cstr(s), "abcd") == 0);
    send(t, sel("release"));
    id digits = string_from_cstr("0123456789");
    for (int i = 0; i < 3; i++)
        send(digits, sel("appendString:"), digits); /* self append + realloc */
    TEST_ASSERT_INT_EQ(str_len(digits), 80);
    id expected = string_from_cstr(
        "01234567890123456789012345678901234567890123456789012345678901234567890123456789");
    TEST_ASSERT(str_eq(digits, expected));
    TEST_ASSERT(str_hash(digits) == str_hash(expected));
    send(digits, sel("release"));
    send(expected, sel("release"));
    send(s, sel("release"));
    send(pool, sel("drain"));
}
static void test_string_equality_hash_copy(void) {
    oop_runtime_init();
    id pool = make_pool();
    id a = string_from_cstr("abc");
    id b = string_from_cstr("abc");
    id c = string_from_cstr("abd");
    TEST_ASSERT(str_eq(a, b));
    TEST_ASSERT(!str_eq(a, c));
    TEST_ASSERT(str_hash(a) == str_hash(b));
    TEST_ASSERT(str_hash(a) != str_hash(c));
    id one = box_int(1);
    TEST_ASSERT(!str_eq(a, one));
    TEST_ASSERT(!str_eq(a, nil));
    send(one, sel("release"));
    id copy = send(a, sel("copy")); /* +1 */
    TEST_ASSERT(copy != a);
    TEST_ASSERT(str_eq(copy, a));
    send(a, sel("appendString:"), c); /* a becomes "abcabd" */
    TEST_ASSERT(strcmp(string_cstr(a), "abcabd") == 0);
    TEST_ASSERT(strcmp(string_cstr(copy), "abc") == 0);
    send(copy, sel("release"));
    send(a, sel("release"));
    send(b, sel("release"));
    send(c, sel("release"));
    send(pool, sel("drain"));
}
static void test_abort_string_append_nil(void) {
    oop_runtime_init();
    id s = string_from_cstr("x");
    (void)send(s, sel("appendString:"), nil);
}
static void test_abort_string_cstr_wrong_type(void) {
    oop_runtime_init();
    (void)string_cstr((id)Object);
}

void oop_register_string_tests(void) {
    oop_test_add("string_create_length_bytes", test_string_create_length_bytes, 0);
    oop_test_add("string_append_growth_and_self_append", test_string_append_growth_and_self_append,
                 0);
    oop_test_add("string_equality_hash_copy", test_string_equality_hash_copy, 0);
    oop_test_add("abort_string_append_nil", test_abort_string_append_nil, 1);
    oop_test_add("abort_string_cstr_wrong_type", test_abort_string_cstr_wrong_type, 1);
}
