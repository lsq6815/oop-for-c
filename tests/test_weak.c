#include "oop/oop.h"
#include "test_harness.h"

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static int g_w9_deallocs;
static id w9_counting_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; g_w9_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static Class w9_tracked(const char *name) {
    Class c = class_create(name, Object);
    class_addMethod(c, sel("dealloc"), w9_counting_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}

static void test_weak_property_auto_nil_and_reassign(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_w9_deallocs = 0;
    Class holder = class_create("T9Holder1", Object);
    (void)class_addProperty(holder, "target", OOP_PROP_WEAK);
    Class tracked = w9_tracked("T9Target1");
    id h = send(holder, sel("new"));
    id t1 = send(tracked, sel("new"));
    id t2 = send(tracked, sel("new"));
    send(h, sel("setTarget:"), t1);
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), t1);
    TEST_ASSERT(unbox_ullong(send(t1, sel("retainCount"))) == 1); /* weak does not retain */
    send(h, sel("setTarget:"), t1);          /* same target again: no-op */
    send(h, sel("setTarget:"), t2);          /* reassign */
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), t2);
    send(t1, sel("release"));                /* old target deallocs; weak slot already points to t2 */
    TEST_ASSERT_INT_EQ(g_w9_deallocs, 1);
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), t2);
    send(t2, sel("release"));
    TEST_ASSERT_INT_EQ(g_w9_deallocs, 2);
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), nil);
    send(h, sel("release"));
    send(pool, sel("drain"));
}

static void test_weak_holder_dealloc_unregisters(void) {
    oop_runtime_init();
    g_w9_deallocs = 0;
    Class holder = class_create("T9Holder2", Object);
    (void)class_addProperty(holder, "target", OOP_PROP_WEAK);
    Class tracked = w9_tracked("T9Target2");
    id h = send(holder, sel("new"));
    id t = send(tracked, sel("new"));
    send(h, sel("setTarget:"), t);
    send(h, sel("release"));                 /* holder dealloc must unlink from t */
    send(t, sel("release"));                 /* target dealloc must not touch freed link */
    TEST_ASSERT_INT_EQ(g_w9_deallocs, 1);
    /* target's list must still be usable: link a fresh holder and target */
    id h2 = send(holder, sel("new"));
    id t2 = send(tracked, sel("new"));
    send(h2, sel("setTarget:"), t2);
    send(h2, sel("release"));
    send(t2, sel("release"));
    TEST_ASSERT_INT_EQ(g_w9_deallocs, 2);
}

static void test_weak_to_immortal_and_clear(void) {
    oop_runtime_init();
    Class holder = class_create("T9Holder3", Object);
    (void)class_addProperty(holder, "target", OOP_PROP_WEAK);
    id h = send(holder, sel("new"));
    send(h, sel("setTarget:"), Object);      /* class object: immortal */
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), Object);
    send(h, sel("setTarget:"), Object);      /* same immortal target: no-op */
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), Object);
    send(h, sel("setTarget:"), nil);
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), nil);
    send(h, sel("setTarget:"), nil);         /* nil == nil: no-op */
    send(h, sel("release"));
    /* holder dealloc while pointing at an immortal target must unlink cleanly */
    id h2 = send(holder, sel("new"));
    send(h2, sel("setTarget:"), Object);
    send(h2, sel("release"));
    /* Object must still be intact after its weak list entry was removed. */
    TEST_ASSERT_PTR_EQ(send(Object, sel("class")), Object);
}

static void test_weak_multiple_holders_zeroed(void) {
    oop_runtime_init();
    g_w9_deallocs = 0;
    Class holder = class_create("T9Holder4", Object);
    (void)class_addProperty(holder, "target", OOP_PROP_WEAK);
    Class tracked = w9_tracked("T9Target4");
    id h1 = send(holder, sel("new"));
    id h2 = send(holder, sel("new"));
    id h3 = send(holder, sel("new"));
    id t = send(tracked, sel("new"));
    send(h1, sel("setTarget:"), t);
    send(h2, sel("setTarget:"), t);
    send(h3, sel("setTarget:"), t);
    send(t, sel("release"));
    TEST_ASSERT_INT_EQ(g_w9_deallocs, 1);
    TEST_ASSERT_PTR_EQ(send(h1, sel("target")), nil);
    TEST_ASSERT_PTR_EQ(send(h2, sel("target")), nil);
    TEST_ASSERT_PTR_EQ(send(h3, sel("target")), nil);
    /* Each holder still owns a nil-targeted link; release frees it. */
    send(h1, sel("release"));
    send(h2, sel("release"));
    send(h3, sel("release"));
}

static void test_weak_reassign_after_target_dealloc(void) {
    oop_runtime_init();
    g_w9_deallocs = 0;
    Class holder = class_create("T9Holder5", Object);
    (void)class_addProperty(holder, "target", OOP_PROP_WEAK);
    Class tracked = w9_tracked("T9Target5");
    id h = send(holder, sel("new"));
    id t1 = send(tracked, sel("new"));
    send(h, sel("setTarget:"), t1);
    send(t1, sel("release"));
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), nil);
    id t2 = send(tracked, sel("new"));
    send(h, sel("setTarget:"), t2);          /* replace stale nil link */
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), t2);
    send(h, sel("setTarget:"), nil);         /* clear live link */
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), nil);
    send(t2, sel("release"));
    send(h, sel("release"));
    TEST_ASSERT_INT_EQ(g_w9_deallocs, 2);
}

void oop_register_weak_tests(void) {
    oop_test_add("weak_property_auto_nil_and_reassign", test_weak_property_auto_nil_and_reassign, 0);
    oop_test_add("weak_holder_dealloc_unregisters", test_weak_holder_dealloc_unregisters, 0);
    oop_test_add("weak_to_immortal_and_clear", test_weak_to_immortal_and_clear, 0);
    oop_test_add("weak_multiple_holders_zeroed", test_weak_multiple_holders_zeroed, 0);
    oop_test_add("weak_reassign_after_target_dealloc", test_weak_reassign_after_target_dealloc, 0);
}
