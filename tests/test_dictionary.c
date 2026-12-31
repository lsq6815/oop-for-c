#include "oop/oop.h"
#include "test_harness.h"
#include <stdio.h>
#include <string.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static int g_d11_deallocs;
static id d11_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; g_d11_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static Class d11_tracked(const char *name) {
    Class c = class_create(name, Object);
    class_addMethod(c, sel("dealloc"), d11_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}
static int g_d11_cycle_value_deallocs;
static int g_d11_cycle_dict_deallocs;
static id d11_cycle_value_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    g_d11_cycle_value_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static id d11_cycle_dict_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    g_d11_cycle_dict_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static Class d11_cycle_dict_class(const char *name) {
    Class c = class_create(name, Dictionary);
    class_addMethod(c, sel("dealloc"), d11_cycle_dict_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}
static Class d11_cycle_value_class(const char *name) {
    Class c = class_create(name, Object);
    class_addProperty(c, "owner", OOP_PROP_STRONG);
    class_addMethod(c, sel("dealloc"), d11_cycle_value_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}
static id g_d11_reentrant_dict;
static id g_d11_reentrant_key;
static id g_d11_reentrant_value;
static int g_d11_reentrant_deallocs;
static id d11_reentrant_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    g_d11_reentrant_deallocs++;
    if (g_d11_reentrant_dict != nil) {
        (void)send(g_d11_reentrant_dict, sel("setObject:forKey:"),
                   g_d11_reentrant_value, g_d11_reentrant_key);
    }
    return sendSuper(self, _cmd, sel("dealloc"));
}
static void dset(id d, id v, id k) { (void)send(d, sel("setObject:forKey:"), v, k); }
static id dget(id d, id k) { return send(d, sel("objectForKey:"), k); }
static unsigned long long dcount(id d) { return unbox_ullong(send(d, sel("count"))); }
static id skey(const char *s) { return string_from_cstr(s); }

static void test_dictionary_basic_and_key_copy_isolation(void) {
    oop_runtime_init();
    id pool = make_pool();
    id d = send(Dictionary, sel("new"));
    id k = skey("key"); id v = box_int(7);
    dset(d, v, k);
    send(k, sel("release")); send(v, sel("release"));
    TEST_ASSERT_INT_EQ(dcount(d), 1);
    id kk = skey("key");
    TEST_ASSERT_PTR_EQ(dget(d, kk), v);       /* equal key object finds stored value */
    send(kk, sel("release"));
    id keys = send(d, sel("allKeys"));        /* +0 autoreleased Array */
    TEST_ASSERT_INT_EQ(unbox_ullong(send(keys, sel("count"))), 1);
    id idx = box_int(0);
    id storedKey = send(keys, sel("objectAtIndex:"), idx);
    send(idx, sel("release"));
    TEST_ASSERT(strcmp(string_cstr(storedKey), "key") == 0);
    send(d, sel("release"));
    send(pool, sel("drain"));
}
static void test_dictionary_key_copy_isolates_mutation(void) {
    oop_runtime_init();
    id pool = make_pool();
    id d = send(Dictionary, sel("new"));
    id k = skey("key"); id v = box_int(8);
    dset(d, v, k); send(v, sel("release"));
    id bang = skey("!");
    send(k, sel("appendString:"), bang); send(bang, sel("release")); /* caller's key becomes "key!" */
    id k1 = skey("key"); id k2 = skey("key!");
    TEST_ASSERT_PTR_EQ(dget(d, k1), v);
    TEST_ASSERT_PTR_EQ(dget(d, k2), nil);
    send(k1, sel("release")); send(k2, sel("release"));
    send(d, sel("removeObjectForKey:"), k);   /* "key!" is not a stored key -> no-op */
    TEST_ASSERT_INT_EQ(dcount(d), 1);
    send(k, sel("release")); send(d, sel("release"));
    send(pool, sel("drain"));
}
static void test_dictionary_same_value_set_twice_and_remove(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_d11_deallocs = 0;
    Class tracked = d11_tracked("T11Tracked");
    id d = send(Dictionary, sel("new"));
    id k = skey("k"); id v = send(tracked, sel("new"));
    dset(d, v, k); dset(d, v, k);             /* same value object, same key */
    TEST_ASSERT_INT_EQ(g_d11_deallocs, 0);
    TEST_ASSERT_PTR_EQ(dget(d, k), v);
    send(v, sel("release"));                  /* dict holds its own retain */
    TEST_ASSERT_INT_EQ(g_d11_deallocs, 0);
    send(k, sel("release"));                  /* dict holds a private copy of key */
    id q = skey("k");
    send(d, sel("removeObjectForKey:"), q);
    send(q, sel("release"));
    TEST_ASSERT_INT_EQ(g_d11_deallocs, 1);
    TEST_ASSERT_INT_EQ(dcount(d), 0);
    send(d, sel("release"));
    send(pool, sel("drain"));
}
static void test_dictionary_equality_hash_copy_null_and_number_keys(void) {
    oop_runtime_init();
    id pool = make_pool();
    id d1 = send(Dictionary, sel("new")); id d2 = send(Dictionary, sel("new"));
    id va = box_int(1); id vb = box_int(2);
    id k1 = skey("a"); id k2 = skey("b");
    dset(d1, va, k1); dset(d1, vb, k2);
    dset(d2, vb, k2); dset(d2, va, k1);       /* different insertion order */
    TEST_ASSERT(unbox_bool(send(d1, sel("isEqual:"), d2)));
    TEST_ASSERT(unbox_ullong(send(d1, sel("hash"))) == unbox_ullong(send(d2, sel("hash"))));
    id c = send(d1, sel("copy"));
    id vc = box_int(3); id k3 = skey("c");
    dset(d1, vc, k3);
    TEST_ASSERT_INT_EQ(dcount(c), 2);
    TEST_ASSERT_INT_EQ(dcount(d1), 3);
    TEST_ASSERT(!unbox_bool(send(d1, sel("isEqual:"), d2)));
    dset(c, null_object(), k3);               /* Null stores nil value inside container */
    TEST_ASSERT_PTR_EQ(dget(c, k3), null_object());
    id nk1 = box_int(99); id nk2 = box_int(99);
    dset(d1, va, nk1);
    TEST_ASSERT_PTR_EQ(dget(d1, nk2), va);
    send(nk1, sel("release")); send(nk2, sel("release"));
    send(d1, sel("removeObjectForKey:"), k3);
    send(c, sel("release")); send(d1, sel("release")); send(d2, sel("release"));
    send(va, sel("release")); send(vb, sel("release")); send(vc, sel("release"));
    send(k1, sel("release")); send(k2, sel("release")); send(k3, sel("release"));
    send(pool, sel("drain"));
}
static void test_dictionary_growth_delete_reinsert(void) {
    /* 插入 k0..k99；逐个查询；删除 k0..k49；重新插入 k0..k49 为 1000+i；再查询全部 100 个；
       全程用独立生成的 String 键与 box_int 值，用完释放自己那份 +1。 */
    oop_runtime_init();
    id pool = make_pool();
    id d = send(Dictionary, sel("new"));
    char buf[32];
    for (int i = 0; i < 100; i++) {
        snprintf(buf, sizeof buf, "k%d", i);
        id k = skey(buf); id v = box_int(i); dset(d, v, k); send(k, sel("release")); send(v, sel("release"));
    }
    TEST_ASSERT_INT_EQ(dcount(d), 100);
    for (int i = 0; i < 100; i++) {
        snprintf(buf, sizeof buf, "k%d", i);
        id k = skey(buf); id got = dget(d, k); send(k, sel("release"));
        TEST_ASSERT(got != nil); TEST_ASSERT_INT_EQ(unbox_int(got), i);
    }
    for (int i = 0; i < 50; i++) {
        snprintf(buf, sizeof buf, "k%d", i);
        id k = skey(buf); send(d, sel("removeObjectForKey:"), k); send(k, sel("release"));
    }
    TEST_ASSERT_INT_EQ(dcount(d), 50);
    for (int i = 0; i < 50; i++) {
        snprintf(buf, sizeof buf, "k%d", i);
        id k = skey(buf); id v = box_int(1000 + i); dset(d, v, k); send(k, sel("release")); send(v, sel("release"));
    }
    TEST_ASSERT_INT_EQ(dcount(d), 100);
    for (int i = 0; i < 100; i++) {
        snprintf(buf, sizeof buf, "k%d", i);
        id k = skey(buf); id got = dget(d, k); send(k, sel("release"));
        TEST_ASSERT(got != nil); TEST_ASSERT_INT_EQ(unbox_int(got), i < 50 ? 1000 + i : i);
    }
    send(d, sel("release"));
    send(pool, sel("drain"));
}
static void test_dictionary_remove_all_breaks_retain_cycle(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class dict_class = d11_cycle_dict_class("T11CycleDictionary");
    Class value_class = d11_cycle_value_class("T11CycleValue");

    /* Caller drops every own reference; only the cycle keeps both objects alive. */
    g_d11_cycle_value_deallocs = 0;
    g_d11_cycle_dict_deallocs = 0;
    id d = send(dict_class, sel("new"));
    id v = send(value_class, sel("new"));
    send(v, sel("setOwner:"), d);             /* value -> dictionary strong */
    id k = skey("k");
    dset(d, v, k);
    send(k, sel("release"));                  /* dictionary holds a private key copy */
    send(v, sel("release"));                  /* drop caller's +1 on value */
    send(d, sel("release"));                  /* drop caller's +1 on dictionary */
    TEST_ASSERT_INT_EQ(g_d11_cycle_value_deallocs, 0);
    TEST_ASSERT_INT_EQ(g_d11_cycle_dict_deallocs, 0);
    send(d, sel("removeAllObjects"));         /* breaks the cycle; both deallocate */
    TEST_ASSERT_INT_EQ(g_d11_cycle_value_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_d11_cycle_dict_deallocs, 1);

    /* With a caller reference kept, removeAllObjects breaks the cycle and leaves
       the dictionary alive and empty so the caller can release it cleanly. */
    g_d11_cycle_value_deallocs = 0;
    g_d11_cycle_dict_deallocs = 0;
    d = send(dict_class, sel("new"));
    v = send(value_class, sel("new"));
    send(v, sel("setOwner:"), d);
    k = skey("k");
    dset(d, v, k);
    send(k, sel("release"));
    send(v, sel("release"));
    send(d, sel("removeAllObjects"));
    TEST_ASSERT_INT_EQ(g_d11_cycle_value_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_d11_cycle_dict_deallocs, 0);
    TEST_ASSERT_INT_EQ(dcount(d), 0);
    send(d, sel("release"));
    TEST_ASSERT_INT_EQ(g_d11_cycle_dict_deallocs, 1);
    send(pool, sel("drain"));
}
static void test_dictionary_remove_all_reentrant_insert(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_d11_reentrant_dict = nil;
    g_d11_reentrant_key = nil;
    g_d11_reentrant_value = nil;
    g_d11_reentrant_deallocs = 0;
    Class reentrant = class_create("T11ReentrantValue", Object);
    class_addMethod(reentrant, sel("dealloc"), d11_reentrant_dealloc, OOP_OWNERSHIP_AUTO);
    id d = send(Dictionary, sel("new"));
    id old_key = skey("old");
    id old_value = send(reentrant, sel("new"));
    dset(d, old_value, old_key);
    send(old_key, sel("release"));
    send(old_value, sel("release"));
    id new_key = skey("new");
    id new_value = box_int(9);
    g_d11_reentrant_dict = d;
    g_d11_reentrant_key = new_key;
    g_d11_reentrant_value = new_value;
    send(d, sel("removeAllObjects"));
    TEST_ASSERT_INT_EQ(g_d11_reentrant_deallocs, 1);
    TEST_ASSERT_INT_EQ(dcount(d), 1);
    TEST_ASSERT_PTR_EQ(dget(d, new_key), new_value);
    g_d11_reentrant_dict = nil;
    g_d11_reentrant_key = nil;
    g_d11_reentrant_value = nil;
    send(new_key, sel("release"));
    send(new_value, sel("release"));
    send(d, sel("release"));
    send(pool, sel("drain"));
}
static void test_abort_dictionary_nil_value(void) {
    oop_runtime_init();
    id d = send(Dictionary, sel("new")); id k = skey("k");
    (void)send(d, sel("setObject:forKey:"), nil, k);
}
static void test_abort_dictionary_nil_key(void) {
    oop_runtime_init();
    id d = send(Dictionary, sel("new")); id v = box_int(1);
    (void)send(d, sel("setObject:forKey:"), v, nil);
}

void oop_register_dictionary_tests(void) {
    oop_test_add("dictionary_basic_and_key_copy_isolation", test_dictionary_basic_and_key_copy_isolation, 0);
    oop_test_add("dictionary_key_copy_isolates_mutation", test_dictionary_key_copy_isolates_mutation, 0);
    oop_test_add("dictionary_same_value_set_twice_and_remove", test_dictionary_same_value_set_twice_and_remove, 0);
    oop_test_add("dictionary_equality_hash_copy_null_and_number_keys", test_dictionary_equality_hash_copy_null_and_number_keys, 0);
    oop_test_add("dictionary_growth_delete_reinsert", test_dictionary_growth_delete_reinsert, 0);
    oop_test_add("dictionary_remove_all_breaks_retain_cycle",
                 test_dictionary_remove_all_breaks_retain_cycle, 0);
    oop_test_add("dictionary_remove_all_reentrant_insert",
                 test_dictionary_remove_all_reentrant_insert, 0);
    oop_test_add("abort_dictionary_nil_value", test_abort_dictionary_nil_value, 1);
    oop_test_add("abort_dictionary_nil_key", test_abort_dictionary_nil_key, 1);
}
