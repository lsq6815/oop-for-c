#include "oop/oop.h"
#include "test_harness.h"

static Class g_d2_base, g_d2_mid, g_d2_leaf;

static id ret_self(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return self;
}
static id ret_first(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)argc;
    return args[0];
}
static id pick_second(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    TEST_ASSERT_INT_EQ(argc, 2);
    TEST_ASSERT_PTR_EQ(method_getName(cmd), sel("pick:second:"));
    return args[1];
}
static id base_level(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)args;
    (void)argc;
    TEST_ASSERT_PTR_EQ(method_getOwner(cmd), class_getMetaclass(g_d2_base));
    return g_d2_base;
}
static id mid_level(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    TEST_ASSERT_PTR_EQ(method_getOwner(cmd), class_getMetaclass(g_d2_mid));
    return sendSuper(self, cmd, sel("level"));
}
static id leaf_level(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    TEST_ASSERT_PTR_EQ(method_getOwner(cmd), class_getMetaclass(g_d2_leaf));
    return sendSuper(self, cmd, sel("level"));
}
static id leaf_pick_super(id self, Method cmd, const id *args, size_t argc) {
    TEST_ASSERT_INT_EQ(argc, 2);
    return sendSuper(self, cmd, sel("pick:second:"), args[0], args[1]);
}
static id no_super_impl(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    return sendSuper(self, cmd, sel("nope"));
}
static id sum17(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    TEST_ASSERT_INT_EQ(argc, 17);
    return args[16];
}

static void test_send_arity_and_nil_receiver(void) {
    oop_runtime_init();
    Class a = class_create("T2A", Object);
    Class b = class_create("T2B", Object);
    class_addClassMethod(a, sel("pick:second:"), pick_second, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(a, sel("pick:second:"), b, a), a);
    TEST_ASSERT_PTR_EQ(send(nil, sel("noSuchSelector:atAll:"), a), nil);
}
static void test_super_three_levels_and_with_args(void) {
    oop_runtime_init();
    g_d2_base = class_create("T2Base", Object);
    g_d2_mid = class_create("T2Mid", g_d2_base);
    g_d2_leaf = class_create("T2Leaf", g_d2_mid);
    class_addClassMethod(g_d2_base, sel("level"), base_level, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_d2_mid, sel("level"), mid_level, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_d2_leaf, sel("level"), leaf_level, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(g_d2_mid, sel("level")), g_d2_base);
    TEST_ASSERT_PTR_EQ(send(g_d2_leaf, sel("level")), g_d2_base);
    TEST_ASSERT_PTR_EQ(send(g_d2_base, sel("level")), g_d2_base);
    class_addClassMethod(g_d2_base, sel("pick:second:"), pick_second, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_d2_leaf, sel("pick:second:"), leaf_pick_super, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(g_d2_leaf, sel("pick:second:"), g_d2_mid, g_d2_base), g_d2_base);
}
static void test_many_arguments(void) {
    oop_runtime_init();
    Class c = class_create("T2Many", Object);
    class_addClassMethod(c, sel("a:b:c:d:e:f:g:h:i:j:k:l:m:n:o:p:q:"), sum17, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(c, sel("a:b:c:d:e:f:g:h:i:j:k:l:m:n:o:p:q:"), c, c, c, c, c, c, c, c, c,
                            c, c, c, c, c, c, c, Object),
                       Object);
}
static void test_replace_method_and_ownership_flags(void) {
    oop_runtime_init();
    Class c = class_create("T2Flags", Object);
    class_addClassMethod(c, sel("copy"), ret_self, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(c, sel("copyThing:"), ret_first, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(c, sel("newValue:"), ret_first, OOP_RETURNS_OWNED);
    class_addClassMethod(c, sel("allocate:"), ret_first, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_INT_EQ(method_returnsOwned(class_getMethod(object_getClass(c), sel("copy"))), 1);
    TEST_ASSERT_INT_EQ(method_returnsOwned(class_getMethod(object_getClass(c), sel("copyThing:"))),
                       0);
    TEST_ASSERT_INT_EQ(method_returnsOwned(class_getMethod(object_getClass(c), sel("newValue:"))),
                       1);
    TEST_ASSERT_INT_EQ(method_returnsOwned(class_getMethod(object_getClass(c), sel("allocate:"))),
                       0);
    class_addClassMethod(c, sel("pick:second:"), pick_second, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(c, sel("pick:second:"), c, Object), Object);
    class_replaceMethod(object_getClass(c), sel("pick:second:"), ret_first, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(c, sel("pick:second:"), c, Object), c);
    class_replaceMethod(object_getClass(c), sel("fresh"), ret_self, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(c, sel("fresh")), c);
    TEST_ASSERT_PTR_EQ(class_getMethod(object_getClass(c), sel("fresh")),
                       class_getMethod(object_getClass(c), sel("fresh")));
    TEST_ASSERT(method_getImplementation(class_getMethod(object_getClass(c), sel("fresh"))) ==
                ret_self);
}
/* abort children: unknown selector; duplicate method; super with no implementation */
static void test_abort_unknown_selector(void) {
    oop_runtime_init();
    (void)send((id)Object, sel("noSuchMethod"));
}
static void test_abort_duplicate_method(void) {
    oop_runtime_init();
    Class c = class_create("T2DupM", Object);
    class_addClassMethod(c, sel("twice"), ret_self, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(c, sel("twice"), ret_self, OOP_OWNERSHIP_AUTO);
}
static void test_abort_super_without_implementation(void) {
    oop_runtime_init();
    Class c = class_create("T2NoSuper", Object);
    class_addClassMethod(c, sel("nope"), no_super_impl, OOP_OWNERSHIP_AUTO);
    (void)send(c, sel("nope"));
}

void oop_register_dispatch_tests(void) {
    oop_test_add("send_arity_and_nil_receiver", test_send_arity_and_nil_receiver, 0);
    oop_test_add("super_three_levels_and_with_args", test_super_three_levels_and_with_args, 0);
    oop_test_add("many_arguments", test_many_arguments, 0);
    oop_test_add("replace_method_and_ownership_flags", test_replace_method_and_ownership_flags, 0);
    oop_test_add("abort_unknown_selector", test_abort_unknown_selector, 1);
    oop_test_add("abort_duplicate_method", test_abort_duplicate_method, 1);
    oop_test_add("abort_super_without_implementation", test_abort_super_without_implementation, 1);
}
