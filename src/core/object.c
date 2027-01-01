#include "oop_internal.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

id oop_alloc_raw(Class cls) {
    struct oop_class *c = (struct oop_class *)cls;
    if (c->instance_size < sizeof(struct oop_object)) {
        oop_fatal("oop_alloc_raw: class \"%s\" has invalid instance size %zu", c->name,
                  c->instance_size);
    }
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

/* Weak links */

static void weak_link_unlink(struct oop_weak_link *link, id target) {
    struct oop_object *t = (struct oop_object *)target;
    if (link->prev != NULL)
        link->prev->next = link->next;
    else
        t->weak_targets = link->next;
    if (link->next != NULL) link->next->prev = link->prev;
    link->prev = NULL;
    link->next = NULL;
}

id oop_weak_load(id *slot) {
    struct oop_weak_link *link = (struct oop_weak_link *)*slot;
    return link != NULL ? link->target : nil;
}

void oop_weak_store(id *slot, id new_target) {
    struct oop_weak_link *old_link = (struct oop_weak_link *)*slot;
    id old_target = old_link != NULL ? old_link->target : nil;
    if (old_target == new_target) return;
    if (old_link != NULL) {
        if (old_link->target != nil) weak_link_unlink(old_link, old_link->target);
        free(old_link);
        *slot = nil;
    }
    if (new_target != nil) {
        struct oop_weak_link *link = malloc(sizeof(*link));
        if (!link) oop_fatal("out of memory");
        struct oop_object *t = (struct oop_object *)new_target;
        link->target = new_target;
        link->prev = NULL;
        link->next = t->weak_targets;
        if (t->weak_targets != NULL) t->weak_targets->prev = link;
        t->weak_targets = link;
        *slot = (id)link;
    }
}

static void zero_weak_targets(id obj) {
    struct oop_object *o = (struct oop_object *)obj;
    struct oop_weak_link *link = o->weak_targets;
    while (link != NULL) {
        struct oop_weak_link *next = link->next;
        link->target = nil;
        link->prev = NULL;
        link->next = NULL;
        link = next;
    }
    o->weak_targets = NULL;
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

static id obj_alloc(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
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

static id obj_new(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    id obj = send(self, sel("alloc"));
    return send(obj, sel("init"));
}

static id meta_class(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return self;
}

static id meta_superclass(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return class_getSuperclass(self);
}

/* Object instance methods */

static id obj_init(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return self;
}

/* Property accessors */

id oop_property_get_imp(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    if (argc != 0) oop_fatal("property getter expects 0 arguments");
    struct oop_method *m = (struct oop_method *)cmd;
    if (m->property == nil) oop_fatal("property getter has no Property metadata");
    struct oop_property *p = (struct oop_property *)m->property;
    id *slot = (id *)(void *)((char *)self + p->offset);
    if (p->attrs == OOP_PROP_WEAK) return oop_weak_load(slot);
    return *slot;
}

id oop_property_set_imp(id self, Method cmd, const id *args, size_t argc) {
    if (argc != 1) oop_fatal("property setter expects 1 argument");
    struct oop_method *m = (struct oop_method *)cmd;
    if (m->property == nil) oop_fatal("property setter has no Property metadata");
    struct oop_property *p = (struct oop_property *)m->property;
    id *slot = (id *)(void *)((char *)self + p->offset);
    id new_value = args[0];
    switch (p->attrs) {
    case OOP_PROP_WEAK: {
        id old_target = oop_weak_load(slot);
        if (old_target == new_value) return nil;
        oop_weak_store(slot, new_value);
        return nil;
    }
    case OOP_PROP_STRONG:
        if (*slot == new_value) return nil;
        oop_retain_raw(new_value);
        {
            id old_value = *slot;
            *slot = new_value;
            oop_release_raw(old_value);
        }
        return nil;
    case OOP_PROP_COPY:
        if (*slot == new_value) return nil;
        {
            id copied = send(new_value, sel("copy"));
            id old_value = *slot;
            *slot = copied;
            oop_release_raw(old_value);
        }
        return nil;
    case OOP_PROP_ASSIGN:
        *slot = new_value;
        return nil;
    default:
        oop_fatal("property \"%s\" has invalid attributes", p->name);
    }
}

static id obj_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    if (((struct oop_object *)self)->flags & OOP_OBJ_IMMORTAL) {
        oop_fatal("dealloc sent to an immortal object");
    }
    for (Class c = object_getClass(self); c != nil; c = ((struct oop_class *)c)->superclass) {
        for (Property prop = ((struct oop_class *)c)->properties; prop != nil;
             prop = ((struct oop_property *)prop)->next) {
            struct oop_property *p = (struct oop_property *)prop;
            id *slot = (id *)(void *)((char *)self + p->offset);
            switch (p->attrs) {
            case OOP_PROP_STRONG:
            case OOP_PROP_COPY: {
                id value = *slot;
                *slot = nil;
                oop_release_raw(value);
                break;
            }
            case OOP_PROP_WEAK: {
                struct oop_weak_link *link = (struct oop_weak_link *)*slot;
                if (link != NULL) {
                    if (link->target != nil) weak_link_unlink(link, link->target);
                    free(link);
                    *slot = nil;
                }
                break;
            }
            case OOP_PROP_ASSIGN:
                *slot = nil;
                break;
            default:
                break;
            }
        }
    }
    free(self);
    return nil;
}

static id obj_retain(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    oop_retain_raw(self);
    return self;
}

static id obj_release(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    oop_release_raw(self);
    return nil;
}

static id obj_autorelease(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    oop_autorelease_add(self);
    return self;
}

static id obj_retain_count(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_object *o = (struct oop_object *)self;
    unsigned long long count =
        (o->flags & OOP_OBJ_IMMORTAL) ? ULLONG_MAX : (unsigned long long)o->refcount;
    return oop_autorelease_return(box_ullong(count));
}

static id obj_class(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return object_getClass(self);
}

static id obj_superclass(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return class_getSuperclass(object_getClass(self));
}

static id obj_is_equal(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    id other = args[0];
    return oop_autorelease_return(box_bool(other != nil && self == other));
}

static id obj_hash(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return oop_autorelease_return(box_ullong(oop_hash_u64((uint64_t)(uintptr_t)self)));
}

static id obj_is_kind_of(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    id cls = args[0];
    if (cls == nil) return oop_autorelease_return(box_bool(false));
    if (!oop_is_class_object(cls)) {
        oop_fatal("isKindOf:: argument is not a class");
    }
    return oop_autorelease_return(box_bool(oop_is_kind_of(self, cls) != 0));
}

static id obj_is_member_of(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    id cls = args[0];
    if (cls == nil) return oop_autorelease_return(box_bool(false));
    if (!oop_is_class_object(cls)) {
        oop_fatal("isMemberOf:: argument is not a class");
    }
    return oop_autorelease_return(box_bool(object_getClass(self) == cls));
}

static id obj_responds_to_selector(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    id name = args[0];
    if (name == nil || object_getClass(name) != SelectorClass) {
        oop_fatal("respondsToSelector:: argument is not a selector");
    }
    return oop_autorelease_return(box_bool(oop_lookup_method(object_getClass(self), name) != nil));
}

static id obj_copy(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    oop_fatal("copy not supported by class \"%s\"", class_getName(object_getClass(self)));
}

static id obj_description(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    const char *name = class_getName(object_getClass(self));
    size_t name_len = strlen(name);
    if (name_len > SIZE_MAX - 40) oop_fatal("description: class name too long");
    size_t size = name_len + 40;
    char *buf = malloc(size);
    if (!buf) oop_fatal("out of memory formatting description");
    snprintf(buf, size, "<%s: 0x%llx>", name, (unsigned long long)(uintptr_t)self);
    id result = string_from_cstr(buf);
    free(buf);
    return oop_autorelease_return(result);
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
    class_addMethod(Object, sel("respondsToSelector:"), obj_responds_to_selector,
                    OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("copy"), obj_copy, OOP_OWNERSHIP_AUTO);
    class_addMethod(Object, sel("description"), obj_description, OOP_OWNERSHIP_AUTO);
}
