#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}
static int g_p8_deallocs;
static id p8_counting_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    g_p8_deallocs++;
    return sendSuper(self, cmd, sel("dealloc"));
}
static id p8_tracked_copy(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return send(self, sel("retain"));
}
static Class p8_tracked(const char *name) {
    Class c = class_create(name, Object);
    class_addMethod(c, sel("dealloc"), p8_counting_dealloc, OOP_OWNERSHIP_AUTO);
    class_addMethod(c, sel("copy"), p8_tracked_copy, OOP_RETURNS_OWNED);
    return c;
}

/* Test-local copyable class: -copy returns a fresh instance holding the same
   value (retained), so we can verify snapshot isolation without String. */
static id p8_copyable_copy(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    id copy = send(send(object_getClass(self), sel("alloc")), sel("init"));
    id value = send(self, sel("value"));
    send(copy, sel("setValue:"), value);
    return copy;
}

static void test_property_strong_setter_and_autocleanup(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class holder = class_create("T8Holder1", Object);
    Property p = class_addProperty(holder, "value", OOP_PROP_STRONG);
    TEST_ASSERT(p != nil);
    TEST_ASSERT(strcmp(property_getName(p), "value") == 0);
    TEST_ASSERT_INT_EQ(property_getAttributes(p), OOP_PROP_STRONG);
    TEST_ASSERT_PTR_EQ(property_getGetter(p), class_getMethod(holder, sel("value")));
    TEST_ASSERT_PTR_EQ(property_getSetter(p), class_getMethod(holder, sel("setValue:")));
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getGetter(p)), 0);
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getSetter(p)), 0);
    TEST_ASSERT_PTR_EQ(object_getClass(property_getGetter(p)), MethodClass);
    TEST_ASSERT_PTR_EQ(object_getClass(p), PropertyClass);
    class_finalize(holder);
    TEST_ASSERT(property_getOffset(p) > 0);
    g_p8_deallocs = 0;
    Class tracked = p8_tracked("T8Tracked1");
    id h = send(holder, sel("new"));
    id t = send(tracked, sel("new"));
    send(h, sel("setValue:"), t);
    TEST_ASSERT_PTR_EQ(send(h, sel("value")), t);
    send(t, sel("release"));
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 0);
    id t2 = send(tracked, sel("new"));
    send(h, sel("setValue:"), t2); /* replaces t: one dealloc */
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 1);
    send(t2, sel("release")); /* property is now sole owner of t2 */
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 1);
    TEST_ASSERT(unbox_ullong(send(t2, sel("retainCount"))) == 1);
    send(h, sel("setValue:"), t2); /* same pointer, sole owner: must not release before retain */
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 1);
    TEST_ASSERT_PTR_EQ(send(h, sel("value")), t2);
    TEST_ASSERT(unbox_ullong(send(t2, sel("retainCount"))) == 1);
    send(h, sel("setValue:"), nil); /* clear releases t2 */
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 2);
    TEST_ASSERT_PTR_EQ(send(h, sel("value")), nil);
    id t3 = send(tracked, sel("new"));
    send(h, sel("setValue:"), t3);
    send(t3, sel("release"));
    send(h, sel("release")); /* holder dealloc releases field */
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 3);
    send(pool, sel("drain"));
}

static void test_property_copy_and_assign(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class item = class_create("T8CopyItem", Object);
    (void)class_addProperty(item, "value", OOP_PROP_STRONG);
    class_addMethod(item, sel("copy"), p8_copyable_copy, OOP_RETURNS_OWNED);
    Class k = class_create("T8Holder2", Object);
    (void)class_addProperty(k, "name", OOP_PROP_COPY);
    (void)class_addProperty(k, "tag", OOP_PROP_ASSIGN);
    id h = send(k, sel("new"));
    id s = send(item, sel("new"));
    id v1 = box_int(1);
    send(s, sel("setValue:"), v1);
    send(v1, sel("release"));
    send(h, sel("setName:"), s); /* setter copies */
    id got = send(h, sel("name"));
    TEST_ASSERT(got != s);
    TEST_ASSERT(got != nil);
    TEST_ASSERT_INT_EQ(unbox_int(send(got, sel("value"))), 1);
    TEST_ASSERT(unbox_ullong(send(got, sel("retainCount"))) == 1); /* slot owns the copy's +1 */
    id v2 = box_int(2);
    send(s, sel("setValue:"), v2); /* mutate original after set */
    send(v2, sel("release"));
    TEST_ASSERT_INT_EQ(unbox_int(send(s, sel("value"))), 2);
    TEST_ASSERT_INT_EQ(unbox_int(send(got, sel("value"))), 1); /* snapshot isolated */
    send(s, sel("release"));                                   /* copy keeps its own retain of v1 */
    TEST_ASSERT_INT_EQ(unbox_int(send(got, sel("value"))), 1);
    send(h, sel("setName:"), nil); /* clear releases copy */
    TEST_ASSERT_PTR_EQ(send(h, sel("name")), nil);
    id n = box_int(5);
    send(h, sel("setTag:"), n);
    TEST_ASSERT(unbox_ullong(send(n, sel("retainCount"))) == 1); /* assign does not retain */
    send(h, sel("setTag:"), nil);
    send(n, sel("release"));
    send(h, sel("release"));
    send(pool, sel("drain"));
}

