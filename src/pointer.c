#include "oop_internal.h"
#include <stdio.h>

static id pointer_is_equal(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    id other = args[0];
    if (other == nil || !oop_is_kind_of(other, Pointer)) {
        return oop_autorelease_return(box_bool(false));
    }
    const struct oop_pointer *a = (const struct oop_pointer *)self;
    const struct oop_pointer *b = (const struct oop_pointer *)other;
    return oop_autorelease_return(box_bool(a->value == b->value));
}

static id pointer_hash(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    const struct oop_pointer *p = (const struct oop_pointer *)self;
    return oop_autorelease_return(
        box_ullong((unsigned long long)oop_hash_u64((uint64_t)(uintptr_t)p->value)));
}

static id pointer_copy(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    oop_retain_raw(self);
    return self;
}

static id pointer_description(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    const struct oop_pointer *p = (const struct oop_pointer *)self;
    char buf[32];
    snprintf(buf, sizeof buf, "0x%llx", (unsigned long long)(uintptr_t)p->value);
    return oop_autorelease_return(string_from_cstr(buf));
}

void oop_pointer_install(void) {
    ((struct oop_class *)Pointer)->instance_size = sizeof(struct oop_pointer);
    class_addMethod(Pointer, sel("isEqual:"), pointer_is_equal, OOP_OWNERSHIP_AUTO);
    class_addMethod(Pointer, sel("hash"), pointer_hash, OOP_OWNERSHIP_AUTO);
    class_addMethod(Pointer, sel("copy"), pointer_copy, OOP_OWNERSHIP_AUTO);
    class_addMethod(Pointer, sel("description"), pointer_description, OOP_OWNERSHIP_AUTO);
    oop_finalize_builtin(Pointer);
}
