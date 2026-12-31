#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static int g_a10_deallocs;
static id a10_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; g_a10_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static Class a10_tracked(const char *name) {
    Class c = class_create(name, Object);
    class_addMethod(c, sel("dealloc"), a10_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}
static int g_a10_cycle_elem_deallocs;
static int g_a10_cycle_array_deallocs;
static id a10_cycle_elem_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    g_a10_cycle_elem_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static id a10_cycle_array_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    g_a10_cycle_array_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static Class a10_cycle_array_class(const char *name) {
    Class c = class_create(name, Array);
    class_addMethod(c, sel("dealloc"), a10_cycle_array_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}
static Class a10_cycle_elem_class(const char *name) {
    Class c = class_create(name, Object);
    class_addProperty(c, "owner", OOP_PROP_STRONG);
    class_addMethod(c, sel("dealloc"), a10_cycle_elem_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}
static id g_a10_reentrant_array;
static int g_a10_reentrant_deallocs;
static id a10_reentrant_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    g_a10_reentrant_deallocs++;
    if (g_a10_reentrant_array != nil) {
        (void)send(g_a10_reentrant_array, sel("removeAllObjects"));
    }
    return sendSuper(self, _cmd, sel("dealloc"));
}
static unsigned long long arr_count(id a) { return unbox_ullong(send(a, sel("count"))); }
static id arr_at(id a, int i) {
    id idx = box_int(i); id v = send(a, sel("objectAtIndex:"), idx); send(idx, sel("release")); return v;
}
static int arr_eq(id a, id b) { return unbox_bool(send(a, sel("isEqual:"), b)); }
static unsigned long long arr_hash(id a) { return unbox_ullong(send(a, sel("hash"))); }

static void test_array_add_replace_remove_retain(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_a10_deallocs = 0;
    Class tracked = a10_tracked("T10Tracked");
    id a = send(Array, sel("new"));
    TEST_ASSERT_INT_EQ(arr_count(a), 0);
    id t = send(tracked, sel("new"));
    send(a, sel("addObject:"), t);
    TEST_ASSERT_INT_EQ(arr_count(a), 1);
    TEST_ASSERT_PTR_EQ(arr_at(a, 0), t);
    send(t, sel("release"));                  /* array still holds t */
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 0);
    id idx = box_int(0);
    id t2 = send(tracked, sel("new"));
    send(a, sel("replaceObjectAtIndex:withObject:"), idx, t2);
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 1);    /* old t released */
    TEST_ASSERT_PTR_EQ(arr_at(a, 0), t2);
    send(t2, sel("release"));                 /* caller's +1 gone; array is sole owner of t2 */
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 1);
    send(a, sel("replaceObjectAtIndex:withObject:"), idx, t2); /* same element: must retain before release */
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 1);
    TEST_ASSERT_PTR_EQ(arr_at(a, 0), t2);
    send(a, sel("removeObjectAtIndex:"), idx);
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 2);
    TEST_ASSERT_INT_EQ(arr_count(a), 0);
    send(idx, sel("release"));
    send(a, sel("release"));
    id b = send(Array, sel("new"));
    send(b, sel("addObject:"), null_object()); /* Null boxes nil for containers */
    TEST_ASSERT_PTR_EQ(arr_at(b, 0), null_object());
    send(b, sel("release"));
    send(pool, sel("drain"));
}
static void test_array_contains_equality_hash_copy(void) {
    oop_runtime_init();
    id pool = make_pool();
    id s1 = string_from_cstr("alpha"); id s2 = string_from_cstr("beta");
    id s3 = string_from_cstr("alpha"); id s4 = string_from_cstr("gamma");
    id a = send(Array, sel("new")); id b = send(Array, sel("new"));
    send(a, sel("addObject:"), s1); send(a, sel("addObject:"), s2);
    send(b, sel("addObject:"), s3); send(b, sel("addObject:"), s2);
    TEST_ASSERT(strcmp(string_cstr(send(a, sel("description"))), "[alpha, beta]") == 0);
    TEST_ASSERT(unbox_bool(send(a, sel("containsObject:"), s3)));
    TEST_ASSERT(!unbox_bool(send(a, sel("containsObject:"), s4)));
    TEST_ASSERT(arr_eq(a, b));
    TEST_ASSERT(arr_hash(a) == arr_hash(b));
    id c = send(a, sel("copy"));              /* +1 */
    send(a, sel("addObject:"), s4);
    TEST_ASSERT_INT_EQ(arr_count(c), 2);
    TEST_ASSERT_INT_EQ(arr_count(a), 3);
    TEST_ASSERT(!arr_eq(a, b));
    TEST_ASSERT(strcmp(string_cstr(send(a, sel("description"))),
                       "[alpha, beta, gamma]") == 0);
    send(c, sel("release")); send(a, sel("release")); send(b, sel("release"));
    send(s1, sel("release")); send(s2, sel("release")); send(s3, sel("release")); send(s4, sel("release"));
    send(pool, sel("drain"));
}
static void test_array_growth_and_remove_all(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_a10_deallocs = 0;
    Class tracked = a10_tracked("T10TrackedGrow");
    id a = send(Array, sel("new"));
    id keep[100];
    for (int i = 0; i < 100; i++) {
        keep[i] = send(tracked, sel("new"));
        send(a, sel("addObject:"), keep[i]);
    }
    TEST_ASSERT_INT_EQ(arr_count(a), 100);
    for (int i = 0; i < 100; i++) TEST_ASSERT_PTR_EQ(arr_at(a, i), keep[i]);
    send(a, sel("removeAllObjects"));
    TEST_ASSERT_INT_EQ(arr_count(a), 0);
    /* Plan erratum: each keep[i] is +1 from new and +1 retained by the array (refcount 2).
       Releasing the array's 100 refs leaves the caller's +1, so nothing is deallocated yet;
       the objects are deallocated only when the caller releases keep[]. */
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 0);    /* array released its refs; caller's +1 keeps them alive */
    for (int i = 0; i < 100; i++) send(keep[i], sel("release"));
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 100);
    send(a, sel("release"));
    send(pool, sel("drain"));
}
static void test_array_remove_all_breaks_retain_cycle(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class array_class = a10_cycle_array_class("T10CycleArray");
    Class elem_class = a10_cycle_elem_class("T10CycleElem");

    /* Caller drops every own reference; only the cycle keeps both objects alive. */
    g_a10_cycle_elem_deallocs = 0;
    g_a10_cycle_array_deallocs = 0;
    id a = send(array_class, sel("new"));
    id e = send(elem_class, sel("new"));
    send(e, sel("setOwner:"), a);             /* element -> array strong */
    send(a, sel("addObject:"), e);            /* array -> element strong */
    send(e, sel("release"));                  /* drop caller's +1 on element */
    send(a, sel("release"));                  /* drop caller's +1 on array */
    TEST_ASSERT_INT_EQ(g_a10_cycle_elem_deallocs, 0);
    TEST_ASSERT_INT_EQ(g_a10_cycle_array_deallocs, 0);
    send(a, sel("removeAllObjects"));         /* breaks the cycle; both deallocate */
    TEST_ASSERT_INT_EQ(g_a10_cycle_elem_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_a10_cycle_array_deallocs, 1);

    /* With a caller reference kept, removeAllObjects breaks the cycle and leaves
       the array alive and empty so the caller can release it cleanly. */
    g_a10_cycle_elem_deallocs = 0;
    g_a10_cycle_array_deallocs = 0;
    a = send(array_class, sel("new"));
    e = send(elem_class, sel("new"));
    send(e, sel("setOwner:"), a);
    send(a, sel("addObject:"), e);
    send(e, sel("release"));
    send(a, sel("removeAllObjects"));
    TEST_ASSERT_INT_EQ(g_a10_cycle_elem_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_a10_cycle_array_deallocs, 0);
    TEST_ASSERT_INT_EQ(arr_count(a), 0);
    send(a, sel("release"));
    TEST_ASSERT_INT_EQ(g_a10_cycle_array_deallocs, 1);
    send(pool, sel("drain"));
}
static void test_array_remove_all_reentrant_dealloc(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_a10_reentrant_array = nil;
    g_a10_reentrant_deallocs = 0;
    Class reentrant = class_create("T10ReentrantElem", Object);
    class_addMethod(reentrant, sel("dealloc"), a10_reentrant_dealloc, OOP_OWNERSHIP_AUTO);
    id a = send(Array, sel("new"));
    id e1 = send(reentrant, sel("new"));
    id e2 = send(reentrant, sel("new"));
    send(a, sel("addObject:"), e1);
    send(a, sel("addObject:"), e2);
    send(e1, sel("release"));
    send(e2, sel("release"));
    g_a10_reentrant_array = a;                /* non-owning pointer used for reentry */
    send(a, sel("removeAllObjects"));
    TEST_ASSERT_INT_EQ(g_a10_reentrant_deallocs, 2);
    TEST_ASSERT_INT_EQ(arr_count(a), 0);
    g_a10_reentrant_array = nil;
    send(a, sel("release"));
    send(pool, sel("drain"));
}
static id g_a10_reentrant_other;
static id a10_reentrant_eq(id self, Method _cmd, const id *args, size_t argc) {
    (void)self; (void)_cmd; (void)args; (void)argc;
    if (g_a10_reentrant_other != nil) {
        (void)send(g_a10_reentrant_other, sel("removeAllObjects"));
    }
    id r = box_int(1);
    send(r, sel("autorelease"));
    return r;
}
static void test_array_is_equal_reentrant_remove_all(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_a10_reentrant_other = nil;
    Class elem = class_create("T10ReentrantEqElem", Object);
    class_addMethod(elem, sel("isEqual:"), a10_reentrant_eq, OOP_OWNERSHIP_AUTO);
    id a = send(Array, sel("new"));
    id b = send(Array, sel("new"));
    id a1 = send(elem, sel("new")); id a2 = send(elem, sel("new"));
    id b1 = send(elem, sel("new")); id b2 = send(elem, sel("new"));
    send(a, sel("addObject:"), a1); send(a, sel("addObject:"), a2);
    send(b, sel("addObject:"), b1); send(b, sel("addObject:"), b2);
    send(a1, sel("release")); send(a2, sel("release"));
    send(b1, sel("release")); send(b2, sel("release"));
    g_a10_reentrant_other = b;                /* isEqual: clears b during comparison */
    TEST_ASSERT(arr_eq(a, b));
    TEST_ASSERT_INT_EQ(arr_count(b), 0);
    TEST_ASSERT_INT_EQ(arr_count(a), 2);
    g_a10_reentrant_other = nil;
    send(a, sel("release")); send(b, sel("release"));
    send(pool, sel("drain"));
}
static id a10_reentrant_hash(id self, Method _cmd, const id *args, size_t argc) {
    (void)self; (void)_cmd; (void)args; (void)argc;
    if (g_a10_reentrant_other != nil) {
        (void)send(g_a10_reentrant_other, sel("removeAllObjects"));
    }
    id r = box_int(42);
    send(r, sel("autorelease"));
    return r;
}
static void test_array_hash_contains_reentrant_remove_all(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_a10_reentrant_other = nil;
    Class elem = class_create("T10ReentrantHashElem", Object);
    class_addMethod(elem, sel("isEqual:"), a10_reentrant_eq, OOP_OWNERSHIP_AUTO);
    class_addMethod(elem, sel("hash"), a10_reentrant_hash, OOP_OWNERSHIP_AUTO);
    id a = send(Array, sel("new"));
    id e1 = send(elem, sel("new")); id e2 = send(elem, sel("new"));
    send(a, sel("addObject:"), e1); send(a, sel("addObject:"), e2);
    send(e1, sel("release")); send(e2, sel("release"));
    g_a10_reentrant_other = a;                /* isEqual: clears a mid-search */
    TEST_ASSERT(unbox_bool(send(a, sel("containsObject:"), e1)));
    TEST_ASSERT_INT_EQ(arr_count(a), 0);
    id b = send(Array, sel("new"));
    id e3 = send(elem, sel("new")); id e4 = send(elem, sel("new"));
    send(b, sel("addObject:"), e3); send(b, sel("addObject:"), e4);
    send(e3, sel("release")); send(e4, sel("release"));
    g_a10_reentrant_other = b;                /* hash clears b mid-iteration */
    (void)arr_hash(b);
    TEST_ASSERT_INT_EQ(arr_count(b), 0);
    g_a10_reentrant_other = nil;
    send(a, sel("release")); send(b, sel("release"));
    send(pool, sel("drain"));
}
static id g_a10_desc_owner;
static id a10_reentrant_desc(id self, Method _cmd, const id *args, size_t argc) {
    (void)self; (void)_cmd; (void)args; (void)argc;
    if (g_a10_desc_owner != nil) {
        (void)send(g_a10_desc_owner, sel("removeAllObjects"));
    }
    id s = send(send(String, sel("alloc")), sel("init"));
    id marker = string_from_cstr("E");
    send(s, sel("appendString:"), marker);
    send(marker, sel("release"));
    send(s, sel("autorelease"));
    return s;
}
static void test_array_description_reentrant_remove_all(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_a10_desc_owner = nil;
    Class elem = class_create("T10ReentrantDescElem", Object);
    class_addMethod(elem, sel("description"), a10_reentrant_desc, OOP_OWNERSHIP_AUTO);
    id arr = send(Array, sel("new"));
    for (int i = 0; i < 2; i++) {
        id e = send(elem, sel("new"));
        send(arr, sel("addObject:"), e);
        send(e, sel("release"));
    }
    g_a10_desc_owner = arr;                   /* description clears arr during iteration */
    id desc = send(arr, sel("description"));
    TEST_ASSERT(desc != nil);
    TEST_ASSERT(strcmp(string_cstr(desc), "[E, E]") == 0);
    TEST_ASSERT_INT_EQ(arr_count(arr), 0);
    g_a10_desc_owner = nil;
    send(arr, sel("release"));
    send(pool, sel("drain"));
}
static void test_abort_array_out_of_bounds(void) {
    oop_runtime_init();
    id a = send(Array, sel("new"));
    id idx = box_int(0);
    (void)send(a, sel("objectAtIndex:"), idx);
}
static void test_abort_array_add_nil(void) {
    oop_runtime_init();
    id a = send(Array, sel("new"));
    (void)send(a, sel("addObject:"), nil);
}

void oop_register_array_tests(void) {
    oop_test_add("array_add_replace_remove_retain", test_array_add_replace_remove_retain, 0);
    oop_test_add("array_contains_equality_hash_copy", test_array_contains_equality_hash_copy, 0);
    oop_test_add("array_growth_and_remove_all", test_array_growth_and_remove_all, 0);
    oop_test_add("array_remove_all_breaks_retain_cycle",
                 test_array_remove_all_breaks_retain_cycle, 0);
    oop_test_add("array_remove_all_reentrant_dealloc",
                 test_array_remove_all_reentrant_dealloc, 0);
    oop_test_add("array_is_equal_reentrant_remove_all",
                 test_array_is_equal_reentrant_remove_all, 0);
    oop_test_add("array_hash_contains_reentrant_remove_all",
                 test_array_hash_contains_reentrant_remove_all, 0);
    oop_test_add("array_description_reentrant_remove_all",
                 test_array_description_reentrant_remove_all, 0);
    oop_test_add("abort_array_out_of_bounds", test_abort_array_out_of_bounds, 1);
    oop_test_add("abort_array_add_nil", test_abort_array_add_nil, 1);
}
