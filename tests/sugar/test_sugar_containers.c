#include "test_harness.h"
#include <oop_sugar/oop_sugar.h>
#include <string.h>

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}

static size_t g_index_eval_count;
static size_t counting_index(size_t *calls) {
    (*calls)++;
    return 0;
}

static void test_upper_construct_and_init(void) {
    oop_runtime_init();
    id pool = make_pool();
    id raw_arr = OBJECT_ALLOC(Array); /* +1 */
    TEST_ASSERT(raw_arr != nil);
    TEST_ASSERT(retain_count(raw_arr) == 1);
    TEST_ASSERT_PTR_EQ(OBJECT_INIT(raw_arr), raw_arr);
    TEST_ASSERT(ARRAY_COUNT(raw_arr) == 0);
    release(raw_arr);

    id s = OBJECT_NEW(String); /* +1 */
    TEST_ASSERT(s != nil);
    TEST_ASSERT(STRING_LENGTH(s) == 0);
    release(s);

    id arr = OBJECT_NEW(Array); /* +1 */
    TEST_ASSERT(arr != nil);
    TEST_ASSERT(ARRAY_COUNT(arr) == 0);
    release(arr);
    send(pool, sel("drain"));
}

static void test_upper_array_ops_and_native_index(void) {
    oop_runtime_init();
    id pool = make_pool();
    id a = OBJECT_NEW(Array); /* +1 */
    id s0 = string_from_cstr("one");
    id s1 = string_from_cstr("two");
    id s2 = string_from_cstr("three");
    ARRAY_ADD_OBJECT(a, s0);
    ARRAY_ADD_OBJECT(a, s1);
    ARRAY_ADD_OBJECT(a, s2);
    /* Keep caller +1 refs alive so elements survive removal/replacement assertions below. */

    TEST_ASSERT(ARRAY_COUNT(a) == 3);
    TEST_ASSERT_PTR_EQ(ARRAY_OBJECT_AT_INDEX(a, 0), s0);
    TEST_ASSERT_PTR_EQ(ARRAY_OBJECT_AT_INDEX(a, 2), s2);
    TEST_ASSERT(retain_count(s0) == 2); /* caller +1 and array +1 */

    id first = ARRAY_OBJECT_AT_INDEX(a, 0);
    g_index_eval_count = 0;
    for (size_t k = 0; k < 2000; k++) {
        TEST_ASSERT_PTR_EQ(ARRAY_OBJECT_AT_INDEX(a, counting_index(&g_index_eval_count)), first);
    }
    TEST_ASSERT(g_index_eval_count == 2000);
    TEST_ASSERT(retain_count(s0) == 2);

    id replacement = string_from_cstr("TWO"); /* +1 caller-owned */
    unsigned long long old_refcount = retain_count(s1);
    unsigned long long new_refcount = retain_count(replacement);
    ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT(a, 1, replacement);
    TEST_ASSERT(retain_count(s1) == old_refcount - 1);
    TEST_ASSERT(retain_count(replacement) == new_refcount + 1);
    TEST_ASSERT_PTR_EQ(ARRAY_OBJECT_AT_INDEX(a, 1), replacement);

    TEST_ASSERT(ARRAY_CONTAINS_OBJECT(a, s1) == false);
    id lookup_one = string_from_cstr("one"); /* equal by value, distinct pointer */
    TEST_ASSERT(ARRAY_CONTAINS_OBJECT(a, lookup_one) == true);
    release(lookup_one);

    ARRAY_REMOVE_OBJECT_AT_INDEX(a, 0);
    TEST_ASSERT(ARRAY_COUNT(a) == 2);
    ARRAY_REMOVE_ALL_OBJECTS(a);
    TEST_ASSERT(ARRAY_COUNT(a) == 0);

    release(s0);
    release(s1);
    release(s2);
    release(replacement);
    release(a);
    send(pool, sel("drain"));
}

static void test_upper_dict_value_first_and_keys(void) {
    oop_runtime_init();
    id pool = make_pool();
    id d = OBJECT_NEW(Dictionary);   /* +1 */
    id key = string_from_cstr("k1"); /* +1 */
    id val = string_from_cstr("v1"); /* +1 */

    DICT_SET_OBJECT_FOR_KEY(d, val, key);
    TEST_ASSERT(DICT_COUNT(d) == 1);
    id found = DICT_OBJECT_FOR_KEY(d, key);
    TEST_ASSERT(found != nil);
    TEST_ASSERT(strcmp(string_cstr(found), "v1") == 0);
    TEST_ASSERT(DICT_OBJECT_FOR_KEY(d, val) == nil);

    /* Mutable key is privately copied on insertion. */
    id mutable_key = string_from_cstr("orig"); /* +1 */
    DICT_SET_OBJECT_FOR_KEY(d, val, mutable_key);
    id suffix = string_from_cstr("-suffix"); /* +1 */
    STRING_APPEND_STRING(mutable_key, suffix);
    release(suffix);
    id orig_probe = string_from_cstr("orig"); /* +1 */
    TEST_ASSERT_PTR_EQ(DICT_OBJECT_FOR_KEY(d, orig_probe), val);
    release(orig_probe);
    release(mutable_key);

    id keys = DICT_ALL_KEYS(d); /* +0 autoreleased Array */
    TEST_ASSERT(keys != nil);
    TEST_ASSERT(ARRAY_COUNT(keys) == DICT_COUNT(d));
    TEST_ASSERT(ARRAY_COUNT(keys) == 2);

    DICT_REMOVE_OBJECT_FOR_KEY(d, key);
    TEST_ASSERT(DICT_OBJECT_FOR_KEY(d, key) == nil);
    TEST_ASSERT(DICT_COUNT(d) == 1);
    DICT_REMOVE_ALL_OBJECTS(d);
    TEST_ASSERT(DICT_COUNT(d) == 0);

    release(key);
    release(val);
    release(d);
    send(pool, sel("drain"));
}