static void test_property_layout_inheritance_and_access(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class base = class_create("T8Base", Object);
    Property a = class_addProperty(base, "a", OOP_PROP_STRONG);
    Property b = class_addProperty(base, "b", OOP_PROP_STRONG);
    Class child = class_create("T8Child", base);
    Property c = class_addProperty(child, "c", OOP_PROP_COPY);
    class_finalize(child); /* finalizes base first */
    TEST_ASSERT(class_isFinalized(base));
    TEST_ASSERT_INT_EQ(property_getOffset(b), property_getOffset(a) + (long long)sizeof(id));
    TEST_ASSERT_INT_EQ(property_getOffset(c), property_getOffset(b) + (long long)sizeof(id));
    TEST_ASSERT_INT_EQ(class_getInstanceSize(base), property_getOffset(b) + sizeof(id));
    TEST_ASSERT_INT_EQ(class_getInstanceSize(child), property_getOffset(c) + sizeof(id));
    TEST_ASSERT_PTR_EQ(class_getProperty(child, "a"), a);
    TEST_ASSERT_PTR_EQ(class_getProperty(child, "b"), b);
    TEST_ASSERT_PTR_EQ(class_getProperty(child, "c"), c);
    TEST_ASSERT_PTR_EQ(class_getProperty(base, "c"), nil);
    TEST_ASSERT_PTR_EQ(class_getProperty(child, "missing"), nil);
    id h = send(child, sel("new"));
    id v = box_int(1);
    send(h, sel("setA:"), v);
    TEST_ASSERT_PTR_EQ(send(h, sel("a")), v);
    send(v, sel("release"));
    v = box_int(2);
    send(h, sel("setB:"), v);
    TEST_ASSERT_PTR_EQ(send(h, sel("b")), v);
    send(v, sel("release"));
    v = box_int(3);
    send(h, sel("setC:"), v);
    TEST_ASSERT_PTR_EQ(send(h, sel("c")), v);
    send(v, sel("release"));
    send(h, sel("release"));
    send(pool, sel("drain"));
}

static void test_property_auto_finalize_on_alloc(void) {
    oop_runtime_init();
    Class k = class_create("T8Auto", Object);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
    id h = send(k, sel("new"));
    TEST_ASSERT(class_isFinalized(k));
    id v = box_int(9);
    send(h, sel("setX:"), v);
    TEST_ASSERT_PTR_EQ(send(h, sel("x")), v);
    send(v, sel("release"));
    send(h, sel("release"));
}

/* Subclass override + super dealloc must still clean base and derived slots. */
static id p8_child_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    g_p8_deallocs++;
    return sendSuper(self, cmd, sel("dealloc"));
}
static void test_property_cleanup_through_super_dealloc(void) {
    oop_runtime_init();
    g_p8_deallocs = 0;
    Class base = class_create("T8SuperBase", Object);
    (void)class_addProperty(base, "a", OOP_PROP_STRONG);
    Class child = class_create("T8SuperChild", base);
    class_addMethod(child, sel("dealloc"), p8_child_dealloc, OOP_OWNERSHIP_AUTO);
    (void)class_addProperty(child, "b", OOP_PROP_COPY);
    Class tracked = p8_tracked("T8SuperTracked");
    id h = send(child, sel("new"));
    id t1 = send(tracked, sel("new"));
    id t2 = send(tracked, sel("new"));
    send(h, sel("setA:"), t1);
    send(h, sel("setB:"), t2);
    send(t1, sel("release"));
    send(t2, sel("release"));
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 0);
    send(h, sel("release"));
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 3); /* child dealloc, then a and b released */
}

/* abort children: add after finalize; duplicate/inherited duplicate; illegal attrs; getter/setter
 * collision; after auto-finalize */
