#include "oop_internal.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

id oop_alloc_raw(Class cls) {
    struct oop_class *c = (struct oop_class *)cls;
    struct oop_object *obj = calloc(1, c->instance_size);
    if (!obj) oop_fatal("out of memory allocating instance of class \"%s\"", c->name);
    obj->isa = cls;
    obj->refcount = 1;
    obj->flags = 0;
    obj->weak_targets = NULL;
    return (id)obj;
}

void oop_retain_raw(id obj) {
    if (obj == nil) return;
    struct oop_object *o = (struct oop_object *)obj;
    if (o->flags & OOP_OBJ_IMMORTAL) return;
    if (o->refcount == 0) oop_fatal("retain of a deallocating object");
    o->refcount++;
}

/* Weak link support arrives in task 9; until then no weak links exist. */
static void zero_weak_targets(id obj) {
    (void)obj;
}

void oop_release_raw(id obj) {
    if (obj == nil) return;
    struct oop_object *o = (struct oop_object *)obj;
    if (o->flags & OOP_OBJ_IMMORTAL) return;
    if (o->refcount == 0) oop_fatal("release of an over-released object");
    o->refcount--;
    if (o->refcount == 0) {
        zero_weak_targets(obj);
        (void)send(obj, sel("dealloc"));
    }
}

/* ObjectMeta class methods */

static id obj_alloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    if (!oop_is_class_object(self)) oop_fatal("alloc: receiver is not a class");
    struct oop_class *c = (struct oop_class *)self;
    if (c->class_flags & OOP_CLASS_METACLASS) {
        oop_fatal("alloc: cannot allocate metaclass \"%s\"", c->name);
    }
    if (c->class_flags & OOP_CLASS_ABSTRACT) {
        oop_fatal("alloc: cannot allocate abstract class \"%s\"", c->name);
    }
    if (c->class_flags & OOP_CLASS_INTERNAL) {
        oop_fatal("alloc: cannot allocate internal class \"%s\"", c->name);
    }
    if (!(c->class_flags & OOP_CLASS_FINALIZED)) class_finalize(self);
    return oop_alloc_raw(self);
}

static id obj_new(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    id obj = send(self, sel("alloc"));
    return send(obj, sel("init"));
}

static id meta_class(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    return self;
}

static id meta_superclass(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    return class_getSuperclass(self);
}

/* Object instance methods */

static id obj_init(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    return self;
}

static id obj_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    if (((struct oop_object *)self)->flags & OOP_OBJ_IMMORTAL) {
        oop_fatal("dealloc sent to an immortal object");
    }
    free(self);
    return nil;
}

static id obj_retain(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    oop_retain_raw(self);
    return self;
}

static id obj_release(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    oop_release_raw(self);
    return nil;
}

static id obj_autorelease(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    oop_autorelease_add(self);
    return self;
}

static id obj_retain_count(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    struct oop_object *o = (struct oop_object *)self;
    unsigned long long count = (o->flags & OOP_OBJ_IMMORTAL)
                                   ? ULLONG_MAX
                                   : (unsigned long long)o->refcount;
    return oop_autorelease_return(box_ullong(count));
}

static id obj_class(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    return object_getClass(self);
}

static id obj_superclass(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    return class_getSuperclass(object_getClass(self));
}

static id obj_is_equal(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)argc;
    id other = args[0];
    return oop_autorelease_return(box_bool(other != nil && self == other));
}

static id obj_hash(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    return oop_autorelease_return(box_ullong(oop_hash_u64((uint64_t)(uintptr_t)self)));
}

static id obj_is_kind_of(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)argc;
    id cls = args[0];
    if (cls == nil) return oop_autorelease_return(box_bool(false));
    if (!oop_is_class_object(cls)) {
        oop_fatal("isKindOf:: argument is not a class");
    }
    return oop_autorelease_return(box_bool(oop_is_kind_of(self, cls) != 0));
}

static id obj_is_member_of(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)argc;
    id cls = args[0];
    if (cls == nil) return oop_autorelease_return(box_bool(false));
    if (!oop_is_class_object(cls)) {
        oop_fatal("isMemberOf:: argument is not a class");
    }
    return oop_autorelease_return(box_bool(object_getClass(self) == cls));
}

static id obj_responds_to_selector(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)argc;
    id name = args[0];
    if (name == nil || object_getClass(name) != SelectorClass) {
        oop_fatal("respondsToSelector:: argument is not a selector");
    }
    return oop_autorelease_return(
        box_bool(oop_lookup_method(object_getClass(self), name) != nil));
}

static id obj_copy(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    oop_fatal("copy not supported by class \"%s\"", class_getName(object_getClass(self)));
}

static id obj_description(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    char buf[128];
    snprintf(buf, sizeof buf, "<%s: 0x%llx>",
             class_getName(object_getClass(self)),
             (unsigned long long)(uintptr_t)self);
    return oop_autorelease_return(string_from_cstr(buf));
}

void oop_object_install(void) {
    class_addMethod(ObjectMeta, sel("alloc"), obj_alloc, OOP_OWNERSHIP_AUTO);
    class_addMethod(ObjectMeta, sel("new"), obj_new, OOP_OWNERSHIP_AUTO);
    class_addMethod(ObjectMeta, sel("class"), meta_class, OOP_OWNERSHIP_AUTO);
    class_addMethod(ObjectMeta, sel("superclass"), meta_superclass, OOP_OWNERSHIP_AUTO);

    class_addMethod(Object, sel("init"), obj_init, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("dealloc"), obj_dealloc, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("retain"), obj_retain, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("release"), obj_release, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("autorelease"), obj_autorelease, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("retainCount"), obj_retain_count, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("class"), obj_class, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("superclass"), obj_superclass, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("isEqual:"), obj_is_equal, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("hash"), obj_hash, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("isKindOf:"), obj_is_kind_of, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("isMemberOf:"), obj_is_member_of, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("respondsToSelector:"), obj_responds_to_selector, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("copy"), obj_copy, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("description"), obj_description, OOP_OWNERSHIP_AUTO);
}