static void test_upper_string_length_byte_append(void) {
    oop_runtime_init();
    id pool = make_pool();
    const char raw[3] = {(char)0xFF, 'A', 0};
    id str = string_from_bytes(raw, 3); /* +1, embedded NUL byte at index 2 */
    TEST_ASSERT(STRING_LENGTH(str) == 3);

    size_t j = 0;
    TEST_ASSERT(STRING_BYTE_AT(str, j++) == 255);
    TEST_ASSERT(j == 1);
    TEST_ASSERT(STRING_BYTE_AT(str, 1) == 65);
    TEST_ASSERT(STRING_BYTE_AT(str, 2) == 0);

    g_index_eval_count = 0;
    for (size_t k = 0; k < 2000; k++) {
        (void)STRING_BYTE_AT(str, counting_index(&g_index_eval_count));
    }
    TEST_ASSERT(g_index_eval_count == 2000);
    TEST_ASSERT(STRING_LENGTH(str) == 3);

    id tail = string_from_cstr("bc"); /* +1 */
    STRING_APPEND_STRING(str, tail);
    TEST_ASSERT(STRING_LENGTH(str) == 5);
    release(tail);

    STRING_APPEND_STRING(str, str); /* self-append */
    TEST_ASSERT(STRING_LENGTH(str) == 10);

    release(str);
    send(pool, sel("drain"));
}

static void test_upper_nil_leniency_with_pool(void) {
    oop_runtime_init();
    id pool = make_pool();
    TEST_ASSERT(OBJECT_ALLOC(nil) == nil);
    TEST_ASSERT(OBJECT_NEW(nil) == nil);
    TEST_ASSERT(OBJECT_INIT(nil) == nil);
    TEST_ASSERT(ARRAY_COUNT(nil) == 0);
    TEST_ASSERT(ARRAY_OBJECT_AT_INDEX(nil, 0) == nil);
    ARRAY_ADD_OBJECT(nil, nil);
    ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT(nil, 0, nil);
    ARRAY_REMOVE_OBJECT_AT_INDEX(nil, 0);
    ARRAY_REMOVE_ALL_OBJECTS(nil);
    TEST_ASSERT(ARRAY_CONTAINS_OBJECT(nil, nil) == false);

    TEST_ASSERT(DICT_COUNT(nil) == 0);
    TEST_ASSERT(DICT_OBJECT_FOR_KEY(nil, nil) == nil);
    DICT_SET_OBJECT_FOR_KEY(nil, nil, nil);
    DICT_REMOVE_OBJECT_FOR_KEY(nil, nil);
    DICT_REMOVE_ALL_OBJECTS(nil);
    TEST_ASSERT(DICT_ALL_KEYS(nil) == nil);

    TEST_ASSERT(STRING_LENGTH(nil) == 0);
    TEST_ASSERT(STRING_BYTE_AT(nil, 0) == 0);
    STRING_APPEND_STRING(nil, nil);

    id d = OBJECT_NEW(Dictionary);
    TEST_ASSERT(DICT_OBJECT_FOR_KEY(d, nil) == nil);
    DICT_REMOVE_OBJECT_FOR_KEY(d, nil);
    release(d);
    send(pool, sel("drain"));
}

static void test_upper_nil_leniency_without_pool(void) {
    oop_runtime_init();
    /* Index macros release their temporary Number immediately, so nil receivers need no pool. */
    TEST_ASSERT(ARRAY_COUNT(nil) == 0);
    TEST_ASSERT(ARRAY_OBJECT_AT_INDEX(nil, 0) == nil);
    TEST_ASSERT(ARRAY_CONTAINS_OBJECT(nil, nil) == false);
    TEST_ASSERT(STRING_LENGTH(nil) == 0);
    TEST_ASSERT(STRING_BYTE_AT(nil, 0) == 0);
}

