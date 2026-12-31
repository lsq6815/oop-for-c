#include "oop_internal.h"
#include <stdlib.h>

static id g_null;

static id null_is_equal(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    return oop_autorelease_return(box_bool(args[0] == self));
}

static id null_hash(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return oop_autorelease_return(box_ullong((unsigned long long)oop_hash_u64(0x4e554c4cULL)));
}

static id null_copy(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return self;
}

static id null_description(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return oop_autorelease_return(string_from_cstr("<Null>"));
}

static id null_class_null(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return g_null;
}

void oop_null_install(void) {
    ((struct oop_class *)Null)->instance_size = sizeof(struct oop_object);
    class_addMethod(Null, sel("isEqual:"), null_is_equal, OOP_OWNERSHIP_AUTO);
    class_addMethod(Null, sel("hash"), null_hash, OOP_OWNERSHIP_AUTO);
    class_addMethod(Null, sel("copy"), null_copy, OOP_OWNERSHIP_AUTO);
    class_addMethod(Null, sel("description"), null_description, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(Null, sel("null"), null_class_null, OOP_OWNERSHIP_AUTO);
    oop_finalize_builtin(Null);

    struct oop_object *singleton = calloc(1, sizeof(*singleton));
    if (!singleton) oop_fatal("out of memory");
    singleton->isa = Null;
    singleton->refcount = 0;
    singleton->flags = OOP_OBJ_IMMORTAL;
    singleton->weak_targets = NULL;
    g_null = singleton;
}

id null_object(void) {
    oop_ensure_init();
    return g_null;
}
