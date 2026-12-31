#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static int g_mrc_deallocs;
static int g_mrc_y_deallocs;
static char g_mrc_log[32];
static int g_mrc_log_len;
static Class g_mrc_y_class;

static void log_dealloc(char c) {
    if (g_mrc_log_len < 31) {
        g_mrc_log[g_mrc_log_len++] = c;
        g_mrc_log[g_mrc_log_len] = '\0';
    }
}
static id counted_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    g_mrc_deallocs++;
    return sendSuper(self, cmd, sel("dealloc"));
}
static id log1_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    log_dealloc('1');
    return sendSuper(self, cmd, sel("dealloc"));
}
static id log2_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    log_dealloc('2');
    return sendSuper(self, cmd, sel("dealloc"));
}
static id log3_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    log_dealloc('3');
    return sendSuper(self, cmd, sel("dealloc"));
}
static id logy_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    log_dealloc('y');
    g_mrc_y_deallocs++;
    return sendSuper(self, cmd, sel("dealloc"));
}
static id logx_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    log_dealloc('x');
    id y = send(g_mrc_y_class, sel("new"));
    send(y, sel("autorelease")); /* inner pool is already popped: y must go to outer pool */
    return sendSuper(self, cmd, sel("dealloc"));
}
static id mrc_live_v1(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return self;
}
static id mrc_live_v2(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)argc;
    return args[0];
}