static void test_abort_array_index_out_of_range(void) {
    oop_runtime_init();
    id pool = make_pool();
    id a = OBJECT_NEW(Array);
    ARRAY_ADD_OBJECT(a, null());
    (void)ARRAY_OBJECT_AT_INDEX(a, 99);
    (void)pool;
}

static void test_abort_array_negative_index_wrap(void) {
    oop_runtime_init();
    id pool = make_pool();
    id a = OBJECT_NEW(Array);
    ARRAY_ADD_OBJECT(a, null());
    (void)ARRAY_OBJECT_AT_INDEX(a, -1);
    (void)pool;
}

static void test_abort_array_add_nil(void) {
    oop_runtime_init();
    id pool = make_pool();
    id a = OBJECT_NEW(Array);
    ARRAY_ADD_OBJECT(a, nil);
    (void)pool;
}

static void test_abort_string_append_non_string(void) {
    oop_runtime_init();
    id pool = make_pool();
    id s = string_from_cstr("x");
    STRING_APPEND_STRING(s, box_int(1));
    (void)pool;
}

static void test_abort_string_byte_out_of_range(void) {
    oop_runtime_init();
    id pool = make_pool();
    id s = string_from_cstr("abc");
    (void)STRING_BYTE_AT(s, 99);
    (void)pool;
}

static void test_abort_index_count_without_pool(void) {
    oop_runtime_init();
    id a = send(Array, sel("new"));
    (void)ARRAY_COUNT(a);
}

static id g_byte_at_number;

static id byte_at_borrowed_no_auto(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return g_byte_at_number; /* borrowed Number, never autoreleased */
}

static void test_upper_index_temps_released_without_pool(void) {
    oop_runtime_init();
    g_byte_at_number = box_int(77); /* +1 test fixture released before return */
    /* Deliberately NO AutoreleasePool in this test. */
    id a = send(Array, sel("new")); /* +1 */
    id e0 = box_int(10);            /* +1 caller-owned */
    id e1 = box_int(20);            /* +1 */
    id e2 = box_int(30);            /* +1 */
    send(a, sel("addObject:"), e0);
    send(a, sel("addObject:"), e1);

    /* objectAtIndex: returns borrowed element without autoreleasing. Index helper must
     * release (not autorelease) its temporary Number or this deterministically aborts. */
    TEST_ASSERT_PTR_EQ(ARRAY_OBJECT_AT_INDEX(a, 0), e0);
    ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT(a, 1, e2);
    TEST_ASSERT_PTR_EQ(ARRAY_OBJECT_AT_INDEX(a, 1), e2);
    ARRAY_REMOVE_OBJECT_AT_INDEX(a, 0);
    TEST_ASSERT_PTR_EQ(ARRAY_OBJECT_AT_INDEX(a, 0), e2);

    /* String subclass overriding byteAt: to return a borrowed Number without autoreleasing. */
    Class cls = class_create("TSugarNoPoolByteString", String);
    class_addMethod(cls, sel("byteAt:"), byte_at_borrowed_no_auto, OOP_OWNERSHIP_AUTO);
    class_finalize(cls);
    id s = send(cls, sel("new")); /* +1 */
    for (size_t i = 0; i < 1000; i++) {
        TEST_ASSERT(STRING_BYTE_AT(s, i) == 77);
    }

    release(s);
    release(e0);
    release(e1);
    release(e2);
    release(a);
    release(g_byte_at_number);
    g_byte_at_number = nil;
}

void oop_register_sugar_containers_tests(void) {
    oop_test_add("sugar_upper_construct_and_init", test_upper_construct_and_init, 0);
    oop_test_add("sugar_upper_array_ops_and_native_index", test_upper_array_ops_and_native_index,
                 0);
    oop_test_add("sugar_upper_dict_value_first_and_keys", test_upper_dict_value_first_and_keys, 0);
    oop_test_add("sugar_upper_string_length_byte_append", test_upper_string_length_byte_append, 0);
    oop_test_add("sugar_upper_nil_leniency_with_pool", test_upper_nil_leniency_with_pool, 0);
    oop_test_add("sugar_upper_nil_leniency_without_pool", test_upper_nil_leniency_without_pool, 0);
    oop_test_add("sugar_upper_index_temps_released_without_pool",
                 test_upper_index_temps_released_without_pool, 0);
    oop_test_add("sugar_upper_abort_array_index_out_of_range", test_abort_array_index_out_of_range,
                 1);
    oop_test_add("sugar_upper_abort_array_negative_index_wrap",
                 test_abort_array_negative_index_wrap, 1);
    oop_test_add("sugar_upper_abort_array_add_nil", test_abort_array_add_nil, 1);
    oop_test_add("sugar_upper_abort_string_append_non_string", test_abort_string_append_non_string,
                 1);
    oop_test_add("sugar_upper_abort_string_byte_out_of_range", test_abort_string_byte_out_of_range,
                 1);
    oop_test_add("sugar_upper_abort_index_count_without_pool", test_abort_index_count_without_pool,
                 1);
}
