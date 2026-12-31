#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static void test_runtime_init_and_root_graph(void) {
    oop_runtime_init();
    oop_runtime_init(); /* idempotent */
    TEST_ASSERT_PTR_EQ(object_getClass(Object), ObjectMeta);
    TEST_ASSERT_PTR_EQ(object_getClass(ObjectMeta), ObjectMeta);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Object), nil);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(ObjectMeta), Object);
    TEST_ASSERT_PTR_EQ(class_getMetaclass(Object), ObjectMeta);
    TEST_ASSERT_PTR_EQ(class_getMetaclass(ObjectMeta), ObjectMeta);
    TEST_ASSERT_PTR_EQ(object_getClass(nil), nil);
    TEST_ASSERT(strcmp(class_getName(Object), "Object") == 0);
    TEST_ASSERT(strcmp(class_getName(ObjectMeta), "ObjectMeta") == 0);
    TEST_ASSERT(class_isFinalized(Object));
    Class person = class_create("T1Person", Object);
    TEST_ASSERT(!class_isFinalized(person));
    class_finalize(person);
    TEST_ASSERT(class_isFinalized(person));
    class_finalize(person);
    TEST_ASSERT_INT_EQ(class_getInstanceSize(person), class_getInstanceSize(Object));
}

static void test_builtin_classes_graph(void) {
    oop_runtime_init();
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Value), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Number), Value);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Pointer), Value);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Null), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(String), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Array), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Dictionary), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(AutoreleasePool), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(SelectorClass), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(MethodClass), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(PropertyClass), Object);
    TEST_ASSERT_PTR_EQ(object_getClass(Number), class_getMetaclass(Number));
    TEST_ASSERT_PTR_EQ(object_getClass(class_getMetaclass(Number)), ObjectMeta);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(class_getMetaclass(Number)), class_getMetaclass(Value));
    TEST_ASSERT(strcmp(class_getName(class_getMetaclass(Number)), "NumberMeta") == 0);
    TEST_ASSERT_PTR_EQ(object_getClass(class_getMetaclass(Number)), ObjectMeta);
    TEST_ASSERT(class_getInstanceSize(ObjectMeta) > 0);
    TEST_ASSERT_INT_EQ(class_getInstanceSize(class_getMetaclass(Number)),
                       class_getInstanceSize(ObjectMeta));
    TEST_ASSERT_INT_EQ(class_getInstanceSize(class_getMetaclass(String)),
                       class_getInstanceSize(ObjectMeta));
}

static void test_selector_interning_and_arity(void) {
    oop_runtime_init();
    SEL a = sel_registerName("setObject:forKey:");
    SEL b = sel("setObject:forKey:");
    TEST_ASSERT_PTR_EQ(a, b);
    TEST_ASSERT_PTR_EQ(a, sel_registerName("setObject:forKey:"));
    TEST_ASSERT(strcmp(sel_getName(a), "setObject:forKey:") == 0);
    TEST_ASSERT_INT_EQ(sel_getArity(a), 2);
    TEST_ASSERT_INT_EQ(sel_getArity(sel("init")), 0);
    TEST_ASSERT_PTR_EQ(object_getClass(a), SelectorClass);
}

static void test_class_create_user_class(void) {
    oop_runtime_init();
    Class p = class_create("T1Account", Object);
    TEST_ASSERT(strcmp(class_getName(p), "T1Account") == 0);
    TEST_ASSERT(strcmp(class_getName(class_getMetaclass(p)), "T1AccountMeta") == 0);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(p), Object);
    TEST_ASSERT_PTR_EQ(class_getMetaclass(p), object_getClass(p));
    TEST_ASSERT_PTR_EQ(object_getClass(class_getMetaclass(p)), ObjectMeta);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(class_getMetaclass(p)), ObjectMeta);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(class_getMetaclass(p)), object_getClass(Object));
    TEST_ASSERT(object_getClass(p) != p);
    TEST_ASSERT(class_getInstanceSize(ObjectMeta) > 0);
    TEST_ASSERT_INT_EQ(class_getInstanceSize(class_getMetaclass(p)),
                       class_getInstanceSize(ObjectMeta));
    TEST_ASSERT(class_getInstanceSize(class_getMetaclass(p)) > 0);
}

static void test_abort_duplicate_class(void) {
    oop_runtime_init();
    (void)class_create("T1Dup", Object);
    (void)class_create("T1Dup", Object);
}

static void test_abort_nil_superclass(void) {
    oop_runtime_init();
    (void)class_create("T1NoSuper", nil);
}

void oop_register_runtime_tests(void) {
    oop_test_add("runtime_init_and_root_graph", test_runtime_init_and_root_graph, 0);
    oop_test_add("builtin_classes_graph", test_builtin_classes_graph, 0);
    oop_test_add("selector_interning_and_arity", test_selector_interning_and_arity, 0);
    oop_test_add("class_create_user_class", test_class_create_user_class, 0);
    oop_test_add("abort_duplicate_class", test_abort_duplicate_class, 1);
    oop_test_add("abort_nil_superclass", test_abort_nil_superclass, 1);
}