static void test_alloc_init_class_and_superclass(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    Class p = class_create("T3Person", Object);
    id o = send(send(p, sel("alloc")), sel("init"));
    id o2 = send(p, sel("new"));
    TEST_ASSERT(o != nil && o2 != nil);
    TEST_ASSERT_PTR_EQ(send(o, sel("class")), p);
    TEST_ASSERT_PTR_EQ(send(p, sel("class")), p);
    TEST_ASSERT_PTR_EQ(send(o, sel("superclass")), Object);
    TEST_ASSERT_PTR_EQ(send(p, sel("superclass")), Object);
    TEST_ASSERT_PTR_EQ(send(o2, sel("class")), p);
    send(o, sel("release"));
    send(o2, sel("release"));
    send(pool, sel("drain"));
}
static void test_refcount_and_custom_dealloc(void) {
    oop_runtime_init();
    g_mrc_deallocs = 0;
    Class k = class_create("T3Counted", Object);
    class_addMethod(k, sel("dealloc"), counted_dealloc, OOP_OWNERSHIP_AUTO);
    id o = send(k, sel("new"));
    TEST_ASSERT_PTR_EQ(send(o, sel("retain")), o);
    TEST_ASSERT_INT_EQ(g_mrc_deallocs, 0);
    TEST_ASSERT_PTR_EQ(send(o, sel("release")), nil);
    TEST_ASSERT_INT_EQ(g_mrc_deallocs, 0);
    TEST_ASSERT_PTR_EQ(send(o, sel("release")), nil);
    TEST_ASSERT_INT_EQ(g_mrc_deallocs, 1);
}
static void test_add_replace_method_after_finalize_with_live_instance(void) {
    oop_runtime_init();
    Class l = class_create("T3Live", Object);
    id obj = send(l, sel("new"));
    TEST_ASSERT(class_isFinalized(l));
    class_addMethod(l, sel("echo:"), mrc_live_v1, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(obj, sel("echo:"), Object), obj);
    class_replaceMethod(l, sel("echo:"), mrc_live_v2, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(obj, sel("echo:"), Object), Object);
    send(obj, sel("release"));
}
static void test_autorelease_pool_basic(void) {
    oop_runtime_init();
    g_mrc_deallocs = 0;
    Class d = class_create("T3PoolObj", Object);
    class_addMethod(d, sel("dealloc"), counted_dealloc, OOP_OWNERSHIP_AUTO);
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    id a = send(d, sel("new"));
    id b = send(d, sel("new"));
    TEST_ASSERT_PTR_EQ(send(a, sel("autorelease")), a);
    send(b, sel("autorelease"));
    TEST_ASSERT_INT_EQ(g_mrc_deallocs, 0);
    send(pool, sel("drain"));
    TEST_ASSERT_INT_EQ(g_mrc_deallocs, 2);
}
static void test_nested_pools_fifo_and_dealloc_autorelease(void) {
    oop_runtime_init();
    g_mrc_log_len = 0;
    g_mrc_log[0] = '\0';
    g_mrc_y_deallocs = 0;
    Class c1 = class_create("T3Log1", Object);
    Class c2 = class_create("T3Log2", Object);
    Class c3 = class_create("T3Log3", Object);
    Class cx = class_create("T3LogX", Object);
    class_addMethod(c1, sel("dealloc"), log1_dealloc, OOP_OWNERSHIP_AUTO);
    class_addMethod(c2, sel("dealloc"), log2_dealloc, OOP_OWNERSHIP_AUTO);
    class_addMethod(c3, sel("dealloc"), log3_dealloc, OOP_OWNERSHIP_AUTO);
    class_addMethod(cx, sel("dealloc"), logx_dealloc, OOP_OWNERSHIP_AUTO);
    g_mrc_y_class = class_create("T3LogY", Object);
    class_addMethod(g_mrc_y_class, sel("dealloc"), logy_dealloc, OOP_OWNERSHIP_AUTO);
    id outer = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    id o1 = send(c1, sel("new"));
    send(o1, sel("autorelease"));
    id inner = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    id o2 = send(c2, sel("new"));
    send(o2, sel("autorelease"));
    id o3 = send(c3, sel("new"));
    send(o3, sel("autorelease"));
    id ox = send(cx, sel("new"));
    send(ox, sel("autorelease"));
    send(inner, sel("drain"));
    TEST_ASSERT(strcmp(g_mrc_log, "23x") == 0); /* FIFO within inner pool; x's dealloc ran */
    TEST_ASSERT_INT_EQ(g_mrc_y_deallocs, 0); /* y was autoreleased into outer pool, still alive */
    send(outer, sel("drain"));
    TEST_ASSERT(strcmp(g_mrc_log, "23x1y") == 0); /* outer pool: o1 first, then y */
    TEST_ASSERT_INT_EQ(g_mrc_y_deallocs, 1);
}
static void test_immortal_class_objects(void) {
    oop_runtime_init();
    TEST_ASSERT_PTR_EQ(send(Object, sel("retain")), Object);
    TEST_ASSERT_PTR_EQ(send(Object, sel("release")), nil);
    TEST_ASSERT_PTR_EQ(send(Object, sel("class")), Object);
    TEST_ASSERT_PTR_EQ(send(Object, sel("retain")), Object);
}
static void test_abort_abstract_alloc(void) {
    oop_runtime_init();
    (void)send(Value, sel("alloc"));
}
static void test_abort_internal_alloc(void) {
    oop_runtime_init();
    (void)send(Null, sel("alloc"));
}
static void test_abort_autorelease_without_pool(void) {
    oop_runtime_init();
    id o = send(Object, sel("new"));
    (void)send(o, sel("autorelease"));
}
static void test_abort_pool_retain(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    (void)send(pool, sel("retain"));
}
static void test_abort_dealloc_immortal(void) {
    oop_runtime_init();
    (void)send((id)Object, sel("dealloc"));
}

void oop_register_object_mrc_tests(void) {
    oop_test_add("alloc_init_class_and_superclass", test_alloc_init_class_and_superclass, 0);
    oop_test_add("refcount_and_custom_dealloc", test_refcount_and_custom_dealloc, 0);
    oop_test_add("add_replace_method_after_finalize_with_live_instance",
                 test_add_replace_method_after_finalize_with_live_instance, 0);
    oop_test_add("autorelease_pool_basic", test_autorelease_pool_basic, 0);
    oop_test_add("nested_pools_fifo_and_dealloc_autorelease",
                 test_nested_pools_fifo_and_dealloc_autorelease, 0);
    oop_test_add("immortal_class_objects", test_immortal_class_objects, 0);
    oop_test_add("abort_abstract_alloc", test_abort_abstract_alloc, 1);
    oop_test_add("abort_internal_alloc", test_abort_internal_alloc, 1);
    oop_test_add("abort_autorelease_without_pool", test_abort_autorelease_without_pool, 1);
    oop_test_add("abort_pool_retain", test_abort_pool_retain, 1);
    oop_test_add("abort_dealloc_immortal", test_abort_dealloc_immortal, 1);
}
