#include "oop_internal.h"
#include <stdlib.h>

static struct oop_autorelease_pool *g_pool_top;

void oop_autorelease_add(id obj) {
    if (obj == nil) return;
    if (((struct oop_object *)obj)->flags & OOP_OBJ_IMMORTAL) return;
    if (oop_is_kind_of(obj, AutoreleasePool)) {
        oop_fatal("cannot autorelease an AutoreleasePool");
    }
    struct oop_autorelease_pool *pool = g_pool_top;
    if (pool == NULL) oop_fatal("autorelease without an active pool");
    if (pool->count == pool->capacity) {
        size_t newcap = pool->capacity ? pool->capacity * 2 : 8;
        id *new_objects = realloc(pool->objects, newcap * sizeof(id));
        if (!new_objects) oop_fatal("out of memory");
        pool->objects = new_objects;
        pool->capacity = newcap;
    }
    pool->objects[pool->count++] = obj;
}

id oop_autorelease_return(id obj) {
    oop_autorelease_add(obj);
    return obj;
}

static id pool_init(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_autorelease_pool *pool = (struct oop_autorelease_pool *)self;
    if (pool->active) oop_fatal("AutoreleasePool init called twice");
    pool->previous = (id)g_pool_top;
    pool->active = 1;
    g_pool_top = pool;
    return self;
}

static id pool_drain(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_autorelease_pool *pool = (struct oop_autorelease_pool *)self;
    if (!pool->active) oop_fatal("AutoreleasePool drain on an inactive pool");
    if (g_pool_top != pool) oop_fatal("AutoreleasePool drain must be called on the top pool");
    g_pool_top = (struct oop_autorelease_pool *)pool->previous;
    pool->previous = nil;
    pool->active = 0;

    for (size_t i = 0; i < pool->count; i++) {
        oop_release_raw(pool->objects[i]);
    }
    free(pool->objects);
    pool->objects = NULL;
    pool->count = 0;
    pool->capacity = 0;

    oop_release_raw(self);
    return nil;
}

static id pool_retain(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    oop_fatal("AutoreleasePool cannot be retained");
}

static id pool_release(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    oop_fatal("AutoreleasePool cannot be released directly");
}

static id pool_autorelease(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    oop_fatal("AutoreleasePool cannot be autoreleased");
}

static id pool_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    struct oop_autorelease_pool *pool = (struct oop_autorelease_pool *)self;
    if (pool->active) oop_fatal("AutoreleasePool deallocated before drain");
    free(pool->objects);
    pool->objects = NULL;
    pool->count = 0;
    pool->capacity = 0;
    return sendSuper(self, cmd, sel("dealloc"));
}

void oop_autorelease_pool_install(void) {
    ((struct oop_class *)AutoreleasePool)->instance_size = sizeof(struct oop_autorelease_pool);
    class_addMethod(AutoreleasePool, sel("init"), pool_init, OOP_OWNERSHIP_AUTO);
    class_addMethod(AutoreleasePool, sel("drain"), pool_drain, OOP_OWNERSHIP_AUTO);
    class_addMethod(AutoreleasePool, sel("retain"), pool_retain, OOP_OWNERSHIP_AUTO);
    class_addMethod(AutoreleasePool, sel("release"), pool_release, OOP_OWNERSHIP_AUTO);
    class_addMethod(AutoreleasePool, sel("autorelease"), pool_autorelease, OOP_OWNERSHIP_AUTO);
    class_addMethod(AutoreleasePool, sel("dealloc"), pool_dealloc, OOP_OWNERSHIP_AUTO);
    oop_finalize_builtin(AutoreleasePool);
}