static void test_abort_property_after_finalize(void) {
    oop_runtime_init();
    Class k = class_create("T8BadAfter", Object);
    class_finalize(k);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
}
static void test_abort_property_duplicate(void) {
    oop_runtime_init();
    Class k = class_create("T8BadDup", Object);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
}
static void test_abort_property_inherited_duplicate(void) {
    oop_runtime_init();
    Class base = class_create("T8BadInhBase", Object);
    (void)class_addProperty(base, "x", OOP_PROP_STRONG);
    Class k = class_create("T8BadInhChild", base);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
}
static void test_abort_property_bad_attrs(void) {
    oop_runtime_init();
    Class k = class_create("T8BadAttrs", Object);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG | OOP_PROP_WEAK);
}
static void test_abort_property_zero_attrs(void) {
    oop_runtime_init();
    Class k = class_create("T8BadZeroAttrs", Object);
    (void)class_addProperty(k, "x", 0);
}
static void test_abort_property_unknown_attr(void) {
    oop_runtime_init();
    Class k = class_create("T8BadUnknownAttr", Object);
    (void)class_addProperty(k, "x", 1u << 5);
}
static void test_abort_property_bad_name_upper(void) {
    oop_runtime_init();
    Class k = class_create("T8BadNameUpper", Object);
    (void)class_addProperty(k, "Bad", OOP_PROP_STRONG);
}
static void test_abort_property_bad_name_empty(void) {
    oop_runtime_init();
    Class k = class_create("T8BadNameEmpty", Object);
    (void)class_addProperty(k, "", OOP_PROP_STRONG);
}
static void test_abort_property_bad_name_char(void) {
    oop_runtime_init();
    Class k = class_create("T8BadNameChar", Object);
    (void)class_addProperty(k, "x-y", OOP_PROP_STRONG);
}
static void test_abort_property_accessor_collision(void) {
    oop_runtime_init();
    Class k = class_create("T8BadCollision", Object);
    class_addMethod(k, sel("setX:"), p8_counting_dealloc, OOP_OWNERSHIP_AUTO);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
}
static void test_abort_property_getter_collision(void) {
    oop_runtime_init();
    Class k = class_create("T8BadGetterCollision", Object);
    class_addMethod(k, sel("x"), p8_counting_dealloc, OOP_OWNERSHIP_AUTO);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
}
static void test_abort_property_metaclass(void) {
    oop_runtime_init();
    Class k = class_create("T8BadMeta", Object);
    (void)class_addProperty(class_getMetaclass(k), "x", OOP_PROP_STRONG);
}
static void test_abort_property_offset_before_finalize(void) {
    oop_runtime_init();
    Class k = class_create("T8BadOffset", Object);
    Property p = class_addProperty(k, "x", OOP_PROP_STRONG);
    (void)property_getOffset(p);
}
static void test_abort_property_invalid_object(void) {
    oop_runtime_init();
    (void)property_getName((Property)Object);
}
static void test_abort_property_after_auto_finalize(void) {
    oop_runtime_init();
    Class k = class_create("T8BadAuto", Object);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
    id o = send(k, sel("new"));
    send(o, sel("release"));
    (void)class_addProperty(k, "y", OOP_PROP_STRONG);
}

void oop_register_property_tests(void) {
    oop_test_add("property_strong_setter_and_autocleanup",
                 test_property_strong_setter_and_autocleanup, 0);
    oop_test_add("property_copy_and_assign", test_property_copy_and_assign, 0);
    oop_test_add("property_layout_inheritance_and_access",
                 test_property_layout_inheritance_and_access, 0);
    oop_test_add("property_auto_finalize_on_alloc", test_property_auto_finalize_on_alloc, 0);
    oop_test_add("property_cleanup_through_super_dealloc",
                 test_property_cleanup_through_super_dealloc, 0);
    oop_test_add("abort_property_after_finalize", test_abort_property_after_finalize, 1);
    oop_test_add("abort_property_duplicate", test_abort_property_duplicate, 1);
    oop_test_add("abort_property_inherited_duplicate", test_abort_property_inherited_duplicate, 1);
    oop_test_add("abort_property_bad_attrs", test_abort_property_bad_attrs, 1);
    oop_test_add("abort_property_zero_attrs", test_abort_property_zero_attrs, 1);
    oop_test_add("abort_property_unknown_attr", test_abort_property_unknown_attr, 1);
    oop_test_add("abort_property_bad_name_upper", test_abort_property_bad_name_upper, 1);
    oop_test_add("abort_property_bad_name_empty", test_abort_property_bad_name_empty, 1);
    oop_test_add("abort_property_bad_name_char", test_abort_property_bad_name_char, 1);
    oop_test_add("abort_property_accessor_collision", test_abort_property_accessor_collision, 1);
    oop_test_add("abort_property_getter_collision", test_abort_property_getter_collision, 1);
    oop_test_add("abort_property_metaclass", test_abort_property_metaclass, 1);
    oop_test_add("abort_property_offset_before_finalize",
                 test_abort_property_offset_before_finalize, 1);
    oop_test_add("abort_property_invalid_object", test_abort_property_invalid_object, 1);
    oop_test_add("abort_property_after_auto_finalize", test_abort_property_after_auto_finalize, 1);
}
