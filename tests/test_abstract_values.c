#include "oop/oop.h"
#include "test_harness.h"
#include <limits.h>
#include <string.h>

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}
static const char *desc_cstr(id obj) {
    return string_cstr(send(obj, sel("description")));
}
static id dummy_self(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return self;
}

static void test_descriptions(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class thing = class_create("T7Thing", Object);
    id o = send(thing, sel("new"));
    const char *od = desc_cstr(o);
    const char *prefix = "<T7Thing: 0x";
    TEST_ASSERT(strncmp(od, prefix, strlen(prefix)) == 0);
    const char *hex = od + strlen(prefix);
    TEST_ASSERT(*hex != '\0');
    while ((*hex >= '0' && *hex <= '9') || (*hex >= 'a' && *hex <= 'f'))
        hex++;
    TEST_ASSERT(*hex == '>');
    TEST_ASSERT(hex[1] == '\0');
    send(o, sel("release"));
    id n = box_int(-42);
    TEST_ASSERT(strcmp(desc_cstr(n), "-42") == 0);
    send(n, sel("release"));
    n = box_double(1.5);
    TEST_ASSERT(strcmp(desc_cstr(n), "1.5") == 0);
    send(n, sel("release"));
    n = box_ullong(ULLONG_MAX);
    TEST_ASSERT(strcmp(desc_cstr(n), "18446744073709551615") == 0);
    send(n, sel("release"));
    // NOLINTNEXTLINE(performance-no-int-to-ptr): sentinel pointer value for hex formatting test
    id p = box_ptr((void *)(uintptr_t)0x1234);
    TEST_ASSERT(strcmp(desc_cstr(p), "0x1234") == 0);
    send(p, sel("release"));
    p = box_ptr(NULL);
    TEST_ASSERT(strcmp(desc_cstr(p), "0x0") == 0);
    send(p, sel("release"));
    TEST_ASSERT(strcmp(desc_cstr(null_object()), "<Null>") == 0);
    send(pool, sel("drain"));
}
static void test_long_class_description(void) {
    oop_runtime_init();
    id pool = make_pool();
    char name[201];
    memset(name, 'A', 200);
    memcpy(name, "T7Long", 6);
    name[200] = '\0';
    Class long_class = class_create(name, Object);
    id o = send(long_class, sel("new"));
    const char *d = desc_cstr(o);
    size_t name_len = strlen(name);
    TEST_ASSERT(d[0] == '<');
    TEST_ASSERT(strncmp(d + 1, name, name_len) == 0);
    TEST_ASSERT(strncmp(d + 1 + name_len, ": 0x", 4) == 0);
    size_t len = strlen(d);
    TEST_ASSERT(len > name_len);
    TEST_ASSERT(d[len - 1] == '>');
    send(o, sel("release"));
    send(pool, sel("drain"));
}
static void test_value_required_selectors_pass(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class good = class_create("T7GoodValue", Value);
    class_addMethod(good, sel("isEqual:"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(good, sel("hash"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(good, sel("copy"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(good, sel("description"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_finalize(good);
    TEST_ASSERT(class_isFinalized(good));
    TEST_ASSERT(class_getInstanceSize(good) >= class_getInstanceSize(Object));
    TEST_ASSERT(class_getInstanceSize(good) >= class_getInstanceSize(Value));
    id v = send(good, sel("new"));
    TEST_ASSERT(v != nil);
    TEST_ASSERT_PTR_EQ(send(v, sel("class")), good);
    send(v, sel("release"));
    id n = box_int(1);
    TEST_ASSERT_INT_EQ(unbox_bool(send(n, sel("isKindOf:"), Value)), 1);
    send(n, sel("release"));
    send(pool, sel("drain"));
}
static void test_value_subclass_property_layout(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class boxed = class_create("T7ValueBox", Value);
    class_addMethod(boxed, sel("isEqual:"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(boxed, sel("hash"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(boxed, sel("copy"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(boxed, sel("description"), dummy_self, OOP_OWNERSHIP_AUTO);
    Property prop = class_addProperty(boxed, "payload", OOP_PROP_STRONG);
    class_finalize(boxed);
    size_t header_size = class_getInstanceSize(Object);
    TEST_ASSERT(header_size >= sizeof(void *));
    TEST_ASSERT(property_getOffset(prop) >= header_size);
    TEST_ASSERT(class_getInstanceSize(boxed) >= header_size + sizeof(id));
    id box = send(boxed, sel("new"));
    TEST_ASSERT(box != nil);
    id n = box_int(99);
    send(box, sel("setPayload:"), n);
    send(n, sel("release"));
    TEST_ASSERT(unbox_int(send(box, sel("payload"))) == 99);
    send(box, sel("release"));
    send(pool, sel("drain"));
}
static void test_abort_value_missing_description(void) {
    oop_runtime_init();
    Class bad = class_create("T7BadValue", Value);
    class_addMethod(bad, sel("isEqual:"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(bad, sel("hash"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(bad, sel("copy"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_finalize(bad);
}

void oop_register_abstract_values_tests(void) {
    oop_test_add("descriptions", test_descriptions, 0);
    oop_test_add("long_class_description", test_long_class_description, 0);
    oop_test_add("value_required_selectors_pass", test_value_required_selectors_pass, 0);
    oop_test_add("value_subclass_property_layout", test_value_subclass_property_layout, 0);
    oop_test_add("abort_value_missing_description", test_abort_value_missing_description, 1);
}
